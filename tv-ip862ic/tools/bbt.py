#!/usr/bin/env python3
"""Build -> RAM boot -> test -> stock. No persistent U-Boot changes."""
import argparse
import hashlib
import ipaddress
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import time
import urllib.error
import urllib.request

import serial

from oipcshell import PROMPT, Shell

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parents[1]
BUILD_TREE = "/mnt/scratch/geoduck-tmp/oipc-linux"
UBOOT = re.compile(rb"(?:^|\n)OpenIPC # *$")
STOCK = re.compile(rb"(?:^|\n)# *$")
LOGIN = re.compile(rb"login: *$")

def command(args, **kwargs):
    return subprocess.check_output(args, text=True, **kwargs).strip()


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def stage(args, logdir):
    head = command(["git", "-C", str(REPO), "rev-parse", "HEAD"])
    if command(["git", "-C", str(REPO), "status", "--porcelain", "--untracked-files=no"]):
        raise RuntimeError("Commit tracked changes on the build host and pull before running")
    manifest_path = args.tftp_dir / "bbt-manifest.json"
    if not args.no_build:
        remote = f"cd {BUILD_TREE} && sh tv-ip862ic/tools/bbt-build.sh {shlex.quote(head)}"
        with (logdir / "build.log").open("w") as log:
            result = command(["ssh", args.build_host, remote], stderr=log)
        manifest = json.loads(result)
    else:
        manifest = json.loads(manifest_path.read_text())
    if manifest["head"] != head:
        raise RuntimeError("Staged build is not from this branch HEAD; run without --no-build")
    expected_names = {f"uImage.gm8126-bbt-{head}", f"modules-bbt-{head}.tgz"}
    if set(manifest["files"]) != expected_names:
        raise RuntimeError("Unexpected files in build manifest")
    if not args.no_build:
        for name in manifest["files"]:
            subprocess.run(["scp", f'{args.build_host}:{manifest["directory"]}/{name}',
                            str(args.tftp_dir / name)], check=True)
    for name, digest in manifest["files"].items():
        if sha256(args.tftp_dir / name) != digest:
            raise RuntimeError(f"SHA256 mismatch: {name}")
        (args.tftp_dir / name).chmod(0o644)
    rootfs_digest = sha256(args.tftp_dir / "rootfs.cpio.uImage")
    if args.no_build and manifest["rootfs_sha256"] != rootfs_digest:
        raise RuntimeError("Initramfs SHA256 changed since staging")
    manifest["rootfs_sha256"] = rootfs_digest
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    (logdir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    sums = "".join(f"{digest}  {name}\n" for name, digest in manifest["files"].items())
    sums += f'{manifest["rootfs_sha256"]}  rootfs.cpio.uImage\n'
    (args.tftp_dir / "bbt-SHA256SUMS").write_text(sums)
    (args.tftp_dir / "bbt-SHA256SUMS").chmod(0o644)
    test_name = f"bbt-test-{head}.sh"
    test_data = args.test.read_bytes()
    (args.tftp_dir / test_name).write_bytes(test_data)
    (args.tftp_dir / test_name).chmod(0o644)
    print(f'Build {head[:12]}, release {manifest["release"]}; SHA256 verified', flush=True)
    return manifest, test_name, hashlib.sha256(test_data).hexdigest()


class Camera:
    def __init__(self, args, logdir):
        self.args = args
        self.logdir = logdir
        self.shell = Shell(args.port, logdir / "console.log", login=False)
        self.state = None
        self.watchdog_pid = None

    def read(self, patterns, timeout):
        return self.shell._read(patterns, timeout)

    def probe(self, baud, timeout=3):
        self.shell.s.baudrate = baud
        self.shell.s.write(b"\x03\r")
        try:
            return self.read([UBOOT, STOCK, PROMPT, LOGIN, b"Hit Ctrl-C"], timeout)
        except TimeoutError:
            return b""

    def catch_uboot(self, banner_seen=False):
        self.shell.s.baudrate = 115200
        if not banner_seen:
            self.read([b"Hit Ctrl-C", UBOOT], 120)
        end = time.monotonic() + 4
        while time.monotonic() < end:
            self.shell.s.write(b"\x03")
            try:
                self.read([UBOOT], 0.15)
                self.state = "uboot"
                return
            except TimeoutError:
                continue
        raise TimeoutError("Could not interrupt U-Boot")

    def ucmd(self, line, timeout=10):
        self.shell.send(line)
        out = self.read([UBOOT], timeout).decode(errors="replace")
        if re.search(r"Unknown command|## Error|Can't|Failed|ERROR", out):
            raise RuntimeError(f"U-Boot command failed: {line}\n{out}")
        return out

    def check_sd(self):
        mounts = self.shell.run("cat /proc/mounts")
        mount = next((line.split()[1] for line in mounts.splitlines()
                      if line.startswith("/dev/mmcblk0p1 ")), None)
        if mount is None:
            present = self.shell.run("if test -b /dev/mmcblk0p1; then echo BBT_SD; fi")
            if not re.search(r"(?m)^BBT_SD$", present):
                return
            mount = "/tmp/bbt-sd"
            self.shell.run("mkdir -p /tmp/bbt-sd")
            self.shell.run("mount -o ro /dev/mmcblk0p1 /tmp/bbt-sd")
        try:
            self.shell.run(f"test ! -e {shlex.quote(mount + '/openipc/BOOT')}")
        finally:
            self.shell.run("umount /dev/mmcblk0p1")

    def get_uboot(self):
        for baud in (115200, 38400):
            out = self.probe(baud)
            if baud == 115200 and b"Hit Ctrl-C" in out:
                self.catch_uboot(banner_seen=True)
                return
            if baud == 115200 and UBOOT.search(out):
                self.state = "uboot"
                return
            if baud == 115200 and (PROMPT.search(out) or LOGIN.search(out)):
                self.state = "openipc"
                self.shell.login()
                self.check_sd()
                self.shell.send("reboot")
                self.catch_uboot()
                return
            if baud == 38400 and STOCK.search(out):
                self.state = "stock"
                self.check_sd()
                self.shell.send("reboot")
                self.catch_uboot()
                return
        if not sys.stdin.isatty():
            raise RuntimeError("Console silent/unrecognized: power-cycle the camera and rerun")
        input("Console silent/unrecognized. Press Enter, then power-cycle the camera: ")
        self.catch_uboot()

    def boot(self, kernel):
        self.ucmd(f"setenv serverip {self.args.server_ip}")
        self.ucmd(f"setenv netfile_kernel {kernel}")
        env = self.ucmd("printenv bootorder netfile_initrd")
        if "bootorder=mmc vendor" not in env or "rootfs.cpio.uImage" not in env:
            raise RuntimeError("Unexpected bootorder/initramfs; inspect console.log")
        self.state = "booting"
        self.shell.send("run boot_net")
        self.read([LOGIN, PROMPT, UBOOT], 240)
        self.shell.login()
        self.state = "openipc"

    def fetch(self, remote, local, digest):
        self.shell.run(f"tftp -g -r {shlex.quote(remote)} -l {shlex.quote(local)} "
                       f"{self.args.server_ip}", 120)
        out = self.shell.run(f"sha256sum {shlex.quote(local)}")
        if not re.search(r"(?m)^" + re.escape(digest) + r"\s", out):
            raise RuntimeError(f"Camera SHA256 mismatch: {remote}")

    def start_watchdog(self):
        self.check_sd()
        timeout = self.args.watchdog
        out = self.shell.run(
            f"busybox watchdog -F -T {timeout} -t 2 /dev/watchdog "
            "</dev/null >/tmp/bbt-watchdog.log 2>&1 & "
            "echo BBT_WATCHDOG_PID:$!")
        match = re.search(r"(?m)^BBT_WATCHDOG_PID:([1-9][0-9]*)$", out)
        if not match:
            raise RuntimeError("Watchdog did not report its PID")
        pid = int(match.group(1))
        self.shell.run(
            f"sleep 1; cat /tmp/bbt-watchdog.log; "
            f"kill -0 {pid} && test ! -s /tmp/bbt-watchdog.log")
        self.watchdog_pid = pid
        print(f"Hardware watchdog armed: {timeout}s, PID {pid}", flush=True)

    def wait_watchdog(self, *, force_vendor=False):
        started = time.monotonic()
        self.shell.s.baudrate = 115200
        self.read([b"Hit Ctrl-C"], self.args.watchdog + 45)
        if force_vendor:
            self.catch_uboot(banner_seen=True)
            self.shell.send("run boot_vendor")
        else:
            # Observe only: default autoboot must restore stock unattended.
            time.sleep(3)
        self.shell.s.baudrate = 38400
        self.read([STOCK], 180)
        self.state = "stock"
        self.watchdog_pid = None
        elapsed = time.monotonic() - started
        print(f"Watchdog reset -> stock shell in {elapsed:.1f}s", flush=True)
        return elapsed

    def expire_watchdog(self):
        if self.watchdog_pid is None:
            raise RuntimeError("Watchdog is not armed")
        self.shell.run(f"kill -STOP {self.watchdog_pid}", 5)
        return self.wait_watchdog()

    def test(self, manifest, test_name, digest):
        if self.args.watchdog_expire:
            release = self.shell.run("uname -r").strip()
            if release != manifest["release"]:
                raise RuntimeError(f'Booted {release}, expected {manifest["release"]}')
            output = self.shell.run("dmesg", 30)
            (self.logdir / "dmesg.log").write_text(output + "\n")
            self.start_watchdog()
            elapsed = self.expire_watchdog()
            (self.logdir / "watchdog.json").write_text(json.dumps({
                "timeout": self.args.watchdog, "reset_to_stock_seconds": elapsed,
                "test_script_run": False, "unattended": True,
            }, indent=2) + "\n")
            return
        try:
            release = self.shell.run("uname -r").strip()
            if release != manifest["release"]:
                raise RuntimeError(f'Booted {release}, expected {manifest["release"]}')
            name = next(n for n in manifest["files"] if n.startswith("modules-"))
            self.fetch(name, "/tmp/bbt-modules.tgz", manifest["files"][name])
            self.shell.run("cd / && gunzip -c /tmp/bbt-modules.tgz | tar x", 60)
            self.shell.run(f"test -s /lib/modules/{shlex.quote(release)}/modules.dep", 60)
            self.fetch(test_name, "/tmp/bbt-test.sh", digest)
            if self.args.watchdog is not None:
                self.start_watchdog()
            print(self.shell.run("sh /tmp/bbt-test.sh", self.args.test_timeout), flush=True)
        finally:
            # Interrupt a timed-out test before trying to collect dmesg.
            self.shell.s.write(b"\x03")
            output = self.shell.run("dmesg", 30)
            (self.logdir / "dmesg.log").write_text(output + "\n")

    def restore_stock(self):
        print("Returning to stock...", flush=True)
        sd_error = None
        if self.watchdog_pid is not None:
            out = self.probe(115200, 3)
            if UBOOT.search(out):
                self.state = "uboot"
                self.watchdog_pid = None
            elif b"Hit Ctrl-C" in out:
                self.catch_uboot(banner_seen=True)
                self.watchdog_pid = None
            elif PROMPT.search(out) or LOGIN.search(out):
                self.shell.login()
                try:
                    self.check_sd()
                except (RuntimeError, TimeoutError) as error:
                    sd_error = error
                    print(f"SD check unavailable before watchdog recovery: {error}",
                          flush=True)
                try:
                    self.shell.run(f"kill -STOP {self.watchdog_pid}", 5)
                except (RuntimeError, TimeoutError) as error:
                    print(f"Watchdog feeder stop unavailable: {error}", flush=True)
                self.wait_watchdog(force_vendor=sd_error is not None)
            else:
                # The failed test may have consumed the reset banner.
                # Listen at stock baud; do not corrupt a healthy RAM shell
                # by probing it at the wrong baud before the SD check.
                self.shell.s.baudrate = 38400
                self.read([STOCK], 180)
                self.state = "stock"
                self.watchdog_pid = None
        # Recover an interrupted transfer or test before identifying the shell.
        self.shell.s.write(b"\x03")
        if self.state not in ("uboot", "stock"):
            out = self.probe(115200, 5)
            if UBOOT.search(out):
                self.state = "uboot"
            elif PROMPT.search(out) or LOGIN.search(out):
                self.state = "openipc"
                self.shell.login()
        if self.state == "openipc":
            try:
                self.check_sd()
            except (RuntimeError, TimeoutError) as error:
                sd_error = error
                print("SD safety check failed; recovering through explicit vendor boot", flush=True)
            self.shell.send("reboot")
            if sd_error:
                self.catch_uboot()
                self.shell.send("run boot_vendor")
            # Allow the kernel to emit its shutdown before switching baud.
            time.sleep(1)
            self.shell.s.baudrate = 38400
            self.read([STOCK], 180)
        elif self.state == "uboot":
            self.shell.send("run boot_vendor")
            time.sleep(1)
            self.shell.s.baudrate = 38400
            self.read([STOCK], 180)
        elif self.state != "stock":
            raise RuntimeError("No recoverable shell; camera may need a power-cycle")
        self.state = "stock"
        end = time.monotonic() + 120
        last_error = "not checked"
        opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
        while time.monotonic() < end:
            ping = subprocess.run(["ping", "-c", "1", "-W", "2", self.args.camera_ip],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                with opener.open(f"http://{self.args.camera_ip}/", timeout=5) as response:
                    if ping.returncode == 0 and response.status == 200:
                        print("Stock confirmed: serial shell, ping, HTTP 200", flush=True)
                        if sd_error:
                            raise RuntimeError(f"Stock restored, but SD safety check failed: {sd_error}")
                        return
                    last_error = f"ping={ping.returncode}, HTTP={response.status}"
            except (urllib.error.URLError, TimeoutError) as error:
                last_error = str(error)
            time.sleep(2)
        raise TimeoutError(f"Stock health check failed: {last_error}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--no-build", action="store_true", help="reuse SHA256-checked current-HEAD artifacts")
    parser.add_argument("--test", type=Path, default=TOOLS / "bbt-smoke.sh")
    parser.add_argument("--test-timeout", type=int, default=120)
    parser.add_argument("--watchdog", type=int, metavar="SECONDS",
                        help="arm /dev/watchdog (20-30s) before the test; recover by expiry")
    parser.add_argument("--watchdog-expire", action="store_true",
                        help="prove unattended expiry to stock; do not run the test script "
                             "or install/load modules (requires --watchdog)")
    parser.add_argument("--port", default=os.environ.get(
        "CAM_PORT", "/dev/serial/by-id/usb-FTDI_FT232R_USB_UART_A9842D9U-if00-port0"))
    parser.add_argument("--build-host", default=os.environ.get("CAM_BUILD_HOST", "geoduck-tools-ryan"))
    parser.add_argument("--server-ip", default=os.environ.get("CAM_SERVER_IP", "192.168.50.217"))
    parser.add_argument("--camera-ip", default=os.environ.get("CAM_IP", "192.168.50.6"))
    parser.add_argument("--tftp-dir", type=Path, default=Path(os.environ.get("TFTP_DIR", "/srv/tftp")))
    parser.add_argument("--log-dir", type=Path, default=Path(os.path.expanduser(
        os.environ.get("CAM_LOGS", "~/camlogs"))))
    args = parser.parse_args()
    if args.watchdog is not None and not 20 <= args.watchdog <= 30:
        parser.error("--watchdog must be between 20 and 30 seconds")
    if args.watchdog_expire and args.watchdog is None:
        parser.error("--watchdog-expire requires --watchdog")
    ipaddress.IPv4Address(args.server_ip)
    ipaddress.IPv4Address(args.camera_ip)
    # Private raw serial logs may contain board identifiers; never commit them.
    os.umask(0o077)
    logdir = args.log_dir / time.strftime("bbt-%Y%m%d-%H%M%S")
    logdir.mkdir(parents=True)
    started = time.monotonic()
    print(f"Logs: {logdir}", flush=True)
    manifest, test_name, digest = stage(args, logdir)
    camera = Camera(args, logdir)
    try:
        try:
            camera.get_uboot()
            kernel = next(n for n in manifest["files"] if n.startswith("uImage"))
            camera.boot(kernel)
            camera.test(manifest, test_name, digest)
        finally:
            if camera.state is not None:
                camera.restore_stock()
    finally:
        camera.shell.close()
    elapsed = time.monotonic() - started
    result = f"PASS: build/boot/test/stock in {elapsed:.1f}s"
    (logdir / "result.txt").write_text(result + "\n")
    print(result, flush=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, TimeoutError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"BBT FAILED: {error}")
