/* SPDX-License-Identifier: MIT */
/*
 * OpenGL 1.2 fixed-function state translation to S3 Savage4 / SuperSavage
 * 3D BCI registers (forward-ported from Mesa 7.11 savage4 state layout to
 * Mesa Amber 21.3 + validated GEM batch emission).
 *
 * NOTE: Bitfield encodings for drawLocalCtrl, texBlendCtrl, and watermarks
 * follow the Savage4/SuperSavage register spec and should be cross-checked
 * against Mesa 7.11.2 savagestate.c + savageregs.h during Stage 3 bring-up.
 */

#include <string.h>

#include "main/mtypes.h"
#include "main/state.h"
#include "swrast/swrast.h"
#include "tnl/tnl.h"

#include "savage_context.h"

static uint32_t
savage_translate_compare_func(GLenum func)
{
	switch (func) {
	case GL_NEVER:    return 0;
	case GL_LESS:     return 1;
	case GL_EQUAL:    return 2;
	case GL_LEQUAL:   return 3;
	case GL_GREATER:  return 4;
	case GL_NOTEQUAL: return 5;
	case GL_GEQUAL:   return 6;
	case GL_ALWAYS:   return 7;
	default:          return 1;
	}
}

static uint32_t
savage_translate_blend_factor(GLenum factor)
{
	switch (factor) {
	case GL_ZERO:                return 0;
	case GL_ONE:                 return 1;
	case GL_SRC_COLOR:           return 2;
	case GL_ONE_MINUS_SRC_COLOR: return 3;
	case GL_SRC_ALPHA:           return 4;
	case GL_ONE_MINUS_SRC_ALPHA: return 5;
	case GL_DST_ALPHA:           return 6;
	case GL_ONE_MINUS_DST_ALPHA: return 7;
	case GL_DST_COLOR:           return 8;
	case GL_ONE_MINUS_DST_COLOR: return 9;
	default:                     return 1;
	}
}

void
savage_init_hw_state(struct savage_context *sctx)
{
	memset(&sctx->hw_state, 0, sizeof(sctx->hw_state));

	/* Conservative Savage4/SuperSavage FIFO watermark defaults */
	sctx->hw_state.z_watermarks = 0x16001800u;
	sctx->hw_state.dest_tex_watermarks = 0x4f000000u;
	sctx->dirty_state = SAVAGE_DIRTY_ALL;
}

static void
savage_update_zbuf_state(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;
	uint32_t ctrl = 0;

	if (ctx->Depth.Test) {
		ctrl |= (1u << 0); /* Z-buffer test enable */
		ctrl |= (savage_translate_compare_func(ctx->Depth.Func) << 1);
	}
	if (ctx->Depth.Mask)
		ctrl |= (1u << 4); /* Z-write enable */

	sctx->hw_state.zbuf_ctrl = ctrl;
}

static void
savage_update_draw_state(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;
	struct gl_framebuffer *fb = ctx->DrawBuffer;
	uint32_t local = 0;
	uint32_t dc0 = 0;
	uint32_t dc1 = 0;

	if (ctx->Color.BlendEnabled) {
		uint32_t src = savage_translate_blend_factor(ctx->Color.Blend[0].SrcRGB);
		uint32_t dst = savage_translate_blend_factor(ctx->Color.Blend[0].DstRGB);
		local |= (src << 8) | (dst << 12) | (1u << 7);
	}

	if (ctx->Polygon.CullFlag) {
		if (ctx->Polygon.CullFaceMode == GL_BACK)
			local |= (1u << 2);
		else if (ctx->Polygon.CullFaceMode == GL_FRONT)
			local |= (2u << 2);
	}

	if (ctx->Light.ShadeModel == GL_SMOOTH)
		local |= (1u << 0); /* Gouraud shading */

	if (ctx->Color.DitherFlag)
		dc0 |= (1u << 26);

	/* Hardware scissor / viewport clip box */
	if (fb != NULL) {
		uint32_t xmin = (uint32_t)fb->_Xmin;
		uint32_t xmax = (uint32_t)(fb->_Xmax > 0 ? fb->_Xmax - 1 : 0);
		uint32_t ymin = (uint32_t)(fb->Height - fb->_Ymax);
		uint32_t ymax = (uint32_t)(fb->Height - fb->_Ymin);
		if (ymax > 0)
			ymax--;

		dc0 |= (ymin & 0x7ffu) | ((xmin & 0x7ffu) << 11);
		dc1 |= (ymax & 0x7ffu) | ((xmax & 0x7ffu) << 11);
	}

	sctx->hw_state.draw_local_ctrl = local;
	sctx->hw_state.draw_ctrl0 = dc0;
	sctx->hw_state.draw_ctrl1 = dc1;
}

static void
savage_update_fog_state(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;
	uint32_t ctrl = 0;

	if (ctx->Fog.Enabled) {
		uint8_t r = (uint8_t)(CLAMP(ctx->Fog.Color[0], 0.0f, 1.0f) * 255.0f);
		uint8_t g = (uint8_t)(CLAMP(ctx->Fog.Color[1], 0.0f, 1.0f) * 255.0f);
		uint8_t b = (uint8_t)(CLAMP(ctx->Fog.Color[2], 0.0f, 1.0f) * 255.0f);
		ctrl = (1u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
	}
	sctx->hw_state.fog_ctrl = ctrl;
}

static void
savage_invalidate_state(struct gl_context *ctx, GLuint new_state)
{
	struct savage_context *sctx = savage_context(ctx);

	_swrast_InvalidateState(ctx, new_state);
	_tnl_InvalidateState(ctx, new_state);
	_vbo_InvalidateState(ctx, new_state);

	if (new_state & (_NEW_BUFFERS | _NEW_VIEWPORT | _NEW_SCISSOR))
		sctx->dirty_state |= SAVAGE_DIRTY_BUFFERS | SAVAGE_DIRTY_SCISSOR | SAVAGE_DIRTY_DRAWCTRL;
	if (new_state & (_NEW_COLOR | _NEW_POLYGON | _NEW_LIGHT))
		sctx->dirty_state |= SAVAGE_DIRTY_DRAWCTRL;
	if (new_state & _NEW_DEPTH)
		sctx->dirty_state |= SAVAGE_DIRTY_ZBUF;
	if (new_state & _NEW_TEXTURE_STATE)
		sctx->dirty_state |= SAVAGE_DIRTY_TEX0 | SAVAGE_DIRTY_TEX1;
	if (new_state & _NEW_FOG)
		sctx->dirty_state |= SAVAGE_DIRTY_FOG;
}

void
savage_emit_hw_state(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;
	struct gl_framebuffer *fb = ctx->DrawBuffer;
	struct savage_batch *batch = &sctx->batch;

	if (sctx->dirty_state == 0)
		return;

	if (sctx->dirty_state & SAVAGE_DIRTY_BUFFERS) {
		struct gl_renderbuffer *crb =
		    fb->Attachment[BUFFER_BACK_LEFT].Renderbuffer ?
		    fb->Attachment[BUFFER_BACK_LEFT].Renderbuffer :
		    fb->Attachment[BUFFER_FRONT_LEFT].Renderbuffer;
		struct gl_renderbuffer *zrb =
		    fb->Attachment[BUFFER_DEPTH].Renderbuffer;

		if (crb != NULL && savage_renderbuffer(crb)->bo != NULL) {
			struct savage_renderbuffer *srb = savage_renderbuffer(crb);
			uint32_t dest_ctrl = (srb->pitch / srb->cpp) & 0x7ffu;
			if (srb->cpp == 4)
				dest_ctrl |= (1u << 16); /* 32-bit ARGB8888 */
			(void)savage_batch_emit_reg(batch, SAVAGE_REG_DESTCTRL, dest_ctrl);
			(void)savage_batch_emit_reg_reloc(batch, SAVAGE_REG_DESTADDR,
			    srb->bo, 0, SAVAGE_RELOC_TYPE_DEST_ADDR, 0);
		}

		if (zrb != NULL && savage_renderbuffer(zrb)->bo != NULL) {
			struct savage_renderbuffer *szb = savage_renderbuffer(zrb);
			(void)savage_batch_emit_reg_reloc(batch, SAVAGE_REG_ZBUFADDR,
			    szb->bo, 0, SAVAGE_RELOC_TYPE_ZBUF_ADDR, 0);
		}

		(void)savage_batch_emit_reg(batch, SAVAGE_REG_ZWATERMARKS,
		    sctx->hw_state.z_watermarks);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_DESTTEXWATERMARKS,
		    sctx->hw_state.dest_tex_watermarks);
	}

	if (sctx->dirty_state & (SAVAGE_DIRTY_DRAWCTRL | SAVAGE_DIRTY_SCISSOR)) {
		savage_update_draw_state(sctx);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_DRAWLOCALCTRL,
		    sctx->hw_state.draw_local_ctrl);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_DRAWCTRL0,
		    sctx->hw_state.draw_ctrl0);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_DRAWCTRL1,
		    sctx->hw_state.draw_ctrl1);
	}

	if (sctx->dirty_state & SAVAGE_DIRTY_ZBUF) {
		savage_update_zbuf_state(sctx);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_ZBUFCTRL,
		    sctx->hw_state.zbuf_ctrl);
	}

	if (sctx->dirty_state & SAVAGE_DIRTY_FOG) {
		savage_update_fog_state(sctx);
		(void)savage_batch_emit_reg(batch, SAVAGE_REG_FOGCTRL,
		    sctx->hw_state.fog_ctrl);
	}

	if (sctx->dirty_state & (SAVAGE_DIRTY_TEX0 | SAVAGE_DIRTY_TEX1))
		savage_validate_textures(ctx);

	sctx->dirty_state = 0;
}

void
savage_init_state_funcs(struct dd_function_table *functions)
{
	functions->UpdateState = savage_invalidate_state;
}
