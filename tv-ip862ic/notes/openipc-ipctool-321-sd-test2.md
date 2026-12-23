**`test-gm8126-321-2` on the TV-IP862IC: SD works with both cards.** RAM-booted as before (this time straight from the stock firmware: web reboot, ESC at BurnIn), flash untouched. Everything below was read-only. One note: OpenIPC's `mdev` automount mounted the first card read-write at boot. I unmounted it and removed the automount rule for this session before the reads and the card swap.

**`dmesg | grep -i -E 'mmc|FIFO|CMD48'`**, card 1 in the slot at boot:
```
[    0.680832] mmc-moxart 92800000.mmc: IRQ=24, FIFO is 64 bytes
[    0.730711] mmc0: host has no CMD48, SD ext regs not read
[    0.730818] mmc0: new SDXC card at address 59b4
[    0.732370] mmcblk0: mmc0:59b4 GD2S5 119 GiB
[    0.754532]  mmcblk0: p1
```

**The two cards:**

| | card 1 | card 2 |
|---|---|---|
| card | SDXC `GD2S5` 119 GiB, manfid `0x1b`, 03/2025 | SDSC `APPSD` 480 MiB, manfid `0xc8` |
| SCR | `0205848700000000` (CMD48 bit set) | `02a5000000000000` (no CMD48) |
| `/proc/partitions` | `mmcblk0` 125173760, `mmcblk0p1` 16777216 | `mmcblk0` 491520, `mmcblk0p1` 491512 |
| 16 MiB `dd` raw read | 2.32 s (~6.9 MB/s) | 2.30 s (~6.9 MB/s) |
| 4 MiB read twice | same md5 both times, and the same as under my own build yesterday | same md5 both times |
| `p1` boot sector | FAT32 `MSDOS5.0` | FAT `mkdosfs` |

**Hot-swap with the polling:**

- **Pulling card 1:** `mmc0: card 59b4 removed` and `mmcblk0` gone.
- **Empty slot for 45 s:** no `mmc` messages, 0 new SDC interrupts, load average 0.08, CPU ~99% idle.
- **Inserting card 2:** found without a reboot. The insertion itself bounced once (`new SD card` at 419.9 s, `card 21dd removed` at 421.0, `new SD card` again at 423.0). Only cosmetic, but automount would run twice.

**Your boot-time explanation checks out:** no `/etc/fw_env.config`, and `time fw_printenv sensor` = **8.0 s** (`No valid U-Boot environment found`). The link comes up at 115 s, after `crng init done` at 99 s.

The SD node has no `dmas`, so this is PIO. 6.9 MB/s is plenty for recording; FTDMAC020 line 6 would be the next step if anyone wants more.
