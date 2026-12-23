Here's everything from the list except the frames: https://gist.github.com/rggammon/b1487ea23150ca8a3a86f64f01d441f1 (README there says what each file is). Day mode was daylight indoors; for night mode I forced the IR-cut with `/config/icr.cgi?mode=night` (the snapshot went grayscale), then put it back on `auto`.

**One gotcha with the dump loop:** busybox ash arithmetic on this camera is 32-bit signed, so `$((0x92300000+i))` overflows. `printf` gives `ffffffff92300000` and `devmem` rejects the address (prints its usage). I built the address as a string instead:

```sh
i=0; while [ $i -lt 20480 ]; do a=$(printf '0x923%05x' $i); printf '%s %s\n' ${a#0x} $(devmem $a); i=$((i+4)); done
```

Each pass takes about 4.5 minutes here (one `devmem` fork per word), so "a few seconds apart" became ~5 s between the end of pass 1 and the start of pass 2, with each pass spread over 4.5 minutes. `+0x00` reads `0x80773B79` (bit 31 set, as you expected).

**Quick numbers:**

| | day | night (forced) |
|---|---|---|
| `/proc/isp0/ae/info` Sensor | Exp 33326 us, Gain 1600 | Exp 8321 us, Gain 1792 |
| ISP words non-zero | 3603 / 5120 | 3610 / 5120 |
| words changed between passes | 2816 | 2811 |
| day vs night (pass 1) differ | 2895 | |
| per 10 s: `isp_misc` / `isp_sta` / `isp_fm` / `vcap200_lli` | 895 / 893 / 0 / 298 | 903 / 899 / 0 / 301 |

So capture runs at ~30 fps, `isp_misc` and `isp_sta` both at ~90/s (three per frame), and `isp_fm` never fires on this unit. Almost all the movement between passes is from `+0x1000` up (day: 5 words changed in `+0x0000`–`0x0FFF`, 856 / 600 / 879 / 476 in the next four 4 KB pages).

**Not done as asked:**

- **`dmesg` after a fresh boot:** `reboot` from the Telnet shell didn't reboot the camera. The ring buffer still starts at `Linux version 2.6.28`, though, so `dmesg-since-boot.txt` has the whole boot plus 4.5 days of runtime messages. I can retry with a power cycle if you need it truly fresh.
- **Frames:** I took a still just before pass 1 and right after the sensor dump, in both modes (640×352 JPEGs from `/image/jpeg.cgi`). But the report API says photos are published as sent, and these show the inside of the house. Is there a private way to get them to you (another report field, or an email)?
