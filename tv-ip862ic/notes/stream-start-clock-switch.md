# Stream starts without a picture

Found 2027-01-01 in the stability checks for white balance. In OpenIPC's code since the clock
switch came with OpenIPC/linux#928. Fix: branch `grainmedia/gm8126-isp210-start` (`8da62de56`).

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

**Fix.** The ISP driver waits for the end of a frame, stops capture, turns the clock off, switches,
turns it on, starts capture. On the camera, 8 frames for each start:

| | Starts | No picture |
|---|---|---|
| before | 5,339 | 6 |
| fix without turning the clock off | 6,000 | 0 |
| fix | 4,000 | 0 |
| fix and white balance | 1,000 | 0 |

`tools/stream-start/pictest.c` also compares neighbouring pixels in the last picture of each start: 4.5
to 5.7 for a good one, 30 for a scrambled one. None was scrambled in 3,000 (1,000 of them with white
balance). The room was dark for part of the other 2,000, and in the dark the test can't tell: noise gives
10 to 16 for good and scrambled ones alike, and the same with the old code. Also at 8.9 and 2.3 fps, 15
starts each. QEMU doesn't model the fault.

**Precedent.** The vendor's ISP driver has this switch, with the clock off meanwhile
(`isp_dev_clk_switch` in `fisp_common.ko`, firmware 1.0.1; nothing in that firmware calls it, the clock is
selected when the drivers load). Published: Grain Media's GM8126 scaler driver sets its clock and then
opens its gate in PMU `0x38`,
<https://github.com/fedya/aircam-openwrt/blob/88b62530d0ef310cdd39d106d6e3dbe1e03d4d84/package/fscaler/src/fscaler_gm8126.c#L103-L112>.
Linux has `CLK_SET_PARENT_GATE` for the rule. The pause between two frames is ours; the data sheet has
no procedure. The GM8136 (wafgo/gm8136_sdk) captures on its bus clock and has no such switch.

Never guess an address for `devmem`: the interrupt controller is at `0x99500000`. Repeating the
steps of a stream start at random on a running stream hung the camera; the watchdog recovered it.
