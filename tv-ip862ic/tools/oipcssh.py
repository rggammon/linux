"""SSH helper for an OpenIPC RAM boot on the camera (more reliable than serial).

    from oipcssh import Cam
    cam = Cam('192.168.50.97')
    print(cam.run('dmesg | tail'))

Uses the throwaway root password in %TEMP%\\openipc-ramboot-pw.txt (set by
oipcshell.py on first serial login).
"""
import os
import sys

import paramiko

PWFILE = os.path.join(os.environ.get("TEMP", "."), "openipc-ramboot-pw.txt")


class Cam:
    def __init__(self, host):
        self.c = paramiko.SSHClient()
        self.c.set_missing_host_key_policy(paramiko.AutoAddPolicy())
        self.c.connect(host, username="root", password=open(PWFILE).read().strip(),
                       look_for_keys=False, allow_agent=False, timeout=15)

    def run(self, cmd, timeout=60):
        _, out, err = self.c.exec_command(cmd, timeout=timeout)
        return (out.read() + err.read()).decode(errors="replace").rstrip()

    def put(self, path, data, mode="755"):
        """Write data to path (dropbear has no SFTP, so stream it to cat)."""
        stdin, out, err = self.c.exec_command(f"cat > {path} && chmod {mode} {path}")
        stdin.write(data)
        stdin.channel.shutdown_write()
        return (out.read() + err.read()).decode(errors="replace").rstrip()


if __name__ == "__main__":
    print(Cam(sys.argv[1]).run(" ".join(sys.argv[2:])))
