**Title:** GM8128 (TRENDnet TV-IP862IC): OV9710 not detected, blank partition names, wrong flash size

**ipctool:** `master+e92bde6` (built 2026-12-10), static arm32, run as root on the stock firmware
over Telnet.

**Camera:** TRENDnet TV-IP862IC (2014 PTZ, Alpha Networks OEM), stock firmware 1.0.0, vendor
Linux 2.6.28 (GM SDK 1.1, `#2 PREEMPT Wed Oct 16 04:51:09 MAGT 2013`), 128 MB RAM, 16 MB SPI
NOR. Boot log prints `IC: Uknown!!!!!! 812622`; ipctool correctly reports **GM8128** (as in #305).

### 1. Sensor not detected

```
$ ipctool -s
Error: unexpected value for SmartSens == 0x708
No sensor detected
```

The sensor is an **OmniVision OV9710** (vendor module `fisp_ov9710`, config `isp_ov9710.cfg`) and
answers at 8-bit address `0x60`:

```
$ ipctool i2cget 0x60 0x0a   -> 0x97
$ ipctool i2cget 0x60 0x0b   -> 0x11
$ ipctool i2cget 0x60 0x1c   -> 0x7f
$ ipctool i2cget 0x60 0x1d   -> 0xa2
```

Detection appears to stop at the SmartSens probe and never reaches the OmniVision addresses.
Note that the OV9710 returns the same PID/VER as the OV9712 (`0x97 0x11`).

### 2. Partition names are blank

`/proc/mtd` names contain spaces, and every partition in the report has `name: ""`:

```
dev:    size   erasesize  offset   name
mtd0: 00ea9000 00001000 000d6000 "Linux Section"
mtd1: 00080000 00001000 00f80000 "User Section"
mtd2: 00005000 00001000 00001000 "Loader Section"
mtd3: 000a0000 00001000 00006000 "BurnIn Section"
mtd4: 00030000 00001000 000a6000 "UBoot Section"
mtd5: 00002000 00001000 00efe000 "PIB Section"
mtd6: 00020000 00001000 00f00000 "DB Section"
mtd7: 00020000 00001000 00f20000 "Log Section"
mtd8: 00020000 00001000 00f40000 "DB_bak Section"
mtd9: 00020000 00001000 00f60000 "Log_bak Section"
mtd10: 01000000 00001000 00000000 "full"
mtd11: 005a3000 00001000 0095b000 "varfs Section"
```

(This vendor's `/proc/mtd` also has an extra `offset` column.)

### 3. Flash size reported as 38M

`rom: size: 38M` — the partitions overlap (`mtd10` "full" is the whole 16 MB chip; `mtd0` spans
`0xD6000`–`0xF7F000` and contains `varfs`, `PIB`, `DB`, `Log`). The chip is 16 MB.

### 4. main-app

Reported as `/opt/transpeer` (the cloud P2P helper). The video pipeline is `/sbin/vcd` +
`/sbin/rtspd`.

### Hardware details (for the GM8126 port)

```
$ cat /proc/iomem
00000000-07ffffff : System RAM
90b00000-90b00fff : vcap200_lli.0
90c00000-90c00fff : vcap200_lli.1
91400000-91400fff : FTDI210.0
92300000-923fffff : ftisp210.0
92400000-92400fff : fscaler0
92700000-92700fff : security
92800000-92800fff : ftsdc010
92d00000-92dfffff : ftisp210.0
94000000-940fffff : favce
94100000-94100fff : favce
94200000-94200fff : ftmcp100
94300000-943fffff : ftmcp100
98200000-98200fff : ftssp010_spi.0
98a00000-98a00fff : ftssp010.2
98d00000-98d00fff : ftsar_adc010.0
99400000-99400fff : ftgpio010.0
99600000-99600fff : ftiic010.0
99700000-99700fff : ftgpio010.1
99800000-99800fff : ftgpio010.2
99900000-99900fff : ftrtc011
f9220000-f9220fff : ehci_hcd
```

ISP-related modules loaded: `fisp_common`, `fisp_ov9710`, `fisp_gm_ae`, `fisp_gm_awb`, `fisp0`,
`fcap200_isp`, `fcap_common`, `fscaler0`, `favc_drv`, `fmcp_drv`, `videograph`, `frammap`.
Wi-Fi: RT5370 USB (`148f:5370`). Ethernet: FTMAC110.

`ipctool gpio dump` → "not supported on this SoC yet"; `ipctool reginfo` → "Platform is not
supported".

I have a verified full flash dump (raw flash order, read through Linux `mtdblock`) and a root
shell, and can share the dump privately or run tests if it helps the GM8126 / ISP210 work.
