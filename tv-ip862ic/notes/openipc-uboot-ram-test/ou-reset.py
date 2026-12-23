import serial, time
from ouboot import LOG
s = serial.Serial("COM10", 115200, timeout=0.05)
s.write(b"\x03"); time.sleep(0.3); s.read(4096)
for ch in "reset": s.write(ch.encode()); time.sleep(0.003)
s.write(b"\r"); time.sleep(0.5); print(s.read(4096).decode(errors="replace"))
s.baudrate = 38400
buf, end = b"", time.time() + 150
while time.time() < end:
    d = s.read(4096)
    if d: buf += d; LOG.write(d)
    if b"Please press Enter" in buf or b"login" in buf or buf.rstrip().endswith(b"#") and b"rc.local" in buf:
        break
t = buf.decode(errors="replace")
print(t[:600]); print("..."); print(t[-400:])
