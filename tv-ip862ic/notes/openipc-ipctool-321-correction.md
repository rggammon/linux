Correction to my nsboot post above: I built from the 24 Nov `grainmedia/gm8126` source. The stack placement was already fixed on `openipc-grainmedia` in 7d8dbcd9 ("the stack where the vendor's is", OpenIPC/u-boot#273), and that fix is in the release image. So that part just confirms it on a second camera; sorry for the noise.

What still applies to current `openipc-grainmedia` (1d2539be):

- **PLL2.** `clocks()` still writes PLL2 = 594 MHz (`5 << 12 | 99 << 3`) unconditionally, and does it before the "PLL1 already set" early return. BurnIn only does that on the two 1080P chip IDs (`PMU 0x00 & 0xFFFFFFF0` == 0x81262100 / 0x81262200). Every other GM8126, including this one (0x81262210), stays at the 540 MHz reset value with `mcp_clk_mode(0,1)`. The PMU 0x28 value `clocks()` writes is already the `(0,1)` one, so as written it mixes the two branches. The datasheet rates the FA626TE at up to 533 MHz.
- **Ethernet.** With the 13 Dec release U-Boot on this camera, `ftmac110: 100 Mbps, Full` and `ping` work. So the internal-PHY handling from #273 works here too.
- **Mask ROM vs. the release image.** From the ROM disassembly, the image meets everything the ROM checks: "GM8126" + 0x55AA, sizes at 0x34–0x3C, magic at 0x1000. It then loads a fixed 0x5000 bytes from 0x1100, which matches `NSBOOT_MAX` in `gm8126-image.py`.

The cold-boot items #273 lists as not settled (the frequency change as written, and the PLL1 bit 31 the reporter set) I can't test without writing flash, so I'll leave those to the camera that's already flashed.
