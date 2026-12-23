Camera: TRENDnet TV-IP862IC (GM8126, reported as GM8128; OV9710 at I2C `0x60`). Hardware, dumps and the boot work are in OpenIPC/ipctool#321 and OpenIPC/firmware#3320. The camera now switches between its stock firmware (vendor ISP running) and OpenIPC from SD with one flag file, so I can work on the image path and compare against the vendor setup at any time. Before collecting more data, I'd like your view on what the driver should look like, so I gather what it actually needs.

**What exists**
- OpenIPC's 7.3 kernel has capture (`gm-cap020`, port 0 on the sensor's pixel clock, #567), the sensor reset GPIO (#545) and H.264 (`gm-mcp200`). It has no sensor or ISP driver.
- OpenIPC/firmware's GM8126 `load_generic` loads `ov772x gm-cap020 gm-mcp200` ("the sensor is the device tree's"). The reference board's OV7725 has its own ISP and sends YUV straight to capture. The OV9710 sends raw Bayer, so here the ISP210 has to sit between the sensor and capture.
- The vendor's `fisp_common.ko` / `fisp_ov9710.ko` are 2.6.28 binaries tied to its videograph/frammap stack, so the GM8136 approach (vendor modules plus majestic) doesn't carry over.
- qemu-bench models the ISP210 and OV9710 well enough to run the vendor stack (OpenIPC/qemu-bench#504, OpenIPC/qemu-bench#511, OpenIPC/qemu-bench#515).
- Open OV9712 drivers exist with the same chip ID `0x97 0x11`: an Ingenic V4L2 subdevice (Xiaomi-Dafang `drivers/sensors/ov9712`), and the HiSilicon plugin in `glutinium/hisi-sensors/omnivision_ov9712_plus`. I haven't found any open ISP210 code. The vendor BurnIn SDK (in the GPL tarballs; "all rights reserved", so reference only) has a bare-metal ISP210 plus capture bring-up, written for an OV9655.

**Questions**
1. **Structure.** Following the OV7725 pattern (sensor in the device tree, feeding `gm-cap020`), where should the ISP210 go? Existing models:
   - **Anyka-style, already in OpenIPC:** the ISP driver in the kernel, with AE/AWB computed there and a control device for majestic (`plat-anyka/ak39_isp2*.c`, `ak39_isp2_3a.c`, `/dev/isp_char`, as in #392). Closest to the vendor's own split here: `fisp_common` plus `fisp_gm_ae`/`fisp_gm_awb`, all in the kernel.
   - **`rkisp1`-style, mainline:** a media-controller ISP that exports statistics and parameter buffers, with AE/AWB in libcamera. Other examples: the Raspberry Pi ISPs (`bcm2835-isp`, PiSP) and Arm Mali-C55. Cleanest upstream, but majestic doesn't use libcamera.
   - **Coupled with capture:** the vendor pairs the ISP and capture in `fcap200_isp.ko`.
   - **Minimal first:** sensor init, the ISP210 in a fixed configuration, and one frame through capture, before any AE/AWB.

   (libcamera's software ISP would demosaic on the CPU; on this 540 MHz ARM9 that's too slow for 720p.) And how should it feed the H.264 encoder and majestic?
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
