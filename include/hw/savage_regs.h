/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage4 / SuperSavage IX/C hardware MMIO register map.
 *
 * Cross-reference against upstream:
 *   - Linux <= 6.2 drivers/gpu/drm/savage/savage_drv.h
 *   - Linux drivers/video/fbdev/savage/savagefb.h
 *   - xf86-video-savage src/savage_regs.h & src/savage_bci.h
 *   - Mesa 7.11.2 src/mesa/drivers/dri/savage/savage_bci.h
 *
 * NOTE FOR THINKPAD T23 HARDWARE BRING-UP:
 * SuperSavage IX/C (5333:8c2e) uses BAR0 for MMIO (512 KiB) and BAR1 for
 * linear VRAM framebuffer (up to 128 MiB aperture, 16 MiB populated RAM).
 * Always verify `pcictl pci1 dump -d 0` on the target T23 during Stage 0.
 */

#ifndef _SAVAGE_REGS_H_
#define _SAVAGE_REGS_H_

/* PCI BAR indices on SuperSavage / Savage4 */
#define SAVAGE_MMIO_BAR                0
#define SAVAGE_FB_BAR                  1
#define SAVAGE_MMIO_SIZE               0x80000  /* 512 KiB */

/* VGA / CRTC MMIO-mapped legacy I/O ports (offset +0x8000 in MMIO space) */
#define SAVAGE_VGA_MMIO_BASE           0x8000
#define SAVAGE_VGA_SEQ_INDEX           0x83c4
#define SAVAGE_VGA_SEQ_DATA            0x83c5
#define SAVAGE_VGA_CRTC_INDEX          0x83d4
#define SAVAGE_VGA_CRTC_DATA           0x83d5
#define SAVAGE_VGA_STATUS1             0x83da

/* Extended CRTC registers (indexed via 0x83d4 / 0x83d5) */
#define SAVAGE_CR_REG_LOCK1            0x38  /* Write 0x48 to unlock S3 regs */
#define SAVAGE_CR_REG_LOCK2            0x39  /* Write 0xa0 to unlock ext regs */
#define SAVAGE_CR_MEM_CFG              0x36  /* Memory size / type config */
#define SAVAGE_CR_EXT_SYS_CTL1         0x50
#define SAVAGE_CR_EXT_SYS_CTL2         0x51
#define SAVAGE_CR_LINEAR_ADDR_CTL      0x58
#define SAVAGE_CR_EXT_MISC_CTL2        0x67  /* Color depth / streams enable */
#define SAVAGE_CR_EXT_MEM_CTL4         0x68
#define SAVAGE_CR_EXT_SYS_CTL3         0x69  /* Start address high bits */

/* BCI (Burst Command Interface) FIFO window inside MMIO BAR */
#define SAVAGE_BCI_FIFO_OFFSET         0x10000
#define SAVAGE_BCI_FIFO_SIZE           0x10000  /* 64 KiB window (16384 dwords) */

/*
 * Status & Command Overflow Buffer (COB) registers (Savage4 / SuperSavage)
 */
#define SAVAGE_STATUS_WORD0            0x48c00
#define SAVAGE_STATUS_WORD1            0x48c04
#define SAVAGE_ALT_STATUS_WORD0        0x48c60
#define SAVAGE_ALT_STATUS_WORD1        0x48c64

/* Status Word 0 bit definitions (SuperSavage / Savage4) */
#define SAVAGE_STATUS_FIFO_MASK        0x0001ffffu  /* Occupied BCI FIFO slots */
#define SAVAGE_STATUS_2D_IDLE          (1u << 21)
#define SAVAGE_STATUS_3D_IDLE          (1u << 22)
#define SAVAGE_STATUS_BCI_IDLE         (1u << 23)
#define SAVAGE_STATUS_ALL_IDLE \
	(SAVAGE_STATUS_2D_IDLE | SAVAGE_STATUS_3D_IDLE | SAVAGE_STATUS_BCI_IDLE)

/* Shadow status registers (avoids PCI bus lockups on SuperSavage!) */
#define SAVAGE_SHADOW_STATUS_ADDR      0x48c08
#define SAVAGE_SHADOW_STATUS_ENABLE    0x00000001u

/* Command Overflow Buffer (COB) registers */
#define SAVAGE_COB_OFFSET              0x48c10
#define SAVAGE_COB_PTR                 0x48c14

/* Hardware event / fence counter register (written via BCI event tag) */
#define SAVAGE_EVENT_STATUS_REG        0x48c0c  /* Verify exact offset on T23 */

/*
 * 2D / Tiled Surface / Bitmap Descriptor registers
 */
#define SAVAGE_TILED_SURFACE_0         0x48c40
#define SAVAGE_TILED_SURFACE_1         0x48c44
#define SAVAGE_TILED_SURFACE_2         0x48c48
#define SAVAGE_TILED_SURFACE_3         0x48c4c
#define SAVAGE_TILED_SURFACE_4         0x48c50
#define SAVAGE_TILED_SURFACE_5         0x48c54

/*
 * Savage4 / SuperSavage 3D Engine Register Block (0x48c18 .. 0x48c3f & 0x8500+)
 *
 * These registers are programmed via BCI_CMD_SET_REGISTER packets in the
 * command stream (validated by savagedrmkms before reaching hardware).
 *
 * Register addresses match Mesa 7.11's savage4/supersavage register numbering
 * (high 16-bit BCI register indices 0x48c18..0x48c5f / 0x0018..0x003f).
 */
#define SAVAGE_REG_DRAWLOCALCTRL       0x48c18  /* Local draw control (S4) */
#define SAVAGE_REG_TEXPALADDR          0x48c1c  /* Texture palette address */
#define SAVAGE_REG_TEXCTRL0            0x48c20  /* TMU0 texture control */
#define SAVAGE_REG_TEXCTRL1            0x48c24  /* TMU1 texture control */
#define SAVAGE_REG_TEXADDR0            0x48c28  /* TMU0 texture base address */
#define SAVAGE_REG_TEXADDR1            0x48c2c  /* TMU1 texture base address */
#define SAVAGE_REG_TEXBLEND0           0x48c30  /* TMU0 texture blend control */
#define SAVAGE_REG_TEXBLEND1           0x48c34  /* TMU1 texture blend control */
#define SAVAGE_REG_TEXXPRCLR           0x48c38  /* Texture transparency color */
#define SAVAGE_REG_TEXDESCR            0x48c3c  /* Texture descriptor (format/S3TC) */
#define SAVAGE_REG_FOGTABLE_BASE       0x48c80  /* 8 dwords: 0x48c80..0x48c9c */
#define SAVAGE_REG_FOGCTRL             0x48ca0  /* Fog color & enable */
#define SAVAGE_REG_STENCILCTRL         0x48ca4  /* Stencil test/op control */
#define SAVAGE_REG_ZBUFCTRL            0x48ca8  /* Z-buffer compare/write/format */
#define SAVAGE_REG_ZBUFADDR            0x48cac  /* Z-buffer base address */
#define SAVAGE_REG_DESTCTRL            0x48cb0  /* Color buffer format/stride */
#define SAVAGE_REG_DESTADDR            0x48cb4  /* Color buffer base address */
#define SAVAGE_REG_DRAWCTRL0           0x48cb8  /* Clip top/left, cull, dither */
#define SAVAGE_REG_DRAWCTRL1           0x48cbc  /* Clip bottom/right, blend, shade */
#define SAVAGE_REG_ZWATERMARKS         0x48cc0  /* Z-buffer FIFO watermarks */
#define SAVAGE_REG_DESTTEXWATERMARKS   0x48cc4  /* Dest/Tex FIFO watermarks */

/* 2D Bitmap Descriptor & Clipping registers */
#define SAVAGE_REG_GBD                 0x0000816c
#define SAVAGE_REG_PBD                 0x00008170
#define SAVAGE_REG_SBD                 0x00008174
#define SAVAGE_REG_BCI_CLIP_TL         0x000081c0
#define SAVAGE_REG_BCI_CLIP_BR         0x000081c4

/* Whitelisted register ranges for kernel command-buffer validator */
#define SAVAGE_VALID_3D_REG_MIN        0x48c18u
#define SAVAGE_VALID_3D_REG_MAX        0x48cc8u
#define SAVAGE_VALID_2D_REG_MIN        0x0816cu
#define SAVAGE_VALID_2D_REG_MAX        0x081e0u

#endif /* _SAVAGE_REGS_H_ */
