# Stage 5a: automatic exposure and H.264 colour range

Work started 2026-12-26. **Step 1 is in progress; automatic exposure is
not implemented or qualified.** The owner must review the camera statistics
comparison before Step 2. White balance, denoise, night mode, IR-cut and
frame-rate changes are outside this stage.

## Board facts added or changed

None yet. Register definitions below are documented or observed, not new
camera-qualified facts. The [board ledger](tv-ip862ic-board-wiring.md)
remains authoritative.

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
full raw AE allocation because QEMU's suggested 4-byte header plus
12-byte row-major record layout is not yet confirmed on the camera.
DMA status/access errors and guard corruption are explicit errors.

Stop clears the shared statistics enable while the sensor still runs,
masks/synchronizes interrupts and cancels the worker, then waits for a
fresh active-frame end before the normal ISP/sensor stop. A failed
drain is logged and invokes a bounded ISP reset. Buffers are not freed
if neither drain nor reset proves DMA stopped. Allocations live with
the ISP device, not with each stream, avoiding per-restart growth.
The failed-stop restart fix `3d74e50b3` remains intact.

## Camera comparison gate

Pending. The scene is a steady lamp-lit scene; three levels must be
created with manual gain/exposure, not lighting changes. Compare every
unclipped window with the same area of captured UYVY:

- Source 1 directly versus post-gamma pixels.
- Source 0 versus pixels transformed back through our own curve.
- Crop-relative origin versus a 40-line sensor-relative shift.
- IRQ timestamps, DMA frame header and ISP frame counter versus capture
  timestamps, without assuming capture sequence equals ISP counter.

Leave the histogram disabled: its disputed `+0x2a8`/`+0x2ac` destination
is not needed for this experiment. Try gamma bypass only if source
selection does not resolve the tap.

## Validation and remaining work

The existing ten BBT recovery regressions pass. Targeted W=1 compilation
passes; strict checkpatch and hardware/QEMU measurements are pending.
All camera work must retain the 25-second hardware watchdog and local
private logs/frames. No sensor, board DTS or binding changes are made.

Step 2 (own damped in-kernel AE), separate H.264 VUI commit, owner live
viewing, five-minute stability, 30-minute streaming, 20 restarts and
failed-stop recovery remain unstarted. No final quality or stock
comparison claim is made.
