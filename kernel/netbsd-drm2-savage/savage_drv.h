/* SPDX-License-Identifier: MIT */
/*
 * NetBSD 11 drm2 S3 SuperSavage / Savage4 KMS+GEM driver private definitions.
 */

#ifndef _SAVAGE_DRV_H_
#define _SAVAGE_DRV_H_

#include <sys/types.h>
#include <sys/bus.h>
#include <sys/device.h>
#include <sys/mutex.h>

#include <drm/drm_device.h>
#include <drm/drm_drv.h>
#include <drm/drm_fb_helper.h>
#include <drm/drm_gem.h>
#include <drm/drm_mm.h>
#include <drm/drm_simple_kms_helper.h>
#include <drm/drm_pci.h>

#include <hw/savage_pci_ids.h>
#include <hw/savage_regs.h>
#include <hw/savage_bci.h>
#include <uapi/drm/savage_kms_drm.h>

#define SAVAGE_DRIVER_NAME      "savage"
#define SAVAGE_DRIVER_DESC      "S3 Savage4 / SuperSavage DRM/KMS+GEM (NetBSD drm2)"
#define SAVAGE_DRIVER_DATE      "20261228"
#define SAVAGE_DRIVER_MAJOR     1
#define SAVAGE_DRIVER_MINOR     0
#define SAVAGE_DRIVER_PATCHLEVEL 0

/* Reserve top 256 KiB of VRAM for Command Overflow Buffer (COB) + ShadowStatus */
#define SAVAGE_RESERVED_VRAM_TOP (256u * 1024u)

struct savage_gem_object {
	struct drm_gem_object   base;
	struct drm_mm_node      vram_node;
	bool                    vram_allocated;
	uint64_t                vram_offset; /* Byte offset inside VRAM BAR1 */
	uint32_t                domains;
	uint32_t                flags;
	uint32_t                last_fence;
	void                   *cpu_backing; /* Fallback for CPU-only staging */
};

static inline struct savage_gem_object *
to_savage_gem(struct drm_gem_object *obj)
{
	return container_of(obj, struct savage_gem_object, base);
}

struct savage_drm_device {
	struct drm_device      *ddev;
	device_t                self;
	struct pci_attach_args  pa;

	enum savage_chip_family family;
	uint16_t                pci_device_id;

	/* NetBSD bus_space handles for PCI BAR0 (MMIO) and BAR1 (VRAM) */
	bus_space_tag_t         mmio_bst;
	bus_space_handle_t      mmio_bsh;
	bus_addr_t              mmio_base;
	bus_size_t              mmio_size;

	bus_space_tag_t         fb_bst;
	bus_space_handle_t      fb_bsh;
	bus_addr_t              fb_base;
	bus_size_t              fb_size;      /* PCI BAR1 aperture size */
	uint64_t                vram_size;    /* Populated VRAM size (e.g. 16 MiB) */
	uint64_t                vram_usable;  /* VRAM below COB/ShadowStatus */

	/* ShadowStatus DMA/VRAM page (prevents SuperSavage status read hangs) */
	bool                    shadow_status_enabled;
	uint64_t                shadow_status_vram_off;

	/* VRAM allocator (protected by vram_lock) */
	kmutex_t                vram_lock;
	struct drm_mm           vram_mm;

	/* BCI FIFO & hardware command submission lock + fence counter */
	kmutex_t                bci_lock;
	uint32_t                next_fence_seq;
	uint32_t                completed_fence_seq;

	/* KMS display pipeline (single active CRTC/LVDS+CRT pipe) */
	struct drm_simple_display_pipe pipe;
	struct drm_connector           connector;
	uint32_t                       boot_width;
	uint32_t                       boot_height;
	uint32_t                       boot_bpp;

	/* NetBSD drmfb console child */
	device_t                       fb_dev;
	struct drm_fb_helper           fb_helper;
};

/* MMIO register accessors */
static inline uint32_t
savage_mmio_read32(struct savage_drm_device *sdev, bus_size_t reg)
{
	return bus_space_read_4(sdev->mmio_bst, sdev->mmio_bsh, reg);
}

static inline void
savage_mmio_write32(struct savage_drm_device *sdev, bus_size_t reg, uint32_t val)
{
	bus_space_write_4(sdev->mmio_bst, sdev->mmio_bsh, reg, val);
}

static inline uint8_t
savage_vga_read_crtc(struct savage_drm_device *sdev, uint8_t idx)
{
	bus_space_write_1(sdev->mmio_bst, sdev->mmio_bsh,
	    SAVAGE_VGA_CRTC_INDEX, idx);
	return bus_space_read_1(sdev->mmio_bst, sdev->mmio_bsh,
	    SAVAGE_VGA_CRTC_DATA);
}

static inline void
savage_vga_write_crtc(struct savage_drm_device *sdev, uint8_t idx, uint8_t val)
{
	bus_space_write_1(sdev->mmio_bst, sdev->mmio_bsh,
	    SAVAGE_VGA_CRTC_INDEX, idx);
	bus_space_write_1(sdev->mmio_bst, sdev->mmio_bsh,
	    SAVAGE_VGA_CRTC_DATA, val);
}

/* Global drm_driver instance */
extern struct drm_driver savage_drm_driver;

/* Core driver & BCI helpers (savage_drv.c) */
int  savage_hw_init(struct savage_drm_device *sdev);
void savage_hw_fini(struct savage_drm_device *sdev);
int  savage_bci_wait_fifo(struct savage_drm_device *sdev, uint32_t dwords);
int  savage_bci_wait_idle(struct savage_drm_device *sdev);
void savage_bci_write_dword(struct savage_drm_device *sdev, uint32_t val);

/* GEM subsystem (savage_gem.c) */
int  savage_gem_init(struct savage_drm_device *sdev);
void savage_gem_fini(struct savage_drm_device *sdev);
struct savage_gem_object *savage_gem_create_object(struct drm_device *ddev,
    uint64_t size, uint32_t domains, uint32_t flags);
void savage_gem_free_object(struct drm_gem_object *obj);
int  savage_gem_dumb_create(struct drm_file *file, struct drm_device *ddev,
    struct drm_mode_create_dumb *args);
int  savage_gem_dumb_map_offset(struct drm_file *file, struct drm_device *ddev,
    uint32_t handle, uint64_t *offset);
int  savage_gem_create_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);
int  savage_gem_mmap_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);
int  savage_gem_pread_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);
int  savage_gem_pwrite_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);
int  savage_gem_wait_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);

/* KMS display subsystem (savage_kms.c) */
int  savage_kms_init(struct savage_drm_device *sdev);
void savage_kms_fini(struct savage_drm_device *sdev);

/* Command buffer validator (savage_cmdbuf_validate.c - host-testable) */
int  savage_cmdbuf_validate(const uint32_t *cmd, uint32_t cmd_dwords,
    const struct drm_savage_kms_reloc *relocs, uint32_t reloc_count);

/* Command buffer submission ioctls (savage_cmdbuf.c) */
int  savage_cmdbuf_submit_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);
int  savage_event_wait_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file);

/* NetBSD drmfb console bridge (savage_fb.c) */
struct savage_fb_attach_args {
	struct drm_device      *sfa_drm_dev;
	struct savage_drm_device *sfa_sdev;
};

#endif /* _SAVAGE_DRV_H_ */
