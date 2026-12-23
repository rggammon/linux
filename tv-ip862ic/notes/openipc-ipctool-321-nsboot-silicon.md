**OpenIPC's GM8126 first stage on real hardware: it boots, after one fix to where the stacks go**

I tested `board/grainmedia/nsboot-gm8126` (OpenIPC/u-boot `grainmedia/gm8126`) on the TV-IP862IC, running it from RAM only. Nothing was written to flash. The vendor U-Boot (ESC at BurnIn) `loads` it into the MCP100 SRAM at 0x94300000, then `go 0x94300000`. To make it boot the camera's own kernel I patched it to:
- use UART divisor 3 (38400, the vendor console speed)
- skip `clocks()`
- read the Linux address from system header +0x14
- word-swap the vendor image (header + body), load it to 0x04000000 and jump to it

Results:
- **TEST3** (DDR left as the vendor set it up): booted the stock 2.6.28 kernel and rootfs to the BusyBox shell.
- **TEST4** (`ddr_init()` re-run with the "fast" table, then `ddr_test()`): also booted to the shell.

So on silicon these all work: the console, the `ddr_init()` sequence and fast table (warm), `spi_init()` (pin mux, gates, SSP0 PLL2/3), byte-frame 0x03 reads, and the hand-off.

### 1. The stacks are in SRAM that doesn't hold writes (fix needed)

Upstream `ld.script` sets `_irq_stack_top = 0x94307000` and `_stack_top = 0x94308000`. On this chip **0x94306000–0x94307FFF doesn't hold writes**: U-Boot `mw` then `md` reads back noise. 0x94300000–0x94305FFF and 0x94308000–0x94309FFF read back correctly. With the upstream layout the first `puts()` returns through a garbage `lr` and the loader hangs right after its banner.

The vendor code stays out of that range too:
- vendor nsboot: `sp = 0x9430A000`
- mask ROM (below): heap limit 0x94306000, stack 0x9430A000, header scratch at 0x94308000

With `_stack_top = 0x9430A000` and `_irq_stack_top = 0x94309000` it runs. QEMU's `gm8126` models 128 KiB of plain RAM there, so the emulator doesn't catch this.

### 2. PLL2: 540 MHz is right for this chip; 594 MHz only for the 1080P IDs

BurnIn (GPL `burnin_sdk1.1/burnin/code/00_main/00_main.c`, ~line 3664) chooses the clocks from the chip ID:

```c
if ((PMU0x00 & 0xFFFFFFF0) == 0x81262100 || ... == 0x81262200) {  /* 1080P */
    mcp_clk_mode(0, 2); set_PLL2(99, 5);  FCS_go(444, 80, 3);      /* PLL2 594 */
} else {
    mcp_clk_mode(0, 1);                   FCS_go(444, 80, 3);      /* PLL2 stays 540 */
}
```

- This board: PMU 0x00 = 0x81262210, so the else branch. BurnIn prints `PLL1: 800 MHz, PLL2: 540 MHz, CPU freq: 540 MHz, AHB freq: 270 MHz`. Live PLL2CR is 0x31B7; the datasheet's reset value is 0x31B6 = 540 MHz.
- The datasheet lists the FA626TE at "up to 533 MHz".
- `clocks()` combines the non-1080P `mcp_clk_mode(0,1)` (PMU 0x28 = 1<<18, matching live 0x00841000) with the 1080P PLL2 = 594. It also writes PMU 0x34 before the "PLL1 already set" early return, so PLL2 changes even when the FCS is skipped.
- Suggested fix: write PLL2 (and use `mcp_clk_mode(0,2)`) only for the two 1080P IDs, like BurnIn.

### 3. Mask ROM notes

After remap the boot ROM is readable at 0x10000000 (AHBC slave 4 = 0x10080000). It is 32 KiB and repeats every 0x8000. I'm not posting the dump since it's vendor code, but I'm happy to answer questions about it. Points that matter for the first stage:

- **Normal SPI boot:**
  - checks the system header (`GM8126` + 0x55AA at 0xFE), then the image magic at 0x1000
  - then reads **a fixed 0x5000 bytes from 0x1100 to 0x94300000**, ignoring the header's size field, and jumps there
  - uses 32-bit SSP frames (SSP+4 = 0x001F0004), which is why flash holds every word swapped
  - no checksum
  - So the first stage has to fit in 20 KiB (QEMU accepts header sizes up to 0x8000).
- It **doesn't initialise DDR on the normal path**; nsboot has to.
- **Straps** (PMU 0x04, datasheet Table 2-3; this board reads 0xDC):
  - bit 5 picks NAND or SPI
  - bits 7:6 pick the mode: 3 = normal, 1 = firmware update (jpset[7] = 0 on the EDP_LINKLED pin), 0 = DDR test
- **Update mode** runs the ROM's own DDR init (the same table → +4 = 1 → poll bit 8 sequence, with more conservative timings, e.g. 0x14 = 0x33141812, plus a CL/DLL scan). It then appears as a USB mass-storage device (`Grain GM8126 1.11p`) and writes what it receives to NOR or NAND.
  - It is also entered when the system-header check fails, so it's a possible way to recover a bricked board.
  - On this camera the OTG port is wired to the internal Wi-Fi module, so I haven't tried it.

### Still to test (needs a cold boot)

- DDR init from reset: same sequence and values as the vendor nsboot, and it works warm, but not yet tried cold.
- The FCS/WFI clock change.
- Remap from reset.
- The ROM loading the first stage itself.
