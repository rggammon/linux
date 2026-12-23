**OpenIPC's GM8126 U-Boot also runs on the real TV-IP862IC (from RAM)**

Next step after the first-stage test: I ran the `u-boot-gm8126-nor.bin` release asset (U-Boot 2022.10-gd2193838) the same way, without writing flash. I took U-Boot from 0x8100 in the image, loaded it to DDR 0 from the vendor U-Boot (`loads`), and started it with `go 0`.

What works on silicon:
- It reaches the `OpenIPC #` prompt; console at 115200 (divisor 1).
- `sf probe 0` reports `mx25l12805d`, 16 MiB, 4 KiB erase. The chip is an MX25L12845E, which shares that JEDEC ID. `sf read` at 0 and 0xD6000 matches the dump.
- FTMAC110: `ftmac110: 100 Mbps, Full`, and `ping` to a LAN host works (random MAC, as expected).
- `reset` restarts the chip through the mask ROM into the stock firmware.

Two small findings:
1. **`gmmem` is never set on GM8126.** `gm8126.c` has its own `misc_init_r()` that sets only `osmem`; the shared `grainmedia.c` `gm_set_mem()` isn't used. So `bootargs` would get an empty `gmmem=`. Harmless as far as I can tell: the vendor GM8126 kernel (2.6.28) doesn't read `gmmem` at all, since its frammap pool is sized internally. Under the mainline kernel, video buffers would presumably come from CMA anyway. Calling `gm_set_mem()` from `gm8126.c`, or dropping `gmmem=` from GM8126's command line, would tidy it up.
2. **Running it from RAM on a camera that still has vendor firmware needs one precaution.** The environment save is protected: `openipc_env_is_blank()` sees BurnIn code at 0x40000 and skips it. Autoboot isn't: it finds no OpenIPC firmware, sets `bootfail`, and `bootflash` → `fwrecovery` → `fwupd` would fetch images over TFTP and write them if a server answered. For this run I renamed `bootcmd`, `altbootcmd` and `fwupd` in the RAM copy's default environment. Worth knowing for anyone else RAM-testing on vendor flash.

A tip for other testers: on this vendor U-Boot (2008.10), `setenv baudrate N` gives N/6 on the wire (115200 gives 19200, 38400 gives ~6400). So loading at 115200 from it doesn't work; I loaded at 19200, about 4 minutes for the S-records.

If a real-hardware boot of `gm8126_lite` (the mainline kernel) would help, I can do that next from RAM: TFTP, rootfs in RAM, MTD read-only so the overlay never touches the vendor data. If you have a test image you'd like run, that works too.
