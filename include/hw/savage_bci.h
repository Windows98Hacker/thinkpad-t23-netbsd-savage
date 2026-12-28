/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage4 / SuperSavage Burst Command Interface (BCI) packet encoding.
 *
 * Hardware opcodes and bitfields verified directly against upstream:
 *   Mesa 7.11.2 src/mesa/drivers/dri/savage/savage_bci.h
 */

#ifndef _SAVAGE_BCI_H_
#define _SAVAGE_BCI_H_

#include <stdint.h>

/*
 * Raw Hardware BCI Command opcodes (bits 31:27 = 5-bit Command enum)
 * Verified against Mesa 7.11.2 savage_bci.h:
 *   CMD_2D_NOP          = 0x08 -> 0x40000000
 *   CMD_2D_RCT          = 0x09 -> 0x48000000
 *   CMD_DrawPrim        = 0x10 -> 0x80000000
 *   CMD_DrawIdxPrim     = 0x11 -> 0x88000000
 *   CMD_SetRegister     = 0x12 -> 0x90000000 (+ highEn|lowEn = 0x96000000)
 *   CMD_UpdateShadowStat= 0x13 -> 0x98000000
 *   CMD_Wait            = 0x18 -> 0xc0000000
 */
#define BCI_CMD_2D_NOP                 (0x08u << 27)
#define BCI_CMD_RECT                   (0x09u << 27)
#define BCI_CMD_DRAW_PRIM              (0x10u << 27)
#define BCI_CMD_DRAW_IDX_PRIM          (0x11u << 27)
#define BCI_CMD_SET_REGISTER           ((0x12u << 27) | (1u << 26) | (1u << 25))
#define BCI_CMD_UPDATE_SHADOW          (0x13u << 27)
#define BCI_CMD_WAIT                   (0x18u << 27)

/* CMD_2D_RCT flags (Reg_2D in savage_bci.h) */
#define BCI_CMD_RECT_XP                (1u << 24)
#define BCI_CMD_RECT_YP                (1u << 25)
#define BCI_CMD_ROP_SHIFT              16u
#define BCI_CMD_COLOR_SPECIFIED        (1u << 15)
#define BCI_CMD_DEST_PBD               (0x00u << 10)
#define BCI_CMD_SRC_SOLID              (0x00u << 5)
#define BCI_CMD_SRC_SSTREAM            (0x02u << 5)

/* CMD_DrawPrim type bits (bits 26:25) & vertCnt (bits 23:16) */
#define BCI_CMD_DRAW_TRILIST           (0x0u << 25)
#define BCI_CMD_DRAW_TRISTRIP          (0x1u << 25)
#define BCI_CMD_DRAW_TRIFAN            (0x2u << 25)
#define BCI_CMD_DRAW_VERTCNT_SHIFT     16u

/* CMD_Wait flags (Reg_Wait in savage_bci.h: e3d=bit 16, e2d=bit 17) */
#define BCI_CMD_WAIT_3D                (1u << 16)
#define BCI_CMD_WAIT_2D                (1u << 17)
#define BCI_CMD_WAIT_ALL               (BCI_CMD_WAIT_3D | BCI_CMD_WAIT_2D)

/* Verified Savage4 / SuperSavage TexFmt enum (savage_bci.h) */
#define SAVAGE_TEXFMT_S3TC_DXT1        0u  /* TFT_S3TC4Bit */
#define SAVAGE_TEXFMT_ARGB8888         3u  /* TFT_ARGB8888 */
#define SAVAGE_TEXFMT_ARGB1555         4u  /* TFT_ARGB1555 */
#define SAVAGE_TEXFMT_ARGB4444         5u  /* TFT_ARGB4444 */
#define SAVAGE_TEXFMT_RGB565           6u  /* TFT_RGB565 */
#define SAVAGE_TEXFMT_S3TC_DXT3        8u  /* TFT_S3TC4A4Bit */
#define SAVAGE_TEXFMT_S3TC_DXT5        9u  /* TFT_S3TC4CA4Bit */

/* Verified Savage4 / SuperSavage TexBlendCtrl presets (savage_bci.h) */
#define SAVAGE_TBC_MODULATE_TMU0       0x00850011u  /* TBC_Modul */
#define SAVAGE_TBC_MODULATE_ALPHA_TMU0 0x00110011u  /* TBC_ModulAlpha */
#define SAVAGE_TBC_DECAL_TMU0          0x00850410u  /* TBC_Decal */
#define SAVAGE_TBC_NOTEX_TMU0          0x00850405u  /* TBC_NoTexMap */
#define SAVAGE_TBC_MODULATE_TMU1       0x00870013u  /* TBC_Modul1 (Unreal lightmap) */
#define SAVAGE_TBC_MODULATE_ALPHA_TMU1 0x00130013u  /* TBC_ModulAlpha1 */
#define SAVAGE_TBC_NOTEX_TMU1          0x00870407u  /* TBC_NoTexMap1 */

/*
 * Software-defined packet header used inside DRM_IOCTL_SAVAGE_KMS_CMDBUF_SUBMIT
 * so the kernel validator can unambiguously parse every packet in userspace
 * command buffers before emitting raw BCI dwords to hardware.
 *
 *   bits 31:24 = packet opcode (SAVAGE_PKT_*)
 *   bits 23:16 = flags / sub-opcode
 *   bits 15:0  = payload dword count (excluding header)
 */
#define SAVAGE_PKT_OP_SHIFT            24u
#define SAVAGE_PKT_FLAGS_SHIFT         16u
#define SAVAGE_PKT_COUNT_MASK          0x0000ffffu

#define SAVAGE_PKT_NOP                 0x00u
#define SAVAGE_PKT_SET_REG             0x01u  /* payload[0]=BCI reg idx, [1..N]=vals */
#define SAVAGE_PKT_DRAW_PRIM           0x02u  /* payload[0..N-1]=savage_hw_vertex[] */
#define SAVAGE_PKT_FILL_RECT           0x03u  /* 2D hardware solid fill (clear) */
#define SAVAGE_PKT_BLIT_RECT           0x04u  /* 2D hardware copy blit */
#define SAVAGE_PKT_WAIT_IDLE           0x05u  /* Emit BCI CMD_Wait 2D+3D */

#define SAVAGE_PKT_HDR(op, flags, count) \
	((((uint32_t)(op) & 0xffu) << SAVAGE_PKT_OP_SHIFT) | \
	 (((uint32_t)(flags) & 0xffu) << SAVAGE_PKT_FLAGS_SHIFT) | \
	 ((uint32_t)(count) & SAVAGE_PKT_COUNT_MASK))

#define SAVAGE_PKT_GET_OP(hdr)         (((uint32_t)(hdr) >> SAVAGE_PKT_OP_SHIFT) & 0xffu)
#define SAVAGE_PKT_GET_FLAGS(hdr)      (((uint32_t)(hdr) >> SAVAGE_PKT_FLAGS_SHIFT) & 0xffu)
#define SAVAGE_PKT_GET_COUNT(hdr)      ((uint32_t)(hdr) & SAVAGE_PKT_COUNT_MASK)

/*
 * Savage4 / SuperSavage hardware vertex format (10 dwords = 40 bytes per vertex)
 * All skip flags = 0 (X, Y, Z, W, Cd, Cs, U0, V0, U1, V1 present).
 */
struct savage_hw_vertex {
	float    x;
	float    y;
	float    z;
	float    rhw;
	uint32_t color;
	uint32_t specular;
	float    u0;
	float    v0;
	float    u1;
	float    v1;
};

#define SAVAGE_VERTEX_DWORDS           10u

/* Primitive types in SAVAGE_PKT_DRAW_PRIM flags */
#define SAVAGE_PRIM_TRILIST            0u
#define SAVAGE_PRIM_TRISTRIP           1u
#define SAVAGE_PRIM_TRIFAN             2u

#define SAVAGE_MAX_CMDBUF_DWORDS       16384u
#define SAVAGE_MAX_RELOCS              1024u

/*
 * Exact Savage4/SuperSavage Reg_SetRegister header builder (savage_bci.h):
 *   bits 31:27 = 0x12 (CMD_SetRegister)
 *   bit  26    = 1 (highEn)
 *   bit  25    = 1 (lowEn)
 *   bits 23:16 = regCnt (1..255)
 *   bits  7:0  = startRegIdx (8-bit CtrlRegIdx, e.g. 0x1e..0x39)
 */
static inline uint32_t
savage_bci_set_reg_hdr(uint32_t start_reg_idx, uint32_t reg_count)
{
	return BCI_CMD_SET_REGISTER |
	       ((reg_count & 0xffu) << 16) |
	       (start_reg_idx & 0xffu);
}

/* Exact Reg_DrawPrimitive header builder (all 10 vertex components active) */
static inline uint32_t
savage_bci_draw_prim_hdr(uint32_t bci_prim_type, uint32_t vert_count)
{
	return BCI_CMD_DRAW_PRIM |
	       bci_prim_type |
	       ((vert_count & 0xffu) << BCI_CMD_DRAW_VERTCNT_SHIFT);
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
