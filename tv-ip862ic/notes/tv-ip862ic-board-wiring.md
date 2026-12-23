# TV-IP862IC board wiring (for a future OpenIPC/builder profile)

From disassembling the stock `/sbin/watchDog` and its libraries (`libpib` `PIB::setupHWBoard()`, `libmcu`)
on 2026-12-22, plus silicon tests. GPIO numbers are GPIO0 (`0x99400000`) pins.

| Function | Wiring |
| -------- | ------ |
| IR-cut | pin **20** = direction/mode, pin **6** = drive enable: set 20, wait 100 ms, set 6, clear 6 about 2 s later (pulsed, latching) |
| GPIO status LED (rear WPS indicator) | pin **22**, active-low; indicator confirmed during Stage 2 |
| Reset button (SW2) | pin **27**, active-low; on PT2022D, press/release verified (stock: held about 6 s, factory reset) |
| WPS button (SW1) | pin **28**, active-low; tall switch on PT2022D, physical test deferred |
| Digital input | pin **29**, active-low |
| Pin-mux | PMU `0x60` mask `0x0003FE3F` ← `0x00015000` (I2S FS/RXD/TXD → GPIO 19/20/22; JTAG TCK/TMS/TDO → GPIO 27/28/29); PMU `0x50` bits 11:10 cleared (UART1_SIN → GPIO 6) |
| Light sensor | SAR ADC (`ftsar_adc010`, stock `/dev/ftsar_adc010_0_dry`), polled every 0.5 s |
| Pan/tilt MCU | I2C bus 0, 7-bit address **`0x13`** (the stock library's `0x26` is the 8-bit form; also LEDs via its register `0x3B`, bits 0 and 2) |
| **Caution: pin 19** | Active-low reset of a peripheral (probably the flash). Never drive it low; leave it an input (pulled high) or output-high. As an output with data 0 it hard-hangs the board. |
| Sensor clock | Independent 24 MHz oscillator X1 on PT2022S, not the SoC CMOS output; Stage 2 gated-clock ID/write/restore test passed |

Other: Wi-Fi RT5370 on USB (`148f:5370`); sensor OV9710 at I2C 7-bit `0x30` (8-bit `0x60`; answers
under OpenIPC's 7.3 kernel with no driver loaded, so its input clock already runs); pan is mechanically strained on
this unit (see [openipc-uboot-coexist/README.md](openipc-uboot-coexist/README.md)).

FCC source: [EUT PHOTOS - FCC, internal-photos exhibit 2117917](https://fccid.io/XU8TVIP662-862/Internal-Photos/Internal-Photos-pdf-2117917),
FCC ID XU8TVIP662-862, report 130925E07. PDF p4 (printed p6) shows X1 behind
the sensor; PDF p7 (printed p9) shows PT2022D/SW1/SW2. PDF p2 (printed p4)
shows PT2022W: the PTZ controller drives both motors through a ULN2803A,
and has pan and tilt limit connectors. No photos are committed.

Stage 2: GPIO22 blinking identifies the rear WPS indicator, not the other
MCU-controlled LEDs. Reset press/release works. GPIO28 currently reads
asserted; the owner reported its switch unusable and deferred disassembly.
The board DTS uses PMU `+0x60` mask `0x0003fe00`, not the complete stock
mask above: GPIO19 and both IR-cut muxes/directions are left alone.
See [Stage 2](stage-2-sensor.md) for measurements and unresolved details.
