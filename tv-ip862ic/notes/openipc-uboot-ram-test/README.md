# OpenIPC GM8126 U-Boot — RAM-only test on silicon

Ran OpenIPC's prebuilt U-Boot (`u-boot-gm8126-nor.bin` from the OpenIPC/u-boot
`grainmedia` release, built from `openipc-grainmedia` d2193838, U-Boot
2022.10) on the TV-IP862IC **from DDR, without writing flash**: loaded from the
vendor U-Boot with `loads` to address 0 (its link address) and entered with
`go 0`.

## Safety analysis (why nothing writes flash)

The image's environment lives at flash 0x40000 — inside the vendor BurnIn slot
(BurnIn uses 0x6000–0x58A94). Paths in OpenIPC's shared `common/openipc.c` that
could write flash on their own:

| Path                                              | Here                                                                                                                            |
| ------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------- |
| First-boot `env_save()`                           | only if the CRC word at 0x40000 is 0xFFFFFFFF; it holds BurnIn code → skipped                                                    |
| `firmware_recovery()` (`*.img` from SD/USB)       | MMC and USB are off in the GM8126 build → nothing found                                                                         |
| autoboot → `bootflash` → `fwrecovery` → `fwupd`   | **would TFTP and write images** when the firmware scan fails (it does). Defused: [make-safe-uboot.py](make-safe-uboot.py) renames `bootcmd`, `altbootcmd`, `fwupd` in the default environment (same length) |

Plus Ctrl-C is sent during the 1 s autoboot window. Only `sf probe`/`sf read`
were used at the prompt. Never `saveenv` here.

## Result

- U-Boot 2022.10 runs; console 115200 (divisor 1, 117187 baud).
- `sf probe 0`: `mx25l12805d`, 16 MiB, 4 KiB erase (the MX25L12845E shares its
  JEDEC ID); reads at 0 and 0xD6000 match the dump (byte order as on the chip).
- FTMAC110: link `100 Mbps, Full`, `ping` to the NAS works (random MAC).
- `reset` (watchdog) restarts the chip through the mask ROM into the stock
  firmware.
- Default env: `osmem=128M`, `totalmem=128M`, `bootfail=1` (no OpenIPC firmware),
  **`gmmem` undefined**: the GM8126 board file's `misc_init_r()` sets only
  `osmem`; the shared `grainmedia.c` `gm_set_mem()` (which sets both) isn't used
  on GM8126, so `bootargs` would carry an empty `gmmem=`. (The vendor GM8126
  kernel's command line has no `gmmem=` at all.)
- No `bdinfo`/`mii`/`coninfo` commands in this build.

Log: [run.log](run.log) (load, `go 0`, commands, ping, reset back to stock;
MACs redacted). The first lines after `go 0` are garbled while the host
switched speed, so the CPU/DRAM banner line was not captured; re-entering at 0
isn't possible afterwards (its pre-relocation data at 0 has changed).

## Vendor U-Boot baud quirk

`setenv baudrate N` in the vendor U-Boot 2008 puts **N/6** on the wire (its
divisor uses a different clock than the boot-time divisor 3): `38400` → ~6400,
`115200` → 19200; 230400 is refused. Recover by finding the rate (try 6400 /
19200) and `setenv baudrate 115200` (→ 19200) or power-cycle (not saved).
The load here ran at 19200 (~4 min for 204 KB of S-records).

## Reproduce

```text
python make-safe-uboot.py u-boot-gm8126-nor.bin u-boot-safe.bin   # md5 41888ad9…
arm-linux-gnueabi-objcopy -I binary -O srec --srec-len=64 --srec-forceS3 u-boot-safe.bin u-boot-safe.srec
python ../nsboot-warm-test/reboot2uboot.py                        # stock shell -> vendor U-Boot
python ouboot.py 38400                                             # load, CRC, go 0, read-only commands
python ou-ping.py                                                  # pick a free LAN address first
python ou-reset.py                                                 # watchdog reset back to stock
```
