/* SPDX-License-Identifier: MIT */
/*
 * Kernel command-buffer submission & BCI hardware emission for savagedrmkms.
 *
 * Replaces DRI1's insecure direct-FIFO / SAREA lock design with validated
 * GEM relocation patching and kernel-serialized BCI FIFO writes.
 */

#include <sys/cdefs.h>
#include <sys/param.h>
#include <sys/kmem.h>
#include <sys/systm.h>
#include <sys/mutex.h>

#include <drm/drm_gem.h>

#include "savage_drv.h"

static int
savage_apply_relocs(struct drm_file *file, uint32_t *cmd, uint32_t cmd_dwords,
    const struct drm_savage_kms_reloc *relocs, uint32_t reloc_count,
    uint32_t fence_seq)
{
	uint32_t i;

	for (i = 0; i < reloc_count; i++) {
		struct drm_gem_object *obj;
		struct savage_gem_object *sobj;
		uint64_t gpu_addr;
		uint32_t patched;

		obj = drm_gem_object_lookup(file, relocs[i].target_handle);
		if (obj == NULL)
			return ENOENT;
		sobj = to_savage_gem(obj);

		if (!sobj->vram_allocated ||
		    relocs[i].delta >= obj->size) {
			drm_gem_object_put_unlocked(obj);
			return EINVAL;
		}

		gpu_addr = sobj->vram_offset + relocs[i].delta;

		switch (relocs[i].reloc_type) {
		case SAVAGE_RELOC_TYPE_VRAM_OFFSET:
			patched = ((uint32_t)gpu_addr & ~0x7ffu) |
			          (relocs[i].mask & 0x7ffu);
			break;
		case SAVAGE_RELOC_TYPE_DEST_ADDR:
			/* savageRegDestCtrl: bits 21:8 = (vram_offset >> 11) (2 KiB aligned) */
			patched = (relocs[i].mask & ~(0x3fffu << 8)) |
			          ((((uint32_t)gpu_addr >> 11) & 0x3fffu) << 8);
			break;
		case SAVAGE_RELOC_TYPE_ZBUF_ADDR:
			/* savageRegZBufOffset: bits 13:0 = (vram_offset >> 11) (2 KiB aligned) */
			patched = (relocs[i].mask & ~0x3fffu) |
			          (((uint32_t)gpu_addr >> 11) & 0x3fffu);
			break;
		case SAVAGE_RELOC_TYPE_TEX_ADDR:
			/* savageRegTexAddr: bits 31:3 = (vram_offset >> 3), bits 1:0 = mem type */
			patched = ((uint32_t)gpu_addr & ~0x7u) |
			          (relocs[i].mask & 0x7u);
			break;
		case SAVAGE_RELOC_TYPE_BD_ADDR:
			/* Bitmap Descriptor offset shifted right by 3 bytes */
			patched = (uint32_t)(gpu_addr >> 3);
			break;
		default:
			drm_gem_object_put_unlocked(obj);
			return EINVAL;
		}

		cmd[relocs[i].cmd_dword_idx] = patched;
		sobj->last_fence = fence_seq;
		drm_gem_object_put_unlocked(obj);
	}

	return 0;
}

static int
savage_emit_cmdbuf_bci(struct savage_drm_device *sdev, const uint32_t *cmd,
    uint32_t cmd_dwords)
{
	uint32_t pos = 0;
	int ret;

	while (pos < cmd_dwords) {
		uint32_t hdr = cmd[pos++];
		uint32_t op = SAVAGE_PKT_GET_OP(hdr);
		uint32_t flags = SAVAGE_PKT_GET_FLAGS(hdr);
		uint32_t count = SAVAGE_PKT_GET_COUNT(hdr);
		uint32_t i;

		switch (op) {
		case SAVAGE_PKT_NOP:
			ret = savage_bci_wait_fifo(sdev, 1);
			if (ret != 0)
				return ret;
			savage_bci_write_dword(sdev, BCI_CMD_2D_NOP);
			break;

		case SAVAGE_PKT_WAIT_IDLE:
			ret = savage_bci_wait_fifo(sdev, 1);
			if (ret != 0)
				return ret;
			savage_bci_write_dword(sdev, BCI_CMD_WAIT | BCI_CMD_WAIT_ALL);
			break;

		case SAVAGE_PKT_SET_REG: {
			uint32_t reg_base = cmd[pos];
			uint32_t num_regs = count - 1u;

			ret = savage_bci_wait_fifo(sdev, 1u + num_regs);
			if (ret != 0)
				return ret;

			savage_bci_write_dword(sdev,
			    savage_bci_set_reg_hdr(reg_base, num_regs));
			for (i = 0; i < num_regs; i++)
				savage_bci_write_dword(sdev, cmd[pos + 1u + i]);
			break;
		}

		case SAVAGE_PKT_DRAW_PRIM: {
			uint32_t prim_type = flags & 0x0fu;
			uint32_t bci_prim = BCI_CMD_DRAW_TRILIST;
			uint32_t num_verts = count / SAVAGE_VERTEX_DWORDS;

			if (prim_type == SAVAGE_PRIM_TRISTRIP)
				bci_prim = BCI_CMD_DRAW_TRISTRIP;
			else if (prim_type == SAVAGE_PRIM_TRIFAN)
				bci_prim = BCI_CMD_DRAW_TRIFAN;

			/*
			 * Emit BCI_CMD_DRAW_PRIM header followed by vertex stream.
			 * Chunk FIFO waits so large draws never overflow 64 KiB BCI.
			 */
			ret = savage_bci_wait_fifo(sdev, 1);
			if (ret != 0)
				return ret;
			savage_bci_write_dword(sdev,
			    savage_bci_draw_prim_hdr(bci_prim, num_verts));

			for (i = 0; i < count; i += SAVAGE_VERTEX_DWORDS) {
				uint32_t j;
				ret = savage_bci_wait_fifo(sdev, SAVAGE_VERTEX_DWORDS);
				if (ret != 0)
					return ret;
				for (j = 0; j < SAVAGE_VERTEX_DWORDS; j++)
					savage_bci_write_dword(sdev, cmd[pos + i + j]);
			}
			break;
		}

		case SAVAGE_PKT_FILL_RECT: {
			const struct savage_pkt_fill_rect *f =
			    (const struct savage_pkt_fill_rect *)&cmd[pos];

			ret = savage_bci_wait_fifo(sdev, 6);
			if (ret != 0)
				return ret;

			/* Program PBD to target buffer + emit solid fill rect */
			savage_bci_write_dword(sdev,
			    BCI_CMD_RECT | BCI_CMD_RECT_XP | BCI_CMD_RECT_YP |
			    BCI_CMD_DEST_PBD | BCI_CMD_SRC_SOLID |
			    ((f->rop & 0xffu) << BCI_CMD_ROP_SHIFT));
			savage_bci_write_dword(sdev, f->color);
			savage_bci_write_dword(sdev, f->x_y);
			savage_bci_write_dword(sdev, f->w_h);
			break;
		}

		case SAVAGE_PKT_BLIT_RECT: {
			const struct savage_pkt_blit_rect *b =
			    (const struct savage_pkt_blit_rect *)&cmd[pos];

			ret = savage_bci_wait_fifo(sdev, 6);
			if (ret != 0)
				return ret;

			savage_bci_write_dword(sdev,
			    BCI_CMD_RECT | BCI_CMD_RECT_XP | BCI_CMD_RECT_YP |
			    BCI_CMD_DEST_PBD | BCI_CMD_SRC_SSTREAM |
			    ((b->rop & 0xffu) << BCI_CMD_ROP_SHIFT));
			savage_bci_write_dword(sdev, b->src_xy);
			savage_bci_write_dword(sdev, b->dst_xy);
			savage_bci_write_dword(sdev, b->w_h);
			break;
		}

		default:
			return EINVAL;
		}

		pos += count;
	}

	return 0;
}

int
savage_cmdbuf_submit_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_cmdbuf_submit *args = data;
	uint32_t *kcmd = NULL;
	struct drm_savage_kms_reloc *krelocs = NULL;
	size_t cmd_bytes, reloc_bytes = 0;
	uint32_t fence_seq;
	int ret;

	if (args->cmd_dwords == 0 || args->cmd_dwords > SAVAGE_MAX_CMDBUF_DWORDS)
		return EINVAL;
	if (args->reloc_count > SAVAGE_MAX_RELOCS)
		return EINVAL;

	cmd_bytes = (size_t)args->cmd_dwords * sizeof(uint32_t);
	kcmd = kmem_alloc(cmd_bytes, KM_SLEEP);
	ret = copyin((const void *)(uintptr_t)args->cmd_ptr, kcmd, cmd_bytes);
	if (ret != 0)
		goto out;

	if (args->reloc_count > 0) {
		reloc_bytes = (size_t)args->reloc_count * sizeof(*krelocs);
		krelocs = kmem_alloc(reloc_bytes, KM_SLEEP);
		ret = copyin((const void *)(uintptr_t)args->relocs_ptr,
		    krelocs, reloc_bytes);
		if (ret != 0)
			goto out;
	}

	ret = savage_cmdbuf_validate(kcmd, args->cmd_dwords,
	    krelocs, args->reloc_count);
	if (ret != 0)
		goto out;

	mutex_enter(&sdev->bci_lock);

	fence_seq = sdev->next_fence_seq++;
	ret = savage_apply_relocs(file, kcmd, args->cmd_dwords,
	    krelocs, args->reloc_count, fence_seq);
	if (ret == 0)
		ret = savage_emit_cmdbuf_bci(sdev, kcmd, args->cmd_dwords);

	if (ret == 0 && (args->flags & SAVAGE_CMDBUF_WAIT_IDLE)) {
		ret = savage_bci_wait_idle(sdev);
		if (ret == 0)
			sdev->completed_fence_seq = fence_seq;
	}

	mutex_exit(&sdev->bci_lock);

	if (ret == 0)
		args->fence_seq = fence_seq;

out:
	if (krelocs != NULL)
		kmem_free(krelocs, reloc_bytes);
	if (kcmd != NULL)
		kmem_free(kcmd, cmd_bytes);
	return ret;
}

int
savage_event_wait_ioctl(struct drm_device *ddev, void *data,
    struct drm_file *file)
{
	struct savage_drm_device *sdev = ddev->dev_private;
	struct drm_savage_kms_event_wait *args = data;
	int ret = 0;

	mutex_enter(&sdev->bci_lock);
	if (args->fence_seq > sdev->completed_fence_seq) {
		ret = savage_bci_wait_idle(sdev);
		if (ret == 0)
			sdev->completed_fence_seq = sdev->next_fence_seq - 1u;
	}
	mutex_exit(&sdev->bci_lock);

	return ret;
}
