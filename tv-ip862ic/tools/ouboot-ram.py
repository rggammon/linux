"""Run an OpenIPC GM8126 U-Boot build from RAM via the vendor U-Boot (no flash writes).

    python ouboot-ram.py <u-boot.bin> <logfile> [--from-stock] [--cmd C]... [--boot C]
                         [--boot-baud N] [--boot-secs S]

Loads <u-boot.bin> (its link address is 0) over TFTP from the vendor U-Boot
(tftp-serve.py on 192.168.50.70 must serve it), checks its CRC, enters it with
"go 0", stops its autoboot and runs each --cmd at its prompt. --boot runs last
and is not expected to return: the console is then captured at --boot-baud.

Never runs saveenv: this U-Boot's environment offset (0x40000) holds the
vendor BurnIn here.
"""
import argparse
import os
import sys
import time
import zlib

import serial

from ramboot import PORT, stop_at_uboot, uboot

VENDOR_ENV = [
    "setenv ipaddr 192.168.50.6",
    "setenv serverip 192.168.50.70",
    "setenv netmask 255.255.255.0",
]
OPENIPC_ENV = [
    "setenv ipaddr 192.168.50.6",
    "setenv serverip 192.168.50.70",
    "setenv netmask 255.255.255.0",
    "setenv gatewayip 192.168.50.1",
]
PROMPT = b"OpenIPC # "


class Con:
    def __init__(self, log):
        self.s = serial.Serial(PORT, 115200, timeout=0.05)
        self.log = open(log, "ab")

    def read(self, t, until=None):
        buf, end = b"", time.time() + t
        while time.time() < end:
            d = self.s.read(4096)
            if d:
                buf += d
                self.log.write(d)
                self.log.flush()
                if until and until in buf:
                    break
        return buf

    def cmd(self, line, t=30):
        if "saveenv" in line:
            sys.exit("refusing saveenv")
        self.s.write(b"\x03")
        self.read(0.3)
        for ch in line.encode():
            self.s.write(bytes([ch]))
            time.sleep(0.003)
        self.s.write(b"\r")
        return self.read(t, PROMPT).decode("utf-8", "replace").replace("\r", "")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image")
    ap.add_argument("log")
    ap.add_argument("--from-stock", action="store_true")
    ap.add_argument("--from-openipc", action="store_true")
    ap.add_argument("--vendor-cmd", action="append", default=[],
                    help="vendor U-Boot command run after the load, before go 0")
    ap.add_argument("--cmd", action="append", default=[])
    ap.add_argument("--boot")
    ap.add_argument("--boot-baud", type=int, default=115200)
    ap.add_argument("--boot-secs", type=int, default=150)
    a = ap.parse_args()

    data = open(a.image, "rb").read()
    crc = "%08x" % (zlib.crc32(data) & 0xFFFFFFFF)
    name = os.path.basename(a.image)

    if a.from_stock or a.from_openipc:
        stop_at_uboot(a.log, "openipc" if a.from_openipc else "stock")
    for c in VENDOR_ENV:
        uboot(a.log, c)
    out = uboot(a.log, f"tftp 0x0 {name}", 120)
    if "Bytes transferred" not in out:
        sys.exit("tftp failed:\n" + out[-400:])
    out = uboot(a.log, "crc32 0 0x%x" % len(data), 60)
    if crc not in out:
        sys.exit(f"CRC mismatch (local {crc}):\n{out[-300:]}")
    print(f"loaded {name}, crc {crc}", flush=True)
    for vc in a.vendor_cmd:
        if "saveenv" in vc or "sf " in vc:
            sys.exit("refusing a flash-writing vendor command")
        print(f"vendor: {vc}", uboot(a.log, vc).strip().splitlines()[-1:], flush=True)

    with serial.Serial(PORT, 38400, timeout=0.05) as s:
        for ch in b"go 0\r":
            s.write(bytes([ch]))
            time.sleep(0.003)
        s.flush()
        time.sleep(0.2)
    c = Con(a.log)
    buf, end = b"", time.time() + 15
    while time.time() < end and PROMPT not in buf:
        c.s.write(b"\x03")
        buf += c.read(0.1)
    buf += c.read(0.5)
    print(buf.decode("utf-8", "replace").replace("\r", ""), flush=True)
    if PROMPT not in buf:
        sys.exit("no OpenIPC prompt")

    for line in OPENIPC_ENV + a.cmd:
        print(f"===== {line}\n" + c.cmd(line), flush=True)

    if a.boot:
        print(f"===== {a.boot} (console at {a.boot_baud})", flush=True)
        for ch in a.boot.encode():
            c.s.write(bytes([ch]))
            time.sleep(0.003)
        c.s.write(b"\r")
        out = c.read(3)
        if a.boot_baud != 115200:
            c.s.baudrate = a.boot_baud
        out += c.read(a.boot_secs, b"login:")
        print(out.decode("utf-8", "replace").replace("\r", "")[-6000:], flush=True)


if __name__ == "__main__":
    main()
