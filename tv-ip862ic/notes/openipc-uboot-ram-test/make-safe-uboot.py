"""Extract U-Boot from OpenIPC's u-boot-gm8126-nor.bin and defuse its default
environment for a RAM-only run: bootcmd, altbootcmd and fwupd are renamed
(last letter -> X), so autoboot has nothing to run and nothing fetches and
writes firmware. Same length, so nothing else moves.

  make-safe-uboot.py u-boot-gm8126-nor.bin u-boot-safe.bin
"""
import hashlib
import re
import struct
import sys

d = open(sys.argv[1], "rb").read()
magic, _, size = struct.unpack_from("<III", d, 0x8000)
assert magic == 0x805A474D, hex(magic)
body = bytearray(d[0x8100:0x8100 + size])
i = body.find(b"\0bootcmd=run bootflash\0")
assert i > 0, "default environment not found"
start = body.rfind(b"\0\0", 0, i) + 2
end = body.find(b"\0\0", i) + 1
env = bytes(body[start:end])
for key in (b"bootcmd", b"altbootcmd", b"fwupd", b"preboot"):
    for m in re.finditer(b"\0" + key + b"=", env):
        off = start + m.start() + 1 + len(key) - 1
        body[off] = ord("X")
        print("renamed", key.decode(), "at", hex(off))
open(sys.argv[2], "wb").write(body)
print(hex(len(body)), hashlib.md5(body).hexdigest())
