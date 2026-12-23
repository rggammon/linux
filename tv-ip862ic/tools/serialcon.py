"""Drive the TV-IP862IC serial console from a script.

Usage (one command per call):
    python serialcon.py <port> <baud> <logfile> "<command>" [timeout] [prompt]

Sends <command> followed by CR, then reads until <prompt> (default "=> ", the
vendor U-Boot prompt) or <timeout> seconds. Everything read is printed and
appended to <logfile>. An empty command just sends CR.
"""
import sys
import time

import serial


def main(port, baud, logfile, cmd, timeout=20.0, prompt="=> "):
    with serial.Serial(port, int(baud), timeout=0.2) as s, open(logfile, "ab") as log:
        s.reset_input_buffer()
        for ch in cmd.encode() + b"\r":
            s.write(bytes([ch]))
            time.sleep(0.003)
        buf = b""
        end = time.time() + float(timeout)
        while time.time() < end:
            d = s.read(4096)
            if d:
                buf += d
                log.write(d)
                log.flush()
                if prompt and buf.rstrip(b"\r\n").endswith(prompt.rstrip().encode()) and len(buf) > len(cmd):
                    break
        sys.stdout.write(buf.decode(errors="replace"))


if __name__ == "__main__":
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    main(*sys.argv[1:5], *(sys.argv[5:7]))
