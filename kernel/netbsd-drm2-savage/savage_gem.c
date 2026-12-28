/* SPDX-License-Identifier: MIT */
/*
 * GEM buffer object allocator for S3 SuperSavage / Savage4 on NetBSD 11 drm2.
 *
 * Manages on-card VRAM (16 MiB on ThinkPad T23) via drm_mm for scanout,
 * color/depth renderbuffers, and textures, with dumb-buffer and pread/pwrite
 * support so xf86-video-modesetting and Mesa Amber DRI2 work seamlessly.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/systm.h>
#include <sys/mutex.h>

#include <drm/drm_gem.h>
#include <drm/drm_mm.h>

#include "savage_drv.h"

#define SAVAGE_VRAM_ALIGN 4096u

int
savage_gem_init(struct savage_drm_device *sdev)
{
	mutex_init(&sdev->vram_lock, MUTEX_DEFAULT, IPL_NONE);
	drm_mm_init(&sdev->vram_mm, 0, sdev->vram_usable);
	return 0;
}

void
savage_gem_fini(struct savage_drm_device *sdev)
{
	mutex_enter(&sdev->vram_lock);
	drm_mm_takedown(&sdev->vram_mm);
	mutex_exit(&sdev->vram_lock);
	mutex_destroy(&sdev->vram_lock);
}

struct savage_gem_object *
savage_gem_create_object(struct drm_device *ddev, uint64_t size,
    uint32_t domains, uint32_t flags)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct savage_gem_object *sobj;
	uint64_t aligned_size;
	int ret;

	if (size == 0 || size > sdev->vram_usable)
		return NULL;

	aligned_size = roundup(size, SAVAGE_VRAM_ALIGN);

	sobj = kmem_zalloc(sizeof(*sobj), KM_SLEEP);
	sobj->domains = domains ? domains : SAVAGE_GEM_DOMAIN_VRAM;
	sobj->flags = flags;

	/* Initialize core GEM object (private VRAM-backed object) */
	drm_gem_private_object_init(ddev, &sobj->base, (size_t)aligned_size);

	if (sobj->domains & SAVAGE_GEM_DOMAIN_VRAM) {
		uint64_t align = (flags & SAVAGE_GEM_CREATE_TILED) ?
		    (64u * 1024u) : SAVAGE_VRAM_ALIGN;

		mutex_enter(&sdev->vram_lock);
		ret = drm_mm_insert_node_generic(&sdev->vram_mm,
		    &sobj->vram_node, aligned_size, align, 0,
		    DRM_MM_INSERT_BEST);
		mutex_exit(&sdev->vram_lock);

		if (ret != 0) {
			drm_gem_object_release(&sobj->base);
			kmem_free(sobj, sizeof(*sobj));
			return NULL;
		}
		sobj->vram_allocated = true;
		sobj->vram_offset = sobj->vram_node.start;
	} else {
		sobj->cpu_backing = kmem_zalloc((size_t)aligned_size, KM_SLEEP);
	}

	return sobj;
}

void
savage_gem_free_object(struct drm_gem_object *obj)
{
	struct savage_gem_object *sobj = to_savage_gem(obj);
	struct savage_drm_device *sdev = obj->dev->dev_private;

	drm_gem_free_mmap_offset(obj);

	if (sobj->vram_allocated) {
		mutex_enter(&sdev->vram_lock);
		drm_mm_remove_node(&sobj->vram_node);
		mutex_exit(&sdev->vram_lock);
		sobj->vram_allocated = false;
	}

	if (sobj->cpu_backing != NULL) {
		kmem_free(sobj->cpu_backing, obj->size);
		sobj->cpu_backing = NULL;
	}

	drm_gem_object_release(obj);
	kmem_free(sobj, sizeof(*sobj));
}

int
savage_gem_dumb_create(struct drm_file *file, struct drm_device *ddev,
    struct drm_mode_create_dumb *args)
{
	struct savage_gem_object *sobj;
	uint32_t pitch;
	uint64_t size;
	int ret;

	/* Align stride to 64 bytes for Savage 2D/3D hardware */
	pitch = roundup(args->width * ((args->bpp + 7u) / 8u), 64u);
	size = (uint64_t)pitch * args->height;

	sobj = savage_gem_create_object(ddev, size,
	    SAVAGE_GEM_DOMAIN_VRAM, SAVAGE_GEM_CREATE_SCANOUT);
	if (sobj == NULL)
		return ENOMEM;

	ret = drm_gem_handle_create(file, &sobj->base, &args->handle);
	drm_gem_object_put_unlocked(&sobj->base);
	if (ret != 0)
		return ret;

	args->pitch = pitch;
	args->size = sobj->base.size;
	return 0;
}

int
savage_gem_dumb_map_offset(struct drm_file *file, struct drm_device *ddev,
    uint32_t handle, uint64_t *offset)
{
	struct drm_gem_object *obj;
	int ret;

	obj = drm_gem_object_lookup(file, handle);
	if (obj == NULL)
		return ENOENT;

	ret = drm_gem_create_mmap_offset(obj);
	if (ret == 0)
		*offset = drm_vma_node_offset_addr(&obj->vma_node);

	drm_gem_object_put_unlocked(obj);
	return ret;
}

int
savage_gem_create_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct drm_savage_kms_gem_create *args = data;
	struct savage_gem_object *sobj;
	int ret;

	sobj = savage_gem_create_object(ddev, args->size,
	    args->domains, args->flags);
	if (sobj == NULL)
		return ENOMEM;

	ret = drm_gem_handle_create(file, &sobj->base, &args->handle);
	if (ret == 0)
		args->size = sobj->base.size;

	drm_gem_object_put_unlocked(&sobj->base);
	return ret;
}

int
savage_gem_mmap_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct drm_savage_kms_gem_mmap *args = data;

	return savage_gem_dumb_map_offset(file, ddev, args->handle,
	    &args->offset);
}

int
savage_gem_pread_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_gem_pread *args = data;
	struct drm_gem_object *obj;
	struct savage_gem_object *sobj;
	void *kbuf;
	int ret = 0;

	obj = drm_gem_object_lookup(file, args->handle);
	if (obj == NULL)
		return ENOENT;
	sobj = to_savage_gem(obj);

	if (args->offset > obj->size || args->size > obj->size - args->offset) {
		ret = EINVAL;
		goto out;
	}
	if (args->size == 0)
		goto out;

	/* Ensure GPU has finished writing before CPU reads VRAM */
	mutex_enter(&sdev->bci_lock);
	(void)savage_bci_wait_idle(sdev);
	mutex_exit(&sdev->bci_lock);

	kbuf = kmem_alloc((size_t)args->size, KM_SLEEP);
	if (sobj->vram_allocated) {
		bus_space_read_region_1(sdev->fb_bst, sdev->fb_bsh,
		    (bus_size_t)(sobj->vram_offset + args->offset),
		    kbuf, (size_t)args->size);
	} else if (sobj->cpu_backing != NULL) {
		memcpy(kbuf, (const uint8_t *)sobj->cpu_backing + args->offset,
		    (size_t)args->size);
	}

	ret = copyout(kbuf, (void *)(uintptr_t)args->data_ptr,
	    (size_t)args->size);
	kmem_free(kbuf, (size_t)args->size);

out:
	drm_gem_object_put_unlocked(obj);
	return ret;
}

int
savage_gem_pwrite_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_gem_pwrite *args = data;
	struct drm_gem_object *obj;
	struct savage_gem_object *sobj;
	void *kbuf;
	int ret = 0;

	obj = drm_gem_object_lookup(file, args->handle);
	if (obj == NULL)
		return ENOENT;
	sobj = to_savage_gem(obj);

	if (args->offset > obj->size || args->size > obj->size - args->offset) {
		ret = EINVAL;
		goto out;
	}
	if (args->size == 0)
		goto out;

	kbuf = kmem_alloc((size_t)args->size, KM_SLEEP);
	ret = copyin((const void *)(uintptr_t)args->data_ptr, kbuf,
	    (size_t)args->size);
	if (ret != 0) {
		kmem_free(kbuf, (size_t)args->size);
		goto out;
	}

	if (sobj->vram_allocated) {
		bus_space_write_region_1(sdev->fb_bst, sdev->fb_bsh,
		    (bus_size_t)(sobj->vram_offset + args->offset),
		    kbuf, (size_t)args->size);
	} else if (sobj->cpu_backing != NULL) {
		memcpy((uint8_t *)sobj->cpu_backing + args->offset, kbuf,
		    (size_t)args->size);
	}

	kmem_free(kbuf, (size_t)args->size);

out:
	drm_gem_object_put_unlocked(obj);
	return ret;
}

int
savage_gem_wait_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_gem_wait *args = data;
	struct drm_gem_object *obj;
	int ret;

	obj = drm_gem_object_lookup(file, args->handle);
	if (obj == NULL)
		return ENOENT;

	mutex_enter(&sdev->bci_lock);
	ret = savage_bci_wait_idle(sdev);
	mutex_exit(&sdev->bci_lock);

	drm_gem_object_put_unlocked(obj);
	return ret;
}
