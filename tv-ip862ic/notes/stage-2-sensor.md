# Stage 2: OV9710 sensor and TV-IP862IC device tree

Implemented and RAM-tested on 2026-12-23. Kernel edits/builds/commits were
on geoduck-tools; camera tests used the laptop's `bbt.py`. No ISP/capture
driver changes, hardware MTD writes, `saveenv`, PTZ commands, IR-cut GPIO
actuation, BME accesses or image capture were issued by this work.

## Result and accepted limits

- Board DTB boots; OV9710 at I2C0 `0x30` reports ID `0x97 0x11`.
- The sensor uses an **independent 24 MHz sensor-board oscillator**, not
  the SoC CMOS output. The original Stage 1 inference was wrong; see the
  discriminator below. The board and driver now use 24 MHz.
- A private temporary V4L2 bridge applied the mode and exercised controls:
  **1280x800 SBGGR10_1X10 (`0x3007`)**. Normal probe only identifies the
  sensor and enters standby; it does not start a stream. The temporary
  bridge/test is not committed.
- Software standby, repeated start/stop, injected startup failure and
  unbind/rebind pass; clock prepare/enable references return to zero.
  The fixed oscillator itself stays on.
- Ethernet/TFTP/ping and MCP200 `/dev/video0` still work.
- GPIO22 blinks the **rear WPS indicator**, confirmed by the owner; its
  Linux LED name is now `tv-ip862ic:wps`. GPIO27 Reset generated
  KEY_RESTART (`408`) press and release events.
- WPS is SW1, the tall switch on PT2022D; Reset is SW2. The owner reported
  the WPS switch physically unusable and deferred disassembly/testing.
  GPIO28 reports KEY_WPS_BUTTON (`529`) asserted, not a verified physical
  press/release. Do not claim that switch works.
- The owner accepted fixed-day-mode completion with the unused night-only
  `0x7e` function unconfirmed, and accepted documenting unchanged baseline
  W=1 warnings instead of fixing unrelated code.

## Board facts added or changed

The authoritative entries and correction log are in the
[board-facts ledger](tv-ip862ic-board-wiring.md). Stage 2 added or changed:

- **WPS LED:** GPIO22-only blink and owner identification; corrected node,
  function, LED label and GPIO line name from `status` to `wps`.
- **Sensor clock:** completed the gated-SoC-output ID/write/restore test,
  replacing the SoC-clock inference with independent X1/24 MHz evidence.
- **Buttons:** Reset press/release verified; WPS initial asserted state is
  not a physical press, and the reported mechanical problem is unconfirmed.
- **Mux/safety:** masked GPIO setup preserves reserved GPIO19 and both
  IR-cut muxes; GPIO19 remained input-high and IR-cut was not driven.
- **Peripheral status:** Ethernet and MCP200 probe verified; SD mount/unmount
  verified; audio routing audited, but encoding/live audio remain untested.
- **Board inventory:** FCC board/switch/motor facts and full PMU ID
  clarified as observed evidence, not camera-tested part markings.

## Clock-source correction

With no sensor driver bound, the approved RAM test saved the SoC clock
bits, cleared PMU `+0x6c[17]`, set `+0x3c[26]`, and read both back:

| State | PMU `+0x3c` | PMU `+0x6c` |
| --- | --- | --- |
| Original | `0xfbff00de` | `0x0076c417` |
| CMOS gated / output disabled | `0xffff00de` | `0x0074c417` |
| Restored | `0xfbff00de` | `0x0076c417` |

Eight ID reads, spaced one second apart while gated, all returned
`0x97 0x11`. Gain register `0x00` was changed from `0x00` to `0x01`,
read back as `0x01`, then restored/read as `0x00`. Clock bits and the
post-restore ID were checked. PMU `+0x58[1:0]` was zero even before the
test: the SoC clock-output pad was not selected. This independently
establishes that sensor I2C operation does not require the SoC output.
Initial PMU `+0x70` was `0x13104104` (field 19, divide by 20), another
reason not to equate that unused output's divider with sensor XCLK.

The [FCC internal-photos exhibit](https://fccid.io/XU8TVIP662-862/Internal-Photos/Internal-Photos-pdf-2117917)
for FCC ID XU8TVIP662-862, **EUT PHOTOS - FCC**, report **130925E07**,
PDF page **4** (printed page 6), shows four-pad X1 behind the OV9710 on
PT2022S, with surrounding components consistent with an oscillator.
The frequency marking is not legible enough to claim a direct photo
measurement; the 24 MHz choice is corroborated by the timing evidence.
The local reference PDF and rendered photos are not committed.

The stock PLL interpretation checks numerically:
`0x5c=0x59`, `0x5d=0x00`, `0x11=0x00` give a factor
`7 / (2 * 1 * 1 * 2) = 7/4`. Vendor disassembly was a cross-check,
not copied implementation. Independently, the GPL OV9712 reference uses
24 MHz / 42 MHz with `0x5c=0x52`, `0x5d=0`, `0x11=1`: its doubled
multiplier and extra divide-by-two give the same effective ratio.

HTS 1690 * VTS 828 = **1,399,320 clocks/frame**:

- 24 MHz * 7/4 = 42 MHz -> **30.01458 fps**, about 300.15 frames/10 s.
- (540 MHz / 22) * 7/4 -> **30.69673 fps**, about 306.97 frames/10 s.

The owner's stock measurement of **298-301 frames per `sleep 10`**
supports 24 MHz, not the SoC rate. No oscilloscope/frequency-counter
measurement was made here. Stock's "cmos clk out 24545454 Hz" message
describes programming an unused SoC output, not the camera's wiring.

With owner approval, the CMOS commits were removed from the board series
and preserved/pushed on **`gm8126-cmos-clock`** (tip `599dc714c`).
The complete old series is preserved on
**`gm8126-tv-ip862ic-before-clock-fix`** (tip `ce1e82d9e`).
Clock corrections were folded into the sensor/binding and board commits;
the fork was rewritten with an explicit lease and the laptop synchronized.
The main series has no changes to `clk-gm8126.c` or its clock-ID header.

## Sources and implementation provenance

Register facts have independent sources; no vendor code was copied.
Disassembly checked or explained other evidence, never supplying the sole
source for implemented register programming.

| Fact | Source |
| --- | --- |
| Actual sensor clock | Unbound gating/write/restore test above; FCC X1; public 24 MHz/42 MHz mode and stock timing/frame counts. |
| PMU test bits and Bayer/GPIO mux fields | Private GM8126 rev 0.4, PMU 4.4.2.7/11/14-18/20/21, PDF pp114-115/119/126-146. Only independently worded register facts are recorded here. |
| Sensor address/ID, final bytes and orientation | Real [day](isp210-2026-12-18/day/ov9710_i2cdump.txt) / [night](isp210-2026-12-18/night/ov9710_i2cdump.txt) dumps and these camera tests. |
| Initialization order and final `0x5d/0x63/0x96` adjustments | Logged stock execution: private Stage 1 `stock-sensor-unimp.log`, identified by SHA256 in [architecture section 5](stage-1-architecture.md#5-qemu-result-and-stage-0-decision); not a running-dump replay. |
| Standby, exposure bytes, canonical gain codes, VTS programming | GPL-2.0 [Xiaomi-Dafang OV9712 driver](https://github.com/EliasKotlyar/Xiaomi-Dafang-Software/blob/1cfed9e1735c3bd376f86195318a9067161cb3d3/drivers/sensors/ov9712/ov9712.c), same chip ID; camera readbacks corroborate them. Captured-file SHA256 `e3eb92b15ecb4e3f8eb71fd577a54c3cd7a50c8e5d809f72e0d0bf517988f6e1`. |
| PCLK 42 MHz, line length 1690 | Real [stock boot](isp210-2026-12-18/dmesg-fresh-boot.txt), public reference and timing cross-check above. |
| CCI, subdev state and runtime-PM API usage | Recent mainline drivers in this tree, principally `ov02e10.c` and `ov2732.c`; newly written OV9710 logic. |

The glutinium `omnivision_ov9712_plus` file was also inspected as requested.
A compatible per-file licence was not established in this work, so no
otherwise-unconfirmed implementation fact depends on it. VBLANK uses the
GPL reference's `0x3d/0x3e`, not an assumed dummy-row/exposure coupling.

Two old-trace bytes needed board-mode reconciliation: use stock `0x04=0x08`
instead of transient `0xc8` for orientation; use `0x03=0x0a` instead of
`0x03`. The latter matches both real stock dumps and the GPL 1280x800
sequence, and was corrected after the first complete hardware comparison.
The observed initialization order is retained.

Reset/PWDN wiring, sensor supply switching, the full `0x7e` function and
the precise function of runtime-changing `0x2f` remain unconfirmed.
No wiring is invented, neither byte is written, and no flip, sensor-pattern
or autonomous-3A control is exposed. No unconfirmed Stage 1 vendor-only
register fact is required by the implemented driver.

## Board safety, pads and audio

PMU `+0x60` uses mask **`0x0003fe00`**, value **`0x00015000`**:
GPIO22's field `[11:9]` is cleared; GPIO27/28/29 use `[17:12]`.
**GPIO19's mux `[2:0]` is excluded.** GPIO20's mux `[5:3]` and GPIO6's
PMU `+0x50[11:10]` are also untouched.

GPIO19 is reserved with `gpio-reserved-ranges = <19 1>` and remained
**input-high** on camera. Never make it output-low. IR-cut GPIO6/20 and
digital input GPIO29 have line names, not kernel actuators; GPIO6 remained
undriven. No IR-cut hog or output consumer exists.

Bayer input pads have their own state, not the reference direct-YUV
`cap_pins`: PMU `+0x54`, mask/value `0xfffffc00/0xaaaaa800`;
PMU `+0x58`, mask/value `0x00ff0000/0x00aa0000`. The complete 12-bit pad
bank is selected as inputs, including unused bits; the endpoint is 10-bit.
Actual image/bit alignment still needs Stage 3. **No SoC XCLK output pin
is claimed or configured.** Final PMU `+0x58` read `0x1caa0000`.

**Stage 3 correction:** those are historical Stage 2 settings, not the
current baseline. Stock uses CAP0/CAP1 mux option 1; the board DTS and
[ledger correction](tv-ip862ic-board-wiring.md#corrections) now reflect it.

Cap0 stays disabled and its inherited direct-YUV pin state is removed on
this board. Only the sensor output endpoint exists; ISP/capture links
await Stage 3. UART, Ethernet, SPI NOR, SD, H.264, 128 MiB memory and the
last 36 KiB ramoops/boot-counter reservation follow the reference board.
The PTZ MCU at `0x13` is a comment only.

Audio was audited against the real
[stock PMU snapshot](ramboot-2026-12-20/pmu-sdc-stock.txt):
`+0x6c[26]=0` selects the internal codec route; `+0x9c[23:22]=3` and
`+0x98[18]=1` match the existing ADDA300 driver's single-ended default.
Retain internal simple-audio-card/I2S/ADDA300, with no external I2S mux
or speaker-BTL property. Record/playback quality remains later work.

FCC PDF page **7** (printed 9) shows PT2022D and its switches; SW1 is the
tall WPS switch, SW2 Reset. PDF page **2** (printed 4) shows PT2022W:
the PTZ controller drives both motors through a ULN2803A, with pan and
tilt limit connectors. These are board facts, not permission to move PTZ.

## Mode, power lifetime and complete readback

One 1280x800 mode, fixed BG orientation, CCI 8-bit register indices.
Exposure uses line units at `0x16:0x10`; analogue gain is a monotonic
coarse/fine index 0..63 selecting canonical register codes through `0x7f`.
Default gain index 9 is `0x09`, exposure `0x0335`; pixel rate 42 MHz.
HBLANK is read-only 410; VBLANK defaults to 28 (VTS 828), programs
`0x3e:0x3d`, and updates exposure limits with a four-line margin.
There is no serial-link-frequency control on this parallel bus.

Tests exercised gain `0x7f` then `0x09`, VTS 2800 (`0x0af0`), exposure
2796 (`0x0aec`), then restored VTS 828 / exposure 821. Actual frame
intervals at extreme timing settings await Stage 3 frames.

Runtime PM balances the fixed-clock reference; it does **not** gate the
oscillator. Streaming reads `0x09=0x00`; stopped/suspended reads `0x10`.
Startup failures and removal of an active sensor attempt software standby.
The private test injected `-EOPNOTSUPP` by limiting I2C-core write length;
the reset write was rejected before transmission. Cleanup failure was
logged explicitly, existing standby remained set, the next start/stop
passed, and CCF prepare/enable counts ended at **zero** with rate
**24,000,000 Hz**. No other I2C address was touched. Rebind also passed.
A real I2C failure can prevent software standby; the error is surfaced,
not disguised as electrical power-off of the always-on oscillator.

All **256/256** registers were read after applying/restoring the mode.
In the final 24 MHz run, **251/256 match stock day exactly**:

| Byte(s) | Stock day -> Stage 2 | Explanation |
| --- | --- | --- |
| `0x2d` | `08 -> 00` | Stock AE left dummy rows; fixed manual mode deliberately keeps the traced zero extension and uses VTS for blanking. |
| `0x2f` | `3a -> 73` | Changes without driver writes: fixed-control samples were `00,72,73,73` one second apart. Runtime readback, not static mode configuration; no specific counter/function is guessed. |
| `0x45/0x46/0x47` | `bd/b9/b9 -> be/ba/ba` | One-LSB black-level variations. The GPL reference's disabled black-pedestal getter identifies these readback bytes. The mode never writes them; earlier runs matched or differed by one LSB. |

Against stock night **248/256** match. Besides those runtime/black-level
bytes, fixed-day gain/exposure intentionally differ (`0x00`: `0b -> 09`,
`0x16:0x10`: `00cf -> 0335`). The remaining night-only difference,
**`0x7e: 0b -> 00`**, has unconfirmed function and is unused/unwritten.
Day stock and all timed samples read zero. The owner accepted carrying
this unknown instead of guessing or forcing a dump match.

Private evidence is under `~/camlogs/`, not in Git:

- `bbt-20261223-140109`: rear WPS LED observed; Reset press/release recorded.
  Interrupted after WPS-switch testing was deferred; stock restored.
- `bbt-20261223-145204`: unbound clock-source discriminator PASS,
  **518.8 s** including W=1 build; clock/gain restored and stock healthy.
- `bbt-20261223-151700`: corrected 24 MHz format/mode/controls/standby/error/
  rebind/Ethernet/MCP200 PASS, **234.4 s**; stock serial/ping/HTTP restored.

Sensor functional revision is `c892416d1a8a`. The later board-facts
consolidation renames the GPIO22 LED ABI to WPS without changing its pin or
polarity; the correction is logged in the ledger.
Earlier harness failures/timeouts are not reported as passing BBT cycles.

## Build and validation

The existing build-host config needed runtime PM and board inputs:

```sh
scripts/config -e PM -m VIDEO_OV9710 -e INPUT_EVDEV -e KEYBOARD_GPIO \
    -e NEW_LEDS -e LEDS_CLASS -e LEDS_GPIO -e DEBUG_FS
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- olddefconfig
make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- W=1 -j4 \
    zImage modules grainmedia/gm8126-tv-ip862ic.dtb
```

`bbt-build.sh` now keeps W=1 and exports a scratch TMPDIR for compiler
helpers. `bbt-smoke.sh` checks the board model and bound driver's verified
ID without forcing I2C reads against a bound/suspended device.

Strict checkpatch reports zero errors/warnings/checks on new sensor,
DTS and binding files. `dt_binding_check` passes for OV9710, board,
FTGPIO010 and pinctrl-single. The latter two needed small schema fixes:
allow standard GPIO names/reservations, and model multiple bit tuples as
a matrix; examples exercise both.

Full `dtbs_check` ran on both DTBs: **zero new-board-only diagnostics**,
with 16 identical inherited messages (older missing SoC bindings, PMU
typing, SSP/RTC schema mismatches). Full W=1 builds succeed with no new-code
warnings; three unchanged baseline warnings remain in ARM `signal.c`,
JFFS2 `writev.c`, and PS/2 `synaptics.c`, accepted by the owner. None were
suppressed. Existing BBT host unit tests: **5 passed**; shell checks pass.

Current QEMU separately builds and passes GM8126 regressions; the rewritten
24 MHz board/kernel also boots and reads `0x97 0x11` with `sensor=ov9710`.
Versions, stock-flash results and limits are in
[architecture section 5](stage-1-architecture.md#5-qemu-result-and-stage-0-decision).

## Stage 3 handoff

Register the real bridge/media device before expecting a subdev node.
Use sensor stream/standby operations, not the unused SoC CMOS gate.
Always-on XCLK does **not** establish that the pixel clock needed by cap0
runs during standby. Have that selected pixel clock running before any
capture-register access or risk a permanent bus stall (OpenIPC/linux#567).
Check its two-pixel line margin on the 1280-wide ISP route.

Keep the direct-YUV route intact and do not reapply its pad state here.
Stock cap1 is disabled, strengthening source 2 = ISP on cap0. ISP `+0x3f8`
SI/CI/DT colour bars can isolate ISP -> capture from the sensor. QEMU can
test probe/I2C/IRQ/statistics/exposure/capture flow, but not enforce CAP
`+0x3c` source selection or model ISP image-register effects. Real routing,
timing/DMA, Bayer/chroma and image acceptance remain hardware work.
Carry unused `0x7e` and WPS-switch repair/testing forward explicitly.
