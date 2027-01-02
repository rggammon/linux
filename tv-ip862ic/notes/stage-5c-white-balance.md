# Stage 5c: automatic white balance

Started 2026-12-30, qualified 2027-01-01: branch `grainmedia/gm8126-isp210-awb` (`7f0dc8130`), on
top of the clock fix (`stream-start-clock-switch.md`), which goes first. **Not sent**. The owner finds
daylight pictures equivalent to stock's.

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
| incandescent room light | 1.25 | 0.42 | 0.52 |
| the same, 2026-12-30, first tool | 1.09 | 0.46 | 0.50 |
| flashlight straight on the envelope | 0.74 | 0.49 | 0.36 |
| lamp and phone LED | 0.83 | 0.52 | 0.43 |
| stock's fixed gains (1188, 2004) | 0.86 | 0.51 | 0.44 |
| phone LED | 0.73 | 0.57 | 0.41 |
| room light on 2026-12-30, evening | 0.70 | 0.62 | 0.43 |
| dim, from a screen (from the picture, rough) | 0.58 | 0.76 | 0.44 |
| cloudy day, 2026-12-31 | 0.66 | 0.78 | 0.51 |
| the cloudy sky itself | 0.61 | 0.84 | 0.51 |

Stock's fixed gains are not right for daylight either.

So a window may be white if R/G is 0.49 to 1.46 and the product 0.32 to 0.59. Limits
of 0.38 to 0.54 left out the flashlight. A band along a straight line was tried
first; it leaves out bluish light.

## What the driver does

16x9 windows, looked at every 8 frames. The average of those that may be white is
made grey: at once when a stream starts or automatic is switched on, else an
eighth of the way each time, from 3% off until 1%. Less than an eighth of the
picture (stock's minimum too; 1/32 in the camera sessions below): no change. A change of the gains throws away what was measured before it.

## Camera, with the owner

**2026-12-31, cloudy day, view out of a window** (`~/camlogs/awb3`). Middle of the
picture; U, V of 128, 128 is grey:

- View: 128, 126 (clouds). White envelope: 126, 129. About 6 s between the two.
- Red object filling the view: the gains move by 14% and stay; back in 6 s.
- All 144 windows match the picture.
- The same view on stock: darker (mean 76, ours 128), and yellow: B/G about 0.65 in
  the lower half, ours about 0.90. Pictures only on the laptop.

**2026-12-31, evening, room light and flashlight** (`~/camlogs/awb5`), final version:

- White envelope: 127, 128 under the room light, 127, 127 under the flashlight.
- Red object filling the view: the gains move by 7% at most.
- 20 sensor unbinds with four processes on the controls, 10 restarts, 900 frames: clean.

**Dusk, 30 minutes of divinus with two viewers** (`~/camlogs/awb4`, same code with the
narrower limits): 54,003 frames each, no decode errors, none lost at capture. Four
single frames differ by 5-8 in brightness, unevenly across the picture and with the
settings constant: light from outside, or reflections in the window. Exposure and
gain were at their limits for the last 20 minutes.

QEMU: `tools/awb/light.py` changes the light's colour while the driver runs.

## Known limit: warm colours

From a review on 2026-12-31. Calculated from sRGB colours, the inverse of the
driver's colour matrix and the white points above; not measured on the camera:

- Oak in cloudy daylight is R/G 1.00, B/G 0.53: close to white paper under a lamp.
  Filling the view it is made grey (QEMU agrees), 34% too little red and 47% too
  much blue. Under white LEDs too, and skin as well. A beige wall: 9% and 19%.
- Saturated red, green, blue, brick and grass never pass.
- Tighter limits can't fix it: the colours are the same. Brightness could, as
  daylight is much brighter than lamps. Rockchip's own library (rkaiq) weighs each
  light source by how likely it is indoors or outdoors at that brightness.

**Confirmed on the camera**, 2027-01-01, daylight in the room, lamps off. White paper is 0.71/0.67
there and wants gains 1436, 1535:

| In view | R/G | B/G | gains | red | blue |
|---|---|---|---|---|---|
| envelope | 0.71 | 0.67 | 1461, 1528 | +2% | 0 |
| paper bag, all of it | 0.91 | 0.45 | 1141, 2163 | -21% | +41% |
| a hand, all of it | 1.00 | 0.55 | 1041, 1879 | -27% | +22% |
| the bag, part of it | | | 1348, 1765 | -6% | +15% |

Back within about 15 s. In this room brightness would tell them apart: gain 2 by day, 50 by lamp.
