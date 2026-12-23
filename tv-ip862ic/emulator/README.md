# BurnIn reset-button SD rescue in OpenIPC's emulator

Runs the camera's own bootloaders (nsboot → BurnIn) in OpenIPC's `qemu-bench` `gm8126`
machine, holds the reset button at power-on, and lets BurnIn try to flash a file named
`linux` from an emulated SD card.

## Result (2026-12-17)

With TRENDnet's `FW_TV-IP862IC(1.0.0).bin` renamed to `linux` on the card, BurnIn:

1. sees the button, waits for release, starts "Burn Linux image from SDCard";
2. finds the card's partition and reads all 13,117,440 bytes of `linux`;
3. walks the tar, finds no `linux.aes` member, and reports **FAIL**.

The emulated flash is unchanged (checksums before and after match). A web-update
firmware file cannot be used for the SD rescue; see `../README.md`.

## Setup (on geoduck-tools)

- `qemu-bench` at `d59fea7`, cloned and built in `/mnt/scratch/geoduck-tmp/qemu-bench`
  (`bash qemu/setup.sh`, ~1.5 h on 4 cores; needs `libglib2.0-dev libpixman-1-dev
  libslirp-dev flex bison libfdt-dev`).
- Apply `qemu-bench-gm8126-rescue.patch`, copy the two changed files into `qemu-src/`, and
  `ninja qemu-system-arm` in `qemu-src/build`.
- Test files in `/mnt/scratch/geoduck-tmp/gm8126-emu/`: a copy of the **scrubbed** flash dump
  (raw chip order, `18MG` header; the emulator writes back to it, so always use a copy) and a
  64 MB SD image with an MBR, a FAT16 partition at 1 MiB, and the test file `linux`. The
  private repo [rggammon/tv-ip862ic-sd-image](https://github.com/rggammon/tv-ip862ic-sd-image)
  builds that image reproducibly with GitHub Actions (SHA-256 `a16856f8…f04a23`), downloading
  the firmware from TRENDnet at build time. By hand:

  ```sh
  truncate -s 64M sd.img
  printf 'start=2048, type=6\n' | sfdisk -q sd.img
  mkfs.vfat -F 16 --offset 2048 sd.img
  mcopy -i sd.img@@1M linux ::linux
  ```

- Run `python3 rescue-test.py <qemu-system-arm> flash-run.bin sd.img run.log`.

## Emulator patch (local, defaults unchanged)

BurnIn's own SD and GPIO code expects a few things the model (written against the
vendor Linux drivers) did not provide:

| Change | Why |
| ------ | --- |
| `gm-gpio`: runtime `input` property (`qom-set <gpio> input 0x...`) | Press and release the reset button (GPIO0 pin 27, low = pressed) while running; BurnIn waits for release |
| `gm-sdc010.cd-inverted` | BurnIn reads status bit 11 = 0 as "card present" |
| `gm-sdc010.fifo-flags-dma` | BurnIn sets the DMA bit but polls the FIFO for blocks under 64 bytes |
| `gm-sdc010.block-crc-flags` | BurnIn checks "data CRC OK" after every block of a multi-block read |
| `gm-sdc010` FIFO size also at `0x9C` | BurnIn reads the FIFO size there (the model answered only at `0x44`) |

The test driver starts QEMU with `-global gm-gpio.input-default=0xf7ffffff` (button held)
and the three SD options on, then releases the button through the monitor when BurnIn
prints "Wait for factory button off".
