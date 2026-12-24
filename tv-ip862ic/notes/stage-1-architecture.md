# Stage 1: TV-IP862IC video architecture

Research on geoduck-tools, 2026-12-23. No kernel/QEMU driver changes and no
camera access in this stage. Companion:
[register map and ordered initialization](stage-1-isp-register-map.md).

## Board facts added or changed

Retrospective index into the authoritative
[board-facts ledger](tv-ip862ic-board-wiring.md): observed stock sensor/ISP
geometry and Bayer metadata, inferred ISP -> cap0 link, and unidentified
sensor reset/PWDN wiring. The former SoC-XCLK inference was corrected in
Stage 2 and is logged in the ledger. Resource addresses are indexed there;
the detailed research below remains dated evidence, not a second fact ledger.

## Evidence notation and references

Every factual finding or proposed implementation below carries one of:

- **measured**: existing real-camera dumps/logs, or an explicitly identified
  QEMU observation. An emulated observation is not a hardware measurement.
- **datasheet**: GM8126 rev 0.4, section and **PDF page** (printed page is
  PDF page minus 60).
- **vendor code**: inspection of a proprietary module/SDK, or explicitly
  named open source. These are independently described facts, not copied code.
- **guess**: inference, proposed implementation, or untested procedure.

Reference keys used below:

| Key | Source |
| --- | --- |
| D | **datasheet**: private split reference `/mnt/scratch/geoduck-tmp/gm8126-ds/`; start with its README, look up registers in `registers.tsv`, then read the chapter. Figures were viewed as images, not reconstructed from scrambled text. Never commit the reference. |
| H | **measured**: [ISP day/night dumps](isp210-2026-12-18/), especially `isp_regs_1.txt`, `ov9710_i2cdump.txt`, `proc.txt`, `interrupts.txt`, and [fresh stock boot](isp210-2026-12-18/dmesg-fresh-boot.txt). |
| C | **measured**: [stock capture/scaler dumps](stock-reference-2026-12-22/), especially both cap0 windows. |
| V | **vendor code**: firmware 1.0.1 `fisp_common.ko`, `fisp_ov9710.ko`, `fcap_common.ko`, `fcap200_isp.ko`, and local `isp_ov9710.cfg`, under the private paths in PLAN. Function names/offsets below identify inspected interfaces. |
| Q | **measured**, QEMU only: private `/mnt/scratch/geoduck-tmp/stage1-research/stock-{,sensor-}unimp.log`, corresponding console logs, and `trace-summary.txt`. Reproduction is below. |
| L | **vendor code**, open source: this kernel at `5b20bebe7490`, particularly [gm-cap020.c](../../drivers/media/platform/grainmedia/gm-cap020.c), [clock provider](../../drivers/clk/clk-gm8126.c), and [SoC DTS](../../arch/arm/boot/dts/grainmedia/gm8126.dtsi). |

## 1. Verdict and data path

**measured** (H, C): stock is streaming with ISP frame-DMA destinations
`+0x220..+0x244` and command pointers `+0x280..+0x288` all zero, but cap0
frame destinations/list heads nonzero. ISP function word is `0x80773b79`:
image-to-DRAM enable bit 14 is **clear**, while statistics bits 16..18 are set.
ISP statistics addresses `+0x290..+0x2ac` are populated.

**datasheet** (D, 20.4.2.1, pp598-600; 19.3, p499): the ISP has its own
optional image and statistics DMA; capture has independent path-0/path-1
frame DMA. Thus "the ISP cannot DMA" is false, but "stock does not use ISP
image DMA" is supported by its state.

**measured** + **datasheet** (C; D, 19.4.8, pp511-513): another crucial
distinction is cap0 `+0x3c = 0x8180`. Both source-window selectors are **2**,
meaning input from the local video bus, not the capture video-port path.
The current driver's `0x4140` selects **1**, before de-interlace, on both
paths. Changing only `+0x44` would miss this.

**vendor code** (V): `fcap200_isp` registers an ISP-backed capture input and
calls `Isp_Drv_Start`; its `Capture_Port_Config` call is not proof of a mux
write: that function is a no-op in this firmware's `fcap_common`.
The BurnIn OV9655 ISP test gives its allocated output buffer to capture's
destination registers. Its ISP register layout differs from ISP210P, so its
ISP initialization constants are not a usable recipe.

**guess**, strongly supported: the working architecture is the proposed
sensor -> ISP -> internal local-video link -> cap0 -> DRAM pipeline. The
stock frame/statistics ownership is much better established than the precise
SoC wiring of that link. No source found explicitly labels "capture source
2 = ISP210"; a live source-select test remains the final proof.

**measured**, stock cap1 state supplied by the owner during Stage 2:
`+0x00=0x10328000` (capture bit 31 clear), `+0x50=0`, and list pointers
zero. Cap1 is disabled, so cap0's local-video source 2 cannot be an active
cap1 feed; in this stock configuration it can only be the ISP. This
strengthens the link conclusion without replacing the Stage 3 hardware
selector test. The register interpretation is **datasheet** Ch. 19.

**datasheet**: visually checked Figure 1-1 (1.3, p68), Figure 19-1 (19.3,
p499), Figure 20-1 (20.3, p591), and signal descriptions in Ch. 2.
Figure 1-1 groups capture/ISP in the video subsystem but draws no directed
connection between them. Figure 19-1 labels a generic video port; Figure
20-1 shows ISP UDMA/DDMA/AHB, **not an ISP-to-capture link**. These figures
must not be cited as explicit proof of that connection.

Working block diagram, with evidence on each edge:

```text
OV9710
  | 10-bit Bayer; ISP expects BG sequence [H + D]
  v
ISP210P: compensation -> demosaic -> color conversion -> crop/resize
  |\
  | +---- statistics DMA -> private AE/AWB/AF/HST/MD buffers [H + V + D]
  |
  +------ optional image DMA -> DRAM [D; OFF in stock H]
  |
  +------ internal local-video link [guess: H + C + V inference]
                |
                v
       cap0 source-window selectors = 2 [C + D]
                |
       path 0 or path 1 frame DMA -> DRAM -> MCP200 -> H.264
                      [C + D]         [existing driver; L]

Separate scaler at 0x92400000: optional later memory-processing path [D].
It is not a mandatory intermediary between ISP and cap0 [guess: C + V].
```

### Proposed media graph and ownership

**guess**: retain the PLAN's sensor and ISP V4L2 sub-device architecture, with
capture owning the video node and vb2 frame queue:

```text
ov9710:source (1280x800 Bayer10, stock orientation BG)
    -> gm-isp210:sink
       [crop x=0,y=40,w=1280,h=720]
       gm-isp210:source (1280x720 YCbCr422)
    -> gm-cap020:sink -> /dev/videoN (initially packed 422)

/dev/videoN buffers -> userspace/divinus -> gm-mcp200 /dev/video0
```

**guess**: use `SBGGR10_1X10` for the verified stock sensor orientation.
Keep the current packed capture ABI as the initial target, but verify
`UYVY8_2X8`/byte order on a real frame rather than treating this proposed
media-bus code as an electrical specification of the undocumented link.

| Owner | Registers/clocks/IRQs | Evidence and constraints |
| --- | --- | --- |
| OV9710 subdev | I2C0 `0x30`, sensor mode/exposure/gain/orientation; independent 24 MHz sensor-board oscillator consumer | **measured**, Stage 2 clock-off/ID/write/restore test and timing/FCC evidence; see [Stage 2](stage-2-sensor.md). No unverified reset/PWDN GPIO. |
| ISP subdev | `0x92300000` control, LUTs through at least `+0x7ffc`, ISP software reset; PMU power `+0x0c[12]`, ISP gate `+0x38[21]`; ISP IRQs 27 misc, 28 statistics, 30 frame | **datasheet** (Ch. 20; PMU 4.4.2.4/10, pp111/117) + **measured** H + **vendor code** V. Frame IRQ need not be active in the capture-backed mode. |
| ISP subdev, later | Statistics DMA allocations and their lifetime/cache synchronization | **guess**: DMA API on the ISP device, no exported frame queue merely to collect statistics. |
| Capture bridge | `0x90b00000`, source selectors, capture geometry, output packing, frame lists, vb2 buffers; IRQ32; cap0 HCLK/pixel gates `PMU +0x38[23,25]`, cap0 PCLK mux `+0x28[21:20]` | **measured** C/H + **datasheet** Ch. 19 / PMU 4.4.2.7/10, pp114/117. **guess**: extend the existing bridge, do not add a competing frame-DMA owner. |
| Shared PMU clock provider | Shared ISP/VCAP MCLK divider `+0x7c[15:12]`; SoC CMOS output is separate and unused by this board's sensor | **guess**, ownership: keep shared resources under single ownership/reference counting, not whole-word restores. **measured**, Stage 2: the board does not consume SoC CMOS. |
| Board pinctrl | Bayer data/reference pins and unrelated GPIO muxes; no SoC CMOS output pad | **datasheet** pad fields plus Stage 2 implementation/readback; do not reuse the OV7725 direct-YUV state. |
| Scaler / encoder | `0x92400000` / `0x94000000`, separate driver-owned DMA/IRQs | **datasheet** Ch. 22/13. Not ISP-subdev register space. |

**guess**: the capture bridge should create/register the media device,
validate links/formats, bind to the ISP's source endpoint, and let the ISP
bind to/propagate controls and stream state to its sensor. L currently binds
directly to a sensor, has no complete three-entity media graph, hardcodes
640x480, and starts the upstream subdev before configuring its own DMA.
Prepare/arm the sink before releasing the upstream stream; unwind both
devices on failure. Preserve the existing direct-YUV-sensor route.

## 2. Capture changes, including the datasheet cross-check

| Item | Finding / required Stage 3 work | Evidence |
| --- | --- | --- |
| Path source, `+0x3c` | Use local-video source **2**, not driver's before-DI source **1**, for the ISP route. Stock `0x8180` vs driver `0x4140`; `VP_SRC_SEL[1:0]=0` and full-range input bit 8 are already the same. Update startup **and per-frame list** writes, which currently rewrite the path-1 selector byte. | **measured** C + **datasheet** 19.4.8, pp511-513 + **vendor code** L. |
| `+0x44` | Stock `0x00080000`: progressive bit 19; separate sync bit 11=0. Driver `0x00080800`: embedded sync. Both have H/V active-low valid/reference interpretation (15:12=0) and interface format 00. | **measured** C + **datasheet** 19.4.10, pp515-516. |
| Meaning on internal link | Format 00 is the CCIR-656-format setting, but bit 11 independently selects separate vs embedded sync. 10 is Sony 16-bit; 11 general 16-bit YCbCr. H/V definition bits choose valid vs synchronization; polarity bits choose active low/high. These describe the video-port front end; source-window selection 2 can bypass it. Whether each bit affects the local bus is not specified. Program the stock tuple first, do not invent embedded SAV/EAV or copy raw-sensor polarities onto it. | **datasheet** 19.4.8/10 and 19.5.2, pp511-516/583-585; bypass applicability is **guess**. |
| PCLK mux | Vendor ISP PMU registration initializes cap0 `PMU +0x28[21:20]` to **0**, and capture `platform_set_src` clears the relevant clock-selection bits. This is CAP0_CLK, non-inverted, not PLL1-divider selection 2. Current `cap_sensor_clock()` also chooses 0. No ISP-specific switch to 2 is justified by the evidence. A paired real PMU snapshot is still desirable. | **vendor code** V, `fisp_common` PMU table / `fcap_common:platform_set_src`; **datasheet** 4.4.2.7, p114. |
| Geometry | Negotiate 1280x720 ISP output; stock capture `+0x50=0x02d00500`, source offsets zero. Do not retain hardcoded 640x480. OpenIPC/linux#567 establishes that capture needs the line to extend at least two pixels past the active window on the direct-sensor route, explaining 638 instead of 640. Check whether this constraint also applies to the ISP local-video route before removing the workaround there. | **measured** C + **vendor code**, open source L and OpenIPC/linux#567 + **datasheet** 19.4.11-18, pp516-519. |
| Blanking | Stock ISP `+0x2c=0x000800a0` means 8 lines / 160 pixels; `+0xec=0x01000100`. Capture source offsets `+0x60=0`. Sensor HTP is separately reported as 1690 with 42 MHz PCLK: do not infer sensor line length from the ISP blanking word. | **measured** H/C + **datasheet** 20.4.2.11, p607. |
| Pixel format | Driver `+0x38=0x500` chooses path-1 422/full-range output, not "packed" by itself. Packing is in path DMA control `+0x204[9:8]` (0=packed); `+0x3c` is source/range, not DMA packing. Stock uses path 0 and a different memory layout; do not copy all its DMA words into the packed path-1 driver. | **vendor code** L + **measured** C + **datasheet** 19.4.7/72, pp510-511/545-546. |
| Chroma byte order | Swap-bit descriptions and the ISP's illustrated packed sequence are inconsistent. Current driver advertises UYVY, but the datasheet alone does not establish that its literal format word produces UYVY on this route. Check color bars/chroma before choosing swap bits or changing the ABI. | **datasheet** 19.4.7, pp510-511; 20.4.2.15, pp608-609; byte-order resolution is **guess**. |

Additional driver-name/value disagreements (documentation/research only):

**measured**, hardware result reported in
[OpenIPC/linux#567](https://github.com/OpenIPC/linux/issues/567), added during
Stage 2: when cap0 selects the sensor's pixel clock and no clock is running,
any access to capture permanently stalls the bus. This is stronger than a
stream-on ordering recommendation: clock availability must precede even a
capture-register read or reset. The same report explains the two-pixel
active-window margin on the direct-sensor route. Stage 3 must measure that
margin on the 1280-wide ISP route, not assume either that it is unnecessary
or that a 1278-wide image is acceptable.

| Driver name/value | Datasheet interpretation | Classification |
| --- | --- | --- |
| Header says no public documentation | Much of the map is Ch. 19's FTVCAP210 map, despite driver's FTCAP020 name. Linked-list layout is still absent. Narrow the future comment rather than claim the whole map is undocumented. | **vendor code** L + **datasheet** 19.4.1, pp499-503. |
| `CTRL_BASE=0x10328000` | Includes bit 28 **ALBUM_EN**, `[21:20]=3` both linked lists, `[18:16]=2` de-interlace enable, and bit 15 ELA. Bit 31 is actual capture enable. Stock also has this tuple; it is not evidence that ALBUM/DI bits are harmless or should simply be deleted. | **datasheet** 19.4.2.1, pp504-505 + **measured** C. |
| `CAP_PATHS +0x04` | VCAPUPD: force/latch update triggers, not plain path enables. Writes such as `0x1100` force both path register updates. The driver's use of bit 0 is not described in this table. | **datasheet** 19.4.2.2, pp505-506 + **vendor code** L. |
| `CAP_RESET +0x08` | CAPCLK includes reset **and** clock inversion / assistant-clock selection; not a reset-only register. Stock value 0 has no inversion and no assistant-clock selection. | **datasheet** 19.4.2.3, p507 + **measured** C. |
| `CAP_DMA_FORMAT +0x3c` | GBATRB is global/source/path selection and range; see required local-bus change above. | **datasheet** 19.4.8, pp511-513. |
| `CAP_PATH_OFF +0x40` | FMRATE contains frame-skip intervals; 31 blocks all frames for that path. The rest-list technique uses that behavior, not a generic path power-off bit. | **datasheet** 19.4.9, pp513-514 + **vendor code** L. |
| `CAP_POLARITY +0x44` | SRCIF also controls progressive/interlace, embedded sync and bus format. | **datasheet** 19.4.10, pp515-516. |
| `CAP_SKIP1 +0x204 = 1` | P1DMA0, not frame skipping. Low bits are DMA burst length; split/order/flip fields live here too. | **datasheet** 19.4.72, pp545-546. |
| `CAP_LIST0/1 +0x280/+0x284` | Not described by Ch. 19's register map. Preserve the vendor/hardware-derived list protocol; the chapter cannot validate it. | **datasheet** 19.4.1 + **vendor code** L/V. |
| `INT_ERRORS` bits 10/16/26 | 10 and 26 are path-0/path-1 null/frame-completion errors. Bit 16 is reserved in this document; the current list-mode driver uses it empirically. Overflow/AHB errors are separate bits 12/11 and 28/27, currently masked. Audit the silicon-specific IRQ handling, don't relabel all these as documented overflow bits. | **datasheet** 19.4.145/146, pp580-582 + **vendor code** L. |

**guess**: keep these empirical ALBUM/list/IRQ behaviors until separately
tested. The request here does not authorize rewriting the existing driver.

## 3. Sensor, clocks and U-Boot handoff

| Finding | Evidence |
| --- | --- |
| I2C is 7-bit `0x30`, 8-bit register indices, ID `0x0a/0x0b=0x97/0x11`. | **measured** H and Stage 0 smoke. |
| ISP `+0x14=0x0e21`: 10-bit, Bayer type 2 (BG), H active-high **valid**, V active-high **sync**. This is not the capture reference tuple. | **measured** H + **datasheet** 20.4.2.6, pp604-605. |
| Sensor input 1280x800; ISP takes 1280x720 at (0,40), produces 1280x720 without scale. | **measured** H, `+0x20/+0x24/+0x28/+0x30/+0x38`. |
| Actual sensor XCLK is the independent 24 MHz oscillator X1 on PT2022S, not the SoC CMOS output. | **measured**, Stage 2: eight ID reads and restored gain write succeed with `+0x3c[26]=1`, `+0x6c[17]=0`; **FCC** X1 and public/timing evidence in [Stage 2](stage-2-sensor.md). The earlier wire-clock inference is superseded. |
| The vendor programs the SoC CMOS output using `+0x28[11]=0`, `+0x70[29:24]`, `+0x3c[26]`, `+0x58[1:0]=2`, `+0x6c[17]` and logs 540 MHz / 22 = 24,545,454 Hz. This does not establish a physical connection to this sensor. | **vendor code** V plus **datasheet** PMU 4.4.2.7/11/16/20/21 and **measured** H software log; Stage 2 shows the output is unnecessary for sensor I2C. |
| `PMU +0x7c[15:12]` divides PLL1 for ISP/VCAP MCLK, not sensor XCLK. | **datasheet** 4.4.2.24, p148; independent board XCLK established in Stage 2. |
| Stock sensor reports PCLK=42 MHz and HTP=1690. | **measured** H fresh boot; **measured**, QEMU corrected 8-bit sensor stub reproduces the same calculations. |
| Sensor reset/PWDN wiring is not identified. Sensor module imports no GPIO API and starts with an I2C software reset (`0x12=0x80`), so no GPIO may be invented from an Anyka/OV9712 board example. | **vendor code** V; **measured**, Q sensor writes; external wiring remains **guess**. |
| OpenIPC U-Boot `97b770c7` enables the SoC CMOS output at `+0x6c[17]`, but explicitly powers ISP off (`+0x0c[12]=1`) and gates unused blocks. It does not initialize a working ISP pipeline or prove that output feeds the sensor. | **vendor code**, open U-Boot `arch/arm/mach-grainmedia/soc-gm8126.c:arch_cpu_init`. |
| Sensor responds after RAM boot with no driver, including with the SoC CMOS clock/output off. | **measured**, Stages 0/2. Sensor XCLK independence is now established; reset/PWDN wiring and actual Bayer bit alignment remain unconfirmed. |

**measured**, Stage 2 correction: use the sensor-board 24 MHz fixed clock,
not SoC CMOS, and never toggle unverified reset/PWDN GPIOs. The board has
its own Bayer input state and claims no SoC clock-output pad. The generic
cap pinctrl is for direct YUV and must not overwrite those Bayer functions.
GPIO0 pin 19 is not a sensor reset candidate and must never be driven low.

## 4. ISP DRAM needs and minimum picture

**vendor code** (V, `isp_dev_construct+0x2d4..+0x4e0`, allocation literals
near `0x7000`; labels independently checked): stock requests these sizes.
They are vendor allocation sizes, **not** a newly derived minimum for every
possible statistics window.

| Statistics | Base register(s) | Bytes per buffer | Count | Page-rounded allocation per buffer |
| --- | --- | ---: | ---: | ---: |
| AE | `+0x290/+0x294` | `0x3004` = 12,292 | 2 | 16,384 |
| AWB | `+0x298/+0x29c` | `0x18004` = 98,308 | 2 | 102,400 |
| AF | `+0x2a0/+0x2a4` | `0x324` = 804 | 2 | 4,096 |
| Motion | `+0x2ac` | `0x30004` = 196,612 | 1 | 200,704 |
| Histogram | `+0x2a8` | `0x104` = 260 | 1 | 4,096 |

**measured** (H fresh boot and base registers): physical bases match register
values shifted left two, and inter-buffer gaps match the page-rounded sizes.
**vendor code**: `hal_isp_set_buf_st` writes `dma_address >> 2`.
Do not treat a dump's base word as a byte address or reuse stock addresses.

**vendor code**: these requests total 419,680 bytes, or 450,560 bytes (440 KiB)
with each separately page-rounded. The driver also requests a distinct
32 KiB command area. **measured** H: command base registers are zero in this
streaming configuration, so allocation alone does not establish active use.

**datasheet** (20.4.2.1, pp598-600; 20.6, p687): AE/AWB, AF, histogram and
motion statistics have independent enables; statistics ping-pong/ready
semantics are separate from image DMA. **guess**: for fixed exposure/WB,
leave bits 16..19 clear, all statistics bases unused, and statistics
interrupts masked. Also clear image DTO bit 14 and DFS bit 15. This needs
**no ISP DRAM buffers** for the initial live-link test; enable no statistics
engine until its DMA buffer is allocated and initialized.

**guess**: the minimum recognizable-image experiment is:

1. Establish sensor XCLK/pads and ISP power/core clock; software-reset ISP.
2. Set fixed sensor mode, exposure and gain; disable sensor autonomous 3A.
   Preserve the proven stock orientation, not QEMU's temporary mirrored mode.
3. Program ISP input `0x0e21`, source/crop/output sizes, and stock blanking.
4. Set manual black offsets and fixed raw R/B gains; initialize color
   correction and RGB-to-YCbCr matrices explicitly.
5. Initially bypass optional LUT/noise/shading/enhancement/statistics blocks.
   Demosaic/color conversion are required; a gamma-bypassed image can be
   dark but should be identifiable. Load a validated gamma curve only before
   enabling gamma; never enable uninitialized LUT RAM.
6. Arm cap0 lists/buffers, select the local-video source, program stock
   separate-sync tuple, then release the ISP/sensor stream.
7. Check ISP input/output sizes and frame counter, capture IRQs/completed
   descriptors, exact image length, and visible geometry/color.

**datasheet**, Stage 3 diagnostic added during Stage 2: ISP `+0x3f8`
provides independent pattern insertion before SI, CI and DT (20.4.2.130,
PDF pp662-663). Each six-bit field can enable a solid colour, coordinate
RGB, vertical colour bars or horizontal colour bars; the fields start
at bits 0, 8 and 24. Use these to isolate ISP -> capture from sensor
configuration and to check geometry/chroma. They are ISP, not sensor,
controls and remain Stage 3 work. Do not copy the table's inconsistent
reserved-bit/RGB-bit descriptions without checking them on hardware.

**guess**: the ordered register-level checklist is in the companion note;
this is not a hardware-verified minimum recipe. A 1280x720 packed 422 frame
is 1,843,200 bytes; three require 5,529,600 bytes before lists/encoder buffers.
Use vb2/DMA APIs, not `frammap` or fixed physical addresses. Size CMA only
after measuring encoder + capture needs and the actual RAM-boot memory map;
128 MiB board RAM is not the same as available contiguous kernel memory.

### Direct ISP image-DMA fallback

**datasheet** (20.3, p591; 20.4.2.1/4/15/97-107, pp598-609/642-647):
yes, ISP210 supports a capture-independent image-to-memory path. Source
remains sensor (`+0x0c[0]=0`); destination format `+0x3c[2:0]` supports
YCbCr422=5, 8-bit raw=2, 12-bit raw=3. Enable DTO bit 14 only after programming
valid destination DMA addresses, output dimensions and DMA mode.

**guess**: this can isolate sensor/ISP from the uncertain local bus, and raw
mode can isolate sensor timing/Bayer orientation from demosaic. A one-shot
debug experiment could use one buffer, statistics off, valid burst/FIFO
settings, sensor-input stepping capture, and verify ISP frame-done
`+0x3e4[31]` / IRQ30, not just VSYNC or the frame counter. It would require
a deliberately bounded capture/test implementation, not a register dump.

**datasheet** caveats: `+0x228` pitch is described for album mode, without
adequate unit detail; raw12 packing/alignment is not fully specified here.
The format bit descriptions also disagree with the illustrated chroma
sequence. **guess**: verify pitch, raw storage/bit alignment and DMA bounds
before interpreting a buffer. QEMU has no ISP image DMA and cannot validate
this fallback. It was not tried on hardware. Do not pivot the planned
capture-backed driver architecture to a second ISP video node without an
owner decision.

## 5. QEMU result and Stage 0 decision

### Current upstream verification (Stage 2, 2026-12-23)

**measured**, emulation only: cloned OpenIPC/qemu-bench separately to
`/mnt/scratch/geoduck-tmp/qemu-bench-new`, at
`b50d2a638d0187b0d0bc5a8642fb8d2e3f5e240c` (`origin/master`).
`qemu/setup.sh` built successfully with four-CPU affinity and `TMPDIR`
under that clone. It uses QEMU v10.2.0,
`698104725efad4b29079d857dfdebbd804e34c99`, with the setup script's
model changes; the resulting QEMU version is consequently `dirty`.
The old qemu-bench clone and its pre-existing local changes were untouched.

**measured**: the branch kernel `7.3.9-g7ff54cef82cc`, reference DTB and
OpenIPC initramfs boot with `-M gm8126,sensor=ov9710`, `-kernel zImage`,
`-dtb gm8126-ipcam.dtb`, `-initrd rootfs.cpio.uImage` and
`-append "console=ttyS0,115200 rdinit=/bin/sh"`. After mounting proc,
sysfs and devtmpfs, `i2cget -y 0 0x30 0x0a` / `0x0b` return `0x97` /
`0x11`.

**measured**: a separate private copy of the scrubbed stock flash runs with
`-M gm8126,flash-file=<copy>,sensor=ov9710` and
`-global gm-sys8126.chip-id=0x81262200`, no model patches. It loads the
OV9710 cfg, starts VCD/H.264, and reports `fcap: [0]:IN=ISP`. Monitor
readback gives ISP function word `0x80773b79`, statistics ready
`0x03ffffff`, and frame counter `0x069b -> 0x06d7` two seconds apart.
Runs used no external networking and bounded termination.

**measured**: `TMPDIR=<scratch>/tmp python3
qemu/tests/test-grainmedia-gm8126.py --qemu
<clone>/qemu-src/build/qemu-system-arm` finishes with **0 failures**,
including OV9710 ID, capture, ISP IRQ/statistics/CMI, and migration tests.
Private build/console/test evidence is under
`/mnt/scratch/geoduck-tmp/stage2-validation/`; no flash or raw logs are
committed.

**vendor code**, compatible open-source model inspection: `gm-isp210.c`
implements register state, frame events/IRQs, statistics and sensor
exposure feedback. `gm-cap020.c` paints scene-backed frames and executes
capture lists, but does not check the CAP `+0x3c` path source selector
(its use of bit 0 for the external-port clock is a different field).
Colour matrix/gamma and other ISP image registers do not drive a model of
the silicon image pipeline. Therefore QEMU **can** test probe, I2C,
interrupts, statistics, exposure and capture flow, but cannot prove the
ISP -> capture routing or ISP image-register behavior. Those and final
image/DMA/sync acceptance require hardware.

### Historical Stage 1 run (old clone; not current QEMU capability)

**measured**, QEMU: scrubbed stock flash booted, loaded the OV9710 cfg and
ISP/capture modules, and reached `Startting vcd...`. A 100-second run with
`sensor=ov9715` captured ISP writes without any status-bit patch.

**vendor code**, open QEMU: the available `ov9715` catalogue entry uses
16-bit register indices and ID registers `0x300a/0x300b`. OV9710 uses 8-bit
indices and IDs at `0x0a/0x0b`. A matching ID number alone is insufficient.

**measured**, QEMU: a second, 90-second run used an existing generic sensor
device configured for the correct address/index width and tracing:

```sh
cd /mnt/scratch/geoduck-tmp/stage1-research
cp ../gm8126-emu/flash-scrubbed.bin stock-sensor-run.bin
timeout -s TERM 90 ../qemu-bench/qemu-src/build/qemu-system-arm \
  -M gm8126,flash-file=/mnt/scratch/geoduck-tmp/stage1-research/stock-sensor-run.bin,sensor=none \
  -device galaxycore-sensor,address=0x30,id=ov9710stub,id-reg=0x0a,reg16=off,trace=on \
  -global galaxycore-sensor.id=38673 \
  -display none -serial stdio -monitor none -nic none \
  -d unimp -D stock-sensor-unimp.log \
  </dev/null >stock-sensor-console.log 2>&1
```

**vendor code**, open QEMU: the generic `id` chip property conflicts with the
CLI's device-identifier spelling; `-global ...id=38673` supplies chip `0x9711`
while `id=ov9710stub` names the device. No source patch was needed.

**measured**, QEMU: this recorded 11,268 ISP writes over `+0x0000..+0x7fff`
(7,428 in the requested `+0x0000..+0x4fff` window), 5,792 distinct ISP offsets,
and 51 sensor writes. The peripheral logger prints offsets relative to
`0x90000000`: `offset 0x2300014` means physical `0x92300014`.
The corrected stub reproduced stock's calculated 42 MHz PCLK / HTP1690.
The unimplemented ISP always reads zero: RMW loses enables/default gains,
there are no ISP-generated frames/IRQs, and no functioning video was obtained.
Repeated later tuning writes are not evidence of working 3A.

**measured**, QEMU: the source tree reports `698104725efad4b29079d857dfdebbd804e34c99`,
QEMU 10.2.0 **dirty**, and qemu-bench `d59fea7`. Pre-existing model changes
were left untouched; the source commit alone is not a reproducible build.
Private sensor-run trace SHA256:
`03c7460012aa0889a55f2ebe2e47c4d11e96a90802088881d5d211640d2175ee`.
The meaningful final-value comparisons and ordered phases are recorded in
the companion note, not a dump of proprietary tables.

**guess**, historical Stage 1 decision, superseded above: QEMU is useful for ordered initialization,
sensor I2C transactions and control-path boot research. It is **not**
a Stage 3 video/DMA/sync/quality acceptance environment. Use the existing
RAM-only `bbt.py --test` loop for that. No more emulation patching is needed
to obtain the initialization-order evidence gathered here.

## 6. Anyka comparison

**vendor code**, open source: inspected OpenIPC/linux branch
`anyka-ak3918ev300` pinned to
`ad58db2bad8273686fb55c81391edc2911002ba8`:

| Aspect | Actual Anyka implementation | GM8126 pattern / non-pattern |
| --- | --- | --- |
| Sensor/ISP/capture | `plat-anyka/ak_camera.c` is a `soc_camera` host with legacy videobuf-contig queues; `ak39_isp2.c` is the ISP core; sensor callbacks connect through wrappers. `ak_isp_vo_set_buffer_addr` programs image addresses in the ISP itself. | **guess**: reuse separation of sensor operations from ISP/3A logic, not the obsolete host/queue API or the premise that ISP owns frame DMA on this board. |
| Tuning load | `drivers/misc/ak_isp_tuning.c:153,191,264`: tries `/etc/sensor/<name>.conf`, otherwise `request_firmware("anyka/isp.conf")`; validates sensor ID, sizes/module layout/styles and bounds (1 MiB maximum), then applies typed setters. The file also carries sensor initialization records. `ak_isp_char.c:3467` prepares it on capture use. | **guess**: bounded, versioned, sensor-specific tuning + typed block setters is the pattern for Stage 5. Do not copy Anyka binary layout or let arbitrary tuning replace sensor power/mode ownership. No GM tuning ABI/file-format decision is made here. |
| Runtime controls | `ak_isp_char.c:1470` exposes private ISP block/AE/AWB/manual-WB/style ioctls through `/dev/isp_char`; style switching is separate from sensor initialization. | **guess**: retain PLAN's small control interface, prefer standard V4L2 controls where applicable; no need to duplicate the large private ABI or raw-register/physical-address interfaces. |
| 3A timing | `ak_camera.c:977,1035,1080` splits frame IRQ work from deferred AE/AWB workers; `ak39_isp2_3a.c` calls sensor gain/exposure callbacks. ISP core also allocates register/statistics scratch DMA. | **guess**: defer I2C/algorithms out of IRQ, synchronize shutdown with DMA/work, and keep statistics buffers owned by ISP. Do not port Anyka registers, 3DNR buffers or sensor clock assumptions. |

**vendor code**, open source: permalinks for
[camera host](https://github.com/OpenIPC/linux/blob/ad58db2bad8273686fb55c81391edc2911002ba8/drivers/media/platform/soc_camera/plat-anyka/ak_camera.c),
[ISP core](https://github.com/OpenIPC/linux/blob/ad58db2bad8273686fb55c81391edc2911002ba8/drivers/media/platform/soc_camera/plat-anyka/ak39_isp2.c),
[3A](https://github.com/OpenIPC/linux/blob/ad58db2bad8273686fb55c81391edc2911002ba8/drivers/media/platform/soc_camera/plat-anyka/ak39_isp2_3a.c),
[tuning loader](https://github.com/OpenIPC/linux/blob/ad58db2bad8273686fb55c81391edc2911002ba8/drivers/misc/ak_isp_tuning.c)
and [control device](https://github.com/OpenIPC/linux/blob/ad58db2bad8273686fb55c81391edc2911002ba8/drivers/misc/ak_isp_char.c).

## Remaining unknowns and hardware discriminators

**guess**: all tests below are future, bounded tests. Stock sessions are
read-only; any experimental writes belong only in the approved RAM-boot
driver/test path via `bbt.py --test`. No flash/saveenv, BME reads, GPIO19
low, room-image publication or unreviewed GPIO toggles.

| Unknown | Evidence so far | Discriminating hardware test |
| --- | --- | --- |
| Exact local-video input wiring and relevance of SRCIF on that route | **guess**: ISP -> cap0 local bus is strongly supported, not diagram-proven. | RAM boot fixed ISP with advancing ISP frame counter; compare capture source-window selector 1 vs 2, keeping DMA/geometry identical. Then vary only embedded-sync bit. Require completed buffers and correct image, not just interrupts. |
| Capture pixel clock mux / inherited state | **vendor code**: stock initializes cap0 selection 0; sensor XCLK is independently established as 24 MHz in Stage 2. | Correlate capture mux/power/gates with real source/frame counters. Neither PMU `+0x70` nor `+0x7c` is the TV-IP862IC sensor's clock source. XCLK presence does not prove pixel-clock availability during standby. |
| Exact Bayer-pad state and reset/PWDN wiring | **measured**: sensor responds; **vendor code**: no sensor GPIO reset path. | Compare read-only PMU/pad/GPIO state, then inspect board continuity if needed. No speculative GPIO scan. |
| Bayer orientation and chroma order/range | **measured**: ISP expects BG; **datasheet**: contradictory swap prose/diagram. | Use a safe color target or sensor pattern only after its control is verified; inspect a privately retained frame with known colors; compare both chroma order interpretations offline. |
| Minimum enabled block mask, ALBUM/DI and linked-list extensions | **guess**: bypassed optional blocks should work; stock ALBUM/DI tuple is empirical. | First reproduce stock routing/geometry with existing list machinery, then remove one optional behavior at a time; log errors, exact completed-byte count and repeated start/stop behavior. |
| Source-window two-pixel line margin | **measured**, OpenIPC/linux#567: direct capture completes only if the line extends at least two pixels beyond the active window; current 638-wide setting is intentional. ISP-route applicability remains untested. | With the input clock running before any capture access, measure the ISP route's line extent and completion at 1280 active pixels; retain the direct-sensor workaround and do not silently shrink the required ISP image. |
| Statistics sizes/layout/minimum enabled subset | **vendor code**: allocation sizes above; payload details still incomplete. | Allocate guarded DMA buffers before enabling one engine, verify guard regions and frame tags/ready bits; compare fixed vs software-AE behavior later. |
| Direct ISP YUV/raw DMA fallback, raw12 storage and pitch | **datasheet** only, not stock-used. | Owner-approved RAM-only single-buffer test with statistics/capture off, bounded timeout, FD/overflow/AHB checks and guarded destination; decode raw offline. |
| DMA/CMA budget alongside encoder | **guess**: capture frames alone need about 5.27 MiB for three packed720p buffers. | Measure concurrent vb2/encoder allocation under actual RAM rootfs, including stream-off/error cleanup; choose CMA from the result. |

**guess**, coordinating-chat conclusion: proceed with a sensor subdev, ISP
subdev, and an extended capture bridge; first image is 1280x720 cropped from
1280x800. The largest unresolved item is hardware validation of the local
video-bus handoff/selector semantics, not an ISP full-frame allocation.
