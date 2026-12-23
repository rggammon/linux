"""Serial shell helper for an OpenIPC RAM boot on the camera (115200 8N1).

    from oipcshell import Shell
    sh = Shell(port, logfile)        # logs in if needed using the password file
    print(sh.run('dmesg | tail'))

CAM_RAM_PASSWORD overrides the password file (default:
~/camlogs/openipc-ramboot-pw.txt). This is a throwaway for a RAM-only system.
"""
import os
import re
import secrets
import string
import time

import serial

PWFILE = os.path.expanduser(os.environ.get(
    "CAM_RAM_PASSWORD",
    os.path.join(os.environ.get("CAM_LOGS", "~/camlogs"), "openipc-ramboot-pw.txt"),
))
PROMPT = re.compile(rb"root@openipc-gm8126:[^\n]*# ?$")


class Shell:
    def __init__(self, port, logfile, *, connection=None, login=True):
        self.s = connection if connection is not None else serial.Serial(
            port, 115200, timeout=0.05, exclusive=True)
        self.log = open(logfile, "ab")
        if login:
            self.login()

    def _read(self, until, timeout, *, record=True):
        buf = b""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            d = self.s.read(8192)
            if d:
                buf += d
                if record:
                    self.log.write(d)
                    self.log.flush()
                if any(re.search(u, buf) for u in until):
                    return buf
        raise TimeoutError(f"serial timeout after {timeout}s")

    def send(self, line):
        # The GM8126 UART drops input when a whole line arrives at once.
        data = (line + "\r").encode()
        for i in range(0, len(data), 8):
            self.s.write(data[i:i + 8])
            self.s.flush()
            time.sleep(0.01)

    def login(self):
        self._login()
        self.run("stty -echo; cd /", 10)

    def _login(self):
        self.s.write(b"\r")
        out = self._read([rb"login: *$", PROMPT], 15)
        if PROMPT.search(out):
            return
        self.send("root")
        out = self._read([rb"New password:", rb"Password:", PROMPT], 15)
        if b"New password:" in out:
            pw = "".join(secrets.choice(string.ascii_letters + string.digits) for _ in range(20))
            os.makedirs(os.path.dirname(os.path.abspath(PWFILE)), mode=0o700, exist_ok=True)
            fd = os.open(PWFILE, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            os.fchmod(fd, 0o600)
            with os.fdopen(fd, "w") as f:
                f.write(pw)
            self.send(pw)
            self._read([rb"Retype password:"], 10, record=False)
            self.send(pw)
            self._read([PROMPT], 30, record=False)
        elif b"Password:" in out:
            with open(PWFILE) as f:
                self.send(f.read().strip())
            self._read([PROMPT], 20, record=False)

    def run(self, cmd, timeout=60):
        mark = "__END" + secrets.token_hex(8) + "__"
        # Keep the literal completion marker out of the echoed input.
        self.send(cmd + f"; printf '\\n%s%s:%s\\n' '{mark[:8]}' '{mark[8:]}' \"$?\"")
        pattern = re.compile(rb"\r?\n" + mark.encode() + rb":([0-9]+)\r?\n")
        buf = self._read([pattern], timeout)
        match = pattern.search(buf)
        lines = buf.decode(errors="replace").replace("\r", "").split("\n")
        keep = [l for l in lines if mark not in l and not re.match(r"^root@openipc-gm8126:.*# ?$", l)]
        output = "\n".join(keep).strip("\n")
        if int(match.group(1)):
            raise RuntimeError(f"camera command failed ({match.group(1).decode()}): {cmd}\n{output}")
        return output

    def close(self):
        self.s.close()
        self.log.close()
