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

	/*
	 * Exact savageRegZBufCtrl_s4 layout (Mesa 7.11.2 savage_3d_reg.h):
	 *   bits 2:0 = zCmpFunc
	 *   bit  5   = zBufEn
	 */
	if (ctx->Depth.Test) {
		ctrl |= (savage_translate_compare_func(ctx->Depth.Func) & 0x7u);
		ctrl |= (1u << 5); /* zBufEn */
	}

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

	/*
	 * Exact savageRegDrawLocalCtrl layout (Mesa 7.11.2 savage_3d_reg.h):
	 *   bits 2:0 = dstAlphaMode, bit 8 = dstAlphaModeHighBit
	 *   bits 6:4 = srcAlphaMode, bit 9 = srcAlphaModeHighBit
	 *   bit 26   = drawUpdateEn
	 *   bit 27   = zUpdateEn
	 *   bit 28   = flatShadeEn
	 *   bit 29   = specShadeEn
	 */
	local |= (1u << 26); /* drawUpdateEn */
	if (ctx->Depth.Test && ctx->Depth.Mask)
		local |= (1u << 27); /* zUpdateEn */
	if (ctx->Light.ShadeModel == GL_FLAT)
		local |= (1u << 28); /* flatShadeEn */

	if (ctx->Color.BlendEnabled) {
		uint32_t src = savage_translate_blend_factor(ctx->Color.Blend[0].SrcRGB);
		uint32_t dst = savage_translate_blend_factor(ctx->Color.Blend[0].DstRGB);
		local |= (dst & 0x7u) | (((dst >> 3) & 0x1u) << 8);
		local |= ((src & 0x7u) << 4) | (((src >> 3) & 0x1u) << 9);
	} else {
		/* src=ONE (1), dst=ZERO (0) */
		local |= (1u << 4);
	}

	/*
	 * Exact savageRegDrawCtrl0 / DrawCtrl1 layout (savage_3d_reg.h):
	 *   DrawCtrl0: bits 10:0 = scissorXStart, bits 23:12 = scissorYStart
	 *   DrawCtrl1: bits 10:0 = scissorXEnd, bits 23:12 = scissorYEnd,
	 *              bit 24 = ditherEn, bits 27:26 = cullMode (1=None,2=CW,3=CCW)
	 */
	if (ctx->Color.DitherFlag)
		dc1 |= (1u << 24); /* ditherEn */

	if (!ctx->Polygon.CullFlag) {
		dc1 |= (1u << 26); /* BCM_None */
	} else if (ctx->Polygon.CullFaceMode == GL_BACK) {
		dc1 |= (2u << 26); /* BCM_CW */
	} else {
		dc1 |= (3u << 26); /* BCM_CCW */
	}

	if (fb != NULL) {
		uint32_t xmin = (uint32_t)fb->_Xmin;
		uint32_t xmax = (uint32_t)(fb->_Xmax > 0 ? fb->_Xmax - 1 : 0);
		uint32_t ymin = (uint32_t)(fb->Height - fb->_Ymax);
		uint32_t ymax = (uint32_t)(fb->Height - fb->_Ymin);
		if (ymax > 0)
			ymax--;

		dc0 |= (xmin & 0x7ffu) | ((ymin & 0xfffu) << 12);
		dc1 |= (xmax & 0x7ffu) | ((ymax & 0xfffu) << 12);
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

	/* Exact savageRegFogCtrl: bits 23:0 = RGB, bit 28 = fogEn, bit 29 = fogMode (1=vertex) */
	if (ctx->Fog.Enabled) {
		uint8_t r = (uint8_t)(CLAMP(ctx->Fog.Color[0], 0.0f, 1.0f) * 255.0f);
		uint8_t g = (uint8_t)(CLAMP(ctx->Fog.Color[1], 0.0f, 1.0f) * 255.0f);
		uint8_t b = (uint8_t)(CLAMP(ctx->Fog.Color[2], 0.0f, 1.0f) * 255.0f);
		ctrl = (1u << 28) | (1u << 29) |
		       ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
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
			/*
			 * savageRegDestCtrl (0x34) combines dstWidthInTile [6:0],
			 * VRAM 2KiB offset [21:8] (patched by kernel), and dstPixFmt [31].
			 */
			uint32_t tiles = ((srb->pitch / 64u) & 0x7fu);
			uint32_t mask = tiles | ((srb->cpp == 4) ? (1u << 31) : 0u);
			(void)savage_batch_emit_reg_reloc(batch, SAVAGE_REG_DESTCTRL,
			    srb->bo, 0, SAVAGE_RELOC_TYPE_DEST_ADDR, mask);
		}

		if (zrb != NULL && savage_renderbuffer(zrb)->bo != NULL) {
			struct savage_renderbuffer *szb = savage_renderbuffer(zrb);
			/*
			 * savageRegZBufOffset (0x33) combines VRAM 2KiB offset [13:0]
			 * (patched by kernel), zBufWidthInTiles [30:25], zDepthSelect [31].
			 */
			uint32_t ztiles = ((szb->pitch / 64u) & 0x3fu) << 25;
			uint32_t zmask = ztiles | ((szb->cpp == 4) ? (1u << 31) : 0u);
			(void)savage_batch_emit_reg_reloc(batch, SAVAGE_REG_ZBUFADDR,
			    szb->bo, 0, SAVAGE_RELOC_TYPE_ZBUF_ADDR, zmask);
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
