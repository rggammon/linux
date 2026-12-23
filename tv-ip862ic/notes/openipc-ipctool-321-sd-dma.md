**SD DMA on the TV-IP862IC: working, tested on silicon, patch below** (against `grainmedia-gm8126` `1d4648ab8`, so on top of #724). Built with the `test-gm8126-321-2` kernel config and RAM-booted with that rootfs; flash untouched.

**What was missing**

- **No DMA in the DT.** The SDC node had no `dmas`. Table 10-4 (AHB DMA REQ/ACK mapping) puts the SDC on **request 6, one line for both directions** (0–5 are SSP0–2 RX/TX, 9 NAND, 12–15 pwmtmr5–8).
- **The driver wants two channels.** `moxart-mmc` asks for `tx` and `rx`, but pl08x has one virtual slave channel per request line, so the second request for line 6 fails and the driver silently stays in PIO.
  - The patch asks for `rx-tx` when neither exists and uses that one channel both ways.
  - One `dma_slave_config` carries the data window as both `src_addr` and `dst_addr`; the probe used to write `0` into the other direction's address.
  - The shared channel is released once.
- **One segment per request.** `mmc->max_segs` was never set, so it stayed at 1. Each request could only cover physically contiguous pages, so size depended on page-cache layout. In earlier runs I saw anything from ~50 KiB down to single-block CMD17 reads at ~0.2 MB/s, with PIO and DMA alike. With DMA the patch sets `max_segs = 128`; PIO stays at one segment.

**Results, 480 MiB card, cold-cache 32 MiB raw reads**

For the comparison a test build had a `use_dma` knob (not in the patch). "CPU left" is a shell busy-loop running alongside, as a fraction of its idle rate.

| | time | speed | CPU left | requests | interrupts |
|---|---|---|---|---|---|
| DMA (3 runs, plus 1 after PIO) | 4.00–4.02 s | **8.0 MB/s** | **85–88%** | 258 × 128 KiB | 258 DMA, 0 SDC |
| PIO (2 runs) | 5.10–5.14 s | 6.2 MB/s | **16%** | 258 × 128 KiB | ~670 SDC |

- The md5 of a fixed 4 MiB region is the same in every run.
- No `mmc`/`moxart` errors.

The PIO number is the real gain. `moxart_transfer_pio()` busy-waits on each FIFO fill inside the interrupt handler, so on this single core an SD transfer holds off nearly everything else. That matters for recording.

**Write, DMA:** a 32 MiB random file through vfat, `cp` + `sync`:

- 10.9 s, 2.9 MB/s; this card is probably the limit, given 8 MB/s reads;
- 82% CPU left;
- read back after `drop_caches`, md5 identical;
- the test file was deleted afterwards.

**Not in the patch**

- **`DMA_TYPE` bits `[9:8]`** (Table 25-7: 00 single, 01 burst 4, 10 burst 8; the vendor's `sd.h` uses burst 4). I tried burst 4 with a matching `maxburst` = 4. It completed, but my 32 MiB read took ~170 s with an interrupt per 512 bytes, and a single-transfer run straight after was slow too. Single transfers already reach 8 MB/s, so I left both at their single defaults. Partway through, the stuck run showed `DATA_CONTROL` = `0x129`.
- **Automount:** OpenIPC's `mdev` mounts the card read-write as soon as it appears.

<details><summary>Patch</summary>

```diff
diff --git a/arch/arm/boot/dts/grainmedia/gm8126.dtsi b/arch/arm/boot/dts/grainmedia/gm8126.dtsi
index 3f5010179..7fec2916a 100644
--- a/arch/arm/boot/dts/grainmedia/gm8126.dtsi
+++ b/arch/arm/boot/dts/grainmedia/gm8126.dtsi
@@ -80,6 +80,9 @@ sdc: mmc@92800000 {
 			reg = <0x92800000 0x1000>;
 			interrupts = <15 IRQ_TYPE_LEVEL_HIGH>;
 			clocks = <&pmu GM8126_CLK_SDC>;
+			/* AHB DMA request 6, both directions (Table 10-4) */
+			dmas = <&dmac 6 1>;
+			dma-names = "rx-tx";
 			pinctrl-names = "default";
 			pinctrl-0 = <&sdc_pins>;
 			status = "disabled";
diff --git a/drivers/mmc/host/moxart-mmc.c b/drivers/mmc/host/moxart-mmc.c
index 8c02539f4..680a014fd 100644
--- a/drivers/mmc/host/moxart-mmc.c
+++ b/drivers/mmc/host/moxart-mmc.c
@@ -290,6 +290,25 @@ static bool moxart_use_dma(struct moxart_host *host)
 	return (host->data_len > host->fifo_width) && host->have_dma;
 }
 
+/*
+ * One configuration serves both directions: a single request line (and so a
+ * single channel) may carry reads and writes, and the DMA engine takes the
+ * device address from src_addr or dst_addr by the transfer's direction.
+ */
+static void moxart_dma_config(struct moxart_host *host, struct dma_chan *chan)
+{
+	struct dma_slave_config cfg = {
+		.src_addr = host->reg_phys + REG_DATA_WINDOW,
+		.dst_addr = host->reg_phys + REG_DATA_WINDOW,
+		.src_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES,
+		.dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES,
+		.src_maxburst = 1,
+		.dst_maxburst = 1,
+	};
+
+	dmaengine_slave_config(chan, &cfg);
+}
+
 static void moxart_transfer_dma(struct mmc_data *data, struct moxart_host *host)
 {
 	u32 len, dir_slave;
@@ -621,7 +640,6 @@ static int moxart_probe(struct platform_device *pdev)
 	struct resource *res_mmc;
 	struct mmc_host *mmc;
 	struct moxart_host *host = NULL;
-	struct dma_slave_config cfg;
 	struct clk *clk;
 	void __iomem *reg_mmc;
 	int irq, ret;
@@ -671,6 +689,12 @@ static int moxart_probe(struct platform_device *pdev)
 	host->fifo_width = (host->fifo_width & 0xff) << 2;
 	host->dma_chan_tx = dma_request_chan(dev, "tx");
 	host->dma_chan_rx = dma_request_chan(dev, "rx");
+	/* one request line for both directions (the GM812x's AHB DMA request 6) */
+	if (PTR_ERR_OR_ZERO(host->dma_chan_tx) == -ENODEV &&
+	    PTR_ERR_OR_ZERO(host->dma_chan_rx) == -ENODEV) {
+		host->dma_chan_rx = dma_request_chan(dev, "rx-tx");
+		host->dma_chan_tx = host->dma_chan_rx;
+	}
 
 	spin_lock_init(&host->lock);
 
@@ -705,19 +729,12 @@ static int moxart_probe(struct platform_device *pdev)
 			 host->dma_chan_tx, host->dma_chan_rx);
 		host->have_dma = true;
 
-		memset(&cfg, 0, sizeof(cfg));
-		cfg.src_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
-		cfg.dst_addr_width = DMA_SLAVE_BUSWIDTH_4_BYTES;
-
-		cfg.direction = DMA_MEM_TO_DEV;
-		cfg.src_addr = 0;
-		cfg.dst_addr = host->reg_phys + REG_DATA_WINDOW;
-		dmaengine_slave_config(host->dma_chan_tx, &cfg);
+		moxart_dma_config(host, host->dma_chan_tx);
+		if (host->dma_chan_rx != host->dma_chan_tx)
+			moxart_dma_config(host, host->dma_chan_rx);
 
-		cfg.direction = DMA_DEV_TO_MEM;
-		cfg.src_addr = host->reg_phys + REG_DATA_WINDOW;
-		cfg.dst_addr = 0;
-		dmaengine_slave_config(host->dma_chan_rx, &cfg);
+		/* the DMA engine walks a scatterlist; PIO stays at one segment */
+		mmc->max_segs = 128;
 
 		mmc->max_seg_size = min3(mmc->max_req_size,
 			dma_get_max_seg_size(host->dma_chan_rx->device->dev),
@@ -745,12 +762,14 @@ static int moxart_probe(struct platform_device *pdev)
 	if (ret)
 		goto out;
 
-	dev_info(dev, "IRQ=%d, FIFO is %d bytes\n", irq, host->fifo_width);
+	dev_info(dev, "IRQ=%d, FIFO is %d bytes, %s\n", irq, host->fifo_width,
+		 host->have_dma ? "DMA" : "PIO");
 
 	return 0;
 
 out:
-	if (!IS_ERR_OR_NULL(host->dma_chan_tx))
+	if (!IS_ERR_OR_NULL(host->dma_chan_tx) &&
+	    host->dma_chan_tx != host->dma_chan_rx)
 		dma_release_channel(host->dma_chan_tx);
 	if (!IS_ERR_OR_NULL(host->dma_chan_rx))
 		dma_release_channel(host->dma_chan_rx);
@@ -762,7 +781,8 @@ static void moxart_remove(struct platform_device *pdev)
 	struct mmc_host *mmc = dev_get_drvdata(&pdev->dev);
 	struct moxart_host *host = mmc_priv(mmc);
 
-	if (!IS_ERR_OR_NULL(host->dma_chan_tx))
+	if (!IS_ERR_OR_NULL(host->dma_chan_tx) &&
+	    host->dma_chan_tx != host->dma_chan_rx)
 		dma_release_channel(host->dma_chan_tx);
 	if (!IS_ERR_OR_NULL(host->dma_chan_rx))
 		dma_release_channel(host->dma_chan_rx);
```
</details>