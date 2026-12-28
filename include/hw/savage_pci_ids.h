/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage / SuperSavage PCI IDs and chip family classification.
 *
 * Primary target hardware:
 *   IBM ThinkPad T23 -> S3 SuperSavage IX/C SDR (PCI 5333:8c2e, 16 MiB VRAM)
 */

#ifndef _SAVAGE_PCI_IDS_H_
#define _SAVAGE_PCI_IDS_H_

#define PCI_VENDOR_ID_S3              0x5333

/* S3 Savage4 family (2 TMUs, S3TC, Savage4 3D engine) */
#define PCI_DEVICE_ID_S3_SAVAGE4      0x8a22
#define PCI_DEVICE_ID_S3_SAVAGE4_PRO  0x8a23

/* S3 Savage/MX and Savage/IX (ThinkPad T20/T21/T22) */
#define PCI_DEVICE_ID_S3_SAVAGE_MX_MV 0x8c10
#define PCI_DEVICE_ID_S3_SAVAGE_MX    0x8c11
#define PCI_DEVICE_ID_S3_SAVAGE_IX_MV 0x8c12
#define PCI_DEVICE_ID_S3_SAVAGE_IX    0x8c13

/* S3 SuperSavage family (ThinkPad T23 = 0x8c2e) */
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_MX128  0x8c22
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_MX64   0x8c24
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_MX64C  0x8c26
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IX128S 0x8c2a
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IX128D 0x8c2b
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IX64S  0x8c2c
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IX64D  0x8c2d
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IXCS   0x8c2e /* IBM ThinkPad T23 */
#define PCI_DEVICE_ID_S3_SUPERSAVAGE_IXCD   0x8c2f

/* S3 ProSavage / Twister */
#define PCI_DEVICE_ID_S3_PROSAVAGE_PM 0x8a25
#define PCI_DEVICE_ID_S3_PROSAVAGE_KM 0x8a26
#define PCI_DEVICE_ID_S3_TWISTER      0x8d01
#define PCI_DEVICE_ID_S3_TWISTER_K    0x8d02
#define PCI_DEVICE_ID_S3_PROSAVAGE_DDR  0x8d03
#define PCI_DEVICE_ID_S3_PROSAVAGE_DDRK 0x8d04

enum savage_chip_family {
	S3_UNKNOWN      = 0,
	S3_SAVAGE3D     = 1,
	S3_SAVAGE_MX    = 2,
	S3_SAVAGE4      = 3,
	S3_PROSAVAGE    = 4,
	S3_TWISTER      = 5,
	S3_PROSAVAGEDDR = 6,
	S3_SUPERSAVAGE  = 7,
	S3_SAVAGE2000   = 8,
};

/*
 * Helper predicates matching upstream xf86-video-savage / savagefb / Mesa 7.11
 * hardware capability groupings.
 */
#define S3_SAVAGE4_SERIES(fam) \
	((fam) == S3_SAVAGE4 || (fam) == S3_PROSAVAGE || \
	 (fam) == S3_TWISTER || (fam) == S3_PROSAVAGEDDR || \
	 (fam) == S3_SUPERSAVAGE)

#define S3_MOBILE_TWISTER_SERIES(fam) \
	((fam) == S3_SAVAGE_MX || (fam) == S3_SUPERSAVAGE)

static inline enum savage_chip_family
savage_classify_pci_id(unsigned int device_id)
{
	switch (device_id) {
	case PCI_DEVICE_ID_S3_SAVAGE4:
	case PCI_DEVICE_ID_S3_SAVAGE4_PRO:
		return S3_SAVAGE4;
	case PCI_DEVICE_ID_S3_SAVAGE_MX_MV:
	case PCI_DEVICE_ID_S3_SAVAGE_MX:
	case PCI_DEVICE_ID_S3_SAVAGE_IX_MV:
	case PCI_DEVICE_ID_S3_SAVAGE_IX:
		return S3_SAVAGE_MX;
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_MX128:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_MX64:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_MX64C:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IX128S:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IX128D:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IX64S:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IX64D:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IXCS:
	case PCI_DEVICE_ID_S3_SUPERSAVAGE_IXCD:
		return S3_SUPERSAVAGE;
	case PCI_DEVICE_ID_S3_PROSAVAGE_PM:
	case PCI_DEVICE_ID_S3_PROSAVAGE_KM:
		return S3_PROSAVAGE;
	case PCI_DEVICE_ID_S3_TWISTER:
	case PCI_DEVICE_ID_S3_TWISTER_K:
		return S3_TWISTER;
	case PCI_DEVICE_ID_S3_PROSAVAGE_DDR:
	case PCI_DEVICE_ID_S3_PROSAVAGE_DDRK:
		return S3_PROSAVAGEDDR;
	default:
		return S3_UNKNOWN;
	}
}

#endif /* _SAVAGE_PCI_IDS_H_ */
