**SD works on the TV-IP862IC with three driver/DT fixes, plus one open issue (CMD48).** Patch against `grainmedia-gm8126` `f68e870ac` below. I built the kernel myself (Debian `arm-linux-gnueabi-gcc` 14.2, your running config from `/proc/config.gz`, DTB appended), RAM-booted it with the `test-gm8126-321-1` rootfs the same way as before. Flash untouched.

This explains my previous comment: the driver did nothing because it thought the slot was empty.

**1. Card-detect polarity: drop `cd-inverted` from `gm8126-ipcam.dts`.** Datasheet ch. 25: `STATUS` bit 11 `CARD_DETECT` is 0 when a card is inserted (stock reads `0x00020000` with a card in). With `cd-inverted`, `moxart_no_card()` reports "no card" for exactly that value, so `get_cd` and `moxart_request()` bail before writing `COMMAND`. Without it the card is found and init runs.

**2. `CMD_APP_CMD` chosen by opcode number.** `moxart_send_command()` sets the app bit for opcodes 6/41/51/13/22, so plain CMD6 SWITCH (arg `0x00FFFFF0`) and CMD13 SEND_STATUS also go out flagged as ACMDs. CMD6 then never gets its 64-byte data block and init fails with -110. Fixed by flagging only the command right after CMD55, the way U-Boot's `ftsdc010_mci.c` does. This is a mainline bug too, not GM-specific.

**3. FIFO depth read from the wrong register.** On this FTSDC010 revision (`REVISION` `0x00030401`), Table 25-1 has `+0x44` as the *MMC interrupt response time* register (reset `0x42`); the *Feature* register is `+0x9C` (`0x110`, FIFO depth 16 words). The driver reads `+0x44`, so `fifo_width` = `0x42 << 2` = 264 bytes for a 64-byte FIFO. The vendor's bare-metal SD driver (burn-in SDK `sd_cntr.c`) reads `0x9C`. The stock `ftsdc010.ko`'s register dump labels also put "MMC IntT" at `0x44` and "Feature" at `0x9C`. With the fix the probe prints `FIFO is 64 bytes`.

**4. Open: CMD48 never gets a data phase.** The card (an SDXC that sets SCR CMD48 support) makes the core read the SD extension registers with CMD48 `READ_EXTR_SINGLE`, 512 bytes. The card answers R1 `0x900` (tran, ready for data), `DATA_CONTROL` `0x49`, `DATA_LENGTH` `0x200`, but the controller does nothing:

- `STATUS` stays `0x00020000`: no `FIFO_ORUN`, `DATA_END`, CRC flag or even `DATA_TIMEOUT`, with `DATA_TIMER` = 25,000,000;
- zero SDC interrupts during the request;
- the same at 400 kHz in 1-bit mode, with a real FIFO reset (bit 10) before the transfer, and with `CLK_HISPD` set.

`sd_read_ext_regs()` treats any error as fatal (`error -110 reading general info of SD ext reg`), so the card never registers. With a debug hack that completes CMD48 with a zeroed buffer (no extensions), everything after it works:

```
mmc0: new SDXC card at address 59b4
mmcblk0: mmc0:59b4 GD2S5 119 GiB
 mmcblk0: p1
```

- Partition table and FAT32 boot sector read correctly.
- 16 MiB raw read in 8.75 s (~1.9 MB/s, PIO, 25 MHz, 4-bit).
- Repeated reads of the same 4 MiB give the same MD5.
- Read-only: nothing written or mounted.

Ordinary 512-byte CMD17/18 reads work, so this looks specific to CMD48 on this (MMC 4.1-era) controller rather than to 512-byte transfers. I only have this one CMD48-capable card, so I can't rule out the card. CMD48 needs a real workaround; the hack isn't in the patch. Two options: the host driver declines CMD48/49 cleanly, or the core treats a failed extension-register read as "no extensions". Which do you prefer?

**Other things noticed in `moxart-mmc.c`, not needed for the above:**

- `DCR_DATA_FIFO_RESET` is `BIT(8)`; on this revision bit 8 is `DMA_TYPE` and `FIFO_RST` is bit 10 (Table 25-7, vendor `sd.h`). It made no difference here.
- Probe enables 4-bit from `BUS_WIDTH_4_SUPPORT` regardless of the DT `bus-width`, and sets `f_max` = `sysclk / 2` after `mmc_of_parse()`, so `max-frequency` is ignored.
- `CLK_HISPD` is never set (the `rate > sysclk` test can't be true). Stock runs `CLOCK` = `0x281` (`HISPD`, div 1). It isn't needed at 25 MHz.
- A debug run with `DCR_DATA_THRES` set hung the board hard; I didn't chase it.

<details><summary>Patch (fixes 1–3)</summary>

```diff
diff --git a/arch/arm/boot/dts/grainmedia/gm8126-ipcam.dts b/arch/arm/boot/dts/grainmedia/gm8126-ipcam.dts
index c1fa9157f..8979730c0 100644
--- a/arch/arm/boot/dts/grainmedia/gm8126-ipcam.dts
+++ b/arch/arm/boot/dts/grainmedia/gm8126-ipcam.dts
@@ -114,7 +114,6 @@ &i2s {
 
 &sdc {
 	bus-width = <4>;
-	cd-inverted;		/* a micro-SD slot */
 	broken-cd;		/* a change is polled for */
 	disable-wp;
 	status = "okay";
diff --git a/drivers/mmc/host/moxart-mmc.c b/drivers/mmc/host/moxart-mmc.c
index d1644dc85..7ed667e31 100644
--- a/drivers/mmc/host/moxart-mmc.c
+++ b/drivers/mmc/host/moxart-mmc.c
@@ -23,6 +23,7 @@
 #include <linux/dma-mapping.h>
 #include <linux/dmaengine.h>
 #include <linux/mmc/host.h>
+#include <linux/mmc/mmc.h>
 #include <linux/mmc/sd.h>
 #include <linux/sched.h>
 #include <linux/io.h>
@@ -50,6 +51,7 @@
 #define REG_DATA_WINDOW		64
 #define REG_FEATURE		68
 #define REG_REVISION		72
+#define REG_FEATURE_FTSDC010	0x9c
 
 /* REG_COMMAND */
 #define CMD_SDC_RESET		BIT(10)
@@ -144,6 +146,7 @@ struct moxart_host {
 
 	bool				have_dma;
 	bool				is_removed;
+	bool				app_cmd;
 	/* a set CARD_DETECT says there is a card */
 	bool				cd_high;
 };
@@ -216,10 +219,14 @@ static void moxart_send_command(struct moxart_host *host,
 	writel(cmd->arg, host->base + REG_ARGUMENT);
 
 	cmdctrl = cmd->opcode & CMD_IDX_MASK;
-	if (cmdctrl == SD_APP_SET_BUS_WIDTH    || cmdctrl == SD_APP_OP_COND   ||
-	    cmdctrl == SD_APP_SEND_SCR         || cmdctrl == SD_APP_SD_STATUS ||
-	    cmdctrl == SD_APP_SEND_NUM_WR_BLKS)
+	/*
+	 * Opcode numbers alone don't identify an ACMD: CMD6 (SWITCH) and
+	 * CMD13 (SEND_STATUS) share numbers with ACMD6/ACMD13. Flag only the
+	 * command that follows a CMD55.
+	 */
+	if (host->app_cmd)
 		cmdctrl |= CMD_APP_CMD;
+	host->app_cmd = cmd->opcode == MMC_APP_CMD;
 
 	if (cmd->flags & MMC_RSP_PRESENT)
 		cmdctrl |= CMD_NEED_RSP;
@@ -613,7 +620,14 @@ static int moxart_probe(struct platform_device *pdev)
 	host->sysclk = clk_get_rate(clk);
 	host->cd_high = mmc->caps2 & MMC_CAP2_CD_ACTIVE_HIGH;
 	/* above the depth are other features */
-	host->fifo_width = (readl(host->base + REG_FEATURE) & 0xff) << 2;
+	/*
+	 * On the FTSDC010 revision in GM812x, +0x44 is the MMC interrupt
+	 * response time register (reset 0x42); FIFO depth (words) is at +0x9C.
+	 */
+	if (of_device_is_compatible(dev->of_node, "faraday,ftsdc010"))
+		host->fifo_width = (readl(host->base + REG_FEATURE_FTSDC010) & 0xff) << 2;
+	else
+		host->fifo_width = (readl(host->base + REG_FEATURE) & 0xff) << 2;
 	host->dma_chan_tx = dma_request_chan(dev, "tx");
 	host->dma_chan_rx = dma_request_chan(dev, "rx");
 
@@ -690,7 +704,7 @@ static int moxart_probe(struct platform_device *pdev)
 	if (ret)
 		goto out;
 
-	dev_dbg(dev, "IRQ=%d, FIFO is %d bytes\n", irq, host->fifo_width);
+	dev_info(dev, "IRQ=%d, FIFO is %d bytes\n", irq, host->fifo_width);
 
 	return 0;
```
</details>
