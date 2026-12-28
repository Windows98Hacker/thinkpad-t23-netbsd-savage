/* SPDX-License-Identifier: MIT */
/*
 * NetBSD drmfb console child driver (savagedrmkmsfb) for ThinkPad T23.
 *
 * Bridges savagedrmkms's KMS framebuffer to NetBSD's wsdisplay(4) console
 * so text mode and Xorg VT switching cooperate cleanly.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>

#include <drm/drm_fb_helper.h>
#include <drm/drmfb.h>
#include <drm/drmfb_pci.h>

#include "savage_drv.h"

struct savage_fb_softc {
	struct drmfb_softc          sc_drmfb; /* must be first */
	device_t                    sc_dev;
	struct savage_drm_device   *sc_sdev;
	struct savage_gem_object   *sc_bo;
	struct drm_framebuffer      sc_fb;
	bool                        sc_scheduled;
};

static int  savagedrmkmsfb_match(device_t, cfdata_t, void *);
static void savagedrmkmsfb_attach(device_t, device_t, void *);
static int  savagedrmkmsfb_detach(device_t, int);

static paddr_t savagedrmkmsfb_mmapfb(struct drmfb_softc *, off_t, int);
static int     savagedrmkmsfb_ioctl(struct drmfb_softc *, u_long, void *,
                   int, struct lwp *);

CFATTACH_DECL_NEW(savagedrmkmsfb, sizeof(struct savage_fb_softc),
    savagedrmkmsfb_match, savagedrmkmsfb_attach, savagedrmkmsfb_detach, NULL);

static const struct drmfb_params savage_drmfb_params = {
	.dp_mmapfb          = savagedrmkmsfb_mmapfb,
	.dp_mmap            = drmfb_pci_mmap,
	.dp_ioctl           = savagedrmkmsfb_ioctl,
	.dp_is_vga_console  = drmfb_pci_is_vga_console,
	.dp_disable_vga     = false,
};

static int
savagedrmkmsfb_match(device_t parent, cfdata_t match, void *aux)
{
	return 1;
}

static void
savagedrmkmsfb_attach(device_t parent, device_t self, void *aux)
{
	struct savage_fb_softc *sc = device_private(self);
	const struct savage_fb_attach_args *sfa = aux;
	struct savage_drm_device *sdev = sfa->sfa_sdev;
	const uint32_t width = 1024;
	const uint32_t height = 768;
	const uint32_t bpp = 16;
	const uint32_t pitch = roundup(width * (bpp / 8u), 64u);
	struct drmfb_attach_args da;
	int error;

	sc->sc_dev = self;
	sc->sc_sdev = sdev;

	aprint_naive("\n");
	aprint_normal(": S3 SuperSavage KMS console (%ux%ux%u)\n",
	    width, height, bpp);

	sc->sc_bo = savage_gem_create_object(sfa->sfa_drm_dev,
	    (uint64_t)pitch * height, SAVAGE_GEM_DOMAIN_VRAM,
	    SAVAGE_GEM_CREATE_SCANOUT);
	if (sc->sc_bo == NULL) {
		aprint_error_dev(self, "failed to allocate console framebuffer BO\n");
		return;
	}

	memset(&da, 0, sizeof(da));
	da.da_dev = self;
	da.da_fb_helper = &sdev->fb_helper;
	da.da_fb_sizes.fb_width = width;
	da.da_fb_sizes.fb_height = height;
	da.da_fb_sizes.surface_width = width;
	da.da_fb_sizes.surface_height = height;
	da.da_fb_sizes.surface_bpp = bpp;
	da.da_fb_sizes.surface_depth = 16;
	da.da_fb_vaddr = bus_space_vaddr(sdev->fb_bst, sdev->fb_bsh);
	da.da_fb_linebytes = pitch;
	da.da_params = &savage_drmfb_params;

	error = drmfb_attach(&sc->sc_drmfb, &da);
	if (error) {
		aprint_error_dev(self, "drmfb_attach failed: %d\n", error);
		drm_gem_object_put_unlocked(&sc->sc_bo->base);
		sc->sc_bo = NULL;
		return;
	}
	sc->sc_scheduled = true;
}

static int
savagedrmkmsfb_detach(device_t self, int flags)
{
	struct savage_fb_softc *sc = device_private(self);
	int error;

	if (sc->sc_scheduled) {
		error = drmfb_detach(&sc->sc_drmfb, flags);
		if (error)
			return error;
		sc->sc_scheduled = false;
	}
	if (sc->sc_bo != NULL) {
		drm_gem_object_put_unlocked(&sc->sc_bo->base);
		sc->sc_bo = NULL;
	}
	return 0;
}

static paddr_t
savagedrmkmsfb_mmapfb(struct drmfb_softc *drmfb, off_t offset, int prot)
{
	struct savage_fb_softc *sc = container_of(drmfb,
	    struct savage_fb_softc, sc_drmfb);
	struct savage_drm_device *sdev = sc->sc_sdev;

	if (offset < 0 || (uint64_t)offset >= sc->sc_bo->base.size)
		return -1;

	return bus_space_mmap(sdev->fb_bst,
	    sdev->fb_base + sc->sc_bo->vram_offset, offset, prot,
	    BUS_SPACE_MAP_LINEAR | BUS_SPACE_MAP_PREFETCHABLE);
}

static int
savagedrmkmsfb_ioctl(struct drmfb_softc *drmfb, u_long cmd, void *data,
    int flag, struct lwp *l)
{
	return drmfb_pci_ioctl(drmfb, cmd, data, flag, l);
}
