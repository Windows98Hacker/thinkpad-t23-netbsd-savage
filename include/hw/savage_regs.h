/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage4 / SuperSavage IX/C hardware register map.
 *
 * Verified directly against upstream:
 *   - Mesa 7.11.2 src/mesa/drivers/dri/savage/savage_3d_reg.h & savage_bci.h
 *   - xf86-video-savage src/savage_regs.h & src/savage_driver.c
 *
 * SuperSavage IX/C (PCI 5333:8c2e, ThinkPad T23):
 *   BAR0 = MMIO registers + BCI FIFO (512 KiB, base offset 0x0)
 *   BAR1 = Linear VRAM framebuffer aperture (16 MiB populated SDRAM)
 */

#ifndef _SAVAGE_REGS_H_
#define _SAVAGE_REGS_H_

/* PCI BAR indices on SuperSavage / Savage4 (per xf86-video-savage SavageMapMem) */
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
#define SAVAGE_CR_REG_LOCK1            0x38  /* Write 0x48 to unlock CR20..CR3F */
#define SAVAGE_CR_REG_LOCK2            0x39  /* Write 0xa0 to unlock CR40..CRFF */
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
 * Status, ShadowStatus, and Command Overflow Buffer (COB) MMIO registers
 * Verified against xf86-video-savage/src/savage_regs.h
 */
#define SAVAGE_STATUS_WORD0            0x48c00
#define SAVAGE_STATUS_WORD1            0x48c04
#define SAVAGE_SHADOW_STATUS_ADDR      0x48c0c  /* S3_SHADOW_STATUS */
#define SAVAGE_BUFFER_THRESHOLD        0x48c10  /* S3_BUFFER_THRESHOLD */
#define SAVAGE_COB_OFFSET              0x48c14  /* S3_OVERFLOW_BUFFER */
#define SAVAGE_COB_PTR                 0x48c18  /* S3_OVERFLOW_BUFFER_PTR */
#define SAVAGE_ALT_STATUS_WORD0        0x48c60
#define SAVAGE_ALT_STATUS_WORD1        0x48c64

/* Control bits in S3_SHADOW_STATUS (0x48c0c) and S3_OVERFLOW_BUFFER_PTR (0x48c18) */
#define SAVAGE_SHADOW_STATUS_ENABLE    0x00000001u  /* MM48C0C bit 0 */
#define SAVAGE_COB_STATUS_UPDATE_EN    0x00000002u  /* MM48C18 bit 1 */
#define SAVAGE_COB_ENABLE              0x00000004u  /* MM48C18 bit 2 */
#define SAVAGE_BCI_ENABLE              0x00000008u  /* MM48C18 bit 3 */

/* Status Word 0 bit definitions (SuperSavage / Savage4) */
#define SAVAGE_STATUS_FIFO_MASK        0x0001ffffu  /* Occupied BCI FIFO slots */
#define SAVAGE_STATUS_2D_IDLE          (1u << 21)
#define SAVAGE_STATUS_3D_IDLE          (1u << 22)
#define SAVAGE_STATUS_BCI_IDLE         (1u << 23)
#define SAVAGE_STATUS_ALL_IDLE \
	(SAVAGE_STATUS_2D_IDLE | SAVAGE_STATUS_3D_IDLE | SAVAGE_STATUS_BCI_IDLE)

/* Tiled Surface MMIO registers */
#define SAVAGE_TILED_SURFACE_0         0x48c40
#define SAVAGE_TILED_SURFACE_1         0x48c44
#define SAVAGE_TILED_SURFACE_2         0x48c48
#define SAVAGE_TILED_SURFACE_3         0x48c4c
#define SAVAGE_TILED_SURFACE_4         0x48c50

/* 2D Bitmap Descriptor MMIO registers (xf86-video-savage) */
#define SAVAGE_MMIO_GLB_BD_LOW         0x8168
#define SAVAGE_MMIO_GLB_BD_HIGH        0x816c
#define SAVAGE_MMIO_PRI_BD_LOW         0x8170
#define SAVAGE_MMIO_PRI_BD_HIGH        0x8174
#define SAVAGE_MMIO_SEC_BD_LOW         0x8178
#define SAVAGE_MMIO_SEC_BD_HIGH        0x817c

/*
 * Savage4 / SuperSavage 3D BCI Register Indices (0x1e .. 0x39)
 * Verified against Mesa 7.11.2 savage_3d_reg.h & savage_bci.h (CtrlRegIdx).
 * These 8-bit indices are programmed via BCI CMD_SetRegister (0x96......).
 */
#define SAVAGE_REG_ZPIXELOFFSET        0x1du
#define SAVAGE_REG_DRAWLOCALCTRL       0x1eu  /* SAVAGE_DRAWLOCALCTRL_S4 */
#define SAVAGE_REG_TEXPALADDR          0x1fu  /* SAVAGE_TEXPALADDR_S4 */
#define SAVAGE_REG_TEXCTRL0            0x20u  /* SAVAGE_TEXCTRL0_S4 */
#define SAVAGE_REG_TEXCTRL1            0x21u  /* SAVAGE_TEXCTRL1_S4 */
#define SAVAGE_REG_TEXADDR0            0x22u  /* SAVAGE_TEXADDR0_S4 */
#define SAVAGE_REG_TEXADDR1            0x23u  /* SAVAGE_TEXADDR1_S4 */
#define SAVAGE_REG_TEXBLEND0           0x24u  /* SAVAGE_TEXBLEND0_S4 */
#define SAVAGE_REG_TEXBLEND1           0x25u  /* SAVAGE_TEXBLEND1_S4 */
#define SAVAGE_REG_TEXXPRCLR           0x26u  /* SAVAGE_TEXXPRCLR_S4 */
#define SAVAGE_REG_TEXDESCR            0x27u  /* SAVAGE_TEXDESCR_S4 */
#define SAVAGE_REG_FOGTABLE_BASE       0x28u  /* 8 dwords: 0x28..0x2f */
#define SAVAGE_REG_FOGCTRL             0x30u  /* SAVAGE_FOGCTRL_S4 */
#define SAVAGE_REG_STENCILCTRL         0x31u  /* SAVAGE_STENCILCTRL_S4 */
#define SAVAGE_REG_ZBUFCTRL            0x32u  /* SAVAGE_ZBUFCTRL_S4 */
#define SAVAGE_REG_ZBUFADDR            0x33u  /* SAVAGE_ZBUFOFF_S4 */
#define SAVAGE_REG_DESTCTRL            0x34u  /* SAVAGE_DESTCTRL_S4 */
#define SAVAGE_REG_DRAWCTRL0           0x35u  /* SAVAGE_DRAWCTRLGLOBAL0_S4 */
#define SAVAGE_REG_DRAWCTRL1           0x36u  /* SAVAGE_DRAWCTRLGLOBAL1_S4 */
#define SAVAGE_REG_ZWATERMARKS         0x37u  /* SAVAGE_ZWATERMARK_S4 */
#define SAVAGE_REG_DESTTEXWATERMARKS   0x38u  /* SAVAGE_DESTTEXRWWATERMARK_S4 */
#define SAVAGE_REG_TEXBLENDCOLOR       0x39u  /* SAVAGE_TEXBLENDCOLOR_S4 */

/* 2D BCI register indices (safe subset for clears/blits) */
#define SAVAGE_REG_2D_CLIP_TL          0xdbu  /* CRI_TopLeftSciss */
#define SAVAGE_REG_2D_CLIP_BR          0xdcu  /* CRI_BotRightSciss */
#define SAVAGE_REG_GBD1                0xe0u  /* CRI_GlobalBmpDesc1 */
#define SAVAGE_REG_GBD2                0xe1u  /* CRI_GlobalBmpDesc2 */
#define SAVAGE_REG_PBD1                0xe2u  /* CRI_BurstPriBmpDesc1 */
#define SAVAGE_REG_PBD2                0xe3u  /* CRI_BurstPriBmpDesc2 */
#define SAVAGE_REG_SBD1                0xe4u  /* CRI_BurstSecBmpDesc1 */
#define SAVAGE_REG_SBD2                0xe5u  /* CRI_BurstSecBmpDesc2 */

/* Whitelisted BCI register index ranges for kernel command-buffer validator */
#define SAVAGE_VALID_3D_REG_MIN        0x1du
#define SAVAGE_VALID_3D_REG_MAX        0x39u
#define SAVAGE_VALID_2D_REG_MIN        0xdbu
#define SAVAGE_VALID_2D_REG_MAX        0xe5u

/* Privileged BCI registers explicitly rejected by validator */
#define SAVAGE_PRIV_REG_BCI_POWER      0x5fu  /* CRI_BCI_Power */
#define SAVAGE_PRIV_REG_PSCTRL         0xa0u  /* CRI_PSCtrl */

#endif /* _SAVAGE_REGS_H_ */
