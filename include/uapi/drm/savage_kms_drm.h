/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage / SuperSavage DRM/KMS + GEM UAPI
 *
 * Shared between:
 *   - NetBSD 11 kernel driver (savagedrmkms in sys/external/bsd/drm2)
 *   - Mesa Amber 21.3 classic DRI2/GEM driver (savage_dri.so)
 *   - Phase 2 NetBSD compat_linux DRM ioctl translator
 *
 * ABI rule: All structs use fixed-width integer types with natural 64-bit
 * alignment and explicit padding so i386 NetBSD, i386 compat_linux, and
 * amd64 cross-tooling share identical binary layouts.
 */

#ifndef _UAPI_SAVAGE_KMS_DRM_H_
#define _UAPI_SAVAGE_KMS_DRM_H_

#if defined(__KERNEL__) || defined(_KERNEL)
#include <drm/drm.h>
#else
#include <stdint.h>
#include <drm/drm.h>
#endif

#if defined(__cplusplus)
extern "C" {
#endif

/* Driver-specific ioctl offsets (relative to DRM_COMMAND_BASE = 0x40) */
#define DRM_SAVAGE_KMS_GETPARAM      0x00
#define DRM_SAVAGE_KMS_GEM_CREATE    0x01
#define DRM_SAVAGE_KMS_GEM_MMAP      0x02
#define DRM_SAVAGE_KMS_GEM_PREAD     0x03
#define DRM_SAVAGE_KMS_GEM_PWRITE    0x04
#define DRM_SAVAGE_KMS_GEM_WAIT      0x05
#define DRM_SAVAGE_KMS_CMDBUF_SUBMIT 0x06
#define DRM_SAVAGE_KMS_EVENT_WAIT    0x07

/* Feature / hardware query keys for DRM_IOCTL_SAVAGE_KMS_GETPARAM */
#define SAVAGE_PARAM_CHIPSET_ID      1  /* PCI device ID (e.g. 0x8c2e) */
#define SAVAGE_PARAM_CHIPSET_FAMILY  2  /* enum savage_chip_family */
#define SAVAGE_PARAM_VRAM_SIZE       3  /* Total VRAM bytes (e.g. 16 MiB) */
#define SAVAGE_PARAM_AGP_SIZE        4  /* AGP aperture bytes (0 if PCI/disabled) */
#define SAVAGE_PARAM_HAS_S3TC        5  /* 1 if hardware S3TC supported */
#define SAVAGE_PARAM_NUM_TMUS        6  /* 1 (Savage3D) or 2 (Savage4/SuperSavage) */
#define SAVAGE_PARAM_COB_SIZE        7  /* Command Overflow Buffer size */
#define SAVAGE_PARAM_DMA_MODE        8  /* 0=BCI-MMIO, 1=PCI-DMA, 2=AGP-DMA */
#define SAVAGE_PARAM_LAST_FENCE      9  /* Most recently retired hardware fence */

/* GEM memory domains */
#define SAVAGE_GEM_DOMAIN_VRAM       (1u << 0)  /* On-card VRAM (scanout/Z/tex) */
#define SAVAGE_GEM_DOMAIN_GTT        (1u << 1)  /* AGP/PCI GART aperture */
#define SAVAGE_GEM_DOMAIN_CPU        (1u << 2)  /* System staging memory */

/* GEM creation flags */
#define SAVAGE_GEM_CREATE_TILED      (1u << 0)  /* 2D/3D tiled surface alignment */
#define SAVAGE_GEM_CREATE_SCANOUT    (1u << 1)  /* Eligible for CRTC scanout */

/* Relocation target fields in BCI command stream */
#define SAVAGE_RELOC_TYPE_VRAM_OFFSET  0  /* Replace dword with BO VRAM byte offset */
#define SAVAGE_RELOC_TYPE_BD_ADDR      1  /* Replace dword with Bitmap Descriptor addr */
#define SAVAGE_RELOC_TYPE_TEX_ADDR     2  /* Replace dword with Texture Addr reg value */
#define SAVAGE_RELOC_TYPE_ZBUF_ADDR    3  /* Replace dword with Z-Buffer Addr reg value */
#define SAVAGE_RELOC_TYPE_DEST_ADDR    4  /* Replace dword with Dest Addr reg value */

/* Command buffer submission flags */
#define SAVAGE_CMDBUF_WAIT_IDLE        (1u << 0)  /* Wait for GPU idle before returning */
#define SAVAGE_CMDBUF_USE_BCI_MMIO     (1u << 1)  /* Force direct validated BCI MMIO path */

struct drm_savage_kms_getparam {
	uint32_t param;
	uint32_t pad;
	uint64_t value;
};

struct drm_savage_kms_gem_create {
	uint64_t size;      /* In: requested bytes; Out: page-aligned bytes */
	uint32_t domains;   /* In: bitmask of SAVAGE_GEM_DOMAIN_* */
	uint32_t flags;     /* In: SAVAGE_GEM_CREATE_* */
	uint32_t handle;    /* Out: GEM handle */
	uint32_t pad;
};

struct drm_savage_kms_gem_mmap {
	uint32_t handle;    /* In: GEM handle */
	uint32_t pad;
	uint64_t offset;    /* Out: fake mmap offset for mmap(2) */
};

struct drm_savage_kms_gem_pread {
	uint32_t handle;    /* In: GEM handle */
	uint32_t pad;
	uint64_t offset;    /* In: byte offset within BO */
	uint64_t size;      /* In: bytes to read */
	uint64_t data_ptr;  /* In: userspace pointer */
};

struct drm_savage_kms_gem_pwrite {
	uint32_t handle;    /* In: GEM handle */
	uint32_t pad;
	uint64_t offset;    /* In: byte offset within BO */
	uint64_t size;      /* In: bytes to write */
	uint64_t data_ptr;  /* In: userspace pointer */
};

struct drm_savage_kms_gem_wait {
	uint32_t handle;      /* In: GEM handle */
	uint32_t flags;       /* In: reserved (0) */
	int64_t  timeout_ns;  /* In: relative timeout in ns (<0 = infinite) */
};

/*
 * Relocation entry patching a dword inside the submitted BCI command buffer
 * with the kernel-validated GPU offset of a GEM buffer object.
 */
struct drm_savage_kms_reloc {
	uint32_t target_handle; /* GEM handle referenced by command stream */
	uint32_t cmd_dword_idx; /* Index (in 32-bit dwords) inside cmdbuf */
	uint32_t delta;         /* Byte offset inside target BO */
	uint32_t reloc_type;    /* SAVAGE_RELOC_TYPE_* */
	uint32_t mask;          /* Optional register bits to preserve (OR'd in) */
	uint32_t flags;         /* Reserved (0) */
};

struct drm_savage_kms_cmdbuf_submit {
	uint64_t cmd_ptr;       /* In: userspace pointer to uint32_t BCI dwords */
	uint32_t cmd_dwords;    /* In: number of 32-bit dwords (max 16384) */
	uint32_t reloc_count;   /* In: number of drm_savage_kms_reloc entries */
	uint64_t relocs_ptr;    /* In: userspace pointer to reloc array */
	uint32_t flags;         /* In: SAVAGE_CMDBUF_* */
	uint32_t fence_seq;     /* Out: assigned monotonic fence sequence */
};

struct drm_savage_kms_event_wait {
	uint32_t fence_seq;     /* In: fence sequence returned by CMDBUF_SUBMIT */
	uint32_t flags;         /* In: reserved (0) */
	int64_t  timeout_ns;    /* In: relative timeout in ns (<0 = infinite) */
};

#define DRM_IOCTL_SAVAGE_KMS_GETPARAM \
	DRM_IOWR(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GETPARAM, \
		 struct drm_savage_kms_getparam)

#define DRM_IOCTL_SAVAGE_KMS_GEM_CREATE \
	DRM_IOWR(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_CREATE, \
		 struct drm_savage_kms_gem_create)

#define DRM_IOCTL_SAVAGE_KMS_GEM_MMAP \
	DRM_IOWR(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_MMAP, \
		 struct drm_savage_kms_gem_mmap)

#define DRM_IOCTL_SAVAGE_KMS_GEM_PREAD \
	DRM_IOW(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_PREAD, \
		struct drm_savage_kms_gem_pread)

#define DRM_IOCTL_SAVAGE_KMS_GEM_PWRITE \
	DRM_IOW(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_PWRITE, \
		struct drm_savage_kms_gem_pwrite)

#define DRM_IOCTL_SAVAGE_KMS_GEM_WAIT \
	DRM_IOW(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_WAIT, \
		struct drm_savage_kms_gem_wait)

#define DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT \
	DRM_IOWR(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_CMDBUF_SUBMIT, \
		 struct drm_savage_kms_cmdbuf_submit)

#define DRM_IOCTL_SAVAGE_KMS_EVENT_WAIT \
	DRM_IOW(DRM_COMMAND_BASE + DRM_SAVAGE_KMS_EVENT_WAIT, \
		struct drm_savage_kms_event_wait)

#if defined(__cplusplus)
}
#endif

#endif /* _UAPI_SAVAGE_KMS_DRM_H_ */
