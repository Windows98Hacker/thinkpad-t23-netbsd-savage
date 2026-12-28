/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage4 / SuperSavage Burst Command Interface (BCI) packet encoding.
 *
 * Used by both:
 *   - Mesa Amber 21.3 savage driver (building validated command batches)
 *   - NetBSD savagedrmkms kernel validator & BCI emitter
 */

#ifndef _SAVAGE_BCI_H_
#define _SAVAGE_BCI_H_

#include <stdint.h>

/*
 * BCI Command Type opcodes (bits 31:29 of command header dword)
 */
#define BCI_CMD_TYPE_MASK              0xe0000000u
#define BCI_CMD_NOP                    0x40000000u
#define BCI_CMD_SET_REGISTER           0x96000000u
#define BCI_CMD_RECT                   0x48000000u
#define BCI_CMD_RECT_XP                0x01000000u  /* Left-to-right */
#define BCI_CMD_RECT_YP                0x02000000u  /* Top-to-bottom */
#define BCI_CMD_SRC_SOLID              0x00000000u
#define BCI_CMD_SRC_SSTREAM            0x00040000u
#define BCI_CMD_DEST_PBD               0x00000000u
#define BCI_CMD_DEST_SBD               0x00000400u
#define BCI_CMD_CLIP_NEW               0x00006000u
#define BCI_CMD_ROP_SHIFT              16u

/* 3D Primitive draw opcodes (Savage4 / SuperSavage BCI) */
#define BCI_CMD_DRAW_PRIM              0xc0000000u
#define BCI_CMD_DRAW_TRILIST           0x00000000u
#define BCI_CMD_DRAW_TRISTRIP          0x02000000u
#define BCI_CMD_DRAW_TRIFAN            0x04000000u
#define BCI_CMD_DRAW_SKIPFLAGS_SHIFT   8u

/* Wait / Sync flags in BCI_CMD_NOP */
#define BCI_CMD_WAIT_2D                (1u << 16)
#define BCI_CMD_WAIT_3D                (1u << 17)
#define BCI_CMD_WAIT_ALL               (BCI_CMD_WAIT_2D | BCI_CMD_WAIT_3D)

/*
 * Software-defined packet header used inside DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT
 * so the kernel validator can unambiguously parse every packet in userspace
 * command buffers before emitting raw BCI dwords to hardware.
 *
 * Each submitted packet starts with a 32-bit header:
 *   bits 31:24 = packet opcode (SAVAGE_PKT_*)
 *   bits 23:16 = flags / sub-opcode
 *   bits 15:0  = payload dword count (excluding header)
 */
#define SAVAGE_PKT_OP_SHIFT            24u
#define SAVAGE_PKT_FLAGS_SHIFT         16u
#define SAVAGE_PKT_COUNT_MASK          0x0000ffffu

#define SAVAGE_PKT_NOP                 0x00u  /* No-op / optional wait flags */
#define SAVAGE_PKT_SET_REG             0x01u  /* payload[0]=reg_addr, payload[1..N]=vals */
#define SAVAGE_PKT_DRAW_PRIM           0x02u  /* payload[0]=prim_type|vtx_fmt, [1..N]=verts */
#define SAVAGE_PKT_FILL_RECT           0x03u  /* 2D hardware solid fill (clear) */
#define SAVAGE_PKT_BLIT_RECT           0x04u  /* 2D hardware copy blit (SwapBuffers) */
#define SAVAGE_PKT_WAIT_IDLE           0x05u  /* Wait for 2D/3D engine idle */

#define SAVAGE_PKT_HDR(op, flags, count) \
	((((uint32_t)(op) & 0xffu) << SAVAGE_PKT_OP_SHIFT) | \
	 (((uint32_t)(flags) & 0xffu) << SAVAGE_PKT_FLAGS_SHIFT) | \
	 ((uint32_t)(count) & SAVAGE_PKT_COUNT_MASK))

#define SAVAGE_PKT_GET_OP(hdr)         (((uint32_t)(hdr) >> SAVAGE_PKT_OP_SHIFT) & 0xffu)
#define SAVAGE_PKT_GET_FLAGS(hdr)      (((uint32_t)(hdr) >> SAVAGE_PKT_FLAGS_SHIFT) & 0xffu)
#define SAVAGE_PKT_GET_COUNT(hdr)      ((uint32_t)(hdr) & SAVAGE_PKT_COUNT_MASK)

/*
 * Savage4 / SuperSavage hardware vertex format (10 dwords = 40 bytes per vertex)
 * Matches full 2-TMU lit textured vertex used by Unreal Engine 1 OpenGLDrv
 * (base texture + lightmap multitexture + fog in specular alpha).
 */
struct savage_hw_vertex {
	float    x;         /* Screen-space X */
	float    y;         /* Screen-space Y */
	float    z;         /* Screen-space Z [0..1] */
	float    rhw;       /* Reciprocal homogeneous W (1/W) */
	uint32_t color;     /* ARGB8888 diffuse */
	uint32_t specular;  /* Specular RGB + Fog factor in alpha */
	float    u0;        /* TMU0 S coordinate */
	float    v0;        /* TMU0 T coordinate */
	float    u1;        /* TMU1 S coordinate (Unreal lightmap) */
	float    v1;        /* TMU1 T coordinate (Unreal lightmap) */
};

#define SAVAGE_VERTEX_DWORDS           10u

/* Primitive types in SAVAGE_PKT_DRAW_PRIM flags */
#define SAVAGE_PRIM_TRILIST            0u
#define SAVAGE_PRIM_TRISTRIP           1u
#define SAVAGE_PRIM_TRIFAN             2u

/* Maximum command buffer size per submit ioctl (64 KiB = 16384 dwords) */
#define SAVAGE_MAX_CMDBUF_DWORDS       16384u
#define SAVAGE_MAX_RELOCS              1024u

/* BCI_SET_REGISTER raw hardware header builder */
static inline uint32_t
savage_bci_set_reg_hdr(uint32_t reg_addr, uint32_t count)
{
	/*
	 * Savage4 BCI_CMD_SET_REGISTER encodes:
	 *   bits 31:24 = 0x96
	 *   bits 23:16 = count (1..255)
	 *   bits 15:0  = register offset relative to 0x48c00 (in dwords or byte idx)
	 * Note: Exact register index encoding for SuperSavage is verified during
	 * Stage 3 bring-up against Mesa 7.11 savage_bci.h.
	 */
	return BCI_CMD_SET_REGISTER |
	       ((count & 0xffu) << 16) |
	       ((reg_addr >> 2) & 0xffffu);
}

/* Fill rect payload layout for SAVAGE_PKT_FILL_RECT (6 dwords) */
struct savage_pkt_fill_rect {
	uint32_t dst_addr;   /* Relocated via SAVAGE_RELOC_TYPE_DEST_ADDR */
	uint32_t dst_stride; /* Stride in pixels + bpp flags */
	uint32_t x_y;        /* (y << 16) | (x & 0xffff) */
	uint32_t w_h;        /* (h << 16) | (w & 0xffff) */
	uint32_t color;      /* Fill color (RGB565 or XRGB8888) */
	uint32_t rop;        /* Raster op (0xF0 = PATCOPY solid fill) */
};

/* Blit rect payload layout for SAVAGE_PKT_BLIT_RECT (8 dwords) */
struct savage_pkt_blit_rect {
	uint32_t src_addr;   /* Relocated via SAVAGE_RELOC_TYPE_VRAM_OFFSET */
	uint32_t src_stride; /* Stride in pixels + bpp flags */
	uint32_t dst_addr;   /* Relocated via SAVAGE_RELOC_TYPE_VRAM_OFFSET */
	uint32_t dst_stride; /* Stride in pixels + bpp flags */
	uint32_t src_xy;     /* (sy << 16) | (sx & 0xffff) */
	uint32_t dst_xy;     /* (dy << 16) | (dx & 0xffff) */
	uint32_t w_h;        /* (h << 16) | (w & 0xffff) */
	uint32_t rop;        /* Raster op (0xCC = SRCCOPY) */
};

#endif /* _SAVAGE_BCI_H_ */
