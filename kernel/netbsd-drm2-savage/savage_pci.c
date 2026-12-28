/* SPDX-License-Identifier: MIT */
/*
 * NetBSD 11 PCI attachment for savagedrmkms (S3 SuperSavage / Savage4).
 *
 * Follows NetBSD sys/external/bsd/drm2 PCI attach conventions (mountroot
 * deferred KMS initialization + drmfb console child attachment).
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/device.h>
#include <sys/systm.h>

#include <dev/pci/pcireg.h>
#include <dev/pci/pcivar.h>
#include <dev/pci/pcidevs.h>

#include <drm/drm_pci.h>
#include <drm/drm_drv.h>

#include "savage_drv.h"

static int  savagedrmkms_match(device_t, cfdata_t, void *);
static void savagedrmkms_attach(device_t, device_t, void *);
static void savagedrmkms_attach_real(device_t);
static int  savagedrmkms_detach(device_t, int);

CFATTACH_DECL_NEW(savagedrmkms, sizeof(struct savage_drm_device),
    savagedrmkms_match, savagedrmkms_attach, savagedrmkms_detach, NULL);

static int
savagedrmkms_match(device_t parent, cfdata_t match, void *aux)
{
	const struct pci_attach_args *pa = aux;

	if (PCI_VENDOR(pa->pa_id) != PCI_VENDOR_ID_S3)
		return 0;

	if (savage_classify_pci_id(PCI_PRODUCT(pa->pa_id)) == S3_UNKNOWN)
		return 0;

	/* Higher priority than generic vga(4) / genfb(4) */
	return 6;
}

static void
savagedrmkms_attach(device_t parent, device_t self, void *aux)
{
	struct savage_drm_device *sdev = device_private(self);
	const struct pci_attach_args *pa = aux;
	pcireg_t reg;

	sdev->self = self;
	sdev->pa = *pa;
	sdev->pci_device_id = PCI_PRODUCT(pa->pa_id);
	sdev->family = savage_classify_pci_id(sdev->pci_device_id);

	pci_aprint_devinfo(pa, "S3 SuperSavage/Savage4 DRM/KMS");

	/* Enable PCI memory space & bus mastering (needed for BCI/AGP) */
	reg = pci_conf_read(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG);
	reg |= PCI_COMMAND_MEM_ENABLE | PCI_COMMAND_MASTER_ENABLE;
	pci_conf_write(pa->pa_pc, pa->pa_tag, PCI_COMMAND_STATUS_REG, reg);

	/* Map BAR0: MMIO registers + BCI FIFO window */
	if (pci_mapreg_map(pa, PCI_BAR(SAVAGE_MMIO_BAR),
	    PCI_MAPREG_TYPE_MEM | PCI_MAPREG_MEM_TYPE_32BIT,
	    0, &sdev->mmio_bst, &sdev->mmio_bsh,
	    &sdev->mmio_base, &sdev->mmio_size) != 0) {
		aprint_error_dev(self, "failed to map MMIO BAR0\n");
		return;
	}

	/* Map BAR1: Linear VRAM framebuffer aperture (prefetchable) */
	if (pci_mapreg_map(pa, PCI_BAR(SAVAGE_FB_BAR),
	    PCI_MAPREG_TYPE_MEM | PCI_MAPREG_MEM_TYPE_32BIT,
	    BUS_SPACE_MAP_LINEAR | BUS_SPACE_MAP_PREFETCHABLE,
	    &sdev->fb_bst, &sdev->fb_bsh,
	    &sdev->fb_base, &sdev->fb_size) != 0) {
		aprint_error_dev(self, "failed to map VRAM BAR1\n");
		bus_space_unmap(sdev->mmio_bst, sdev->mmio_bsh, sdev->mmio_size);
		return;
	}

	aprint_normal_dev(self,
	    "PCI ID 0x%04x (family %d), MMIO 0x%lx (%lu KiB), FB BAR 0x%lx (%lu MiB)\n",
	    sdev->pci_device_id, (int)sdev->family,
	    (unsigned long)sdev->mmio_base, (unsigned long)(sdev->mmio_size / 1024),
	    (unsigned long)sdev->fb_base, (unsigned long)(sdev->fb_size / (1024 * 1024)));

	/* Defer DRM/KMS registration until root/interrupts are up */
	config_mountroot(self, savagedrmkms_attach_real);
}

static void
savagedrmkms_attach_real(device_t self)
{
	struct savage_drm_device *sdev = device_private(self);
	struct savage_fb_attach_args sfa;
	int error;

	error = drm_pci_attach(self, &sdev->pa, NULL, &savage_drm_driver,
	    (unsigned long)sdev->family, &sdev->ddev);
	if (error) {
		aprint_error_dev(self, "drm_pci_attach failed: %d\n", error);
		return;
	}

	sdev->ddev->dev_private = sdev;

	error = savage_hw_init(sdev);
	if (error) {
		aprint_error_dev(self, "savage_hw_init failed: %d\n", error);
		goto fail_drm;
	}

	error = savage_gem_init(sdev);
	if (error) {
		aprint_error_dev(self, "savage_gem_init failed: %d\n", error);
		goto fail_hw;
	}

	error = savage_kms_init(sdev);
	if (error) {
		aprint_error_dev(self, "savage_kms_init failed: %d\n", error);
		goto fail_gem;
	}

	error = drm_dev_register(sdev->ddev, 0);
	if (error) {
		aprint_error_dev(self, "drm_dev_register failed: %d\n", error);
		goto fail_kms;
	}

	/* Attach NetBSD wsdisplay console child */
	memset(&sfa, 0, sizeof(sfa));
	sfa.sfa_drm_dev = sdev->ddev;
	sfa.sfa_sdev = sdev;
	sdev->fb_dev = config_found(self, &sfa, NULL,
	    CFARGS(.iattr = "savagefbbus"));

	aprint_normal_dev(self, "initialized: %llu MiB VRAM (%llu KiB usable)\n",
	    (unsigned long long)(sdev->vram_size / (1024 * 1024)),
	    (unsigned long long)(sdev->vram_usable / 1024));
	return;

fail_kms:
	savage_kms_fini(sdev);
fail_gem:
	savage_gem_fini(sdev);
fail_hw:
	savage_hw_fini(sdev);
fail_drm:
	drm_pci_detach(sdev->ddev, 0);
	sdev->ddev = NULL;
}

static int
savagedrmkms_detach(device_t self, int flags)
{
	struct savage_drm_device *sdev = device_private(self);

	if (sdev->fb_dev != NULL) {
		config_detach(sdev->fb_dev, flags);
		sdev->fb_dev = NULL;
	}
	if (sdev->ddev != NULL) {
		drm_dev_unregister(sdev->ddev);
		savage_kms_fini(sdev);
		savage_gem_fini(sdev);
		savage_hw_fini(sdev);
		drm_pci_detach(sdev->ddev, flags);
		sdev->ddev = NULL;
	}
	if (sdev->fb_size > 0)
		bus_space_unmap(sdev->fb_bst, sdev->fb_bsh, sdev->fb_size);
	if (sdev->mmio_size > 0)
		bus_space_unmap(sdev->mmio_bst, sdev->mmio_bsh, sdev->mmio_size);

	return 0;
}
