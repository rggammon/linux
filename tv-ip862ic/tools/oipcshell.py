"""Serial shell helper for an OpenIPC RAM boot on the camera (115200 8N1).

    from oipcshell import Shell
    sh = Shell('COM10', logfile)      # logs in if needed using the password file
    print(sh.run('dmesg | tail'))

The root password lives in %TEMP%\\openipc-ramboot-pw.txt (a throwaway for
a RAM-only system). On a first login it is generated and set.
"""
import os
import re
import secrets
import string
import time

import serial

PWFILE = os.path.join(os.environ.get("TEMP", "."), "openipc-ramboot-pw.txt")
PROMPT = re.compile(rb"root@openipc-gm8126:[^\n]*# ?$")


class Shell:
    def __init__(self, port, logfile):
        self.s = serial.Serial(port, 115200, timeout=0.2)
        self.log = open(logfile, "ab")
        self._login()
        self.run("stty -echo 2>/dev/null; cd /", 10)

    def _read(self, until, timeout):
        buf = b""
        end = time.time() + timeout
        while time.time() < end:
            d = self.s.read(8192)
            if d:
                buf += d
                self.log.write(d)
                self.log.flush()
                if any(re.search(u, buf) for u in until):
                    break
        return buf

    def _login(self):
        self.s.write(b"\r")
        out = self._read([rb"login: $", PROMPT], 5)
        if PROMPT.search(out):
            return
        self.s.write(b"root\r")
        out = self._read([rb"New password:", rb"Password:", PROMPT], 15)
        if b"New password:" in out:
            pw = "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(14))
            open(PWFILE, "w").write(pw)
            self.s.write(pw.encode() + b"\r")
            self._read([rb"Retype password:"], 10)
            self.s.write(pw.encode() + b"\r")
            self._read([PROMPT], 30)
        elif b"Password:" in out:
            self.s.write(open(PWFILE).read().strip().encode() + b"\r")
            self._read([PROMPT], 20)

    def run(self, cmd, timeout=60):
        mark = f"__END{int(time.time() * 1000)}__"
        # The GM8126 UART drops input when a whole line arrives at once; pace it.
        data = (cmd + f"; echo {mark}\r").encode()
        for i in range(0, len(data), 8):
            self.s.write(data[i:i + 8])
            self.s.flush()
            time.sleep(0.01)
        buf = self._read([(mark + r"\r?\n").encode()], timeout)
        lines = buf.decode(errors="replace").replace("\r", "").split("\n")
        keep = [l for l in lines if mark not in l and not re.match(r"^root@openipc-gm8126:.*# ?$", l)]
        return "\n".join(keep).strip("\n")

    def close(self):
        self.s.close()
