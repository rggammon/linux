import serial, time
s = serial.Serial("COM10", 38400, timeout=0.05)
log = open("reboot2uboot.log", "ab")
s.write(b"\n"); time.sleep(0.5); s.read(65536)
for ch in "reboot": s.write(ch.encode()); time.sleep(0.004)
s.write(b"\n")
buf, t = b"", time.time()
while time.time() - t < 120:
    d = s.read(4096)
    if d: buf += d; log.write(d)
    if b"Restarting system" in buf or b"BurnIn" in buf or b"nsboot" in buf.lower() or time.time() - t > 5:
        s.write(b"\x1b")
    if b"U-Boot 2008" in buf:
        for _ in range(10): s.write(b"\x03"); time.sleep(0.05)
        time.sleep(1); s.write(b"\x03"); time.sleep(0.3); buf += s.read(4096)
        if buf.rstrip().endswith(b"=>") or b"=> " in buf[-200:]: break
print(buf.decode(errors="replace")[-1500:])
