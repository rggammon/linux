# Stage 5b: IR-cut filter and IR LEDs

## Stock, observed 2026-12-29

GPIO0-2 output and direction registers polled over the serial console (read
only) while the owner switched day/night in the stock web page, listening for
the filter and watching the LEDs. Times are from the camera's `/proc/uptime`.

| Change | GPIO20 | Delay to GPIO6 on | GPIO6 on for |
|---|---|---|---|
| to night | 1 | 0.11 s | 1.95 s |
| to day | 0 | 0.16 s | 1.93 s |
| to night | 1 | 0.20 s | 2.00 s |
| to day | 0 | 0.22 s | 1.89 s |
| to night | 1 | 0.20 s | 1.93 s |
| LEDs off (manual mode) | 0 | 0.08 s | 1.93 s |
| LEDs on (manual mode) | 1 | 0.13 s | 1.94 s |

The poll takes tens of ms, so the times are that coarse.

- **GPIO20: 1 = night (filter out), 0 = day (filter in).** It keeps its level
  after the move. GPIO6 is on for about 2 s and then off.
- **The IR LEDs follow GPIO20** (confirmed from OpenIPC, below).
- Stock has no separate LED control. `irled.cgi` answers 400 in auto mode; in
  manual mode it moves the filter too.
- In auto, stock counts this room as dark in the middle of the day.
- GPIO0 14 blips low when settings are saved: the flash chip select.

## OpenIPC, tested 2026-12-29

RAM boot of `16bd81d0ae53`, `tools/ircut.c` (GPIO character device, version 2),
owner listening and watching. Position checked with pictures: mean U is about
114 with the filter in and 146 with it out, in the same light and scene.

- GPIO6 and GPIO20 are plain GPIOs at boot (PMU `+0x50[11:10]=0`,
  `+0x60[5:3]=0`, as on stock), inputs, not driven.
- **The filter moves both ways.** One click per move. Colours are clearly better
  in the day position, and the picture before and after a night/day round trip
  matches.
- **GPIO20 alone switches the IR LEDs; the filter doesn't move.** With the filter
  at day and GPIO20 set to 1, the LEDs are on. At night with GPIO20 back at 0
  they are off, and the filter stays out. So the LEDs can be controlled
  separately, which stock can't do. (An earlier answer that they stayed off was
  corrected by the owner: they are hard to see with the lights on.)
- **A short pulse is enough:** 500, 300, 200, 50 and 25 ms worked once each way,
  100 ms three times each way. Stock's 2 s isn't needed. Not tested cold.
- **A reset turns both off.** After stock's reboot and after a watchdog reset,
  U-Boot reads GPIO0 direction `0x0000c000`: GPIO6 and GPIO20 are inputs.

## divinus, tested 2026-12-29

divinus `51ca206` on kernel `16bd81d0ae53`, configuration as in divinus
`res/gm8126.yaml`: `ir_cut_pin1: 20`, `ir_cut_enable_pin: 6` (new),
`ir_led_pin: 20`, `pin_switch_delay_us: 1000` (the unit is 100 us, so 0.1 s).

- 13 moves by `/api/night` and at start, GPIO6 on for 0.100-0.102 s each. The
  position was right in all 19 frames checked from the RTSP stream.
- `irled` switches the LEDs without moving the filter.
- Started with the filter at night, after SIGKILL and after a normal stop: it
  goes to day. In QEMU, a GPIO6 left on goes off before the first move.
- 17,997 frames decoded in 10 minutes, 8.8% CPU, RSS 1.6 MB. **6 capture
  sequence gaps were logged and not explained.** The GPIO monitor polled every
  1 ms during the run, which is the likely cause; repeat without it.
- `irled` in the API answer can be stale after a move, as the pin is shared.

PRs: OpenIPC/divinus#123 (GPIO version 2) and OpenIPC/divinus#124 (enable pin).
Not done: automatic day/night, greyscale, the light sensor.
