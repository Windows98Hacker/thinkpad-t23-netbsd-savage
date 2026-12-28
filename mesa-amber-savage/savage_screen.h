/* SPDX-License-Identifier: MIT */
/*
 * Mesa Amber 21.3 DRI2 screen definitions for S3 SuperSavage / Savage4.
 */

#ifndef _SAVAGE_SCREEN_H_
#define _SAVAGE_SCREEN_H_

#include <stdint.h>
#include <stdbool.h>

#include "dri_util.h"
#include <hw/savage_pci_ids.h>

struct savage_screen {
	__DRIscreen            *dri_screen;
	int                     drm_fd;

	uint16_t                device_id;
	enum savage_chip_family family;
	uint64_t                vram_size;
	uint32_t                num_tmus;
	bool                    has_s3tc;
	uint32_t                dma_mode;
};

extern const struct __DriverAPIRec savageDriverAPI;

#endif /* _SAVAGE_SCREEN_H_ */
