/*
 * Example 5 - The CPU is free while DMA runs
 *
 * Start a large DMA copy, then do "other work" (a counter loop) by
 * polling the transfer status instead of sleeping on a completion.
 * The counter shows how much CPU work fits into the DMA transfer time.
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/sched.h>
#include <linux/jiffies.h>
#include <linux/ktime.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("MPCoding - LDD");
MODULE_DESCRIPTION("Example 5: CPU work overlapping a DMA transfer");

#define BUF_SIZE	(512 * 1024)

static int __init my_init(void)
{
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct dma_async_tx_descriptor *desc;
	dma_cookie_t cookie;
	dma_addr_t src_addr, dst_addr;
	unsigned long timeout;
	struct device *dev;
	u8 *src_buf, *dst_buf;
	u64 counter = 0, t0, elapsed_ns;
	int ret = 0;

	pr_info("dma_overlap - Init (size = %d bytes)\n", BUF_SIZE);

	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	chan = dma_request_channel(mask, NULL, NULL);
	if (!chan)
		return -ENODEV;
	dev = chan->device->dev;

	src_buf = kmalloc(BUF_SIZE, GFP_KERNEL | GFP_DMA);
	dst_buf = kzalloc(BUF_SIZE, GFP_KERNEL | GFP_DMA);
	if (!src_buf || !dst_buf) {
		ret = -ENOMEM;
		goto free_bufs;
	}
	memset(src_buf, 0x3C, BUF_SIZE);

	src_addr = dma_map_single(dev, src_buf, BUF_SIZE, DMA_TO_DEVICE);
	if (dma_mapping_error(dev, src_addr)) {
		ret = -EIO;
		goto free_bufs;
	}
	dst_addr = dma_map_single(dev, dst_buf, BUF_SIZE, DMA_FROM_DEVICE);
	if (dma_mapping_error(dev, dst_addr)) {
		ret = -EIO;
		goto unmap_src;
	}

	/* DMA_PREP_INTERRUPT is still needed so the engine reports completion */
	desc = dmaengine_prep_dma_memcpy(chan, dst_addr, src_addr, BUF_SIZE,
					 DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!desc) {
		ret = -EIO;
		goto unmap_dst;
	}
	cookie = dmaengine_submit(desc);
	if (dma_submit_error(cookie)) {
		ret = -EIO;
		goto unmap_dst;
	}

	timeout = jiffies + msecs_to_jiffies(3000);
	t0 = ktime_get_ns();
	dma_async_issue_pending(chan);

	/* The CPU is not blocked: it keeps working until DMA reports done */
	while (dma_async_is_tx_complete(chan, cookie, NULL, NULL) != DMA_COMPLETE) {
		if (time_after(jiffies, timeout)) {
			pr_err("dma_overlap - Timeout!\n");
			ret = -ETIMEDOUT;
			break;
		}
		counter++;		/* stands in for useful work */
		cond_resched();
	}
	elapsed_ns = ktime_get_ns() - t0;

	dmaengine_terminate_sync(chan);

unmap_dst:
	dma_unmap_single(dev, dst_addr, BUF_SIZE, DMA_FROM_DEVICE);
unmap_src:
	dma_unmap_single(dev, src_addr, BUF_SIZE, DMA_TO_DEVICE);

	if (!ret) {
		if (memcmp(src_buf, dst_buf, BUF_SIZE))
			pr_err("dma_overlap - Buffers DIFFER\n");
		else
			pr_info("dma_overlap - Copy OK\n");
		pr_info("dma_overlap - DMA took %llu ns, CPU loop ran %llu times meanwhile\n",
			elapsed_ns, counter);
	}

free_bufs:
	kfree(src_buf);
	kfree(dst_buf);
	dma_release_channel(chan);
	return ret;
}

static void __exit my_exit(void)
{
	pr_info("dma_overlap - Goodbye, Kernel\n");
}

module_init(my_init);
module_exit(my_exit);