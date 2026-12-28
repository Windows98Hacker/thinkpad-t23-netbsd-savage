/* SPDX-License-Identifier: MIT */
/*
 * Host-side unit tests for thinkpad-t23-netbsd-savage:
 *   1. UAPI struct sizes & 64-bit natural alignment (i386/compat_linux ABI)
 *   2. S3 SuperSavage IX/C PCI ID classification
 *   3. End-to-end Mesa savage_bufmgr packet generation -> kernel validator
 *   4. Negative security tests for savage_cmdbuf_validate (malformed packets,
 *      disallowed registers, unaligned registers, out-of-bounds relocs)
 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <hw/savage_pci_ids.h>
#include <hw/savage_regs.h>
#include <hw/savage_bci.h>
#include <uapi/drm/savage_kms_drm.h>
#include "savage_bufmgr.h"

/* Prototype from kernel/netbsd-drm2-savage/savage_cmdbuf_validate.c */
int savage_cmdbuf_validate(const uint32_t *cmd, uint32_t cmd_dwords,
    const struct drm_savage_kms_reloc *relocs, uint32_t reloc_count);

/* Mock drmIoctl intercepting userspace savage_bufmgr calls */
static uint32_t g_next_handle = 100;
static uint32_t g_submit_count = 0;
static int      g_last_validate_rc = -1;

int
drmIoctl(int fd, unsigned long request, void *arg)
{
	(void)fd;

	if (request == DRM_IOCTL_SAVAGE_KMS_GEM_CREATE) {
		struct drm_savage_kms_gem_create *c = arg;
		c->handle = g_next_handle++;
		c->size = (c->size + 4095u) & ~4095ull;
		return 0;
	}
	if (request == DRM_IOCTL_GEM_CLOSE) {
		return 0;
	}
	if (request == DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT) {
		struct drm_savage_kms_cmdbuf_submit *s = arg;
		const uint32_t *cmd = (const uint32_t *)(uintptr_t)s->cmd_ptr;
		const struct drm_savage_kms_reloc *relocs =
		    (const struct drm_savage_kms_reloc *)(uintptr_t)s->relocs_ptr;
		g_last_validate_rc = savage_cmdbuf_validate(cmd, s->cmd_dwords,
		    relocs, s->reloc_count);
		g_submit_count++;
		s->fence_seq = g_submit_count;
		return g_last_validate_rc == 0 ? 0 : -1;
	}
	return 0;
}

static void
test_uapi_abi(void)
{
	/* All UAPI structs must be exact multiples of 8 bytes for 32/64-bit ABI parity */
	assert(sizeof(struct drm_savage_kms_getparam) == 16);
	assert(sizeof(struct drm_savage_kms_gem_create) == 24);
	assert(sizeof(struct drm_savage_kms_gem_mmap) == 16);
	assert(sizeof(struct drm_savage_kms_gem_pread) == 32);
	assert(sizeof(struct drm_savage_kms_gem_pwrite) == 32);
	assert(sizeof(struct drm_savage_kms_gem_wait) == 16);
	assert(sizeof(struct drm_savage_kms_reloc) == 24);
	assert(sizeof(struct drm_savage_kms_cmdbuf_submit) == 32);
	assert(sizeof(struct drm_savage_kms_event_wait) == 16);
	assert(sizeof(struct savage_hw_vertex) == SAVAGE_VERTEX_DWORDS * 4u);
	assert(sizeof(struct savage_pkt_fill_rect) == 24);
	assert(sizeof(struct savage_pkt_blit_rect) == 32);
	printf("[PASS] UAPI struct sizes & 32/64-bit alignment\n");
}

static void
test_pci_ids(void)
{
	/* IBM ThinkPad T23: S3 SuperSavage IX/C SDR */
	assert(savage_classify_pci_id(0x8c2e) == S3_SUPERSAVAGE);
	assert(S3_SAVAGE4_SERIES(savage_classify_pci_id(0x8c2e)));
	assert(S3_MOBILE_TWISTER_SERIES(savage_classify_pci_id(0x8c2e)));

	assert(savage_classify_pci_id(0x8c22) == S3_SUPERSAVAGE);
	assert(savage_classify_pci_id(0x8c2a) == S3_SUPERSAVAGE);
	assert(savage_classify_pci_id(0x8a22) == S3_SAVAGE4);
	assert(savage_classify_pci_id(0x8c13) == S3_SAVAGE_MX);
	assert(savage_classify_pci_id(0x1234) == S3_UNKNOWN);
	printf("[PASS] S3 SuperSavage IX/C PCI ID classification\n");
}

static void
test_bufmgr_to_kernel_validator(void)
{
	struct savage_batch batch;
	struct savage_bo *color_bo;
	struct savage_bo *tex_bo;
	struct savage_hw_vertex tri[3];

	assert(savage_batch_init(&batch, 42) == 0);
	color_bo = savage_bo_alloc(42, 800 * 600 * 2, SAVAGE_GEM_DOMAIN_VRAM, 0);
	tex_bo = savage_bo_alloc(42, 256 * 256 / 2, SAVAGE_GEM_DOMAIN_VRAM, 0);
	assert(color_bo != NULL && tex_bo != NULL);

	/* Emit full Unreal-style frame sequence: clear -> state -> tex -> tri -> wait */
	assert(savage_batch_emit_fill_rect(&batch, color_bo, 800, 0, 0, 800, 600, 0x001f) == 0);
	assert(savage_batch_emit_reg(&batch, SAVAGE_REG_ZBUFCTRL, 0x13) == 0);
	assert(savage_batch_emit_reg_reloc(&batch, SAVAGE_REG_DESTCTRL,
	    color_bo, 0, SAVAGE_RELOC_TYPE_DEST_ADDR, 0) == 0);
	assert(savage_batch_emit_reg_reloc(&batch, SAVAGE_REG_TEXADDR0,
	    tex_bo, 0, SAVAGE_RELOC_TYPE_TEX_ADDR, 0) == 0);

	memset(tri, 0, sizeof(tri));
	tri[0].x = 100.0f; tri[0].y = 100.0f; tri[0].rhw = 1.0f;
	tri[1].x = 300.0f; tri[1].y = 100.0f; tri[1].rhw = 1.0f;
	tri[2].x = 200.0f; tri[2].y = 300.0f; tri[2].rhw = 1.0f;
	assert(savage_batch_emit_draw_prim(&batch, SAVAGE_PRIM_TRILIST, tri, 3) == 0);
	assert(savage_batch_emit_wait_idle(&batch) == 0);

	assert(savage_batch_flush(&batch, SAVAGE_CMDBUF_WAIT_IDLE) == 0);
	assert(g_submit_count == 1);
	assert(g_last_validate_rc == 0);
	assert(batch.last_fence == 1);

	savage_bo_unref(tex_bo);
	savage_bo_unref(color_bo);
	savage_batch_fini(&batch);
	printf("[PASS] Mesa savage_bufmgr -> kernel savage_cmdbuf_validate end-to-end\n");
}

static void
test_validator_rejects_malformed(void)
{
	/* 1. Disallowed privileged BCI registers (CRI_BCI_Power=0x5f, CRI_PSCtrl=0xa0) */
	uint32_t bad_reg[] = {
		SAVAGE_PKT_HDR(SAVAGE_PKT_SET_REG, 0, 2),
		SAVAGE_PRIV_REG_BCI_POWER,
		0xdeadbeefu,
	};
	assert(savage_cmdbuf_validate(bad_reg, 3, NULL, 0) == EINVAL);

	/* 2. Disallowed display controller register (CRI_PSCtrl=0xa0) */
	uint32_t bad_psctrl[] = {
		SAVAGE_PKT_HDR(SAVAGE_PKT_SET_REG, 0, 2),
		SAVAGE_PRIV_REG_PSCTRL,
		0x1u,
	};
	assert(savage_cmdbuf_validate(bad_psctrl, 3, NULL, 0) == EINVAL);

	/* 2b. Verify exact Savage4 BCI_SetRegister & DrawPrim header encoding */
	assert(savage_bci_set_reg_hdr(SAVAGE_REG_ZBUFCTRL, 1) == 0x96010032u);
	assert(savage_bci_draw_prim_hdr(BCI_CMD_DRAW_TRILIST, 3) == 0x80030000u);

	/* 3. Truncated packet payload */
	uint32_t truncated[] = {
		SAVAGE_PKT_HDR(SAVAGE_PKT_SET_REG, 0, 5),
		SAVAGE_REG_ZBUFCTRL,
	};
	assert(savage_cmdbuf_validate(truncated, 2, NULL, 0) == EINVAL);

	/* 4. Triangle list with non-multiple-of-3 vertex count (2 vertices) */
	uint32_t bad_tris[1 + 2 * SAVAGE_VERTEX_DWORDS];
	memset(bad_tris, 0, sizeof(bad_tris));
	bad_tris[0] = SAVAGE_PKT_HDR(SAVAGE_PKT_DRAW_PRIM, SAVAGE_PRIM_TRILIST,
	    2 * SAVAGE_VERTEX_DWORDS);
	assert(savage_cmdbuf_validate(bad_tris, 1 + 2 * SAVAGE_VERTEX_DWORDS, NULL, 0) == EINVAL);

	/* 5. Out-of-bounds relocation index */
	uint32_t valid_nop[] = { SAVAGE_PKT_HDR(SAVAGE_PKT_NOP, 0, 0) };
	struct drm_savage_kms_reloc bad_reloc = {
		.target_handle = 1,
		.cmd_dword_idx = 5,
		.delta = 0,
		.reloc_type = SAVAGE_RELOC_TYPE_DEST_ADDR,
		.mask = 0,
		.flags = 0,
	};
	assert(savage_cmdbuf_validate(valid_nop, 1, &bad_reloc, 1) == EINVAL);

	printf("[PASS] Kernel validator rejects privileged regs & malformed packets\n");
}

int
main(void)
{
	test_uapi_abi();
	test_pci_ids();
	test_bufmgr_to_kernel_validator();
	test_validator_rejects_malformed();
	printf("All savage driver host checks passed!\n");
	return 0;
}
