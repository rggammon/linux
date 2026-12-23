**SD on `gm8126_lite`: the mainline driver never sends a command to the card.** I RAM-booted `test-gm8126-321-1` twice more on the TV-IP862IC (same method, flash untouched). The second time I had a different, newer SD card in the slot. Neither card was detected: no `mmc` lines in `dmesg`, no `mmcblk`, 0 interrupts on IRQ 15. The stock kernel mounts both.

**Same between kernels (PMU dumped under both, `pmu-sdc-*.txt`, 0x00–0xFC):**

- SD pin mux: `0x58` bits 28/27/26 (`sd_gpio_mux_cd`/`clk`/`cmd`) set, `0x5C` = `0x50000055`.
- SD clock gates on: AHB `0x38` bit 12 `sdcoff` = 0, APB `0x3C` bit 8 `sdcmoff` = 0.

The PMU differences are elsewhere: UART/SPI/JTAG/MII/TV/CAP1 muxes, more gated clocks (AES, SCAR, OTG, DI3D, RTC, ADC, …), and `0x28` bit 21 `vcap0clk_sel`.

**SD controller registers, stock vs mainline:**

| | stock (card works) | mainline |
|---|---|---|
| `COMMAND` 0x00 | `0x4C` (last command, CMD12) | **`0x00`** |
| `RSP0`–`RSP3` 0x08–0x14 | `0xB00`, … | all 0 |
| `STATUS` 0x28 | `0x00020000` (`DATA0_STATUS`; `CARD_DETECT` = 0) | same |
| `INT_MASK` 0x30 | `0x4DF` | 0 |
| `POWER` 0x34 | `0x10` (on, `SD_POWER[3:0]` = 0) | `0x0F` (off; last written on with nibble 0xF) |
| `CLOCK` 0x38 | `0x281` (HI_SPEED, div 1) | `0xFC` (div 124) |
| `BUS_WIDTH` 0x3C | `0x0C` | `0x09` |

`moxart_send_command()` writes `cmdctrl | CMD_EN` to `REG_COMMAND`, and on stock the register keeps the last index. On mainline it stays 0, the value the probe's `CMD_SDC_RESET` leaves. So no command is ever issued: power-up happens, CMD0 never does.

**What I tried, all with no change:**

1. **Unbind and rebind** `92800000.mmc` on `mmc-moxart`: no `dmesg` output at all, and `COMMAND` stays 0.
2. **Hold `POWER` at the vendor's `0x10`** with a `devmem` loop during a rebind. I suspected `SD_POWER[3:0]` might switch the card's supply.
3. **Sample `STATUS` and `COMMAND` through a rebind**, ~540 samples about 10 ms apart. `CARD_DETECT` never reads 1, so it isn't the `moxart_request()` `CARD_DETECT` early return, at least not at that resolution. `COMMAND` never leaves 0.
4. **Watch for polling.** With the driver bound, `POWER`/`CLOCK` never change over ~3 s (600 samples), so despite `broken-cd` there's no periodic rescan.

Side observation: while unbound, **every** SDC register reads `0xFC`, so something gates its clock when the driver isn't bound. Note that `moxart-mmc` calls `devm_clk_get()` but never enables the clock, and `clk: Disabling unused clocks` runs at 0.71 s.

So it looks like the MMC core never reaches `moxart_request()`, or bails before `moxart_send_command()`. This kernel has no debugfs or dynamic debug, so I can't see which. Next I'll try a kernel-only debug build from the same source myself (your `gm8126.generic.config` plus `CONFIG_DEBUG_FS`/`CONFIG_DYNAMIC_DEBUG`, a few `dev_info` calls in `moxart_request()`/`set_ios`, same appended DTB), RAM-booted with your `rootfs.cpio.uImage`, and post the log. If you'd rather build it, or there's a commit/branch I should use, let me know. Register dumps are in the same gist as before: https://gist.github.com/rggammon/61d11d3e6ae8a9b97789ece1d88de9ec
