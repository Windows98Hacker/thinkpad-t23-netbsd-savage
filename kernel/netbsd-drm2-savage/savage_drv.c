/* SPDX-License-Identifier: MIT */
/*
 * Core DRM driver registration, hardware probe, ShadowStatus, and BCI engine
 * primitives for S3 SuperSavage IX/C (ThinkPad T23) on NetBSD 11 drm2.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/mutex.h>

#include <drm/drm_drv.h>
#include <drm/drm_ioctl.h>

#include "savage_drv.h"

/*
 * Probe installed VRAM size from S3 CR36 register (bits 7:5) for SuperSavage /
 * Savage4. ThinkPad T23 SuperSavage IX/C has 16 MiB SDRAM.
 */
static uint64_t
savage_probe_vram_size(struct savage_drm_device *sdev)
{
	static const uint64_t s4_ram_table[8] = {
		 2ULL * 1024 * 1024,
		 4ULL * 1024 * 1024,
		 8ULL * 1024 * 1024,
		16ULL * 1024 * 1024,
		32ULL * 1024 * 1024,
		 8ULL * 1024 * 1024,
		16ULL * 1024 * 1024,
		 4ULL * 1024 * 1024,
	};
	uint8_t cr36;
	uint64_t size;

	/* Unlock extended S3 CRTC registers */
	savage_vga_write_crtc(sdev, SAVAGE_CR_REG_LOCK1, 0x48);
	savage_vga_write_crtc(sdev, SAVAGE_CR_REG_LOCK2, 0xa0);

	cr36 = savage_vga_read_crtc(sdev, SAVAGE_CR_MEM_CFG);

	if (sdev->family == S3_SUPERSAVAGE) {
		/*
		 * SuperSavage IX/C encodes memory size in CR36[7:5] similarly
		 * to Savage4; clamp to BAR1 size and default safely to 16 MiB
		 * on 0x8c2e if CR36 reports 0.
		 */
		size = s4_ram_table[(cr36 >> 5) & 0x7u];
		if (sdev->pci_device_id == PCI_DEVICE_ID_S3_SUPERSAVAGE_IXCS &&
		    size < (16ULL * 1024 * 1024) &&
		    sdev->fb_size >= (16ULL * 1024 * 1024)) {
			/* Verify against actual ThinkPad T23 CR36 dump in Stage 1 */
			size = 16ULL * 1024 * 1024;
		}
	} else {
		size = s4_ram_table[(cr36 >> 5) & 0x7u];
	}

	if (size > sdev->fb_size)
		size = sdev->fb_size;

	return size;
}

int
savage_hw_init(struct savage_drm_device *sdev)
{
	mutex_init(&sdev->bci_lock, MUTEX_DEFAULT, IPL_NONE);

	sdev->vram_size = savage_probe_vram_size(sdev);
	if (sdev->vram_size <= SAVAGE_RESERVED_VRAM_TOP)
		return ENXIO;

	sdev->vram_usable = sdev->vram_size - SAVAGE_RESERVED_VRAM_TOP;
	sdev->shadow_status_vram_off = sdev->vram_usable;
	sdev->shadow_status_enabled = false;
	sdev->next_fence_seq = 1;
	sdev->completed_fence_seq = 0;

	/*
	 * Wait for any BIOS/firmware 2D engine activity to drain before taking
	 * ownership of the BCI FIFO.
	 */
	(void)savage_bci_wait_idle(sdev);

	return 0;
}

void
savage_hw_fini(struct savage_drm_device *sdev)
{
	mutex_enter(&sdev->bci_lock);
	(void)savage_bci_wait_idle(sdev);
	mutex_exit(&sdev->bci_lock);
	mutex_destroy(&sdev->bci_lock);
}

static uint32_t
savage_read_status0(struct savage_drm_device *sdev)
{
	if (sdev->shadow_status_enabled) {
		return bus_space_read_4(sdev->fb_bst, sdev->fb_bsh,
		    (bus_size_t)sdev->shadow_status_vram_off);
	}
	return savage_mmio_read32(sdev, SAVAGE_ALT_STATUS_WORD0);
}

int
savage_bci_wait_fifo(struct savage_drm_device *sdev, uint32_t dwords)
{
	const uint32_t max_slots = (SAVAGE_BCI_FIFO_SIZE / 4u) - 64u;
	uint32_t target = (dwords < max_slots) ? (max_slots - dwords) : 0;
	int spins = 500000;

	while (spins-- > 0) {
		uint32_t status = savage_read_status0(sdev);
		if ((status & SAVAGE_STATUS_FIFO_MASK) <= target)
			return 0;
		DELAY(1);
	}

	return ETIMEDOUT;
}

int
savage_bci_wait_idle(struct savage_drm_device *sdev)
{
	int spins = 1000000;

	while (spins-- > 0) {
		uint32_t status = savage_read_status0(sdev);
		if ((status & SAVAGE_STATUS_ALL_IDLE) == SAVAGE_STATUS_ALL_IDLE &&
		    (status & SAVAGE_STATUS_FIFO_MASK) == 0)
			return 0;
		DELAY(1);
	}

	return ETIMEDOUT;
}

void
savage_bci_write_dword(struct savage_drm_device *sdev, uint32_t val)
{
	savage_mmio_write32(sdev, SAVAGE_BCI_FIFO_OFFSET, val);
}

static int
savage_getparam_ioctl(struct drm_device *ddev, void *data, struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_getparam *param = data;

	switch (param->param) {
	case SAVAGE_PARAM_CHIPSET_ID:
		param->value = sdev->pci_device_id;
		return 0;
	case SAVAGE_PARAM_CHIPSET_FAMILY:
		param->value = (uint64_t)sdev->family;
		return 0;
	case SAVAGE_PARAM_VRAM_SIZE:
		param->value = sdev->vram_usable;
		return 0;
	case SAVAGE_PARAM_AGP_SIZE:
		param->value = 0; /* Phase 1 uses validated BCI MMIO + VRAM GEM */
		return 0;
	case SAVAGE_PARAM_HAS_S3TC:
		param->value = S3_SAVAGE4_SERIES(sdev->family) ? 1 : 0;
		return 0;
	case SAVAGE_PARAM_NUM_TMUS:
		param->value = S3_SAVAGE4_SERIES(sdev->family) ? 2 : 1;
		return 0;
	case SAVAGE_PARAM_COB_SIZE:
		param->value = SAVAGE_RESERVED_VRAM_TOP;
		return 0;
	case SAVAGE_PARAM_DMA_MODE:
		param->value = 0; /* 0 = BCI-MMIO (safe initial SuperSavage bring-up) */
		return 0;
	case SAVAGE_PARAM_LAST_FENCE:
		param->value = sdev->completed_fence_seq;
		return 0;
	default:
		return EINVAL;
	}
}

static const struct drm_ioctl_desc savage_ioctls[] = {
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GETPARAM, savage_getparam_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GEM_CREATE, savage_gem_create_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GEM_MMAP, savage_gem_mmap_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GEM_PREAD, savage_gem_pread_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GEM_PWRITE, savage_gem_pwrite_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_GEM_WAIT, savage_gem_wait_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_CMDBUF_SUBMIT, savage_cmdbuf_submit_ioctl,
	    DRM_RENDER_ALLOW),
	DRM_IOCTL_DEF_DRV(SAVAGE_KMS_EVENT_WAIT, savage_event_wait_ioctl,
	    DRM_RENDER_ALLOW),
};

struct drm_driver savage_drm_driver = {
	.driver_features       = DRIVER_MODESET | DRIVER_GEM | DRIVER_RENDER,
	.ioctls                = savage_ioctls,
	.num_ioctls            = ARRAY_SIZE(savage_ioctls),

	.gem_free_object_unlocked = savage_gem_free_object,
	.dumb_create           = savage_gem_dumb_create,
	.dumb_map_offset       = savage_gem_dumb_map_offset,

	.name                  = SAVAGE_DRIVER_NAME,
	.desc                  = SAVAGE_DRIVER_DESC,
	.date                  = SAVAGE_DRIVER_DATE,
	.major                 = SAVAGE_DRIVER_MAJOR,
	.minor                 = SAVAGE_DRIVER_MINOR,
	.patchlevel            = SAVAGE_DRIVER_PATCHLEVEL,
};
