# Stage 1: ISP210P tuning map and initialization order

Research on geoduck-tools, 2026-12-23. Facts and proposed tests only; no
driver code or vendor tables are included. Evidence notation and reference
keys D/H/C/V/Q/L are defined in the
[architecture note](stage-1-architecture.md). Page numbers below are **PDF
pages** of GM8126 rev 0.4, not the printed page number.

**datasheet**: offsets here are relative to ISP `0x92300000` unless prefixed
CAP or PMU. Use the private split datasheet's `registers.tsv` and chapter
20, not the old monolithic text. Table 20-2 spans pp592-597.

## Board facts added or changed

This companion adds no separate wiring claims. Its observed stock geometry/
Bayer metadata and initialization evidence share the Stage 1 entries in the
[board-facts ledger](tv-ip862ic-board-wiring.md); the former clock-source
inference and its Stage 2 correction are logged there.

## 1. First-frame blocks and fixed values

| Purpose | Offset(s) and interpretation | Initial experiment | Evidence |
| --- | --- | --- | --- |
| Reset/start | `+0x08`: software reset bit 28, delay field 27:24. `+0x00[31]`: capture enable; `+0x0c=0`: continuous sensor input, explicit active-window origin. | Reset write `0x1f000000`, bounded wait/delay, program while stopped; enable only after capture buffers are armed. Actual post-reset word on stock `0x0f000010` includes revision. | **vendor code** V `hal_isp_sw_reset/init`; **measured** H/Q; **datasheet** 20.4.2.1/3/4, pp598-603. |
| Raw interface | `+0x14=0x00000e21`: Bayer BG, 10-bit, H high-valid, V high-sync. | Preserve stock orientation/phase and raw input tuple. | **measured** H/Q + **datasheet** 20.4.2.6, pp604-605. |
| Geometry | `+0x20=0x03200500`, `+0x24=0x00280000`, `+0x28=0x02d00500`, `+0x30=0x02d00500`, `+0x34=0`, `+0x38=0x02d00500`. | 1280x800 source -> (0,40) 1280x720 active -> same-size target/crop. | **measured** H/Q + **datasheet** 20.4.2.8-14, pp606-608. |
| Blanking | `+0x2c=0x000800a0`; `+0xec=0x01000100` stock. | Keep these distinct from sensor's line period/HTP1690. | **measured** H; `+0x2c` also Q/V; **datasheet** 20.4.2.11/52, pp607/624. |
| Sensor fixed 3A state | I2C `0x13=0`; stock day gain `0x00=0x09`, exposure `0x16/0x10=0x03/0x35`. Initialization has extension `0x2e/0x2d=0/0`, but the real day dump has `0/8`; Stage 2 fixed mode intentionally leaves zero. | Use verified fixed exposure/gain and initialization order, not a running-dump replay. Sensor XCLK is independent 24 MHz, as established in Stage 2. | **measured** H/Q and [Stage 2](stage-2-sensor.md), cross-checked against compatible GPL OV9712 code. |
| Manual black level | `+0x58`: four byte offsets R/B/Gr/Gb. Stock `0x03030303`; `+0x50[17:16]=2` precision selection. | Manual offsets; ABLC bit 2 off. | **measured** H/Q; **vendor code** `hal_isp_set_ob_offset`; **datasheet** 20.4.2.18/20, pp610-611. |
| Fixed WB | `+0x90`: raw B/R Q2.10 gains; stock `0x07d404a4` = B2004/R1188. `+0x94=0x04000400` green unity. `+0x98=0x04000400`, `+0x9c=0x400` RGB post-gains unity. | Fixed raw gains, no AWB engine. Unity=1024, not 1. | **measured** H; **vendor code** `hal_isp_set_raw_gain/rgb_gain`; **datasheet** 20.4.2.31-34, pp615-616. |
| Demosaic / color correction | CC matrix `+0xa0..+0xb4`, two signed 12-bit Q1.10 coefficients per first word of each row, third coefficient/offset in second word. Demosaic has no separate enable in the documented function word. | Explicit identity CC for a neutral diagnostic, or the measured fixed CC below for the board lens/sensor. No dynamic gain linkage initially. | **datasheet** 20.4.2.35-40, pp617-618; **vendor code** V; proposed simplification **guess**. |
| RGB -> YCbCr | Conversion matrix `+0xb8..+0xcc` independent of cfg's CC matrix. Vendor reset installs it before cfg application. | Initialize explicitly, even when optional blocks are bypassed. | **vendor code** `hal_isp_init/reset_cv_matrix`; **measured** H/Q; **datasheet** 20.4.2.41-46, pp619-621. |
| Destination type | `+0x3c=5`: YCbCr422, full-range setting, no explicit swap bits. | Live-link route with image DTO off. Verify actual chroma sequence in memory downstream. | **measured** H/Q; **datasheet** 20.4.2.15, pp608-609. |
| DMA/statistics | `+0x00[14]` image DTO off; bit 15 dark-frame subtraction off; bits16..19 statistics off. Bases `+0x210`, `+0x220..+0x244`, `+0x280..+0x2ac` unused for this first experiment. | No ISP image/statistics/command allocation if all consumers remain disabled; capture owns frame buffers. | **datasheet** 20.4.2.1/99-118, pp598-600/645-649; stock image/command zeros **measured** H; initial all-statistics-off experiment **guess**. |
| Optional processing | Function bits 0 shading, 1 RMC, 3 DPC, 4 CTK, 5 gamma, 6 YCC, 7 CS, 8 IE, 9 FCS, 10 CE, 11 sharpness, 12 hue, 13 BCS, 20 raw NR, 21 color NR, 22 sharpness NR. | **guess**: bypass initially; initialize every corresponding LUT/parameter before enabling its block. Bypassed gamma may look dark, not necessarily broken. | **datasheet** 20.4.2.1, pp598-600. |

**measured** (H) + **vendor code** (V): the board's fixed CC matrix words
are `0x0f6a0526, 0x00000f2b, 0x051a0f48, 0x00000f7c,
0x0cb30031, 0x000006ef` at `+0xa0..+0xb4`. Identity instead is
`0x400, 0, 0x04000000, 0, 0, 0x400`.
The conversion matrix words at `+0xb8..+0xcc` are
`0x0e540200, 0x00000fad, 0x02590132, 0x00000074,
0x0ead0f54, 0x00000200`.
These are short register facts, not a copied proprietary configuration.

**guess**: an optional-block-bypassed, statistics-off, DTO-off experiment
needs the required geometry/black/gain/matrix setup above, not a blindly
replayed `0x80773b79`. That stock word enables 3A statistics and many optional
blocks; the cfg's `FUNC_EN=0x00703a39` also is not the final running word.
Neither is an approved all-purpose minimal mask.

## 2. All cfg sections -> hardware/software

**vendor code**: the checked private cfg has 24 sections (correcting the
original PLAN's count of 25). Scalar/array dimensions
were checked locally. Each hardware row below was compared with the
corresponding `hal_isp_set_*` entry point; observed write-bank dimensions
also agree with Q. Unless a row says otherwise, values within a selected
table are not reproduced here.

| Section / fields | Destination / transformation | First frame / remaining work | Evidence |
| --- | --- | --- | --- |
| `ISP_INFO` | Version/ISP/lens/sensor/AE/AWB identity. No one-to-one MMIO register. | Validate metadata in a future loader; no tuning ABI selected here. | **vendor code** V cfg parser; metadata has no direct initialization write in Q. |
| `ISP_FUNC`: `FUNC_EN`, four `GAIN_TH` | Function mask `+0x00`; gain thresholds select software operating bands, not four adjacent registers. Runtime also enables statistics/other processing. | Use an explicit reduced mask first. TODO gain-band enable/disable policy in Stage 5. | **vendor code** V `dev_start/isp_dev_auto_adjustment`; **datasheet** 20.4.2.1, pp598-600. |
| `ISP_ADJ`: eight-element `GAIN_TH/CTK_LEV/NR_LEV/SP_DMP/SP_LEV/DPC_LEV` | Software gain-linked adjustment of CTK/NR/SP/DPC and damping; not a contiguous LUT aperture. | Off/frozen for first frame. TODO interpolation, units and band-edge behavior. | **vendor code** V `isp_dev_auto_adjustment` and cfg shapes. |
| `ISP_BLC`: four `OB` | Pack bytes R/B/Gr/Gb into `+0x58`; select precision in `+0x50[17:16]`. | Required fixed black-level setup above. | **vendor code** `hal_isp_set_ob_offset`; **datasheet** 20.4.2.18-20, pp610-611; **measured** H/Q. |
| `ISP_RMC`: R/G/B, 256 words each | R `+0x7000..+0x73fc`; B `+0x7400..+0x77fc`; same G table to Gr `+0x7800..+0x7bfc` and Gb `+0x7c00..+0x7ffc`. | Bypass initially. TODO curve meaning/validation if enabled. Datasheet summary/detail contains inconsistent green-bank addresses; use actual vendor writes, not its apparent `+0x8000` green typo. | **vendor code** `hal_isp_set_rmc_table`; **measured** Q bank run; **datasheet** 20.4.2.159-164, pp674-676. |
| `ISP_DPC`: recovery mode + five thresholds | Recovery field in `+0x80[4]`; selected threshold at `+0x84`, not five registers. The setter preserves other control bits. | Bypass first. Stock low bit in `+0x80` is 1; Q's zero-returning read destroys it. TODO gain adjustment to thresholds. | **vendor code** `hal_isp_set_dpc`; **datasheet** 20.4.2.27/28, p614; **measured** H/Q. |
| `ISP_RDN`: five threshold/weight pairs | Selected pair `+0x400/+0x404`. | Bypass first; TODO parser/adjustment mismatch below. | **vendor code** `hal_isp_set_rdn`; **datasheet** 20.4.2.131/132, p664. |
| `ISP_CTK`: five threshold/weight pairs | Selected pair `+0x88/+0x8c`. | Bypass first; TODO distinguish runtime defaults from cfg arrays. | **vendor code** `hal_isp_set_ctk`; **datasheet** 20.4.2.29/30, pp614-615. |
| `ISP_SHDC`: reference origins, center, shift, directional coefficients, offset | Center -> `+0x60`; shift -> `+0x6c`; offset -> `+0x70`; RB/green up, down, right, left pairs -> `+0x440/444`, `448/44c`, `450/454`, `458/45c`. Reference origins participate in software center adjustment. | Bypass first. Cfg center y380 becomes y340 after the 40-row input crop (`+0x60=0x015402c7`); x711 unchanged. | **vendor code** `isp_dev_adjust_shdc_center_xy/hal_isp_set_shdc_prop`; **measured** H/Q; **datasheet** 20.4.2.22-24/136-143, pp612-613/665-668. |
| `ISP_CDN`: five threshold/weight pairs | Selected pair `+0x408/+0x40c`. | Bypass first; TODO validate gain-dependent values. | **vendor code** `hal_isp_set_cdn`; **datasheet** 20.4.2.133/134, pp664-665. |
| `ISP_CC`: nine `MATRIX` coefficients | Row-major 3x3 packed into six words `+0xa0..+0xb4`; signed 12-bit Q1.10, not nine full-width consecutive MMIO words. | Fixed matrix/identity usable now; offsets must be initialized too. | **vendor code** `hal_isp_set_cc_matrix`; **datasheet** 20.4.2.35-40, pp617-618; **measured** H/Q. |
| `ISP_GM`: 1,408 `GM` words | Same segmented curve into R `+0x1000..+0x25fc`, G `+0x3000..+0x45fc`, B `+0x5000..+0x65fc`; `+0x18` is separate gamma control. | Bypass first, or load all three validated banks before enable. Not 4,096 uniformly indexed u32 samples. TODO runtime gamma adjustment. | **vendor code** `hal_isp_set_gm`; **measured** Q; **datasheet** 20.4.2.151-158, pp671-674. |
| `ISP_CS`: 16 `CS_W`, 64 `CS_G` | Weighting `+0x4900..+0x493c`, gain `+0x4800..+0x48fc`, plus control field in `+0xd8`. | Bypass; TODO field-level/control linkage. | **vendor code** `hal_isp_set_cs`; **datasheet** 20.4.2.49/167/168, pp622/677. |
| `ISP_CE`: 32 `CE_CURVE` | `+0x4e00..+0x4e7c`, level/control in `+0xd4` (and related `+0xd0`). Both register index and detailed table truncate the range; actual setter writes 32 words. | Bypass; TODO level/curve interpretation. | **vendor code** `hal_isp_set_ce/ce_lev`; **measured** Q; **datasheet** 20.4.2.47/48/174, pp621/681. |
| `ISP_HR`: `HR_TBL` | Setter writes 24 words `+0x4d00..+0x4d5c`. The checked cfg supplies only **23** comma/whitespace-separated values. | Bypass; TODO establish parser's missing-entry behavior; do not silently pad a future tuning file. | **vendor code** `hal_isp_set_hr` + cfg shape; **measured** Q 24 writes; **datasheet** 20.4.2.173, p680 (index also stops one word short). |
| `ISP_IE`: hue24, saturation-difference32, Y16 | `+0x4b00..+0x4b5c`, `+0x4a00..+0x4a7c`, `+0x4c00..+0x4c3c`. | Bypass; TODO units/interpolation. | **vendor code** `hal_isp_set_ie*`; **measured** Q; **datasheet** 20.4.2.170-172, pp678-680 (hue index stops one word short). |
| `ISP_YCC`: Y128, C64 | Luma `+0x2800..+0x29fc`, chroma `+0x2c00..+0x2cfc`; packed curve parameters, not generic byte ramps. | Bypass; TODO curve decoding. Cfg has a missing comma between two Y tokens; whitespace still separates 128 values, but future parser behavior must be explicit. | **vendor code** `hal_isp_set_ycc*` + cfg shape; **measured** Q; **datasheet** 20.4.2.165/166, p676. |
| `ISP_SP`: gain5, weight8 | `+0x800..+0x810`, `+0x820..+0x83c`. | Bypass; TODO gain-band sharpness adjustments. | **vendor code** `hal_isp_set_sp*`; **measured** Q; **datasheet** 20.4.2.144-150, pp669-671. |
| `ISP_SPLPF`: five `SP_DMP`, scalar `SP_LPF` | Selected damping in `+0xdc` with preserved fields; LPF -> `+0x410`. | Bypass; TODO selection/field masks. | **vendor code** `hal_isp_set_splpf`; **measured** H/Q; **datasheet** 20.4.2.50/135, pp623/665. |
| `ISP_FCS`: `FCS_PROP` | `+0xe0`, observed `0x03001901`. | Bypass initially. | **vendor code** `hal_isp_set_fcs`; **measured** H/Q; **datasheet** 20.4.2.51, pp622-623. |
| `ISP_BCS`: gain32 | `+0x4f00..+0x4f7c`. | Bypass; TODO automatic gain-linked modification. | **vendor code** `hal_isp_set_bcs`; **measured** Q; **datasheet** 20.4.2.169, p678. |
| `ISP_AE` (empty) | Algorithm defaults, sensor exposure/gain callbacks; ISP controls/window `+0x100/+0x110..+0x120`, DMA `+0x290/+0x294`; histogram optional. Not an empty hardware requirement when AE is enabled. | Off first. TODO algorithm policy/statistics payload. | **vendor code** V `fisp_gm_ae`, common setters; **datasheet** 20.4.2.53/56-60/111-112 and 20.6, pp624-625/628-630/648/687. |
| `ISP_AWB`: six-mode bounds/gains, ratios | Bounds/mode policy are software; raw R/B gains `+0x90`, green `+0x94`; window/threshold `+0x100/+0x140..+0x150`, DMA `+0x298/+0x29c`. Q2.10 fixed-WB setting is distinct from statistics. | Use fixed measured gains first. TODO six-mode policy and ratio scales. | **vendor code** V `fisp_gm_awb`, raw-gain setter; **measured** H; **datasheet** 20.4.2.31-34/53/61-65/113-114, pp615-616/624-625/630-631/648. |
| `ISP_AF` (empty) | Algorithm defaults; ISP `+0x104`, `+0x170..+0x1c8`, DMA `+0x2a0/+0x2a4`. No focus motor driver established for this board. | Off first; TODO only if useful. | **vendor code** V; **datasheet** 20.4.2.54/66-86/115-116, pp626/632-639/649. |

**measured** + **vendor code** caveat: Q initially writes RDN threshold
`+0x400=0x05040302`, although the checked cfg's first `RDN_TH` differs;
`0x05040302` occurs in its CTK array. CTK registers initially get
`0x02020101/0x03040421`. Later auto-adjustment changes RDN/CDN again.
This establishes destinations, **not** correctness of the vendor parser,
table selection, or equivalence of a cfg value and the final running value.
Those are TODO; do not perpetuate unexplained cross-section substitutions.

**datasheet** + **measured** caveat: H has nonzero values at ISP
`+0x64/+0x68`, reserved in this revision of the document. The actual
ISP210P/revision and table inconsistencies require read-modify-write masks
or explicit, independently verified definitions, not bulk writes across
reserved gaps.

## 3. Vendor initialization order observed in QEMU

This is the historical Stage 1 `d59fea7` trace, not a description of current
QEMU limitations. Current upstream verification and its useful
ISP/IRQ/statistics/exposure/capture-flow model are recorded in
[architecture section 5](stage-1-architecture.md#5-qemu-result-and-stage-0-decision).

**measured**, QEMU only: trace line numbers below refer to the corrected
8-bit-stub run identified in the architecture note. These are chronological
phase boundaries, not timing measurements. The complete private trace
contains reads and later repeated tuning updates; this summary deliberately
does not copy the cfg/LUT payloads.

| Trace lines | Ordered action | Classification |
| --- | --- | --- |
| 15-62 | Sensor software reset; 46 initialization writes followed by two timing writes. Initialization disables sensor automatic control (`0x13=0`), sets parallel mode and PLL/timing. | **measured** Q + **vendor code** V sensor init. |
| 67-81 | ISP reset `+0x08=0x1f000000`; explicit-window capture style `+0x0c=0`; reset CC identity, then RGB->YCbCr matrix. | **measured** Q; **vendor code** `hal_isp_init`. |
| 82-118 | Initialize 32-word CE table; CE control; mask interrupts; clear ISP function word. | **measured** Q. |
| 119-132 | Sensor interface, blanking, source size and active crop; initially zero target/crop; YCbCr422 format; set DMA properties/statistics ping-pong. | **measured** Q. Q RMW sees zero instead of reset DMA burst defaults. |
| 133-142 | Program AE0, AWB0, AF0, AE1, AWB1, AF1, motion, histogram buffer bases, then interrupt mask changes. | **measured** Q; sizes/ownership in architecture note. |
| 144-150 | Set final 1280x720 target/crop, black offsets and precision. | **measured** Q. |
| 151-1174 | Four 256-word raw-mapping banks. | **measured** Q. RMC is later left disabled; programming does not imply enable. |
| 1176-1200 | DPC, raw NR, CTK, crop-adjusted shading center/coefficients, color NR, then fixed CC matrix. | **measured** Q. |
| 1201-5424 | Three 1,408-word RGB gamma banks. | **measured** Q. Blue `+0x5000..+0x65fc` lies outside the requested 20 KiB window but is still in the unimplemented peripheral log. |
| 5426-5878 | CS, CE, hue, IE, YCC, sharpness, sharpness LPF, FCS, BCS parameters/tables, in that order. | **measured** Q. |
| 5880 onwards | Write cfg function mask `0x00703a39`; set statistics controls/windows and algorithm gains; runtime user/gain preferences then rewrite several blocks and all gamma banks. | **measured** Q + **vendor code** V `dev_start`. |
| 10640-10644 | Enable gamma, disable raw mapping, then set ISP CAPTURE_EN bit31. | **measured** Q; **vendor code** `dev_start+0x68c..+0x6a0`. The observed standalone bit writes are RMW artifacts, not valid replacement masks. |
| 10646 onwards | Arm/enable AE, histogram, AWB and AF statistics; repeated user preferences/gain-band adjustments. | **measured** Q. No hardware statistics arrive. |
| 10914-10916 | Later sensor adjustments: `0x5d=0`, `0x63=4`, `0x96=0x41`. | **measured** Q. Temporary `0x04=0xc8` is not final stock `0x08` orientation. |

**vendor code** (V): glue order in `fcap200_isp:init_module` is optional
`Capture_Port_Config` -> populate input descriptor -> `fcap_input_register`
-> `Isp_Drv_Start` once. The capture-port helper is empty in this build.
Q's unimplemented-device trace does not show the modeled capture device's
complete register programming, so it cannot establish every cap/ISP
cross-device write interleaving.

### QEMU final-write comparison with real state

**measured**: Q values below are **last attempted writes**, not readback
state. Real columns come from both day/night `isp_regs_1.txt`.

| Register/group | Q last write | Real day / night | Interpretation |
| --- | --- | --- | --- |
| `+0x00` | `0x00010000` | `0x80773b79` / same | Zero-read RMW loses capture/enables. Never replay Q's final mask. |
| `+0x08` | `0x1f000000` | `0x0f000010` / same | Real reset self-clears; revision is read-only. |
| `+0x14` | `0x0e21` | same / same | Interface agrees. |
| `+0x20/+0x24/+0x28` | `0x03200500 / 0x00280000 / 0x02d00500` | same / same | Source/crop agrees. |
| `+0x2c` | `0x000800a0` | same / same | Blanking agrees. |
| `+0x30/+0x34/+0x38` | `0x02d00500 / 0 / 0x02d00500` | same / same | Target/crop agrees. |
| `+0x3c` | `5` | same / same | Destination type agrees; byte order still needs a frame test. |
| `+0x50/+0x58` | `0x00020000 / 0x03030303` | same / same | Manual black level agrees. |
| `+0x60/+0x6c/+0x70`, directional shading | `0x015402c7 / 6 / 0xf231`, checked coefficients | same / same | Cropped center and scalar shading facts agree. |
| `+0x80` | `0` | `1` / `1` | Reset/control-bit preservation lost in Q. |
| `+0x84` | `0x30ff0000` | same / `0x30090003` | Runtime/gain-dependent DPC. |
| `+0x90/+0x94` | `0 / 0` | `0x07d404a4 / 0x04000400` in both | Q algorithm input/default state is not a source of valid WB. |
| `+0xa0..+0xcc` | fixed CC and conversion matrices above | same / same | Scalar color transforms agree. |
| `+0xdc/+0xe0` | `0x000a0000 / 0x03001901` | same / same | Sharpness damping/FCS agree. |
| `+0x200` | `0x00400000` | `0x004000f5` / same | Missing reset burst fields in Q. |
| `+0x220..+0x244` | never written | all zero / same | No ISP frame destinations used. |
| `+0x290..+0x2ac` | eight allocated word-address bases | all eight agree | Deterministic stock memory layout in these runs; not addresses for a new driver. |
| `+0x400/+0x408` | `0 / 0` | `0 / 0`; night `0x03030201 / 0x03020100` | Gain/day-night adjustment, not a universal fixed cfg mapping. |

**measured**, Q: no busy-bit patch was necessary to reach these writes.
Unimplemented reads return zero and let reset/poll paths proceed without
real ISP behavior. Console stopped progressing at VCD startup until the
bounded run was terminated. There is no emulated ISP DMA, image or working
3A result. Architecture/Stage 0 records exactly this limited success.

## 4. Ordered first-frame implementation checklist

**guess** throughout this checklist: proposed future RAM-boot experiment,
not executed in Stage 1. It is separated from the measured vendor sequence
because statistics-off and LUT-bypass intentionally simplify that sequence.

1. **Prepare resources without streaming.** Resolve sensor/ISP/capture
   endpoints; allocate capture vb2 buffers/lists; establish power and clocks.
   Own PMU changes through clock/power/pinctrl helpers, preserving unrelated
   fields. Clear ISP power-off `PMU +0x0c[12]`, enable ISP HCLK
   `+0x38[21]`; enable capture clocks under capture ownership. Do not inherit
   the vendor's unrelated BME clock/power work.
   **Stage 2 correction from OpenIPC/linux#567:** if capture selects the
   sensor pixel clock, establish that running clock before *any* capture
   register access, including reads/reset: without it, the bus stalls
   permanently. Reconcile this hardware prerequisite with sink-before-
   upstream frame/DMA ordering; they are not the same operation.
2. **Clock and configure sensor.** Stage 2 established independent 24 MHz
   XCLK on the sensor board; neither SoC CMOS `+0x70` nor ISP/VCAP `+0x7c`
   supplies it. Use clock references and software standby, not the SoC gate.
   Use the sensor's verified software-reset
   and timing order, with delays and I2C error handling; ID is an 8-bit-index
   read. Set fixed exposure/gain, sensor auto controls off and stock
   orientation. Do not toggle unknown reset/PWDN pins.
3. **Reset ISP, mask all interrupts.** Preserve/document delay/revision
   semantics; bound every reset/poll. Keep capture bit31 clear. Clear
   image DTO/DFS and all statistics enables before leaving any base unused.
   Use CPU MMIO initialization, no command-buffer DMA.
4. **Initialize essential datapath state.** Sensor-interface tuple, geometry,
   crop, blanking, black offsets/precision, fixed WB/unity green/post-gains,
   CC identity or measured fixed CC, and conversion matrix. Set YCbCr422
   destination format. Keep optional processing bypassed.
5. **Arm capture.** Negotiate 1280x720; verify the ISP route's two-pixel
   line-margin requirement instead of blindly removing the direct-sensor
   width-minus-two workaround. Program both
   needed source-window selectors to local-video **2**, maintaining the
   desired range and video-port selector; apply the same selection in
   per-frame list writes. Use stock `SRCIF=0x00080000`, cap0 PCLK selection 0
   and non-inverted CAPCLK. Initialize output DMA packed422/burst/pitch from
   the capture driver, not the stock planar path. Only access capture with
   a running input clock. OpenIPC/linux#567 requires two pixels beyond
   the active window on the direct-sensor route; measure whether the same
   margin is needed for 1280-wide ISP input. Keep frame destinations
   owned by capture and all lists valid before enabling input.
6. **Stream in a controlled order.** Latch capture state and enable its
   reception before ISP CAPTURE_EN/sensor release. ISP enable's rising edge
   launches calculation (D, 20.4.2.1); do not fire a zero command pointer or
   copy old BurnIn command-trigger constants. With statistics off use only
   required diagnostic interrupts, not stock's statistics masks.
7. **Validate exact outcome.** Advancing ISP `+0x3d8`, correct size reports
   `+0x3d0/+0x3d4`, successful capture descriptors and no overflow/AHB/null
   errors; completed packed frame size 1,843,200 bytes; visible correct
   geometry, Bayer phase/chroma interpretation. Then test repeated stream
   start/stop and return buffers on errors.
8. **Improve only after a frame.** Enable a validated gamma LUT, fixed
   shading/DPC/NR one block at a time if needed. Enable statistics only after
   allocating DMA buffers with the sizes/word-address encoding recorded in
   the architecture note. In-kernel AE/AWB and a tuning loader remain Stage 5.

**guess**: if ISP size/counter succeeds but capture receives nothing after
local-bus/source/sync checks, stop and present the evidence to the owner.
The assessed ISP image-DMA fallback is available as a separate diagnostic
decision, not a silent architecture switch or an excuse to add a second
production frame queue in this stage.
