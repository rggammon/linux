SD DMA for the GM8126, on top of #724. Tested on a TRENDnet TV-IP862IC (details and the earlier review in OpenIPC/ipctool#321; follow-up tracking in OpenIPC/firmware#3320).

**Why:** without DMA, `moxart_transfer_pio()` busy-waits on each FIFO fill inside the interrupt handler, so on this single core an SD transfer holds off nearly everything else. That matters for recording.

**Changes**

- **DT:** `gm8126.dtsi` gives the SDC `dmas = <&dmac 6 1>` and `dma-names = "rx-tx"`. Table 10-4 puts the SDC on AHB DMA request 6, one line for both directions.
- **One channel both ways:** pl08x has one virtual slave channel per request line, so the second request for line 6 fails and the driver used to stay in PIO without saying so.
  - When neither `tx` nor `rx` exists, `moxart-mmc` now requests `rx-tx` and uses that channel in both directions. One `dma_slave_config` gives the data window as both `src_addr` and `dst_addr`.
  - The shared channel is released once.
  - Two-channel DTs (MOXA ART) are unchanged.
- **`max_segs = 128` with DMA.** It was never set, so it stayed at 1, and request size depended on how the page cache was laid out, down to ~0.2 MB/s single-block reads. PIO keeps one segment.
- **Smaller items:**
  - the probe message says DMA or PIO;
  - the binding text allows `"rx-tx"`.

**Results on silicon:** 480 MiB SDSC card, cold-cache 32 MiB raw reads, with a busy-loop alongside measuring how much CPU is left.

| | time | speed | CPU left | interrupts |
|---|---|---|---|---|
| DMA | 4.00–4.02 s | 8.0 MB/s | 85–88% | 258 DMA, 0 SDC |
| PIO | 5.10–5.14 s | 6.2 MB/s | 16% | ~670 SDC |

- A fixed 4 MiB region read back with the same md5 in every run, with no `mmc`/`moxart` errors.
- A 32 MiB vfat write took 10.9 s with DMA, with 82% CPU left. It read back identical after `drop_caches`.

**Left as is:** burst mode (`DMA_TYPE` bits `[9:8]`, the vendor's burst 4). It completed, but slowly, with an interrupt every 512 bytes; single transfers already reach the card's speed.

`checkpatch`: no errors. It warns about the `Co-authored-by` tag and about combining the binding text with the driver, as #724 also did.
