"""RAM-boot an OpenIPC kernel on the TV-IP862IC over serial + TFTP.

    python ramboot.py <kernel-uImage> <logfile> [--from-openipc|--from-stock] [--grep k1,k2]

Expects the vendor U-Boot prompt on COM10 at 38400. With --from-openipc (a
running OpenIPC RAM boot) or --from-stock (stock firmware, rebooted via its
web CGI) the camera is rebooted and stopped at the BurnIn menu with ESC. Sets a temporary env (never saveenv), loads <kernel-uImage> and
rootfs.cpio.uImage from the TFTP server (tftp-serve.py on 192.168.50.70),
runs bootm and captures the boot log at 115200 until the login prompt.
"""
import argparse
import subprocess
import sys
import time

import serial

PORT = "COM10"
ENV = [
    "setenv ipaddr 192.168.50.6",
    "setenv serverip 192.168.50.70",
    "setenv netmask 255.255.255.0",
    "setenv initrd_high 0xffffffff",
    "setenv bootargs mem=128M console=ttyS0,115200 root=/dev/ram0 mtdparts=nor-flash:-(vendor)ro",
]


def uboot(log, cmd, timeout=10):
    r = subprocess.run([sys.executable, "serialcon.py", PORT, "38400", log, cmd, str(timeout)],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    return r.stdout


def stop_at_uboot(log, source):
    if source == "openipc":
        from oipcshell import Shell
        sh = Shell(PORT, log)
        sh.s.write(b"reboot\r")
        time.sleep(0.5)
        sh.close()
    else:
        import camlib
        camlib.http_opener().open(f"http://{camlib.CAM_IP}/config/system_reboot.cgi?reboot=go",
                                  timeout=15).read()
    with serial.Serial(PORT, 38400, timeout=0.02) as s, open(log, "ab") as f:
        buf, last, end = b"", 0.0, time.time() + 120
        while time.time() < end and not buf.rstrip().endswith(b"=>"):
            d = s.read(4096)
            if d:
                buf += d
                f.write(d)
            if time.time() - last > 0.05:
                s.write(b" " if b"Hit any key" in buf or b"autoboot" in buf else b"\x1b")
                last = time.time()
        time.sleep(1)
        s.write(b"\x03")
        time.sleep(0.5)
        s.write(b"\r")
        time.sleep(1)
        s.read(8192)


def load(a):
    for c in ENV:
        uboot(a.log, c)
    env = uboot(a.log, "printenv ipaddr serverip initrd_high")
    if "ipaddr=192.168.50.6" not in env or "initrd_high=0xffffffff" not in env:
        sys.exit("env not set:\n" + env)
    for c in (f"tftp 0x02000000 {a.kernel}", "tftp 0x03000000 rootfs.cpio.uImage"):
        out = uboot(a.log, c, 180)
        if "Bytes transferred" not in out:
            sys.exit(f"{c} failed:\n{out[-500:]}")
        print(c, "ok", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("kernel")
    ap.add_argument("log")
    ap.add_argument("--from-openipc", action="store_true")
    ap.add_argument("--from-stock", action="store_true",
                    help="reboot stock firmware via its web CGI, then stop at U-Boot")
    ap.add_argument("--grep", default="mmc,moxart,login,linux version")
    ap.add_argument("--boot-only", action="store_true", help="images already loaded; just bootm")
    a = ap.parse_args()

    if a.from_openipc or a.from_stock:
        stop_at_uboot(a.log, "openipc" if a.from_openipc else "stock")
    if not a.boot_only:
        load(a)

    with open(a.log, "ab") as f:
        with serial.Serial(PORT, 38400, timeout=0.2) as s:
            for ch in b"bootm 0x02000000 0x03000000\r":
                s.write(bytes([ch]))
                time.sleep(0.003)
            buf, end = b"", time.time() + 90
            while time.time() < end and b"Starting kernel" not in buf:
                d = s.read(4096)
                buf += d
                f.write(d)
        with serial.Serial(PORT, 115200, timeout=0.2) as s:
            buf, end = b"", time.time() + 240
            while time.time() < end and b"login:" not in buf:
                d = s.read(4096)
                buf += d
                f.write(d)
            time.sleep(5)
            buf += s.read(8192)
    keys = [k.strip().lower() for k in a.grep.split(",")]
    for line in buf.decode("utf-8", "replace").splitlines():
        if any(k in line.lower() for k in keys):
            print(line)


if __name__ == "__main__":
    main()
