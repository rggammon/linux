# TRENDnet TV-IP862IC: board facts

The single home for current board facts. This ledger feeds the board device-tree
PR (OpenIPC/linux) and device-profile PR (OpenIPC/builder). The filename is kept
for existing links. Stage reports contain dated experiments and list the ledger
entries they added or changed; they are not competing current-fact inventories.

Add each new fact in the same commit as the work that found it, with status,
evidence and target PR. Correct the current entry and append to **Corrections**;
do not silently replace earlier conclusions.

**Status:** `verified` = tested on the camera; `observed` = read from a dump,
log, document or photo; `inferred` = reasoned rather than directly tested;
`unknown`. Qualifiers distinguish tested operation from observed part markings.
**PR:** `dts` = OpenIPC/linux board DTS; `builder` = OpenIPC/builder profile;
`-` = background only, not a claim that a PR exists or may be opened.

GPIO numbers are GPIO0 (`0x99400000`) pins unless stated.

## Evidence

- [Stage 0](stage-0-build-boot-test.md): original RAM-boot/network/ID/MCP200 baseline.
- [Stage 1 architecture](stage-1-architecture.md) and
  [register map](stage-1-isp-register-map.md): stock image-path evidence.
- [Stage 2](stage-2-sensor.md): sensor, clock, GPIO and board-DTB experiments.
  Private `~/camlogs/bbt-20261223-140109/` records the GPIO22/Reset test;
  `145204` the unbound clock-source discriminator; `151700` the 24 MHz mode;
  `153159` the final board-DTB smoke and stock recovery. These suffixes share
  the `bbt-20261223-` prefix. Raw logs are not committed.
- [Stage 4](stage-4-divinus.md): private
  `stage4-qualify-20261224-134725/bbt-20261224-134726`, sustained RTSP,
  reconnect/restart, RAM/CMA and stock recovery. Owner live-delay/contrast
  feedback is separate from the automated qualification.
- [FCC internal photos, exhibit 2117917](https://fccid.io/XU8TVIP662-862/Internal-Photos/Internal-Photos-pdf-2117917),
  **EUT PHOTOS - FCC**, FCC ID **XU8TVIP662-862**, report **130925E07**.
  Page numbers below are PDF pages (printed page = PDF page + 2).
  The reference is `/mnt/ryan/trendnet-camera/docs/fcc.pdf` on geoduck-tools.
  Do not commit the PDF or photos.

## Chips and boards

| Item | Fact | Status | Evidence | PR |
| --- | --- | --- | --- | --- |
| SoC | GM8126 family, FA626TE core. Full PMU `+0x00` reads `0x81262210`; family ID `0x812622` is named GM8128 by ipctool. FCC sample marked GM8126SF-QC | observed | OpenIPC boot; [stock PMU](ramboot-2026-12-20/pmu-sdc-stock.txt); FCC p8 | dts |
| RAM | 128 MiB DDR2; FCC sample has Nanya NT5TU64M16GG-AC | verified size; observed sample part | OpenIPC memory map/boot; FCC p8 | dts |
| Reserved memory | Last 36 KiB: ramoops at `0x07ff7000`, size `0x8000`; boot counter at `0x07fff000`, size `0x1000` | observed bootloader contract; verified kernel reservation | OpenIPC U-Boot; reference/board DTS; Stage 2 boot | dts |
| Flash | 16 MiB Macronix SPI NOR, inventory MX25L12845E; chip select GPIO14. FCC sample has an 8-pin SOIC on PT2022M | verified boot/size/CS; observed part/package | OpenIPC/stock boots and reference inventory; FCC p8 | dts |
| Sensor | OV9710 at i2c0 `0x30`, ID `0x97 0x11`. Stock uses 1280x800 10-bit BG Bayer; subdev reports SBGGR10_1X10 | verified ID/API; observed stock format | Stage 0/2; [stock ISP dumps](isp210-2026-12-18/) | dts |
| Ethernet | FTMAC110, internal PHY; ping and TFTP work with board DTB | verified | Stage 2 `151700`/`153159` | dts |
| H.264 | MCP200 imports capture DMABUFs for native 1280x720 Baseline H.264. Stage 3/4 playback, reconnects and endurance passed with fixed exposure. Stage 5a SPS derives full range/BT.601/sRGB/BT.709 primaries from the raw queue; ffprobe confirms them and raw/decoded Y MAE is 2.193 (38.98 dB). With AE statistics, active/stopped CMA is 8,300/24,076 KiB; 20 divinus restarts and failed-stop restart pass. Exposure discriminator still records scene light, not an encoder exposure fault | verified DMA/playback/colour metadata/raw comparison and restart/memory qualification; WB/denoise tuning pending | Stage 3/4 notes; [Stage 5a](stage-5a-exposure.md), private `stage5a-live-20261227-first` | dts, builder |
| SD | Card/partition enumerate and mount; BBT checks the boot flag and unmounts before reboot. No Stage 2 write/integrity/throughput claim | verified enumeration/mount/unmount | Stage 2 `153159`; `bbt.py` recovery checks | dts |
| Wi-Fi | RT5370 USB (`148f:5370`) on base board; works on stock, not tested under OpenIPC | verified on stock only | Stock scan; FCC p2 | builder |
| PT2022M | Main board: SoC, RAM, flash, console header JP1 labelled V/T/R/G. Console TX/RX/GND are in use; no power lead | observed board/labels; verified console | FCC p8; Stage 0/2 | - |
| PT2022D | Daughterboard: microSD, WPS/Reset switches, LED between them, microphone | observed | FCC p7 | - |
| PT2022S | Sensor board: OV9710, X1, IR LEDs, IR-cut connector and black tube, possibly the light sensor | observed components; inferred tube identity | FCC p4-5 | - |
| PT2022W | Base board: Ethernet, power, audio jack, Wi-Fi, PTZ controller and motor driver | observed | FCC p2 | - |

## Wiring

| Function | Wiring / current conclusion | Status | Evidence | PR |
| --- | --- | --- | --- | --- |
| Reset button | GPIO27, active low; SW2, flat/recessed. KEY_RESTART (`408`) press and release observed | verified physical press/release | Stage 2 `140109`; FCC p7 | dts |
| WPS button | GPIO28, active low; SW1, tall plunger. Input reads held low and reports KEY_WPS_BUTTON (`529`) asserted; no physical press/release was verified. Owner reports an unusable switch and deferred disassembly; mechanical cause is not confirmed | verified asserted input; unknown physical operation/cause | Stage 2 `140109`; owner report; FCC p7 | dts |
| WPS LED | GPIO22, active low, rear WPS indicator. Linux names: `led-wps`, `LED_FUNCTION_WPS`, `tv-ip862ic:wps`, GPIO line `wps-led` | verified identification/polarity; DTS names corrected | GPIO22-only blink and owner identification described below; Stage 2 | dts |
| Digital input | GPIO29, active low; line name only, no contact test performed | inferred wiring/polarity | Stock firmware; Stage 2 DTS | dts |
| IR-cut | GPIO20 direction: **1 = night (filter out), 0 = day (filter in)**, level kept after the move. GPIO6 drive enable, on for 1.9-2.0 s, starting 0.1-0.2 s after GPIO20. **GPIO6 must never remain asserted**; a GPIO keeps its level when the process holding it is killed. Neither is driven by the kernel | verified stock behaviour; OpenIPC actuation untested | Stock register poll with owner listening, 2026-12-29, [stage-5b-ircut.md](stage-5b-ircut.md) | builder |
| Inherited IR-cut position | Stock moves the filter out in darkness; it remains out across RAM boot into OpenIPC. The owner observes stock night mode in this room even during daytime, with pale/purple OpenIPC colour and extra infrared brightness, including Stage 5a Step 1 images. Record the inherited position in every AE test; ask the owner to select stock day mode before stock image comparisons. Do not actuate GPIOs here. IR-cut qualification precedes AWB | owner-observed position/persistence/colour effect; no OpenIPC actuation or optical measurement | Owner report 2026-12-27; [Stage 5a](stage-5a-exposure.md) | builder, later |
| **GPIO19** | Active-low peripheral control, target unknown (reset/HOLD not established). **Driving low hard-hangs the board.** Reserve it and preserve its mux; it remained input-high | verified hang and Stage 2 input-high; unknown target | [Boot-loop debugging](openipc-uboot-coexist/README.md); Stage 2 | dts (reserved) |
| Pin mux | Board DTS writes PMU `+0x60` value `0x00015000` with **mask `0x0003fe00`**, configuring GPIO22/27/28/29 only. Preserve GPIO19 `[2:0]`, GPIO20 `[5:3]`, and GPIO6 at PMU `+0x50[11:10]`. Do not copy the wider stock `0x0003fe3f` mask or a whole-word write | verified fields/readback; LED/Reset operation verified, WPS physical operation unverified | GM8126 PMU fields; Stage 2; board DTS | dts |
| Sensor clock | Independent sensor-board X1, modelled as 24 MHz; **not** SoC CMOS output. Independence tested; frequency corroborated by PLL/frame timing, not directly scoped | verified independence; inferred/corroborated frequency | Clock-off test below; FCC p4; GPL OV9712 reference; owner stock frame counts | dts |
| Sensor pad mux | Stock uses option **1** (CAP0/CAP1): PMU `+0x54=0x55555500`, `+0x58[23:16]=0x55`. M1 option 1 -> 2 -> 1 gives **30.075 / 29.961 / 29.991 fps** with matching ISP size reports. Both reach the ISP; this does not prove CAP0_CLK exists with option 2. Keep option 1 as the capture baseline, including FIELD. Stock cap0 clock selector `+0x28[21:20]=0` needs CAP0_CLK | observed stock; verified ISP counter/size for both; capture clock comparison untested | [Stock PMU](ramboot-2026-12-20/pmu-sdc-stock.txt); GM8126 rev 0.4 4.4.2.7/15/16, PDF pp114,129-134; Stage 3 private `bbt-20261223-170558` | dts |
| Sensor reset / power-down | No wiring identified; stock initialization uses software reset. No reset/PWDN GPIO is invented | unknown wiring; observed software reset | Stock run trace; Stage 2; FCC photos | dts (left out) |
| SD card detect | Sense differs between GM8126 boards; this DTS polls with `broken-cd` instead of assuming polarity | observed differences; verified polling/enumeration here | OpenIPC/ipctool#321; Stage 2 | dts |
| Light sensor | SAR ADC (`ftsar_adc010` on stock), sampled about every 0.5 s; channel, scale, direction and thresholds not established | observed stock interface; unknown calibration | Stock firmware | builder |
| IR LEDs | On sensor board. On and off together with GPIO20, with no other GPIO0-2 change, so GPIO20 most likely enables them too | observed correlation; inferred wiring | FCC p4-5; stock register poll with owner watching, 2026-12-29 | builder |
| PTZ controller | i2c0 `0x13` on PT2022W; stock command register `0x00`; both steppers driven through ULN2803A; pan and tilt limit connectors. No kernel node/binding or motor test added | observed address/stock interface and board components | I2C scan/stock firmware; FCC p2 | builder, later |
| Base LEDs | Two LEDs beside PTZ controller; association with its register `0x3b` bits 0/2 remains inferred, not confused with GPIO22 | observed LEDs; inferred register assignment | Stock firmware; FCC p2 | builder, later |
| Audio | Internal SoC ADDA300 route, microphone on PT2022D, jack on base. Stock PMU `+0x6c[26]=0`, `+0x9c[23:22]=3`, `+0x98[18]=1` support internal/single-ended DTS defaults. OpenIPC record/playback not tested | verified stock microphone; observed routing audit; unknown OpenIPC live result | Stock check; [stock PMU](ramboot-2026-12-20/pmu-sdc-stock.txt); FCC p1-2, p7-8 | dts |

### GPIO22 identification

During the `140109` RAM boot, the private test toggled **only GPIO22** through
gpio-leds at about one-second intervals. Logical brightness 1 cleared GPIO
DATA_OUT bit 22, and brightness 0 set it, confirming active-low polarity.
The owner watched the camera and identified the blinking **rear WPS indicator**.
No PTZ-controller/I2C LED command was issued. The old Linux `status` names did
not identify the physical lamp; all four DTS naming fields now say WPS.

### Oscillator discriminator

In the unbound `145204` RAM test, PMU `+0x3c` changed
`0xfbff00de -> 0xffff00de` (bit 26 set) and `+0x6c` changed
`0x0076c417 -> 0x0074c417` (bit 17 clear). Both were read back.
Eight ID reads one second apart returned `0x97 0x11`; gain `0x00` was
changed `00 -> 01`, read as `01`, then restored/read as `00`.
The original clock bits and a post-restore ID were checked; stock recovered.
PMU `+0x58[1:0]` was already zero: the SoC output pad was not selected.

X1 is visible behind the sensor. The stock PLL ratio is 7/4: 24 MHz gives
42 MHz and 30.0146 fps at HTS 1690 / VTS 828, agreeing with the owner's
298-301 frames per `sleep 10`. SoC 540 MHz / 22 would give 30.6967 fps.
The full experiment, source cross-check and private-log references remain
dated evidence in [Stage 2](stage-2-sensor.md#clock-source-correction).

## SoC resources and stock image path

These are background addresses/observations, not permission for raw probing.

| Item | Fact | Status | Evidence | PR |
| --- | --- | --- | --- | --- |
| ISP210 | `0x92300000` | observed | GM8126 datasheet Ch. 20; Stage 1 | - |
| Capture | cap0 `0x90b00000`, cap1 `0x90c00000` | observed | Datasheet Ch. 19; stock dumps | dts (inherited cap0) |
| Scaler | `0x92400000` | observed | Datasheet Ch. 22; Stage 1 | - |
| MCP200 | `0x94000000` | observed address; verified probe | SoC DTS; Stage 2 | dts |
| BME | `0x92d00000`; **do not read raw** | observed address; unsafe to probe | Datasheet/Stage 1; PLAN safety rule | - |
| GPIO0 / PMU | `0x99400000` / `0x99000000` | verified readback | Stage 2 | dts (inherited controllers) |
| Watchdog | IRQ16, rising-edge description. `/dev/watchdog` with a 25-second timeout resets and autoboots back to stock unattended; serial shell, ping and HTTP 200 confirmed. No ISP/capture modules installed or test script run | observed IRQ; verified reset/recovery | SoC DTS; OpenIPC/linux#837; Stage 3 private `~/camlogs/bbt-20261223-164449/` | dts (inherited), builder |
| Stock image path | 1280x800 BG raw into ISP, centered (0,40) 1280x720 crop -> cap0 local-video source 2 -> DRAM. Source 2 completes full-size frames, source 1 times out, and repeated hot pixels across boots establish live sensor content. Owner confirms stock BGGR/UYVY gives correct red/blue and orientation | verified live link and first-picture format | Stage 3 private `172618`/`173507`/`185322`; coordinator correlation and owner image confirmation | dts (ISP/capture link), builder |
| Fixed ISP input | 1280x800 input and (0,40)/1280x720 crop, fixed WB/matrices, own gamma. Size reports `+0x3d0=0x02cf04ff` (last pixel/line), `+0x3d4=0x02d00500`. Stage 3 used function `0x80000000` then `0x80000020` without ISP DMA; Stage 5a programs `0x80010020` with guarded statistics DMA only | verified counter/size/gamma/AE statistics; image/command DMA unused | Stage 3 `170558`/`185322`/`190657`; [Stage 5a](stage-5a-exposure.md) | dts (ISP link), builder |
| AE statistics footprint | Fixed 8x8 geometry writes 772 bytes: little-endian u32 frame header plus 64 row-major 12-byte records; bytes 0..2 hold 24-bit little-endian Y sums. Full AE 12,292-byte and AWB 98,308-byte guarded allocations remain required before shared enable. Header matches ISP counter in all 21 accepted pairs; remaining record fields and AWB processing unqualified | verified AE extent, Y sums and frame header; unused fields unknown | [Stage 5a](stage-5a-exposure.md); private `stage5a-measure-20261226-third`/`fifth` | dts (ISP driver), builder |
| AE taps/window origin | AE source 0 measures before gamma, source 1 after gamma; 8x8 windows of 158x88 at (8,8) are relative to the 1280x720 active crop. Three exposure levels give maximum usable-window error 0.920 Y before gamma (inverse-RGB comparison), 0.470 Y after gamma; a 40-line sensor-origin shift is markedly worse | verified camera comparison; fixed gain/WB/gamma only | [Stage 5a](stage-5a-exposure.md); private `stage5a-measure-20261226-fifth` | dts (ISP driver), builder |
| AE frame association/lifecycle | All 21 measurement pairs have statistics IRQ 4.663..4.674 ms before capture completion. Exposure 80 -> 821 appears in statistics/raw data on the same completion after two low completions. Copy before clearing only that bank's AE ready bits; stop IRQs/work and drain before freeing DMA. Numerical capture sequence is not ISP counter. Extended restart/endurance qualification is recorded below | verified timing, exposure step and guarded cleanup | [Stage 5a](stage-5a-exposure.md); private `stage5a-measure-20261226-fifth` and qualification runs | dts (ISP driver), builder |
| Automatic exposure | Source 0, initial target 70, exposure first then sensor gain then RGB digital gain, native about 30 fps. Auto exposure/gain default on; standard manual switching holds active values and later writes work. Owner lights/flashlight/lens-cover tests settle in about 2 s without pumping; stock Always Day snapshot comparison is similar/usable. Exposure 824/gain 31/digital 1024 held 720 s. Live test reached gain index 63 and digital 2048 | verified bounded live/stability/default/manual qualification; no AWB/denoise/night/IR-cut actuation | [Stage 5a](stage-5a-exposure.md); private `stage5a-live-20261227-first`/`default-20261227-first` | dts (ISP driver), builder |
| Digital-gain feedback | RGB gain `+0x98/+0x9c` is visible in source-0 pre-gamma statistics. At exposure 100/gain 9, digital 1 -> 1.5 -> 1 gives mean Y 3.633 -> 5.797 -> 3.691. Near-black response is not an exact gain calibration | verified metric response and restoration; no WB gain change | [Stage 5a](stage-5a-exposure.md); private `bbt-20261227-163016` | dts (ISP driver), builder |
| AE streaming resources | 53,988 decoded frames/30 min, 20 gap-free divinus restarts and injected failed-stop restart; active/stopped CMA 8,300/24,076 KiB, unloaded 24,316 KiB. Quiet six-minute run is gap-free at 30.01352..30.01357 fps, RSS 1,636 KiB, VmData 8,928 KiB, CPU 10.06% total/6.98% divinus. Diagnostic-heavy run had 19 capture gaps and a 264-KiB heap watermark that plateaued; no continuing growth | verified streaming/resource/restart/watchdog scope; diagnostic caveats explicit | [Stage 5a](stage-5a-exposure.md); private live/quiet qualification runs | dts, builder |
| Capture DMA / revised M2 | Source 2, separate sync, CAP0_CLK and zero offset deliver 1280x720 live data, 1,843,200 bytes/frame. Initial near-black frames had 275-299 nonzero-luma pixels and 42-55 recurrent coordinates per pair, including across boots. DT pattern replacement is unverified and its control removed. Source 1 completes no frame in 5 s. Initial two gaps came from holding a buffer for a synchronous frame write | verified source-control/live link; corrected initial bar-blocker conclusion | Stage 3 private `172618`/`173507`/`183945`/`190657`; coordinator correlation | dts (capture link), builder |
| Light/exposure response | Pattern-off mean luma rises 2.526800 -> 17.033668 with gain 9 -> 63 at exposure 821; fourfold VTS/exposure gives 50.171669, flashlight at gain 63/exposure 821 gives 241.932075. Revised M2 passes. Pattern-off own-gamma M3 subsequently qualifies first-picture colour/orientation and sustained cadence | verified light/gain/exposure response | Stage 3 private `bbt-20261223-183945`; owner-confirmed scene/flashlight | dts, builder |
| First-picture qualification | Stock BGGR10 + live-link UYVY gives owner-confirmed correct red/blue, upright/unmirrored recognizable picture with own sRGB gamma. At gain 32/exposure 821/VBLANK 28: 300 contiguous frames (sequence 3..302) at 30.011568 fps, plus 20 successful start/stop cycles. No two-pixel reduction is needed for full-width live image completion | verified image/API/cadence/restarts; fixed tuning not production quality | Stage 3 private `bbt-20261223-185322`/`190657`; owner image confirmation | dts, builder |
| Native RTSP qualification | divinus uses UYVY capture DMABUFs without CPU raw mapping/copy, capture-based RTP timestamps, one 1280x720 H.264 stream at 30.012099..30.014048 fps, zero capture gaps over 1,854 s. Two clients and ten reconnects/restarts pass. Steady total/divinus CPU 9.90/7.57%, free RAM 89,420..89,516 KiB, RSS 1,596..1,600 KiB (one-page variation), fixed VmData/CMA. Owner confirms smooth video and live delay under 0.5 s; colour muted in low light and no automatic light adaptation, consistent with manual controls. Range/contrast attribution unqualified | verified automated streaming/cadence/resource budget and owner playback/latency feedback; fixed exposure/WB only | [Stage 4](stage-4-divinus.md), private `stage4-qualify-20261224-134725` and `stage4-first-20261224-150347`; divinus `446710e`; kernel `7.3.9-gd5bcd646ef30` | dts, builder |
| Exposure discriminator | In one steady-light boot, brightness rises with gain 9/32/63 before MCP200 load, with it idle, and while encoding. Gain readback `09/30/7f`; exposure `0335`, auto-control `00`, VTS `033c` unchanged across phases. No near-white transition on probe/encode; record scene light under coordinator rule. Owner reports no direct lamp/flashlight during old runs; exact earlier illumination not reconstructed | verified one-boot response/registers; historical cause attributed by bounded discriminator, not reconstructed | Stage 3 private `bbt-20261223-203008`; coordinator criterion and owner lighting report | dts, builder |
| Night-only byte | Sensor `0x7e` is `0x0b` in stock night, zero in day/Stage 2; unused by driver, function unconfirmed | observed values; unknown meaning | Stage 2 full readback; owner accepted fixed-day-mode completion | - |

## Needed before the PRs

**Board DTS (linux):**
- [x] Sensor clock source resolved; independent 24 MHz described, SoC output dropped.
- [x] GPIO22 named WPS in function, label, node and GPIO line name.
- [x] Reason given for each reference-board node dropped or changed (below).
- [ ] Complete peripheral qualification with the board DTB:
  - [x] SD enumeration, mount/boot-flag check and unmount; no write/integrity claim.
  - [x] Ethernet ping and TFTP.
  - [x] H.264/MCP200 probe and `/dev/video0`.
  - [x] H.264 encode/DMABUF playback and CMA measured; exposure discriminator records scene light, no MCP200-dependent change.
  - [x] Audio internal-route/single-ended settings audited against stock.
  - [ ] OpenIPC live audio record/playback.

**Builder profile:**
- [ ] IR LED control.
- [ ] Light sensor channel, direction and day/night thresholds.
- [ ] IR-cut pulse tested under OpenIPC.
- [ ] Wi-Fi with RT5370 tested under OpenIPC.
- [ ] Production flash layout (this unit has a dual-boot layout others will not).

### Reference-board DTS changes

- Board model/compatible and sound-card name identify TV-IP862IC.
- Absent OV7725 at `0x21` is replaced by OV9710 at `0x30`; unknown reset/PWDN
  GPIOs are omitted instead of copying the reference reset GPIO.
- The fixed 24 MHz clock now represents evidenced X1. No SoC CMOS clock or
  output pad is claimed.
- Cap0 remained disabled through M1; Stage 3 enables its ISP source link
  with a per-start live-input clock guard. Its direct-YUV pin state is removed
  to avoid overwriting the separate Bayer input state.
- WPS LED, Reset/WPS keys, signal line names, safe GPIO mux and GPIO19
  reservation describe this board, with no IR-cut actuator or PTZ node.
- UART, Ethernet, SPI NOR, SD polling, H.264, internal audio, 128 MiB memory and
  the last 36 KiB ramoops/boot-counter reservation are retained.

## Next time the case is open

- WPS: inspect whether the case holds SW1's plunger down; GPIO28 input should
  read 1 when released. Mechanical cause remains unconfirmed.
- Console leads: check the joints.
- Sensor-board close-ups: X1 marking, reset/PWDN wiring, IR LED switching.
- Trace sensor PCLK/sync/data into the CAP0/CAP1 pad banks; option 1 is the stock baseline, but the internal ISP tap and bit alignment are not yet measured.
- Confirm sensor/lens/IR-filter identification and visible filter state without actuating GPIOs; do not assume the unresolved M4 brightness change is caused by the filter.
- If suitable test equipment is available, identify accessible sensor PCLK/H/V test points and their polarity/timing; no speculative GPIO drive or probing BME.
- Continuity from GPIO19 and flash HOLD#/RESET#; do not test by driving low.
- Pan strain: inspect cable routing through the pan axis; no PTZ move is authorized.

## Corrections

| Date | Was | Now | Evidence / target PR |
| --- | --- | --- | --- | --- |
| 2026-12-22 | PTZ address `0x26` | 7-bit `0x13`; `0x26` is the 8-bit form | Stock interface / builder later |
| 2026-12-23 | GPIO22 called a status LED | Rear WPS indicator, identified by GPIO22-only blink and owner observation | Stage 2 `140109` / dts |
| 2026-12-23 | DTS `led-status`, `LED_FUNCTION_STATUS`, `tv-ip862ic:status`, `status-led` | `led-wps`, `LED_FUNCTION_WPS`, `tv-ip862ic:wps`, `wps-led` | This consolidation / dts |
| 2026-12-23 | Sensor source open, or assumed SoC CMOS 24.545 MHz | Independent source verified with CMOS gated; 24 MHz corroborated by X1/timing | Stage 2 `145204` / dts |
| 2026-12-23 | WPS press seen, release missing; described as jammed | Only initial held-low/asserted input seen; physical press/release and mechanical cause not verified | Stage 2 `140109`, owner deferral / dts |
| 2026-12-23 | Whole PMU `+0x60=0x15000` described as board mux setup | Mask `0x3fe00`, value `0x15000`; preserve GPIO19 and IR-cut muxes | Datasheet + Stage 2 readback / dts |
| 2026-12-23 | GPIO19 called a reset, probably of the flash | Low-induced hang verified; target and reset-versus-HOLD function unconfirmed. Keep reserved/input-high; do not identify the target by driving it | Boot-loop evidence and Stage 2 / dts |
| 2026-12-23 | PMU chip-ID abbreviation `0x812622` | Full observed register `0x81262210`; `0x812622` is the family field | Stock PMU / dts |
| 2026-12-23 | Mixed photo/boot/API facts labelled verified without scope; peripheral checklist combined | Separate tested operations from observed part labels/API metadata and untested encoding/audio. GPIO29 polarity remains inferred; light/IR controls remain unknown | Stage 0/1/2 evidence / dts and builder |
| 2026-12-23 | Stage 2 selected Bayer mux 2 at PMU `+0x54/+0x58`, leaving FIELD outside its mask | Restore stock CAP0/CAP1 mux 1, including FIELD: `+0x54` mask/value `0xffffff00/0x55555500`, `+0x58` mask/value `0x00ff0000/0x00550000`. Do not infer capture clock availability from sensor I2C | Stock PMU snapshot; datasheet pad/clock fields; Stage 3 comparison pending / dts |
| 2026-12-23 | Initial M2 called the near-black frames unproven image handoff and treated missing DT bars as a link blocker | Repeated nonzero/hot-pixel positions across boots, source-2 completion and source-1 timeout confirm live sensor -> ISP -> cap0 -> DRAM. Brightness may reflect the dark scene/day exposure and bypassed gamma. Revised M2 tests light and gain, not unverified DT patterns | Coordinator pixel correlation and continuation decision; Stage 3 / dts, builder |
| 2026-12-23 | Two sequence gaps per 30-frame sample were a possible persistent cadence defect | Holding a dequeued buffer for a synchronous frame-5 file write caused the observed losses; last-frame/no-file runs give contiguous 300 frames at 30.011568 fps, and 20 restart cycles pass. No speculative queue-chain fix applied | Stage 3 `183945`/`190657` / dts, builder |
| 2026-12-23 | M4 overexposure left unattributed as a possible pipeline/encoder issue | Same-boot capture-only / MCP200-idle / encoding comparison preserves gain response and all six sensor-register values. Record scene light per coordinator rule; no specific old light source or physical fault inferred | Stage 3 `203008` / dts, builder |
| 2026-12-27 | Stage 4 H.264 range/matrix metadata unknown | SPS now signals the negotiated queue range/matrix/transfer; full-range BT.601/sRGB camera stream and raw/decoded comparison verified. No pixel/bitstream workaround | Stage 5a, separate kernel `564a7d57d` / dts, builder |
| 2026-12-27 | IR-cut position not recorded in image-quality tests; AWB could precede filter qualification | Owner reports stock night-filter position persists into OpenIPC and affects IR brightness/pale-purple colour. Record inherited state and force stock day for comparisons; qualify IR-cut before AWB | Owner report; Stage 5a / builder, later |
