# Stage 3: ISP, capture link and first picture

Work started 2026-12-23. Kernel edits, builds and commits are on
geoduck-tools; hardware tests run from the laptop with `bbt.py`.
Milestones are ordered: M1 sensor -> ISP counter/size without capture,
M2 capture colour bars, M3 private real pictures, M4 private H.264.
No milestone has passed yet.

## Board facts added or changed

- Corrected the Stage 2 pad-mux assumption to the observed stock
  CAP0/CAP1 option 1 baseline. The authoritative entry and correction
  are in the [board ledger](tv-ip862ic-board-wiring.md).
- Added sensor PCLK/sync/data continuity to the case-open checklist;
  the internal ISP tap and bit alignment remain unmeasured.
- Verified hardware-watchdog expiry and unattended stock recovery
  without any ISP/capture test or module installation.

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
