**Image path under OpenIPC: is there a plan for an OV9710 / ISP210 driver, and how should it be structured?**

With the loader in flash, this camera switches between stock (vendor ISP) and OpenIPC from SD with one flag file, so I can now work on the image path. Before collecting more data, I'd like your view on what the driver should look like, so I gather what it actually needs.

**What exists**
- OpenIPC's 7.3 kernel has capture (`gm-cap020`, port 0 on the sensor's pixel clock, OpenIPC/linux#567), the sensor reset GPIO (OpenIPC/linux#545) and H.264 (`gm-mcp200`). It has no sensor or ISP driver.
- The vendor's `fisp_common.ko` / `fisp_ov9710.ko` are 2.6.28 binaries tied to its videograph/frammap stack, so the GM8136 approach (vendor modules plus majestic) doesn't carry over.
- qemu-bench models the ISP210 and OV9710 well enough to run the vendor stack (OpenIPC/qemu-bench#504, OpenIPC/qemu-bench#511, OpenIPC/qemu-bench#515).
- Open OV9712 drivers exist with the same chip ID `0x97 0x11`: an Ingenic V4L2 subdevice (Xiaomi-Dafang `drivers/sensors/ov9712`), and the HiSilicon plugin in `glutinium/hisi-sensors/omnivision_ov9712_plus`. I haven't found any open ISP210 code. The vendor BurnIn SDK (in the GPL tarballs; "all rights reserved", so reference only) has a bare-metal ISP210 plus capture bring-up, written for an OV9655.

**Questions**
1. **Structure.** For the GM8126, would you want:
   - a V4L2 sensor subdevice for the OV9710, plus an ISP210 driver between it and `gm-cap020` (media-controller style, AE/AWB in userspace or in the kernel); or
   - something minimal first: sensor init, the ISP210 in a fixed configuration, and a raw or YUV frame through capture?
   
   And how should it feed the H.264 encoder and majestic?
2. **Who and where.** Do you plan to write it (on `grainmedia-gm8126`), or would you prefer a contribution from me following a structure you set? I can test any build on the real sensor.
3. **Symbols.** In OpenIPC/ipctool#321 you worked out the ISP210 from `fisp_common.ko`'s symbols (419 named functions: `Isp_Drv_Start`, `cmi_fill_ae_win_cfg`, `cmi_fill_cc`, …). The other modules keep theirs too:
   - `fisp_ov9710.ko`, 16 functions (`set_exposure`, `set_gain`, `set_mirror`, …);
   - `fisp_gm_ae.ko` and `fisp_gm_awb.ko`, 65 and 59 (the AE/AWB loops);
   - `fcap200_isp.ko`, 9 (the capture link).

   How do you see them fitting the driver work? For example: the start-up order and the AE/AWB behaviour taken from what the vendor code does, with the registers checked against the datasheet. Or do you want the open driver built only from the datasheet and observed register behaviour, with the vendor code used just to confirm it?
4. **Data.** What would you need beyond what's in OpenIPC/ipctool#321? I can provide any of these:
   - **Already collected:** OV9710 I2C dump, the ISP window and `/proc/isp0` (day and night, the gist in OpenIPC/ipctool#321); now also capture port 0/1 (`0x90B00000` / `0x90C00000`) and scaler (`0x92400000`) windows.
   - **Easy to get next:** the init order of the vendor's sensor and ISP writes (does the emulator log them?); `isp_ov9710.cfg`; and per-register behaviour under changing light.
   - **Frames:** the item still open from OpenIPC/ipctool#321. I sent them as report `r-y7qkbwne`, but the report API rejected them (it takes board photos, which it publishes, not frames; these frames also show the inside of a room). If you still need them, how would you like them delivered?
