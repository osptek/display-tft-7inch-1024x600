// SPDX-License-Identifier: GPL-2.0+
/*
 * DRM driver for Jadard/Fitipower JD9165 1024x600 2-Lane MIPI-DSI panel
 *
 * This example is from the open-source sharing by engineers of Yuying Optoelectronics (鱼鹰光电)
 * on Github.com/osptek. Welcome to provide improvement suggestions.
 *
 * 本例程来源于鱼鹰光电的工程师的开源分享 Github.com/osptek，欢迎提出改进意见
 */

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_print.h>

#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

struct jadard;

struct jadard_panel_desc {
	const struct drm_display_mode mode;
	unsigned int lanes;
	enum mipi_dsi_pixel_format format;
	int (*init)(struct jadard *jadard);
	unsigned long flags;
};

struct jadard {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	const struct jadard_panel_desc *desc;
	enum drm_panel_orientation orientation;
	struct gpio_desc *reset;
};

static inline struct jadard *panel_to_jadard(struct drm_panel *panel)
{
	return container_of(panel, struct jadard, panel);
}

static int jd9165_1024x600_init(struct jadard *jadard)
{
	struct mipi_dsi_multi_context ctx = { .dsi = jadard->dsi };

	/* Page select / pad mapping control */
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0xF7, 0x49, 0x61, 0x02, 0x00);

	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x01);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x04, 0x0C);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x05, 0x08);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0B, 0x13);
	/* 0x11 = 2 lanes, 0x12 = 3 lanes, 0x13 = 4 lanes */
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0B, 0x11);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x1F, 0x05); /* mipi_hs_settle */

	mipi_dsi_dcs_write_seq_multi(&ctx, 0x23, 0x38);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x28, 0x18);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x29, 0x29);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x2A, 0x01);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x2B, 0x29);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x2C, 0x01);

	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x02);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x00, 0x05);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x01, 0x22);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x02, 0x08);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x03, 0x12);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x04, 0x16);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x05, 0x64);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x06, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x07, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x08, 0x78);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x09, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0A, 0x04);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0B, 0x16, 0x17, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x07, 0x07, 0x09);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0C, 0x09, 0x1E, 0x1E, 0x1C, 0x1C, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0D, 0x0A, 0x05, 0x0B, 0x0D, 0x0D, 0x0D, 0x11, 0x10, 0x06, 0x06, 0x08);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0E, 0x08, 0x1F, 0x1F, 0x1D, 0x1D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0F, 0x0A, 0x05, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1D, 0x1D, 0x1F);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x10, 0x1F, 0x08, 0x08, 0x06, 0x06, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x11, 0x16, 0x17, 0x0D, 0x0B, 0x0D, 0x0D, 0x11, 0x10, 0x1C, 0x1C, 0x1E);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x12, 0x1E, 0x09, 0x09, 0x07, 0x07, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D, 0x0D);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x13, 0x00, 0x00, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x14, 0x00, 0x00, 0x41, 0x41);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x15, 0x00, 0x00, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x17, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x18, 0x85);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x19, 0x06, 0x09);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x1A, 0x05, 0x08);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x1B, 0x0A, 0x04);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x26, 0x00);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x27, 0x00);

	/* Gamma */
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x06);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x12, 0x3F, 0x26, 0x27, 0x35, 0x2D, 0x34, 0x3F, 0x3F, 0x3F, 0x35, 0x2A, 0x20, 0x16, 0x08);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x13, 0x3F, 0x26, 0x28, 0x35, 0x27, 0x29, 0x29, 0x2F, 0x35, 0x2F, 0x26, 0x20, 0x16, 0x08);

	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x0A);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x02, 0x4F);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0B, 0x40);

	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x0D);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x0D, 0x04); /* mipi add */
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x10, 0x0C);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x11, 0x0C);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x12, 0x0C);
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x13, 0x0C);

	/* Back to page 0 */
	mipi_dsi_dcs_write_seq_multi(&ctx, 0x30, 0x00);

	/* Sleep Out + delay */
	mipi_dsi_dcs_exit_sleep_mode_multi(&ctx);
	mipi_dsi_msleep(&ctx, 120);

	/* Display On + delay */
	mipi_dsi_dcs_set_display_on_multi(&ctx);
	mipi_dsi_msleep(&ctx, 20);

	return ctx.accum_err;
}

static int jadard_prepare(struct drm_panel *panel)
{
	struct jadard *jadard = panel_to_jadard(panel);
	int ret;

	if (jadard->reset) {
		gpiod_set_value_cansleep(jadard->reset, 0);
		msleep(10);
		gpiod_set_value_cansleep(jadard->reset, 1);
		msleep(20);
		gpiod_set_value_cansleep(jadard->reset, 0);
		msleep(120);
	}

	ret = jadard->desc->init(jadard);
	if (ret)
		return ret;

	return 0;
}

static int jadard_enable(struct drm_panel *panel)
{
	struct mipi_dsi_multi_context ctx = { .dsi = to_mipi_dsi_device(panel->dev) };

	mipi_dsi_dcs_set_display_on_multi(&ctx);
	return ctx.accum_err;
}

static int jadard_disable(struct drm_panel *panel)
{
	struct mipi_dsi_multi_context ctx = { .dsi = to_mipi_dsi_device(panel->dev) };

	mipi_dsi_dcs_set_display_off_multi(&ctx);
	return ctx.accum_err;
}

static int jadard_unprepare(struct drm_panel *panel)
{
	struct jadard *jadard = panel_to_jadard(panel);
	struct mipi_dsi_multi_context ctx = { .dsi = jadard->dsi };

	mipi_dsi_dcs_enter_sleep_mode_multi(&ctx);
	msleep(120);

	if (jadard->reset)
		gpiod_set_value_cansleep(jadard->reset, 1);

	return ctx.accum_err;
}

static int jadard_get_modes(struct drm_panel *panel,
			    struct drm_connector *connector)
{
	struct jadard *jadard = panel_to_jadard(panel);
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &jadard->desc->mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;

	return 1;
}

static enum drm_panel_orientation jadard_get_orientation(struct drm_panel *panel)
{
	return panel_to_jadard(panel)->orientation;
}

static const struct drm_panel_funcs jadard_funcs = {
	.prepare = jadard_prepare,
	.enable = jadard_enable,
	.disable = jadard_disable,
	.unprepare = jadard_unprepare,
	.get_modes = jadard_get_modes,
	.get_orientation = jadard_get_orientation,
};

static const struct jadard_panel_desc jd9165_1024x600_desc = {
	.mode = {
		/* ~51.2 MHz, close to datasheet typ 51.2 MHz / ESP 50 MHz */
		.clock = 51200,

		.hdisplay = 1024,
		.hsync_start = 1024 + 160,		/* front porch */
		.hsync_end   = 1024 + 160 + 20,		/* + pulse */
		.htotal      = 1024 + 160 + 20 + 136,	/* + back porch = 1340 */

		.vdisplay = 600,
		.vsync_start = 600 + 20,			/* front porch */
		.vsync_end   = 600 + 20 + 2,		/* + pulse */
		.vtotal      = 600 + 20 + 2 + 12,	/* + back porch = 634 */

		.width_mm  = 154,			/* approx for 7" class, adjust if needed */
		.height_mm = 90,
		.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
	},
	.lanes = 2,
	.format = MIPI_DSI_FMT_RGB888,
	.flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST | MIPI_DSI_MODE_LPM,
	.init = jd9165_1024x600_init,
};

static int jadard_dsi_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	const struct jadard_panel_desc *desc;
	struct jadard *jadard;
	int ret;

	jadard = devm_kzalloc(dev, sizeof(*jadard), GFP_KERNEL);
	if (!jadard)
		return -ENOMEM;

	desc = of_device_get_match_data(dev);
	dsi->mode_flags = desc->flags;
	dsi->format = desc->format;
	dsi->lanes = desc->lanes;

	jadard->reset = devm_gpiod_get_optional(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(jadard->reset))
		return dev_err_probe(dev, PTR_ERR(jadard->reset), "Failed to get reset GPIO\n");

	ret = of_drm_get_panel_orientation(dev->of_node, &jadard->orientation);
	if (ret < 0)
		jadard->orientation = DRM_MODE_PANEL_ORIENTATION_NORMAL;

	drm_panel_init(&jadard->panel, dev, &jadard_funcs, DRM_MODE_CONNECTOR_DSI);
	jadard->panel.prepare_prev_first = true;

	ret = drm_panel_of_backlight(&jadard->panel);
	if (ret)
		return ret;

	drm_panel_add(&jadard->panel);

	mipi_dsi_set_drvdata(dsi, jadard);
	jadard->dsi = dsi;
	jadard->desc = desc;

	ret = mipi_dsi_attach(dsi);
	if (ret)
		drm_panel_remove(&jadard->panel);

	return ret;
}

static void jadard_dsi_remove(struct mipi_dsi_device *dsi)
{
	struct jadard *jadard = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&jadard->panel);
}

static const struct of_device_id jadard_of_match[] = {
	{ .compatible = "jadard,jd9165-1024x600", .data = &jd9165_1024x600_desc },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, jadard_of_match);

static struct mipi_dsi_driver jadard_driver = {
	.probe = jadard_dsi_probe,
	.remove = jadard_dsi_remove,
	.driver = {
		.name = "panel-jadard-jd9165",
		.of_match_table = jadard_of_match,
	},
};
module_mipi_dsi_driver(jadard_driver);

MODULE_AUTHOR("Adapted for JD9165 1024x600");
MODULE_DESCRIPTION("Jadard JD9165 1024x600 2-Lane MIPI-DSI Panel Driver");
MODULE_LICENSE("GPL");
