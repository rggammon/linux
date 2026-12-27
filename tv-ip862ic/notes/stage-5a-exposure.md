# Stage 5a: automatic exposure and H.264 colour range

Work started 2026-12-26. **Owner accepted Step 1 on 2026-12-27;
Step 2 is in development, not yet qualified.**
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

## Step 2 policy

Source 0 and initial linear target 70. Ignore statistics from the two
frames after a setting change; bound correction at black/clipped extremes.
Use exposure first, analogue gain second and at most 2x RGB digital gain
last, with native VBLANK 28 / approximately 30 fps and 60-Hz exposure
quantization when sufficiently illuminated.

Develop with manual defaults. After AE qualification, enable auto exposure
and gain by default in a separate final commit and test divinus with no
exposure options. Standard auto clusters must retain active values when
switching to manual and report actual values while automatic. Manual
tools select manual first, tolerating sensors without auto controls.
Normal streaming is silent; short V4L2 log-status supplies diagnostics.
Remove the measurement module parameters and debugfs view.

Do not change the ISP startup check or either driver's unbind handling:
the coordinator will merge OpenIPC/linux#928 after this stage. Keep AE
mostly in separate functions/commits. Before each owner-observed test,
prompt and wait for readiness; record light conditions and inherited
filter position. Ask the owner to select stock day mode before image
comparisons; never actuate the filter in this stage.

## Step 1: debug-only statistics

Opt in with `modprobe gm-isp210 ae_statistics=1 ae_source=0`.
`ae_source=1` selects the post-gamma tap; `2` selects post-YCC.
These read-only module parameters and the root-readable debugfs
`ae_statistics` snapshot are temporary measurement facilities, not a
production statistics ABI. Default operation remains fixed manual
exposure with ISP statistics disabled. Remove the facilities before
upstream submission, or explicitly retain them as debug-only.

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

The three divinus commits were rewritten only to correct author and
committer identity to `Ryan Gammon <ryan@gamnation.net>`; repository Git
identity is set and the fork tip is `120d126a2407df68135c86f8ec0754c4943ddc40`.
The source tree was verified identical to the old tip before the
lease-protected force push. Historical Stage 4 commit IDs describe
the original test runs, not the rewritten branch IDs.

Step 2 (own damped in-kernel AE), separate H.264 VUI commit, owner live
viewing, five-minute stability, 30-minute streaming, 20 restarts and
failed-stop recovery remain unstarted. No final quality or stock
comparison claim is made.
