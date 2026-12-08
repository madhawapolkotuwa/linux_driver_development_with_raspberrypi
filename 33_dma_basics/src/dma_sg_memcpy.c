/*
 * Example 4 - Scatter-gather: gather 4 separate buffers into one
 *
 * Source: 4 separate kmalloc() buffers described by a scatterlist and
 *         mapped with dma_map_sg().
 * Destination: one contiguous buffer.
 *
 * We queue one memcpy descriptor per segment, then start the hardware
 * ONCE with dma_async_issue_pending(). Only the last descriptor raises
 * the completion callback.
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/slab.h>
#include <linux/scatterlist.h>
#include <linux/completion.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("MPCoding - LDD");
MODULE_DESCRIPTION("Example 4: scatter-gather mapping with DMA memcpy");

#define NUM_SEGS	4
#define SEG_SIZE	1024
#define TOTAL_SIZE	(NUM_SEGS * SEG_SIZE)

static void dma_done(void *param)
{
	complete((struct completion *)param);
}

static int __init my_init(void)
{
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct dma_async_tx_descriptor *desc;
	struct completion cmp;
	struct device *dev;
	dma_addr_t dst_addr;
	dma_cookie_t cookie;

	struct scatterlist sgl[NUM_SEGS], *sg;
	u8 *seg[NUM_SEGS] = { NULL };
	
	u8 *dst_buf = NULL;
	size_t offset = 0;
	int nents, i, ret = 0;

	pr_info("dma_sg_memcpy - Init\n");

	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	chan = dma_request_channel(mask, NULL, NULL);
	if (!chan)
		return -ENODEV;
	dev = chan->device->dev;

	/* 4 separate source buffers, each filled with its own pattern */
	for (i = 0; i < NUM_SEGS; i++) {
		seg[i] = kmalloc(SEG_SIZE, GFP_KERNEL);
		if (!seg[i]) {
			ret = -ENOMEM;
			goto free_bufs;
		}
		memset(seg[i], (i + 1) * 0x11, SEG_SIZE);	/* 11 22 33 44 */
	}
	dst_buf = kzalloc(TOTAL_SIZE, GFP_KERNEL);
	if (!dst_buf) {
		ret = -ENOMEM;
		goto free_bufs;
	}

	/* Describe the 4 buffers as a scatterlist and map them in one call */
	sg_init_table(sgl, NUM_SEGS);
	for (i = 0; i < NUM_SEGS; i++)
		sg_set_buf(&sgl[i], seg[i], SEG_SIZE);

	nents = dma_map_sg(dev, sgl, NUM_SEGS, DMA_TO_DEVICE);
	if (!nents) {
		pr_err("dma_sg_memcpy - dma_map_sg failed\n");
		ret = -EIO;
		goto free_bufs;
	}

	dst_addr = dma_map_single(dev, dst_buf, TOTAL_SIZE, DMA_FROM_DEVICE);
	if (dma_mapping_error(dev, dst_addr)) {
		ret = -EIO;
		goto unmap_sg;
	}

	/* One descriptor per mapped segment, queued back to back */
	init_completion(&cmp);
	for_each_sg(sgl, sg, nents, i) {
		bool last = (i == nents - 1);
		unsigned long flags = DMA_CTRL_ACK;

		if (last)
			flags |= DMA_PREP_INTERRUPT;

		desc = dmaengine_prep_dma_memcpy(chan, dst_addr + offset,
						 sg_dma_address(sg),
						 sg_dma_len(sg), flags);
		if (!desc) {
			ret = -EIO;
			goto terminate;
		}
		if (last) {
			desc->callback = dma_done;
			desc->callback_param = &cmp;
		}

		cookie = dmaengine_submit(desc);
		if (dma_submit_error(cookie)) {
			ret = -EIO;
			goto terminate;
		}
		offset += sg_dma_len(sg);
	}

	/* Start everything that has been queued */
	dma_async_issue_pending(chan);

	if (!wait_for_completion_timeout(&cmp, msecs_to_jiffies(3000))) {
		pr_err("dma_sg_memcpy - Timeout!\n");
		ret = -ETIMEDOUT;
	}

terminate:
	dmaengine_terminate_sync(chan);
	dma_unmap_single(dev, dst_addr, TOTAL_SIZE, DMA_FROM_DEVICE);
unmap_sg:
	/* Unmap with the ORIGINAL count (NUM_SEGS), not the value of nents */
	dma_unmap_sg(dev, sgl, NUM_SEGS, DMA_TO_DEVICE);

	if (!ret) {
		for (i = 0; i < NUM_SEGS; i++) {
			if (memchr_inv(dst_buf + i * SEG_SIZE,
				       (i + 1) * 0x11, SEG_SIZE)) {
				pr_err("dma_sg_memcpy - Segment %d is wrong\n", i);
				ret = -EIO;
				break;
			}
			pr_info("dma_sg_memcpy - Segment %d OK (0x%02x)\n",
				i, dst_buf[i * SEG_SIZE]);
		}
	}

free_bufs:
	for (i = 0; i < NUM_SEGS; i++)
		kfree(seg[i]);
	kfree(dst_buf);
	dma_release_channel(chan);
	return ret;
}

static void __exit my_exit(void)
{
	pr_info("dma_sg_memcpy - Goodbye, Kernel\n");
}

module_init(my_init);
module_exit(my_exit);