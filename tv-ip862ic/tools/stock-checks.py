"""Check stock-firmware functions on the TV-IP862IC: Wi-Fi, microphone, IR-cut.

    python stock-checks.py

- Wi-Fi: /config/wlansurvey.cgi scans with the RT5370 (USB); prints how many
  networks it saw (never their names).
- Mic: reads ~4 s of /audio/x-wav-ulaw.cgi; prints the byte rate and the
  signal level (RMS/peak of the decoded mu-law samples).
- IR-cut: snapshot colour saturation and brightness in the current mode and
  with /config/icr.cgi?mode=day and mode=night forced; the night snapshot
  should be grayscale. The original mode is put back afterwards.
"""
import io
import re
import time

from PIL import Image, ImageStat

import camlib

BASE = f"http://{camlib.CAM_IP}"
op = camlib.http_opener()


def get(path, timeout=30):
    return op.open(BASE + path, timeout=timeout).read()


def kv(path):
    return dict(re.findall(r"^(\w+)=(.*)$", get(path).decode(errors="replace"), re.M))


def ulaw(b):
    b = ~b & 0xFF
    t = (((b & 0x0F) << 3) + 0x84) << ((b & 0x70) >> 4)
    return (0x84 - t) if b & 0x80 else (t - 0x84)


def snap():
    img = Image.open(io.BytesIO(get("/image/jpeg.cgi")))
    sat = ImageStat.Stat(img.convert("HSV")).mean[1]
    lum = ImageStat.Stat(img.convert("L")).mean[0]
    return f"saturation {sat:.1f}, brightness {lum:.0f}"


def wifi():
    out = get("/config/wlansurvey.cgi", 60).decode(errors="replace")
    print(f"wifi: {len(re.findall(r'^ssid=', out, re.M))} networks in scan")


def mic(seconds=4.0):
    r = op.open(BASE + "/audio/x-wav-ulaw.cgi", timeout=15)
    data, t0 = b"", time.time()
    while time.time() - t0 < seconds:
        chunk = r.read(1024)
        if not chunk:
            break
        data += chunk
    r.close()
    rate = len(data) / (time.time() - t0)
    s = [ulaw(x) for x in data[256:]]
    rms = (sum(v * v for v in s) / max(len(s), 1)) ** 0.5
    print(f"mic: {len(data)} bytes, {rate:.0f} B/s, rms {rms:.0f}, peak {max(map(abs, s), default=0)}, "
          f"distinct values {len(set(data[256:]))}")


def ircut():
    mode = kv("/config/icr.cgi").get("mode", "auto")
    print(f"ircut: mode={mode}, irled={kv('/config/irled.cgi').get('mode')}, {snap()}")
    try:
        for m in ("day", "night"):
            get(f"/config/icr.cgi?mode={m}")
            time.sleep(4)
            print(f"ircut: forced {m}, {snap()}")
    finally:
        get(f"/config/icr.cgi?mode={mode}")
        time.sleep(4)
        print(f"ircut: back to {kv('/config/icr.cgi').get('mode')}, {snap()}")


if __name__ == "__main__":
    wifi()
    mic()
    ircut()
