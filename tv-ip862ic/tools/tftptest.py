"""Lab smoke test: stock -> reboot -> catch OpenIPC U-Boot -> TFTP from this host -> back to stock."""
import os, sys, time, zlib

import serial

PORT = os.environ.get("CAM_PORT", "/dev/serial/by-id/usb-FTDI_FT232R_USB_UART_A9842D9U-if00-port0")
TFTP_DIR = os.environ.get("TFTP_DIR", "/srv/tftp")
LOG_DIR = os.path.expanduser(os.environ.get("CAM_LOGS", "~/camlogs"))
SERVER = sys.argv[1] if len(sys.argv) > 1 else "192.168.50.217"
FILE = "uImage.gm8126-base"
os.makedirs(LOG_DIR, exist_ok=True)
log = open(os.path.join(LOG_DIR, time.strftime("tftptest-%Y%m%d-%H%M%S.log")), "ab")
s = serial.Serial(PORT, 38400, timeout=0.05)

def rd(sec, until=None):
    b, e = b"", time.time() + sec
    while time.time() < e:
        d = s.read(4096)
        if d:
            b += d; log.write(d); log.flush()
        if until and until in b:
            break
    return b

def ucmd(line, t=5):
    s.reset_input_buffer()
    for ch in line.encode():
        s.write(bytes([ch])); time.sleep(0.003)
    s.write(b"\r")
    return rd(t, b"OpenIPC # ").decode("ascii", "replace")

s.write(b"\r")
if b"#" not in rd(2, b"#"):
    sys.exit("no stock shell prompt at 38400")
s.write(b"reboot\r"); time.sleep(0.3)
s.baudrate = 115200
if b"Hit Ctrl-C" not in rd(120, b"Hit Ctrl-C"):
    sys.exit("U-Boot autoboot banner not seen")
b, e = b"", time.time() + 4
while time.time() < e and b"OpenIPC # " not in b:
    s.write(b"\x03"); time.sleep(0.05); b += rd(0.05)
if b"OpenIPC # " not in b:
    sys.exit("could not catch U-Boot")
print("caught U-Boot")
print(ucmd(f"setenv serverip {SERVER}"))
print(ucmd("printenv ipaddr serverip"))
out = ucmd(f"tftp 0x2000000 {FILE}", 60)
print(out[-400:])
want = zlib.crc32(open(os.path.join(TFTP_DIR, FILE), "rb").read()) & 0xffffffff
out = ucmd("crc32 0x2000000 ${filesize}", 10)
print(out.strip()[-120:])
print("expected crc32 %08x -> %s" % (want, "MATCH" if f"{want:08x}" in out else "MISMATCH"))
print("returning to stock (run boot_vendor)")
for ch in b"run boot_vendor\r":
    s.write(bytes([ch])); time.sleep(0.003)
time.sleep(1.5); s.baudrate = 38400
ok = rd(120, b"Startting network")
print("stock booting" if b"Startting network" in ok else "stock boot marker not seen (check log)")
