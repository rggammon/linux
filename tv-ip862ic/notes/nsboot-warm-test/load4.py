import time, zlib, sys
from ubootcon import Console
c = Console("COM10", log="test4.log")
print(c.cmd("version", 5))
data = open("nsboot4.bin","rb").read()
print("local crc %08x len %x" % (zlib.crc32(data) & 0xffffffff, len(data)))
c.s.write(b"\x03"); c.drain(0.4)
for ch in "loads": c.s.write(ch.encode()); time.sleep(0.002)
c.s.write(b"\r"); time.sleep(0.5); c.drain(0.3)
for line in open("nsboot4.srec","rb").read().splitlines():
    c.s.write(line + b"\r\n"); time.sleep(0.03)
out = c.read_until(b"=> ", 10)
print(out.decode(errors="replace"))
print(c.cmd("crc32 0x94300000 0x%x" % len(data), 10))
c.close()


