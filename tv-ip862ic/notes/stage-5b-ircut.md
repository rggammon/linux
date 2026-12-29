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
- **The IR LEDs follow GPIO20.** They changed with the filter each time, and no
  other GPIO0-2 output or direction changed. Most likely GPIO20 also enables
  them. Not proven: something off the GPIOs (the MCU on I2C) could switch them.
- Stock has no separate LED control. `irled.cgi` answers 400 in auto mode; in
  manual mode it moves the filter too.
- In auto, stock counts this room as dark in the middle of the day.
- GPIO0 14 blips low when settings are saved: the flash chip select.

## For OpenIPC

- A GPIO keeps its level after its line is closed, and after the process holding
  it is killed (checked on GPIO22 with the 7.3 kernel). A process killed during
  the pulse leaves GPIO6 on.
- The direction pin must keep its level after the pulse, if the LEDs are to stay
  on at night.
- To check: with GPIO6 off, does GPIO20 alone switch the LEDs without moving the
  filter? Then they can be controlled separately once it has moved.
- To check: does the filter move from OpenIPC, and is a shorter pulse enough?
- The kernel has no version 1 GPIO character device; divinus needs version 2:
  OpenIPC/divinus#123.
