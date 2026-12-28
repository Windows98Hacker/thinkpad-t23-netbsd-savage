/* SPDX-License-Identifier: MIT */
/*
 * Userspace GEM buffer manager and validated BCI command batch builder
 * for Mesa Amber 21.3 S3 SuperSavage / Savage4 DRI2 driver.
 */

#ifndef _SAVAGE_BUFMGR_H_
#define _SAVAGE_BUFMGR_H_

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include <hw/savage_regs.h>
#include <hw/savage_bci.h>
#include <uapi/drm/savage_kms_drm.h>

struct savage_bo {
	int       drm_fd;
	uint32_t  handle;
	uint32_t  flink_name;
	uint64_t  size;
	uint32_t  domains;
	uint32_t  flags;
	void     *map_ptr;
	int       refcount;
};

struct savage_batch {
	int                         drm_fd;
	uint32_t                   *cmd;
	uint32_t                    cmd_used;
	uint32_t                    cmd_cap;
	struct drm_savage_kms_reloc *relocs;
	uint32_t                    reloc_used;
	uint32_t                    reloc_cap;
	uint32_t                    last_fence;
};

/* Buffer Object lifecycle */
struct savage_bo *savage_bo_alloc(int drm_fd, uint64_t size,
    uint32_t domains, uint32_t flags);
struct savage_bo *savage_bo_from_flink(int drm_fd, uint32_t flink_name);
void              savage_bo_ref(struct savage_bo *bo);
void              savage_bo_unref(struct savage_bo *bo);
void             *savage_bo_map(struct savage_bo *bo);
void              savage_bo_unmap(struct savage_bo *bo);
int               savage_bo_pwrite(struct savage_bo *bo, uint64_t offset,
    uint64_t size, const void *data);
int               savage_bo_pread(struct savage_bo *bo, uint64_t offset,
    uint64_t size, void *data);
int               savage_bo_wait(struct savage_bo *bo, int64_t timeout_ns);

/* Command Batch builder */
int  savage_batch_init(struct savage_batch *batch, int drm_fd);
void savage_batch_fini(struct savage_batch *batch);
void savage_batch_reset(struct savage_batch *batch);
bool savage_batch_has_space(const struct savage_batch *batch,
    uint32_t dwords, uint32_t relocs);
int  savage_batch_flush(struct savage_batch *batch, uint32_t submit_flags);

/* Packet emitters */
int savage_batch_emit_reg(struct savage_batch *batch, uint32_t reg_addr,
    uint32_t value);
int savage_batch_emit_reg_reloc(struct savage_batch *batch, uint32_t reg_addr,
    struct savage_bo *bo, uint32_t delta, uint32_t reloc_type, uint32_t mask);
int savage_batch_emit_wait_idle(struct savage_batch *batch);
int savage_batch_emit_fill_rect(struct savage_batch *batch,
    struct savage_bo *dst_bo, uint32_t dst_stride,
    uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color);
int savage_batch_emit_blit_rect(struct savage_batch *batch,
    struct savage_bo *src_bo, uint32_t src_stride,
    struct savage_bo *dst_bo, uint32_t dst_stride,
    uint16_t sx, uint16_t sy, uint16_t dx, uint16_t dy,
    uint16_t w, uint16_t h);
int savage_batch_emit_draw_prim(struct savage_batch *batch,
    uint32_t prim_type, const struct savage_hw_vertex *verts,
    uint32_t num_verts);

#endif /* _SAVAGE_BUFMGR_H_ */
