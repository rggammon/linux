Confirmed on the real camera with `ipctool, version: master+9ee16d9, built on 2026-12-15` (stock firmware 1.0.0):

```sh
$ ipctool | grep main-app
  main-app: /sbin/vcd
$ ipctool -s
ov9710_i2c
$ ls -l /proc/$(pidof vcd)/fd | grep dev
lr-x------    1 root     root            64 Dec 15 21:12 0 -> /dev/null
l-wx------    1 root     root            64 Dec 15 21:12 1 -> /dev/null
l-wx------    1 root     root            64 Dec 15 21:12 2 -> /dev/null
lrwx------    1 root     root            64 Dec 15 21:12 3 -> /dev/i2c-0
lrwx------    1 root     root            64 Dec 15 21:12 4 -> /dev/isp0
lrwx------    1 root     root            64 Dec 15 21:12 5 -> /dev/dvr_common
lrwx------    1 root     root            64 Dec 15 21:12 6 -> /dev/dvr_enc
lrwx------    1 root     root            64 Dec 15 21:12 7 -> /dev/dvr_disp
lrwx------    1 root     root            64 Dec 15 21:12 8 -> /dev/fosd00
lrwx------    1 root     root            64 Dec 15 21:12 9 -> /dev/fosd10
```

The full report now has every partition name (`Linux Section` … `varfs Section`), `size: 16M`, `address-end: 0x1000000`, and a `sensors:` entry (OmniVision OV9710, i2c bus 0, `0x60`). One note: a full `ipctool` run took about 90 s on this camera.

### Later TRENDnet firmware: same ISP/video drivers

I also decrypted and unpacked TRENDnet's 1.0.1 and 1.0.3 update images to see whether a later release would be a better reference. It isn't: all three releases use the same Linux 2.6.28 (GM SDK 1.1), only rebuilt (1.0.0 Oct 2013, 1.0.1 Sep 2014, 1.0.3 Jul 2015). Between 1.0.1 and 1.0.3 only 2 of 46 kernel modules differ (`rt5370sta.ko`, `aes_des.ko`). Every ISP/capture/encoder module is byte-identical, and their build dates match what 1.0.0 prints at boot (`fisp_common` Nov 23 2011, `favc_drv`/`fmjpeg_drv`/`fmpeg4_drv` Jul 18 2012), so the dump you have carries the same drivers. MD5s from 1.0.3 (`/lib/modules`):

```
372b682091cbb9c5b183bf9165773059  fisp_common.ko
0aadbe4dc8b0d4433b26bf6dbb54bbe9  fisp_ov9710.ko
0b94ff64eaba6e0a91494e454c345466  fisp_gm_ae.ko
bb4defcede5903ac2dfae7b7d9bbce81  fisp_gm_awb.ko
4203b2b3573eb9a04b4e5b60cb8b1ec9  fcap_common.ko
91c7b86a055ddee19afd18afa63e1dcd  favc_drv.ko
1261efaa306d9c892658c8161d38cd74  videograph.ko
```

1.0.3's `update.bin` header, for reference:

```sh
VENDOR="Alphanetworks"
HWBOARD="tv862i"
HWVERSION="1.0.0"
OEM="Trendnet"
MODEL="TV-IP862IC"
PRODUCT="Internet Camera"
VERSION="1.0.0-5330"
PACKAGE=""
MCUVERSION="0x14"
WIRELESS_MODULE="RT5370"
# the DESCRIPT must be xml encoded.
DESCRIPT="A full update image."
```

In case it helps with an install path from stock: the decrypted `update` (what Alpha's embedded `ddPack` writes) is a 1024-byte header followed by raw flash images. The image name is at `0x20` (`update-generic_1.0.0_3625.bin`) and a section count at `0x40`, followed by 20-byte entries `{flag 0xff, flash offset, length, 0, crc32}` (little-endian, CRC32 of the section). In 1.0.3 there are two sections: `0x0D6000`–`0xD26000` (GM-header kernel `zImage_no_var` with its initramfs, then the `varfs` cramfs at `0x95B000`) and `0xF80000`–`0xFCB000` (`/opt` cramfs). The sections are in chip byte order: the GM header and kernel have 32-bit words reversed; the cramfs images don't. A vendor update never touches nsboot, BurnIn, U-Boot, PIB, DB or Log. `update.bin` checks the MD5 of the whole decrypted image; the web UI's `forceUpdate.cgi` skips the board/OEM/model/version checks.
