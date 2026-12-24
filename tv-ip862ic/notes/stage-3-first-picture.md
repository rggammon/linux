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

Hardware proof and targeted host-test results are pending.
