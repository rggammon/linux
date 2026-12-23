"""Collect ISP210 ground truth for OpenIPC/ipctool#321 (read-only).

Usage: python collect-isp210.py <label> <outdir> <snapdir> <ipctool-binary> [--full]

Dumps the ISP window 0x92300000-0x92304FFF twice (5 s apart), /proc/interrupts
10 s apart, the OV9710 registers 0x00-0xFF, /proc/isp0/ae/info and, with
--full, every ISP/capture/scaler /proc file. Grabs a JPEG snapshot just before
the first register dump and just after the sensor dump into <snapdir> (frames
show the room: keep them out of git). The BME window at 0x92D00000 is not read.
"""
import functools
import http.server
import os
import sys
import threading
import time

from camlib import CAM_IP, http_opener
from camtelnet import CamTelnet

PC_IP = "192.168.50.70"
PORT = 8765

# Busybox ash arithmetic is 32-bit signed here: 0x92300000+i overflows, so build
# the address as a hex string from the offset instead.
ISP_DUMP = ("i=0; while [ $i -lt 20480 ]; do a=$(printf '0x923%05x' $i); "
            "printf '%s %s\\n' ${{a#0x}} $(devmem $a); i=$((i+4)); done > /tmp/{name}; "
            "wc -l < /tmp/{name}")

PROC_FULL = (
    ["/proc/isp0/property", "/proc/isp0/debug"]
    + ["/proc/isp0/ae/" + f for f in "info targetY sensitivity speed ev_mode pwr_freq min_exp max_exp "
       "min_gain max_gain boundary_gain histogram_en extend_cc dbg_msg".split()]
    + ["/proc/isp0/awb/" + f for f in "info status scene_mode rg_ratio bg_ratio hist_rg_ratio hist_bg_ratio "
       "wp_th speed interval freeze_seg en_detect_hist en_dynamic_cc en_dynamic_cv dbg_msg".split()]
    + ["/proc/vcap_drv/fcap_dev0/" + f for f in ("status", "dump_reg", "dump_lli")]
    + ["/proc/vcap_drv/input_module_table", "/proc/scaler/property", "/proc/scaler/dumpreg"]
)


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def snapshot(path):
    data = http_opener().open(f"http://{CAM_IP}/image/jpeg.cgi", timeout=15).read()
    open(path, "wb").write(data)
    return time.strftime("%H:%M:%S")


def main(label, outdir, snapdir, ipctool, full):
    os.makedirs(outdir, exist_ok=True)
    os.makedirs(snapdir, exist_ok=True)

    def save(name, text):
        open(os.path.join(outdir, name), "w", encoding="utf-8", newline="\n").write(text.rstrip() + "\n")

    handler = functools.partial(QuietHandler, directory=os.path.dirname(ipctool))
    srv = http.server.ThreadingHTTPServer((PC_IP, PORT), handler)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    t = CamTelnet()
    try:
        t.run(f"curl -s -m 60 -o /tmp/ipctool http://{PC_IP}:{PORT}/{os.path.basename(ipctool)} "
              "&& chmod +x /tmp/ipctool", timeout=90)
        log = []
        log.append(f"snapshot-1 {snapshot(os.path.join(snapdir, f'{label}-1.jpg'))}")
        log.append(f"isp_regs_1 start {time.strftime('%H:%M:%S')}")
        n = t.run(ISP_DUMP.format(name="isp_regs_1.txt"), timeout=900).splitlines()[-1]
        log.append(f"isp_regs_1 done {time.strftime('%H:%M:%S')} lines={n}")
        save("ov9710_i2cdump.txt", t.run("/tmp/ipctool i2cdump 0x60 0x00 0xff 2>&1", timeout=300))
        log.append(f"ov9710 done {time.strftime('%H:%M:%S')}")
        log.append(f"snapshot-2 {snapshot(os.path.join(snapdir, f'{label}-2.jpg'))}")
        save("ae_info.txt", t.run("cat /proc/isp0/ae/info"))
        time.sleep(5)
        n = t.run(ISP_DUMP.format(name="isp_regs_2.txt"), timeout=900).splitlines()[-1]
        log.append(f"isp_regs_2 done {time.strftime('%H:%M:%S')} lines={n}")
        for name in ("isp_regs_1.txt", "isp_regs_2.txt"):
            save(name, t.run(f"cat /tmp/{name}", timeout=300))
        save("interrupts.txt", t.run("cat /proc/interrupts; echo '--- after sleep 10'; sleep 10; "
                                     "cat /proc/interrupts", timeout=60))
        if full:
            save("proc.txt", "\n".join(f"### {p}\n{t.run(f'cat {p} 2>&1', timeout=60)}\n" for p in PROC_FULL))
        save("log.txt", "\n".join(log))
        t.run("rm -f /tmp/ipctool /tmp/isp_regs_1.txt /tmp/isp_regs_2.txt")
    finally:
        t.close()
        srv.shutdown()
        srv.server_close()


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a != "--full"]
    if len(args) != 4:
        sys.exit(__doc__)
    main(*args, full="--full" in sys.argv)
