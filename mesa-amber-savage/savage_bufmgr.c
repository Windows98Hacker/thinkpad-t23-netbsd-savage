/* SPDX-License-Identifier: MIT */
/*
 * GEM buffer object manager and BCI packet batch builder for Mesa Amber 21.3.
 */

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

#include <xf86drm.h>

#include "savage_bufmgr.h"

struct savage_bo *
savage_bo_alloc(int drm_fd, uint64_t size, uint32_t domains, uint32_t flags)
{
	struct drm_savage_kms_gem_create req;
	struct savage_bo *bo;

	memset(&req, 0, sizeof(req));
	req.size = size;
	req.domains = domains;
	req.flags = flags;

	if (drmIoctl(drm_fd, DRM_IOCTL_SAVAGE_KMS_GEM_CREATE, &req) != 0)
		return NULL;

	bo = calloc(1, sizeof(*bo));
	if (bo == NULL) {
		struct drm_gem_close close_req = { .handle = req.handle };
		(void)drmIoctl(drm_fd, DRM_IOCTL_GEM_CLOSE, &close_req);
		return NULL;
	}

	bo->drm_fd = drm_fd;
	bo->handle = req.handle;
	bo->size = req.size;
	bo->domains = domains;
	bo->flags = flags;
	bo->refcount = 1;
	return bo;
}

struct savage_bo *
savage_bo_from_flink(int drm_fd, uint32_t flink_name)
{
	struct drm_gem_open req;
	struct savage_bo *bo;

	memset(&req, 0, sizeof(req));
	req.name = flink_name;

	if (drmIoctl(drm_fd, DRM_IOCTL_GEM_OPEN, &req) != 0)
		return NULL;

	bo = calloc(1, sizeof(*bo));
	if (bo == NULL) {
		struct drm_gem_close close_req = { .handle = req.handle };
		(void)drmIoctl(drm_fd, DRM_IOCTL_GEM_CLOSE, &close_req);
		return NULL;
	}

	bo->drm_fd = drm_fd;
	bo->handle = req.handle;
	bo->flink_name = flink_name;
	bo->size = req.size;
	bo->domains = SAVAGE_GEM_DOMAIN_VRAM;
	bo->refcount = 1;
	return bo;
}

void
savage_bo_ref(struct savage_bo *bo)
{
	if (bo != NULL)
		bo->refcount++;
}

void
savage_bo_unref(struct savage_bo *bo)
{
	struct drm_gem_close close_req;

	if (bo == NULL)
		return;
	if (--bo->refcount > 0)
		return;

	savage_bo_unmap(bo);

	memset(&close_req, 0, sizeof(close_req));
	close_req.handle = bo->handle;
	(void)drmIoctl(bo->drm_fd, DRM_IOCTL_GEM_CLOSE, &close_req);
	free(bo);
}

void *
savage_bo_map(struct savage_bo *bo)
{
	struct drm_savage_kms_gem_mmap req;
	void *ptr;

	if (bo == NULL)
		return NULL;
	if (bo->map_ptr != NULL)
		return bo->map_ptr;

	memset(&req, 0, sizeof(req));
	req.handle = bo->handle;
	if (drmIoctl(bo->drm_fd, DRM_IOCTL_SAVAGE_KMS_GEM_MMAP, &req) != 0)
		return NULL;

	ptr = mmap(NULL, (size_t)bo->size, PROT_READ | PROT_WRITE, MAP_SHARED,
	    bo->drm_fd, (off_t)req.offset);
	if (ptr == MAP_FAILED)
		return NULL;

	bo->map_ptr = ptr;
	return ptr;
}

void
savage_bo_unmap(struct savage_bo *bo)
{
	if (bo != NULL && bo->map_ptr != NULL) {
		munmap(bo->map_ptr, (size_t)bo->size);
		bo->map_ptr = NULL;
	}
}

int
savage_bo_pwrite(struct savage_bo *bo, uint64_t offset, uint64_t size,
    const void *data)
{
	struct drm_savage_kms_gem_pwrite req;

	memset(&req, 0, sizeof(req));
	req.handle = bo->handle;
	req.offset = offset;
	req.size = size;
	req.data_ptr = (uint64_t)(uintptr_t)data;
	return drmIoctl(bo->drm_fd, DRM_IOCTL_SAVAGE_KMS_GEM_PWRITE, &req);
}

int
savage_bo_pread(struct savage_bo *bo, uint64_t offset, uint64_t size,
    void *data)
{
	struct drm_savage_kms_gem_pread req;

	memset(&req, 0, sizeof(req));
	req.handle = bo->handle;
	req.offset = offset;
	req.size = size;
	req.data_ptr = (uint64_t)(uintptr_t)data;
	return drmIoctl(bo->drm_fd, DRM_IOCTL_SAVAGE_KMS_GEM_PREAD, &req);
}

int
savage_bo_wait(struct savage_bo *bo, int64_t timeout_ns)
{
	struct drm_savage_kms_gem_wait req;

	memset(&req, 0, sizeof(req));
	req.handle = bo->handle;
	req.timeout_ns = timeout_ns;
	return drmIoctl(bo->drm_fd, DRM_IOCTL_SAVAGE_KMS_GEM_WAIT, &req);
}

int
savage_batch_init(struct savage_batch *batch, int drm_fd)
{
	memset(batch, 0, sizeof(*batch));
	batch->drm_fd = drm_fd;
	batch->cmd_cap = SAVAGE_MAX_CMDBUF_DWORDS;
	batch->reloc_cap = SAVAGE_MAX_RELOCS;

	batch->cmd = calloc(batch->cmd_cap, sizeof(uint32_t));
	batch->relocs = calloc(batch->reloc_cap, sizeof(*batch->relocs));
	if (batch->cmd == NULL || batch->relocs == NULL) {
		savage_batch_fini(batch);
		return -ENOMEM;
	}
	return 0;
}

void
savage_batch_fini(struct savage_batch *batch)
{
	free(batch->cmd);
	free(batch->relocs);
	memset(batch, 0, sizeof(*batch));
}

void
savage_batch_reset(struct savage_batch *batch)
{
	batch->cmd_used = 0;
	batch->reloc_used = 0;
}

bool
savage_batch_has_space(const struct savage_batch *batch,
    uint32_t dwords, uint32_t relocs)
{
	return (batch->cmd_used + dwords <= batch->cmd_cap) &&
	       (batch->reloc_used + relocs <= batch->reloc_cap);
}

int
savage_batch_flush(struct savage_batch *batch, uint32_t submit_flags)
{
	struct drm_savage_kms_cmdbuf_submit req;
	int ret;

	if (batch->cmd_used == 0)
		return 0;

	memset(&req, 0, sizeof(req));
	req.cmd_ptr = (uint64_t)(uintptr_t)batch->cmd;
	req.cmd_dwords = batch->cmd_used;
	req.reloc_count = batch->reloc_used;
	req.relocs_ptr = (uint64_t)(uintptr_t)batch->relocs;
	req.flags = submit_flags;

	ret = drmIoctl(batch->drm_fd, DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT, &req);
	if (ret == 0)
		batch->last_fence = req.fence_seq;

	savage_batch_reset(batch);
	return ret;
}

static int
savage_batch_add_reloc(struct savage_batch *batch, uint32_t cmd_dword_idx,
    struct savage_bo *bo, uint32_t delta, uint32_t reloc_type, uint32_t mask)
{
	struct drm_savage_kms_reloc *r;

	if (bo == NULL || batch->reloc_used >= batch->reloc_cap)
		return -ENOSPC;

	r = &batch->relocs[batch->reloc_used++];
	r->target_handle = bo->handle;
	r->cmd_dword_idx = cmd_dword_idx;
	r->delta = delta;
	r->reloc_type = reloc_type;
	r->mask = mask;
	r->flags = 0;
	return 0;
}

int
savage_batch_emit_reg(struct savage_batch *batch, uint32_t reg_addr,
    uint32_t value)
{
	if (!savage_batch_has_space(batch, 3, 0)) {
		int ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	batch->cmd[batch->cmd_used++] = SAVAGE_PKT_HDR(SAVAGE_PKT_SET_REG, 0, 2);
	batch->cmd[batch->cmd_used++] = reg_addr;
	batch->cmd[batch->cmd_used++] = value;
	return 0;
}

int
savage_batch_emit_reg_reloc(struct savage_batch *batch, uint32_t reg_addr,
    struct savage_bo *bo, uint32_t delta, uint32_t reloc_type, uint32_t mask)
{
	uint32_t val_idx;

	if (!savage_batch_has_space(batch, 3, 1)) {
		int ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	batch->cmd[batch->cmd_used++] = SAVAGE_PKT_HDR(SAVAGE_PKT_SET_REG, 0, 2);
	batch->cmd[batch->cmd_used++] = reg_addr;
	val_idx = batch->cmd_used++;
	batch->cmd[val_idx] = mask;

	return savage_batch_add_reloc(batch, val_idx, bo, delta,
	    reloc_type, mask);
}

int
savage_batch_emit_wait_idle(struct savage_batch *batch)
{
	if (!savage_batch_has_space(batch, 1, 0)) {
		int ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	batch->cmd[batch->cmd_used++] = SAVAGE_PKT_HDR(SAVAGE_PKT_WAIT_IDLE, 0, 0);
	return 0;
}

int
savage_batch_emit_fill_rect(struct savage_batch *batch,
    struct savage_bo *dst_bo, uint32_t dst_stride,
    uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color)
{
	const uint32_t payload_dw = sizeof(struct savage_pkt_fill_rect) / 4u;
	uint32_t base_idx;
	struct savage_pkt_fill_rect pkt;

	if (!savage_batch_has_space(batch, 1u + payload_dw, 1)) {
		int ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	memset(&pkt, 0, sizeof(pkt));
	pkt.dst_addr = 0;
	pkt.dst_stride = dst_stride;
	pkt.x_y = ((uint32_t)y << 16) | x;
	pkt.w_h = ((uint32_t)h << 16) | w;
	pkt.color = color;
	pkt.rop = 0xf0u; /* PATCOPY */

	batch->cmd[batch->cmd_used++] =
	    SAVAGE_PKT_HDR(SAVAGE_PKT_FILL_RECT, 0, payload_dw);
	base_idx = batch->cmd_used;
	memcpy(&batch->cmd[base_idx], &pkt, sizeof(pkt));
	batch->cmd_used += payload_dw;

	return savage_batch_add_reloc(batch, base_idx, dst_bo, 0,
	    SAVAGE_RELOC_TYPE_DEST_ADDR, 0);
}

int
savage_batch_emit_blit_rect(struct savage_batch *batch,
    struct savage_bo *src_bo, uint32_t src_stride,
    struct savage_bo *dst_bo, uint32_t dst_stride,
    uint16_t sx, uint16_t sy, uint16_t dx, uint16_t dy,
    uint16_t w, uint16_t h)
{
	const uint32_t payload_dw = sizeof(struct savage_pkt_blit_rect) / 4u;
	uint32_t base_idx;
	struct savage_pkt_blit_rect pkt;
	int ret;

	if (!savage_batch_has_space(batch, 1u + payload_dw, 2)) {
		ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	memset(&pkt, 0, sizeof(pkt));
	pkt.src_stride = src_stride;
	pkt.dst_stride = dst_stride;
	pkt.src_xy = ((uint32_t)sy << 16) | sx;
	pkt.dst_xy = ((uint32_t)dy << 16) | dx;
	pkt.w_h = ((uint32_t)h << 16) | w;
	pkt.rop = 0xccu; /* SRCCOPY */

	batch->cmd[batch->cmd_used++] =
	    SAVAGE_PKT_HDR(SAVAGE_PKT_BLIT_RECT, 0, payload_dw);
	base_idx = batch->cmd_used;
	memcpy(&batch->cmd[base_idx], &pkt, sizeof(pkt));
	batch->cmd_used += payload_dw;

	ret = savage_batch_add_reloc(batch, base_idx + 0, src_bo, 0,
	    SAVAGE_RELOC_TYPE_VRAM_OFFSET, 0);
	if (ret != 0)
		return ret;
	return savage_batch_add_reloc(batch, base_idx + 2, dst_bo, 0,
	    SAVAGE_RELOC_TYPE_VRAM_OFFSET, 0);
}

int
savage_batch_emit_draw_prim(struct savage_batch *batch,
    uint32_t prim_type, const struct savage_hw_vertex *verts,
    uint32_t num_verts)
{
	uint32_t payload_dw = num_verts * SAVAGE_VERTEX_DWORDS;

	if (num_verts < 3 || payload_dw + 1u > batch->cmd_cap)
		return -EINVAL;

	if (!savage_batch_has_space(batch, 1u + payload_dw, 0)) {
		int ret = savage_batch_flush(batch, 0);
		if (ret != 0)
			return ret;
	}

	batch->cmd[batch->cmd_used++] =
	    SAVAGE_PKT_HDR(SAVAGE_PKT_DRAW_PRIM, prim_type & 0x0fu, payload_dw);
	memcpy(&batch->cmd[batch->cmd_used], verts,
	    (size_t)payload_dw * sizeof(uint32_t));
	batch->cmd_used += payload_dw;
	return 0;
}
