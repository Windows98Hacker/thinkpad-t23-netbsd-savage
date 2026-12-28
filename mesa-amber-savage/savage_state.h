/* SPDX-License-Identifier: MIT */
/*
 * S3 Savage4 / SuperSavage 3D hardware register state tracking for Mesa Amber.
 */

#ifndef _SAVAGE_STATE_H_
#define _SAVAGE_STATE_H_

#include <stdint.h>

struct gl_context;
struct dd_function_table;
struct savage_context;

#define SAVAGE_DIRTY_BUFFERS    (1u << 0)
#define SAVAGE_DIRTY_DRAWCTRL   (1u << 1)
#define SAVAGE_DIRTY_ZBUF       (1u << 2)
#define SAVAGE_DIRTY_TEX0       (1u << 3)
#define SAVAGE_DIRTY_TEX1       (1u << 4)
#define SAVAGE_DIRTY_FOG        (1u << 5)
#define SAVAGE_DIRTY_SCISSOR    (1u << 6)
#define SAVAGE_DIRTY_ALL        0x7fu

struct savage_hw_state {
	uint32_t draw_local_ctrl;
	uint32_t tex_ctrl[2];
	uint32_t tex_blend[2];
	uint32_t tex_descr;
	uint32_t fog_ctrl;
	uint32_t stencil_ctrl;
	uint32_t zbuf_ctrl;
	uint32_t dest_ctrl;
	uint32_t draw_ctrl0;
	uint32_t draw_ctrl1;
	uint32_t z_watermarks;
	uint32_t dest_tex_watermarks;
};

void savage_init_hw_state(struct savage_context *sctx);
void savage_init_state_funcs(struct dd_function_table *functions);
void savage_emit_hw_state(struct savage_context *sctx);

#endif /* _SAVAGE_STATE_H_ */
