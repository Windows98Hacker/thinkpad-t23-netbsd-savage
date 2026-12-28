/* Minimal host-test stub for <drm/drm.h> */
#ifndef _TEST_STUB_DRM_H_
#define _TEST_STUB_DRM_H_

#include <stdint.h>
#include <sys/ioctl.h>

#define DRM_IOCTL_BASE   'd'
#define DRM_COMMAND_BASE 0x40

#define DRM_IOW(nr, type)  _IOW(DRM_IOCTL_BASE, nr, type)
#define DRM_IOWR(nr, type) _IOWR(DRM_IOCTL_BASE, nr, type)

struct drm_gem_close {
	uint32_t handle;
	uint32_t pad;
};

struct drm_gem_open {
	uint32_t name;
	uint32_t handle;
	uint64_t size;
};

#define DRM_IOCTL_GEM_CLOSE DRM_IOW(0x09, struct drm_gem_close)
#define DRM_IOCTL_GEM_OPEN  DRM_IOWR(0x0b, struct drm_gem_open)

#endif /* _TEST_STUB_DRM_H_ */
