// SPDX-License-Identifier: GPL-2.0-only
/*
 * GM8126 ISP210: fixed 1280x800 Bayer input, centered 1280x720 YCbCr output.
 * Register definitions: GM8126 rev 0.4, chapters 4 and 20.
 */

#include <linux/bitfield.h>
#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/dma-mapping.h>
#include <linux/interrupt.h>
#include <linux/ktime.h>
#include <linux/math64.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/pm_runtime.h>
#include <linux/regmap.h>
#include <linux/unaligned.h>
#include <linux/workqueue.h>
#include <media/v4l2-async.h>
#include <media/v4l2-ctrls.h>
#include <media/v4l2-device.h>
#include <media/v4l2-fwnode.h>
#include <media/v4l2-subdev.h>

#include "gm-isp210-ae.h"

#define PMU_POWER		0x0c
#define PMU_ISP_OFF		BIT(12)
#define ISP_FUNCTION		0x000
#define ISP_CAPTURE		BIT(31)
#define ISP_GAMMA		BIT(5)
#define ISP_AEWB			BIT(16)
#define ISP_STATISTICS_CONTROL	0x100
#define ISP_DMA_CONTROL		0x200
#define ISP_STATISTICS_PINGPONG	BIT(22)
#define ISP_STATISTICS_READY	0x3e0
#define ISP_STATUS		0x3e4
#define ISP_INTERRUPT		0x3e8
#define ISP_AE_INTERRUPT		BIT(0)
#define ISP_FRAME_START		BIT(17)
#define ISP_FRAME_END		BIT(18)
#define ISP_AE_READY		GENMASK(7, 0)
#define ISP_AE_BYTES		12292
#define ISP_AE_RECORD_BYTES	(4 + 8 * 8 * 12)
#define ISP_AWB_BYTES		98308
#define ISP_GUARD_BYTES		128
#define ISP_GUARD_VALUE		0xa5
#define ISP_RESET		0x008
#define ISP_SW_RESET		BIT(28)
#define ISP_RESET_DELAY		GENMASK(27, 24)
#define ISP_GAMMA_CONTROL	0x018
#define ISP_GAMMA_SINGLE_LUT	BIT(0)
#define ISP_PRECISION		0x050
#define ISP_BLACK_PRECISION	GENMASK(17, 16)
#define ISP_INTERRUPT_MASK	0x3ec
#define ISP_INPUT_SIZE		0x3d0
#define ISP_OUTPUT_SIZE		0x3d4
#define ISP_FRAME_COUNTER	0x3d8
#define ISP_TEST_PATTERN		0x3f8
#define ISP_INTERRUPTS		(GENMASK(31, 30) | GENMASK(27, 22) | \
				 GENMASK(20, 15) | BIT(12) | BIT(8) | \
				 BIT(4) | BIT(0))
#define ISP_SINK			0
#define ISP_SOURCE		1
#define ISP_WIDTH		1280
#define ISP_SENSOR_HEIGHT	800
#define ISP_HEIGHT		720
#define ISP_CROP_TOP		40

struct isp_statistics_buffer {
	void *cpu;
	dma_addr_t dma;
	size_t bytes;
};

struct isp_statistics_event {
	u64 timestamp;
	u32 counter;
	u32 ready;
};

struct isp_statistics_snapshot {
	struct isp_statistics_event event;
	u64 samples;
	u64 no_buffer_frames;
	u64 guard_errors;
	u64 dma_errors;
	u32 bank;
	u8 data[ISP_AE_RECORD_BYTES];
};

struct gm_isp210 {
	struct v4l2_subdev sd;
	struct media_pad pads[2];
	struct v4l2_async_notifier notifier;
	struct v4l2_subdev *sensor;
	unsigned int sensor_pad;
	struct regmap *regs;
	struct regmap *pmu;
	struct clk *clk;
	/* Serializes active pad state and stream transitions. */
	struct mutex lock;
	bool streaming;
	struct isp_statistics_buffer statistics[4];
	struct isp_statistics_snapshot snapshot;
	struct isp_statistics_event pending[2];
	/* Protects IRQ/worker ownership and the debug-only snapshot. */
	spinlock_t statistics_lock;
	struct work_struct statistics_work;
	struct v4l2_ctrl_handler controls;
	struct v4l2_ctrl *exposure_controls[3];
	struct v4l2_ctrl *gain_controls[2];
	struct v4l2_ctrl *bias;
	struct v4l2_ctrl *vblank;
	struct v4l2_ctrl *sensor_exposure;
	struct v4l2_ctrl *sensor_gain;
	struct v4l2_ctrl *sensor_vblank;
	struct isp_ae_setting setting;
	u32 line_rate;
	u32 settle_frame;
	u32 last_y256;
	u64 changes;
	int ae_error;
	bool settled;
	bool settling;
	unsigned int pending_ready;
	unsigned int owned_ready;
	int statistics_irq;
	int misc_irq;
	bool statistics_running;
	bool statistics_irqs_enabled;
	bool dma_safe;
};

static void isp_ae_process(struct gm_isp210 *isp, const u8 *data, u32 frame);

static inline struct gm_isp210 *to_isp(struct v4l2_subdev *sd)
{
	return container_of(sd, struct gm_isp210, sd);
}

static bool isp_statistics_guards(struct gm_isp210 *isp)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(isp->statistics); i++) {
		struct isp_statistics_buffer *buffer = &isp->statistics[i];
		u8 *bytes = buffer->cpu;

		if (memchr_inv(bytes, ISP_GUARD_VALUE, ISP_GUARD_BYTES) ||
		    memchr_inv(bytes + ISP_GUARD_BYTES + buffer->bytes,
			       ISP_GUARD_VALUE, ISP_GUARD_BYTES))
			return false;
	}
	return true;
}

static void isp_statistics_work(struct work_struct *work)
{
	struct gm_isp210 *isp = container_of(work, struct gm_isp210,
					    statistics_work);
	struct isp_statistics_event events[2];
	unsigned long flags;
	unsigned int ready, bank, status;
	int ret;

	for (;;) {
		spin_lock_irqsave(&isp->statistics_lock, flags);
		ready = isp->pending_ready;
		memcpy(events, isp->pending, sizeof(events));
		isp->pending_ready = 0;
		spin_unlock_irqrestore(&isp->statistics_lock, flags);
		if (!ready || !READ_ONCE(isp->statistics_running))
			return;
		dma_rmb();
		ret = regmap_read(isp->regs, ISP_STATUS, &status);
		if (!ret && (status & (BIT(0) | BIT(4)))) {
			spin_lock_irqsave(&isp->statistics_lock, flags);
			isp->snapshot.dma_errors++;
			spin_unlock_irqrestore(&isp->statistics_lock, flags);
			dev_err_ratelimited(isp->sd.dev, "AE/AWB DMA status=%08x\n", status);
			ret = regmap_write(isp->regs, ISP_STATUS,
					   status & (BIT(0) | BIT(4)));
		}
		if (ret) {
			dev_err(isp->sd.dev, "statistics status access failed: %d\n", ret);
			return;
		}
		if (!isp_statistics_guards(isp)) {
			spin_lock_irqsave(&isp->statistics_lock, flags);
			isp->snapshot.guard_errors++;
			spin_unlock_irqrestore(&isp->statistics_lock, flags);
			dev_err(isp->sd.dev, "AE/AWB DMA guard corrupted\n");
			ret = regmap_update_bits(isp->regs, ISP_FUNCTION, ISP_AEWB, 0);
			if (ret)
				dev_err(isp->sd.dev, "statistics shutdown failed: %d\n", ret);
			ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
						 ISP_AE_INTERRUPT | ISP_FRAME_START,
						 ISP_AE_INTERRUPT | ISP_FRAME_START);
			if (ret)
				dev_err(isp->sd.dev, "statistics interrupt mask failed: %d\n", ret);
			else
				WRITE_ONCE(isp->statistics_running, false);
			return;
		}
		for (bank = 0; bank < 2; bank++) {
			u8 records[ISP_AE_RECORD_BYTES];

			if (!(ready & BIT(bank)))
				continue;
			memcpy(records, isp->statistics[bank].cpu + ISP_GUARD_BYTES,
			       sizeof(records));
			spin_lock_irqsave(&isp->statistics_lock, flags);
			memcpy(isp->snapshot.data, records, sizeof(records));
			isp->snapshot.event = events[bank];
			isp->snapshot.bank = bank;
			isp->snapshot.samples++;
			/* Non-overwrite DMA cannot refill this bank until after the copy. */
			ret = regmap_write(isp->regs, ISP_STATISTICS_READY,
					   0xf << (bank * 4));
			if (!ret)
				isp->owned_ready &= ~BIT(bank);
			spin_unlock_irqrestore(&isp->statistics_lock, flags);
			if (ret) {
				dev_err(isp->sd.dev, "AE buffer release failed: %d\n", ret);
				spin_lock_irqsave(&isp->statistics_lock, flags);
				isp->snapshot.dma_errors++;
				spin_unlock_irqrestore(&isp->statistics_lock, flags);
				return;
			}
			isp_ae_process(isp, records, events[bank].counter & 0xffff);
		}
	}
}

static irqreturn_t isp_statistics_irq(int irq, void *data)
{
	struct gm_isp210 *isp = data;
	struct isp_statistics_event event;
	unsigned long flags;
	unsigned int interrupt, bank;
	int ret;

	if (!READ_ONCE(isp->statistics_running))
		return IRQ_NONE;
	ret = regmap_read(isp->regs, ISP_INTERRUPT, &interrupt);
	if (ret)
		goto error;
	interrupt &= irq == isp->statistics_irq ? ISP_AE_INTERRUPT : ISP_FRAME_START;
	if (!interrupt)
		return IRQ_NONE;
	event.timestamp = ktime_get_ns();
	ret = regmap_read(isp->regs, ISP_FRAME_COUNTER, &event.counter);
	if (ret)
		goto error;
	spin_lock_irqsave(&isp->statistics_lock, flags);
	ret = regmap_read(isp->regs, ISP_STATISTICS_READY, &event.ready);
	if (ret) {
		spin_unlock_irqrestore(&isp->statistics_lock, flags);
		goto error;
	}
	if ((interrupt & ISP_FRAME_START) &&
	    (event.ready & ISP_AE_READY) == ISP_AE_READY)
		isp->snapshot.no_buffer_frames++;
	if (interrupt & ISP_AE_INTERRUPT) {
		for (bank = 0; bank < 2; bank++) {
			if ((event.ready & (0xf << (bank * 4))) !=
			    (0xf << (bank * 4)) || (isp->owned_ready & BIT(bank)))
				continue;
			isp->pending[bank] = event;
			isp->pending_ready |= BIT(bank);
			isp->owned_ready |= BIT(bank);
		}
	}
	spin_unlock_irqrestore(&isp->statistics_lock, flags);
	ret = regmap_write(isp->regs, ISP_INTERRUPT, interrupt);
	if (ret)
		goto error;
	if (interrupt & ISP_AE_INTERRUPT)
		schedule_work(&isp->statistics_work);
	return IRQ_HANDLED;

error:
	spin_lock_irqsave(&isp->statistics_lock, flags);
	isp->snapshot.dma_errors++;
	spin_unlock_irqrestore(&isp->statistics_lock, flags);
	dev_err_ratelimited(isp->sd.dev, "statistics IRQ access failed: %d\n", ret);
	return IRQ_HANDLED;
}

static void isp_statistics_free(struct gm_isp210 *isp)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(isp->statistics); i++) {
		struct isp_statistics_buffer *buffer = &isp->statistics[i];

		if (buffer->cpu)
			dma_free_coherent(isp->sd.dev,
					  buffer->bytes + 2 * ISP_GUARD_BYTES,
					  buffer->cpu, buffer->dma);
		buffer->cpu = NULL;
	}
}

static int isp_statistics_setup(struct gm_isp210 *isp)
{
	unsigned long flags;
	unsigned int i, value;
	int ret;

	spin_lock_irqsave(&isp->statistics_lock, flags);
	memset(&isp->snapshot, 0, sizeof(isp->snapshot));
	isp->pending_ready = 0;
	isp->owned_ready = 0;
	spin_unlock_irqrestore(&isp->statistics_lock, flags);
	v4l2_ctrl_lock(isp->exposure_controls[0]);
	isp->ae_error = 0;
	isp->settled = false;
	isp->settling = false;
	isp->changes = 0;
	ret = regmap_update_bits(isp->regs, 0x098,
				 GENMASK(27, 16) | GENMASK(11, 0),
				 isp->setting.digital | isp->setting.digital << 16);
	if (!ret)
		ret = regmap_update_bits(isp->regs, 0x09c, GENMASK(11, 0),
					 isp->setting.digital);
	v4l2_ctrl_unlock(isp->exposure_controls[0]);
	if (ret)
		return ret;
	for (i = 0; i < ARRAY_SIZE(isp->statistics); i++) {
		struct isp_statistics_buffer *buffer = &isp->statistics[i];
		u32 address = (buffer->dma + ISP_GUARD_BYTES) >> 2;

		memset(buffer->cpu, ISP_GUARD_VALUE,
		       buffer->bytes + 2 * ISP_GUARD_BYTES);
		ret = regmap_write(isp->regs, 0x290 + i * 4, address);
		if (ret)
			return ret;
		ret = regmap_read(isp->regs, 0x290 + i * 4, &value);
		if (ret)
			return ret;
		if (value != address)
			return dev_err_probe(isp->sd.dev, -EIO,
					     "statistics base %u readback mismatch\n", i);
	}
	ret = regmap_update_bits(isp->regs, ISP_DMA_CONTROL,
				 ISP_STATISTICS_PINGPONG, ISP_STATISTICS_PINGPONG);
	if (ret)
		return ret;
	/* Only AE is configured; shared AWB DMA has valid guarded destinations. */
	ret = regmap_write(isp->regs, ISP_STATISTICS_CONTROL, 0x510);
	if (ret)
		return ret;
	ret = regmap_write(isp->regs, 0x110, 0x00080008);
	if (!ret)
		ret = regmap_write(isp->regs, 0x114, 0x0058009e);
	if (!ret)
		ret = regmap_write(isp->regs, 0x118, 0x00080008);
	if (!ret)
		ret = regmap_write(isp->regs, 0x11c, 0);
	if (!ret)
		ret = regmap_write(isp->regs, 0x120, 0xffff0000);
	if (!ret)
		ret = regmap_write(isp->regs, ISP_STATISTICS_READY, 0xffff);
	if (!ret)
		ret = regmap_write(isp->regs, ISP_INTERRUPT,
				   ISP_AE_INTERRUPT | ISP_FRAME_START);
	if (ret)
		return ret;
	dma_wmb();
	isp->dma_safe = false;
	WRITE_ONCE(isp->statistics_running, true);
	ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
				 ISP_AE_INTERRUPT | ISP_FRAME_START, 0);
	if (ret)
		return ret;
	enable_irq(isp->statistics_irq);
	enable_irq(isp->misc_irq);
	isp->statistics_irqs_enabled = true;
	return 0;
}

static int isp_statistics_stop(struct gm_isp210 *isp)
{
	unsigned int function, status;
	int ret, mask_ret;

	if (isp->statistics_irqs_enabled) {
		disable_irq(isp->statistics_irq);
		disable_irq(isp->misc_irq);
		isp->statistics_irqs_enabled = false;
	}
	WRITE_ONCE(isp->statistics_running, false);
	ret = regmap_update_bits(isp->regs, ISP_FUNCTION, ISP_AEWB, 0);
	mask_ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
				      ISP_AE_INTERRUPT | ISP_FRAME_START,
				      ISP_AE_INTERRUPT | ISP_FRAME_START);
	synchronize_irq(isp->statistics_irq);
	synchronize_irq(isp->misc_irq);
	cancel_work_sync(&isp->statistics_work);
	if (!ret)
		ret = mask_ret;
	if (!ret)
		ret = regmap_read(isp->regs, ISP_FUNCTION, &function);
	if (!ret && (function & ISP_CAPTURE)) {
		ret = regmap_write(isp->regs, ISP_STATUS, ISP_FRAME_END);
		if (!ret)
			ret = regmap_read_poll_timeout(isp->regs, ISP_STATUS, status,
						       status & ISP_FRAME_END,
						       1000, 100000);
	}
	if (ret) {
		dev_err(isp->sd.dev, "statistics drain failed: %d; resetting ISP\n", ret);
		mask_ret = regmap_write(isp->regs, ISP_RESET,
					ISP_SW_RESET | FIELD_PREP(ISP_RESET_DELAY, 15));
		if (!mask_ret)
			mask_ret = regmap_read_poll_timeout(isp->regs, ISP_RESET, status,
							    !(status & ISP_SW_RESET),
							    10, 100000);
		isp->dma_safe = !mask_ret;
		if (mask_ret)
			dev_err(isp->sd.dev, "statistics reset failed: %d\n", mask_ret);
	} else {
		isp->dma_safe = true;
	}
	dma_rmb();
	if (!isp_statistics_guards(isp)) {
		unsigned long flags;

		spin_lock_irqsave(&isp->statistics_lock, flags);
		isp->snapshot.guard_errors++;
		spin_unlock_irqrestore(&isp->statistics_lock, flags);
		dev_err(isp->sd.dev, "AE/AWB DMA guard corrupted at stop\n");
		if (!ret)
			ret = -EOVERFLOW;
	}
	return ret;
}

static int isp_ae_apply(struct gm_isp210 *isp, struct isp_ae_setting next)
{
	unsigned int frame;
	int ret;

	if (next.exposure != isp->setting.exposure) {
		ret = v4l2_ctrl_s_ctrl(isp->sensor_exposure, next.exposure);
		if (ret)
			return ret;
		isp->setting.exposure = next.exposure;
	}
	if (next.gain != isp->setting.gain) {
		ret = v4l2_ctrl_s_ctrl(isp->sensor_gain, next.gain);
		if (ret)
			return ret;
		isp->setting.gain = next.gain;
	}
	if (next.digital != isp->setting.digital) {
		ret = regmap_update_bits(isp->regs, 0x098,
					 GENMASK(27, 16) | GENMASK(11, 0),
					 next.digital | next.digital << 16);
		if (!ret)
			ret = regmap_update_bits(isp->regs, 0x09c,
						 GENMASK(11, 0), next.digital);
		if (ret)
			return ret;
		isp->setting.digital = next.digital;
	}
	ret = regmap_read(isp->regs, ISP_FRAME_COUNTER, &frame);
	if (ret)
		return ret;
	isp->settle_frame = (frame + 3) & 0xffff;
	isp->settling = true;
	return 0;
}

static void isp_ae_process(struct gm_isp210 *isp, const u8 *data, u32 frame)
{
	static const u32 targets[] = { 35, 44, 56, 70, 88, 111, 140 };
	struct isp_ae_setting next;
	u64 sum = 0;
	u32 i, extremes = 0, target, error;
	bool auto_exposure, auto_gain;
	int ret;

	v4l2_ctrl_lock(isp->exposure_controls[0]);
	if (!READ_ONCE(isp->statistics_running) || isp->ae_error)
		goto unlock;
	for (i = 0; i < 64; i++) {
		u32 value = get_unaligned_le24(data + 4 + i * 12);

		sum += value;
		if (value < 2 * 158 * 88 || value > 250 * 158 * 88)
			extremes++;
	}
	isp->last_y256 = div_u64(sum * 256, 64 * 158 * 88);
	if (isp->settling && (s16)(frame - isp->settle_frame) < 0)
		goto unlock;
	isp->settling = false;
	auto_exposure = isp->exposure_controls[0]->val == V4L2_EXPOSURE_AUTO;
	auto_gain = isp->gain_controls[0]->val;
	if (!auto_exposure && !auto_gain)
		goto unlock;
	target = targets[isp->bias->val] * 256;
	error = abs((int)isp->last_y256 - (int)target);
	if (error <= (isp->settled ? 6 : 3) * 256) {
		isp->settled = true;
		goto unlock;
	}
	isp->settled = false;
	next = isp_ae_next(isp->setting, isp->last_y256, target / 256,
			   extremes, auto_exposure, auto_gain,
			   min_t(u32, isp->exposure_controls[1]->maximum, 824),
			   isp->line_rate);
	if (next.exposure == isp->setting.exposure &&
	    next.gain == isp->setting.gain && next.digital == isp->setting.digital)
		goto unlock;
	ret = isp_ae_apply(isp, next);
	if (ret) {
		isp->ae_error = ret;
		dev_err(isp->sd.dev, "AE setting failed: %d; holding current settings\n", ret);
	} else {
		isp->changes++;
	}
unlock:
	v4l2_ctrl_unlock(isp->exposure_controls[0]);
}

static int isp_get_control(struct v4l2_ctrl *ctrl)
{
	struct gm_isp210 *isp = container_of(ctrl->handler, struct gm_isp210, controls);

	if (ctrl->id == V4L2_CID_EXPOSURE_AUTO) {
		isp->exposure_controls[1]->val = isp->setting.exposure;
		isp->exposure_controls[2]->val = isp->setting.digital;
	} else if (ctrl->id == V4L2_CID_AUTOGAIN) {
		isp->gain_controls[1]->val = isp->setting.gain;
	}
	return 0;
}

static int isp_set_control(struct v4l2_ctrl *ctrl)
{
	struct gm_isp210 *isp = container_of(ctrl->handler, struct gm_isp210, controls);
	struct isp_ae_setting next = isp->setting;
	int ret = 0;

	if (!isp->sensor)
		return -ENOLINK;
	switch (ctrl->id) {
	case V4L2_CID_VBLANK:
		if ((isp->exposure_controls[0]->val == V4L2_EXPOSURE_AUTO ||
		     isp->gain_controls[0]->val) && ctrl->val != 28)
			return -EBUSY;
		ret = v4l2_ctrl_s_ctrl(isp->sensor_vblank, ctrl->val);
		if (!ret)
			ret = __v4l2_ctrl_modify_range(isp->exposure_controls[1],
						       1, 800 + ctrl->val - 4, 1, 821);
		if (!ret)
			next.exposure = min_t(u32, next.exposure, 800 + ctrl->val - 4);
		break;
	case V4L2_CID_EXPOSURE_AUTO:
		if (ctrl->val == V4L2_EXPOSURE_AUTO && isp->vblank->val != 28)
			return -EBUSY;
		if (ctrl->val == V4L2_EXPOSURE_MANUAL) {
			next.exposure = isp->exposure_controls[1]->val;
			next.digital = isp->exposure_controls[2]->val;
		}
		break;
	case V4L2_CID_AUTOGAIN:
		if (ctrl->val && isp->vblank->val != 28)
			return -EBUSY;
		if (!ctrl->val)
			next.gain = isp->gain_controls[1]->val;
		break;
	case V4L2_CID_AUTO_EXPOSURE_BIAS:
		isp->settled = false;
		break;
	default:
		return -EINVAL;
	}
	if (!ret && READ_ONCE(isp->statistics_running)) {
		ret = isp_ae_apply(isp, next);
	} else if (!ret) {
		ret = v4l2_ctrl_s_ctrl(isp->sensor_exposure, next.exposure);
		if (!ret)
			ret = v4l2_ctrl_s_ctrl(isp->sensor_gain, next.gain);
		if (!ret)
			isp->setting = next;
	}
	if (ret)
		dev_err(isp->sd.dev, "ISP control %#x failed: %d\n", ctrl->id, ret);
	else
		isp->settled = false;
	return ret;
}

static const struct v4l2_ctrl_ops isp_control_ops = {
	.s_ctrl = isp_set_control,
	.g_volatile_ctrl = isp_get_control,
};

static int isp_init_controls(struct gm_isp210 *isp)
{
	static const s64 bias[] = { -1000, -667, -333, 0, 333, 667, 1000 };
	struct v4l2_ctrl_handler *handler = &isp->controls;
	struct v4l2_ctrl *pixel_rate, *hblank, *ctrl;
	s64 rate;
	u32 blank;
	int ret;

	isp->sensor_exposure = v4l2_ctrl_find(isp->sensor->ctrl_handler, V4L2_CID_EXPOSURE);
	isp->sensor_gain = v4l2_ctrl_find(isp->sensor->ctrl_handler, V4L2_CID_ANALOGUE_GAIN);
	isp->sensor_vblank = v4l2_ctrl_find(isp->sensor->ctrl_handler, V4L2_CID_VBLANK);
	pixel_rate = v4l2_ctrl_find(isp->sensor->ctrl_handler, V4L2_CID_PIXEL_RATE);
	hblank = v4l2_ctrl_find(isp->sensor->ctrl_handler, V4L2_CID_HBLANK);
	if (!isp->sensor_exposure || !isp->sensor_gain || !isp->sensor_vblank ||
	    !pixel_rate || !hblank)
		return dev_err_probe(isp->sd.dev, -EINVAL, "missing sensor AE controls\n");
	rate = v4l2_ctrl_g_ctrl_int64(pixel_rate);
	blank = v4l2_ctrl_g_ctrl(hblank);
	isp->line_rate = div_s64(rate, ISP_WIDTH + blank);
	isp->setting = (struct isp_ae_setting) {
		.exposure = v4l2_ctrl_g_ctrl(isp->sensor_exposure),
		.gain = v4l2_ctrl_g_ctrl(isp->sensor_gain),
		.digital = 1024,
	};
	v4l2_ctrl_handler_free(handler);
	v4l2_ctrl_handler_init(handler, 10);
	isp->exposure_controls[0] = v4l2_ctrl_new_std_menu(handler, &isp_control_ops,
							   V4L2_CID_EXPOSURE_AUTO,
							   V4L2_EXPOSURE_MANUAL, 0,
							   V4L2_EXPOSURE_MANUAL);
	isp->exposure_controls[1] = v4l2_ctrl_new_std(handler, &isp_control_ops,
						      V4L2_CID_EXPOSURE, 1,
						      isp->sensor_exposure->maximum,
						      1, isp->setting.exposure);
	isp->exposure_controls[2] = v4l2_ctrl_new_std(handler, &isp_control_ops,
						      V4L2_CID_DIGITAL_GAIN,
						      1024, 2048, 1, 1024);
	isp->gain_controls[0] = v4l2_ctrl_new_std(handler, &isp_control_ops,
						  V4L2_CID_AUTOGAIN, 0, 1, 1, 0);
	isp->gain_controls[1] = v4l2_ctrl_new_std(handler, &isp_control_ops,
						  V4L2_CID_ANALOGUE_GAIN,
						  0, 63, 1, isp->setting.gain);
	isp->bias = v4l2_ctrl_new_int_menu(handler, &isp_control_ops,
					   V4L2_CID_AUTO_EXPOSURE_BIAS,
					   ARRAY_SIZE(bias) - 1, 3, bias);
	isp->vblank = v4l2_ctrl_new_std(handler, &isp_control_ops,
					V4L2_CID_VBLANK, 28,
					isp->sensor_vblank->maximum, 1, 28);
	ctrl = v4l2_ctrl_new_std(handler, NULL, V4L2_CID_HBLANK, blank, blank, 1, blank);
	if (ctrl)
		ctrl->flags |= V4L2_CTRL_FLAG_READ_ONLY;
	v4l2_ctrl_new_std(handler, NULL, V4L2_CID_PIXEL_RATE, rate, rate, 1, rate);
	ret = handler->error;
	if (ret)
		return ret;
	v4l2_ctrl_auto_cluster(ARRAY_SIZE(isp->exposure_controls),
			       isp->exposure_controls, V4L2_EXPOSURE_MANUAL, true);
	v4l2_ctrl_auto_cluster(ARRAY_SIZE(isp->gain_controls),
			       isp->gain_controls, 0, true);
	isp->sd.ctrl_handler = handler;
	return 0;
}

static int isp_log_status(struct v4l2_subdev *sd)
{
	struct gm_isp210 *isp = to_isp(sd);
	struct isp_statistics_snapshot snapshot;
	unsigned long flags;

	spin_lock_irqsave(&isp->statistics_lock, flags);
	snapshot = isp->snapshot;
	spin_unlock_irqrestore(&isp->statistics_lock, flags);
	v4l2_ctrl_lock(isp->exposure_controls[0]);
	v4l2_info(sd, "AE Y256=%u exposure=%u gain=%u digital=%u changes=%llu error=%d\n",
		  isp->last_y256, isp->setting.exposure, isp->setting.gain,
		  isp->setting.digital, isp->changes, isp->ae_error);
	v4l2_ctrl_unlock(isp->exposure_controls[0]);
	v4l2_info(sd, "statistics frames=%llu blocked=%llu guards=%llu errors=%llu\n",
		  snapshot.samples, snapshot.no_buffer_frames,
		  snapshot.guard_errors, snapshot.dma_errors);
	return 0;
}

/*
 * Geometry and fixed coefficients match the measured stock day registers.
 * Only gamma is enabled after its three LUT banks have been initialized.
 */
static const struct reg_sequence isp_fixed_setup[] = {
	{ 0x00c, 0x00000000 },
	{ 0x014, 0x00000e21 },
	{ 0x020, 0x03200500 },
	{ 0x024, 0x00280000 },
	{ 0x028, 0x02d00500 },
	{ 0x02c, 0x000800a0 },
	{ 0x030, 0x02d00500 },
	{ 0x034, 0x00000000 },
	{ 0x038, 0x02d00500 },
	{ 0x03c, 0x00000005 },
	{ 0x058, 0x03030303 },
	{ 0x090, 0x07d404a4 },
	{ 0x094, 0x04000400 },
	{ 0x098, 0x04000400 },
	{ 0x09c, 0x00000400 },
	{ 0x0a0, 0x0f6a0526 },
	{ 0x0a4, 0x00000f2b },
	{ 0x0a8, 0x051a0f48 },
	{ 0x0ac, 0x00000f7c },
	{ 0x0b0, 0x0cb30031 },
	{ 0x0b4, 0x000006ef },
	{ 0x0b8, 0x0e540200 },
	{ 0x0bc, 0x00000fad },
	{ 0x0c0, 0x02590132 },
	{ 0x0c4, 0x00000074 },
	{ 0x0c8, 0x0ead0f54 },
	{ 0x0cc, 0x00000200 },
	{ 0x0ec, 0x01000100 },
	{ ISP_TEST_PATTERN, 0 },
};

/*
 * sRGB OETF sampled at i / 256, rounded to 10 bits. Interpolation at 12-bit
 * input precision differs from the analytic curve by at most two output LSB.
 */
static const u16 isp_srgb[] = {
	0, 51, 87, 113, 135, 153, 170, 185, 198, 211, 223, 235,
	245, 256, 265, 275, 284, 292, 301, 309, 317, 324, 332, 339,
	346, 353, 360, 366, 373, 379, 385, 392, 398, 403, 409, 415,
	420, 426, 431, 436, 442, 447, 452, 457, 462, 467, 472, 476,
	481, 486, 490, 495, 499, 504, 508, 512, 517, 521, 525, 529,
	533, 537, 541, 545, 549, 553, 557, 561, 565, 569, 572, 576,
	580, 584, 587, 591, 594, 598, 601, 605, 608, 612, 615, 619,
	622, 625, 629, 632, 635, 639, 642, 645, 648, 652, 655, 658,
	661, 664, 667, 670, 673, 676, 679, 682, 685, 688, 691, 694,
	697, 700, 703, 706, 709, 711, 714, 717, 720, 723, 725, 728,
	731, 734, 736, 739, 742, 744, 747, 750, 752, 755, 758, 760,
	763, 765, 768, 770, 773, 775, 778, 781, 783, 786, 788, 790,
	793, 795, 798, 800, 803, 805, 808, 810, 812, 815, 817, 819,
	822, 824, 826, 829, 831, 833, 836, 838, 840, 843, 845, 847,
	849, 852, 854, 856, 858, 860, 863, 865, 867, 869, 871, 874,
	876, 878, 880, 882, 884, 886, 889, 891, 893, 895, 897, 899,
	901, 903, 905, 907, 909, 911, 913, 915, 918, 920, 922, 924,
	926, 928, 930, 932, 934, 936, 938, 939, 941, 943, 945, 947,
	949, 951, 953, 955, 957, 959, 961, 963, 965, 966, 968, 970,
	972, 974, 976, 978, 980, 981, 983, 985, 987, 989, 991, 993,
	994, 996, 998, 1000, 1002, 1003, 1005, 1007, 1009, 1011, 1012, 1014,
	1016, 1018, 1019, 1021, 1023,
};

static u32 isp_gamma_value(unsigned int input)
{
	unsigned int index = input / 16;
	unsigned int fraction = input % 16;

	return DIV_ROUND_CLOSEST(isp_srgb[index] * (16 - fraction) +
				 isp_srgb[index + 1] * fraction, 16);
}

static int isp_load_gamma(struct gm_isp210 *isp)
{
	unsigned int bank, input, step, offset;
	int ret;

	for (bank = 0x1000; bank <= 0x5000; bank += 0x2000) {
		for (input = 0, offset = 0; input < 4096; input += 2 * step) {
			/* Two 10-bit entries per word; upper segments repeat entries. */
			step = input < 2048 ? 1 : input < 3072 ? 2 : 4;
			ret = regmap_write(isp->regs, bank + offset,
					   isp_gamma_value(input) |
					    isp_gamma_value(input + step) << 10);
			if (ret)
				return ret;
			offset += 4;
		}
	}
	return regmap_update_bits(isp->regs, ISP_GAMMA_CONTROL,
				  ISP_GAMMA_SINGLE_LUT, 0);
}

static void isp_fill_format(struct v4l2_mbus_framefmt *format, u32 pad)
{
	*format = (struct v4l2_mbus_framefmt) {
		.width = ISP_WIDTH,
		.height = pad == ISP_SINK ? ISP_SENSOR_HEIGHT : ISP_HEIGHT,
		.code = pad == ISP_SINK ? MEDIA_BUS_FMT_SBGGR10_1X10 :
					 MEDIA_BUS_FMT_UYVY8_2X8,
		.field = V4L2_FIELD_NONE,
		.colorspace = pad == ISP_SINK ? V4L2_COLORSPACE_RAW :
					       V4L2_COLORSPACE_SRGB,
		.ycbcr_enc = V4L2_YCBCR_ENC_601,
		.quantization = V4L2_QUANTIZATION_FULL_RANGE,
		.xfer_func = pad == ISP_SINK ? V4L2_XFER_FUNC_NONE :
					      V4L2_XFER_FUNC_SRGB,
	};
}

static int isp_init_state(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state)
{
	isp_fill_format(v4l2_subdev_state_get_format(state, ISP_SINK), ISP_SINK);
	isp_fill_format(v4l2_subdev_state_get_format(state, ISP_SOURCE), ISP_SOURCE);
	return 0;
}

static int isp_set_format(struct v4l2_subdev *sd,
			  struct v4l2_subdev_state *state,
			  struct v4l2_subdev_format *format)
{
	isp_fill_format(&format->format, format->pad);
	*v4l2_subdev_state_get_format(state, format->pad) = format->format;
	return 0;
}

static int isp_enum_code(struct v4l2_subdev *sd,
			 struct v4l2_subdev_state *state,
			 struct v4l2_subdev_mbus_code_enum *code)
{
	if (code->index)
		return -EINVAL;
	code->code = code->pad == ISP_SINK ? MEDIA_BUS_FMT_SBGGR10_1X10 :
					    MEDIA_BUS_FMT_UYVY8_2X8;
	return 0;
}

static int isp_enum_size(struct v4l2_subdev *sd,
			 struct v4l2_subdev_state *state,
			 struct v4l2_subdev_frame_size_enum *size)
{
	struct v4l2_mbus_framefmt format;

	isp_fill_format(&format, size->pad);
	if (size->index || size->code != format.code)
		return -EINVAL;
	size->min_width = format.width;
	size->max_width = format.width;
	size->min_height = format.height;
	size->max_height = format.height;
	return 0;
}

static int isp_get_selection(struct v4l2_subdev *sd,
			     struct v4l2_subdev_state *state,
			     struct v4l2_subdev_selection *selection)
{
	if (selection->pad != ISP_SINK)
		return -EINVAL;

	switch (selection->target) {
	case V4L2_SEL_TGT_CROP:
	case V4L2_SEL_TGT_CROP_DEFAULT:
		selection->r = (struct v4l2_rect) {
			.top = ISP_CROP_TOP,
			.width = ISP_WIDTH,
			.height = ISP_HEIGHT,
		};
		break;
	case V4L2_SEL_TGT_CROP_BOUNDS:
		selection->r = (struct v4l2_rect) {
			.width = ISP_WIDTH,
			.height = ISP_SENSOR_HEIGHT,
		};
		break;
	default:
		return -EINVAL;
	}
	return 0;
}

static int isp_check_input(struct gm_isp210 *isp)
{
	unsigned int first, last, size, output;
	u64 elapsed, fps1000;
	ktime_t start;
	int ret;

	ret = regmap_read(isp->regs, ISP_FRAME_COUNTER, &first);
	if (ret)
		return ret;
	start = ktime_get();
	msleep(1000);
	ret = regmap_read(isp->regs, ISP_FRAME_COUNTER, &last);
	if (ret)
		return ret;
	elapsed = ktime_to_ns(ktime_sub(ktime_get(), start));
	ret = regmap_read(isp->regs, ISP_INPUT_SIZE, &size);
	if (ret)
		return ret;
	ret = regmap_read(isp->regs, ISP_OUTPUT_SIZE, &output);
	if (ret)
		return ret;
	fps1000 = div64_u64((u64)((last - first) & 0xffff) *
			   NSEC_PER_SEC * 1000, elapsed);
	if (size != 0x02cf04ff || output != 0x02d00500 ||
	    fps1000 < 28000 || fps1000 > 32000) {
		dev_err(isp->sd.dev, "input not ready: size=%08x output=%08x fps1000=%llu\n",
			size, output, fps1000);
		return -EPIPE;
	}
	dev_info(isp->sd.dev, "input ready: size=%08x output=%08x fps1000=%llu\n",
		 size, output, fps1000);
	return 0;
}

static int isp_enable_streams(struct v4l2_subdev *sd,
			      struct v4l2_subdev_state *state,
			      u32 pad, u64 streams_mask)
{
	struct gm_isp210 *isp = to_isp(sd);
	struct v4l2_subdev_format format = {
		.which = V4L2_SUBDEV_FORMAT_ACTIVE,
		.pad = isp->sensor_pad,
	};
	unsigned int value;
	int ret, stop_ret;

	if (!isp->sensor)
		return -ENOLINK;
	ret = v4l2_subdev_call_state_active(isp->sensor, pad, get_fmt, &format);
	if (ret)
		return ret;
	if (format.format.width != ISP_WIDTH ||
	    format.format.height != ISP_SENSOR_HEIGHT ||
	    format.format.code != MEDIA_BUS_FMT_SBGGR10_1X10)
		return dev_err_probe(sd->dev, -EINVAL, "unsupported sensor format\n");

	ret = pm_runtime_resume_and_get(sd->dev);
	if (ret < 0)
		return ret;
	ret = regmap_write(isp->regs, ISP_RESET,
			   ISP_SW_RESET | FIELD_PREP(ISP_RESET_DELAY, 15));
	if (ret)
		goto suspend;
	ret = regmap_read_poll_timeout(isp->regs, ISP_RESET, value,
				       !(value & ISP_SW_RESET), 10, 100000);
	if (ret)
		goto suspend;
	ret = regmap_update_bits(isp->regs, ISP_INTERRUPT_MASK,
				 ISP_INTERRUPTS, ISP_INTERRUPTS);
	if (ret)
		goto suspend;
	ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
	if (ret)
		goto suspend;
	ret = regmap_multi_reg_write(isp->regs, isp_fixed_setup,
				     ARRAY_SIZE(isp_fixed_setup));
	if (ret)
		goto suspend;
	ret = regmap_update_bits(isp->regs, ISP_PRECISION, ISP_BLACK_PRECISION,
				 FIELD_PREP(ISP_BLACK_PRECISION, 2));
	if (ret)
		goto suspend;
	ret = isp_load_gamma(isp);
	if (ret)
		goto suspend;
	ret = isp_statistics_setup(isp);
	if (ret)
		goto suspend;
	ret = v4l2_subdev_enable_streams(isp->sensor, isp->sensor_pad, BIT_ULL(0));
	if (ret)
		goto suspend;
	ret = regmap_write(isp->regs, ISP_FUNCTION,
			   ISP_CAPTURE | ISP_GAMMA | ISP_AEWB);
	if (!ret)
		ret = isp_check_input(isp);
	if (ret) {
		isp_statistics_stop(isp);
		stop_ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
		if (stop_ret)
			dev_err(sd->dev, "ISP startup cleanup failed: %d\n", stop_ret);
		stop_ret = v4l2_subdev_disable_streams(isp->sensor, isp->sensor_pad,
						       BIT_ULL(0));
		if (stop_ret)
			dev_err(sd->dev, "sensor startup cleanup failed: %d\n",
				stop_ret);
		goto suspend;
	}
	isp->streaming = true;
	return 0;

suspend:
	dev_err(sd->dev, "stream startup failed: %d\n", ret);
	if (READ_ONCE(isp->statistics_running))
		isp_statistics_stop(isp);
	pm_runtime_put_sync_suspend(sd->dev);
	return ret;
}

static int isp_disable_streams(struct v4l2_subdev *sd,
			       struct v4l2_subdev_state *state,
			       u32 pad, u64 streams_mask)
{
	struct gm_isp210 *isp = to_isp(sd);
	int ret = 0, sensor_ret, pm_ret, function_ret;

	ret = isp_statistics_stop(isp);
	function_ret = regmap_write(isp->regs, ISP_FUNCTION, 0);
	if (!ret)
		ret = function_ret;
	sensor_ret = v4l2_subdev_disable_streams(isp->sensor, isp->sensor_pad,
						 BIT_ULL(0));
	if (sensor_ret)
		dev_err(sd->dev, "sensor stop failed: %d\n", sensor_ret);
	isp->streaming = false;
	pm_ret = pm_runtime_put_sync_suspend(sd->dev);
	if (!ret)
		ret = sensor_ret;
	if (!ret && pm_ret < 0)
		ret = pm_ret;
	if (ret)
		dev_err(sd->dev, "stream stop failed: %d\n", ret);

	/* An error would keep the stream marked as enabled and block a restart. */
	return 0;
}

static const struct v4l2_subdev_video_ops isp_video_ops = {
	.s_stream = v4l2_subdev_s_stream_helper,
};

static const struct v4l2_subdev_core_ops isp_core_ops = {
	.log_status = isp_log_status,
};

static const struct v4l2_subdev_pad_ops isp_pad_ops = {
	.enum_mbus_code = isp_enum_code,
	.enum_frame_size = isp_enum_size,
	.get_fmt = v4l2_subdev_get_fmt,
	.set_fmt = isp_set_format,
	.get_selection = isp_get_selection,
	.enable_streams = isp_enable_streams,
	.disable_streams = isp_disable_streams,
};

static const struct v4l2_subdev_ops isp_ops = {
	.core = &isp_core_ops,
	.video = &isp_video_ops,
	.pad = &isp_pad_ops,
};

static const struct v4l2_subdev_internal_ops isp_internal_ops = {
	.init_state = isp_init_state,
};

static const struct media_entity_operations isp_entity_ops = {
	.link_validate = v4l2_subdev_link_validate,
};

static int isp_bound(struct v4l2_async_notifier *notifier,
		     struct v4l2_subdev *sensor,
		      struct v4l2_async_connection *connection)
{
	struct gm_isp210 *isp = container_of(notifier, struct gm_isp210, notifier);
	int pad, ret;

	pad = media_entity_get_fwnode_pad(&sensor->entity,
					  connection->match.fwnode,
					 MEDIA_PAD_FL_SOURCE);
	if (pad < 0)
		return dev_err_probe(isp->sd.dev, pad, "missing sensor source pad\n");
	ret = media_create_pad_link(&sensor->entity, pad, &isp->sd.entity,
				    ISP_SINK, MEDIA_LNK_FL_ENABLED |
				    MEDIA_LNK_FL_IMMUTABLE);
	if (ret)
		return dev_err_probe(isp->sd.dev, ret, "sensor link failed\n");
	isp->sensor_pad = pad;
	isp->sensor = sensor;
	return isp_init_controls(isp);
}

static void isp_unbind(struct v4l2_async_notifier *notifier,
		       struct v4l2_subdev *sensor,
			struct v4l2_async_connection *connection)
{
	struct gm_isp210 *isp = container_of(notifier, struct gm_isp210, notifier);
	struct v4l2_subdev_state *state;
	struct v4l2_event event = { .type = V4L2_EVENT_EOS };
	int ret;

	/* The bridge must restore its clock before this sensor can stop. */
	v4l2_subdev_notify(&isp->sd, V4L2_DEVICE_NOTIFY_EVENT, &event);
	if (isp->streaming) {
		ret = v4l2_subdev_disable_streams(&isp->sd, ISP_SOURCE, BIT_ULL(0));
		if (ret)
			dev_err(isp->sd.dev, "unbind stop failed: %d\n", ret);
	}
	state = v4l2_subdev_lock_and_get_active_state(&isp->sd);
	isp->sensor = NULL;
	isp->sd.ctrl_handler = NULL;
	v4l2_subdev_unlock_state(state);
}

static const struct v4l2_async_notifier_operations isp_async_ops = {
	.bound = isp_bound,
	.unbind = isp_unbind,
};

static int isp_resume(struct device *dev)
{
	struct gm_isp210 *isp = to_isp(dev_get_drvdata(dev));
	int ret, power_ret;

	ret = regmap_update_bits(isp->pmu, PMU_POWER, PMU_ISP_OFF, 0);
	if (ret)
		return ret;
	ret = clk_prepare_enable(isp->clk);
	if (!ret)
		return 0;
	power_ret = regmap_update_bits(isp->pmu, PMU_POWER,
				       PMU_ISP_OFF, PMU_ISP_OFF);
	if (power_ret)
		dev_err(dev, "power cleanup failed: %d\n", power_ret);
	return ret;
}

static int isp_suspend(struct device *dev)
{
	struct gm_isp210 *isp = to_isp(dev_get_drvdata(dev));
	int ret;

	ret = regmap_update_bits(isp->pmu, PMU_POWER, PMU_ISP_OFF, PMU_ISP_OFF);
	if (ret)
		return ret;
	clk_disable_unprepare(isp->clk);
	return 0;
}

static int isp_probe(struct platform_device *pdev)
{
	static const struct regmap_config regmap_config = {
		.reg_bits = 32,
		.val_bits = 32,
		.reg_stride = 4,
		.max_register = 0x7ffc,
	};
	struct device *dev = &pdev->dev;
	struct v4l2_async_connection *connection;
	struct fwnode_handle *endpoint;
	struct gm_isp210 *isp;
	void __iomem *base;
	unsigned int i;
	int ret;

	isp = devm_kzalloc(dev, sizeof(*isp), GFP_KERNEL);
	if (!isp)
		return -ENOMEM;
	base = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(base))
		return PTR_ERR(base);
	isp->regs = devm_regmap_init_mmio(dev, base, &regmap_config);
	if (IS_ERR(isp->regs))
		return dev_err_probe(dev, PTR_ERR(isp->regs), "register map failed\n");
	isp->pmu = syscon_regmap_lookup_by_phandle(dev->of_node, "grainmedia,pmu");
	if (IS_ERR(isp->pmu))
		return dev_err_probe(dev, PTR_ERR(isp->pmu), "missing PMU\n");
	isp->clk = devm_clk_get(dev, NULL);
	if (IS_ERR(isp->clk))
		return dev_err_probe(dev, PTR_ERR(isp->clk), "missing ISP clock\n");

	v4l2_subdev_init(&isp->sd, &isp_ops);
	isp->sd.internal_ops = &isp_internal_ops;
	isp->sd.dev = dev;
	isp->sd.owner = THIS_MODULE;
	isp->sd.flags = V4L2_SUBDEV_FL_HAS_DEVNODE;
	strscpy(isp->sd.name, "gm-isp210", sizeof(isp->sd.name));
	isp->sd.entity.function = MEDIA_ENT_F_PROC_VIDEO_ISP;
	isp->sd.entity.ops = &isp_entity_ops;
	spin_lock_init(&isp->statistics_lock);
	INIT_WORK(&isp->statistics_work, isp_statistics_work);
	v4l2_ctrl_handler_init(&isp->controls, 0);
	isp->dma_safe = true;
	{
		ret = dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32));
		if (ret)
			return dev_err_probe(dev, ret, "statistics DMA mask failed\n");
		for (i = 0; i < ARRAY_SIZE(isp->statistics); i++) {
			struct isp_statistics_buffer *buffer = &isp->statistics[i];

			buffer->bytes = i < 2 ? ISP_AE_BYTES : ISP_AWB_BYTES;
			buffer->cpu = dma_alloc_coherent(dev,
							 buffer->bytes + 2 * ISP_GUARD_BYTES,
							 &buffer->dma, GFP_KERNEL);
			if (!buffer->cpu) {
				ret = -ENOMEM;
				goto free_statistics;
			}
		}
		isp->statistics_irq = platform_get_irq_byname(pdev, "statistics");
		if (isp->statistics_irq < 0) {
			ret = isp->statistics_irq;
			goto free_statistics;
		}
		isp->misc_irq = platform_get_irq_byname(pdev, "misc");
		if (isp->misc_irq < 0) {
			ret = isp->misc_irq;
			goto free_statistics;
		}
		ret = devm_request_irq(dev, isp->statistics_irq, isp_statistics_irq,
				       IRQF_NO_AUTOEN, dev_name(dev), isp);
		if (ret)
			goto free_statistics;
		ret = devm_request_irq(dev, isp->misc_irq, isp_statistics_irq,
				       IRQF_NO_AUTOEN, dev_name(dev), isp);
		if (ret)
			goto free_statistics;
	}
	isp->pads[ISP_SINK].flags = MEDIA_PAD_FL_SINK;
	isp->pads[ISP_SOURCE].flags = MEDIA_PAD_FL_SOURCE;
	ret = media_entity_pads_init(&isp->sd.entity, ARRAY_SIZE(isp->pads),
				     isp->pads);
	if (ret)
		goto free_statistics;
	mutex_init(&isp->lock);
	isp->sd.state_lock = &isp->lock;
	ret = v4l2_subdev_init_finalize(&isp->sd);
	if (ret)
		goto cleanup_entity;
	platform_set_drvdata(pdev, &isp->sd);
	pm_runtime_enable(dev);

	v4l2_async_subdev_nf_init(&isp->notifier, &isp->sd);
	isp->notifier.ops = &isp_async_ops;
	endpoint = fwnode_graph_get_endpoint_by_id(dev_fwnode(dev), ISP_SINK, 0, 0);
	if (!endpoint) {
		ret = dev_err_probe(dev, -EINVAL, "missing sensor endpoint\n");
		goto cleanup_notifier;
	}
	connection = v4l2_async_nf_add_fwnode_remote(&isp->notifier, endpoint,
						     struct v4l2_async_connection);
	fwnode_handle_put(endpoint);
	if (IS_ERR(connection)) {
		ret = dev_err_probe(dev, PTR_ERR(connection), "sensor match failed\n");
		goto cleanup_notifier;
	}
	ret = v4l2_async_nf_register(&isp->notifier);
	if (ret)
		goto cleanup_notifier;
	ret = v4l2_async_register_subdev(&isp->sd);
	if (!ret)
		return 0;
	v4l2_async_nf_unregister(&isp->notifier);
cleanup_notifier:
	v4l2_async_nf_cleanup(&isp->notifier);
	pm_runtime_disable(dev);
	v4l2_subdev_cleanup(&isp->sd);
cleanup_entity:
	mutex_destroy(&isp->lock);
	media_entity_cleanup(&isp->sd.entity);
free_statistics:
	v4l2_ctrl_handler_free(&isp->controls);
	isp_statistics_free(isp);
	return ret;
}

static void isp_remove(struct platform_device *pdev)
{
	struct v4l2_subdev *sd = platform_get_drvdata(pdev);
	struct gm_isp210 *isp = to_isp(sd);
	struct v4l2_event event = { .type = V4L2_EVENT_EOS };
	int ret;

	v4l2_subdev_notify(sd, V4L2_DEVICE_NOTIFY_EVENT, &event);
	if (isp->streaming) {
		ret = v4l2_subdev_disable_streams(sd, ISP_SOURCE, BIT_ULL(0));
		if (ret)
			dev_err(sd->dev, "remove stop failed: %d\n", ret);
	}
	v4l2_async_unregister_subdev(sd);
	v4l2_async_nf_unregister(&isp->notifier);
	v4l2_async_nf_cleanup(&isp->notifier);
	pm_runtime_disable(sd->dev);
	v4l2_subdev_cleanup(sd);
	media_entity_cleanup(&sd->entity);
	mutex_destroy(&isp->lock);
	v4l2_ctrl_handler_free(&isp->controls);
	if (isp->dma_safe)
		isp_statistics_free(isp);
	else
		dev_err(sd->dev, "retaining statistics buffers: DMA stop not proven\n");
}

static const struct dev_pm_ops isp_pm_ops = {
	RUNTIME_PM_OPS(isp_suspend, isp_resume, NULL)
};

static const struct of_device_id isp_of_match[] = {
	{ .compatible = "grainmedia,gm8126-isp210" },
	{ }
};
MODULE_DEVICE_TABLE(of, isp_of_match);

static struct platform_driver isp_driver = {
	.probe = isp_probe,
	.remove = isp_remove,
	.driver = {
		.name = "gm-isp210",
		.of_match_table = isp_of_match,
		.pm = pm_ptr(&isp_pm_ops),
	},
};
module_platform_driver(isp_driver);

MODULE_DESCRIPTION("Grain Media GM8126 ISP210");
MODULE_LICENSE("GPL");
