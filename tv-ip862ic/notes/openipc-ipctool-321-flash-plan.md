**Plan: flash OpenIPC's nsboot plus a forked U-Boot on the TV-IP862IC, keeping the stock firmware. Any objections?**

So far I've RAM-booted every OpenIPC test through the vendor's BurnIn menu. Next I'd like to put OpenIPC's first stages in flash, so the sensor bring-up has a loader that stays put. Stock still boots by default, and OpenIPC boots from SD when a flag file is present.

I closed OpenIPC/u-boot#409, since booting old vendor images isn't something OpenIPC needs. The work lives in a fork: [rggammon/u-boot `gm8126-coexist`](https://github.com/rggammon/u-boot/tree/gm8126-coexist), six commits on top of #384's merge. If you'd rather I stay on the vendor U-Boot path for your tests, I can, but testing the loader seems worth doing.

**Flash layout**

| range | now | after |
|---|---|---|
| `0x00000–0x5FFFF` | vendor header, nsboot, BurnIn | OpenIPC header + nsboot, U-Boot at `0x8000` (`0x4291C` bytes) |
| `0x60000–0x6FFFF` | free | U-Boot environment (already written) |
| `0xD6000–` | stock kernel, rootfs, config | untouched |

The header's Linux address stays `0xD6000`, the stock image's existing location. Official firmware updates only write `0xD6000` and up, so they won't overwrite the new loader.

**What the fork changes**

- **`bootvendor <addr>`** boots the stock image (stored word-swapped) the way BurnIn does.
  - The stock 2.6.28 kernel relies on BurnIn's PMU setup. Starting from a simulated cold PMU, it had no network: the FTMAC110 sent but never received.
  - Bisected live with `devmem`, the one bit that matters is **PMU `0x6C` bit 19, which must be clear**.
  - `bootvendor` restores BurnIn's values for `0x50/0x60/0x6C/0x70/0x74`. After the BurnIn dump I compared those registers against the datasheet reset values and OpenIPC's.
- **SD in U-Boot:** `ftsdc010_mci` with a non-driver-model init, like the rest of this board (legacy serial, SPI and Ethernet).
  - It reads the FIFO depth from `+0x9C`, sends ACMDs after CMD55, and treats card detect = 0 as a card present (on this board).
  - It loads at ~7 MiB/s.
- **Environment:** `bootorder=mmc vendor`.
  - `boot_mmc` runs only if `openipc/BOOT` exists on the SD card's first partition. It then loads `openipc/uImage.gm8126` and `openipc/rootfs.cpio.uImage` from the card.
  - Otherwise `boot_vendor` runs. `boot_net` (TFTP) is manual only.
  - The environment sits at `0x60000`, because U-Boot with SD no longer fits below `0x40000`. The shared layer's fwupd auto-flash and default bootcmd are removed.

**Tested so far, all RAM-only** (U-Boot loaded from the vendor U-Boot, `go`):

- **Stock from a simulated cold PMU:** DHCP, web UI, video and pan/tilt all work. I haven't checked audio, Wi-Fi or IR.
- **OpenIPC from SD:** the `test-gm8126-321-2` kernel and rootfs boot.
- **TFTP boot:** works.
- **Fallback:** works with no card or no flag.
- **Flash writes:**
  - `sf erase/write/read` round trip at `0x90000` (free space): identical, then erased again.
  - The environment at `0x60000` was written and read back, and U-Boot loads it.
- **PLL1:** your `clocks()` from the cold ratio (`0x1A8 → 0x1BC`) works when run from RAM. The bit 31 ("DDR2 slow clock") question from #273/#409 came to nothing: BurnIn's check compares Hz with 600, so it never fires.

**Not tested yet:** a real cold boot, where the mask ROM loads OpenIPC's nsboot from flash and the AHB remap happens. That worked on AT-Lee's board in #273, and both boards share the mask ROM's fixed `0x5000`-byte load from flash `0x1100`. The two boards' straps differ (PLL1 starts at 800 MHz here). If it doesn't come up, I'll restore `0x0–0x5FFFF` from my full dump with an SPI programmer.

**Why it helps the sensor work:** creating or deleting `openipc/BOOT` switches between stock (where the vendor's `fisp_ov9710` module drives the sensor) and a persistent OpenIPC. That makes register comparisons between the two quick, with no serial console and no BurnIn menu.

Unless someone objects or wants something checked first, I'll flash in a day or two and report the cold-boot result here.
