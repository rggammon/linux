# RAM-boot OpenIPC `gm8126_lite` (test-gm8126-321-1) on the TV-IP862IC

For OpenIPC/ipctool#321. Nothing is written to flash: the kernel and root
filesystem load into RAM from the vendor U-Boot, and a power cycle returns
to the stock firmware.

## Files

- Release: https://github.com/OpenIPC/firmware/releases/tag/test-gm8126-321-1
  (OpenIPC/firmware master 6ab85f23c, mainline Linux 7.3.9 GM8126 port).
- Verified copies (sha256 OK): `\\geoduck\ryan\trendnet-camera\openipc-test\test-gm8126-321-1\`.
- TFTP: `python tools\tftp-serve.py <dir> 192.168.50.70` on the PC
  (192.168.50.70, UDP 69). Tested with the camera's own busybox `tftp`.

| File | Size | sha256 |
| ---- | ---- | ------ |
| `uImage.gm8126` | 1964515 | `36d0b007…68253084` |
| `rootfs.cpio.uImage` | 4957760 | `c9f0abfc…1d225880` |

## Steps

1. Serial at **38400 8N1**, with logging to a file on. Power on and press
   **ESC** repeatedly: the BurnIn menu (`Please input ESC to run UBOOT`)
   waits about 1 s. Then press any key during U-Boot's 3 s countdown, which
   gives the `=>` prompt.
2. **Check the RAM size** before anything else. The test kernel assumes 128 MiB
   and keeps a crash log at `0x07FF7000`:

   ```
   bdinfo
   ```

   Expect a DRAM bank of size `0x08000000`. If it shows 64 MiB, stop and tell
   the bot.
3. Network and kernel arguments. **Don't run `saveenv`**: this U-Boot's
   environment offset (`0x6E0000`) is inside the Linux image.

   ```
   setenv ipaddr 192.168.50.6
   setenv serverip 192.168.50.70
   setenv netmask 255.255.255.0
   setenv initrd_high 0xffffffff
   setenv bootargs mem=128M console=ttyS0,115200 root=/dev/ram0 mtdparts=nor-flash:-(vendor)ro
   ```

   - `192.168.50.6` is the camera's own DHCP address, which is free while stock Linux isn't running.
   - `initrd_high 0xffffffff` keeps the ramdisk where it's loaded, instead of letting U-Boot move it near the top of RAM, where the crash log lives.
   - `root=/dev/ram0` matters: without it, init looks for `rootfs_data` and could format flash.
4. Load the images and check them:

   ```
   tftp 0x02000000 uImage.gm8126
   tftp 0x03000000 rootfs.cpio.uImage
   iminfo 0x02000000
   iminfo 0x03000000
   ```

   Each `tftp` should end with `Bytes transferred = 1964515` and `= 4957760`.
   Repeated `T` characters mean it isn't reaching the PC, so check the server is
   running and the firewall. `iminfo` should say `Verifying Checksum ... OK`.
5. Boot it, then **switch the terminal to 115200** as soon as
   `Starting kernel ...` appears:

   ```
   bootm 0x02000000 0x03000000
   ```

6. At `login:`, log in as root and set a password. Then collect:

   ```
   dmesg
   cat /proc/mtd /proc/interrupts
   ip addr
   v4l2-ctl --list-devices || ls -l /dev/video*
   cat /proc/asound/cards
   ```

7. Power-cycle to return to the stock firmware. Then re-enable Telnet with
   `http://192.168.50.6/cgi/admin/telnetd.cgi?command=on`.

## Expected

- Per the bot: DHCP, the six modules, and read-only MTD.
- `ov772x` won't find the OV9710, so capture has no sensor.
- There's no streamer.
- The ramdisk through a real U-Boot `bootm` hasn't been tried before: the twin used QEMU `-initrd`.

## Send back to #321

The full serial log from power-on to `login:`, plus the outputs from step 6.
