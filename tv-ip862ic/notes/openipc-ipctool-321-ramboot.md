**`test-gm8126-321-1` boots on the real TV-IP862IC (GM8128 + OV9710) to `login:`**, run from RAM as you described. Flash wasn't written. Everything you asked for, plus a few follow-ups, is here: https://gist.github.com/rggammon/61d11d3e6ae8a9b97789ece1d88de9ec

**How it was booted:**

- Vendor U-Boot 2008.10 (ESC at BurnIn). `bdinfo` shows one DRAM bank of `0x08000000`, so 128 MiB.
- Kernel and ramdisk loaded with TFTP from the vendor U-Boot (fast; no S-records needed), then `bootm 0x02000000 0x03000000` with your command line.
- I added `setenv initrd_high 0xffffffff`, so this U-Boot doesn't move the ramdisk up toward `ramoops`. The ramdisk through a real `bootm` works: `Unpacking initramfs` … `Freeing initrd memory: 4844K`.

**Working on silicon:**

- **Core:** FA626TE with timer delay loop (270 BogoMIPS, sched_clock 135 MHz). Memory: CMA 24 MiB, `ramoops@7ff7000` and `bootcount@7fff000` reserved, MemTotal 124360 kB.
- **Peripherals:** `pl08xdmac` FTDMAC020 (8 channels), pinctrl-single, ttyS0 at 115200.
- **Network:** `ftmac100` link 100 Mbit/s full duplex. DHCP lease, NTP set the clock, dropbear and crond running.
- **NOR:** `mtd0: 01000000 00010000 "vendor"`, read-only as intended. Erase size here is 64 KiB; the vendor kernel used 4 KiB.
- **I2C:** works (24 interrupts). `ipctool` finds the sensor at `0x60`. `ov772x` loads, but `0-0021` stays unbound, which is expected with no OV7725.
- **H.264 encoder:** `gm-mcp200 94000000.video-codec: H.264 encoder on video0`; only `/dev/video0` exists, since capture has no sensor.
- **Audio:** `0 [GM8126]: simple-card - GM8126` (adda300 + i2s).
- **Modules:** all six from your list loaded.
- **Stability:** still up and stable at 261 s, when I stopped checking.

**Not working, or worth a look:**

1. **SD card isn't detected.** `mmc0` registers on `92800000.mmc` (`faraday,ftsdc010` → `moxart-mmc`, `broken-cd`, `cd-inverted`, `bus-width` 4). But there's no card, no `mmcblk`, and **0 interrupts on IRQ 15**. A card is in the slot: the vendor kernel sees `mmc0:21dd APPSD 480 MiB` on the same controller and IRQ. DT properties are in `mmc_dt_props.txt`.
2. **Slow boot: `random: crng init done` at 98 s**, eth link at 114 s, then `login:`. Something in userspace seems to wait on entropy before the network comes up (I lost the early console lines to the baud switch, so I can't say which step).
3. **ipctool on mainline:** `model: GM8126` (the vendor kernel reported GM8128 from PMU `0x812622`). `rom: {}`, so the single `vendor` partition isn't parsed. The sensor shows as OV9712, which fits the #326 fallback since `fisp_ov9710` isn't loaded.
4. **Watchdog:** `ftwdt010-wdt 99200000.watchdog: error -6: IRQ index 0 not found`, then `FTWDT010 watchdog driver enabled`. `/sys/class/watchdog/watchdog0/{state,timeout}` don't exist; `[watchdogd]` is running.
5. `No valid U-Boot environment found` repeats from userspace, which is expected on vendor flash.

The camera is still at the OpenIPC shell, so I can run anything else you'd like before I power-cycle it back to stock.
