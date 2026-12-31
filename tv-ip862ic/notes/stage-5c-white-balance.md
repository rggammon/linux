# Stage 5c: automatic white balance

Started 2026-12-30 on top of OpenIPC/linux#976, branch
`grainmedia/gm8126-isp210-awb` (`7471e5740`). **Not sent.** Works under lamp, LED and
screen light. Left: daylight, comparison with stock, 30 minutes of divinus.

## The ISP's AWB statistics, measured

Data sheet rev 0.4, 20.4.2.53 and 61-65; private `~/camlogs/awb1`, `awb2`.

- Mode 2 (`0x100` bits 25:24): three little-endian words a window: R sum, G sum,
  B sum in bits 19:0, and the number of pixels in bits 31:20 of the third. Every
  second pixel counts: 3200 for 80x80.
- **A row of windows takes the room of 128 in memory, however many it has.** Not
  in the data sheet. The rest of the row is rubbish. 4 + 64 * 128 * 12 = 98308,
  the size the data sheet gives. OpenIPC's qemu-bench packs the rows (our local
  copy is changed; offer it later). AE's rows are packed (8x8 checked in 5a).
- Taken after the gains at `0x90`/`0x94` (low half red, high half blue), and
  before gamma and the gains at `0x98`. AE's luma is after these gains too.
- With 9 rows a finished buffer has ready bits 0x9, not 0xf: wait for the last
  quarter only.
- Clearing and setting `ISP_AEWB` (bit 16 of 0x000) in a running stream stops
  AE and AWB statistics until the next stream start. Changing the windows in a
  running stream often does too.
- `0x150`: only pixels with luma between the limits count, with bit 26 of 0x100 0.

## White, as this sensor sees it

White paper, gains taken out:

| Light | R/G | B/G | product |
|---|---|---|---|
| incandescent lamp | 1.09 | 0.46 | 0.50 |
| lamp and phone LED | 0.83 | 0.52 | 0.43 |
| stock's gains in daylight (1188, 2004) | 0.86 | 0.51 | 0.44 |
| phone LED | 0.73 | 0.57 | 0.41 |
| room light on 2026-12-30, evening | 0.70 | 0.62 | 0.43 |
| dim, from a screen (from the picture, rough) | 0.58 | 0.76 | 0.44 |

So a window may be white if R/G is 0.5 to 1.3 and the product 0.38 to 0.54. A band
along a straight line was tried first: it left out half of the room, and the way
back from another light took two minutes.

## What the driver does

16x9 windows, looked at every 8 frames. The average of those that may be white is
made grey: at once when a stream starts or automatic is switched on, else an
eighth of the way each time, from 3% off until 1%. Less than 1/32 of the picture:
no change. A change of the gains throws away what was measured before it.

## Camera, with the owner

U, V of white paper in the middle; 128, 128 is grey.

| | stock's fixed gains | automatic |
|---|---|---|
| lamp | about 118, 140 | 127, 128 |
| dim bluish light | about 146, 112 | 128.5, 126.5 |
| phone LED | about 135, 117 | 127, 128 |

About 6 s from one light to the next. A red object filling the view: the gains
move by 17% and stay; 6 s after it is gone they are back. 2 x 900 frames without a
gap, 20 sensor unbinds with four processes on the controls.
QEMU: `tools/awb/light.py` changes the light's colour while the driver runs.
