# TV-IP862IC (GM8128 + OV9710): OpenIPC test-gm8126-321-1 RAM boot, 2026-12-20

First run of the mainline GM8126 kernel (7.3.9, `gm8126_lite`, firmware master 6ab85f23c) on silicon, for OpenIPC/ipctool#321. Flash was not written.

Booted from the vendor U-Boot (2008.10, ESC at BurnIn): `tftp 0x02000000 uImage.gm8126`, `tftp 0x03000000 rootfs.cpio.uImage`, `setenv initrd_high 0xffffffff`, bootargs `mem=128M console=ttyS0,115200 root=/dev/ram0 mtdparts=nor-flash:-(vendor)ro`, `bootm 0x02000000 0x03000000`.

- `serial-log.txt`: U-Boot through `login:`. The console was still being read at 38400 when the kernel switched to 115200, so the kernel's own lines in the serial log are lost; `dmesg.txt` has all of them.
- `dmesg.txt`, `mtd.txt`, `interrupts.txt`, `ipaddr.txt` (random MAC), `video.txt`, `asound.txt`: what was asked for. There's no `v4l2-ctl` on the image.
- `lsmod.txt`, `meminfo.txt`, `cpuinfo.txt`, `uname.txt`, `ipctool.txt`, `uptime.txt`: extra.
- `mmc.txt`, `mmc_dt_props.txt`, `sensor_dt.txt`, `wdt.txt`, `dmesg_tail.txt`: follow-up checks.
