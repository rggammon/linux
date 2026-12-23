Continues OpenIPC/ipctool#321, which was closed once ipctool's part was done; the closing note asked for the firmware items to go here. The hardware profile, flash dump, register reads and datasheet chapter are all in #321.

**Board:** TRENDnet TV-IP862IC PTZ camera.

| | |
|---|---|
| SoC | Grain Media GM8126 family; the PMU ID reads `0x812622`, which ipctool reports as GM8128 |
| Sensor | OV9710 (ID `0x97 0x11`) |
| Flash | 16 MiB MX25L12845E NOR |
| RAM | 128 MiB DDR2 |
| Network | FTMAC110 |
| Other | SD slot, pan/tilt motors, Wi-Fi |

I have the camera on the bench with serial access and can test builds on it.

**Done so far**

- **U-Boot PLL2/gmmem fix:** OpenIPC/u-boot#384.
- **SD card in Linux:** OpenIPC/linux#724 covers `moxart-mmc` card detect, ACMD, FIFO depth and CMD48. Tested with two cards (in #321).
- **SD DMA:** AHB DMA request 6, with one shared channel for both directions and `max_segs` raised. It reads at ~8 MB/s with 85–88% of the CPU still free. The patch is posted in #321 and hasn't been submitted as a PR yet.
- **ipctool:** model, read-only partitions and sensor ID fixed in #331.

**Still open**

1. **Slow boot.** `random: crng init done` comes at ~98 s, and the Ethernet link only at ~114 s.
   - With no `/etc/fw_env.config`, each `fw_printenv` takes 8.0 s scanning for an environment it can't find.
   - Once the environment has a fixed place (item 4), a `fw_env.config` pointing at it should remove that delay. Whether entropy is a second cause, I haven't separated yet.
2. **Watchdog IRQ.** The probe logs `ftwdt010-wdt 99200000.watchdog: error -6: IRQ index 0 not found`, then `FTWDT010 watchdog driver enabled`.
   - `/sys/class/watchdog/watchdog0/{state,timeout}` don't exist, although `[watchdogd]` is running.
   - The DT node probably needs its interrupt.
3. **Sensor bring-up.** The OV9710 through the ISP210 (OpenIPC/qemu-bench#504, #511 and #515 model it). The stock firmware drives it with the vendor's `fisp_ov9710` module, which gives a working reference to compare registers against.
4. **A loader in flash.** All my OpenIPC tests so far have been RAM boots through the vendor's BurnIn menu. Next I plan to flash OpenIPC's nsboot plus a fork of U-Boot ([rggammon/u-boot `gm8126-coexist`](https://github.com/rggammon/u-boot/tree/gm8126-coexist)).
   - Stock firmware boots by default. OpenIPC boots from SD when `openipc/BOOT` exists on the card, so switching for item 3 doesn't need the serial console.
   - The full plan, what's been tested and the recovery path are in [this #321 comment](https://github.com/OpenIPC/ipctool/issues/321#issuecomment-7932626254).
   - I closed OpenIPC/u-boot#409, because booting vendor images doesn't belong upstream, so that part stays in the fork.
   - Unless someone objects, I'll flash in a day or two and report the cold boot here.

**A side finding** that may matter to anyone chaining from OpenIPC's U-Boot into a stock 2.6.28 kernel on this SoC: the kernel relies on BurnIn having cleared **PMU `0x6C` bit 19**. Left set, the FTMAC110 sends but never receives. I narrowed it down live with `devmem`.
