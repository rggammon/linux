#!/bin/sh
set -eu
uname -a
modprobe gm-mcp200
test -c /dev/video0
ls -l /dev/video0
test -c /dev/i2c-0
hi=$(i2cget -y 0 0x30 0x0a)
lo=$(i2cget -y 0 0x30 0x0b)
printf 'OV9710 bus=0 addr=0x30 ID=%s %s\n' "$hi" "$lo"
test "$hi" = 0x97
test "$lo" = 0x11
echo 'BBT smoke PASS'
