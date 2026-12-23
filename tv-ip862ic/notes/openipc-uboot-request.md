**GM8126: three code requests (vendor boot, auto-flash guard, SD) and a PLL1 question**

Context: TV-IP862IC (GM8128, 16 MiB NOR), OpenIPC/ipctool#321. `gm8126_lite` now runs from RAM on it with SD (OpenIPC/linux#724) and SD DMA (patch in ipctool#321). There's no streamer or OV9710 ISP yet, so the camera still runs its vendor firmware day to day.

**Plan:** write `u-boot-gm8126-nor.bin` (0x0–0x3FFFF) and leave the vendor firmware where it is (kernel at 0xD6000, cramfs, product info at 0xEFE000, settings at 0xF00000). At install we'd also write our own environment at 0x40000, made with `mkenvimage`. It would network-boot an OpenIPC initramfs build with the flash read-only, fall back to the vendor firmware, and set a fixed `ethaddr`. Almost all of that is configuration, so we're only asking for the pieces that need code.

**1. A way to boot the vendor firmware.** The vendor images are stored with each 32-bit word byte-swapped. U-Boot has no command to swap a memory range back, and a `setexpr` loop over a 9.6 MiB kernel is far too slow. BurnIn's way, from the TRENDnet GPL source (`burnin_sdk1.1/burnin/code/00_main/00_main.c`, `boot_load_image()` and `boot_func()`):

- `linux_addr` is the system header's +0x14 (0xD6000 here);
- the image header magic is `0x805A474D`, with the size at +8;
- the body is read with its words swapped back and copied to **0x2800000**;
- it then jumps there with no arguments.

Your nsboot test build did the same (loading to 0x04000000) and booted the stock 2.6.28 kernel to a shell on this camera. A generic command, e.g. `swap32 <addr> <len>`, would be enough; we'd script the rest as `sf read; swap32; go 0x2800000`. A `bootvendor` that reads the header would work too. Which fits upstream better?

**2. A guard on automatic flashing.** Our environment never calls `fwrecovery`, but the built-in default does. If the saved environment is ever lost (bad CRC, `env default -a`), the defaults run:

- `bootflash` runs `fwrecovery` first;
- with `bootfail` set (no OpenIPC kernel at 0x50000), that runs `fwupd`, which TFTPs `firmware.bin.gm8126`;
- `fwwrite` then erases and writes 0x50000–0x7FFFFF, or `ur`/`uk` write rootfs and kernel.

With vendor firmware in that range, any TFTP server answering on the LAN overwrites it. After `bootlimit` boots, `altbootcmd` also `bootm`s whatever sits at 0x50000. Could `fwupd` skip flash that doesn't hold an OpenIPC layout, and `altbootcmd` check for a valid uImage before `bootm`?

**3. SD in U-Boot (lower priority).** MMC is off in `gm8126_config`. U-Boot's `ftsdc010_mci.c` already sets the app bit only after CMD55. The GM8126 differences we found in Linux:

- FIFO depth at +0x9C, since +0x44 is the MMC interrupt response time register;
- a card-detect sense that varies by board, so poll;
- no CMD48.

`srcmmc` / `fatload mmc 0` are already in the default environment.

**Question: PLL1 bit 31.** OpenIPC/u-boot#273 got the boot image cold-booting on an iZett HR-CB6430BP (same MX25L12845E). Its PLL1 finding is still open: the vendor sets bit 31 when the DDR clock is below 600 MHz, or else FCS never completes. Today's `nsboot-gm8126/main.c` writes `(444 << 22) | (3 << 20) | (3 << 12) | (80 << 3)` without it. On our camera `clocks()` returns early when warm, since PMU 0x30 already reads `0xDE606502` (your value shifted left by one), but a cold boot would take that path. Is the bit needed?

We can test anything you build from RAM on the camera, as before. A cold boot from flash we'd do once we have an SPI programmer as a fallback.
