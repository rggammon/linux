# TRENDnet TV-IP862IC: hardware notes and lab tools

Working material for bringing OpenIPC video to the TV-IP862IC (GM8126 + OV9710).
The work plan is [`../PLAN.md`](../PLAN.md). This folder, like `PLAN.md`, is
**not for upstream**: drop it from any branch sent as a PR.

Discontinued 720p Wi-Fi/Ethernet pan/tilt camera (2014, Alpha Networks OEM; final
firmware 1.0.3, 2015). Stock credentials and the camera's identifiers are kept
out of this tree; tools read logins from a local `secrets.local`
(`TRENDNET_CAM_USER`/`TRENDNET_CAM_PASSWORD` for web/RTSP/ONVIF,
`TRENDNET_TELNET_USER`/`TRENDNET_TELNET_PASSWORD` for the stock root shell).

## Layout

| Path | Contents |
| ---- | -------- |
| `notes/` | Register dumps, boot/loader notes, board wiring, OpenIPC issue/PR texts |
| `tools/` | Python helpers (pyserial, paramiko for `oipcssh`). Use portable `bbt.py` for the Linux build/boot/test loop; older tools still have Windows defaults |
| `emulator/` | OpenIPC qemu-bench patch and test for the vendor BurnIn rescue path |

Key notes:

- [`notes/stage-2-sensor.md`](notes/stage-2-sensor.md): independent 24 MHz clock,
  sensor/board validation, GPIO safety, stock differences and Stage 3 handoff.
- [`notes/tv-ip862ic-board-wiring.md`](notes/tv-ip862ic-board-wiring.md): authoritative
  board facts, evidence/status, PR targets, readiness checklist and corrections.
- [`notes/openipc-uboot-coexist/README.md`](notes/openipc-uboot-coexist/README.md): the
  installed OpenIPC nsboot + U-Boot, current flash layout, the stock boot-loop fix.
- [`notes/isp210-2026-12-18/`](notes/isp210-2026-12-18/) and
  [`notes/stock-reference-2026-12-22/`](notes/stock-reference-2026-12-22/): stock ISP210,
  OV9710, capture and scaler registers (day and night).
- [`notes/ramboot-2026-12-20/`](notes/ramboot-2026-12-20/): the OpenIPC kernel's first boot
  on this board.

Tools:

| Tool | Use |
| ---- | --- |
| `bbt.py` | Linux build -> TFTP RAM boot -> smoke/custom test -> logs -> verified stock recovery; `--help` for CLI/env overrides |
| `bbt-smoke.sh` | TV-IP862IC DTB, MCP200 `/dev/video0`, OV9710 binding and driver-verified ID; no forced accesses to a runtime-suspended sensor |
| `bbt-build.sh` | W=1 SSH build recipe for `gm8126-tv-ip862ic.dtb`, with compiler temporaries under scratch; geoduck-tools only |
| `serialcon.py` | Log a serial console to a file |
| `tftp-serve.py` | Minimal TFTP server: `tftp-serve.py <dir> [bind-ip]` |
| `ouboot-ram.py`, `ramboot.py` | Catch U-Boot and RAM-boot a kernel/initramfs over TFTP |
| `oipcshell.py`, `oipcssh.py` | Drive an OpenIPC shell over serial / SSH |
| `camlib.py`, `camtelnet.py`, `onvif.py` | Stock firmware: digest-auth HTTP, RTSP, Telnet shell, ONVIF SOAP |
| `ircut.c` | Move the IR-cut filter or switch the IR LEDs from OpenIPC (RAM boot only); static ARM build |
| `stock-checks.py` | Stock health check: Wi-Fi scan, mic level, IR-cut |
| `collect-isp210.py` | Dump stock ISP/sensor/capture state (read-only) |
| `unpack-update.py` | Unpack a decrypted vendor `update` image (kernel, initramfs, cramfs) |

## Stock streams and PTZ (reference)

| Path | Video | Audio |
| ---- | ----- | ----- |
| `rtsp://IP:554/play1.sdp` | H.264 Baseline 1280×720 | AAC 8 kHz |
| `rtsp://IP:554/play2.sdp` | H.264 Baseline 640×352 | AAC 8 kHz |
| `rtsp://IP:554/play3.sdp` | MJPEG 640×352 | AAC 8 kHz |
| `rtsp://IP:554/3gpp` | MPEG-4 Part 2 | AAC 8 kHz |

Snapshot: `http://IP/image/jpeg.cgi` (digest auth). Profile details:
[`notes/cgi-profiles.txt`](notes/cgi-profiles.txt), [`notes/cgi-streams.txt`](notes/cgi-streams.txt).

Pan/tilt: ONVIF `ContinuousMove` does not return until the motor hits its end stop, so
**never use it**; `AbsoluteMove` is ignored and `RelativeMove` works only in the positive
direction. The vendor CGI is precise (digest auth):

| Command | URL |
| ------- | --- |
| Relative move | `/cgi/ptdc.cgi?command=set_relative_pos&posX=N&posY=N` |
| Go to preset | `/cgi/ptdc.cgi?command=goto_preset_position&index=N` |
| Home | `/cgi/ptdc.cgi?command=go_home` |
| Stop | `/cgi/ptdc.cgi?command=stop` |

One step is about 1°; `+posX` pans right, `+posY` tilts up. Underneath, the stock
firmware talks to a PTZ MCU on I2C bus 0 at 7-bit `0x13`. The pan mechanism on this
unit is mechanically strained: keep moves small.

## Hardware

| Part | Detail |
| ---- | ------ |
| SoC | Grain Media GM8126 family, PMU ID `0x812622` (ipctool: **GM8128 MP**). Faraday FA626TE (ARMv5TE) |
| RAM / flash | 128 MB; 16 MB SPI NOR (MX25L12845E) |
| Image sensor | OmniVision **OV9710** (raw Bayer) at I2C 8-bit `0x60` / 7-bit `0x30`; ID regs `0x0A/0x0B` = `0x97 0x11` (same as OV9712), manufacturer `0x7FA2` |
| ISP / video | On-chip ISP210 (`ftisp210`), H.264 (`favc`), MPEG-4/MJPEG (`ftmcp100`); closed vendor modules |
| Wi-Fi | Ralink **RT5370** USB (`148f:5370`) |
| Ethernet | Faraday FTMAC110, internal PHY |

### Boards and serial header

Layout from the FCC internal photos (FCC ID `XU8TVIP662-862`, shared with the TV-IP662WI).

- **Head (ball)** splits into front and rear halves. Front: sensor/IR board `PT2022S` (lens,
  OV9710, IR LEDs, IR-cut). Rear: tilt motor plus a two-board stack: main board
  **`PT2022` / `PT2022M`** (GM8126 on one face; DDR, 8-pin SPI flash and a board-to-board
  connector on the other) and daughterboard `PT2022D` (microSD slot, reset button, mic).
- **Base**: pan motor and a board with RJ45, DC jack, audio jacks and the RT5370 module.
- **Serial**: unpopulated header **JP1, silkscreened `console`**, on the GM8126 face of the
  main board near its curved edge. Pins from the square pad: **V** (3.3 V, leave
  unconnected), **T** (camera TX → adapter RX), **R** (camera RX ← adapter TX), **G** (GND).
  3.3 V logic. Stock console 38400 8N1; OpenIPC U-Boot/kernel 115200. Reached by prying the
  yoke legs apart enough to lift the ball out.

## Flash and boot

Current layout (OpenIPC nsboot + our U-Boot in front of the untouched vendor images):
see [`notes/openipc-uboot-coexist/README.md`](notes/openipc-uboot-coexist/README.md).
The stock layout it replaced:

| Offset | Partition | Contents |
| ------ | --------- | -------- |
| `0x000000` | — | System header (`GM8126`, `0x55AA` at `0xFE`) |
| `0x001000` | Loader (mtd2) | nsboot: mask ROM loads it into SRAM; initialises DDR |
| `0x006000` | BurnIn (mtd3) | `rom.bin`: boot menu and factory/rescue tool (now replaced) |
| `0x0A6000` | UBoot (mtd4) | Vendor U-Boot 2008.10 (still present, unused) |
| `0x0D6000` | Linux (mtd0) | Kernel + initramfs |
| `0x95B000` | varfs (mtd11) | `/var` cramfs (web UI) |
| `0xEFE000` | PIB (mtd5) | Per-unit product info (MAC, keys): **never write** |
| `0xF00000` / `0xF40000` | DB / DB_bak | Settings |
| `0xF20000` / `0xF60000` | Log / Log_bak | Logs |
| `0xF80000` | User (mtd1) | `/opt` cramfs |

`mtd0` is declared as `0xD6000`–`0xF7F000` and **overlaps** varfs, PIB, DB and Log: never
write a whole `mtd0` image.

- **Vendor U-Boot**: never `saveenv` (its env offset `0x6E0000` lies inside the Linux image).
- **Our U-Boot**: never `saveenv` in experiments either; its env at `0x60000` holds the
  board's settings.
- No SPI programmer is on hand: a bad write to the loader area bricks the camera.

Byte order: the chip stores each 32-bit word byte-reversed. A dump read through Linux is in
raw flash order (header reads `18MG…`), the order a programmer clip and OpenIPC's `defib`
use.

GPL source: [TRENDnet GPL page](https://www.trendnet.com/support/gpl-source-codes.asp?page=7)
(`GPL_TV-IP862IC(1.0.1.4311).tar.gz`): Linux 2.6.28 (Grain Media SDK 1.1), BurnIn SDK,
U-Boot 2008.10. No ISP/capture/codec sources.
