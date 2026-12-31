# TV-IP862IC (GM8126 + OV9710) camera support: plan

Working plan for the `gm8126-tv-ip862ic` branch of rggammon/linux (based on
OpenIPC/linux `grainmedia-gm8126`). It is written so that each stage can be
picked up in a fresh chat with no other context. **Drop this file and
`tv-ip862ic/` before sending any upstream PR.**

Upstream tracking issue: OpenIPC/linux#846 (sensor + ISP210 structure and plan).

## Goal

Raw RTSP video (and later PTZ) from the TRENDnet TV-IP862IC on OpenIPC:

```
OV9710 (raw Bayer, 10-bit parallel) -> ISP210 (demosaic/3A) -> capture/scaler
  -> /dev/videoN (YUV) -> MCP200 H.264 (/dev/video0, gm-mcp200) -> divinus RTSP
```

## Decisions so far

- **ISP model: Anyka-style.** ISP pipeline and 3A live in the kernel, with
  standard V4L2 controls. AE needs no tuning file; decide in 5e whether later
  tuning does (like the vendor's `isp_ov9710.cfg`). Closest to the vendor architecture
  (`fisp0.ko` + `fisp_gm_ae.ko`/`fisp_gm_awb.ko` + per-sensor cfg), and it has
  precedent in OpenIPC (Anyka AK39xx). Rejected for now: rkisp1-style (3A in
  userspace via libcamera; majestic/divinus don't use libcamera, and the 726 MHz
  FA626 is slow).
- **Streaming target: divinus** (MIT, official OpenIPC project). Template: its
  Anyka V4L2 backend `src/hal/plus/ak_v4l2.c`. majestic has no GM8126 build;
  use it only if OpenIPC builds one.
- **Sensor driver:** a standard V4L2 sub-device for OV9710 (I2C 7-bit `0x30`,
  chip ID `0x97 0x11`; same ID as OV9712).
- **Small PRs, one topic per stage**, each useful alone, rather than one big
  drop. The table under [Stages](#stages) maps them.
- **IR-cut and IR LEDs: driven by divinus through GPIOs**, as on OpenIPC's other
  boards (OpenIPC/linux#396, #441). A V4L2 sub-device with
  `V4L2_CID_BAND_STOP_FILTER` is offered as an alternative in OpenIPC/linux#846
  and OpenIPC/divinus#124; switch if OpenIPC prefers it.

## Lab setup

Three roles. They can be on one machine.

| Role | What | Current choice |
|---|---|---|
| Lab host | USB-serial to camera console, TFTP server, chat runs here | Local `blobfish` laptop: run serial, `/srv/tftp` and `bbt.py` directly. `sumo-host` is only a Windows-PC alias; never SSH to it or from geoduck-tools back to this laptop. Initiate the only needed SSH (`geoduck-tools-ryan`) and file transfers here. Debian 13, 192.168.50.217 wired (.63 Wi-Fi); 2 cores/3 GB, so don't build kernels here |
| Build host | Cross toolchain, kernel tree | geoduck-tools LXC (`ssh geoduck-tools-ryan`; it has `gh` auth for pushing) |
| Camera | 192.168.50.6, console on its serial header | on the bench, cabled to blobfish |

### Lab host (Linux)

Set up 2026-12-23 on blobfish:

- Installed: `python3-serial python3-paramiko picocom tftpd-hpa u-boot-tools gh`
  (`arm-linux-gnueabi-gcc` was already there). User `ryan` is in `dialout`;
  passwordless sudo works on the laptop (this is not the NAS).
- Serial: FTDI FT232R, 3.3 V, TX/RX/GND only (leads are fragile; they have broken
  once). Use the stable path
  `/dev/serial/by-id/usb-FTDI_FT232R_USB_UART_A9842D9U-if00-port0` (= `/dev/ttyUSB0`).
  - Our U-Boot and OpenIPC: **115200**. Stock vendor U-Boot/kernel: **38400**
    (stock console is a root shell, prompt `#`).
  - Catch our U-Boot with Ctrl-C during its 2 s autoboot (`Hit Ctrl-C`, prompt `OpenIPC # `).
  - Interactive: `picocom -b 115200 /dev/ttyUSB0` (Ctrl-A Ctrl-X quits).
- TFTP: `tftpd-hpa` serving `/srv/tftp` (owned by `ryan`); staged there:
  `uImage.gm8126-base`, `rootfs.cpio.uImage`, `modules-base.tgz`.
- Repo: sparse clone of this branch at `~/src/linux` (only `PLAN.md` and
  `tv-ip862ic/`; `git sparse-checkout disable` for the full tree). No push auth
  there: commit/push from geoduck-tools, `git pull` on the laptop.
- Logs: `~/camlogs/`.
- **Smoke test:** `python3 tv-ip862ic/tools/tftptest.py [server-ip]` goes stock shell ->
  `reboot` -> catch U-Boot -> `setenv serverip` -> TFTP `uImage.gm8126-base` ->
  CRC32 check -> `run boot_vendor` back to stock. Passed 2026-12-23 (1.1 MiB/s,
  CRC `c450af11`).
- **Build -> boot -> test:** `python3 tv-ip862ic/tools/bbt.py` builds on
  geoduck-tools, verifies/stages SHA256-checked images and modules under
  `/srv/tftp`, RAM-boots, runs `bbt-smoke.sh`, collects console + dmesg, and
  reboots to stock (serial prompt, ping and HTTP 200 required). `--no-build`
  reuses only verified artifacts from the current branch HEAD; `--test script.sh`
  replaces the smoke test. Both clones must have the same committed HEAD.
  Run `sg dialout -c 'python3 tv-ip862ic/tools/bbt.py'` if the current login
  predates the `dialout` group change; no root execution is needed.
  - CLI/env: `--port`/`CAM_PORT`, `--server-ip`/`CAM_SERVER_IP`,
    `--camera-ip`/`CAM_IP`, `--build-host`/`CAM_BUILD_HOST`,
    `--tftp-dir`/`TFTP_DIR`, `--log-dir`/`CAM_LOGS`.
  - Private logs: `~/camlogs/bbt-YYYYmmdd-HHMMSS/` (`build.log`,
    `console.log`, `dmesg.log`, build manifest and success result). Never commit
    raw logs: boot output contains board identifiers. First-login RAM password:
    `CAM_RAM_PASSWORD`, default `~/camlogs/openipc-ramboot-pw.txt`, mode 0600;
    password exchanges are not recorded.
  - Exact kernel suffix is retained: modules go under `/lib/modules/$(uname -r)`.
    Host `modules_install` supplies dependency indexes; the RAM rootfs has no
    `depmod`. I2C chardev is built in. No need to alias `/lib/modules/7.3.9`.
  - Checks/unmounts the SD partition before reboot, including an otherwise
    unmounted card (temporarily mounted read-only). An `openipc/BOOT` flag or SD
    check error fails the cycle; recovery explicitly selects `boot_vendor`
    rather than deleting the flag. Silent/unrecognized console asks for a
    power-cycle (noninteractive runs fail with that instruction).
  - Before ISP/capture tests use `--watchdog 25`. It arms the hardware
    `/dev/watchdog` with a two-second feeder and recovers by expiry. First
    prove recovery with `--watchdog 25 --watchdog-expire`: no test script
    or modules are run/installed, and default autoboot must return to stock
    without commands. Keep logs under `~/camlogs/`.
- **serverip:** the camera's flashed U-Boot env has `serverip=192.168.50.70`
  (the old Windows lab host). Either give the lab host that address, or each
  session run `setenv serverip <lab-host-ip>` **without `saveenv`**.
- Camera tools and notes are in this tree under [`tv-ip862ic/`](tv-ip862ic/README.md)
  (`tools/`: `ramboot.py`, `ouboot-ram.py`, `oipcshell.py`, `serialcon.py`,
  `tftp-serve.py`, `camlib.py`, `stock-checks.py`, ...). They were written on
  Windows: port names (`COM10`) and the secrets path (`C:\geoduck\secrets.local`)
  are hard-coded in the legacy tools. Use `bbt.py` for the portable loop;
  `oipcshell.py`/`oipcssh.py` now share a configurable password path. The old
  loader tools are historical and are not used by this loop.
- Secrets (camera web/telnet logins) are in the owner's private `secrets.local`
  (not in this tree). Never paste them into issues, commits or logs that leave
  the lab. The stock web-CGI survey and security notes also stay private.

### Build host

- geoduck-tools (Debian Trixie LXC on the NAS): `ssh geoduck-tools-ryan`,
  work under `/mnt/scratch/geoduck-tmp/` (**never `/tmp`**: it is RAM).
- Kernel tree: `/mnt/scratch/geoduck-tmp/oipc-linux`, branch `gm8126-tv-ip862ic`,
  `.config` from `/mnt/scratch/geoduck-tmp/config-321-2`.
- Scripts copied from Windows need CRLF -> LF (`dos2unix`).
- `bbt-build.sh` uses the existing `.config` and `-j4`, checks the branch/HEAD and
  tracked cleanliness, and serializes builds with `flock`. Its new output and
  module staging directories are `/mnt/scratch/geoduck-tmp/bbt-build.*`;
  it does not touch the older untracked artifacts in the kernel tree.

### Build

```sh
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- W=1 -j4 \
    zImage modules grainmedia/gm8126-tv-ip862ic.dtb
cat arch/arm/boot/zImage arch/arm/boot/dts/grainmedia/gm8126-tv-ip862ic.dtb > zImage-dtb
mkimage -A arm -O linux -T kernel -C none -a 0x8000 -e 0x8000 -n gm8126 -d zImage-dtb uImage.gm8126
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- INSTALL_MOD_PATH=$PWD/modstage modules_install
tar -C modstage -czf modules.tgz lib/modules
```

`bbt.py` uses this board DTB, W=1, scratch compiler temporaries and the
bound sensor's verified ID. Required config and validation caveats are in
`tv-ip862ic/notes/stage-2-sensor.md`.

### Boot (RAM only; nothing is written to flash)

Flash layout today: OpenIPC nsboot + our U-Boot (rggammon/u-boot
`gm8126-coexist`, `97b770c7`) in front of the untouched vendor images.
`bootorder=mmc vendor`: no SD flag file -> stock TRENDnet firmware boots.

- **Net boot:** catch U-Boot, then
  `setenv serverip <lab-host>; setenv netfile_kernel uImage.gm8126; run boot_net`
  (initramfs = `rootfs.cpio.uImage`, the OpenIPC test rootfs `test-gm8126-321-2`).
- **SD boot:** card with `openipc/BOOT` (flag), `openipc/uImage.gm8126`,
  `openipc/rootfs.cpio.uImage`; or `setenv sdfile_flag openipc/uImage.gm8126; run boot_mmc`.
- **Modules into the RAM rootfs:** the rootfs expects `/lib/modules/7.3.9`
  but our kernel is `7.3.9-g<sha>`; unpack `modules.tgz` over `/` with
  `gunzip -c modules.tgz | tar x` (BusyBox tar has no `-z`). OpenIPC's automount
  mounts the SD card read-write: `umount /dev/mmcblk0p1` before pulling power.
  Preserve the host-generated `modules.dep`/aliases: there is no target `depmod`.
- **Back to stock:** `reboot` or power-cycle (no SD flag -> vendor).
- Stock reboot from the web UI: `/config/system_reboot.cgi?reboot=go` (digest auth).

### Safety rules

- Before every ISP/capture test, arm the hardware watchdog (20-30 s).
  Prove expiry-to-stock once without ISP/capture access. Stream logs to
  the laptop. Never access capture with clock source 0 until the ISP
  frame-counter/size milestone passes in that boot with the sensor still
  streaming; sensor I2C/XCLK alone is not evidence of CAP0_CLK.
- Register addresses, values and sequences used in drivers must come from the
  datasheet, real-camera dumps, logged runs of the stock firmware (QEMU or
  camera), or open-source code with a compatible licence. Record the source
  in the stage note.
- Vendor-module disassembly may check or explain that evidence, but must
  not be the only source. Independently confirm Stage 1 facts marked only
  "vendor code" before using them, and list anything not confirmed.
  Never copy vendor code.
- **No flash writes** without an explicit, gated, CRC-verified plan approved by
  the owner. No SPI programmer is on hand: a bad loader write bricks the camera.
- **Never `saveenv`** in experiments.
- Never drive **GPIO0 pin 19** low: it is an active-low reset line (probably
  flash HOLD#/RESET#); low hard-hangs the board.
- Never leave **GPIO0 pin 6** on: it powers the IR-cut filter. Pulse it for 100 ms,
  and only through `tools/ircut.c` or divinus.
- Don't read the BME block (0x92D00000) raw.
- Don't run `sudo` on the TrueNAS host (geoduck). The container is fine.
- The pan mechanism is mechanically strained: small PTZ moves only, never ONVIF
  `ContinuousMove`.
- Nothing goes to GitHub (issues, PRs, comments, pushes to OpenIPC) without the
  owner's go-ahead. Keep the MAC address and room photos/frames out of posts.

## Hardware facts

Current board facts, verification status, evidence, PR targets and corrections
have one home: [the board-facts ledger](tv-ip862ic/notes/tv-ip862ic-board-wiring.md).
Its resource map preserves the former table here. Stage reports are dated
evidence and fact-change indexes, not independent current-fact inventories.

Baseline on this branch (2026-12-22): OpenIPC kernel net-boots; OV9710 answers
at `0x30` (so its clock already runs after U-Boot); `gm-mcp200` gives
`/dev/video0`; `gm-cap020` loads but binds to the reference DTS's OV7725
(0x21, absent), so no capture node.

## References

On geoduck-tools:

| What | Where |
|---|---|
| GM8126 datasheet rev 0.4 (private split reference) | `/mnt/scratch/geoduck-tmp/gm8126-ds/` on geoduck-tools; `~/ref/gm8126-ds/` on laptop. Start with `README.md`, look registers up in `registers.tsv`, then read the chapter; use `figures.tsv` and `figures/pNNN.png` for diagrams (text is scrambled). Ch. 4 PMU, 19 capture, 20 ISP, 22 scaler, 26 I2C, 27 GPIO. Cite section/PDF page; never commit or publish the document. |
| Datasheet PDF, TRENDnet GPL (2.6.28 kernel, BurnIn SDK, vendor U-Boot) | `/mnt/ryan/trendnet-camera/vendor/tv862i-GPL/` |
| BurnIn bare-metal ISP/capture/I2C sensor code (OV9655) | `.../tv862i-GPL/burnin_sdk1.1/burnin/code/{isp,I2C_CMOS,VideoCapture,scaler}` ("All rights reserved": read, don't copy) |
| Stock firmware unpacked (vendor modules, `dvr/isp_conf/isp_ov9710.cfg`) | `/mnt/scratch/geoduck-tmp/trendnet-fw-1.0.1/unpacked/rootfs/` |
| Vendor modules of interest | `fisp0.ko`, `fisp_common.ko`, `fisp_ov9710.ko`, `fisp_gm_ae.ko`, `fisp_gm_awb.ko`, `fcap200_isp.ko`, `fcap_common.ko`, `fscaler0.ko`, `favc_*`, `fmcp_drv.ko`, `frammap.ko` |
| D-Link DCS-942L GPL (same SoC; platform code, no video) | `/mnt/scratch/geoduck-tmp/dlink-dcs942l/` |
| QEMU models incl. GM8126 | `/mnt/scratch/geoduck-tmp/qemu-bench` (OpenIPC/qemu-bench) |

In this tree (`tv-ip862ic/notes/`):

- `isp210-2026-12-18/{day,night}/`: stock ISP register windows, OV9710
  `i2cdump`, `/proc` ISP state.
- `stock-reference-2026-12-22/`: stock capture and scaler register dumps.
- `openipc-uboot-coexist/README.md`: loader install, boot-loop root cause.

Open code to read:

- OV9712 sensor drivers (same chip ID): Xiaomi-Dafang
  `drivers/sensors/ov9712/ov9712.c` (Ingenic, V4L2) and OpenIPC
  `glutinium/hisi-sensors/omnivision_ov9712_plus`.
- Anyka ISP driver (`ak39_isp2`) in OpenIPC's Anyka kernel trees: the model to
  follow for in-kernel ISP + tuning file.
- divinus `src/hal/plus/ak_v4l2.c`: V4L2 backend for the streaming side.
- Mainline examples: `drivers/media/i2c/ov9650.c`, `ov772x.c` (already used by
  `gm-cap020`), `drivers/media/platform/rockchip/rkisp1/` (structure only).

### `isp_ov9710.cfg` in brief

INI, 24 `[ISP_*]` sections, mixing register parameters and software policy (checked: `FCS_PROP`
-> `+0xE0`, `SHDC OFFSET` -> `+0x70`, `RB_KXU` -> `+0x440` match the stock dump).
`ISP_INFO` (ISP210P, OV9710, GM_AE, GM_AWB), `ISP_FUNC` (block enable mask
`0x00703A39`), `ISP_ADJ` (8 gain thresholds -> NR/sharpness/crosstalk/DPC
levels), `ISP_BLC`, `ISP_RMC` (big LUT), `ISP_DPC`, `ISP_RDN`, `ISP_CTK`,
`ISP_SHDC` (lens shading), `ISP_CDN`, `ISP_CC` (3x3 matrix, 12-bit),
`ISP_GM` (gamma), `ISP_CS`, `ISP_CE`, `ISP_HR`, `ISP_IE`, `ISP_YCC`, `ISP_SP`,
`ISP_SPLPF`, `ISP_FCS`, `ISP_BCS`, `ISP_AE` (empty: defaults in `fisp_gm_ae.ko`),
`ISP_AWB` (per-mode R/G, B/G bounds and gains), `ISP_AF` (empty).

## Stages

Each stage: one chat, a short notes file (`tv-ip862ic/notes/stage-N-*.md`),
and, where it makes sense, a small PR. Update this plan's status table at the end of each stage.

### Stages and PRs

State on 2026-12-30. "Fork" means done and tested, but not sent.

| Stage | Topic | PRs | State | Waits for |
|---|---|---|---|---|
| 0 | Lab, SD, watchdog | OpenIPC/linux#770, #837 | merged | |
| 1 | Data path research | none | done | |
| 2 | Board DTS, OV9710 | OpenIPC/linux#856 | merged | |
| 3 | ISP210, capture link, first picture | OpenIPC/linux#928 | merged | |
| 4 | Streaming | divinus: UYVY in the generic V4L2 backend of OpenIPC/divinus#72 | works on the camera | divinus#72 |
| 4 | Shared RTSP code | divinus: small fixes; queues per viewer, if wanted | fork, to be split | nothing |
| 5a | Automatic exposure | OpenIPC/linux#976 | open | review |
| 5a | H.264 colour range | linux: `gm-mcp200` | fork, one fix left | on hold (owner) |
| 5b | IR-cut and IR LEDs by request | OpenIPC/divinus#123, #124 | open | review |
| 5c | White balance | linux: AWB in `gm-isp210` | next | |
| 5d | Automatic day/night | linux: SAR ADC; divinus: switching, greyscale | not started | 5c preferred, not required |
| 5e | Fine-tuning | linux: noise, low-light frame rate | not started | 5c |
| 6a | Pan/tilt | to be decided | not started | |
| 6b | Wi-Fi, audio | probably configuration only | not started | |
| 6c | Device image | OpenIPC/builder profile | not started | 4, 5b, 6b |

**Our camera first, shared improvements separately.** A PR carries the minimum
this camera needs. Improvements to code other cameras use are offered on their
own, so that neither holds up the other.

### Stage 0: lab and tools

- Move serial + TFTP to the Linux lab host; set or override `serverip`.
- Make the camera tools portable (`--port`, secrets path from env), confirm
  `ramboot`/net-boot/console capture work from Linux.
- Check what the qemu-bench GM8126 machine models (ISP210? capture? I2C
  sensor stub?) and whether our kernel boots in it. Decide whether emulation is
  worth using for Stage 3.
- A one-command "build, stage to TFTP, net-boot, run a test, collect logs" loop.

**QEMU decision (corrected in Stage 2, 2026-12-23):** Stage 1 inspected an
outdated clone (`d59fea7`). A separate clean qemu-bench `origin/master` clone
at `b50d2a638d01` builds, has `gm-isp210` and `sensor=ov9710`, boots our
kernel (sensor ID `0x97 0x11`), and runs a private stock flash copy with
`-global gm-sys8126.chip-id=0x81262200`. Its GM8126 regressions pass.
Use QEMU for probe, I2C, interrupts, statistics, exposure and capture-flow
tests. Source inspection confirms that it does not enforce the CAP +0x3c
path source selector or implement the ISP image-processing registers:
routing, image quality and real DMA/sync acceptance still need hardware.
The old clone and its local changes were left alone. Reproduction and
measurements: `tv-ip862ic/notes/stage-1-architecture.md`, section 5.

**Exit:** a kernel built from this branch net-boots from the Linux lab host,
and a script returns the camera to stock afterwards.

### Stage 1: data path and architecture

- How do sensor -> ISP210 -> capture -> scaler connect on GM8126? Sources:
  datasheet Ch. 20 and the capture chapter, `fcap200_isp.ko` symbols ("capture
  link"), BurnIn `isp/` + `VideoCapture/`, stock register dumps, the qemu model.
- Sensor bus: 10-bit raw parallel? sync mode, pixel clock source (PMU divider
  for "cmos clk out 24545454 Hz"), reset/power-down GPIOs (if any).
  Stage 2 overturned the SoC-clock inference: X1 supplies independent 24 MHz.
- Compare the GM vendor stack (fisp0 + gm_ae/gm_awb + cfg) with Anyka
  `ak39_isp2` (entities, buffers, how tuning is loaded, control interface) and
  with how `gm-cap020` is structured today.
- Map `isp_ov9710.cfg` sections to ISP210 registers (Table 20-2).

**Deliverables:** architecture note (media graph, register ownership: which
driver touches what), cfg -> register map. Completed research:
`tv-ip862ic/notes/stage-1-architecture.md` and
`tv-ip862ic/notes/stage-1-isp-register-map.md`. No issue update in this stage;
owner approval is still required before posting anything to #846.

**Findings:** stock capture, not ISP image DMA, owns frame output. ISP
statistics do use separate DMA buffers (vendor sizes recorded in the note);
they can remain disabled for the first fixed-exposure/WB experiment.
ISP -> cap0 local-video bus is strongly supported, but exact wiring is not
drawn in the inspected figures and needs a RAM-boot selector test.
CAP +0x3c path source selectors must change from 1 (`0x4140`) to 2
(stock `0x8180`), including per-frame list writes; changing only +0x44
embedded-sync bit is insufficient. Stock SRCIF is `0x00080000`, and vendor
code selects cap0 PMU +0x28[21:20]=0. Stage 2 hardware testing established
independent 24 MHz sensor XCLK: neither SoC CMOS divider +0x70[29:24] nor
ISP/VCAP MCLK divider +0x7c[15:12] supplies it on this board.
The ISP's own YUV/raw image DMA is a datasheet-supported, untested diagnostic
fallback, not a decision to replace capture ownership.

### Stage 2: OV9710 sensor driver + board DTS

- V4L2 sub-device driver `drivers/media/i2c/ov9710.c`: power/reset, ID check,
  one 1280x800 Bayer10 mode using verified initialization order, not a replay
  of the running `i2cdump`; stock ISP expects BG at its input. Exposure/gain
  controls (V4L2_CID_EXPOSURE, V4L2_CID_ANALOGUE_GAIN), fixed orientation
  initially; test pattern only after its sensor control is verified.
  No invented reset/PWDN GPIO: wiring is unknown, vendor uses software reset.
- Board DTS `gm8126-tv-ip862ic.dts`: sensor at 0x30 on i2c0, clocks, pin-mux,
  LED, buttons, IR-cut line names, watchdog; MCU at 0x13 as a comment only.
  Audit the direct-YUV reference cap pinctrl against Bayer pad functions.
  Use the independent 24 MHz sensor-board oscillator; do not claim the
  SoC CMOS output or its pad. Preserve GPIO0 pin 19.
  Describe the sensor output endpoint; add ISP/capture links in Stage 3.
  Cap0 remains disabled. The later ISP crop is
  (0,40)/1280x720, not a sensor 720p crop.
- Draft PR (board DTS can go first: LED/buttons/IR-cut are useful alone).

**Exit:** `ov9710` probes and verifies ID from the DTS, fixed mode/control
writes are checked against stock facts, and the sensor format is correct.
Media/subdev-node visibility requires the bridge registration in Stage 3a;
do not require a capture node or a picture from the sensor driver alone.

**Completed 2026-12-23:** 24 MHz fixed-day-mode/board validation, all 256
sensor readbacks, controls, standby/clock-reference cleanup, injected error,
rebind, Ethernet/MCP200, rear WPS LED and Reset. GPIO19's mux was preserved;
the pin is reserved/input-high and IR-cut pins are not driven.
Owner deferred WPS-switch testing and accepted unused night-only `0x7e`
as unconfirmed. CMOS commits are removed from this series and retained on
`gm8126-cmos-clock`; full old-series backup is
`gm8126-tv-ip862ic-before-clock-fix`. Sources, FCC board facts, measured
clock discriminator and baseline validation caveats:
`tv-ip862ic/notes/stage-2-sensor.md`.

### Stage 3a: ISP subdev and capture-link plumbing

- ISP210 platform driver skeleton (`drivers/media/platform/grainmedia/gm-isp210.c`):
  power (U-Boot leaves ISP off), clocks, reset, ISP-owned IRQs/statistics
  resources, register/LUT map, two-pad entity, sensor binding and control/
  stream propagation. CPU register programming first; no command DMA.
- Extend `gm-cap020` and its bridge/media registration, preserving the direct
  YUV-sensor route: negotiate ISP output 1280x720 instead of hardcoded
  640x480; check whether its two-pixel line margin also applies to the ISP
  route before removing the width-minus-two workaround. With capture
  clocked from the sensor's pixel clock, accessing the capture block while
  that clock is absent permanently stalls the bus (OpenIPC/linux#567).
  Establish the running input clock before capture-register access.
  Use local-video source 2 at CAP +0x3c in startup
  and frame-list writes; separate-sync SRCIF +0x44; documented clock source.
  Audit the names/values listed in the architecture note against Ch. 19;
  do not delete stock ALBUM/DI/list-mode behavior on documentation alone.
- Capture retains vb2 frame buffers, linked-list DMA and IRQ32. ISP owns
  its optional statistics DMA/IRQs, not a duplicate full-frame queue.
  For the first experiment disable ISP image DTO, DFS and all statistics:
  no ISP DMA buffers required then. Allocate DMA-API statistics storage
  before enabling those engines in later work; never reuse stock addresses.
- Fixed sensor exposure/gain and ISP WB/black/matrices/geometry first;
  bypass optional uninitialized LUT/3A blocks. Follow the ordered checklist
  in the register-map note. Arm capture before upstream streaming.
- Budget packed720p frame memory (1,843,200 bytes per buffer) with encoder
  allocations and actual available kernel RAM before choosing CMA.
  Use DMA/vb2 APIs and cache synchronization, not vendor `frammap`.

**Exit:** coherent sensor -> ISP -> capture graph and safe start/stop/error
paths; RAM-boot validation distinguishes local-video selectors 1 vs 2.
QEMU flow tests do not replace hardware routing/frame/DMA acceptance.

### Stage 3b: first frame

**Coordinator revision and result (2026-12-23):** late DT patterns do not
replace live data on this route. Recurrent hot pixels/source control confirm
the link; revised M2 passes by light/gain response. Own sRGB gamma gives an
owner-confirmed recognizable, correctly coloured/oriented M3 image; 300
contiguous frames and 20 start/stop cycles pass. M4 DMABUF output decodes to
exactly ten seconds, with sufficient 24 MiB CMA. A later one-boot exposure
discriminator preserves gain response and sensor registers before MCP200
load, with it idle and while encoding: record scene light, not an encoder
exposure fault. Fixed exposure still needs Stage 5 automation/tuning.
Production tuning is not qualified; details in the Stage 3 note.

- Stream on; capture a packed YUV 1280x720 frame from the ISP's centered
  1280x800 crop, privately save to SD/TFTP, and check exact length, geometry,
  chroma order/range and repeated start/stop. Fixed exposure/WB is fine;
  validate ISP counters/sizes and capture DMA completion separately.
- If local-video handoff remains blocked, stop with measurements and ask
  the owner before implementing the assessed ISP-direct YUV/raw DMA
  diagnostic fallback. Its pitch/raw12 packing and completion path still
  need hardware validation; it is not the selected production architecture.
- Feed the frame to `gm-mcp200` and write an `.h264` file.

**Exit:** a recognisable image, and an H.264 file that plays.

### Stage 4: streaming with divinus

- Separate divinus GM8126 V4L2 backend, based on the Anyka lifecycle but
  using UYVY and capture EXPBUF -> MCP200 DMABUF without CPU raw access.
  One native 1280x720 H.264 RTSP stream only; no audio, OSD, sub-stream,
  JPEG or PTZ. Manual V4L2 gain/exposure remains available while streaming.
- Exact device-tree/platform and QUERYCAP driver/card discovery; capture
  timestamps, SPS/PPS + requested IDR for new viewers, bounded nonblocking
  per-client encoded queues, clean stop/restart and external BBT watchdog.
- RAM-only static build, LAN passwords, no service/flash installation.
  Firmware packaging belongs to the later board/profile work.

**Exit:** VLC plays RTSP from the camera on OpenIPC.

**2026-12-24 automated qualification passed:** divinus fork branch
`gm8126-v4l2`, native RTSP at 30.012..30.014 fps, 54,026 decoded frames
over 30 minutes, zero capture gaps, two clients, ten reconnects with
SPS/PPS + IDR, ten clean restarts. Steady divinus CPU 7.57%, total 9.90%;
RSS 1,596..1,600 KiB and free CMA 8,532 KiB. Stock recovered.
Owner confirms smooth dim-room video and live delay under 0.5 s.
Colour remains muted in low light, with no automatic illumination
adaptation under fixed manual controls. Decoded-frame/player range
attribution remains unqualified.
Full-range H.264 metadata is a deferred kernel issue, not a divinus
workaround. Details: `tv-ip862ic/notes/stage-4-divinus.md`.

**Preparing the PRs (after OpenIPC/linux#928 merges):**

0. **Use the generic V4L2 backend, not our own (researched 2026-12-29).**
   OpenIPC/divinus#72 (difanz, for the FH8626) does what our backend does: one
   capture node, M2M encoders, DMABUF between them, devices found by what they
   can do. It also brings audio, snapshots, OSD and MP4, and uses divinus's
   normal RTSP code. OpenIPC/divinus#102 (Ingenic T23) is a separate one, for a
   media-controller pipeline. master only has the Anyka one.
   - #72 takes NV12 only; our capture and encoder are UYVY only. About 50
     changed lines (fork branch `v4l2-uyvy`) make it work on the camera.
   - **Camera results:** 10 restarts, 10 connections (1.3 s to the first picture),
     10.5% CPU, RSS 1.5 MB. With #72's 4 raw buffers it lost 6% of the frames at
     1 Mbit/s with two viewers, and up to 19% at 4 Mbit/s: encoding and sending
     takes up to 50 ms, and it gives the raw buffer back after sending, so
     `gm-cap020` runs dry and loses two frames to restart. **With 6 raw and 2
     coded buffers: no gaps** in 30 s runs with one and two viewers at 4 Mbit/s,
     and 4.7 MB of CMA left. Our own backend with its queues lost 2 frames in
     two of those runs.
   - A viewer that hardly reads costs the others one pause of about 1 s, with
     divinus's normal RTSP code. So the queues aren't needed.
   - Still to do: 30 minutes, in daylight, with the final numbers.
   - Its greyscale uses `V4L2_CID_COLORFX` or `V4L2_CID_SATURATION` on the
     capture node: offer one of them from the ISP driver in 5d.
   - The maintainer (wberube, alone on the project) asked in #102 for PRs that
     touch one component, HALs separate from shared code, and MIT licences.
   - Next, with the owner's go-ahead: report the result on #72 and offer the
     change to its author.
1. **Fallback, if #72 stalls: our own backend, minimal.** `gm8126_hal.c`,
   `gm8126_v4l2.c` and the platform hooks in `media.c`, `main.c` and
   `hal/support.*`. Send through divinus's normal RTSP code (`rtsp_create()`,
   `save_video_stream()` as for other chips). Drop the exposure command line, the
   501 answer for most web requests, the strict configuration check and the weak
   stack guard, unless a test shows they're needed.
2. **Test that before sending it:** 30 minutes with two viewers, reconnects and
   restarts as in stage 4, plus one deliberately slow viewer. Record what the
   slow one does to capture gaps and to the other viewer.
3. **Shared fixes, own PR:** `rtsp_finish()` frees the connection list before the
   threads end; `__connection_list_add()` resets the wrong pointer on error; the
   list is read without its lock before `select()`. Check them against
   OpenIPC/divinus#50, #99 and #119, and test on their own.
4. **Queues per viewer: dropped.** The test above shows no need, and the
   maintainer finds RTSP rewrites a burden (#102).

### Stage 5: picture quality

One topic per sub-stage. **Exit for all of stage 5:** image quality close to
stock in daylight, indoor light and IR night.

Prompt the owner before any test requiring lights or live image observation;
do not start an unattended viewing window before they confirm readiness.
**Put the filter in its day position before judging colour** (`tools/ircut.c`,
or divinus at start), and record it: it stays where it was last left, across
boots. With the filter out, infrared makes the picture pale and purple.

### Stage 5a: automatic exposure

**Rewritten on upstream's driver, 2026-12-30** (branch
`grainmedia/gm8126-isp210-ae`, half the size of the qualified version):

- One threaded interrupt instead of two interrupts and a worker. No guard bytes,
  snapshots, counters or `log_status`; those were for bring-up.
- The sensor's own controls are the record of what is set, so a failed write
  can't leave it wrong. AE tries again after about a second.
- Its control handler lives from the sensor's bind to its unbind and shares the
  sensor's lock. With separate locks, lockdep found an inversion.
- Dropped: the exposure bias control, and slower steps on clipped scenes. Digital
  gain now belongs to automatic gain, and also fills the steps of the sensor's.
- Added: the mains frequency control (off, 50, 60 Hz). OpenIPC/divinus#72 sets it.
- QEMU and camera results are in `tv-ip862ic/notes/stage-5a-exposure.md`.

**Two ways, tried on the camera 2026-12-30:** (`~/camlogs/ae5`, `ae6`)

- `DEST_YCRANGE`, bit 3 of the ISP's `0x3c`: no effect at all, set while
  streaming or before.
- Gamma table ending at 64 and 940 instead of 0 and 1023: Y becomes
  0.858 * Y + 15.5 (ideal 0.859, 16). Chroma scales the same, 2% less than it
  should, which the RGB to YCbCr matrix could make up for. Every player then gets
  the brightness right without a label. But JPEG expects the full range.

**Stock labels its stream (measured 2026-12-30 over RTSP):** H.264 720p with
full-range Y (9-255, 0.7% below 16) and the full-range flag set, no colour
matrix given; its MJPEG has the same values. `DEST_YCRANGE` is off, day and
night. It probably only applies to the ISP's own image DMA, which neither stock
nor we use (a guess: it is in the memory format register).

**So: label it, as stock does, but smaller than the patch below.** The range flag
and the matrix from the source format, primaries and transfer "unspecified".
Snapshots keep the full range that JPEG wants. The gamma variant is the fallback.

**Separate PR, needs nothing:** the H.264 colour range and matrix in
`gm-mcp200`. First make `TRY_FMT` replace invalid colour values instead of
returning `-EINVAL`.

**Stage 5a qualified 2026-12-27:** in-kernel source-0 AE, target 70,
two-frame settling, exposure/gain/limited digital-gain priority and
standard auto/manual/bias controls. Automatic exposure/gain defaults
were enabled in a separate final tested commit; no-options divinus works.
Owner light/flashlight/lens-cover tests settle in about two seconds
without pumping; a 12-minute unchanged-setting interval passes stability.
Thirty-minute decoding, 20 clean restarts and injected failed-stop restart
pass. Guarded AE/AWB DMA is allocated once per device; image/command/
histogram DMA remains off, debug parameters/view are removed.
Separate H.264 VUI commit reports full range/BT.601/sRGB and decoded frames
match raw within normal compression. Owner stock-day snapshot comparison
accepts similar brightness. Quiet streaming has zero capture gaps,
10.06% total/6.98% divinus CPU and fixed RSS/CMA; the diagnostic-heavy
run's capture gaps and bounded 264-KiB heap watermark are reported, not hidden.
Stock recovery passes. No sensor/DTS/binding, startup-check or unbind
changes.
AWB, denoise, night mode, IR-cut actuation and slower fps remain outside 5a.
Details: `tv-ip862ic/notes/stage-5a-exposure.md`.

### Stage 5b: IR-cut filter and IR LEDs, by request

**Done 2026-12-29.** GPIO20 is the direction (1 = night) and also switches the
IR LEDs; GPIO6 powers the filter and must never stay on. A 25 ms pulse is
enough, 100 ms is used; stock's 2 s isn't needed. divinus goes to day at start
and switches by `/api/night`; the LEDs can be switched separately.
- PRs: OpenIPC/divinus#123 (GPIO interface version 2, which this kernel needs)
  and #124 (`ir_cut_enable_pin`).
- **Left to do:** repeat the 10-minute stream without the GPIO monitor. Six
  capture gaps were logged with it running, and not explained.
- A crash during the pulse leaves GPIO6 on until divinus starts again, as on
  other divinus boards. To be looked at separately, for all of them.

Details: `tv-ip862ic/notes/stage-5b-ircut.md`.

### Stage 5c: white balance

- AWB from the ISP210's statistics to its R/B gains. The AWB statistics DMA
  already runs with AE's, into guarded buffers, and isn't read.
- Standard controls: `V4L2_CID_AUTO_WHITE_BALANCE`, and red/blue balance for
  manual use. Decide on limits, and what to do with too little light or no
  neutral area.
- Day position only. At night the picture will be greyscale (5d).
- Compare with stock in day mode on the same scene: daylight and lamp light.

**Exit:** a white or grey object looks neutral in daylight and lamp light,
without drifting or pumping, and the owner accepts it next to stock.
**PR:** linux, AWB.

### Stage 5d: automatic day/night

- **Light sensor:** SAR ADC, `ftsar_adc010` on stock, `/dev/ftsar_adc010_0_key`
  or `_dry`. Stock's defaults (1.0.1): threshold 45, offsets 3 and 6. Unknown:
  which input, whether higher is brighter, and whether the IR LEDs disturb it.
  No kernel driver yet; an IIO driver is the obvious form. divinus reads
  `adc_device` as raw integers, majestic uses `/dev/ADC_CH0`: check what fits.
- **Alternative:** switch on AE's exposure and gain, as OpenIPC/divinus#115 does.
  Our own IR LEDs can fool it.
- **Greyscale at night:** divinus's `set_grayscale()` needs a GM8126 version;
  find the simplest place (ISP saturation, or neutral chroma to the encoder).
- Hysteresis and a hold time, so that it doesn't flip at dusk.

**Exit:** goes to night and back by itself, once each, as the room gets dark and
light. **PRs:** linux, ADC; divinus, GM8126 switching and greyscale.

### Stage 5e: fine-tuning

- Noise reduction and sharpness by gain (`ISP_ADJ` tables), and a slower frame
  rate in the dark (`VBLANK`).
- Then decide whether tuning from a file is worth it.
- Optional: all 800 sensor lines instead of the middle 720.

### Stage 6: board features and packaging

- **6a Pan/tilt:** MCU protocol at 0x13 (stock sends relative pan/tilt; see
  `tv-ip862ic/README.md` for the CGI view of it), a small driver or a
  userspace tool; divinus/ONVIF hook if wanted. The pan is mechanically
  strained: small moves only.
- **6b Wi-Fi and audio:** RT5370 USB, and the mic/speaker, already have generic
  drivers: check.
- **6c Device image:** OpenIPC/builder profile, with divinus and its
  configuration for this board.

## Cross-cutting

- **Board facts have one home:**
  [`tv-ip862ic/notes/tv-ip862ic-board-wiring.md`](tv-ip862ic/notes/tv-ip862ic-board-wiring.md).
  Every new board fact goes there in the **same commit as the work that found
  it**, with **status, evidence and target PR**. Correct the current entry
  and log the old/new conclusion under **Corrections**, never silently
  overwrite it. **Every stage report lists the board facts it added or changed.**
- **Board wiring PRs.** Two places:
  - OpenIPC/linux: the board DTS (Stage 2), the per-SoC drivers.
  - OpenIPC/builder: a device profile
    `devices/gm8126_lite_trendnet-tv-ip862ic/` (`br-ext-chip-grainmedia/`
    defconfig + board config, `general/overlay/usr/share/openipc/customizer.sh`
    for GPIOs/sensor/env). Pattern: `devices/ak3918ev300_lite_heimvision-pe3020w/`.
  - Start a draft builder PR early and update it as the board is learned.
- **Compare against stock** at every stage: register dumps, `i2cdump`, and
  frames from the same scene.
- **Keep PRs small** and independently useful (DTS, sensor, ISP skeleton, ...).

## Status

| Stage | Status | Notes |
|---|---|---|
| 0 Lab and tools | loop working; current QEMU verified | Linux `bbt.py` recovery loop verified 2026-12-23. Separate qemu-bench `b50d2a638d01` builds; our kernel boots with `sensor=ov9710`, stock runs with chip ID `0x81262200`, and GM8126 regressions pass. Probe/I2C/IRQ/statistics/exposure/capture flow are testable; CAP source selection and ISP image-register behavior still need hardware. |
| 1 Data path | research complete; hardware discriminators recorded | Capture frame DMA / ISP statistics DMA established; local-video link strongly supported, needs selector test. Separate sync alone is insufficient: CAP +0x3c source 2 is key. All 24 cfg sections mapped (corrected count), ordered init, statistics sizes, ISP-DMA fallback assessment and Anyka comparison in both Stage 1 notes. No driver changes, hardware access or issue posts. |
| 2 Sensor + DTS | 24 MHz fixed-day-mode hardware validation complete; WPS deferred | Independent oscillator confirmed with SoC clock gated; CMOS commits moved to side branch. ID/1280x800 BGGR10, controls, full register comparison, standby/error/rebind, Ethernet/MCP200, rear WPS LED and Reset verified; GPIO19 preserved. Owner deferred physical WPS test and unused night-only `0x7e`; see Stage 2 note for sources/validation caveats. |
| 3a ISP plumbing | M1 and revised M2 passed | Pattern-off mean luma 2.53 -> 17.03 with gain, 50.17 with 4x exposure and 241.93 with flashlight. Live sensor/ISP/source-2 link confirmed. Keep mux 1 and watchdog/clock guards. |
| 3b First frame | OpenIPC/linux#928 merged. M3 and M4 passed; exposure discriminator records scene light | Owner-confirmed own-gamma still, 300 contiguous frames at 30.011568 fps, 20 restarts and native ten-second DMABUF H.264. Same-boot gain9/32/63 response and six sensor registers match with capture alone / MCP200 idle / encoding. CMA stays 24 MiB. |
| 4 divinus | live playback/endurance/reconnect/restart passed; fixed-exposure limitations remain | Separate DMABUF-only native 720p backend; 54,026 frames decoded over 30 minutes, zero capture gaps, two clients, ten reconnects and ten process restarts. 7.57% divinus CPU, RSS 1,596..1,600 KiB, active free CMA 8,532 KiB. Owner confirms smooth video and delay under 0.5 s; muted low-light colour/no automatic adaptation remain Stage 5. Stock recovery passed; AE and full-range VUI decision deferred. |
| 5a Exposure | rewritten on upstream's driver and tested; OpenIPC/linux#976 open | Automatic defaults/manual hold/bias, pre-gamma measurements and digital feedback verified. Owner live and stock-day comparisons pass; 12-minute stable settings, 30-minute decode, 20 restarts and failed-stop recovery pass. Quiet flow is gap-free. These are the first version's; the rewrite's are in the note. H.264 colour range is a separate PR. |
| 5b IR-cut, IR LEDs | working from divinus; two PRs open | Pins, levels and pulse length verified on stock and OpenIPC. 13 moves through divinus, right in all 19 pictures checked; 10 minutes at 30 fps. Six unexplained capture gaps with the GPIO monitor running: repeat without it. |
| 5c White balance | next | The AWB statistics already run with AE's, into one unused buffer: give them two. |
| 5d Automatic day/night | not started | Light sensor, greyscale, switching. |
| 5e Fine-tuning | not started | |
| 6a Pan/tilt | not started | |
| 6b Wi-Fi, audio | not started | |
| 6c Device image | not started | |
