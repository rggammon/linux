# Stock reference: capture and scaler registers (2026-12-22)

Read-only dumps from the stock 2.6.28 firmware running normally (booted by the coexist loader,
`bootvendor`), IR-cut in `auto` (dark room, night mode), via busybox `devmem` over the stock telnet.
Each window is 4 KiB, read twice 5 s apart (`*_1.txt`, `*_2.txt`; format `addr 0xVALUE`).

| File | Block | Base | Notes |
| ---- | ----- | ---- | ----- |
| `cap0_regs_*.txt` | FTCAP020 capture, port 0 | `0x90B00000` | 916 non-zero words; 709 change between passes (per-frame state / descriptor RAM) |
| `cap1_regs_*.txt` | FTCAP020 capture, port 1 | `0x90C00000` | 848 non-zero; 34 change |
| `scaler_regs_*.txt` | FTSCAL010 | `0x92400000` | 36 non-zero; 3 change |

Companions from 2026-12-18 ([../isp210-2026-12-18](../isp210-2026-12-18)): the ISP210 window
`0x92300000–0x92304FFF` and the OV9710 I2C registers (`ov9710_i2cdump.txt`, address `0x60`), day and
night. Snapshot taken with these dumps: `\\geoduck\ryan\trendnet-camera\private\stock-reference-2026-12-22.jpg`.

Not captured here: the order of the vendor's sensor/ISP initialisation writes (dumps show final
values only). The emulator (qemu-bench, `sensor=ov9710`) running the stock firmware could log them.
