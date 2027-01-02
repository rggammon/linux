# Stream starts without a picture

Found 2027-01-01 in the stability checks for white balance. In OpenIPC's code since the clock
switch came with OpenIPC/linux#928. Fix: branch `grainmedia/gm8126-isp210-start` (`84a81d46d`).

**Symptom.** Streamon succeeds, no frame comes. 6 of 5,339 starts, with and without white balance.

**State while stuck.** Sensor, its registers and the PMU as in a healthy stream. ISP status
`0x3e4` is `0xd0070000` instead of `0x90070000`: bit 30, `FM_FAIL_ERR`, "one frame cannot be
processed completely until the start of the next frame". Statistics and capture get every second
frame. The capture unit stays on its idle list, path 1 off (`0x40` = `0x001f001f`); its lists in
memory are right. Nothing but the ISP's reset helps: not clearing the status, ISP capture off and on,
sensor standby, capture off and on, the clock away and back, or a reset of the capture unit.

**Cause.** PMU `0x28` bits 21:20, the capture unit's pixel clock, from PLL1 to the sensor's while the
ISP sends it a frame. The ISP is fine right before the switch and not right after it, before capture
is enabled. Interrupting that clock for 5 us (PMU `0x38` bit 25) gives the fault in 12 of 12 starts
while a frame is sent, in 0 of 400 in the pause between two frames.

**Not a way out.** Turning the clock off for the switch: fails within 3 starts. Staying on PLL1:
30 fps without errors, and a scrambled picture (neighbouring pixels differ by 22, not 5).
Look at the picture, not only at the counters.

**Fix.** The ISP driver waits for the end of a frame, stops capture, switches, starts capture.
On the camera: 6,000 starts, 0 failed; at 8.9 and 2.3 fps with the clock interrupted in the pause,
15 each, 0 failed; with white balance 1,000, 0 failed, and 60 sensor unbinds with four processes on
the controls. QEMU doesn't model the fault.

Never guess an address for `devmem`: the interrupt controller is at `0x99500000`. Repeating the
steps of a stream start at random on a running stream hung the camera; the watchdog recovered it.
