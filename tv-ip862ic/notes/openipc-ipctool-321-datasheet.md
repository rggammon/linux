One more thing that may save you time: the GM8126 datasheet I linked earlier (https://datasheet4u.com/datasheets/Grain-Media/GM8126/951653, "GM8125/GM8126/GM8128 Data Sheet", rev 0.4, June 2011, 966 pages) has a full **FTISP210 chapter**: Chapter 20, printed pages 530–627 (PDF pages 590–687). It includes a register summary (Table 20-2) and per-register bit tables. It lines up with what you got from `fisp_common.ko`:

| Offset | Datasheet name | Your reading |
|---|---|---|
| `0x0000` | ISP function enable (reset `0x0800_4000`) | enable word, bit 31 set at start |
| `0x0008` | SW Reset and Revision (reset `0x1000_0000`) | reset |
| `0x03D8` | Frame Counter | |
| `0x03E0` | STA Ready Status, write-one-clear (`MD_STA0..3_RDY` at bits 28–31, …) | |
| `0x03E4` | ISP Status | |
| `0x03E8` | ISP Interrupt, write-one-clear (bit 31 `FD_INT` frame done, bit 30 `FM_FAIL_INT`, 27 `CMI_ERR`, 24–26 `CMI0/1/X_END`, 23 `AHB_ERR`, …) | status word split over three IRQ lines |
| `0x03EC` | ISP Interrupt Mask (reset `0x000F_0000`) | mask |

It also names the rest of the window: sensor/crop/target sizes at `0x0020`–`0x004C`, optical black and shading at `0x0050`–`0x0070`, defect pixel and crosstalk, pre-gain/gain at `0x0090`–`0x009C`, the CCM and CSC matrices at `0x00A0`–`0x00CC`, and the AE/AWB/AF/MD/histogram windows at `0x0110`–`0x01F4`. Section 20.6 says the 3A statistics are written by DMA to a ping-pong or single buffer in memory (matching the `ae_sta_buf … paddr` lines in `dmesg`). The window's upper part is tables: Y/chroma curves at `0x2800`/`0x2C00`, Gamma G LUT `0x3000`–`0x45FC`, and chroma suppression, IE, hue rotation and CE at `0x4800`–`0x4E1C`. The summary has nothing for `0x1000`–`0x27FF`, yet in my day capture 856 words changed in `0x1000`–`0x1FFF` alone, so that range is probably undocumented internal or statistics space.

Two things it doesn't settle: it never mentions a "BME" block, and the memory map (PDF page 98) just lists both `0x9230_0000` and `0x92d0_0000` as "ISP Register". Also, `isp_fm` never fired on this unit, so `FD_INT` / `FM_FAIL_INT` are presumably masked.

Is this useful to you? Can you work from the public link, or would you rather I send the PDF privately through a report (as a `document`)?
