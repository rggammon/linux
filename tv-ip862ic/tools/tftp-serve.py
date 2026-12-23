"""Minimal read-only TFTP server (RFC 1350) for RAM-booting the camera.

Usage: python tftp-serve.py <directory> [bind-ip]

Serves files from <directory> in octet mode with 512-byte blocks. Write
requests and paths outside <directory> are refused. Options in the request
(blksize, timeout, tsize) are ignored, which RFC 2347 allows: the client falls
back to the defaults. Stop with Ctrl+C.
"""
import os
import socket
import struct
import sys
import threading

RRQ, WRQ, DATA, ACK, ERROR = 1, 2, 3, 4, 5
BLOCK = 512


def error(sock, addr, code, msg):
    sock.sendto(struct.pack("!HH", ERROR, code) + msg.encode() + b"\0", addr)


def send_file(path, addr, bind_ip):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((bind_ip, 0))
    sock.settimeout(1.0)
    with open(path, "rb") as f:
        data = f.read()
    blocks = len(data) // BLOCK + 1
    for n in range(1, blocks + 1):
        chunk = data[(n - 1) * BLOCK : n * BLOCK]
        pkt = struct.pack("!HH", DATA, n & 0xFFFF) + chunk
        for _ in range(10):
            sock.sendto(pkt, addr)
            try:
                while True:
                    resp, src = sock.recvfrom(4 + BLOCK)
                    if src != addr:
                        continue
                    op, blk = struct.unpack("!HH", resp[:4])
                    if op == ACK and blk == n & 0xFFFF:
                        break
                    if op == ERROR:
                        print(f"{addr[0]}: client aborted {os.path.basename(path)}", flush=True)
                        return
                break
            except socket.timeout:
                continue
        else:
            print(f"{addr[0]}: timed out at block {n}/{blocks}", flush=True)
            return
    print(f"{addr[0]}: sent {os.path.basename(path)} ({len(data)} bytes)", flush=True)
    sock.close()


def main(root, bind_ip):
    root = os.path.realpath(root)
    srv = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    srv.bind((bind_ip, 69))
    print(f"serving {root} on {bind_ip}:69", flush=True)
    while True:
        pkt, addr = srv.recvfrom(1024)
        op = struct.unpack("!H", pkt[:2])[0]
        if op != RRQ:
            error(srv, addr, 2, "read-only server")
            continue
        name = pkt[2:].split(b"\0")[0].decode(errors="replace").lstrip("/\\")
        path = os.path.realpath(os.path.join(root, name))
        if not path.startswith(root + os.sep) or not os.path.isfile(path):
            print(f"{addr[0]}: not found: {name}", flush=True)
            error(srv, addr, 1, "file not found")
            continue
        print(f"{addr[0]}: RRQ {name}", flush=True)
        threading.Thread(target=send_file, args=(path, addr, bind_ip), daemon=True).start()


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2] if len(sys.argv) == 3 else "0.0.0.0")
