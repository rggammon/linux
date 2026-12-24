# Stage 3: ISP, capture link and first picture

Work started 2026-12-23. Kernel edits, builds and commits are on
geoduck-tools; hardware tests run from the laptop with `bbt.py`.
Milestones are ordered: M1 sensor -> ISP counter/size without capture,
M2 capture colour bars, M3 private real pictures, M4 private H.264.
**Current status: M1, revised M2 and M3 passed; M4 playback passed.**
The later single-boot discriminator records the M4 brightness issue as
**scene light**: gain response persists with capture alone, MCP200 loaded
idle and MCP200 encoding, without a sensor-register or brightness jump.
This is a functioning capture/encode path, not production image tuning.
Coordinator approved continuation on 2026-12-23: the initial four nearly
black frames contain recurrent sensor hot pixels, not empty output.
M2 is redefined as clear light/gain response; DT colour bars are not
required and their unverified driver control is removed. The previous
stop and its measurements below are historical evidence, superseded by
this decision. The completed M3/M4 qualifications are recorded below.

The owner confirmed a lit room, clear lens and visible red/blue objects.

## Board facts added or changed

- Added verified light/gain/exposure response.
- Added owner-confirmed first-picture colour/orientation and sustained
  cadence/restart qualification.
- Updated H.264 DMABUF/playback and concurrent CMA budget.
- Added the single-boot exposure discriminator and its scene-light
  conclusion, correcting the earlier unattributed M4 exposure warning.
- Corrected the Stage 2 pad-mux assumption to the observed stock
  CAP0/CAP1 option 1 baseline. The authoritative entry and correction
  are in the [board ledger](tv-ip862ic-board-wiring.md).
- Added sensor PCLK/sync/data continuity to the case-open checklist;
  the internal ISP tap and bit alignment remain unmeasured.
- Verified hardware-watchdog expiry and unattended stock recovery
  without any ISP/capture test or module installation.
- Verified ISP counter/size with both pad options; retained stock option 1
  because this test says nothing about CAP0_CLK delivery to capture.
- Measured source-2-only full-size capture completion, source-1 timeout,
  and failed late-pattern content after restoring stock source offset.
  Chroma order, image fidelity and the actual ISP image handoff remain open.

**Coordinator correction:** the last statement is superseded for the
link itself. In the four private frames, 275-299 pixels have nonzero
luma and pairwise intersections recur at 42-55 coordinates, including
across boots (random expectation about 0.1). With source 2 completing and
source 1 timing out, this confirms live sensor data through the ISP and
capture. Chroma, brightness and image fidelity still need qualification.
The ledger records both old and corrected conclusions.

Step A will compare gain/exposure 9/821, 63/821, then 63/3284 with
VTS 3312 (VBLANK 2512, four times the default 828-line period), and
63/821 with an owner-confirmed flashlight. All use test pattern off.
Step B (full low ISP register comparison and ordered block diagnostics)
is authorized only if the flashlight case remains black.

## Revised M2: light/gain response PASS

`~/camlogs/bbt-20261223-183945/`, kernel `7.3.9-g9b5ea4f626d2`.
The owner confirmed lighting, clear lens and red/blue targets, then
separately confirmed the flashlight. The pattern read zero in all cases.
Sensor controls were set/read back through the capture node. The
30-fps clock proof ran before increasing VBLANK during streaming.

| Case | Gain index | Exposure (lines) | VBLANK | Luma min / mean / max |
| --- | --- | --- | --- | --- |
| Lit room, defaults | 9 | 821 | 28 | 0 / 2.526800 / 244 |
| Lit room, high gain | 63 | 821 | 28 | 0 / 17.033668 / 244 |
| Fourfold exposure/period | 63 | 3284 | 2512 | 0 / 50.171669 / 244 |
| Flashlight, case 2 timing | 63 | 821 | 28 | 160 / 241.932075 / 242 |

Each saved frame is exactly 1,843,200 bytes. Moving frame saving from
the fifth frame to the last eliminated the earlier two gaps: all four
30-frame sequences are contiguous (3..32), about 30.013 fps normally
and 7.503 fps for fourfold VTS. The earlier losses are consistent with
holding a dequeued buffer during the synchronous frame write, not proof
of a driver-chain defect. A separate 300-frame log is still required.
Step B was not needed. Stock recovery and the full BBT cycle passed.

## Own gamma curve

Gamma is independently generated from the standard sRGB OETF:
`12.92*x` up to `x=0.0031308`, otherwise
`1.055*x^(1/2.4)-0.055`. Store 257 rounded 10-bit knots at `x=i/256`;
integer linear interpolation covers the 12-bit input. Exhaustive comparison
at all 4096 input values bounds the approximation error to two 10-bit LSB.
The curve is monotonic, starts at zero and ends at 1023. No stock/vendor
gamma values or LUT readbacks were used.

GM8126 rev 0.4 20.4.2.151-158 (PDF pp671-674) defines two 10-bit
entries per word, with input steps 1 below 2048, 2 below 3072 and 4
thereafter: 1408 words per bank. All three banks (R `0x1000`,
G `0x3000`, B `0x5000`) are populated before enabling gamma bit 5.
CMI/single-LUT mode remains off. Hardware image acceptance follows.

## M3: recognizable image, cadence and restart PASS

Own-gamma snapshots: `~/camlogs/bbt-20261223-185322/`, kernel
`7.3.9-g556a88392776`. Gamma enabled readback is `0x80000020` and
pattern remains zero. Mean luma is 60.916318 at gain 9 and 179.536394
at gain 63 (same 821-line exposure). The owner viewed the private
UYVY/full-range preview and explicitly confirmed **red/blue correct,
upright, not mirrored, recognizable and acceptable for Stage 3**.
This accepts stock BGGR10 input phase/orientation and UYVY byte order
for the live link; no Bayer/UV/orientation workaround was needed.
Maximum gain is visibly grainy, warm and over-bright in highlights;
fixed WB/exposure/black-level tuning and denoise remain Stage 5.

Qualification: `~/camlogs/bbt-20261223-190657/`, same kernel, gain 32,
exposure 821, VBLANK 28, fixed own gamma:

- **300 frames**, exact 1,843,200-byte payloads, sequence **3..302**
  without gaps, **30.011568 fps** from first/last timestamps, no error
  buffer flags or capture/ISP errors observed.
- **20 start/stop cycles**, ten frames each, all contiguous and
  30.011-30.014 fps. Stream-on rechecks ISP counter/size before capture
  selects CAP0_CLK; clocks and buffers are released between cycles.
- CMA after cleanup: 24,316 KiB free out of 24,576 KiB. No change.
- Hardware watchdog stock recovery, serial/ping/HTTP pass; complete
  qualification BBT cycle 269.5 s.

The earlier two losses were caused by synchronous private frame saving
while holding a capture buffer at frame 5, not a persistent cadence
problem: saving only the final frame or no frame gives contiguous
sequences. No speculative capture-chain change or OpenIPC/linux#567 backport was
needed. Recurrent pixels and the light response already establish real
sensor content; the first recognizable picture is now owner-confirmed.

## M4: DMABUF and ten-second H.264 playback PASS, quality caveat

Both existing queues support DMABUF. A private target tester exports four
capture MMAP buffers, imports them into MCP200's VIDEO_OUTPUT queue,
and uses two MMAP coded-output buffers. It never copies raw pixels to
feed the encoder and returns each source buffer immediately after encode
completion. Only compressed bytes are written during the recording.
All frame/video transfers go directly from camera RAM to laptop camlogs,
never through the build host or Git. No encoder-driver changes were made.

Final run: `~/camlogs/bbt-20261223-193001/`, kernel
`7.3.9-ga8505dee4d2e`, own gamma, test pattern off, gain 32,
exposure 821, VBLANK 28 (controls explicitly applied after stream-on):

- Native `first-picture.h264`: **1,280,436 bytes**, **1280x720 H.264
  Baseline**, **300 frames**. Every frame decodes with FFmpeg `-xerror`.
- Capture sequences **3..302**, no gaps or error-buffer flags; 10.179982 s
  wall time including startup waiting and the final diagnostic raw write.
- FFprobe packet durations sum to **exactly 10 seconds**; FFmpeg finishes
  decoding at `00:00:10.00`, 30 fps. Do not mistake the 60-Hz SPS timing
  clock / reported `r_frame_rate` for a 60-fps picture stream.
- Stock watchdog recovery, serial/ping/HTTP pass; complete cycle 305.4 s.

Concurrent contiguous-memory measurements (KiB):

| Phase | CMA total | CMA free |
| --- | --- | --- |
| Both drivers loaded, before video buffers | 24,576 | 24,308 |
| Four exported raw + two coded queues allocated | 24,576 | 11,468 |
| Encoder reference/reconstruction/info/chain active | 24,576 | **8,532** |
| Both queues/encoder context released | 24,576 | 24,308 |
| Video modules unloaded | 24,576 | 24,316 |

Keep CMA at **24 MiB**: no increase is needed for this tested buffer set.
More consumers/buffers still require a fresh budget.

### Earlier recording-quality checkpoint
The single-boot discriminator below supersedes this checkpoint's attribution.

The earlier M3 still was owner-confirmed recognizable with correct
colours/orientation. The M4 recordings are instead heavily overexposed,
with clipped highlights and a magenta cast. A cache-synchronized raw
reference saved from the last capture DMABUF **after encoding** is also
clipped (luma 94 / 244.777925 / 250), and closely resembles its decoded
H.264 frame. This does not isolate pre-encode from post-encode buffer
contents, so neither the scene alone nor the codec is declared the cause.
Reapplying the known fixed controls after stream-on did not resolve it.
The owner explicitly chose **finish with M4 playback passing and
overexposure documented**, rather than a further before/after-buffer
diagnostic. No further ISP/capture experiments followed that decision.

Earlier M4 runs `191307`, `191932`, `192438` also decode 300 frames.
A private logging bug initially printed fields after QBUF had overwritten
them; the later runs snapshot sequence/bytes/flags first. The final run's
per-frame byte sum matches the file exactly. An offline metadata-filter
probe was rejected and discarded; the accepted file is the untouched
native encoder output, not a timing-remuxed workaround.

### Exposure Step 0: single-boot discriminator -- scene light

Follow-up requested by the coordinator, 2026-12-23. The owner reported
**no lamp or flashlight aimed into the lens during the previous M4 runs**
and confirmed steady room light for this test. "Scene light" below does
not assert that a direct flashlight caused the old recordings.

Private `~/camlogs/bbt-20261223-203008/`, unchanged kernel
`7.3.9-g2cfb680f6299`, **one RAM boot**, watchdog 25 s throughout.
Capture-only cases precede MCP200 module loading; the second phase loads
MCP200 but neither opens it nor queues encoder buffers; the third phase
encodes 30 frames at each gain through the same DMABUF path. Exposure is
821 lines and VBLANK 28 in every case; pattern off, same fixed own gamma.
Each phase pauses for off-camera collection/review before proceeding.

Mean luma, with min/max and percentiles retained in private
`exposure-step0.json`:

| Gain index | Capture only | MCP200 loaded, idle | Encoding |
| --- | --- | --- | --- |
| 9 | 0.130669 | 0.139562 | 0.139985 |
| 32 | 3.218274 | 2.945599 | 2.555725 |
| 63 | 20.397306 | 20.459504 | 18.687832 |

Brightness rises with gain in **all three phases**. Neither probe nor
encoding introduces the earlier near-white state; the small drift is
reported rather than claimed bit-identical. All three encoded samples
decode successfully. The sensor readbacks were taken **while streaming**
by a private read-only helper holding the sensor's active-state/control
lock and runtime-PM reference, not forced I2C userspace access:

| Gain index | `0x00` | `0x10` | `0x16` | `0x13` | `0x3d` | `0x3e` |
| --- | --- | --- | --- | --- | --- | --- |
| 9 | `09` | `35` | `03` | `00` | `3c` | `03` |
| 32 | `30` | `35` | `03` | `00` | `3c` | `03` |
| 63 | `7f` | `35` | `03` | `00` | `3c` | `03` |

These rows match **exactly across all three phases**: automatic sensor
control stays off (`0x13=0`), exposure is `0x0335=821`, VTS is
`0x033c=828`, and only the requested gain changes. No unexpected register
change was observed on loading or using MCP200. Readbacks, frame logs and
images were saved to the laptop as phases completed.

Per the coordinator's decision rule, record **scene light** and move on;
there is no evidence here of encoder-induced exposure/register corruption.
The particular illumination difference from the earlier sessions was not
reconstructed. No production driver changes, automatic exposure algorithm,
ISP-register sweep or additional block experiment was made.
Watchdog recovery returned to stock in 88.0 s; serial, ping and HTTP 200
passed. The complete single-boot BBT cycle passed in 405.5 s.

## Pad-mux correction and sources

The real [stock PMU snapshot](ramboot-2026-12-20/pmu-sdc-stock.txt) has
`+0x54=0x55555500`, `+0x58[23:16]=0x55` and `+0x28=0x00841000`.
GM8126 rev 0.4 4.4.2.7/15/16 (PDF pp114,129-134) identifies pad
option 1 as CAP0/CAP1 and cap0 clock selector 0 as CAP0_CLK.
Stage 2's option 2 was a datasheet-based assumption, not validated
image routing. The DTS now restores option 1, including CAP0_FIELD.
Only the documented pad fields change; GPIO19, IR-cut and the unused
SoC CMOS output remain untouched.

A watchdog-protected, ISP-counter-only comparison of both options is
still required in M1. Neither this correction nor sensor I2C success
establishes a running capture clock. No capture access is permitted
with source 0 until M1 passes in that same boot with the sensor streaming.

## Safety and milestone status

Watchdog expiry must first return to stock unattended without loading
ISP or capture. Each subsequent ISP/capture test must arm `/dev/watchdog`
before device access and save console output on the laptop as it arrives.
No BME reads, GPIO19 drive, IR-cut changes, flash writes or `saveenv`.
Real frames/video stay in `~/camlogs/` and are never committed/uploaded.
Owner confirmation of lighting/view is required before M3.

The BBT watchdog option uses the RAM rootfs's existing BusyBox 1.36.1
`watchdog -F -T 25 -t 2 /dev/watchdog`. Its options were checked under
user-mode QEMU before hardware use. BBT first checks/unmounts SD,
verifies the feeder is alive without diagnostics, and then permits the
test. Expiry proof skips both module installation and the test script:
SIGSTOP pauses the known feeder PID with its watchdog FD still open.
BBT observes the reset/autoboot without commands, then requires stock's
serial shell, ping and HTTP 200. This is not a software-reboot proof.
Normal watchdog-protected runs also recover by expiry, leaving unsaved
camera files disposable; serial output is flushed to the laptop.

**PASS:** private `~/camlogs/bbt-20261223-164449/` records the hardware
proof with kernel `7.3.9-g6b7ed08dc3a6`: feeder stopped, reset observed,
stock shell in 88.0 seconds (includes stock boot), serial/ping/HTTP 200
confirmed, complete build/boot/proof/stock cycle 230.5 seconds.
The unattended path issued no reboot or U-Boot command after arming.
Eight targeted host regression tests and shell syntax checks pass.
Missing build-host pyserial was installed only in the private Stage 3
validation venv after the test runner reported it missing.

## M1 implementation sources

Only the ISP AHB gate is added: PMU `+0x38[21]`, active-high disable,
GM8126 rev 0.4 4.4.2.10 (PDF p117). No capture gate is registered:
unused-clock shutdown must not break the direct-OV7725 reference board.

The fixed ISP register sequence follows the ordered Stage 1 checklist,
not proprietary code: geometry, gains, black offsets and both matrices
are independently present in the real day dump and documented in Ch. 20
(20.4.2.6/8-20/31-46/52, PDF pp604-624). Reset/delay comes from
20.4.2.3 (PDF p602); only documented interrupt-mask bits from
20.4.2.127 (PDF pp659-661) are changed. Statistics, command DMA, image
DTO and DFS remain disabled; no ISP DMA buffers or LUTs are allocated.
Runtime PM owns ISP power `+0x0c[12]` and the ISP clock reference.
Its own async notifier links the raw sensor sink; capture remains the
eventual media-device/frame-buffer owner. A temporary M1 root bridge
will register the ISP graph without mapping or loading capture.

The stock size-info word `+0x3d0=0x02cf04ff` encodes 1279/719 despite
the datasheet's width/height prose; `+0x3d4=0x02d00500` is 1280/720.
M1 must compare actual readbacks, not incorrectly require `+0x3d0`
to equal the programmed source-size register.

First M1 measurement run, private `~/camlogs/bbt-20261223-165916/`,
passed the counter/geometry/mux checks but is **not a passing BBT cycle**:
recovery incorrectly probed the healthy RAM shell at 38400 before its
SD check, causing a serial-command timeout. Watchdog recovery then
returned to stock with serial/ping/HTTP confirmed. BBT now probes the
known RAM baud first; a focused regression covers this ordering.
M1 will be repeated before advancing to M2.

## M1 result: PASS

Private `~/camlogs/bbt-20261223-170558/`, kernel
`7.3.9-g826eaad0d1d9`. The sensor and ISP async notifiers completed a
two-pad ISP graph under a temporary root bridge. No capture module was
loaded, no capture address mapped/accessed, and no ISP DMA was enabled.
Both pad words were changed only within the documented input-bank masks;
original stock option 1 was restored, with stream stop between options.

| Pad option | Counter delta | Measured interval | Rate |
| --- | --- | --- | --- |
| 1, stock baseline | 320 | 10.640 s | 30.075 fps |
| 2, all input-bank fields including strobe | 314 | 10.480 s | 29.961 fps |
| 1, restored | 314 | 10.469 s | 29.991 fps |

Every phase read `+0x3d0=0x02cf04ff`, `+0x3d4=0x02d00500` and
`+0x00=0x80000000`. PMU began at `+0x54=0x55555500`,
`+0x58=0x1c550000`, `+0x28=0x00a41000` (capture on internal source 2).
The ISP works with either pad choice; no claim about capture-clock
availability with Bayer mux 2 follows. Keep stock option 1 for M2.

All three start/stops and module cleanup completed. The hardware watchdog
then returned to stock in 87.6 s, serial/ping/HTTP passed, and the complete
BBT cycle passed in 276.0 s. Nine host regressions pass. W=1 builds,
strict checkpatch and the new ISP binding/example checks are clean.
Full DT validation retains inherited SoC diagnostics, none for the ISP.

## M2 implementation and safety

Capture now owns a media device, a sink entity and immutable links through
the ISP to its sensor; the OV7725 route retains source 1, embedded sync,
640x480 negotiation and its 638-pixel active-window workaround.
The ISP route negotiates 1280x720, uses source 2 (`+0x3c=0x8180`)
both at setup and in frame lists, and stock `+0x44=0x00080000`.
These values come from the real capture dump and Ch. 19 19.4.8/10,
not assumptions about Bayer sync on the internal link.

Probe selects/read-checks the safe internal capture clock before its first
MMIO access. ISP capture lists/geometry are armed with reception disabled
on that internal clock, then upstream starts. ISP stream-on checks a fresh
one-second counter interval (28-32 fps allows one-frame sampling
granularity) and both measured size words before returning success.
Only then may capture select source-clock 0 and enable reception.
Stop/error paths mask/synchronize capture IRQs, stop DMA, and restore/read
check internal clock 2 before stopping upstream. If PMU restoration fails,
the error is explicit and upstream is retained rather than removing its
clock. Initial probe-clock restoration is deferred until after IRQ release.

The standard ISP test-pattern control inserts vertical/horizontal bars
before DT, the latest documented point (`+0x3f8[29:24]`), using only
enable and pattern-type bits from 20.4.2.130, PDF pp662-663. Optional
processing and ISP DMA stay disabled. M2 hardware and reference-OV7725
Reference QEMU passes; hardware bar-content acceptance fails as recorded
below. No real-picture or chroma-order claim is made.

### Initial M2 measurement: DMA completes, bars FAIL

This and the following stop-gate sections describe the **earlier checkpoint**.
The coordinator's correction and successful light/image tests above supersede
their old link-blocker conclusion; the measurements are retained as evidence.

New QEMU `b50d2a638d01` with the reference DTB/OV7725 and this media
graph passed two 30-frame runs: 640x480, 614,400 bytes, zero sequence
gaps, 30.072 and 29.959 fps. This validates the reference route, not
real ISP image registers or source selection.

Private `~/camlogs/bbt-20261223-172618/`, kernel
`7.3.9-g3c6f459c00f7`, completed 30 buffers at 1280x720/stride 2560.
The saved frame is exactly 1,843,200 bytes, but every sampled pixel is
neutral black (`80 00 80 00`), not bars. Thus **M2 has not passed**.
The capture sample had two sequence gaps and 28.076 fps; it is not a
300-frame/no-error result. No room picture was requested or captured
intentionally. The frame/PNG stay only in the laptop's private camlogs.

Measured stock-baseline settings: PMU `+0x28=0x00841000`, pad mux 1;
CAP `+0x3c=0x8180`, `+0x44=0x00080000`,
`+0x50/+0x58/+0x68=0x02d00500`; ISP function `0x80000000`,
sizes match M1, late pattern `+0x3f8=0x21000000`.
Capture `+0x60=0x00050038` was still its documented reset offset
(56,5), unlike the real stock dump's zero. The ISP route now writes
zero explicitly; the direct OV7725 route retains its original offset.

CMA remains 24 MiB: total 24,576 KiB, free 24,316 KiB before the run
and after queue/module cleanup. No CMA increase was made. Stock recovery
and the BBT transport cycle passed (282.5 s), independently of the
failed bar-content acceptance.

### Bounded M2 controls and required stop

Private `~/camlogs/bbt-20261223-173507/`, kernel
`7.3.9-g040207f873d6`, restored stock source offset zero and compared:

| Capture source | Late DT pattern word | Completed buffers | Content / rate |
| --- | --- | --- | --- |
| 2 (`0x8180`) | `0x21000000` | 30, each 1,843,200 bytes | Essentially black; 28.076 fps, 2 sequence gaps |
| 2 (`0x8180`) | `0x2f000000` | 30, each 1,843,200 bytes | Essentially black; 28.076 fps, 2 sequence gaps |
| 2 (`0x8180`) | `0x3f000000` | 30, each 1,843,200 bytes | Essentially black; 28.076 fps, 2 sequence gaps |
| 1 (`0x4140`) | `0x2f000000` | **0**, bounded 5-second timeout | No completed frame; source 2 driver restored afterwards |

The source-1 control was a private, SHA256-checked test module built from
the committed capture source with **only** `CAP_ISP_SOURCE` changed;
a source comparison verified this. It changes startup and per-frame
selectors together, leaving geometry, clock and sync identical. No
diagnostic knob or alternate driver is added to the production tree.
Pattern variants were bounded writes only within the documented six-bit
DT field while ISP/capture were already streaming under the watchdog.
The ambiguous RGB sub-bit descriptions were not promoted to confirmed
definitions; no experimental `0x2f/0x3f` value was added to the driver.

All four cases read back:

- PMU `+0x28=0x00841000`, `+0x38=0xf85fe2f3`,
  `+0x54=0x55555500`, `+0x58=0x1c550000`,
  `+0x7c=0x9c63300f`; ISP power word `+0x0c=0`.
- CAP `+0x44=0x00080000`, `+0x50/+0x58/+0x68=0x02d00500`,
  `+0x60/+0x64=0`, pitch `+0x21c=0x280` words, packed DMA `+0x204=1`.
  Path source readback was `0x8180` or `0x4140` as selected.
- ISP function `0x80000000`, sizes `0x02cf04ff/0x02d00500`,
  status `+0x3e4=0x80070000`, state `+0x3f0/+0x3f4=0x203/1`;
  pattern readback matched each attempted word. Every stream-on
  independently verified input at about 30 fps before capture clock 0.

More than 99.95% of sampled packed chroma/luma pairs in each saved
full-size source-2 frame are `(128,0)`; the remainder differ by only a
few LSB. Neither vertical nor horizontal bars are visible. Neutral
chroma cannot settle U/V order, so the existing UYVY ABI remains
provisional for this route. No recognizable real image, Bayer/orientation
judgment, 300-frame/no-error run, 20-cycle run or H.264 file is claimed.

**Two-pixel margin:** 1280-wide windows complete DMA without reducing
the active width to 1278. This does not yet verify visible edge geometry
or prove the margin irrelevant to valid ISP image content. The direct
OV7725 width-minus-two workaround is unchanged.

CMA again returned to 24,316 KiB free out of 24,576 KiB after buffers
and modules were released. Concurrent encoder allocations were not
measured. Stock watchdog recovery passed in 88.1 s; serial, ping and
HTTP 200 passed; complete BBT transport/control cycle was 279.9 s.
A BBT PASS here means the scripted measurements/recovery completed,
**not** that the colour-bar milestone passed.

The required M2 stop gate is reached after source, clock, sync and
geometry checks. **No ISP image DMA, earlier pattern insertion, extra
clock/sync experiments or architecture fallback was attempted.**
Further diagnostics need the owner's decision. QEMU cannot resolve this
failure because it does not enforce source selection or model ISP image
register effects.

### Final safety/validation follow-through

The requested teardown audit found another clock hazard: async notifier
teardown removes child sensors before the capture bridge. ISP unbind/remove
now notifies capture synchronously with EOS before stopping its sensor.
Capture first stops DMA/IRQs and restores its safe internal clock, then
returns queued buffers with error. Hardware-stop state makes the later
vb2 stream-off idempotent. This is a teardown fix, not another hardware
routing experiment after the stop gate.

The final strict aggregate-diff check prompted a dedicated ISP maintainer
entry and a fuller Kconfig help paragraph. Binding and implementation
checks are run separately: checkpatch warns when they are combined in one
patch, so split the binding when preparing the eventual upstream series.
No existing commits were amended or rewritten.

W=1 builds and strict checkpatch are clean for the new driver changes;
the ISP binding/example passes `dt_binding_check`, and full checks of both
DTBs retain inherited SoC diagnostics with none for the ISP. Ten BBT
host regressions pass, including a failed-test path that already consumed
the reset and stock prompts: only after the RAM-baud probe fails does BBT
solicit a fresh stock prompt. Final QEMU checks include two 30-frame reference
OV7725 runs (zero gaps, about 30 fps) and an injected active-stream EOS:
the reader exits with EIO and PMU capture clock is restored to source 2.
This final EOS/disconnect path is emulation-tested, not camera-hot-unbind
qualified. That checkpoint stopped hardware tests; the coordinator later
authorized the light/gamma/M3/M4 continuation recorded above.

## Stage 4 (divinus) handoff

- Proven graph: OV9710 SBGGR10_1X10 1280x800 -> ISP crop (0,40),
  1280x720 -> cap0 local-video source **2**, packed **UYVY**, stride 2560,
  **1,843,200 bytes**, full range / BT.601 matrix / sRGB transfer.
  Source 1 times out; live sensor pixels, light response and owner-confirmed
  colours/orientation establish the source-2 link.
- Keep pad mux **1**, PMU capture clock 0 only after the same-start live
  ISP counter/size proof, and hardware watchdog/logging. Lists are armed on
  safe internal clock 2 before ISP/sensor start; stop/error/disconnect restores
  that clock before upstream shutdown. Do not register unused capture gates.
- M3: 300 gap-free frames at 30.011568 fps, 20 restarts. The earlier losses
  were a mid-stream blocking frame-save artifact, not a sustained driver
  defect. Avoid holding scarce capture buffers for filesystem/network I/O.
- Capture EXPBUF -> MCP200 DMABUF import works; native 300-frame/10-second
  H.264 decodes. Four raw + two coded buffers and encoder working storage
  leave 8,532 KiB CMA free; retain 24 MiB CMA for this budget.
- Discover nodes by driver/card, not number. Loading MCP200 first gives
  encoder video0 and capture video1; capture-only tests used video0.
- Sensor controls are forwarded through the ISP. Defaults remain gain 9,
  exposure 821, VBLANK 28; the M3/M4 fixed test used gain 32. The clock
  guard currently expects the approximately 30-fps base mode on start;
  Step A's slow exposure was applied only after that proof.
- Own sRGB gamma is initialized in all three banks before enabling bit 5.
  DT test patterns have no verified replacement effect here and are not
  exposed. Statistics, image/command DMA and other optional blocks stay off.
- Exposure Step 0 records **scene light**, not an MCP200-induced gain or
  exposure change: gain response and all six sensor registers agree in one
  boot before/after probe and during encoding. Fixed settings still cannot
  adapt to illumination; production video tuning/AE/AWB/denoise remain
  Stage 5. No automatic controls were added in Stage 3.

All saved frames/PNG and raw logs stay in laptop `~/camlogs/`, not Git,
the build host or upstream posts. The camera was returned to stock.
