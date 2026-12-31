# Stage 5c: automatic white balance

Started 2026-12-30 on top of OpenIPC/linux#976, branch
`grainmedia/gm8126-isp210-awb` (`928406661`). **Not sent.** Works under lamp, LED and
daylight. Left: lamps once more, and 30 minutes of divinus, with this version.

## The ISP's AWB statistics, measured

Data sheet rev 0.4, 20.4.2.53 and 61-65; private `~/camlogs/awb1`, `awb2`.

- Mode 2 (`0x100` bits 25:24): three little-endian words a window: R sum, G sum,
  B sum in bits 19:0, and the number of pixels in bits 31:20 of the third. Every
  second pixel counts: 3200 for 80x80.
- The windows follow each other without gaps, row by row, 12 bytes each, as in AE.
  **Only if the layout is set before the stream starts.** Changed in a running
  stream, a row takes the room of 128 windows, or nothing is written at all. A tool
  that did this led to a wrong conclusion on 2026-12-30, and a driver that saw only
  the top and bottom row of the picture. `tools/awb/awbs.c` compares every window
  with the picture; run it after any change here.
- Taken after the gains at `0x90`/`0x94` (low half red, high half blue), and
  before gamma and the gains at `0x98`. AE's luma is after these gains too.
- With 9 rows a finished buffer has ready bits 0x9, not 0xf: wait for the last
  quarter only.
- Clearing and setting `ISP_AEWB` (bit 16 of 0x000) in a running stream stops
  AE and AWB statistics until the next stream start.
- `0x150`: only pixels with luma between the limits count, with bit 26 of 0x100 0.

## White, as this sensor sees it

White paper, gains taken out:

| Light | R/G | B/G | product |
|---|---|---|---|
| incandescent lamp | 1.09 | 0.46 | 0.50 |
| lamp and phone LED | 0.83 | 0.52 | 0.43 |
| stock's fixed gains (1188, 2004) | 0.86 | 0.51 | 0.44 |
| phone LED | 0.73 | 0.57 | 0.41 |
| room light on 2026-12-30, evening | 0.70 | 0.62 | 0.43 |
| dim, from a screen (from the picture, rough) | 0.58 | 0.76 | 0.44 |
| cloudy day, 2026-12-31 | 0.66 | 0.78 | 0.51 |
| the cloudy sky itself | 0.61 | 0.84 | 0.51 |

Stock's fixed gains are not right for daylight either.

So a window may be white if R/G is 0.5 to 1.3 and the product 0.38 to 0.54. A band
along a straight line was tried first; it leaves out bluish light.

## What the driver does

16x9 windows, looked at every 8 frames. The average of those that may be white is
made grey: at once when a stream starts or automatic is switched on, else an
eighth of the way each time, from 3% off until 1%. Less than 1/32 of the picture:
no change. A change of the gains throws away what was measured before it.

## Camera, with the owner

**2026-12-31, cloudy day, view out of a window** (`~/camlogs/awb3`). Middle of the
picture; U, V of 128, 128 is grey:

- View: 128, 126 (clouds). White envelope: 126, 129. About 6 s between the two.
- Red object filling the view: the gains move by 14% and stay; back in 6 s.
- All 144 windows match the picture.
- The same view on stock: darker (mean 76, ours 128), and yellow: B/G about 0.65 in
  the lower half, ours about 0.90. Pictures only on the laptop.

**2026-12-30, evening, first version** (top and bottom row only, so to be
repeated): white paper 127, 128 under the lamp and the phone LED, 128.5, 126.5 in
dim bluish light; with stock's fixed gains 118, 140 and 135, 117 and 146, 112.

QEMU: `tools/awb/light.py` changes the light's colour while the driver runs.
