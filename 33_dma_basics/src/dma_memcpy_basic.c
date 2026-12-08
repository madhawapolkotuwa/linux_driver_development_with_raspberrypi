/*
 * Example 1 - Basic DMA memcpy (RAM -> RAM) using coherent memory
 *
 * Flow:
 *   request channel -> alloc coherent buffers -> prep memcpy -> submit
 *   -> issue pending -> wait for callback -> verify -> cleanup
 */
#include <linux/module.h>
#include <linux/init.h>
#include <linux/completion.h>
#include <linux/dmaengine.h>
#include <linux/dma-mapping.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("MPCoding - LDD");
MODULE_DESCRIPTION("Example 1: basic DMA memcpy with dma_alloc_coherent");

#define BUF_SIZE	1024

/* Called by the DMA engine when the transfer has finished */
static void my_dma_transfer_completed(void *param)
{
	struct completion *cmp = param;

	complete(cmp);
}

static int __init my_init(void)
{
	dma_cap_mask_t mask;
	struct dma_chan *chan;
	struct dma_async_tx_descriptor *desc;
	dma_cookie_t cookie;
	dma_addr_t src_addr, dst_addr;
	u8 *src_buf, *dst_buf;
	struct completion cmp;
	struct device *dev;
	int ret = 0;

	pr_info("dma_memcpy_basic - Init\n");

	/* Step 1: request a channel that can do memory-to-memory copies */
	dma_cap_zero(mask);
	dma_cap_set(DMA_MEMCPY, mask);
	chan = dma_request_channel(mask, NULL, NULL);
	if (!chan) {
		pr_err("dma_memcpy_basic - No DMA_MEMCPY channel available\n");
		return -ENODEV;
	}
	dev = chan->device->dev;

	/* Step 2: allocate DMA-coherent source and destination buffers */
	src_buf = dma_alloc_coherent(dev, BUF_SIZE, &src_addr, GFP_KERNEL);
	dst_buf = dma_alloc_coherent(dev, BUF_SIZE, &dst_addr, GFP_KERNEL);
	if (!src_buf || !dst_buf) {
		pr_err("dma_memcpy_basic - Buffer allocation failed\n");
		ret = -ENOMEM;
		goto free;
	}

	memset(src_buf, 0x12, BUF_SIZE);
	memset(dst_buf, 0x00, BUF_SIZE);
	pr_info("dma_memcpy_basic - Before: src_buf[0] = 0x%x, dst_buf[0] = 0x%x\n",
		src_buf[0], dst_buf[0]);

	/* Step 3: prepare the memcpy descriptor (last argument = flags!) */
	desc = dmaengine_prep_dma_memcpy(chan, dst_addr, src_addr, BUF_SIZE,
					 DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
	if (!desc) {
		pr_err("dma_memcpy_basic - Could not prepare descriptor\n");
		ret = -EIO;
		goto free;
	}

	/* Step 4: attach the completion callback */
	init_completion(&cmp);
	desc->callback = my_dma_transfer_completed;
	desc->callback_param = &cmp;

	/* Step 5: submit -> get a cookie */
	cookie = dmaengine_submit(desc);
	if (dma_submit_error(cookie)) {
		pr_err("dma_memcpy_basic - Submit failed\n");
		ret = -EIO;
		goto free;
	}

	/* Step 6: start the hardware */
	dma_async_issue_pending(chan);

	/* Step 7: wait for the callback (max 3 s) */
	if (!wait_for_completion_timeout(&cmp, msecs_to_jiffies(3000))) {
		pr_err("dma_memcpy_basic - Timeout!\n");
		ret = -ETIMEDOUT;
		goto free;
	}

	/* Step 8: ask the engine for the final status of our cookie */
	if (dma_async_is_tx_complete(chan, cookie, NULL, NULL) != DMA_COMPLETE) {
		pr_err("dma_memcpy_basic - Transfer did not complete\n");
		ret = -EIO;
		goto free;
	}

	pr_info("dma_memcpy_basic - After: dst_buf[0] = 0x%x\n", dst_buf[0]);

	/* Step 9: verify the data ourselves */
	if (memcmp(src_buf, dst_buf, BUF_SIZE) == 0)
		pr_info("dma_memcpy_basic - Buffers match, DMA copy OK\n");
	else {
		pr_err("dma_memcpy_basic - Buffers DIFFER\n");
		ret = -EIO;
	}

free:
	/* Step 10: stop anything still running, then free everything */
	dmaengine_terminate_sync(chan);
	if (src_buf)
		dma_free_coherent(dev, BUF_SIZE, src_buf, src_addr);
	if (dst_buf)
		dma_free_coherent(dev, BUF_SIZE, dst_buf, dst_addr);
	dma_release_channel(chan);

	return ret;
}

static void __exit my_exit(void)
{
	pr_info("dma_memcpy_basic - Goodbye, Kernel\n");
}

module_init(my_init);
module_exit(my_exit);