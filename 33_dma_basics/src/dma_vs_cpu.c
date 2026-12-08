/*
 * Example 3 - CPU memcpy vs DMA memcpy
 *
 * Copies the same buffer many times with both methods and prints the
 * average time per copy. Change BUF_SIZE and rebuild to see where the
 * DMA setup cost stops (or starts) to matter.
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/ktime.h>
#include <linux/math64.h>
#include <linux/completion.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("MPCoding - LDD");
MODULE_DESCRIPTION("Example 3: CPU copy vs DMA copy timing");

#define BUF_SIZE	(1024 * 1024)	/* try 1 KB, 4 KB, 64 KB, 1 MB */
#define LOOPS		100

static void dma_done(void *param)
{
	complete((struct completion *)param);
}

/* One complete DMA copy: prep -> submit -> start -> wait */
static int dma_copy_once(struct dma_chan *chan, dma_addr_t dst,
			 dma_addr_t src, size_t len)
{
	struct dma_async_tx_descriptor *desc;
	struct completion cmp;

	desc = dmaengine_prep_dma_memcpy(chan, dst, src, len,
					 DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!desc)
		return -EIO;

	init_completion(&cmp);
	desc->callback = dma_done;
	desc->callback_param = &cmp;

	if (dma_submit_error(dmaengine_submit(desc)))
		return -EIO;
	dma_async_issue_pending(chan);

	if (!wait_for_completion_timeout(&cmp, msecs_to_jiffies(3000))) {
		dmaengine_terminate_sync(chan);
		return -ETIMEDOUT;
	}
	return 0;
}

static int __init my_init(void)
{
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct device *dev;
	dma_addr_t src_addr, dst_addr;
	u8 *src_buf, *dst_buf;
	u64 t0, cpu_ns, dma_ns;
	int i, ret = 0;

	pr_info("dma_vs_cpu - Init (size = %d bytes, loops = %d)\n",
		BUF_SIZE, LOOPS);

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
	memset(src_buf, 0x5A, BUF_SIZE);

	/* ---- CPU copy ---- */
	t0 = ktime_get_ns();
	for (i = 0; i < LOOPS; i++)
		memcpy(dst_buf, src_buf, BUF_SIZE);
	cpu_ns = ktime_get_ns() - t0;

	memset(dst_buf, 0, BUF_SIZE);

	/* ---- DMA copy (buffers are mapped once, reused every loop) ---- */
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

	t0 = ktime_get_ns();
	for (i = 0; i < LOOPS && !ret; i++)
		ret = dma_copy_once(chan, dst_addr, src_addr, BUF_SIZE);
	dma_ns = ktime_get_ns() - t0;

	dma_unmap_single(dev, dst_addr, BUF_SIZE, DMA_FROM_DEVICE);
	
unmap_src:
	dma_unmap_single(dev, src_addr, BUF_SIZE, DMA_TO_DEVICE);

	if (ret) {
		pr_err("dma_vs_cpu - DMA copy failed (%d)\n", ret);
		goto free_bufs;
	}

	if (memcmp(src_buf, dst_buf, BUF_SIZE))
		pr_err("dma_vs_cpu - Data mismatch after DMA copy\n");

	pr_info("dma_vs_cpu - CPU memcpy: %llu ns per copy\n",
		div_u64(cpu_ns, LOOPS));
	pr_info("dma_vs_cpu - DMA memcpy: %llu ns per copy\n",
		div_u64(dma_ns, LOOPS));

free_bufs:
	kfree(src_buf);
	kfree(dst_buf);
	dma_release_channel(chan);
	return ret;
}

static void __exit my_exit(void)
{
	pr_info("dma_vs_cpu - Goodbye, Kernel\n");
}

module_init(my_init);
module_exit(my_exit);