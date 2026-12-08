/*
 * Example 2 - DMA memcpy using the streaming DMA mapping API
 *
 * Buffers come from kmalloc() (normal cached memory). We "lend" them to
 * the DMA engine with dma_map_single() and take them back with
 * dma_unmap_single().
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/completion.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("MPCoding - LDD");
MODULE_DESCRIPTION("Example 2: DMA memcpy with streaming mapping");

#define BUF_SIZE	4096

static void my_dma_transfer_completed(void *param)
{
	complete((struct completion *)param);
}

static int __init my_init(void)
{
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct dma_async_tx_descriptor *desc;
	dma_cookie_t cookie;
	dma_addr_t src_addr, dst_addr;
	struct completion cmp;
	struct device *dev;
	u8 *src_buf, *dst_buf;
	int ret = 0;

	pr_info("dma_memcpy_streaming - Init\n");

	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	chan = dma_request_channel(mask, NULL, NULL);
	if (!chan)
		return -ENODEV;
	dev = chan->device->dev;

	/* Normal kernel memory, NOT coherent memory */
	src_buf = kmalloc(BUF_SIZE, GFP_KERNEL);
	dst_buf = kzalloc(BUF_SIZE, GFP_KERNEL);
	if (!src_buf || !dst_buf) {
		ret = -ENOMEM;
		goto free_bufs;
	}
	memset(src_buf, 0xA5, BUF_SIZE);

	/* The engine only READS the source: direction = TO_DEVICE */
	src_addr = dma_map_single(dev, src_buf, BUF_SIZE, DMA_TO_DEVICE);
	if (dma_mapping_error(dev, src_addr)) {
		pr_err("dma_memcpy_streaming - Source mapping failed\n");
		ret = -EIO;
		goto free_bufs;
	}

	/* The engine only WRITES the destination: direction = FROM_DEVICE */
	dst_addr = dma_map_single(dev, dst_buf, BUF_SIZE, DMA_FROM_DEVICE);
	if (dma_mapping_error(dev, dst_addr)) {
		pr_err("dma_memcpy_streaming - Destination mapping failed\n");
		ret = -EIO;
		goto unmap_src;
	}

	desc = dmaengine_prep_dma_memcpy(chan, dst_addr, src_addr, BUF_SIZE,
					 DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!desc) {
		ret = -EIO;
		goto unmap_dst;
	}

	init_completion(&cmp);
	desc->callback = my_dma_transfer_completed;
	desc->callback_param = &cmp;

	cookie = dmaengine_submit(desc);
	if (dma_submit_error(cookie)) {
		ret = -EIO;
		goto unmap_dst;
	}
	dma_async_issue_pending(chan);

	if (!wait_for_completion_timeout(&cmp, msecs_to_jiffies(3000))) {
		pr_err("dma_memcpy_streaming - Timeout!\n");
		dmaengine_terminate_sync(chan);
		ret = -ETIMEDOUT;
	}

unmap_dst:
	/* Unmap BEFORE the CPU touches the buffer: this hands ownership back */
	dma_unmap_single(dev, dst_addr, BUF_SIZE, DMA_FROM_DEVICE);
unmap_src:
	dma_unmap_single(dev, src_addr, BUF_SIZE, DMA_TO_DEVICE);

	if (!ret) {
		if (memcmp(src_buf, dst_buf, BUF_SIZE) == 0)
			pr_info("dma_memcpy_streaming - Buffers match, DMA copy OK\n");
		else {
			pr_err("dma_memcpy_streaming - Buffers DIFFER\n");
			ret = -EIO;
		}
	}

free_bufs:
	kfree(src_buf);
	kfree(dst_buf);
	dma_release_channel(chan);
	return ret;
}

static void __exit my_exit(void)
{
	pr_info("dma_memcpy_streaming - Goodbye, Kernel\n");
}

module_init(my_init);
module_exit(my_exit);