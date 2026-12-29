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

## For divinus

- A direction + enable mode is needed: `ir_cut_pin1`/`ir_cut_pin2` pulse one pin
  per direction. Its pulse limit (`pin_switch_delay_us` up to 1000, in units of
  100 us) is 100 ms, which is enough.
- Leave the direction pin at its level after the pulse: it is the LED switch.
- Turn the enable off at start. A GPIO keeps its level after the process holding
  it is killed (checked on GPIO22), so a crash during the pulse leaves it on.
- Our kernel has no version 1 GPIO character device; divinus needs version 2:
  OpenIPC/divinus#123.
