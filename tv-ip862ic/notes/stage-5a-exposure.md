# Stage 5a: automatic exposure and H.264 colour range

## Rewrite for upstream, 2026-12-30

The driver was rewritten on top of the merged OpenIPC/linux#928 (branch
`grainmedia/gm8126-isp210-ae`, `f61ad362c`; `d4b52f760` since,
with two helpers renamed and the same machine code). What differs from the first
version below is listed in `PLAN.md`, stage 5a. The measurements below
(windows, tap, layout, two frames of delay) still hold and are used as is.

Camera, RAM boot, private `~/camlogs/bbt-20261230-131609` and `~/camlogs/ae1`:

- 10 x 60 frames at 30.012 fps, 1000 frames while switching controls, 2 x 150
  at the end: no gaps. 1.2 fps and 300 frames into the encoder pass.
- From 20 lines at gain 0 to the target (824 lines, gain 40) in about 1.4 s;
  from everything at its maximum in under 1 s. Then it holds.
- Lens covered for about 5 s: mean luma 0, a peak of 193, and steady within half
  a second. A bright light on and off: the same, no pumping.
- Four processes on `/dev/video0`, a running stream, and 20 sensor unbinds: clean.
- 30 minutes of divinus (OpenIPC/divinus#72 with UYVY, 6 raw buffers) with two
  viewers, filter in, daylight: 54,003 frames each, no decode errors, 15-18% CPU
  in total, RSS 1.5 MB, free CMA 4.7 MB, all constant. One frame is missing every
  73 s: divinus caps the sensor's 30.014 fps at the configured 30. This was the
  daylight run stage 4 still owed.

QEMU (SLUB debugging, lockdep): the same race, events left open over unbinding
the sensor and the ISP, unbind while streaming, OV7725 board, and three injected
sensor write failures (it retries once a second and then settles).

## Review of OpenIPC/linux#976, 2026-12-30 (`da493d5c3`)

Found by reading, by simulating the step function, and on the camera:

- **Automatic exposure with manual gain got stuck.** Steps of at most 1.5x round
  back down from 1 line, and from one mains half-cycle. Now up to 2x, and mains
  rounding only when automatic gain can make up for it.
- **One-frame flashes.** With all written after frame n, digital gain shows in
  n+1, sensor gain in n+2 and exposure in n+3. AE now writes the exposure, and
  both gains one statistics interrupt later. Trades of 824/412/275 lines: single
  frames jumped by up to 26 of 255 before, at most 5 now.
- **`EXPOSURE` range** was fixed at 65535; the ISP's own `VBLANK` control now
  keeps it right, as it was before AE.
- **After a failed write** AE stayed where it was if the brightness happened to
  be right, with a short exposure and much gain. It now always works it out again.

Camera: private `~/camlogs/ae2` (before the flash fix) and `~/camlogs/ae3` (final
code, `bbt-20261230-151258`). Repeated afterwards on the final code
(`~/camlogs/ae4`): 30 minutes of divinus with two viewers at dusk, 54,003 and
54,002 frames, no decode errors, none lost at capture, no single-frame flash in
the mean brightness of every frame. Lights on and off: at most 4.2 s with the
light itself changing, 0.7 s for one step up to 239. Exposure stayed at 824 lines
throughout, so this run made no exposure/gain trades; `ae3` covers those. The lens
wasn't covered again.
Tools: `tools/ae-trade.c` (forcing AE needs a test-only `cap` module parameter),
`tools/ae-sim/` (needs the step functions extracted to `step.inc`: from
`isp_sensor_gain()` up to `isp_ae_update()`).

**Maintainer's review, 2026-12-31** (two commits, `6cce5d4be`):

- At 50 Hz the longest exposure, 824 lines, is 3.3 half-cycles. Now 744 where gain
  can make up for it. 60 Hz keeps 824 (3.98; within 1/32 counts as whole).
- A late interrupt with both banks ready could set the gains together with the
  exposure. Now only the newer bank is used. With 75 ms of delay in QEMU: 50 times
  in 30 s before, never now.
- Camera (`~/camlogs/ae7`): 744 and 824 lines when switching, every frame within
  124-128. A run in the dark kept 824, with the gain used up.

## First version

Work started 2026-12-26, qualified 2026-12-27. **Automatic exposure and
gain are on by default; H.264 range/matrix signalling is qualified.**
White balance, denoise, night mode, IR-cut and frame-rate changes are
outside this stage.

## Board facts added or changed

- Added the measured 772-byte AE DMA footprint: little-endian frame
  header plus 64 row-major 12-byte records, with 24-bit little-endian
  Y sums at record bytes 0..2. Remaining record fields are unqualified.
- Added camera-confirmed pre/post-gamma taps, crop-relative window
  origin, current-frame association and guarded DMA/stop validation.
- No GPIO, clock, physical wiring or white-balance conclusion changed.
  The [board ledger](tv-ip862ic-board-wiring.md) remains authoritative.
- Added the owner's 2026-12-27 observation of stock night-mode IR-cut
  position persisting into OpenIPC. Step 1 images had the filter out,
  causing pale/purple colour and infrared brightness; their spatial,
  gamma and timing comparisons remain valid. IR-cut comes before AWB.
- Added live AE response, steady settings, guarded memory/restart and
  failed-stop recovery qualification, plus digital-gain feedback.
- Updated H.264 range/matrix/transfer and raw-versus-decoded qualification.

## Step 2: own in-kernel AE

Source 0 and initial linear target 70. Ignore statistics from the two
frames after a setting change; bound correction at black/clipped extremes.
Use exposure first, analogue gain second and at most 2x RGB digital gain
last, with native VBLANK 28 / approximately 30 fps and 60-Hz exposure
quantization when sufficiently illuminated.

Development used manual defaults. After qualification, separate commit
`16bd81d0a` enabled auto exposure/autogain by default; the no-options
divinus run below verifies it. The measurement module parameters and
debugfs view are removed. Statistics allocations now belong to normal
device lifetime, including manual operation. Normal AE streaming prints
nothing; explicit V4L2 log-status is two short lines. The existing
stream-start input-proof message is unchanged.

The ISP startup check and both drivers' unbind handling are unchanged:
the coordinator will merge OpenIPC/linux#928 after this stage. AE lives
mostly in separate functions, with its arithmetic in `gm-isp210-ae.h`.
Before each owner-observed test,
prompt and wait for readiness; record light conditions and inherited
filter position. Ask the owner to select stock day mode before image
comparisons; never actuate the filter in this stage.

The independently written controller:

- Averages the 64 pre-gamma Y sums at fixed-point precision. It scales
  the current exposure/gain product by target/current Y, not a vendor
  algorithm or vendor AE module.
- Bounds normal ratio steps to approximately 2/3..3/2. If at least half
  the window means are below 2 or above 250, bounds tighten to 4/5..5/4.
- Enters a hold within 3 Y of target and remains held within 6 Y.
  The standard exposure-bias menu spans -1..+1 EV in thirds, with targets
  35/44/56/70/88/111/140. Zero EV/target 70 was retained after owner
  comparison with stock.
- Allocates exposure first, analogue gain second and at most 2x RGB
  digital gain last. Automatic exposure is capped at 824 lines; gain
  index 0..63 represents 1..15.5x. Digital gain uses unity 1024 and
  maximum 2048. The fixed raw R/B white-balance gains are not changed.
- Uses 207-line multiples (about 8.33 ms) below the maximum exposure
  when applicable. At the dark limit it uses the full 824 lines, about
  33.2 ms. Automatic operation requires VBLANK 28; it never lowers fps.
- After successful writes, reads the ISP counter and ignores samples
  until counter+3: the first two subsequent frames are not used for
  another correction. It compares against the recorded IRQ counter,
  not QEMU's independently retained DMA header sequence.

Standard auto clusters expose `V4L2_CID_EXPOSURE_AUTO` and
`V4L2_CID_AUTOGAIN`, with volatile readings of actual active exposure,
analogue gain and RGB digital gain. Switching to manual retains these
values; later manual writes use the sensor's existing line/index units.
The manual VBLANK/exposure range remains available. Inactive manual
writes during automatic mode follow V4L2's normal ignored-write behaviour,
verified on the camera. Divinus `--gain`/`--exposure` disables the
corresponding automatic controls first, tolerating absent/disabled auto
controls but reporting other errors. Private testers do likewise.

Guard/DMA/I2C errors are explicit; a setting failure latches an error and
halts further automatic corrections until restart. Work is cancelled
before sensor shutdown or buffer release. Repeated QEMU testing exposed
a stopped-state IRQ race: returning unhandled before masking a live
level interrupt could disable the line. Commit `42f6b6e2` requests IRQs
disabled, enables them only after live state is established, and disables
them synchronously before marking statistics stopped.

RGB gain registers `+0x98/+0x9c` are documented in GM8126 rev 0.4
20.4.2.33-34, PDF p616. A final manual camera test at exposure 100/gain 9
gave source-0 mean Y **3.633 -> 5.797 -> 3.691** for digital gain
**1 -> 1.5 -> 1** (three samples per state). Thus this gain is visible
to the pre-gamma feedback. The near-black response is not an exact gain
calibration: its 1.583 ratio also illustrates why extreme steps are
bounded. All guards/errors remained zero and 567 frames had no gaps.
Private evidence: `~/camlogs/bbt-20261227-163016/`.

## Step 1: statistics research (historical debug interface)

Opt in with `modprobe gm-isp210 ae_statistics=1 ae_source=0`.
`ae_source=1` selects the post-gamma tap; `2` selects post-YCC.
In commits `52add06`/`b62faf5`, these read-only module parameters and the root-readable debugfs
`ae_statistics` snapshot are temporary measurement facilities, not a
production statistics ABI. That experiment defaulted to fixed manual
exposure with ISP statistics disabled. **The final driver has neither
these parameters nor the debugfs view**; its normal statistics source is 0.

Sources: GM8126 rev 0.4, 20.4.2.1 (shared AE/AWB enable),
20.4.2.53/56-60 (tap, overwrite, windows, thresholds),
20.4.2.97 (statistics ping-pong), 20.4.2.111-114 (word-addressed
destinations), 20.4.2.124-127 (ready/status/IRQ), and 20.6 (frame
association and non-overwrite ownership). The real stock day dump in
`isp210-2026-12-18/day/isp_regs_1.txt` supplies the scalar window facts:
8x8 windows of 158x88 at (8,8), zero gap, threshold `0xffff0000`,
control `0x06300530`. No vendor AE algorithm is read or reused.

Function bit 16 enables **both** AE and AWB DMA. Two full-size AE
allocations (12,292 bytes each) and two full-size AWB allocations
(98,308 bytes each) use the DMA API, each with 128-byte guards before
and after its payload. All four base registers are programmed with
`dma_address >> 2` and read back before enabling the shared engine.
Statistics ping-pong bit 22 is set without replacing other DMA fields.
AE and AWB overwrite are off; the AWB interrupt stays masked.
Histogram, motion, autofocus, image and command DMA remain disabled.

The interrupt handler records timing, the ISP frame counter and ready
banks. A worker checks all four buffers' guards, copies AE records,
then clears only that bank's AE ready bits. Frame-start sampling counts
frames with both AE banks occupied. The debug snapshot preserves the
full raw AE allocation. The debug view now prints only the 772 active
bytes: all 30 full dumps in the third camera run have their last changed
byte at offset 771. QEMU's suggested 4-byte header plus 12-byte
row-major record layout matches this extent and the bounded window
comparisons; remaining record fields are not claimed.
DMA status/access errors and guard corruption are explicit errors.

Stop clears the shared statistics enable while the sensor still runs,
masks/synchronizes interrupts and cancels the worker, then waits for a
fresh active-frame end before the normal ISP/sensor stop. A failed
drain is logged and invokes a bounded ISP reset. Buffers are not freed
if neither drain nor reset proves DMA stopped. Allocations live with
the ISP device, not with each stream, avoiding per-restart growth.
The failed-stop restart fix `3d74e50b3` remains intact.

## Camera comparison gate: measured PASS, awaiting owner review

Private `~/camlogs/stage5a-measure-20261226-fifth/`, kernel
`7.3.9-gb62faf5e971c`. A steady illuminated scene supplies three
brightness levels using **gain 9 and exposure 80/400/821 lines**, with
VBLANK 28 throughout. Gamma stays enabled. Six 90-frame runs compare
source 0/1 at each exposure; a seventh 93-frame run steps exposure.
Three paired frames per run give **21 raw frames/statistics pairs**.
All 42 transferred files match their camera-side SHA256 values.

The comparison examines all 64 windows at
`(8 + column*158, 8 + row*88)`. A window containing Y=0 or Y>=254
is excluded from the accuracy judgement, not silently averaged into it.
At the middle/high levels all 64 windows are usable. Low-level usable
counts vary slightly with sensor noise, as recorded below.

Divide record bytes 0..2, interpreted as an unsigned little-endian
24-bit sum, by **13,904 pixels**. For source 1, compare directly with
the captured full-range Y. For source 0, reconstruct RGB from full-range
UYVY/BT.601, undo our own sRGB curve on each component, then form linear
BT.601 Y. The analytic inverse approximates our sampled/interpolated
curve; the original forward interpolation has a two-10-bit-LSB bound.
Inverting Y alone is not equivalent to inverting RGB: at exposure 821
its mean error is 2.77 Y versus 0.34 for the component-wise comparison.
Chroma subsampling, reconstruction and rounding limit inverse accuracy.

Means below average the three paired frames; errors are in 8-bit Y
units and are evaluated per usable window. Maximum is over all three
frames' usable windows, not an error of the global mean.

| Tap | Exposure | Captured frame mean Y | AE window mean | Usable windows, each frame | Mean absolute error | Maximum error | Wrong origin MAE |
| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| 0, before gamma | 80 | 52.66 | 10.57 | 39 / 43 / 45 | 0.775 | 0.920 | 2.04 |
| 0, before gamma | 400 | 123.32 | 61.00 | 64 / 64 / 64 | 0.543 | 0.859 | 10.23 |
| 0, before gamma | 821 | 170.74 | 121.70 | 64 / 64 / 64 | 0.338 | 0.737 | 18.86 |
| 1, after gamma | 80 | 52.57 | 52.38 | 39 / 42 / 46 | 0.404 | 0.470 | 5.13 |
| 1, after gamma | 400 | 123.12 | 123.21 | 64 / 64 / 64 | 0.324 | 0.428 | 11.87 |
| 1, after gamma | 821 | 170.18 | 170.40 | 64 / 64 / 64 | 0.287 | 0.398 | 15.15 |

**Gamma:** selector 0 is genuinely pre-gamma and 1 post-gamma;
the measurements agree with the corresponding transformed/direct pixels
at all three levels. No gamma bypass or source-2 test was needed.

**Origin:** windows count from the **1280x720 ISP active crop**, not
the full 1280x800 sensor image. The alternative sensor-relative
interpretation subtracts 40 lines from each window's frame coordinate;
it has the much larger errors in the last column. Out-of-frame windows
are excluded from that alternative, independently of clipping.

**Layout:** the frame header is little-endian u32, equal to the ISP
counter's low 16 bits in every paired sample. The next 64 records are
row-major, 12 bytes each. Bytes 0..2 are confirmed Y sums by the spatial
comparison. Other count/threshold fields are not used or claimed.
Full allocations remain necessary despite the compact active geometry.

### Current-frame proof and setting delay

All 21 statistics IRQ timestamps are **4.663..4.674 ms before their
paired capture timestamps**. Every trio advances both header/counter
and capture sequence by one, but their numerical values differ: the
ISP runs during the startup clock proof before capture completes frames.
No capture-sequence/ISP-counter equality is assumed. Capture intervals
are **33.314..33.319 ms**, consistent with the existing 30.014-fps mode.

During the final run exposure changes from 80 to 821 immediately before
collecting the last three buffers:

| Capture sequence | ISP/header | Raw frame mean Y | AE window mean Y |
| ---: | ---: | ---: | ---: |
| 93 | 124 | 52.81 | 52.61 |
| 94 | 125 | 52.56 | 52.37 |
| 95 | 126 | 170.18 | 170.39 |

Both statistics and raw data remain low for two completions, then
become high **on the same completion**. Matching the high statistics
to the preceding low frame gives 117.61 Y mean absolute window error,
versus 0.287 Y for the current frame. This rejects a one-frame stale
statistics association. The observed control-to-visible effect spans
two capture intervals; the future AE loop must allow settling rather
than issuing another correction every frame. This is a bounded exposure
step observation, not a complete sensor-latency characterization.

Histogram remains disabled: the disputed `+0x2a8`/`+0x2ac` destination
was never programmed or enabled.

### Rejected earlier attempts

The first full comparison is not a pass: streaming-time raw reads and
the large debugfs dump caused dequeuing of old capture buffers. Even
deferring file writes did not remove the backlog. The corrected tester
holds only the final three dequeued buffers, reads compact statistics
without raw CPU access, stops streaming, then reads those held buffers.
The compact dump fits the initial seq-file page, avoiding repeated
full-dump generation during buffer growth. Earlier 95-361 ms negative
IRQ-to-capture differences must not be presented as current-frame data.
The owner reports room lights were off during earlier attempts and has
subsequently confirmed a ready lit scene. The fourth run fixed timing
but remained black, with zero usable windows; it is not an accuracy pass.
The fifth run above supplies the accepted illuminated comparison.

## Validation and remaining work

The existing ten BBT recovery regressions, targeted W=1 compilation and
strict checkpatch pass. Current-kernel QEMU passes two 30-frame OV7725
reference-board runs (640x480, zero gaps, 30.046/29.959 fps) and two
ISP-statistics runs (1280x720, zero gaps, 30.308/29.996 fps), with 64
statistics samples and zero guard/DMA errors. QEMU is a flow/lifecycle
test, not the hardware image-accuracy evidence.

Hardware watchdog-only proof, private `bbt-20261226-183243`, expired
back to stock in **86.6 s**, with no ISP/capture module installation.
The accepted camera measurement retains the **25-second watchdog**
throughout, completes seven stream start/stops and three ISP module
load/unload phases, and reports:

- Zero capture gaps; zero AE/AWB guard errors, DMA access/status errors
  and no-free-AE-buffer frames in every snapshot.
- No logged statistics-drain/reset or stream-stop failure.
- After video-module unload: **CMA free 24,316 KiB / total 24,576 KiB**,
  matching the previous stopped baseline; MemAvailable 104,900 KiB.
- Stock recovery in **84.6 s**; serial, ping and HTTP 200 confirmed.
  Complete build/boot/test/stock cycle **301.0 s**.

Raw logs, images, analysis JSON and private test scripts remain local
under `~/camlogs/`, never sent to the build host or GitHub. Only tester
source/binaries were transferred to/from the build host. No sensor,
board DTS or binding changes are made; no flash/GPIO/IR-cut actuation.

The three original divinus commits were rewritten only to correct author and
committer identity to `Ryan Gammon <ryan@gamnation.net>`; repository Git
identity is set; the rewritten original tip is `120d126`.
The source tree was verified identical to the old tip before the
lease-protected force push. Historical Stage 4 commit IDs describe
the original test runs, not the rewritten branch IDs.

The later manual-compatibility update is divinus `eb58756`. Its focused
host regressions and ASan/UBSan checks pass.

## Step 3: H.264 colour range

Separate kernel commit `564a7d57d` resolves the raw queue's standard V4L2
colour defaults, preserves its complete colour format on the coded queue,
and emits SPS video-signal/colour-description fields. No pixel conversion
or userspace bitstream rewrite is used.

Native camera `ffprobe` reports:

| Field | Result |
| --- | --- |
| Range | `pc` (full) |
| Matrix | `smpte170m` (BT.601) |
| Transfer | `iec61966-2-1` (sRGB) |
| Primaries | `bt709` |

A cache-synchronized reference from the exact final capture DMABUF
matches the decoded final H.264 frame within normal lossy compression:
Y mean **56.469 / 56.611**, Y MAE **2.193**, Y PSNR **38.98 dB**;
U/V MAE **2.414 / 1.341**, PSNR **38.09 / 42.97 dB**. Both raw frames
are exactly 1,843,200 bytes. Camera-side hashes match all transfers.

The first private tester omitted `V4L2_PIX_FMT_PRIV_MAGIC`; V4L2 therefore
cleared its extended colour fields and resolved YUV to limited range.
The SPS correctly reported `tv` for that queue. Correcting the tester
gave the full-range result above. Divinus already passes the complete
negotiated capture format; it needs no range workaround.

## Final camera qualification

Every run retained the 25-second hardware watchdog, RAM-only execution
and private local logs. The owner selected stock **Always Day Mode** and
confirmed filter-in/recognizable stock video before the live run. No
OpenIPC filter or GPIO actuation was performed.

Private `~/camlogs/stage5a-live-20261227-first/`, kernel
`7.3.9-g42f6b6e29718`, divinus `eb58756`:

- Owner watched ffplay while switching room lights, using a flashlight
  and covering/uncovering the lens: **settles within about two seconds
  without pumping**.
- **53,988 frames decoded over 30 minutes**, FFmpeg `-xerror`, zero decoder
  drops/duplicates/errors. Exposure 824/gain 31/digital 1024 held
  unchanged for **720 seconds** in the sustained run.
- **20 divinus restarts**, 202..204 frames each, all with **zero sequence
  gaps**. Stopped CMA is **24,076 KiB** every time with statistics/modules
  retained; active CMA is **8,300 KiB**, total 24,576 KiB.
- An I2C-core maximum-write-length limit rejected the sensor standby
  write before transmission. The driver explicitly logged `-95`;
  after removing the private limit, restart produced 203 gap-free frames.
  The existing failed-stop fix `3d74e50b3` remained intact.
- Modules unloaded to **24,316 KiB CMA free**. Watchdog stock recovery
  took **88.0 s**, with serial/ping/HTTP 200; complete cycle 2,383.2 s.

The diagnostic-heavy endurance run had **19 capture sequence gaps**,
so it is not claimed gap-free. Capture-node log-status was too verbose
and competed with capture ioctls. The corrected quiet tester queries the
ISP subdevice and logs status only after stopping. This is a tester
correction, not a capture-driver or stream workaround.

During live activity divinus VmData rose **264 KiB** (8,932 -> 9,196),
then stayed fixed from 820 s through 1,890 s. RSS reached 1,908 KiB
and later fell to 1,840 KiB; CMA was constant throughout. This is a
bounded allocation watermark, not a claim of zero heap change during
changing-client/scene activity. No continuing memory growth was observed.

Private `~/camlogs/stage5a-quiet-20261227-first/`, same code, confirms the
normal path: **10,806 decoded frames over six minutes**, **zero capture
gaps**, capture **30.01352..30.01357 fps**, RSS **1,636 KiB**,
VmData **8,928 KiB**, constant active CMA **8,300 KiB** and zero
guard/DMA/blocked-bank/AE errors. Steady measured CPU:
**10.06% total, 6.98% divinus**, versus the earlier Stage 4
9.90%/7.57% fixed-exposure baseline. Under heavy live diagnostics the
figures were 12.68%/10.21%; do not attribute all of that difference to AE.

Final automatic-default commit `16bd81d0a` was tested privately in
`~/camlogs/stage5a-default-20261227-first/`:

- Divinus started **without exposure options or an auto-enable command**.
  Auto exposure/autogain were active on every sampled read.
- **2,696 frames decoded over 90 seconds** without decoder errors/drops.
- Switching to manual held **824/27 -> 824/27**; the updated divinus
  `--gain 9 --exposure 400` returned exactly 9/400 with both modes manual.
- Four capture gaps occurred in this test including snapshot/manual-control
  activity; the separate quiet run above establishes gap-free normal flow.
- All guards/AE/DMA errors were zero, CMA returned to 24,316 KiB, and
  stock recovered in **85.1 s**. Complete cycle 361.6 s.

Final-code QEMU confirms automatic defaults, two ISP stream cycles and
live statistics without IRQ disable/error. Its first ISP cycle has one
emulation startup gap; it is not hardware cadence evidence. The unchanged
OV7725 reference route passes two 30-frame 640x480 runs with zero gaps at
**30.045 / 29.980 fps**. Earlier QEMU tests also qualify the deliberately
failed-stop restart and source/coded colour-format propagation.

The owner compared the private automatic snapshot with stock's JPEG
snapshot of the same scene in Always Day Mode and accepted **similar,
usable brightness**. Target 70 therefore remains unchanged. The final
camera state is stock, not an installed OpenIPC service.

## Dim light, remaining quality and white balance

At 30 fps AE uses exposure up to 824 lines, then sensor gain up to
15.5x and RGB digital gain up to 2x. The live test reached both gain
limits. Very dark scenes remain photon-limited/noisy; digital gain
cannot add photons. A roughly 7.5-fps mode would allow about four times
the exposure (two stops) and correspondingly less gain. Stage 3 measured
the benefit at VTS 3312/exposure 3284; no slower mode is added here.

Remaining priorities:

1. Deterministic IR-cut state/control: stock night position can persist
   into OpenIPC and make colour pale/purple while admitting infrared.
   The manual Always Day test condition is not automatic day/night support.
2. Low-light noise and the native-30-fps exposure ceiling; denoise remains
   outside this stage.
3. Fixed white balance/colour correction under different illuminants.
4. Highlight clipping/tone, black-level, shading and hot-pixel tuning.

White balance needs **IR-cut qualification first**, then neutral targets
under known light with a recorded filter state, and independently
validated AWB RGB statistics/layout/frame association before an original
R/B-gain algorithm. Guarded AWB destinations alone do not qualify AWB.
No white-balance, denoise, night-mode, light-sensor or IR-cut control was
implemented here. No PR or issue was opened; only the owner forks were pushed.
