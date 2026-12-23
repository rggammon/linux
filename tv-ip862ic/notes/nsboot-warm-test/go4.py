import time
from ubootcon import Console
c = Console("COM10", log="test4-go.log")
c.s.write(b"\x03"); c.drain(0.4)
for ch in "go 0x94300000": c.s.write(ch.encode()); time.sleep(0.002)
c.s.write(b"\r")
end = time.time() + 180; buf = b""; last = time.time()
while time.time() < end:
    d = c._read(0.2)
    if d:
        buf += d; last = time.time()
        sys_out = d.decode(errors="replace")
        print(sys_out, end="", flush=True)
    elif b"login" in buf and time.time() - last > 15:
        break
c.close()


