# Stage 3: ISP, capture link and first picture

Work started 2026-12-23. Kernel edits, builds and commits are on
geoduck-tools; hardware tests run from the laptop with `bbt.py`.
Milestones are ordered: M1 sensor -> ISP counter/size without capture,
M2 capture colour bars, M3 private real pictures, M4 private H.264.
**M1 passed.** M2-M4 are not yet tested.

## Board facts added or changed

- Corrected the Stage 2 pad-mux assumption to the observed stock
  CAP0/CAP1 option 1 baseline. The authoritative entry and correction
  are in the [board ledger](tv-ip862ic-board-wiring.md).
- Added sensor PCLK/sync/data continuity to the case-open checklist;
  the internal ISP tap and bit alignment remain unmeasured.
- Verified hardware-watchdog expiry and unattended stock recovery
  without any ISP/capture test or module installation.
- Verified ISP counter/size with both pad options; retained stock option 1
  because this test says nothing about CAP0_CLK delivery to capture.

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
QEMU acceptance are pending; no picture or chroma-order claim is made.

### Initial M2 measurement: DMA completes, bars FAIL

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
