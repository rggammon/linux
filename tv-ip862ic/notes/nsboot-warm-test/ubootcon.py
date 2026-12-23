import re
import sys
import time

import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM10"
PROMPT = b"=> "


class Console:
    def __init__(self, port=PORT, baud=38400, log=None):
        self.s = serial.Serial(port, baud, timeout=0.2)
        self.log = open(log, "ab") if log else None

    def _read(self, t):
        d = self.s.read(4096)
        if d and self.log:
            self.log.write(d)
            self.log.flush()
        return d

    def read_until(self, marker, timeout):
        buf, end = b"", time.time() + timeout
        while time.time() < end:
            buf += self._read(0.2)
            if marker in buf:
                return buf
        return buf

    def drain(self, quiet=0.5):
        buf, last = b"", time.time()
        while time.time() - last < quiet:
            d = self._read(0.2)
            if d:
                buf += d
                last = time.time()
        return buf

    def cmd(self, line, timeout=10):
        # Ctrl-C clears the line without running anything (a bare Enter would
        # repeat the last command)
        self.s.write(b"\x03")
        self.drain(0.4)
        # U-Boot echoes; send slowly enough for its 256-byte line buffer
        for ch in line:
            self.s.write(ch.encode())
            time.sleep(0.002)
        self.s.write(b"\r")
        out = self.read_until(PROMPT, timeout)
        text = out.decode(errors="replace").replace("\r", "")
        text = text.split("\n", 1)[1] if "\n" in text else text
        return text.rsplit("=> ", 1)[0].strip()

    def close(self):
        self.s.close()
        if self.log:
            self.log.close()
