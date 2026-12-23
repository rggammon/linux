import re
import socket
import time

from camlib import CAM_IP, secrets

PROMPT = b"__CAMPROMPT__# "


class CamTelnet:
    def __init__(self):
        sec = secrets()
        self.s = socket.create_connection((CAM_IP, 23), timeout=10)
        self.buf = b""
        self._read_until(b"login: ", 10)
        self._send(sec["TRENDNET_TELNET_USER"].encode() + b"\r\n")
        out = self._read_until_any([b"assword: ", b"# ", b"$ "], 10)
        if out.endswith(b"assword: "):
            self._send(sec["TRENDNET_TELNET_PASSWORD"].encode() + b"\r\n")
            out = self._read_until_any([b"# ", b"$ ", b"incorrect", b"login: "], 15)
            if out.endswith((b"incorrect", b"login: ")):
                raise RuntimeError("telnet login failed")
        self._send(b"PS1='" + PROMPT + b"'; stty -echo 2>/dev/null\r\n")
        self._read_until(PROMPT, 10)
        self._read_until(PROMPT, 3, ignore_timeout=True)

    def _send(self, data):
        self.s.sendall(data)

    def _recv(self, timeout):
        self.s.settimeout(timeout)
        d = self.s.recv(1 << 16)
        if not d:
            raise EOFError
        out = bytearray()
        i = 0
        while i < len(d):
            if d[i] == 255 and i + 1 < len(d):
                cmd = d[i + 1]
                if cmd in (251, 252, 253, 254) and i + 2 < len(d):
                    opt = d[i + 2]
                    reply = 254 if cmd in (251, 252) else 252
                    self.s.sendall(bytes([255, reply, opt]))
                    i += 3
                    continue
                if cmd == 255:
                    out.append(255)
                i += 2
                continue
            out.append(d[i])
            i += 1
        return bytes(out)

    def _read_until_any(self, markers, timeout, ignore_timeout=False):
        end = time.time() + timeout
        while True:
            for m in markers:
                idx = self.buf.find(m)
                if idx >= 0:
                    out = self.buf[: idx + len(m)]
                    self.buf = self.buf[idx + len(m):]
                    return out
            remaining = end - time.time()
            if remaining <= 0:
                if ignore_timeout:
                    out, self.buf = self.buf, b""
                    return out
                raise TimeoutError(f"waiting for {markers!r}; tail={self.buf[-200:]!r}")
            try:
                self.buf += self._recv(min(remaining, 5))
            except socket.timeout:
                continue

    def _read_until(self, marker, timeout, ignore_timeout=False):
        return self._read_until_any([marker], timeout, ignore_timeout)

    def run(self, cmd, timeout=30):
        self._send(cmd.encode() + b"\r\n")
        out = self._read_until(PROMPT, timeout)[: -len(PROMPT)]
        text = out.replace(b"\r", b"")
        lines = text.split(b"\n")
        if lines and lines[0].strip() == cmd.encode().strip():
            lines = lines[1:]
        return b"\n".join(lines).decode(errors="replace").strip()

    def run_bytes(self, cmd, timeout=600):
        self._send(cmd.encode() + b"\r\n")
        return self._read_until(PROMPT, timeout)[: -len(PROMPT)]

    def close(self):
        try:
            self._send(b"exit\r\n")
        finally:
            self.s.close()
