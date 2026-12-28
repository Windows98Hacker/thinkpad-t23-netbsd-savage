/* SPDX-License-Identifier: MIT */
/*
 * Phase 2: NetBSD compat_linux DRM ioctl translator for savagedrmkms.
 *
 * Target location in NetBSD 11 src tree:
 *   sys/compat/linux/common/linux_drm_savage.c
 *
 * Why this is tiny:
 *   include/uapi/drm/savage_kms_drm.h was intentionally designed with fixed-size
 *   explicitly padded structs (uint32_t / uint64_t / int64_t) so the struct
 *   memory layout on Linux i386 and NetBSD i386 is byte-for-byte identical.
 *   Only the Linux _IOC(...) ioctl command encoding (direction/size/type/nr)
 *   differs from BSD _IOC(...) and needs translation before forwarding to
 *   NetBSD's native DRM device file descriptor.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/file.h>
#include <sys/filedesc.h>
#include <sys/ioctl.h>

#include <compat/linux/common/linux_types.h>
#include <compat/linux/common/linux_ioctl.h>

#include <uapi/drm/savage_kms_drm.h>

/* Linux DRM ioctl command magic ('d' = 0x64) */
#define LINUX_DRM_IOCTL_BASE 'd'

#define LINUX_DRM_COMMAND_BASE 0x40

#define LINUX_DRM_IOCTL_SAVAGE_GETPARAM \
	_LINUX_IOWR(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GETPARAM, \
	    struct drm_savage_kms_getparam)

#define LINUX_DRM_IOCTL_SAVAGE_GEM_CREATE \
	_LINUX_IOWR(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_CREATE, \
	    struct drm_savage_kms_gem_create)

#define LINUX_DRM_IOCTL_SAVAGE_GEM_MMAP \
	_LINUX_IOWR(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_MMAP, \
	    struct drm_savage_kms_gem_mmap)

#define LINUX_DRM_IOCTL_SAVAGE_GEM_PREAD \
	_LINUX_IOW(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_PREAD, \
	    struct drm_savage_kms_gem_pread)

#define LINUX_DRM_IOCTL_SAVAGE_GEM_PWRITE \
	_LINUX_IOW(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_PWRITE, \
	    struct drm_savage_kms_gem_pwrite)

#define LINUX_DRM_IOCTL_SAVAGE_GEM_WAIT \
	_LINUX_IOW(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_GEM_WAIT, \
	    struct drm_savage_kms_gem_wait)

#define LINUX_DRM_IOCTL_SAVAGE_CMDBUF_SUBMIT \
	_LINUX_IOWR(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_CMDBUF_SUBMIT, \
	    struct drm_savage_kms_cmdbuf_submit)

#define LINUX_DRM_IOCTL_SAVAGE_EVENT_WAIT \
	_LINUX_IOW(LINUX_DRM_IOCTL_BASE, \
	    LINUX_DRM_COMMAND_BASE + DRM_SAVAGE_KMS_EVENT_WAIT, \
	    struct drm_savage_kms_event_wait)

/*
 * Map a Linux i386 Savage DRM ioctl command number to its NetBSD native
 * DRM_IOCTL_SAVAGE_KMS_* equivalent. Returns 0 if not a Savage DRM ioctl.
 */
u_long
linux_to_netbsd_savage_drm_ioctl(u_long linux_cmd)
{
	switch (linux_cmd) {
	case LINUX_DRM_IOCTL_SAVAGE_GETPARAM:
		return DRM_IOCTL_SAVAGE_KMS_GETPARAM;
	case LINUX_DRM_IOCTL_SAVAGE_GEM_CREATE:
		return DRM_IOCTL_SAVAGE_KMS_GEM_CREATE;
	case LINUX_DRM_IOCTL_SAVAGE_GEM_MMAP:
		return DRM_IOCTL_SAVAGE_KMS_GEM_MMAP;
	case LINUX_DRM_IOCTL_SAVAGE_GEM_PREAD:
		return DRM_IOCTL_SAVAGE_KMS_GEM_PREAD;
	case LINUX_DRM_IOCTL_SAVAGE_GEM_PWRITE:
		return DRM_IOCTL_SAVAGE_KMS_GEM_PWRITE;
	case LINUX_DRM_IOCTL_SAVAGE_GEM_WAIT:
		return DRM_IOCTL_SAVAGE_KMS_GEM_WAIT;
	case LINUX_DRM_IOCTL_SAVAGE_CMDBUF_SUBMIT:
		return DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT;
	case LINUX_DRM_IOCTL_SAVAGE_EVENT_WAIT:
		return DRM_IOCTL_SAVAGE_KMS_EVENT_WAIT;
	default:
		return 0;
	}
}
