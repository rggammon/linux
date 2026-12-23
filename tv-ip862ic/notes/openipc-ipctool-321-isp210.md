Thanks for turning those around so quickly. I'd like to help get the GM8126/GM8128 ISP210 going, since that looks like what stands between this camera and a picture (both in qemu-bench, where `vcd` blocks on it, and for an OpenIPC driver). **Is modelling the ISP210 something you plan to take on, and what data from the real camera would help most?**

This unit has a root shell on the stock firmware, so I can collect ground truth from the running vendor ISP that the emulator can't produce. Here is what's already easy to read.

The vendor ISP modules (in the dump, and byte-identical across 1.0.0–1.0.3) keep their symbols: `fisp_common.ko` has 419 named functions (`cmi_fill_ae_win_cfg`, `cmi_fill_awb_sta_cfg`, `cmi_fill_cc`, `Isp_Drv_Start`, …), `fisp_gm_ae.ko` 65, `fisp_gm_awb.ko` 59, `fisp_ov9710.ko` 16 (`set_exposure`, `set_gain`, `set_mirror`, …), and `fcap200_isp.ko` 9.

They also expose live state under `/proc`. This is from the camera, streaming indoors in daylight:

```
### /proc/isp0/ae/info
[Power Frequency] ==> 60Hz
[EV mode]         ==> AE_EV_MODE_USER
[Y]               ==> Current(68), Target(70) Ext_CC(0)
[Exposure]        ==> Min(100 us), Max(99999 us)
[Gain]            ==> Min(1024), Boundary(10240), Max(32768)
[Frame #]         ==> 20518
[Status]          ==> AE_STS_CONVERGE
[Sensor]          ==> Exp(33326 us), Gain(1984)
[Histogram]       ==> 1

### /proc/isp0/awb/info
frame number = 677
scene mode = Auto
status = AWB_STS_FREEZE
freeze segment = 288
speed = 384
valid segments = 46/2304
level gate:
En_New_CC(0) Detect_Hist(0) Exist_New_CC(0) En_CV(0) Exist_CV(0) CCV_Idx(0)
hist_bg_ratio(0) hist_rg_ratio(0)
R_Gain(1188) B_Gain(2004)
(R-B)/G =>Min(-515) Max(1233)
 R/G    =>Min(398) Max(1626)
 B/G    =>Min(290) Max(978)
R/G*B/G =>Min(273246) Max(638030)
  Y     =>Min(30) Max(245)

### /proc/vcap_drv/input_module_table
name                    grab type     channel number   source
ISP                     45            0                0
```

Other entries available:

- `/proc/isp0/{property,debug,command}`; the `debug` bitmask can enable `AE_HIST`, `AE_EXP`, and `AE_First_Y` logging.
- `/proc/isp0/ae/*`: `targetY`, `sensitivity`, `speed`, `min/max_exp`, `min/max_gain`, `boundary_gain`, `pwr_freq`, `dbg_msg`, …
- `/proc/isp0/awb/*`: `rg_ratio`, `bg_ratio`, `wp_th`, `scene_mode`, `freeze_seg`, `dbg_msg`, …
- `/proc/vcap_drv/fcap_dev{0,1}/{status,dump_reg,dump_lli}`
- `/proc/scaler/{property,dumpreg,kpi}`

I haven't read the `dump_reg`/`dumpreg` entries yet.

Things I could collect, if useful:

1. Register snapshots of the ISP210 windows (`0x92300000`, `0x92D00000`) and capture/scaler (`0x90B00000`, `0x92400000`) via busybox `devmem` and the drivers' `dump_reg` while streaming, ideally in day and night (IR) mode, plus `/proc/isp0/*`, each paired with a frame grabbed at the same moment.
2. An OV9710 register dump over I2C (`ipctool i2cdump 0x60 …`), day and night.
3. Kernel log output with the AE/AWB `dbg_msg` / `debug` flags turned on, for a short run.
4. Anything else you'd find useful: a specific register range, ordering, reads at boot (I don't have UART yet), or testing a build.

Please tell me which of these help, which ranges are safe to read (some status registers may clear on read), and what format you'd like. Frames show the inside of my house, so I'd send those privately through a report rather than here.

For reference, a GM8126 datasheet (rev 0.4, June 2011) is on a third-party site: https://datasheet4u.com/datasheets/Grain-Media/GM8126/951653. I haven't checked how much ISP register detail it has.
