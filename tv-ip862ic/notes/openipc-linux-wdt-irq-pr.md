Gives the GM8126 watchdog its interrupt: line 16, rising edge. Without it, `ftwdt010` logs `error -6: IRQ index 0 not found` at every boot (raised in OpenIPC/firmware#3320). It's a one-line change to the DT.

**Sources for line 16, rising edge**

- **Datasheet:** [GM8125/GM8126/GM8128 Data Sheet rev 0.4](https://datasheet4u.com/datasheets/Grain-Media/GM8126/951653), Table 28-1 "Interrupt Routing Table" (printed pages 843–844): `16  WDT  Rising trigger`.
- **Vendor BurnIn source:** TRENDnet's GPL release for the TV-IP862IC, `burnin_sdk1.1/fLib/source/interrupt/interrupt.h`, has `#define IRQ_WATCHDOG 16`. That header also agrees with the lines this DT already uses: SDC 15, MAC 3, GPIO 13, timer 14, I2C 18, RTC 5.

**Checked on silicon** (TV-IP862IC, GM8126, PMU ID `0x812622`, OpenIPC RAM-booted, flash untouched)

| test | how | result |
|---|---|---|
| The watchdog drives line 16 | FTINTC010 line 16 set to edge/rising (`+0x0C`/`+0x10`); watchdog run with interrupt only, no reset (`WdCR = 0x5`) | `WdStatus` = 1 and bit 16 latched in the IRQ source register (`0x10` → `0x10010`). Cleared both and turned the watchdog off: the bit stayed clear |
| A timeout resets the chip | `/dev/watchdog` opened and closed without the magic `V` | Reset ~12.5 s later. PMU `0x20` bit 9 (`wdr`, "reboot by the watchdog reset") was cleared beforehand and was set again |
| Restart handler | `reboot` | Reset, and `wdr` was set again |

**Notes**

- The FTWDT010 raises its interrupt when the counter reaches 0, the same moment as the reset when `WdRst` is set. So the interrupt can't give an early "bark" warning; this change just describes the hardware correctly and drops the error.
- Build check:
  - `gm8126-ipcam.dts` compiles with `dtc`, and the node comes out as `interrupts = <0x10 0x01>`.
  - `checkpatch`: no errors; one warning, for the `Co-authored-by` tag.
  - The `faraday,ftwdt010` binding allows one optional interrupt.
- **Possible follow-up, not in this PR:** PMU `0x20` bit 9 (`wdr`) records a watchdog reset and is write-1-to-clear. The driver could report it as `WDIOF_CARDRESET` in `bootstatus`.
