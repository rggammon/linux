# Stage 4: live RTSP with divinus

Work and hardware qualification: 2026-12-24. Source is OpenIPC/divinus
(MIT), fork `rggammon/divinus`, branch `gm8126-v4l2`, current implementation
commit `446710e` (historical test ID). Build checkout:
`/mnt/scratch/geoduck-tmp/divinus` on geoduck-tools. Lab serial, TFTP and
`bbt.py` run **locally on blobfish**; `sumo-host` is a Windows-only alias.
All transfers to/from the build host originate on blobfish.

**Automated qualification passed:** one native H.264 RTSP stream, a
30-minute decoding client, two simultaneous clients, ten reconnects,
and ten divinus stop/restarts. Owner replay feedback: **video is smooth;
the room has little light, so the scene is dim**. In the final requested
live window, the owner confirms **visible live video with delay under
0.5 seconds**. Colour is muted in low light and the camera does not
automatically adapt when room lights are turned on: expected with the
fixed manual controls, not an encoder failure. Decoded-still/player
contrast attribution remains unqualified. Earlier bounded viewing
windows expired before the owner could watch.

## Board facts added or changed

- Added sustained native RTSP/capture cadence, bounded RAM use and CPU
  measurements to the [board ledger](tv-ip862ic-board-wiring.md).
- Extended the encoder qualification with ten reconnects and ten process
  restarts, prompt SPS/PPS + IDR delivery, unchanged 24 MiB CMA budget,
  and owner-observed live delay under 0.5 s.
- No GPIO, clock, physical wiring, light-sensor or IR-filter conclusion
  changed. Manual exposure still does not adapt to illumination.

## Exposure answer and scope

Stage 3's single-boot discriminator established **scene light**, not an
MCP200-induced exposure fault: gain response and the six sensor register
readbacks agree before encoder load, with it idle, and during encoding.
The exact illumination difference in the older overexposed recordings was
not reconstructed. This stage does not reopen that settled discriminator.

The kernel's own sRGB gamma, fixed WB/black/matrices, sensor gain 32,
exposure 821 lines and VBLANK 28 are retained. No automatic exposure,
AWB, denoise tuning, register sweep, GPIO actuation or flash write is added.

## Design

Separate `gm8126_hal.c` / `gm8126_v4l2.c`, not modifications to the newer
GM813x vendor-library backend. Platform detection matches the exact
NUL-delimited `grainmedia,gm8126` device-tree compatible **before** the
legacy detector. It does not probe chip registers or disable a watchdog.

Capture and encoder are discovered through `/sys/class/video4linux` and
`VIDIOC_QUERYCAP`, matching **both** driver and card:
`gm-cap020` / `GM8126 capture` and
`gm-mcp200` / `GM8126 H.264 encoder`. Node numbers are not assumed.
Capture must negotiate 1280x720 UYVY, stride 2560, 1,843,200 bytes.

Four capture MMAP allocations are **exported but never CPU-mapped**.
The encoder imports their DMABUF FDs; only its two compressed-output
buffers are mapped. Raw pixels are never copied or read by divinus.
Encoder source completion returns each raw buffer to capture **before**
compressed delivery. This preserves the Stage 3 buffer/CMA budget.

One H.264 Baseline/CBR stream supports bitrate 32..8000 kbit/s, GOP
1..255, keyframe requests and clean teardown. RTSP PLAY requests an IDR;
each emitted IDR is checked for SPS and PPS. RTP uses capture-buffer
microseconds (`timestamp * 9 / 100`), **not the misleading 60-Hz SPS clock**.

Only this backend opts into bounded per-client encoded queues. The RTSP
thread drains sockets with nonblocking sends; capture/encode never sends
to the network or waits for the RTSP mutex. A slow client drops new access
units and resumes at a requested IDR. A partially transmitted TCP access
unit is completed, not truncated. Other platform transports retain their
previous mode. Slow-client queue and partial-write behavior have focused
host/socket regressions; the hardware clients did not deliberately stall.

Audio, OSD, sub-streams, JPEG/MJPEG, PTZ/ONVIF, night switching, recording
and non-RTSP outputs are excluded with explicit configuration errors.
HTTP returns 501 for unsupported services; only authenticated
`/api/status` is served. No automatic exposure or raw-frame HTTP output.

`system.watchdog: 0` is required; BBT alone owns `/dev/watchdog`.
Capture STREAMON's over-one-second ISP clock proof is allowed to finish
before frame timeouts begin. Errors and normal stops stop capture and both
encoder queues, then release imports, exports, mappings and capture state.

## Build and RAM operation

Static ARMv5TE, soft-float, EABI5 binary built with the existing
`arm-linux-gnueabi-gcc` on geoduck-tools:

```sh
export TMPDIR=/mnt/scratch/geoduck-tmp/divinus-build-tmp
make -B -C src -j4 CC=arm-linux-gnueabi-gcc \
  OPT="-Os -static -pthread -lm -ldl -latomic -march=armv5te -mfloat-abi=soft"
arm-linux-gnueabi-strip -o /mnt/scratch/geoduck-tmp/divinus-gm8126-stripped divinus
```

`readelf` verifies no ELF interpreter and ARMv5TE attributes. A weak
fallback stack guard allows static libc's initialized guard to win.
Link warnings mention unused vendor `dlopen`/hostname paths; this
backend's numeric-LAN-address configuration does not execute them.
The binary runs on the actual OpenIPC rootfs without shared-library
installation. Source-side reproduction and sample configuration are
in divinus `doc/gm8126.md` and `res/gm8126.yaml`.

Tested binary SHA256:
`a4444872e24442f053ce743bbd500982ae215c78da0236083a35c68b8c4e5bf6`.
Kernel: `7.3.9-gd5bcd646ef30`; CMA remains 24 MiB.
The build, rootfs, modules, test scripts, binary and private configuration
were hash-checked before RAM execution. Binary/configuration went to
`/tmp/stage4`; nothing was installed in flash or started as a service.
Both RTSP and HTTP passwords were generated privately. LAN only.

During streaming the owner can run a second invocation on the camera:

```sh
/tmp/stage4/divinus --gain 32 --exposure 821
```

This only sets/reads back the forwarded V4L2 analogue-gain/exposure
controls, without configuring queues or creating another stream.
It was exercised after stream startup and again while streaming.
The sensor driver validates ranges. No VBLANK change is made.

## Validation and performance

Private raw logs, passwords, decoded stills and reconnect recordings stay
in blobfish `~/camlogs/`. No frames/recordings or raw serial logs are
committed, sent to the build host or published.

Watchdog-only proof: private `bbt-20261224-094701`, **25-second hardware
timeout, two-second feeder**, no video-module installation or test.
Expiry returned to stock in **88.5 s**, with serial shell, ping and
HTTP 200 confirmed; complete cycle 237.9 s.

First successful client: private `stage4-first-20261224-100935`, divinus
`446710e`. First minute delivered **1,815 frames over 60.442456 s**.
The three-minute private RTSP recording contains **5,404 decodable
1280x720 H.264 frames**. Owner replay confirmed smooth, dim-room video.
Capture ran without gaps, stopped cleanly and returned to stock.

Endurance: private `stage4-qualify-20261224-134725`,
BBT subdirectory `bbt-20261224-134726`. **54,026 frames decoded for
30 minutes**, FFmpeg `-xerror`, no crash or decode failure. Capture
continued for 1,854 s before teardown, with last periodic log at
55,500 frames / sequence 55,502 / **zero gaps**.

| Metric | Result |
| --- | --- |
| Capture fps, cumulative logged range | **30.012099..30.014048** |
| Total CPU busy, steady phase | **9.90%** |
| divinus CPU, steady phase | **7.57%** |
| Load average, 1 / 5 / 15 minutes, all long-run samples | **0.01..0.68 / 0.08..0.29 / 0.08..0.11** |
| Free RAM, steady phase | **89,420..89,516 KiB** |
| MemAvailable, steady phase | **87,880..87,976 KiB** |
| divinus RSS, steady phase | **1,596..1,600 KiB** |
| divinus VmData / threads | **8,936 KiB / 5**, unchanged |
| Free CMA while encoding | **8,532 KiB**, unchanged |
| Free CMA after each stop, modules loaded | **24,308 KiB**, all ten restarts |
| Free CMA after video modules unloaded | **24,316 KiB** |

184 target metric samples were logged at about ten-second intervals.
Steady-phase ranges/CPU use samples from 180 s onwards, after the initial
second viewer/reconnect exercises; CPU percentages use `/proc/stat`
and process user/system tick deltas. RSS differs by one 4-KiB page,
not an unbounded growing allocation; VmData and CMA stay constant.

The main decoder and a direct RTSP ffplay viewer ran concurrently for
approximately 125 s. Ten additional client reconnects each received
**92 frames** and completed a three-second recording in 3.527..3.587 s,
including connection/startup. All ten recordings start with **SPS/PPS
and IDR**, and decode without errors. The longest connection overhead
is bounded by that 0.587-s difference, not an owner-measured display delay.

Ten divinus stop/restart cycles each fed a new FFmpeg decoder:
**241 frames per eight-second check**, all successful. Eleven clean
stops total include the long run; each restores the same free CMA.
Video modules unload cleanly. No significant kernel timeout/error/
warning was found in the collected dmesg.

The endurance BBT cycle returned to stock in **87.1 s** by watchdog,
serial shell/ping/HTTP 200 confirmed; complete cycle **2,290.0 s**.
Final owner viewing: private `stage4-first-20261224-150347`, same
binary/kernel and fixed gain/exposure, another 30-minute live window.
The owner confirms visible video and **delay under 0.5 s**, and reports
muted low-light colour/no automatic response to room lights. The client
and divinus finished normally; queues released, free CMA returned to
24,308 KiB. BBT then returned to stock in **85.7 s**, serial shell/ping/
HTTP 200 confirmed; complete cycle **2,101.1 s**. Streaming is stopped
and the camera is back on stock.

Host validation: focused exact-platform/node discovery, DMABUF ownership,
timestamp/error-cleanup, Annex-B/SPS/PPS, per-client drop/recovery,
partial TCP/control-response ordering and RTCP wire-length tests pass,
also under ASan/UBSan. Real native TCP and UDP RTSP FFmpeg synthetic
fixture decoding passes. Ten existing BBT recovery regressions pass.

## Problems found

Two userspace bring-up defects were fixed with regressions, not kernel
changes: sysfs video display names differ from QUERYCAP card identities;
and the new queued RTCP path must serialize only a 28-byte, count-zero
sender report rather than the larger maximum-size RTCP union.
The latter initially desynchronized TCP framing; native TCP/UDP decoding
and explicit interleaved-length tests now pass.

**Historical kernel issue, resolved in Stage 5a:** capture is full-range UYVY, but MCP200's
H.264 SPS does not signal range/matrix/transfer adequately; FFprobe
omits range/colour-space fields (unknown). Players can interpret it as
limited range and add contrast/clipping. Divinus does not transform pixels
or rewrite SPS. A private decoded reference was displayed beside the live
player in an earlier bounded viewing run, but the owner missed that window.
The final owner reports muted low-light colour, not an isolated range fault;
decoded-still/player contrast attribution remains unqualified.
Do not attribute the earlier exposure issue to this metadata alone.
No new capture/encoder driver defect was demonstrated by the endurance run.

**2026-12-27 follow-up:** [Stage 5a](stage-5a-exposure.md) qualifies
source-0 AE, automatic defaults/manual compatibility, and a separate
kernel H.264 range/matrix commit. Native ffprobe now reports full-range
BT.601/sRGB and the decoded frame matches the raw reference within normal
compression. Stock Always Day/filter-in was confirmed for comparison;
inherited stock night-filter position confounds colour and infrared
brightness. IR-cut qualification now precedes AWB. Stage 4 results above
remain the original fixed-exposure evidence, not automatic-AE qualification.

## Stage 5 first work

1. Start from the proven native 30-fps pipeline and manual V4L2 controls.
   Add and validate DMA-API ISP statistics buffers/interrupts **before**
   enabling statistics engines; keep image/command DMA off.
2. Establish a reproducible luma/histogram metric and target from fixed
   scenes and commanded gain/exposure. Confirm statistics correspond to
   live frames, not stale data, under the watchdog.
3. Implement bounded, damped in-kernel AE using sensor exposure first,
   then analogue gain, with clipping limits and gain-indexed tuning.
   Initially keep VTS/VBLANK fixed: the current stream-start clock proof
   expects the native approximately 30-fps mode. Any slower-period design
   needs a separately approved guard/cadence change.
4. Treat full-range H.264 VUI signalling as a small separate kernel
   decision; qualify playback against decoded frames. AWB, night switching,
   light-sensor calibration and IR-cut actuation remain later steps.

No PR or issue was opened. Push only the requested Linux and divinus
fork branches; firmware packaging, flash installation and upstream
publication are outside this RAM-only qualification.
