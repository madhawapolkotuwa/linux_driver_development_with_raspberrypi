# DMA Engine Basics & DMA memcpy

## Table of Contents

1. [What You Will Learn](#1-what-you-will-learn)
2. [Theory: DMA vs CPU Copy](#2-theory-dma-vs-cpu-copy)
3. [The Linux DMA Engine Framework](#3-the-linux-dma-engine-framework)
4. [DMA Mapping APIs](#4-dma-mapping-apis)
5. [The dmaengine memcpy Flow](#5-the-dmaengine-memcpy-flow)
6. [Example 1: Basic DMA memcpy (Coherent Memory)](#6-example-1-basic-dma-memcpy-coherent-memory)
7. [Example 2: DMA memcpy with Streaming Mapping](#7-example-2-dma-memcpy-with-streaming-mapping)
8. [Example 3: CPU Copy vs DMA Copy Timing](#8-example-3-cpu-copy-vs-dma-copy-timing)
9. [Example 4: Scatter-Gather (Several Buffers, One Transfer)](#9-example-4-scatter-gather-several-buffers-one-transfer)
10. [Example 5: The CPU Is Free While DMA Runs](#10-example-5-the-cpu-is-free-while-dma-runs)
11. [Beyond memcpy: Slave and Cyclic DMA (Preview)](#11-beyond-memcpy-slave-and-cyclic-dma-preview)
12. [Common Mistakes](#12-common-mistakes)
13. [Build and Test](#13-build-and-test)
14. [Troubleshooting](#14-troubleshooting)
15. [Summary](#15-summary)
16. [References](#16-references)


## 1. What You Will Learn

- What DMA is and why it exists
- When a DMA copy beats a CPU copy, and when it does not
- How the Linux DMA engine framework is organised (client, core, controller driver)
- The two DMA mapping styles: coherent and streaming
- The complete lifecycle of a DMA memory-to-memory transfer
- How to measure DMA against `memcpy()` on real hardware
- How to move several buffers in one transfer with scatterlists
- How the CPU stays free while DMA runs
- Why some buffers need `GFP_DMA`: addressing limits and swiotlb bounce buffers
- A preview of slave and cyclic DMA, the modes real peripheral drivers use

### Files in this tutorial

| File | Purpose |
|------|---------|
| `src/dma_memcpy_basic.c` | Example 1: full DMA memcpy with `dma_alloc_coherent()` |
| `src/dma_memcpy_streaming.c` | Example 2: same transfer with `dma_map_single()` |
| `src/dma_vs_cpu.c` | Example 3: timing comparison, CPU vs DMA |
| `src/dma_sg_memcpy.c` | Example 4: scatter-gather mapping, several buffers into one |
| `src/dma_overlap.c` | Example 5: CPU keeps working while DMA runs |
| `Makefile` | Builds one example at a time, selected by `project_name` |

---

## 2. Theory: DMA vs CPU Copy

**DMA (Direct Memory Access)** lets a dedicated hardware engine move data between memory and/or peripherals without the CPU executing a load and a store for every word.

### CPU copy

```
CPU reads word from source  ->  CPU writes word to destination  ->  repeat
```

The CPU is busy for the whole copy and cannot run anything else on that core.

### DMA copy

```
CPU programs the DMA controller (source, destination, length)
CPU goes back to other work
DMA controller moves the data on its own
DMA controller raises an interrupt when it is done
```

### Comparison

| | CPU copy (`memcpy`) | DMA copy |
|---|---|---|
| Who moves the data | The CPU core | The DMA controller |
| CPU load during copy | 100% of one core | Near zero (setup and completion only) |
| Setup cost | None | Descriptor preparation, submit, interrupt |
| Best for | Small copies | Large copies, or when the CPU has other work |
| Cache handling | Automatic | Your responsibility (mapping APIs) |
| Complexity | One line | Channel, buffers, descriptor, callback |

### Rule of thumb

- **Small buffers**: the setup cost of DMA is larger than the copy itself, so `memcpy()` wins.
- **Large buffers**: the transfer time dominates, and the CPU is free while it runs.
- **Memory-to-memory DMA is rarely the main use of DMA.** Its real value in drivers is peripheral transfers (SPI, I2C, UART, audio, camera). memcpy is the simplest way to learn the API, because no peripheral is involved.

Example 3 lets you measure this yourself.

---

## 3. The Linux DMA Engine Framework

The framework separates the code that *asks* for a transfer from the code that *performs* it.

```
+--------------------------+
|  Client driver (ours)    |   dmaengine_prep_*(), dmaengine_submit(),
|  e.g. SPI, audio, memcpy |   dma_async_issue_pending()
+------------+-------------+
             |
+------------v-------------+
|  DMA engine core         |   include/linux/dmaengine.h
|  (drivers/dma/dmaengine) |   channel allocation, cookies, callbacks
+------------+-------------+
             |
+------------v-------------+
|  DMA controller driver   |   On Raspberry Pi: bcm2835-dma
|  (provider)              |   Registers channels and their capabilities
+------------+-------------+
             |
        DMA hardware
```

### Channels and capabilities

A controller driver registers **channels**, each tagged with capabilities. A client requests a channel by asking for a capability:

| Capability | Meaning |
|------------|---------|
| `DMA_MEMCPY` | Memory to memory copy (used in this tutorial) |
| `DMA_SLAVE` | Transfers to or from a peripheral FIFO (SPI, UART, ...) |
| `DMA_CYCLIC` | Repeating transfers, for example audio ring buffers |
| `DMA_PRIVATE` | Channel is exclusively owned by one client |

> `dma_request_channel()` marks the channel it hands out as private for you. You do not set `DMA_PRIVATE` in your request mask.

> **Important:** for a memory-to-memory copy the request mask must contain `DMA_MEMCPY`. Asking for `DMA_SLAVE` returns a channel that is meant for peripherals.

### Cookies and descriptors

- A **descriptor** (`struct dma_async_tx_descriptor`) describes one transfer: source, destination, length, flags, callback.
- A **cookie** (`dma_cookie_t`) is the ticket you get when you submit a descriptor. You use it later to query the status.

---

## 4. DMA Mapping APIs

A DMA controller does not see memory through the CPU. Two problems follow:

1. **Addresses**: the device needs a bus/DMA address, not a kernel virtual pointer.
2. **Caches**: the CPU may hold newer data in its cache than what is in RAM, and the device may write RAM behind the cache's back.

The DMA mapping API solves both. There are two styles.

### 4.1 Coherent (consistent) mapping

```c
void *dma_alloc_coherent(struct device *dev, size_t size,
                         dma_addr_t *dma_handle, gfp_t gfp);
void dma_free_coherent(struct device *dev, size_t size,
                       void *cpu_addr, dma_addr_t dma_handle);
```

- Returns a CPU pointer **and** a `dma_addr_t` for the device.
- CPU and device always see the same data. No manual cache maintenance.
- Typically long-lived buffers: descriptor rings, mailboxes, small control structures.
- On many ARM systems this memory is mapped uncached or write-combined, so CPU access to it can be slow.

### 4.2 Streaming mapping

```c
dma_addr_t dma_map_single(struct device *dev, void *ptr,
                          size_t size, enum dma_data_direction dir);
void dma_unmap_single(struct device *dev, dma_addr_t addr,
                      size_t size, enum dma_data_direction dir);
int dma_mapping_error(struct device *dev, dma_addr_t addr);
```

- Works on normal memory (`kmalloc()`), which stays cached and fast for the CPU.
- Ownership model: while mapped, the **device owns** the buffer. After unmap, the **CPU owns** it again.
- Typically one-shot buffers: a packet, a block of data to transfer.
- Always check the result with `dma_mapping_error()`.

If the CPU needs to look at a buffer while it stays mapped, use the sync calls:

```c
dma_sync_single_for_cpu(dev, addr, size, dir);     /* CPU takes ownership */
dma_sync_single_for_device(dev, addr, size, dir);  /* give it back to device */
```

### 4.3 Direction

| Direction | Meaning | Typical use |
|-----------|---------|-------------|
| `DMA_TO_DEVICE` | CPU wrote it, the device reads it | Source buffer |
| `DMA_FROM_DEVICE` | Device writes it, the CPU reads it | Destination buffer |
| `DMA_BIDIRECTIONAL` | Both | Avoid unless really needed (slower) |
| `DMA_NONE` | Debug only | Not used for real transfers |

### 4.4 Coherent vs streaming

| | Coherent | Streaming |
|---|---|---|
| Allocation | `dma_alloc_coherent()` | `kmalloc()` + `dma_map_single()` |
| Cache handling | Automatic | Done at map/unmap/sync |
| CPU access speed | Can be slow (uncached) | Normal |
| Lifetime | Long | Short, per transfer |
| Complexity | Low | Medium |
| Device reach | Always reachable | `kmalloc()` may need `GFP_DMA` (see 4.6) |
| Used in | Example 1 | Examples 2, 3, 4 and 5 |

### 4.5 Rules to remember

1. Always use the **DMA controller's** `struct device` for mapping, here `chan->device->dev`.
2. Never pass stack memory or `vmalloc()` memory to `dma_map_single()`. Use `kmalloc()` or the page allocator, and make sure the device can reach it (see 4.6).
3. Always check `dma_mapping_error()`.
4. Do not touch a streaming buffer with the CPU while the device owns it.
5. Unmap with the **same size and direction** you mapped with.

### 4.6 Addressing limits and bounce buffers (swiotlb)

A DMA controller cannot always reach all of RAM. On Raspberry Pi 4, the `bcm2835-dma` controller used here (`fe007000.dma-controller`) can only access the **lowest 1 GB**.

| Allocation | Knows the device's limit? | Result |
|---|---|---|
| `dma_alloc_coherent()` | Yes | Always reachable |
| `kmalloc(size, GFP_KERNEL)` | No | May be above 1 GB on a 2/4/8 GB Pi |
| `kmalloc(size, GFP_KERNEL \| GFP_DMA)` | Uses `ZONE_DMA` | Lowest 1 GB on Pi 4: always reachable |

When `dma_map_single()` receives a buffer the device cannot reach, it does not fail at once. The kernel falls back to **swiotlb** (software I/O TLB) and copies the data through a *bounce buffer* in low memory.

- Bouncing costs an extra CPU copy, which is exactly the work DMA was meant to save.
- swiotlb is split into 2 KB slots, and one mapping can use at most 128 contiguous slots: **256 KB per mapping** by default.

A larger mapping fails. This is Example 5 without `GFP_DMA`:

```
dma_overlap - Init (size = 524288 bytes)
bcm2835-dma fe007000.dma-controller: swiotlb buffer is full (sz: 524288 bytes), total 32768 (slots), used 2 (slots)
```

"Full" is misleading: the pool has 32768 slots (64 MB) and only 2 are in use. The 512 KB request needs 256 contiguous slots, more than one mapping may use. `dma_map_single()` returns an error, `dma_mapping_error()` catches it, and `insmod` fails with `-EIO`.

How the examples deal with it:

- Examples 3 and 5 (1 MB and 512 KB): `kmalloc(..., GFP_KERNEL | GFP_DMA)`, so no bounce is needed.
- Examples 2 and 4 (4 KB, 1 KB segments): plain `kmalloc()`. They are small enough to bounce, so they always work, but a bounce may add a hidden CPU copy.

Check the limits on your board (boot messages, if still in the log):

```bash
dmesg | grep -A4 "Zone ranges"      # DMA zone, e.g. [mem 0x0000000000000000-0x000000003fffffff]
dmesg | grep -i "software IO TLB"   # swiotlb pool size
```

Other ways to handle large buffers: allocate with `dma_alloc_coherent()` (it respects the device's limit), or split the transfer into chunks no larger than `dma_max_mapping_size(dev)`. `GFP_DMA` is fine for learning; in new drivers, prefer the DMA API allocators.

---

## 5. The dmaengine memcpy Flow

```
dma_request_channel()            1. get a channel (DMA_MEMCPY)
        ↓
dma_alloc_coherent() or          2. buffers + DMA addresses
dma_map_single()
        ↓
dmaengine_prep_dma_memcpy()      3. build the descriptor
        ↓
set callback + callback_param    4. say how we want to be notified
        ↓
dmaengine_submit()               5. queue it, receive a cookie
        ↓
dma_async_issue_pending()        6. start the hardware
        ↓
wait_for_completion_timeout()    7. sleep until the callback fires
        ↓
dma_async_is_tx_complete()       8. check the final status
        ↓
verify data                      9. compare source and destination
        ↓
dmaengine_terminate_sync()       10. stop everything
free buffers / unmap
dma_release_channel()            11. give the channel back
```

### Function reference

| Step | Function | Role |
|------|----------|------|
| 1 | `dma_request_channel(mask, NULL, NULL)` | Find a channel matching the capability mask |
| 2 | `dma_alloc_coherent()` / `dma_map_single()` | Get DMA-visible addresses |
| 3 | `dmaengine_prep_dma_memcpy(chan, dst, src, len, flags)` | Create the descriptor |
| 4 | `desc->callback`, `desc->callback_param` | Completion notification |
| 5 | `dmaengine_submit(desc)` | Put the descriptor in the pending queue |
| 6 | `dma_async_issue_pending(chan)` | Start processing the queue |
| 7 | `wait_for_completion_timeout()` | Block until the callback calls `complete()` |
| 8 | `dma_async_is_tx_complete(chan, cookie, NULL, NULL)` | Query the status of one cookie |
| 10 | `dmaengine_terminate_sync(chan)` | Abort pending work and wait until it is really stopped |
| 11 | `dma_release_channel(chan)` | Return the channel to the framework |

### The `flags` argument of `dmaengine_prep_dma_memcpy()`

The last argument is a **flags** word, not a direction.

| Flag | Meaning |
|------|---------|
| `DMA_PREP_INTERRUPT` | Raise an interrupt on completion. Needed for the callback to run |
| `DMA_CTRL_ACK` | Descriptor may be reused or freed by the driver after completion |

We use `DMA_PREP_INTERRUPT | DMA_CTRL_ACK`.

### Callback context

The completion callback runs in a **softirq / tasklet context**, not in process context. Inside it you must not sleep. Calling `complete()` is safe, which is exactly why we use a completion object and nothing else in the callback.

---

## 6. Example 1: Basic DMA memcpy (Coherent Memory)

File: `src/dma_memcpy_basic.c`

This is the reference example. It performs a 1024-byte copy from one coherent buffer to another.

### Step 1: Request a channel

```c
dma_cap_zero(mask);
dma_cap_set(DMA_MEMCPY, mask);
chan = dma_request_channel(mask, NULL, NULL);
if (!chan)
    return -ENODEV;
dev = chan->device->dev;
```

- `dma_cap_zero()` clears the mask, `dma_cap_set()` sets one capability bit.
- `NULL, NULL` means no filter function and no filter parameter: any matching channel is fine.
- `chan->device->dev` is the DMA controller's device, used for all mapping calls.([rule one from section 4.5](#45-rules-to-remember))

### Step 2: Allocate DMA-safe memory

```c
src_buf = dma_alloc_coherent(dev, BUF_SIZE, &src_addr, GFP_KERNEL);
dst_buf = dma_alloc_coherent(dev, BUF_SIZE, &dst_addr, GFP_KERNEL);
```

| Variable | Used by | Meaning |
|----------|---------|---------|
| `src_buf`, `dst_buf` | CPU | Kernel virtual pointers |
| `src_addr`, `dst_addr` | DMA engine | Bus addresses (`dma_addr_t`) |

Both point to the same physical memory. Check both pointers for `NULL`.

### Step 3: Prepare the descriptor

```c
desc = dmaengine_prep_dma_memcpy(chan, dst_addr, src_addr, BUF_SIZE,                                 DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
```

Note the argument order: **destination first, then source**.

### Step 4: Completion callback

```c
static void my_dma_transfer_completed(void *param)
{
    struct completion *cmp = param;
    complete(cmp);
}

init_completion(&cmp);
desc->callback = my_dma_transfer_completed;
desc->callback_param = &cmp;
```

### Step 5 and 6: Submit and start

```c
cookie = dmaengine_submit(desc);
if (dma_submit_error(cookie)) { ... }
dma_async_issue_pending(chan);
```

`dmaengine_submit()` only **queues** the descriptor. Nothing moves until `dma_async_issue_pending()`.

### Step 7: Wait

```c
if (!wait_for_completion_timeout(&cmp, msecs_to_jiffies(3000))) {
    /* timeout */
}
```

`wait_for_completion_timeout()` returns `0` on timeout and the remaining jiffies otherwise.

### Step 8: Check the status

```c
if (dma_async_is_tx_complete(chan, cookie, NULL, NULL) != DMA_COMPLETE) { ... }
```

| Return value | Meaning |
|--------------|---------|
| `DMA_COMPLETE` | Transfer finished |
| `DMA_IN_PROGRESS` | Still running |
| `DMA_PAUSED` | Paused |
| `DMA_ERROR` | Failed |

### Step 9: Verify the data

```c
if (memcmp(src_buf, dst_buf, BUF_SIZE) == 0)
    pr_info("Buffers match, DMA copy OK\n");
```

Never trust that the hardware did the right thing. Compare the whole buffer, not just element `[0]`.

### Step 10 and 11: Cleanup

```c
dmaengine_terminate_sync(chan);
dma_free_coherent(dev, BUF_SIZE, src_buf, src_addr);
dma_free_coherent(dev, BUF_SIZE, dst_buf, dst_addr);
dma_release_channel(chan);
```

Stop the channel **before** freeing buffers, so the hardware can never write into memory that has already been released.

---

## 7. Example 2: DMA memcpy with Streaming Mapping

File: `src/dma_memcpy_streaming.c`

Same transfer, different memory model. Buffers come from `kmalloc()` and are handed to the DMA engine only for the duration of the copy.

```c
src_buf = kmalloc(BUF_SIZE, GFP_KERNEL);
dst_buf = kzalloc(BUF_SIZE, GFP_KERNEL);
memset(src_buf, 0xA5, BUF_SIZE);

src_addr = dma_map_single(dev, src_buf, BUF_SIZE, DMA_TO_DEVICE);
dst_addr = dma_map_single(dev, dst_buf, BUF_SIZE, DMA_FROM_DEVICE);

/* ... prep, submit, issue_pending, wait ... */

dma_unmap_single(dev, dst_addr, BUF_SIZE, DMA_FROM_DEVICE);
dma_unmap_single(dev, src_addr, BUF_SIZE, DMA_TO_DEVICE);

/* only now is it safe for the CPU to read dst_buf */
```

### What is different from Example 1

| | Example 1 | Example 2 |
|---|---|---|
| Allocation | `dma_alloc_coherent()` | `kmalloc()` |
| Address for DMA | Returned by the allocator | Returned by `dma_map_single()` |
| Source direction | n/a | `DMA_TO_DEVICE` |
| Destination direction | n/a | `DMA_FROM_DEVICE` |
| Error check | `NULL` pointer | `dma_mapping_error()` |
| CPU reads result | Any time after completion | **After** `dma_unmap_single()` |
| Cleanup | `dma_free_coherent()` | `dma_unmap_single()` + `kfree()` |

The key lesson is the ownership rule: **map = device owns it, unmap = CPU owns it**.

---

## 8. Example 3: CPU Copy vs DMA Copy Timing

File: `src/dma_vs_cpu.c`

This example answers the question from the theory section with numbers from your own board.

### How it works

1. Allocate two `kmalloc()` buffers with `GFP_KERNEL | GFP_DMA`, so the 1 MB buffers are reachable by the controller without bouncing ([see 4.6](#46-addressing-limits-and-bounce-buffers-swiotlb)).
2. Time `LOOPS` calls of `memcpy()`.
3. Map the buffers once.
4. Time `LOOPS` complete DMA copies (prep, submit, issue, wait).
5. Verify the data and print the average time per copy.

```c
#define BUF_SIZE (1024 * 1024)   /* try 1 KB, 4 KB, 64 KB, 1 MB */
#define LOOPS    100
```

### Experiment

The file ships with `BUF_SIZE` set to 1 MB. Rebuild with different `BUF_SIZE` values and record the results:

Size | CPU | DMA | DMA slower by
-----|-----|-----|--------------
1 KB | 78 ns | 42,679 ns | 547×
4 KB | 795 ns | 140,146 ns | 176×
64 KB | 20,747 ns | 2,129,346 ns | 103×
1 MB | 446,803 ns | 34,058,438 ns | 76×

The same numbers as throughput:

Size | CPU rate | DMA rate
-----|----------|---------
1 KB | ~13 GB/s | ~24 MB/s
4 KB | ~5.2 GB/s | ~29 MB/s
64 KB | ~3.2 GB/s | ~31 MB/s
1 MB | ~2.3 GB/s | ~31 MB/s

### Result explanation
1. The gap shrinks but never closes. The DMA rate is almost flat: about 31 MB/s from 64 KB upward, with a fixed setup cost of only about 5 to 10 µs per copy. The CPU rate falls from about 13 GB/s at 1 KB to about 2 GB/s at 1 MB, most likely because larger buffers no longer fit in the CPU caches. So the ratio improves from 547× to 76× mostly because the CPU slows down, not because the DMA setup cost is spread out. Either way, the Pi’s memory-copy DMA engine moves about 31 MB/s while the CPU copies at gigabytes per second, so there is no buffer size where DMA wins on speed.
2. Speed is the wrong question. With a CPU copy, the CPU is busy for the whole copy. With DMA, the CPU only sets up the transfer, goes to other work or sleeps, and wakes on the interrupt. The 1 MB DMA copy took 34 ms, and during those 34 ms the CPU was free. The CPU copy took 0.45 ms, but the CPU was 100% busy for that time.
3. Where DMA is actually used. It’s used for peripherals that are slow compared with the CPU, such as SPI, UART, I2S audio and displays. Without DMA, the CPU would have to feed the hardware a few bytes at a time and take an interrupt for each batch.

>> I would not say “`DMA is poor for large memory`” in general. What we measured is the memory-copy engine of this Raspberry Pi, which is slow.      
>> **DMA in general is not slow.** Fast devices such as `network` and `PCIe` hardware use DMA at **gigabytes per second**.  
>> So the accurate message is: *on this Pi, a DMA memcpy is slower than the CPU, and that’s fine, because the goal is to offload work from the CPU*.

>> Example 3 measures elapsed time only. It does not measure how much CPU DMA saved. 

---

## 9. Example 4: Scatter-Gather (Several Buffers, One Transfer)

File: `src/dma_sg_memcpy.c`

So far every transfer used **one contiguous buffer**. Real data is often spread over several separate buffers: network packets, file pages, frame lines. A **scatterlist** describes such a set of buffers, and `dma_map_sg()` maps all of them in one call.

### The scatterlist API

| Function | Role |
|----------|------|
| `sg_init_table(sgl, n)` | Initialise an array of `n` entries |
| `sg_set_buf(&sgl[i], ptr, len)` | Point one entry at a `kmalloc()` buffer |
| `dma_map_sg(dev, sgl, n, dir)` | Map every entry. Returns the number of **mapped** entries, `0` on failure |
| `for_each_sg(sgl, sg, nents, i)` | Walk the mapped entries |
| `sg_dma_address(sg)`, `sg_dma_len(sg)` | DMA address and length of one mapped entry |
| `dma_unmap_sg(dev, sgl, n, dir)` | Unmap. Use the **original** `n`, not the returned count |

### What the example does

```
 seg[0] (1 KB, 0x11) --+
 seg[1] (1 KB, 0x22) --+--> dma_map_sg() --> 4 descriptors --> dst_buf (4 KB)
 seg[2] (1 KB, 0x33) --+                                       11..|22..|33..|44..
 seg[3] (1 KB, 0x44) --+
```

### Step 1: Describe and map the source segments

```c
sg_init_table(sgl, NUM_SEGS);
for (i = 0; i < NUM_SEGS; i++)
    sg_set_buf(&sgl[i], seg[i], SEG_SIZE);

nents = dma_map_sg(dev, sgl, NUM_SEGS, DMA_TO_DEVICE);
if (!nents)
    return -EIO;
```

### Step 2: One descriptor per segment

```c
for_each_sg(sgl, sg, nents, i) {
    bool last = (i == nents - 1);
    unsigned long flags = DMA_CTRL_ACK;

    if (last)
        flags |= DMA_PREP_INTERRUPT;

    desc = dmaengine_prep_dma_memcpy(chan, dst_addr + offset,
                                     sg_dma_address(sg), sg_dma_len(sg), flags);
    if (last) {
        desc->callback = dma_done;
        desc->callback_param = &cmp;
    }
    cookie = dmaengine_submit(desc);
    offset += sg_dma_len(sg);
}
```

- Each segment lands at the next free offset in the destination.
- Only the **last** descriptor asks for an interrupt and carries the callback. The channel processes its queue in order, so when the last one is done, all are done.

### Step 3: Start once

```c
dma_async_issue_pending(chan);
```

One call starts the whole queue. This is the main reason `submit` and `issue_pending` are separate functions.

### Step 4: Cleanup

```c
dmaengine_terminate_sync(chan);
dma_unmap_single(dev, dst_addr, TOTAL_SIZE, DMA_FROM_DEVICE);
dma_unmap_sg(dev, sgl, NUM_SEGS, DMA_TO_DEVICE);
```

> **Note:** older kernels had a dedicated `dmaengine_prep_dma_sg()` for this. It has been removed from recent mainline kernels, so the portable way is one memcpy descriptor per segment, as shown here.

---

## 10. Example 5: The CPU Is Free While DMA Runs

File: `src/dma_overlap.c`

Example 3 measured elapsed time, which hides the real benefit of DMA: **the CPU can do other work while the transfer runs**. This example makes that visible.

### How it works

1. Allocate two 512 KB buffers with `GFP_KERNEL | GFP_DMA` (without it, mapping fails with `swiotlb buffer is full`, [see 4.6](#46-addressing-limits-and-bounce-buffers-swiotlb)), map them, and prepare a memcpy descriptor.
2. Submit it and call `dma_async_issue_pending()`.
3. Instead of sleeping on a completion, **poll** the status and keep working:

```c
dma_async_issue_pending(chan);

while (dma_async_is_tx_complete(chan, cookie, NULL, NULL) != DMA_COMPLETE) {
    if (time_after(jiffies, timeout))
        break;              /* safety net */
    counter++;              /* stands in for useful work */
    cond_resched();
}
```

4. Print how many loop iterations the CPU completed during the transfer.

### Two ways to wait for DMA

| | Completion (Examples 1 to 4) | Polling (Example 5) |
|---|---|---|
| Mechanism | Callback + `wait_for_completion_timeout()` | Loop on `dma_async_is_tx_complete()` |
| CPU while waiting | Sleeps, other tasks run | Runs your own code |
| Typical use | Most drivers | Demos, very short transfers, work that must continue |
| Needs callback | Yes | No |

> `DMA_PREP_INTERRUPT` is still required in the prepare call, even without a callback. Without it the engine may never report completion and the loop would only end at the timeout.

---

## 11. Beyond memcpy: Slave and Cyclic DMA (Preview)

Memory-to-memory is the simplest case. Most drivers use DMA to talk to a **peripheral**. These two modes need real hardware (a peripheral FIFO and a Device Tree entry), so this section is a **preview of the API**, not a runnable demo.

### 11.1 Slave DMA (memory <-> peripheral FIFO)

The peripheral side is called the *slave*. The DMA channel is not found by capability mask, but by name from the Device Tree.

Device Tree (values are board specific):

```dts
&my_peripheral {
    dmas = <&dma 6>;          /* controller, request line number */
    dma-names = "tx";
};
```

Driver:

```c
struct dma_slave_config cfg = {
    .direction      = DMA_MEM_TO_DEV,
    .dst_addr       = fifo_bus_addr,                 /* peripheral FIFO register */
    .dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES,
    .dst_maxburst   = 4,
};

chan = dma_request_chan(&pdev->dev, "tx");           /* returns ERR_PTR on failure */
if (IS_ERR(chan))
    return PTR_ERR(chan);

dmaengine_slave_config(chan, &cfg);

desc = dmaengine_prep_slave_single(chan, buf_dma, len, DMA_MEM_TO_DEV,
                                   DMA_PREP_INTERRUPT | DMA_CTRL_ACK);
/* callback, dmaengine_submit(), dma_async_issue_pending(): same as memcpy */
```

| Difference from memcpy | Slave DMA |
|------------------------|-----------|
| Channel request | `dma_request_chan(dev, "name")` with `dmas` / `dma-names` in the Device Tree |
| Extra setup | `dmaengine_slave_config()`: FIFO address, bus width, burst size |
| Prepare call | `dmaengine_prep_slave_single()` or `dmaengine_prep_slave_sg()` |
| Pacing | The peripheral's request line controls the speed |
| Direction | `DMA_MEM_TO_DEV` or `DMA_DEV_TO_MEM` |

Submit, start, completion and cleanup are identical to what you already know.

### 11.2 Cyclic DMA

A cyclic transfer loops over one buffer forever and calls the callback at the end of every **period**. It is used for audio and other continuous streams.

```c
desc = dmaengine_prep_dma_cyclic(chan, buf_dma, buf_len, period_len,
                                 DMA_MEM_TO_DEV, DMA_PREP_INTERRUPT);
desc->callback = period_elapsed;      /* called once per period */
dmaengine_submit(desc);
dma_async_issue_pending(chan);
/* ... runs until you stop it ... */
dmaengine_terminate_sync(chan);
```

```
|<------------------------ buf_len ------------------------>|
|   period 0   |   period 1   |   period 2   |   period 3   | ... wraps back to period 0
        ↑             ↑               ↑             ↑                    
     callback      callback        callback      callback
```

> Cyclic mode without a peripheral setting the pace would run at full memory speed and flood the system with callbacks. That is why it is only previewed here.

### Which mode for which job

| Need | Use |
|------|-----|
| Copy RAM to RAM | `DMA_MEMCPY` + `dmaengine_prep_dma_memcpy()` |
| Several buffers in one transfer | Scatterlist + one descriptor per segment (or `dmaengine_prep_slave_sg()` for peripherals) |
| One block to or from a peripheral | `DMA_SLAVE` + `dmaengine_prep_slave_single()` |
| Continuous stream (audio, ADC) | `DMA_CYCLIC` + `dmaengine_prep_dma_cyclic()` |

---

## 12. Common Mistakes

| Mistake | Symptom | Fix |
|---------|---------|-----|
| Requesting `DMA_SLAVE` instead of `DMA_MEMCPY` | No channel, or the wrong kind of channel | Use `dma_cap_set(DMA_MEMCPY, mask)` |
| OR-ing two capabilities in one `dma_cap_set()` call | Wrong bit set | One `dma_cap_set()` call per capability |
| Passing `DMA_MEM_TO_MEM` as the last argument of `dmaengine_prep_dma_memcpy()` | Callback never fires, timeout | That argument is **flags**: use `DMA_PREP_INTERRUPT \| DMA_CTRL_ACK` |
| Overwriting the timeout error with the next status check | Timeout reported as success or vice versa | Use a separate return variable and `goto` on error |
| Not checking `dma_alloc_coherent()` for `NULL` | Oops | Check every allocation |
| Not calling `dma_async_issue_pending()` | Nothing happens | Submit alone does not start the transfer |
| Reading a streaming buffer before `dma_unmap_single()` | Stale data | Unmap (or sync) first |
| Freeing buffers while the channel may still run | Memory corruption | `dmaengine_terminate_sync()` first |
| Returning `0` from `init` after a failure | `insmod` looks successful | Return the error code |
| Unmapping a scatterlist with the returned `nents` | Leaked or corrupted mappings | `dma_unmap_sg()` takes the **original** entry count |
| Not checking `dma_map_sg()` for `0` | Transfer from unmapped memory | `0` means failure |
| Polling for completion without `DMA_PREP_INTERRUPT` | Loop runs until the timeout | Always set the flag, even without a callback |
| Sleeping inside the callback | Kernel warning / hang | Only `complete()` or non-sleeping work |
| Mapping a large plain `kmalloc()` buffer (over 256 KB) | `swiotlb buffer is full`, `insmod` fails with `-EIO` | Allocate with `GFP_DMA`, use `dma_alloc_coherent()`, or split the transfer ([see 4.6](#46-addressing-limits-and-bounce-buffers-swiotlb)) |

---

## 13. Build and Test

### Build

The `Makefile` builds one example at a time. Set `project_name` on line 1 to the example you want to test:

```make
# one of: dma_memcpy_basic, dma_memcpy_streaming, dma_vs_cpu, dma_sg_memcpy, dma_overlap
project_name := dma_memcpy_basic
```

Then:

```bash
make            # build (output goes to build/)
make load       # insmod the module
dmesg           # read the result
make unload     # rmmod the module
make clean      # remove build files
```

### Check that a memcpy channel exists

```bash
ls /sys/class/dma/
```

You should see entries such as `dma0chan0`. If the directory is empty, the DMA controller driver is not active (see Troubleshooting).

### Example 1

Expected output:

```
dma_memcpy_basic - Init
dma_memcpy_basic - Before: src_buf[0] = 0x12, dst_buf[0] = 0x0
dma_memcpy_basic - After: dst_buf[0] = 0x12
dma_memcpy_basic - Buffers match, DMA copy OK
```

After unload:

```
dma_memcpy_basic - Goodbye, Kernel
```

### Example 2

Expected output:

```
dma_memcpy_streaming - Init
dma_memcpy_streaming - Buffers match, DMA copy OK
```

### Example 3

Output from a Raspberry Pi 4 run (the numbers depend on your board):

```
dma_vs_cpu - Init (size = 1048576 bytes, loops = 100)
dma_vs_cpu - CPU memcpy: 508120 ns per copy
dma_vs_cpu - DMA memcpy: 34000560 ns per copy
```

### Example 4

Expected output:

```
dma_sg_memcpy - Init
dma_sg_memcpy - Segment 0 OK (0x11)
dma_sg_memcpy - Segment 1 OK (0x22)
dma_sg_memcpy - Segment 2 OK (0x33)
dma_sg_memcpy - Segment 3 OK (0x44)
```

### Example 5

Output from a Raspberry Pi 4 run (the numbers depend on your board):

```
dma_overlap - Init (size = 524288 bytes)
dma_overlap - Copy OK
dma_overlap - DMA took 17976809 ns, CPU loop ran 61952 times meanwhile
```

---

## 14. Troubleshooting

| Problem | Likely cause | What to do |
|---------|--------------|------------|
| `insmod` fails with `No such device` (`-ENODEV`) | No `DMA_MEMCPY` channel registered | Check `ls /sys/class/dma/`; make sure the BCM2835 DMA driver is enabled in your kernel config |
| `Timeout!` | Callback never fired | Check the prep flags include `DMA_PREP_INTERRUPT`; check `dmesg` for controller errors |
| `Buffers DIFFER` | Wrong addresses or ownership | Use the `dma_addr_t` values for DMA and the pointers for the CPU; unmap before reading |
| `Source/Destination mapping failed` | Buffer not DMA-able | Use `kmalloc()`, never stack or `vmalloc()` memory; for large buffers add `GFP_DMA` ([see 4.6](#46-addressing-limits-and-bounce-buffers-swiotlb)) |
| `insmod: Unknown symbol` or build error | Missing headers | Install kernel headers matching `uname -r` |
| Module fails to load after a previous failure | Channel still held | Reboot, or fix cleanup so `dma_release_channel()` always runs |
| `swiotlb buffer is full (sz: ...)` in `dmesg` | Buffer is outside the controller's reach and larger than one bounce mapping (256 KB) | Add `GFP_DMA` to the `kmalloc()`, or use smaller transfers or coherent memory ([see 4.6](#46-addressing-limits-and-bounce-buffers-swiotlb)) |

---

## 15. Summary

### What this tutorial taught

| # | Topic | Key API |
|---|-------|---------|
| 1 | Requesting a DMA channel (`DMA_MEMCPY`) | `dma_request_channel()` |
| 2 | Allocating DMA-safe memory (coherent) | `dma_alloc_coherent()` |
| 3 | Mapping existing memory (streaming) | `dma_map_single()`, `dma_mapping_error()` |
| 4 | Preparing a memcpy descriptor | `dmaengine_prep_dma_memcpy()` |
| 5 | Submitting and starting the transfer | `dmaengine_submit()`, `dma_async_issue_pending()` |
| 6 | Completion handling | callback + `complete()`, `wait_for_completion_timeout()` |
| 7 | Verifying success | `dma_async_is_tx_complete()`, `memcmp()` |
| 8 | Cleanup | `dmaengine_terminate_sync()`, `dma_free_coherent()`, `dma_release_channel()` |
| 9 | Scatter-gather mapping | `sg_init_table()`, `dma_map_sg()`, `for_each_sg()` |
| 10 | Polling instead of waiting | `dma_async_is_tx_complete()` in a loop |
| 11 | Addressing limits (swiotlb) | `GFP_DMA`, `dma_max_mapping_size()` |
| 12 | Slave and cyclic DMA (preview) | `dma_request_chan()`, `dmaengine_slave_config()`, `dmaengine_prep_dma_cyclic()` |

### Examples at a glance

| Example | Memory type | Main idea |
|---------|-------------|-----------|
| 1 | Coherent | Full DMA lifecycle in the simplest form |
| 2 | Streaming | Buffer ownership: map and unmap |
| 3 | Streaming (`GFP_DMA`) | Measuring DMA against `memcpy()` |
| 4 | Streaming + scatterlist | Several buffers, one `issue_pending` |
| 5 | Streaming (`GFP_DMA`) | CPU runs while DMA copies |

### Key takeaways

1. DMA moves data without the CPU copying each word, but setup is not free.
2. The DMA engine needs **bus addresses**, never kernel pointers.
3. Coherent memory is simple, streaming memory is fast for the CPU: choose by lifetime and access pattern.
4. Submitting a descriptor does not start it. `dma_async_issue_pending()` does.
5. The last argument of `dmaengine_prep_dma_memcpy()` is a flags word.
6. Always stop the channel before freeing buffers.
7. Submit several descriptors, then start them all with one `dma_async_issue_pending()`.
8. The controller can only reach part of RAM (lowest 1 GB on Pi 4). Large `kmalloc()` buffers need `GFP_DMA`, or the mapping falls back to swiotlb bouncing and fails above 256 KB.
9. Slave DMA adds a peripheral: channel by name from the Device Tree, plus `dmaengine_slave_config()`.

---

## 16. References

- [DMAEngine documentation](https://www.kernel.org/doc/html/next/driver-api/dmaengine/index.html)
- Kernel documentation, [Documentation/driver-api/dmaengine/client.rst](https://www.kernel.org/doc/Documentation/driver-api/dmaengine/client.rst): the DMA client API
- Kernel documentation, [Documentation/driver-api/dmaengine/provider.rst](https://www.kernel.org/doc/Documentation/driver-api/dmaengine/provider.rst): how controller drivers work
- Kernel documentation, [Documentation/core-api/dma-api.rst](https://www.kernel.org/doc/Documentation/core-api/dma-api.rst): the DMA mapping API
- Kernel documentation, [Documentation/core-api/dma-api-howto.rst](https://www.kernel.org/doc/Documentation/core-api/dma-api-howto.rst): DMA API guide
- Kernel header: [include/linux/dmaengine.h](https://elixir.bootlin.com/linux/v7.0.8/source/include/linux/dmaengine.h)
- Raspberry Pi DMA controller driver: [drivers/dma/bcm2835-dma.c](https://github.com/raspberrypi/linux/blob/rpi-6.18.y/drivers/dma/bcm2835-dma.c)