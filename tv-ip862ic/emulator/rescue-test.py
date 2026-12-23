#!/usr/bin/env python3
"""Drive BurnIn's reset-button SD rescue in qemu-bench's gm8126 machine.

Holds the reset button (GPIO0 pin 27 low) at power-on, releases it when
BurnIn waits for release, then logs what BurnIn does with the SD card.
Usage: rescue-test.py <qemu-system-arm> <flash copy> <sd.img> <log>
"""
import os
import re
import socket
import subprocess
import sys
import threading
import time

qemu, flash, sd, logpath = sys.argv[1:5]
mon = os.path.join(os.path.dirname(os.path.abspath(logpath)), "mon.sock")
if os.path.exists(mon):
    os.remove(mon)

BUTTON_DOWN = 0xF7FFFFFF  # pin 27 low on every GM8126 GPIO port at reset
args = [qemu, "-M", f"gm8126,flash-file={flash},sensor=ov7725",
        "-global", f"gm-gpio.input-default={BUTTON_DOWN:#x}",
        "-drive", f"if=sd,format=raw,file={sd}",
        "-display", "none", "-serial", "stdio",
        "-monitor", f"unix:{mon},server,nowait", "-nic", "none", "-global", "gm-sdc010.cd-inverted=on", "-global", "gm-sdc010.fifo-flags-dma=on", "-global", "gm-sdc010.block-crc-flags=on"]
p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
log = open(logpath, "wb")
buf = bytearray()
lock = threading.Lock()


def reader():
    while True:
        b = p.stdout.read1(4096)
        if not b:
            return
        log.write(b)
        log.flush()
        with lock:
            buf.extend(b)


threading.Thread(target=reader, daemon=True).start()


def hmp(cmd):
    s = socket.socket(socket.AF_UNIX)
    s.connect(mon)
    s.settimeout(3)
    out = b""
    try:
        out += s.recv(65536)
        s.sendall(cmd.encode() + b"\n")
        time.sleep(1)
        while True:
            d = s.recv(65536)
            if not d:
                break
            out += d
    except socket.timeout:
        pass
    s.close()
    return out.decode(errors="replace")


def text():
    with lock:
        return buf.decode(errors="replace")


def wait_for(pattern, timeout):
    end = time.time() + timeout
    while time.time() < end:
        if re.search(pattern, text()):
            return True
        if p.poll() is not None:
            return False
        time.sleep(0.5)
    return False


released = False
try:
    if wait_for(r"Wait for factory button off", 120):
        time.sleep(1.5)
        tree = hmp("info qom-tree")
        paths = []
        stack = []
        for line in tree.splitlines():
            m = re.match(r"^(\s*)(/\S+) \((\S+)\)", line)
            if not m:
                continue
            depth = len(m.group(1)) // 2
            stack[depth:] = [m.group(2)]
            if m.group(3) == "gm-gpio":
                paths.append("/".join(stack).replace("//", "/"))
        print("gm-gpio devices:", paths, flush=True)
        for path in paths[:1]:  # GPIO port 0 (lowest address first in the tree)
            print(hmp(f"qom-set {path} input 0xffffffff").strip()[-200:], flush=True)
        released = True
    wait_for(r"Burn Linux image from SDCard (FAIL|SUCCESS)|can not find|Invalid tar", 1500)
    time.sleep(3)
finally:
    try:
        hmp("quit")
    except OSError:
        pass
    try:
        p.wait(10)
    except subprocess.TimeoutExpired:
        p.kill()
    log.close()
print("button released:", released, flush=True)

