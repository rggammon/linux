import sys
import serial
# a FREE address on the LAN (192.168.50.251 was taken by another device)
IP = sys.argv[1]
from ouboot import typ
s = serial.Serial("COM10", 115200, timeout=0.05)
P = b"OpenIPC # "
for c in ["setenv ipaddr " + IP + "", "setenv netmask 255.255.255.0", "setenv gatewayip 192.168.50.1",
          "ping 192.168.50.1", "ping 192.168.50.87"]:
    print(typ(s, c, prompt=P, t=20))

