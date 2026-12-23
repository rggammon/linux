#!/usr/bin/env python3
"""Unpack a decrypted TV-IP862IC (Alpha Networks ddPack) 'update' image.

Usage: unpack-update.py <update> <outdir>

Writes each section, the cramfs images extracted to varfs/ and opt/, the
kernel (zImage, vmlinux.bin) and its initramfs extracted to rootfs/. Needs
cpio for the initramfs. Run on Linux (symlinks).

Layout: 1024-byte header (name at 0x20, section count at 0x40, then 20-byte
entries: flag, flash offset, length, 0, crc32) followed by the sections. Each
section is a raw image of a flash range in chip byte order: images the boot
loaders read (GM headers, the kernel) have every 32-bit word byte-reversed,
filesystems Linux reads (cramfs) do not.
"""
import os
import struct
import subprocess
import sys
import zlib

FLASH_PARTS = {0x0D6000: "linux", 0x95B000: "varfs", 0xF80000: "opt"}
CRAMFS = b"\x45\x3d\xcd\x28"


def swap32(b):
    b = b[: len(b) - len(b) % 4]
    out = bytearray(len(b))
    out[0::4], out[1::4], out[2::4], out[3::4] = b[3::4], b[2::4], b[1::4], b[0::4]
    return bytes(out)


def extract_cramfs(img, dest):
    """Extract a little-endian cramfs v2 image (files, dirs, symlinks; skips devices)."""
    blksz = 4096

    def inode(off):
        w0, w1, w2 = struct.unpack("<3I", img[off : off + 12])
        namelen = (w2 & 0x3F) * 4
        name = img[off + 12 : off + 12 + namelen].rstrip(b"\0").decode()
        return w0 & 0xFFFF, w1 & 0xFFFFFF, (w2 >> 6) * 4, name, off + 12 + namelen

    def data(size, off):
        nblk = (size + blksz - 1) // blksz
        ends = struct.unpack(f"<{nblk}I", img[off : off + 4 * nblk])
        out, start = bytearray(), off + 4 * nblk
        for end in ends:
            out += zlib.decompress(img[start:end]) if end > start else b"\0" * blksz
            start = end
        return bytes(out[:size])

    def walk(diroff, dirsize, path):
        off, stop = diroff, diroff + dirsize
        while off < stop:
            mode, size, doff, name, nxt = inode(off)
            p = os.path.join(path, name)
            kind = mode & 0o170000
            if kind == 0o040000:
                os.makedirs(p, exist_ok=True)
                walk(doff, size, p)
            elif kind == 0o120000:
                os.symlink(data(size, doff).decode(), p)
            elif kind == 0o100000:
                open(p, "wb").write(data(size, doff))
                os.chmod(p, mode & 0o777)
            off = nxt

    _, size, doff, _, _ = inode(64)
    os.makedirs(dest, exist_ok=True)
    walk(doff, size, dest)


def main(src, outdir):
    d = open(src, "rb").read()
    os.makedirs(outdir, exist_ok=True)
    name = d[0x20:0x40].split(b"\0")[0].decode()
    count = struct.unpack("<I", d[0x40:0x44])[0]
    print(f"image {name}: {count} sections")
    pos = 1024
    for i in range(count):
        flag, off, ln, _, crc = struct.unpack("<5I", d[0x44 + i * 20 : 0x58 + i * 20])
        seg = d[pos : pos + ln]
        pos += ln
        ok = zlib.crc32(seg) == crc
        print(f"section {i}: flash {off:#x}-{off + ln:#x} ({ln} bytes) crc {'ok' if ok else 'BAD'}")
        open(os.path.join(outdir, f"section{i}-{off:#x}.bin"), "wb").write(seg)

        # cramfs filesystems are stored unswapped; carve each one
        j = seg.find(CRAMFS)
        while j >= 0:
            size = struct.unpack("<I", seg[j + 4 : j + 8])[0]
            if 0 < size <= len(seg) - j and seg[j + 16 : j + 32] == b"Compressed ROMFS":
                part = FLASH_PARTS.get(off + j, f"{off + j:#x}")
                fn = os.path.join(outdir, f"{part}.cramfs")
                open(fn, "wb").write(seg[j : j + size])
                extract_cramfs(seg[j : j + size], os.path.join(outdir, part))
                print(f"  cramfs at flash {off + j:#x}, {size} bytes -> {fn}, {part}/")
                j = seg.find(CRAMFS, j + size)
            else:
                j = seg.find(CRAMFS, j + 4)

        # GM image header (byte-reversed words): magic, ?, size at +8, name at +0x10
        sw = swap32(seg[:256])
        if sw[:4] == b"MGZ\x80":
            ksize = struct.unpack("<I", sw[8:12])[0]
            kname = sw[0x10:0x40].split(b"\0")[0].decode()
            kernel = swap32(seg[256 : 256 + ksize + 4])[:ksize]
            fn = os.path.join(outdir, f"{kname}.zImage")
            open(fn, "wb").write(kernel)
            print(f"  GM image '{kname}', {ksize} bytes -> {fn}")
            unpack_kernel(kernel, outdir)


def gunzip_at(buf, magic=b"\x1f\x8b\x08"):
    """Yield (offset, data) for each gzip stream found in buf."""
    i = buf.find(magic)
    while i >= 0:
        try:
            yield i, zlib.decompressobj(31).decompress(buf[i:])
        except zlib.error:
            pass
        i = buf.find(magic, i + 1)


def unpack_kernel(zimage, outdir):
    vmlinux = next((d for _, d in gunzip_at(zimage) if b"Linux version" in d), None)
    if vmlinux is None:
        print("  no gzip kernel payload found")
        return
    open(os.path.join(outdir, "vmlinux.bin"), "wb").write(vmlinux)
    ver = vmlinux[vmlinux.find(b"Linux version") :].split(b"\n")[0].decode(errors="replace")
    print(f"  vmlinux.bin, {len(vmlinux)} bytes: {ver}")
    cpio = next((d for _, d in gunzip_at(vmlinux) if d[:6] == b"070701"), None)
    if cpio is None:
        print("  no initramfs found")
        return
    fn = os.path.join(outdir, "initramfs.cpio")
    open(fn, "wb").write(cpio)
    root = os.path.join(outdir, "rootfs")
    os.makedirs(root, exist_ok=True)
    # device nodes need root; skip them quietly when not root
    subprocess.run(["cpio", "-idm", "--no-absolute-filenames", "--quiet", "-F", os.path.abspath(fn)],
                   cwd=root, stderr=subprocess.DEVNULL)
    print(f"  initramfs.cpio, {len(cpio)} bytes -> rootfs/")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
