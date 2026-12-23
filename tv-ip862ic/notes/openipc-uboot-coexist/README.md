# OpenIPC U-Boot that keeps the vendor firmware (2026-12-21, installed 2026-12-22)

Fork: [rggammon/u-boot `gm8126-coexist`](https://github.com/rggammon/u-boot/tree/gm8126-coexist)
(on OpenIPC's `openipc-grainmedia` at `c49594ca`, i.e. with u-boot#384), built with its
`build.sh gm8126` on geoduck-tools. Discussed in
[OpenIPC/u-boot#409](https://github.com/OpenIPC/u-boot/issues/409) (closed: booting vendor images is
out of scope for OpenIPC, so this stays a fork).

## Flash layout (installed 2026-12-22)

| Range | Contents |
| ----- | -------- |
| `0x00000` | System header (`GM8126`; bootm `0x8000`, **burn-in `0x6000`, U-Boot `0xA6000`, Linux `0xD6000`** as the vendor had them) |
| `0x01000` | OpenIPC nsboot (word-swapped for the mask ROM) |
| `0x08000`–`0x4A9B7` | This U-Boot |
| `0x60000`–`0x6FFFF` | Environment (64 KiB, one copy) |
| `0xA6000` | Vendor U-Boot 2008 (left, unused) |
| `0xD6000`… | Vendor kernel, varfs, PIB, settings, `/opt` — untouched |

The vendor nsboot and BurnIn (0x1000–0x58A93) are replaced; BurnIn's menu and SD rescue go with them.
Only `bootm` (+0x08) is read by our nsboot; the stock kernel builds its Loader/BurnIn/UBoot MTD
partitions from +0x0C/+0x10/+0x14, so those keep the vendor's values.

## Changes in the fork

- **`bootvendor [offset]`** (`board/grainmedia/gm8126/vendor.c`) boots the stock firmware the way
  BurnIn's `boot_load_image()`/`boot_func()` do:
  - reads the `0x805A474D` image header and the body (words swapped back) to 0x2800000;
  - **restores the PMU state BurnIn leaves and the stock kernel relies on** (below);
  - runs `cleanup_before_linux()` and jumps with r0–r2 = 0.

  `swap32 addr len` is the generic part of it.
- **`openipc/gm8126-coexist.env`** replaces OpenIPC's default environment (no `fwupd`/`fwrecovery`/
  `altbootcmd`/`bootlimit`):
  - `bootcmd` tries `boot_${b}` for each word of **`bootorder=mmc vendor`**;
  - `boot_mmc` boots OpenIPC from the SD card **only if `openipc/BOOT` exists** (`fatsize`), so the
    stock firmware is the default and a file on the card switches to OpenIPC;
  - `boot_net` (TFTP, initramfs, flash read-only) is there to run by hand.
- **SD in U-Boot**: `drivers/mmc/ftsdc010_mci.c` gets `ftsdc010_mmc_init_legacy()` (this build has no
  driver model); `board_mmc_init()` sets the SD pins, clocks and 100 MHz source as the Linux port does.
- **`gm8126-image.py`** keeps the vendor's burn-in, U-Boot and Linux addresses (0x6000, 0xA6000,
  0xD6000) in the system header; only bootm points at our U-Boot.
- **Environment at 0x60000**, in the erased tail of the vendor BurnIn slot (0x59000–0xA5FFF), so it
  could be written and checked while the camera still booted its vendor loader.

## What BurnIn sets that the stock kernel needs

PMU dumps: after BurnIn (vendor U-Boot prompt, [../pmu-after-burnin.txt](../pmu-after-burnin.txt)), what
OpenIPC's nsboot/U-Boot leave, and after the stock kernel (datasheet Table 4-3 for power-on values).
The stock kernel sets most of the PMU itself, but not:

- **SCR (0x6C) bit 19**: 1 at power-on, cleared by BurnIn. Left set, the kernel's FTMAC110 sends but
  **receives nothing** (no DHCP; bisected live with `devmem`).
- Divider 0 (0x70) `0x13244104`; divider 1 (0x74) bit 25 clear and SD divider 3; pin mux 0x50 bits
  15:14 and 0x60 bit 18 — BurnIn's values, restored too for fidelity.
- **GPIO0 pin 19 high** (an active-low reset; the vendor nsboot pulses it and leaves it an output,
  high). Stock's `watchDog` daemon writes GPIO0 direction `0x0058C040` without setting pin 19's level,
  so after OpenIPC's nsboot (data bit 0) it held the reset low and the board **hard-hung within
  seconds of `watchDog` starting**, then the hardware watchdog reset it: a boot loop at
  `Startting network`. The RAM simulation missed it because the vendor nsboot had run first. Found
  after flashing by booting stock with `rdinit=/bin/sh` (ATAGs written at 0x100, the kernel's
  `boot_params`), running the boot steps by hand, SysRq task dumps, and disassembling `watchDog` and
  the vendor nsboot. `bootvendor` now sets it (fork `97b770c7`).

Simulation from RAM: PMU reset to what OpenIPC's nsboot would leave (power-on values plus nsboot's
own), then our U-Boot and `run boot_vendor`. The stock firmware came up with **DHCP, web UI, video
(Home Assistant snapshots), pan/tilt (moved and returned, by snapshot), SD mount**. A second run
(2026-12-22) added **Wi-Fi, microphone and IR-cut**, checked with
[`tools/stock-checks.py`](../../tools/stock-checks.py) against a normal stock boot:

| Check | Normal stock boot | Cold-PMU simulation + `bootvendor` |
| ----- | ----------------- | ---------------------------------- |
| Wi-Fi (`wlansurvey.cgi`, RT5370 over USB) | 36–39 networks | 20 networks (count varies) |
| Microphone (`/audio/x-wav-ulaw.cgi`) | ~8.3 kB/s, live signal | ~8.3 kB/s, live signal |
| IR-cut forced day / night (`icr.cgi`) | filter in / grayscale | colour / grayscale; `auto` back to day, IR LEDs off |

(`ptdc.cgi get_pos` doesn't follow relative moves on this firmware.)

## RAM tests (from the vendor U-Boot, `go 0`)

[`tools/ouboot-ram.py`](../../tools/ouboot-ram.py): from stock (web reboot, ESC at BurnIn) or a running
OpenIPC to the vendor U-Boot; TFTP `u-boot.bin` to 0, CRC check, `go 0`, stop autoboot.
`--vendor-cmd` runs vendor U-Boot commands first (refuses `sf`/`saveenv`).

| Test | Result |
| ---- | ------ |
| `run boot_vendor` | stock firmware complete (ISP/OV9710, DHCP, rtspd, lighttpd, SD) |
| `run boot_net` | test-gm8126-321-2 over TFTP to `login:` |
| `boot` (old `net vendor`), server unreachable | `ARP Retry count exceeded` → `*** boot: vendor` → stock |
| SD in U-Boot | APPSD 480 MiB, 4-bit, 25 MHz; `mmc part`, `fatls` |
| `boot` (`mmc …`), files on card | `*** boot: mmc`, ~7 MiB/s, checksums OK, OpenIPC to `login:` |
| Cold-PMU simulation + `boot_vendor` | before the fix: no DHCP (RX 0); after: everything above works |
| `sf` write test at 0x90000 (free) | erase/write/read back identical, erased again; no write protection |
| Environment staged at 0x60000 | written and read back (CRC `2c23c612`); U-Boot loads it (`ethaddr` etc.) |
| `boot` with saved env, no flag | `*** boot: mmc` (skipped) → `*** boot: vendor` → stock |
| `boot` with a flag file present | `*** boot: mmc` → OpenIPC from SD to `login:` |

The SD card holds `openipc/uImage.gm8126` and `openipc/rootfs.cpio.uImage` (test-gm8126-321-2), no flag.

**Gotcha:** with the environment area blank, the shared OpenIPC layer saves a default environment on
first boot (`Saving Environment… Failed (-4)` here: the tool's Ctrl-C interrupted the erase). Once our
environment is written the area isn't blank and this stops.

**Gotcha:** the vendor U-Boot's `reset` hangs the camera (power cycle needed): in that state the
watchdog's clock is gated (PMU `0x3C` bit 15 `wdtoff` = 1, vendor value `0xfbbfadde`). To use the
watchdog from its prompt, ungate it first: `mw.l 0x9900003c 0xfbbf2dde`, then
`mw.l 0x99200004 0x1000; mw.l 0x99200008 0x5ab9; mw.l 0x9920000c 3`.

Not tested under `bootvendor`: audio output (speaker/line out).

Pan/tilt caveat: the pan mechanism was strained when the ball was pried open to solder the serial
leads, so imprecise or partial pan moves are likely mechanical, not a firmware or loader problem.

Private artifacts (MAC inside): `\\geoduck\ryan\trendnet-camera\private\uboot-coexist\env-tvip862ic.{txt,bin}`.
Logs: `\\geoduck\ryan\trendnet-camera\private\{ouboot-*,pmu-*,sf-write-test-*,env-stage-*}-2026-12-2*.log`.

## Install (done 2026-12-22)

Installed in three gated writes, each verified by read-back CRC before any reset:

| Step | Wrote | Result (CRC of 0x0–0x5FFFF) |
| ---- | ----- | --------------------------- |
| 1 | `0x0–0x5FFFF`: nsboot `d78adc20` + U-Boot `bdec307c` | `72b49853` — loader fine, stock boot-looped (GPIO0 pin 19, above) |
| 2 | `0x0–0xFFF` only: header with the vendor's burn-in/U-Boot fields | `e67a75b1` — partition table back to the vendor's; loop unchanged |
| 3 | `0x8000–0x5FFFF` only: U-Boot `97b770c7` (pin 19 fix) | `daaebd56` — **stock boots unassisted** |

Verified after step 3: `reset` boot and a **true cold power-on**, both `nsboot` → `DDR ok` →
`clocks de606502` → U-Boot (540/270/800 MHz) → `boot: mmc` (no flag) → `bootvendor` → stock with
`watchDog`, DHCP, `rtspd`, `rc.local start ok`; web UI, video, Wi-Fi scan, mic, IR-cut and pan/tilt
checked. OpenIPC also boots from the SD card through this loader. PIB and settings were checked
against the backup after the boot loops: intact (only NTP flags and runtime counters differ).
Logs: `\\geoduck\ryan\trendnet-camera\private\{flash-d78adc20,stall-debug,cold-boot}-2026-12-22.log`.

The original procedure, kept for reference (rollback image: the backup dump's first 0x60000 bytes,
CRC `05d5296e`). From the RAM U-Boot:

1. **Gate A:** `sf read` 0x0–0x5FFFF and `crc32` it; must be `05d5296e` (flash = backup), else stop;
2. TFTP the image to RAM, check CRC `d3b2cf69`;
3. `sf erase 0x0 0x60000`; `sf write <ram> 0x0 0x429b8`;
4. **Gate B:** `sf read` back, `cmp.b`; CRC 0x60000 (env `2c23c612`) and the 0xD6000 header. On any
   mismatch rewrite (new image or rollback) and verify again — **no reset until a verify passes**;
5. power-cycle with serial logging from the first byte at 115200 (nsboot, U-Boot), then 38400 (stock).

nsboot's console tells where a cold boot stops: `OpenIPC GM8126 nsboot` (UART up, before DDR and
PLL), `DDR ok`, `clocks <PLL1CR>`, `U-Boot <size> bytes from <addr>`, `jump`; errors are
`DDR controller does not get ready`, `DDR test failed`, `SPI timed out`, `no image at <addr>`.
Warm run of this exact nsboot from SRAM (2026-12-22): `OpenIPC GM8126 nsboot` / `DDR ok` /
`clocks de606502` / `no image at 00006000` (vendor flash, as expected); log
`\\geoduck\ryan\trendnet-camera\private\nsboot-d78adc20-warm-2026-12-22.log`.

If it doesn't come up: SPI programmer, restoring the first 0x60000 bytes from the backup dump. Cold
boot is now proven on this board (mask ROM loading nsboot, AHB remap, DDR init and the PLL1 change).
