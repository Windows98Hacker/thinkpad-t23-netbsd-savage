/* SPDX-License-Identifier: MIT */
/*
 * Mesa Amber 21.3 DRI2 screen initialization & extension exports for
 * S3 SuperSavage IX/C (IBM ThinkPad T23) and Savage4 family.
 *
 * Replaces Mesa 7.11's DRI1 savageScreenInit (SAREA/X11 cliprects) with
 * Mesa Amber 21.3 DRI2/GEM (__DRI2flushExtension + driConcatConfigs).
 */

#include <stdlib.h>
#include <string.h>
#include <xf86drm.h>

#include "main/glheader.h"
#include "main/formats.h"
#include "dri_util.h"
#include "utils.h"

#include <uapi/drm/savage_kms_drm.h>
#include "savage_screen.h"
#include "savage_context.h"

static bool
savage_get_param(int fd, uint32_t param, uint64_t *val)
{
	struct drm_savage_kms_getparam gp;

	memset(&gp, 0, sizeof(gp));
	gp.param = param;
	if (drmIoctl(fd, DRM_IOCTL_SAVAGE_KMS_GETPARAM, &gp) != 0)
		return false;

	*val = gp.value;
	return true;
}

static void
savage_flush_drawable(__DRIdrawable *dPriv)
{
	struct savage_context *sctx = dPriv->driContextPriv ?
	    dPriv->driContextPriv->driverPrivate : NULL;

	if (sctx != NULL) {
		savage_batch_flush(&sctx->batch, 0);
	}
}

static const __DRI2flushExtension savageFlushExtension = {
	.base       = { __DRI2_FLUSH, 3 },
	.flush      = savage_flush_drawable,
	.invalidate = dri2InvalidateDrawable,
};

static const __DRIextension *savageScreenExtensions[] = {
	&savageFlushExtension.base,
	&dri2ConfigQueryExtension.base,
	NULL,
};

static __DRIconfig **
savage_init_configs(struct savage_screen *sscreen)
{
	static const mesa_format formats[] = {
		MESA_FORMAT_B5G6R5_UNORM,   /* Preferred for 16 MiB T23 VRAM */
		MESA_FORMAT_B8G8R8X8_UNORM,
		MESA_FORMAT_B8G8R8A8_UNORM,
	};
	static const uint8_t depth_bits[]   = { 0, 16, 24 };
	static const uint8_t stencil_bits[] = { 0,  0,  8 };
	static const uint8_t msaa_samples[] = { 0 };
	static const GLenum db_modes[]      = { __DRI_ATTRIB_SWAP_NONE,
	                                        __DRI_ATTRIB_SWAP_UNDEFINED };

	__DRIconfig **configs = NULL;
	unsigned i;

	for (i = 0; i < ARRAY_SIZE(formats); i++) {
		__DRIconfig **new_configs = driCreateConfigs(
		    formats[i],
		    depth_bits, stencil_bits, ARRAY_SIZE(depth_bits),
		    db_modes, ARRAY_SIZE(db_modes),
		    msaa_samples, ARRAY_SIZE(msaa_samples),
		    GL_FALSE, GL_FALSE);
		configs = driConcatConfigs(configs, new_configs);
	}

	(void)sscreen;
	return configs;
}

static const __DRIconfig **
savage_init_screen(__DRIscreen *psp)
{
	struct savage_screen *sscreen;
	uint64_t val = 0;

	sscreen = calloc(1, sizeof(*sscreen));
	if (sscreen == NULL)
		return NULL;

	sscreen->dri_screen = psp;
	sscreen->drm_fd = psp->fd;

	if (!savage_get_param(psp->fd, SAVAGE_PARAM_CHIPSET_ID, &val)) {
		free(sscreen);
		return NULL;
	}
	sscreen->device_id = (uint16_t)val;

	if (savage_get_param(psp->fd, SAVAGE_PARAM_CHIPSET_FAMILY, &val))
		sscreen->family = (enum savage_chip_family)val;
	else
		sscreen->family = savage_classify_pci_id(sscreen->device_id);

	if (savage_get_param(psp->fd, SAVAGE_PARAM_VRAM_SIZE, &val))
		sscreen->vram_size = val;
	if (savage_get_param(psp->fd, SAVAGE_PARAM_NUM_TMUS, &val))
		sscreen->num_tmus = (uint32_t)val;
	else
		sscreen->num_tmus = 2;
	if (savage_get_param(psp->fd, SAVAGE_PARAM_HAS_S3TC, &val))
		sscreen->has_s3tc = (val != 0);
	if (savage_get_param(psp->fd, SAVAGE_PARAM_DMA_MODE, &val))
		sscreen->dma_mode = (uint32_t)val;

	/* OpenGL 1.2 compatibility profile (fixed-function SuperSavage) */
	psp->max_gl_compat_version = 12;
	psp->extensions = savageScreenExtensions;
	psp->driverPrivate = sscreen;

	return (const __DRIconfig **)savage_init_configs(sscreen);
}

static void
savage_destroy_screen(__DRIscreen *psp)
{
	struct savage_screen *sscreen = psp->driverPrivate;

	free(sscreen);
	psp->driverPrivate = NULL;
}

const struct __DriverAPIRec savageDriverAPI = {
	.InitScreen      = savage_init_screen,
	.DestroyScreen   = savage_destroy_screen,
	.CreateContext   = savage_create_context,
	.DestroyContext  = savage_destroy_context,
	.CreateBuffer    = savage_create_buffer,
	.DestroyBuffer   = savage_destroy_buffer,
	.SwapBuffers     = NULL, /* Handled by DRI2 loader + flush */
	.MakeCurrent     = savage_make_current,
	.UnbindContext   = savage_unbind_context,
};

static const struct __DRIDriverVtableExtensionRec savage_vtable = {
	.base   = { __DRI_DRIVER_VTABLE, 1 },
	.vtable = &savageDriverAPI,
};

static const __DRIextension *savage_driver_extensions[] = {
	&driCoreExtension.base,
	&driDRI2Extension.base,
	&savage_vtable.base,
	NULL,
};

PUBLIC const __DRIextension **
__driDriverGetExtensions_savage(void)
{
	globalDriverAPI = &savageDriverAPI;
	return savage_driver_extensions;
}
