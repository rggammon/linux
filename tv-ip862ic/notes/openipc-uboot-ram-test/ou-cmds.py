import serial, time
from ouboot import typ
s = serial.Serial("COM10", 115200, timeout=0.05)
P = b"OpenIPC # "
for c in ["version", "bdinfo", "printenv bootargs mtdparts osmem gmmem totalmem bootfail soc board ipaddr serverip",
          "sf probe 0", "sf read 0x2000000 0 0x100", "md.b 0x2000000 0x10",
          "sf read 0x2000000 0xd6000 0x10", "md.b 0x2000000 0x10",
          "mii info", "coninfo", "help"]:
    print("=====", c)
    print(typ(s, c, prompt=P, t=20))
