/* SPDX-License-Identifier: MIT */
/*
 * Pure-C command buffer validator for S3 SuperSavage / Savage4 DRM/KMS.
 *
 * Validates 8-bit BCI CtrlRegIdx register ranges (0x1d..0x39 3D engine and
 * 0xdb..0xe5 2D clip/BD registers) matching Mesa 7.11.2 savage_bci.h.
 */

#if defined(_KERNEL)
#include <sys/types.h>
#include <sys/errno.h>
#else
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <errno.h>
#endif

#include <hw/savage_regs.h>
#include <hw/savage_bci.h>
#include <uapi/drm/savage_kms_drm.h>

static bool
savage_reg_allowed(uint32_t reg_idx)
{
	if (reg_idx >= SAVAGE_VALID_3D_REG_MIN &&
	    reg_idx <= SAVAGE_VALID_3D_REG_MAX)
		return true;

	if (reg_idx >= SAVAGE_VALID_2D_REG_MIN &&
	    reg_idx <= SAVAGE_VALID_2D_REG_MAX)
		return true;

	return false;
}

static bool
savage_reloc_type_valid(uint32_t reloc_type)
{
	switch (reloc_type) {
	case SAVAGE_RELOC_TYPE_VRAM_OFFSET:
	case SAVAGE_RELOC_TYPE_BD_ADDR:
	case SAVAGE_RELOC_TYPE_TEX_ADDR:
	case SAVAGE_RELOC_TYPE_ZBUF_ADDR:
	case SAVAGE_RELOC_TYPE_DEST_ADDR:
		return true;
	default:
		return false;
	}
}

int
savage_cmdbuf_validate(const uint32_t *cmd, uint32_t cmd_dwords,
    const struct drm_savage_kms_reloc *relocs, uint32_t reloc_count)
{
	uint32_t pos = 0;
	uint32_t i;

	if (cmd == NULL || cmd_dwords == 0 || cmd_dwords > SAVAGE_MAX_CMDBUF_DWORDS)
		return EINVAL;

	if (reloc_count > SAVAGE_MAX_RELOCS)
		return EINVAL;
	if (reloc_count > 0 && relocs == NULL)
		return EINVAL;

	while (pos < cmd_dwords) {
		uint32_t hdr = cmd[pos++];
		uint32_t op = SAVAGE_PKT_GET_OP(hdr);
		uint32_t flags = SAVAGE_PKT_GET_FLAGS(hdr);
		uint32_t count = SAVAGE_PKT_GET_COUNT(hdr);

		if (count > cmd_dwords - pos)
			return EINVAL;

		switch (op) {
		case SAVAGE_PKT_NOP:
		case SAVAGE_PKT_WAIT_IDLE:
			if (count != 0)
				return EINVAL;
			break;

		case SAVAGE_PKT_SET_REG: {
			uint32_t reg_base;
			uint32_t num_regs;

			if (count < 2 || count > 33)
				return EINVAL;

			reg_base = cmd[pos];
			num_regs = count - 1u;

			for (i = 0; i < num_regs; i++) {
				if (!savage_reg_allowed(reg_base + i))
					return EINVAL;
			}
			break;
		}

		case SAVAGE_PKT_DRAW_PRIM: {
			uint32_t prim_type = flags & 0x0fu;
			uint32_t num_verts;

			if (prim_type > SAVAGE_PRIM_TRIFAN)
				return EINVAL;

			if (count == 0 || (count % SAVAGE_VERTEX_DWORDS) != 0)
				return EINVAL;

			num_verts = count / SAVAGE_VERTEX_DWORDS;
			if (num_verts < 3 || num_verts > 255)
				return EINVAL;
			if (prim_type == SAVAGE_PRIM_TRILIST && (num_verts % 3u) != 0)
				return EINVAL;
			break;
		}

		case SAVAGE_PKT_FILL_RECT:
			if (count != (sizeof(struct savage_pkt_fill_rect) / 4u))
				return EINVAL;
			break;

		case SAVAGE_PKT_BLIT_RECT:
			if (count != (sizeof(struct savage_pkt_blit_rect) / 4u))
				return EINVAL;
			break;

		default:
			return EINVAL;
		}

		pos += count;
	}

	for (i = 0; i < reloc_count; i++) {
		if (relocs[i].target_handle == 0)
			return EINVAL;
		if (relocs[i].cmd_dword_idx >= cmd_dwords)
			return EINVAL;
		if (!savage_reloc_type_valid(relocs[i].reloc_type))
			return EINVAL;
		if (relocs[i].flags != 0)
			return EINVAL;
	}

	return 0;
}
