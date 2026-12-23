On the remaining interrupt-timing difference: I measured it directly just now. I read the frame counter (`0x3D8`) and `/proc/interrupts` together, 10 s apart:

| | count | per frame |
|---|---|---|
| frames (`0x3D8`) | 306 in 10.17 s | 30.09 fps |
| `isp_misc` (27) | +915 | 2.990 |
| `isp_sta` (28) | +908 | 2.967 |
| `vcap200_lli` (32) | +305 | 0.997 |
| `isp_fm` (30) | +0 | 0 |

With the mask your camera reads (`0x3EC` = `0x80088010`: FD, LN_START, STA_INFO and AWB_STA masked; Table 20-129), the three per frame on each line map one-to-one onto the unmasked periodic sources:

- **`isp_misc`** (your split `0x0FCF8000`): `VSYNC_INT` (16), `FM_START_INT` (17) and `FM_END_INT` (18). Bits 22–27 are unmasked too, but they're the error and CMI events. So on silicon VSYNC, frame start and frame end each raise their own interrupt; that's 3, where the twin's merged VSYNC + frame start gives 2.
- **`isp_sta`** (`0x1111`): AWB (4) is masked, which leaves `AE_STA_INT` (0), `AF_STA_INT` (8) and `GB_STA_INT` (12, "statistics except 3A"; MD looks off since `0x1D8` = 0, so presumably the histogram). The count says they arrive as separate interrupts, not together as in the twin. I can't tell from the totals alone that it's exactly one of each per frame: AF has 5 rows (`0x188` = `0x00050005`), and 20.6 says AE/AWB/MD statistics can complete per window quarter or at frame end.
- **`isp_fm`**: FD is masked, and the other two bits on that line (`FM_FAIL_INT` 30, `UDMA_OVF_INT` 20) are unmasked error interrupts. So 0 also means no frame failures or DMA overflows in 17.7 h of uptime.

**Another detail:** `0x3E0` (STA Ready, write-one-clear) read `0x0BFFFFFF` then `0x03FFFFFF`. Every AE/AWB/AF ready bit stays set and only HSTG (27) toggles, so the driver seems to run the statistics in overwrite mode (20.6) and never clear the RDY bits.

If per-source counts would help, I could mask one source at a time in `0x3EC` for a few seconds and watch which count drops, then restore `0x80088010`. That writes a live register, though, so I'd only do it if you think it's worth it.
