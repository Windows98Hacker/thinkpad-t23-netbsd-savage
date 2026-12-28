/* SPDX-License-Identifier: MIT */
/*
 * Minimal KMS display pipeline for S3 SuperSavage IX/C (IBM ThinkPad T23).
 *
 * Bring-up strategy (safe for ThinkPad T23 1024x768 LVDS flat panel):
 *   - Uses Linux 5.6 drm_simple_display_pipe so modesetting integrates cleanly
 *     with NetBSD drm2 + drmfb (wsdisplay0) + xf86-video-modesetting.
 *   - Phase 1 exposes the ThinkPad T23's native 1024x768@60Hz (and 800x600 /
 *     640x480 scaled/centered) modes while preserving BIOS LVDS timings unless
 *     explicitly re-programmed, updating the CRTC framebuffer start address
 *     (CR0C/CR0D/CR69) on every atomic page flip.
 *   - Full LVDS/CRT PLL clock programming from xf86-video-savage's
 *     SavageModeInit() is plugged into savage_pipe_enable() in Stage 5.
 */

#include <sys/cdefs.h>
#include <sys/param.h>

#include <drm/drm_atomic_helper.h>
#include <drm/drm_connector.h>
#include <drm/drm_crtc_helper.h>
#include <drm/drm_fb_helper.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_modes.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_simple_kms_helper.h>

#include "savage_drv.h"

static const uint32_t savage_formats[] = {
	DRM_FORMAT_RGB565,
	DRM_FORMAT_XRGB8888,
};

static void
savage_set_scanout_addr(struct savage_drm_device *sdev, uint64_t vram_offset,
    uint32_t pitch, uint32_t cpp)
{
	/* CRTC start address is in 32-bit words (vram_offset >> 2) */
	uint32_t start = (uint32_t)(vram_offset >> 2);
	uint32_t pitch_words = pitch / 8u;

	savage_vga_write_crtc(sdev, SAVAGE_CR_REG_LOCK1, 0x48);
	savage_vga_write_crtc(sdev, SAVAGE_CR_REG_LOCK2, 0xa0);

	/* Standard VGA CR0C (high) / CR0D (low) + S3 extended CR69 bits 23:16 */
	savage_vga_write_crtc(sdev, 0x0c, (uint8_t)((start >> 8) & 0xffu));
	savage_vga_write_crtc(sdev, 0x0d, (uint8_t)(start & 0xffu));
	savage_vga_write_crtc(sdev, SAVAGE_CR_EXT_SYS_CTL3,
	    (uint8_t)((start >> 16) & 0x7fu));

	/* Logical screen offset (CR13 + extended bits in CR51[5:4]) */
	savage_vga_write_crtc(sdev, 0x13, (uint8_t)(pitch_words & 0xffu));
	{
		uint8_t cr51 = savage_vga_read_crtc(sdev, SAVAGE_CR_EXT_SYS_CTL2);
		cr51 &= ~0x30u;
		cr51 |= (uint8_t)(((pitch_words >> 8) & 0x03u) << 4);
		savage_vga_write_crtc(sdev, SAVAGE_CR_EXT_SYS_CTL2, cr51);
	}

	/*
	 * Color depth control in CR67:
	 *   0x50 = 16 bpp RGB565 (recommended for Unreal Gold on 16 MiB VRAM)
	 *   0xd0 = 32 bpp XRGB8888
	 * Note: Verify exact CR67 stream/PLL bits on ThinkPad T23 in Stage 1.
	 */
	if (cpp == 2)
		savage_vga_write_crtc(sdev, SAVAGE_CR_EXT_MISC_CTL2, 0x50);
	else if (cpp == 4)
		savage_vga_write_crtc(sdev, SAVAGE_CR_EXT_MISC_CTL2, 0xd0);
}

static void
savage_pipe_enable(struct drm_simple_display_pipe *pipe,
    struct drm_crtc_state *crtc_state,
    struct drm_plane_state *plane_state)
{
	struct savage_drm_device *sdev = pipe->crtc.dev->dev_private;
	struct drm_framebuffer *fb = plane_state->fb;

	if (fb == NULL || fb->obj[0] == NULL)
		return;

	struct savage_gem_object *sobj = to_savage_gem(fb->obj[0]);
	savage_set_scanout_addr(sdev, sobj->vram_offset, fb->pitches[0],
	    fb->format->cpp[0]);
}

static void
savage_pipe_disable(struct drm_simple_display_pipe *pipe)
{
	/* Preserve LVDS panel backlight/power state during Phase 1 bring-up */
}

static void
savage_pipe_update(struct drm_simple_display_pipe *pipe,
    struct drm_plane_state *old_state)
{
	struct savage_drm_device *sdev = pipe->crtc.dev->dev_private;
	struct drm_plane_state *state = pipe->plane.state;
	struct drm_framebuffer *fb = state->fb;
	struct drm_pending_vblank_event *event = pipe->crtc.state->event;

	if (fb != NULL && fb->obj[0] != NULL) {
		struct savage_gem_object *sobj = to_savage_gem(fb->obj[0]);
		savage_set_scanout_addr(sdev, sobj->vram_offset,
		    fb->pitches[0], fb->format->cpp[0]);
	}

	if (event != NULL) {
		pipe->crtc.state->event = NULL;
		spin_lock_irq(&pipe->crtc.dev->event_lock);
		drm_crtc_send_vblank_event(&pipe->crtc, event);
		spin_unlock_irq(&pipe->crtc.dev->event_lock);
	}
}

static const struct drm_simple_display_pipe_funcs savage_pipe_funcs = {
	.enable  = savage_pipe_enable,
	.disable = savage_pipe_disable,
	.update  = savage_pipe_update,
};

static int
savage_connector_get_modes(struct drm_connector *connector)
{
	int count = 0;

	/* Native ThinkPad T23 XGA 1024x768@60Hz LVDS panel + Unreal 4:3 modes */
	count += drm_add_modes_noedid(connector, 1024, 768);
	drm_set_preferred_mode(connector, 1024, 768);
	return count;
}

static const struct drm_connector_helper_funcs savage_connector_helper_funcs = {
	.get_modes = savage_connector_get_modes,
};

static const struct drm_connector_funcs savage_connector_funcs = {
	.fill_modes             = drm_helper_probe_single_connector_modes,
	.destroy                = drm_connector_cleanup,
	.reset                  = drm_atomic_helper_connector_reset,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_connector_destroy_state,
};

static const struct drm_mode_config_funcs savage_mode_config_funcs = {
	.fb_create     = drm_gem_fb_create,
	.atomic_check  = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

int
savage_kms_init(struct savage_drm_device *sdev)
{
	struct drm_device *ddev = sdev->ddev;
	int ret;

	drm_mode_config_init(ddev);
	ddev->mode_config.min_width = 320;
	ddev->mode_config.min_height = 200;
	ddev->mode_config.max_width = 1600;
	ddev->mode_config.max_height = 1200;
	ddev->mode_config.preferred_depth = 16; /* Optimal for 16 MiB VRAM */
	ddev->mode_config.funcs = &savage_mode_config_funcs;

	ret = drm_connector_init(ddev, &sdev->connector,
	    &savage_connector_funcs, DRM_MODE_CONNECTOR_LVDS);
	if (ret != 0)
		goto fail;

	drm_connector_helper_add(&sdev->connector,
	    &savage_connector_helper_funcs);

	ret = drm_simple_display_pipe_init(ddev, &sdev->pipe,
	    &savage_pipe_funcs, savage_formats, ARRAY_SIZE(savage_formats),
	    NULL, &sdev->connector);
	if (ret != 0)
		goto fail;

	drm_mode_config_reset(ddev);
	return 0;

fail:
	drm_mode_config_cleanup(ddev);
	return ret;
}

void
savage_kms_fini(struct savage_drm_device *sdev)
{
	drm_mode_config_cleanup(sdev->ddev);
}
