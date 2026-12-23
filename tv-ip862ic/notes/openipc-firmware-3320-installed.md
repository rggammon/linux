**Loader installed in flash: stock firmware from flash and OpenIPC from SD both boot, including from a cold power-on.**

What's in flash now:

| range | contents |
|---|---|
| `0x0` | system header: `bootm` `0x8000`, the other fields as the vendor had them (below) |
| `0x1000` | OpenIPC nsboot (`d78adc20`: the upstream GM8126 nsboot plus progress messages) |
| `0x8000` | [rggammon/u-boot `gm8126-coexist`](https://github.com/rggammon/u-boot/tree/gm8126-coexist) at `97b770c7` |
| `0x60000` | environment: `bootorder=mmc vendor` |
| `0xA6000…` | vendor U-Boot, kernel, varfs, PIB and settings, untouched |

Each write was read back and CRC-checked against the RAM copy before any reset.

The boot order:
- With no `openipc/BOOT` on the SD card, `bootvendor` boots the stock 2.6.28 firmware. Checked: DHCP, web UI, video, Wi-Fi scan, mic, IR-cut and pan/tilt.
- With the flag present, OpenIPC boots from the card. To try it without touching the card: `setenv sdfile_flag openipc/uImage.gm8126; run boot_mmc`.

A cold power-on gives `OpenIPC GM8126 nsboot` / `DDR ok` / `clocks de606502` / `U-Boot 0003a8b8 bytes from 00008000` / `jump`, then U-Boot at 540/270/800 MHz, then `bootvendor`, then stock up to `rc.local start ok`. So the mask ROM loading nsboot, the AHB remap, DDR init and the PLL1 change now all work cold on this board too, not just on AT-Lee's (u-boot#273).

**Two things the RAM simulation missed.** These only affect booting the stock firmware without its own loader:

1. **The stock kernel builds its MTD partitions from the system header.**
   - Loader runs from `0x1000` to the burn-in field (`+0x0C`), BurnIn from there to the U-Boot field (`+0x10`), and UBoot from there to Linux (`+0x14`).
   - `gm8126-image.py` set burn-in and U-Boot to `0x8000` as well. With BurnIn's start equal to its end, "BurnIn Section" ran to the end of the flash.
   - The fork keeps the vendor's `0x6000`/`0xA6000` in those two fields; nsboot reads only `+0x08`.
   - This turned out not to be the cause of the boot loop below, but the table now matches the vendor's.

2. **GPIO0 pin 19.** Stock booted, then hard-hung about 5 s after its `watchDog` daemon started (no serial echo, no SysRq), and the hardware watchdog reset it: a loop at `Startting network`. To find out why:
   - I booted stock with `rdinit=/bin/sh`: ATAGs written at `0x100`, the kernel's `boot_params`, since `bootvendor` passes none.
   - I ran the boot steps by hand. The network script itself works; `watchDog` alone reproduces the hang.
   - `watchDog` writes GPIO0 direction `0x0058C040`, making pins 6, 19, 20 and 22 outputs without setting pin 19's level. After OpenIPC's nsboot the data bit is 0, so a line that idles high (pulled up; data-in reads 1) gets driven low.
   - The vendor nsboot sets that pin as an output and pulses it high, low, then high, with delays, which looks like an active-low reset of some peripheral.
   - With the bit set before `watchDog` starts, the hang is gone. `bootvendor` now sets GPIO0 pin 19 high (data first, then direction).
   - Which device it is I haven't traced. The flash's `HOLD#`/`RESET#` fits: a hard hang as soon as it's held low, since `/var` and `/opt` are cramfs on flash.

For the record, two other differences from the vendor path made no difference: the vendor nsboot also sets up the NAND controller (`0x92C00000`) and GPIO0 pin 30, and the DDR controller's arbitration and prefetch registers differ (`0x30`–`0x38`, `0xA0`/`0xA4`). Setting all of the PMU to BurnIn's values didn't help either.

**Next:** the OV9710 / ISP210 bring-up under OpenIPC from SD, comparing against the stock `fisp_ov9710` setup, which is now one SD flag file away.
