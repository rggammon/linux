#!/bin/sh
# Invoked over SSH by bbt.py; stdout is the completed build's manifest.
set -eu
cd /mnt/scratch/geoduck-tmp/oipc-linux
test "$(git branch --show-current)" = gm8126-tv-ip862ic
test "$(git rev-parse HEAD)" = "$1"
test -z "$(git status --porcelain --untracked-files=no)"
exec 9>/mnt/scratch/geoduck-tmp/bbt-build.lock
flock -n 9
out=$(mktemp -d /mnt/scratch/geoduck-tmp/bbt-build.XXXXXXXX)
export TMPDIR="$out"
{
    make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- W=1 -j4 \
        zImage modules grainmedia/gm8126-tv-ip862ic.dtb
    cat arch/arm/boot/zImage arch/arm/boot/dts/grainmedia/gm8126-tv-ip862ic.dtb > "$out/zImage-dtb"
    mkimage -A arm -O linux -T kernel -C none -a 0x8000 -e 0x8000 \
        -n gm8126 -d "$out/zImage-dtb" "$out/uImage.gm8126-bbt-$1"
    release=$(cat include/config/kernel.release)
    make ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- \
        INSTALL_MOD_PATH="$out/modstage" modules_install
    tar -C "$out/modstage" --exclude=build --exclude=source -czf \
        "$out/modules-bbt-$1.tgz" "lib/modules/$release"
    test "$(git rev-parse HEAD)" = "$1"
    test -z "$(git status --porcelain --untracked-files=no)"
} >&2
python3 - "$out" "$1" "$release" <<'PY'
import hashlib
import json
import pathlib
import sys

out, head, release = sys.argv[1:]
files = {}
for name in (f"uImage.gm8126-bbt-{head}", f"modules-bbt-{head}.tgz"):
    files[name] = hashlib.sha256((pathlib.Path(out) / name).read_bytes()).hexdigest()
print(json.dumps(dict(directory=out, head=head, release=release, files=files)))
PY
