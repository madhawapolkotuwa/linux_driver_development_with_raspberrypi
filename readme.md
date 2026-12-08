<div align="center">

# Linux Device Driver Development with Raspberry Pi

**A hands-on video tutorial series: write real Linux kernel drivers, step by step, on a Raspberry Pi.**

[![YouTube Playlist](https://img.shields.io/badge/YouTube-Playlist-FF0000?logo=youtube&logoColor=white)](https://youtube.com/playlist?list=PLIvrmKOVsPDEGTTmWruIiLE4WHCQ8o2UZ)
[![Platform](https://img.shields.io/badge/Platform-Raspberry%20Pi%204-C51A4A?logo=raspberrypi&logoColor=white)](#-requirements)
[![OS](https://img.shields.io/badge/OS-Raspberry%20Pi%20OS%2064--bit-A22846)](#-requirements)
[![Language](https://img.shields.io/badge/Language-C-00599C?logo=c&logoColor=white)](#)
[![Episodes](https://img.shields.io/badge/Episodes-33%20%2F%2040-brightgreen)](#-tutorial-roadmap)
[![GitHub stars](https://img.shields.io/github/stars/madhawapolkotuwa/linux_driver_development_with_raspberrypi?style=social)](https://github.com/madhawapolkotuwa/linux_driver_development_with_raspberrypi/stargazers)

[▶ Watch on YouTube](https://youtube.com/playlist?list=PLIvrmKOVsPDEGTTmWruIiLE4WHCQ8o2UZ) •
[Roadmap](#-tutorial-roadmap) •
[Quick Start](#-quick-start) •
[Requirements](#-requirements) •
[References](#-references)

</div>

---

## 📖 About

This repository contains the source code and notes for the **MPCoding _Linux Device Driver Development with Raspberry Pi_** YouTube series.

Each episode has its own folder with:

- a **README** that explains the theory, step by step, with diagrams and tables
- **complete, buildable kernel modules** (and user-space test programs where needed)
- a **Makefile** to build, load and unload the module on the Pi
- a **link to the video** that walks through the code and runs it on real hardware

The series starts from a "hello world" module and builds up to I2C/SPI drivers, the Device Tree, Regmap, DMA and a complete final project.

### Who is this for?

- Embedded and Linux developers who want to move from user space into the kernel
- Students learning operating systems and driver development
- Anyone with a Raspberry Pi who wants to talk to hardware the way the kernel does

**You should know:** C programming and basic Linux command-line use. No prior kernel experience is needed.

---

## 🧰 Requirements

### Hardware

| Item | Used in |
|------|---------|
| Raspberry Pi 4 (any RAM size) | All episodes |
| microSD card (16 GB or more) | All episodes |
| LEDs, push buttons, resistors, breadboard | GPIO, interrupts, Device Tree GPIO |
| BMP180 pressure/temperature sensor (I2C) | I2C, Device Tree I2C, Regmap |
| SPI device or loopback wire (MOSI ↔ MISO) | SPI, Regmap |

> Most examples also work on other Raspberry Pi models. Addresses, overlays and DMA limits can differ, so check the notes in each episode.

### Software

- Raspberry Pi OS **64-bit**
- Kernel headers that match the running kernel
- `build-essential` (gcc, make), `device-tree-compiler` for the Device Tree episodes
- SSH + VS Code Remote (optional, but used in the videos)

Full setup steps: **[04 · Raspberry Pi Setup](04_raspberry_pi_setup/)**

---

## 🚀 Quick Start

On the Raspberry Pi:

```bash
# 1. Install the tools and kernel headers
sudo apt update && sudo apt upgrade -y
sudo apt install -y raspberrypi-kernel-headers build-essential device-tree-compiler
sudo reboot

# 2. Clone the repository
git clone https://github.com/madhawapolkotuwa/linux_driver_development_with_raspberrypi.git
cd linux_driver_development_with_raspberrypi

# 3. Build and run the first module
cd 05_first_kernel_module/01_hello
make
sudo insmod hello.ko
dmesg | tail
sudo rmmod hello
```

Newer episodes (for example [33_dma_basics](33_dma_basics/)) use a Makefile with helper targets. You pick the example on line 1 (`project_name := ...`), then:

```bash
make          # build (output goes to build/)
make load     # insmod
dmesg         # check the kernel log
make unload   # rmmod
make clean
```

> ⚠️ **Kernel code runs with full privileges.** A bug can freeze or crash the system. Use a Pi that is dedicated to development, and keep your work backed up.

---

## 🗺 Tutorial Roadmap

**Legend:** ▶ video published  •  🚧 code ready, video in progress  •  🔜 planned

### Section 0 · Introduction & Preparation

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 1–3 | [Introduction to the Series](00_introduction/) | Series overview, tools and requirements, kernel architecture, user space vs kernel space, driver overview | [▶ Watch](https://www.youtube.com/watch?v=ST6lB8ytGTI) |

### Section 1 · Raspberry Pi Setup & Development Environment

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 4 | [Raspberry Pi Setup](04_raspberry_pi_setup/) | Raspberry Pi OS 64-bit, SSH, kernel headers, directory layout | [▶ Watch](https://www.youtube.com/watch?v=K70lX9b4R1I) |
| 5 | [First Kernel Module](05_first_kernel_module/01_hello/) | `hello.ko`, Makefile, `insmod` / `rmmod` / `modinfo` | [▶ Watch](https://www.youtube.com/watch?v=wmIiV0yABsM) |
| 5.1 | [Kernel Log Levels](05_first_kernel_module/02_log_levels/) | `printk` levels, `pr_*` macros | [▶ Watch](https://www.youtube.com/watch?v=1evG7BnXnqk) |

### Section 2 · Character Device Driver Foundations

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 6 | [Character Device Driver Basics](06_character_device_driver/) | Device files, major/minor numbers, `cdev_init` / `cdev_add`, `mknod` vs udev | [▶ Part 1](https://www.youtube.com/watch?v=MZDzAPh2DhA) • [▶ Part 2](https://www.youtube.com/watch?v=9B-jT8QIVy8) |
| 7 | [File Operations Deep Dive](07_file_cdev_fops/) | `open` / `release` / `read` / `write`, `copy_to_user`, `file->private_data` | [▶ Part 1](https://www.youtube.com/watch?v=zDhz6XhUZ9A) • [▶ Part 2](https://www.youtube.com/watch?v=UqJ1F9-83rA) |
| 8 | [IOCTL Implementation](08_ioctl/) | Defining and handling IOCTL commands, user-space test app | [▶ Watch](https://www.youtube.com/watch?v=EvgRY-rU4jQ) |
| 9 | [Memory Allocation](09_memory_alloc/) | `kmalloc`, `kzalloc`, `vmalloc`, GFP flags, slab allocator | [▶ Watch](https://www.youtube.com/watch?v=EOFFbRfHxlQ) |
| 10 | [Kernel Linked Lists](10_linked_list/) | `list_head`, add / iterate / delete, lists in drivers | [▶ Watch](https://www.youtube.com/watch?v=FOJ0vXf2Qhw) |

### Section 3 · GPIO, Interrupts & Timers

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 11 | [GPIO Control](11_gpio_ctrl/) | Request / release GPIO, set / get state | [▶ Watch](https://www.youtube.com/watch?v=wSmjAxeJr34) |
| 12 | [GPIO Interrupt Handling](12_gpio_irq/) | `request_irq`, IRQ numbers, debouncing, top vs bottom half | [▶ Watch](https://www.youtube.com/watch?v=hVp2e-uTYMs) |
| 13 | [High-Resolution Timers](13_hrtimer/) | One-shot and periodic `hrtimer` | [▶ Watch](https://www.youtube.com/watch?v=tVhyrcJaXkI) |

### Section 4 · I2C & SPI Drivers

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 14 | [I2C Subsystem Basics](14_i2c_subsystem_basics/) | I2C architecture, client / adapter / driver, registering a driver | [▶ Watch](https://www.youtube.com/watch?v=r5IYB4xjk2o) |
| 15 | [BMP180 Sensor Driver](15_bmp180_i2c_sensor/) | Register access, calibration, temperature and pressure, user-space interface | [▶ Watch](https://www.youtube.com/watch?v=PO8QOPt3g10) |
| 16 | [SPI Subsystem Basics](16_spi_subsytem_basics/) | SPI architecture, full-duplex transfers, `spi_message` / `spi_transfer` | [▶ Watch](https://www.youtube.com/watch?v=W7CJ3Fz--Ws) |

### Section 5 · Concurrency & Synchronization

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 17 | [Kernel Threads](17_kernel_threads/) | Creating, running and stopping `kthread`s | [▶ Watch](https://www.youtube.com/watch?v=BBMvdqaV2F8) |
| 18 | [Wait Queues, Poll & Fasync](18_wait_queue_poll_fasync/) | [Busy wait & wait queues](18_wait_queue_poll_fasync/02_wait_queue/), [`poll` / `select`](18_wait_queue_poll_fasync/03_poll_select/), [`fasync`](18_wait_queue_poll_fasync/04_fasync/) | [▶ 1](https://www.youtube.com/watch?v=q2r0_LYCYvc) • [▶ 2](https://www.youtube.com/watch?v=PlkS1O_GekE) • [▶ 3](https://www.youtube.com/watch?v=bR2qCrmzH-o) |
| 19 | [Kernel Synchronization](19_kernel_synchronization/) | [Mutex](19_kernel_synchronization/01_mutex/), [spinlock](19_kernel_synchronization/02_spinlock/), [completion](19_kernel_synchronization/03_completion/), [when to use which](19_kernel_synchronization/When_to_use_which/) | [▶ 1](https://www.youtube.com/watch?v=LYRlDIB_Tlw) • [▶ 2](https://www.youtube.com/watch?v=tYRFo7ZgJxQ) • [▶ 3](https://www.youtube.com/watch?v=jaLk6viee7g) |
| 20 | [Workqueues & Bottom Halves](20_workqueue_and_bottom_halves/) | Deferred work, system vs dedicated workqueues, tasklets | [▶ Watch](https://www.youtube.com/watch?v=tRA5ZTiCCU8) |

### Section 6 · Linux Device Model & Sysfs

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 21 | [Linux Device Model](21_linux_device_module/) | Devices, drivers, buses, classes, probe / remove, uevents | [▶ Watch](https://www.youtube.com/watch?v=pB6NKmid8A4) |
| 22 | [Sysfs Interface](22_sysfs/) | Device attributes, creating sysfs files, `/sys/class` | [▶ Watch](https://www.youtube.com/watch?v=f3SQ9qnsL3s) |
| 23 | [Debugfs](23_debugfs/) | debugfs entries, live inspection of driver variables | [▶ Watch](https://www.youtube.com/watch?v=DcJwAmhwFGQ) |

### Section 7 · Device Tree & Raspberry Pi Overlays

| # | Topic | What you learn | Video |
|---|-------|----------------|-------|
| 24 | [Device Tree Introduction](24_device_tree_intro/) | Why DT exists, `.dts` / `.dtsi`, `compatible`, `reg`, `status` | [▶ Watch](https://www.youtube.com/watch?v=_kgXgLwQymo) |
| 25 | [Device Tree Overlays](25_device_tree_overlay/) | Overlay structure, adding nodes, applying overlays | [▶ Watch](https://www.youtube.com/watch?v=kYs5COiMf6M) |
| 26 | [Device Tree: GPIO](26_dt_gpio/) | LED / button nodes, binding to a driver, GPIO from DT | [▶ Watch](https://www.youtube.com/watch?v=Klkup3wPgI8) |
| 27 | [Device Tree: I2C Device](27_dt_i2c/) | BMP180 in DT, custom `compatible`, configuration from DT | [▶ Watch](https://www.youtube.com/watch?v=6cUBXAYrzRg) |
| 28 | [Platform Driver](28_platform_driver/) | Platform bus, `platform_device` vs `platform_driver` | [▶ Watch](https://www.youtube.com/watch?v=jEQZWOrx8v0) |
| 29 | [Pin Control & Pinmux](29_pinmux/) | Pin configuration in DT, alternate functions | [▶ Watch](https://www.youtube.com/watch?v=h9DxOG50sAk) |
| 30 | [OF (Open Firmware) Parsing](30_of_parsing/) | DT helper APIs: strings, integers, GPIOs | [▶ Watch](https://www.youtube.com/watch?v=K1qPtZPCLPY) |

### Section 8 · Advanced Topics

| # | Topic | What you learn | Video |
|---|-------|----------------|--------|
| 31 | [Misc Device Driver](31_misc_devices/) | Easiest way to create `/dev/mydevice`, misc vs char device | [▶ Watch](https://www.youtube.com/watch?v=31haM9OFkrA) |
| 32 | [Regmap API](32_ragmap_api/) | Register maps for I2C / SPI chips, cache and sync | [▶ Watch](https://www.youtube.com/watch?v=YkmLAkPQypU) |
| 33 | [DMA Engine Basics & DMA memcpy](33_dma_basics/) | DMA vs CPU copy, coherent vs streaming mapping, scatter-gather, swiotlb & `GFP_DMA` | [▶ Watch](https://youtu.be/9kln9WYqdVs) |
| 34 | Accessing Files from Kernel (Safely) | `filp_open`, `kernel_read` / `kernel_write`, limitations | 🚧 Video coming soon |
| 35 | Memory Mapping (`mmap`) | Exposing kernel buffers to user space, page faults | 🔜 Planned |
| 36 | Industrial I/O (IIO) Framework | When to use IIO, creating an IIO device, ADC-style data | 🔜 Planned |
| 37 | Sending Signals to User Space | Real-time signals, IRQ → signal to an application | 🔜 Planned |

### Section 9 · Serial Drivers

| # | Topic | What you learn | Video |
|---|-------|----------------|--------|
| 38 | UART (Serial) Driver | UART on the Pi, a minimal UART driver, `termios` | 🔜 Planned |

### Section 10 · Final Project

| # | Topic | What you learn | Video |
|---|-------|----------------|--------|
| 39 | Complete Raspberry Pi Driver Project | DT overlay + char device with IOCTL + sysfs + GPIO / IRQ / poll + hrtimer + I2C or SPI + debugfs + user-space test app | 🔜 Planned |
| 40 | Packaging & Publishing | Versioning, DKMS, GitHub best practices, module packaging | 🔜 Planned |

---

## 📁 Repository Structure

```text
linux_driver_development_with_raspberrypi/
├── 00_introduction/          # series overview (slides)
├── 04_raspberry_pi_setup/    # environment setup
├── 05_first_kernel_module/   # one folder per episode ...
│   ├── 01_hello/
│   └── 02_log_levels/
├── ...
└── 33_dma_basics/
    ├── readme.md             # theory + step-by-step explanation
    ├── Makefile              # build / load / unload
    └── src/                  # kernel module sources
```

Folder numbers match the episode numbers in the roadmap.

---

## 📚 References

- **Linux Device Drivers, 3rd Edition**: Corbet, Rubini and Kroah-Hartman ([free online](https://lwn.net/Kernel/LDD3/))
- [The Linux kernel documentation](https://docs.kernel.org/): driver API, core API, Device Tree
- [Bootlin Elixir](https://elixir.bootlin.com/linux/latest/source): browse and search the kernel source
- [Raspberry Pi Linux kernel](https://github.com/raspberrypi/linux) and [Raspberry Pi documentation](https://www.raspberrypi.com/documentation/)

---

## 🤝 Contributing & Feedback

Found a bug, a typo, or code that doesn't build on your kernel version?

- Open an [issue](https://github.com/madhawapolkotuwa/linux_driver_development_with_raspberrypi/issues) with your Pi model, `uname -r` output and the `dmesg` log
- Pull requests with fixes are welcome
- Questions about a specific episode? Leave a comment on the YouTube video

---

## ⭐ Support the Series

If this series helps you, please:

- ⭐ **Star** this repository
- 🔔 **Subscribe** on [YouTube](https://youtube.com/playlist?list=PLIvrmKOVsPDEGTTmWruIiLE4WHCQ8o2UZ) for new episodes
- 📢 Share it with someone learning embedded Linux

---

<div align="center">

Made with ☕ and many kernel panics by **Madhawa Polkotuwa** · **MPCoding**

</div>
