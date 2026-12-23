# OpenIPC GM8126 first stage — warm test on silicon

Test of OpenIPC's open-source replacement for nsboot + BurnIn
(`OpenIPC/u-boot` branch `grainmedia/gm8126`, `board/grainmedia/nsboot-gm8126`)
on the real TV-IP862IC, **without writing flash**: the loader is loaded into the
MCP100 SRAM from the vendor U-Boot (`loads` over serial) and entered with
`go 0x94300000`. It then reads the stock kernel from SPI flash and boots it.

## Results

- **TEST3** (DDR left as the vendor set it): booted the stock 2.6.28 kernel and
  rootfs to a shell — [test3-boot.log](test3-boot.log) (MAC redacted).
- **TEST4** (TEST3 + upstream `ddr_init()` re-run warm with the "fast" table,
  then `ddr_test()`): also booted to a shell — [test4-boot.log](test4-boot.log),
  [test4-vs-test3.diff](test4-vs-test3.diff).
- TEST1/TEST2 hung right after the banner. That was the stack bug below, not
  DDR re-init.
- **TEST5** (2026-12-21, upstream `nsboot-gm8126` at `c49594ca` plus test code:
  [test5-vs-upstream.diff](test5-vs-upstream.diff)): the PLL1 frequency
  change a cold boot makes on this camera. The straps read `jpset` `0xDC`, so
  `jpset[0]` = 0 and PLL1 powers up at 800 MHz in `cpuxx_mode` `0x1A8`. Steps:

  1. `ddr_init()` + `ddr_test()`;
  2. `fcs_to()` (the same sequence as `clocks()`) to the power-on ratio mode;
  3. the **unchanged** upstream `clocks()`;
  4. the stock kernel booted as in TEST3.

  Loaded with TFTP from the vendor U-Boot to 0x94300000, with CRC checked.

  | Step | PLL1CR read back | `cpuxx_mode` | DDR test |
  |---|---|---|---|
  | entry (vendor-set) | `de606502` | `0x1BC` | ok |
  | after the pre-step | `d4606502` | `0x1A8` | ok |
  | after `clocks()` (no bit 31) | `de606502` | `0x1BC` | ok |

  PLL2CR stayed `31b7` (540 MHz). The stock kernel decompressed and booted, and
  its web UI answered. So OpenIPC's frequency change works on this board from
  its cold state, without bit 31 (see OpenIPC/u-boot#409). Log:
  `\\geoduck\ryan\trendnet-camera\private\nsboot-test5-2026-12-21.log`.

Validated on silicon: UART output, `ddr_init()` sequence/table (warm), SPI
controller/pin setup and 0x03 reads, and the hand-off to an image in DDR.
[reboot2uboot.py](reboot2uboot.py) gets from the stock Linux shell to the U-Boot
prompt without a power cycle (`reboot`, then ESC at BurnIn).
[vendor-boot-to-uboot.log](vendor-boot-to-uboot.log) shows the vendor clocks
(PLL2 540 MHz).

## Changes vs upstream ([vs-upstream.diff](vs-upstream.diff))

| Change                                                                                      | Why                                                                                                                                |
| ------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| **Stacks moved to 0x9430A000 / 0x94309000** (24 Nov source: 0x94308000 / 0x94307000; already fixed upstream in 7d8dbcd9, OpenIPC/u-boot#273) | **0x94306000–0x94307FFF does not hold writes** ([sram-probe.log](sram-probe.log)); the first `puts()` returned through garbage `lr` |
| UART divisor 3 (38400)                                                                      | match vendor console                                                                                                               |
| `ddr_init()` skipped (TEST2/3 only; TEST4 runs it)                                          | isolate SPI/hand-off first                                                                                                         |
| `clocks()` skipped                                                                          | keep vendor PLL2 540 MHz — BurnIn sets 594 MHz only on 1080P chip IDs (0x812621x0/0x812622x0 masked); this chip is 0x81262210  |
| Reads Linux address from system header +0x14, word-swaps header+body, loads to 0x04000000 | vendor images are stored 32-bit word-reversed; boot the stock kernel like BurnIn                                                  |

SRAM probe (U-Boot `mw`/`md`, warm): 0x94300000–0x94305FFF and
0x94308000–0x94309FFF are writable; 0x94306000–0x94307FFF read back noise. The
vendor nsboot itself uses `sp = 0x9430A000`. Not yet checked cold (mask ROM →
loader), but the upstream stack location should be treated as suspect on real
hardware.

## Mask ROM

Readable after remap at 0x10000000 (AHBC slave 4), 32 KiB, mirrored every
0x8000; dumped with a `devmem` loop from the stock Linux shell (`/dev/mem`
`read()` refuses non-RAM). Kept private (vendor code):
`\\geoduck\ryan\trendnet-camera\private\maskrom\gm8126-maskrom-0x10000000-32k.bin`
(md5 6970aa8af1871bcc9184136e191785cc). Findings are summarised in
[../openipc-ipctool-321-nsboot-silicon.md](../openipc-ipctool-321-nsboot-silicon.md):
fixed 0x5000-byte load from 0x1100 to 0x94300000, no checksum, no DDR init on
the normal path, straps in PMU 0x04 (bits 7:6 = 01 → USB mass-storage firmware
update mode via EDP_LINKLED; also entered on a bad system header).

## Not covered

DDR init from cold, PLL/clock change (FCS + WFI), AHB remap from reset, and
mask-ROM loading of the image — these still need a cold boot (emulator, or real
flash with an SPI programmer as fallback).

## Reproduce

1. Serial 38400 8N1; power on, ESC at BurnIn, stop U-Boot countdown, close terminal.
2. Build in this directory: `make CROSS_COMPILE=arm-linux-gnueabi-`, then
   `arm-linux-gnueabi-objcopy -O srec --srec-forceS3 nsboot.elf nsboot3.srec`.
3. `python load3.py` (loads S-records, checks `crc32` against the local file),
   then `python go3.py` (runs `go 0x94300000`, captures console).

Never `saveenv` in this U-Boot (its env offset 0x6E0000 is inside the kernel).

