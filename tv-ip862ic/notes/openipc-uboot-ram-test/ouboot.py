"""Run OpenIPC's GM8126 U-Boot from RAM via the vendor U-Boot (no flash writes).

Expects the camera at the vendor U-Boot prompt (38400). Switches that session
to 115200 (not saved), loads u-boot-safe.srec to DDR 0, checks its CRC, runs
it, stops at its prompt and runs read-only commands.
"""
import io
import sys
import time
import zlib

import serial

PORT = "COM10"
SREC = "u-boot-safe.srec"
BIN = "u-boot-safe.bin"
LOG = open("ouboot-run.log", "ab")
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")


def rd(s, t):
    buf, end = b"", time.time() + t
    while time.time() < end:
        d = s.read(4096)
        if d:
            buf += d
            LOG.write(d)
            LOG.flush()
    return buf


def until(s, marker, t):
    buf, end = b"", time.time() + t
    while time.time() < end:
        d = s.read(4096)
        if d:
            buf += d
            LOG.write(d)
            LOG.flush()
            if marker in buf:
                break
    return buf


def typ(s, line, prompt=b"=> ", t=10, ctrlc=True):
    if ctrlc:
        s.write(b"\x03")
        rd(s, 0.3)
    for ch in line:
        s.write(ch.encode())
        time.sleep(0.003)
    s.write(b"\r")
    out = until(s, prompt, t)
    return out.decode(errors="replace").replace("\r", "")


def main():
    data = open(BIN, "rb").read()
    crc = zlib.crc32(data) & 0xFFFFFFFF
    # the vendor U-Boot's "setenv baudrate N" gives N/6 on the wire: the
    # session was switched with "115200", so it runs at 19200
    s = serial.Serial(PORT, int(sys.argv[1]) if len(sys.argv) > 1 else 38400,
                      timeout=0.05)
    print(typ(s, "version"))

    s.write(b"\x03")
    rd(s, 0.3)
    for ch in "loads":
        s.write(ch.encode())
        time.sleep(0.003)
    s.write(b"\r")
    rd(s, 0.5)
    t0 = time.time()
    lines = open(SREC, "rb").read().splitlines()
    for i, line in enumerate(lines):
        s.write(line + b"\r\n")
        s.flush()
        time.sleep(0.004)
        if i % 500 == 0:
            rd(s, 0.01)
            print(f"  {i}/{len(lines)}", flush=True)
    print(until(s, b"=> ", 30).decode(errors="replace"), f"({time.time()-t0:.0f}s)")
    out = typ(s, "crc32 0 0x%x" % len(data))
    print(out, "local %08x" % crc)
    if ("%08x" % crc) not in out:
        sys.exit("CRC mismatch, not running it")

    for ch in "go 0":
        s.write(ch.encode())
        time.sleep(0.003)
    s.write(b"\r")
    s.flush()
    time.sleep(0.3)
    # OpenIPC's U-Boot sets divisor 1: 30 MHz / 16 / 16 = 117187 baud
    s.baudrate = 115200
    # stop autoboot anyway (bootcmd is renamed; Ctrl-C is the stop key)
    buf, end = b"", time.time() + 15
    while time.time() < end:
        s.write(b"\x03")
        d = s.read(4096)
        if d:
            buf += d
            LOG.write(d)
        if b"OpenIPC # " in buf and time.time() > end - 12:
            break
        time.sleep(0.05)
    buf += rd(s, 1.0)
    print(buf.decode(errors="replace"))
    for c in ["version", "bdinfo", "printenv bootargs mtdparts osmem gmmem totalmem bootfail",
              "sf probe 0", "sf read 0x2000000 0 0x100", "md.b 0x2000000 0x10",
              "sf read 0x2000000 0xd6000 0x10", "md.b 0x2000000 0x10"]:
        print("=====", c)
        print(typ(s, c, prompt=b"OpenIPC # ", t=20))
    s.close()


if __name__ == "__main__":
    main()
