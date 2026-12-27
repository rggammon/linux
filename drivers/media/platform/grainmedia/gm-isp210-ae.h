/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef GM_ISP210_AE_H
#define GM_ISP210_AE_H

#include <linux/math64.h>
#include <linux/minmax.h>
#include <linux/types.h>

struct isp_ae_setting {
	u32 exposure;
	u32 gain;
	u32 digital;
};

static inline u32 isp_ae_gain(u32 index)
{
	return (16 + index % 16) << (index / 16);
}

static inline struct isp_ae_setting
isp_ae_next(struct isp_ae_setting previous, u32 y256, u32 target,
	    u32 extremes, bool auto_exposure, bool auto_gain, u32 maximum,
	    u32 line_rate)
{
	struct isp_ae_setting next = previous;
	u64 budget, best_error = U64_MAX;
	u32 ratio, i, period;

	ratio = div_u64((u64)target * 256 * 1024, max(y256, 1U));
	ratio = extremes >= 32 ? clamp(ratio, 819U, 1280U) :
				clamp(ratio, 683U, 1536U);
	budget = div_u64((u64)previous.exposure * isp_ae_gain(previous.gain) *
			 previous.digital * ratio, 1024);
	if (auto_exposure) {
		u32 gain = auto_gain ? 16 : isp_ae_gain(previous.gain);

		next.exposure = clamp_t(u64, div_u64(budget, gain * 1024),
					1, maximum);
		/* Quantize sufficiently short exposures to 60-Hz half-cycles. */
		period = line_rate / 120;
		if (period && next.exposure >= period && next.exposure < maximum)
			next.exposure = next.exposure / period * period;
		next.digital = 1024;
	}
	if (auto_gain) {
		for (i = 0; i <= 63; i++) {
			u64 product = (u64)next.exposure * isp_ae_gain(i) *
				      next.digital;
			u64 error = product > budget ? product - budget : budget - product;

			if (error < best_error) {
				best_error = error;
				next.gain = i;
			}
		}
	}
	if (auto_exposure && next.exposure == maximum &&
	    (!auto_gain || next.gain == 63))
		next.digital = clamp_t(u64,
				       div_u64(budget, next.exposure * isp_ae_gain(next.gain)),
				       1024, 2048);
	return next;
}

#endif
