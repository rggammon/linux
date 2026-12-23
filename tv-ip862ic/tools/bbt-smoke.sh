#!/bin/sh
set -eu
uname -a
modprobe gm-mcp200
test -c /dev/video0
ls -l /dev/video0
test -c /dev/i2c-0
test "$(tr -d '\000' < /proc/device-tree/model)" = 'TRENDnet TV-IP862IC'
modprobe ov9710
test "$(basename "$(readlink /sys/bus/i2c/devices/0-0030/driver)")" = ov9710
dmesg | grep 'OV9710 chip ID 0x97 0x11'
echo 'OV9710 bound; ID checked by the driver (no forced I2C access)'
echo 'BBT smoke PASS'
