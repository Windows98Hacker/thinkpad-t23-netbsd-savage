/* SPDX-License-Identifier: MIT */
/*
 * Mesa Amber 21.3 renderbuffer management & hardware 2D clear for S3 Savage.
 */

#include <stdlib.h>
#include <string.h>

#include "main/formats.h"
#include "main/framebuffer.h"
#include "main/renderbuffer.h"
#include "swrast/swrast.h"

#include "savage_context.h"

static void
savage_delete_renderbuffer(struct gl_context *ctx, struct gl_renderbuffer *rb)
{
	struct savage_renderbuffer *srb = savage_renderbuffer(rb);

	(void)ctx;
	savage_bo_unref(srb->bo);
	srb->bo = NULL;
	_mesa_delete_renderbuffer(ctx, rb);
}

static GLboolean
savage_alloc_storage(struct gl_context *ctx, struct gl_renderbuffer *rb,
    GLenum internalFormat, GLuint width, GLuint height)
{
	struct savage_context *sctx = savage_context(ctx);
	struct savage_renderbuffer *srb = savage_renderbuffer(rb);
	uint32_t cpp = _mesa_get_format_bytes(rb->Format);
	uint32_t pitch = ((width * cpp) + 63u) & ~63u;
	uint64_t size = (uint64_t)pitch * height;

	(void)internalFormat;

	savage_bo_unref(srb->bo);
	srb->bo = NULL;
	srb->pitch = pitch;
	srb->cpp = cpp;
	rb->Width = width;
	rb->Height = height;

	if (size == 0)
		return GL_TRUE;

	srb->bo = savage_bo_alloc(sctx->screen->drm_fd, size,
	    SAVAGE_GEM_DOMAIN_VRAM, 0);
	return srb->bo != NULL ? GL_TRUE : GL_FALSE;
}

struct savage_renderbuffer *
savage_create_renderbuffer(mesa_format format)
{
	struct savage_renderbuffer *srb = calloc(1, sizeof(*srb));
	if (srb == NULL)
		return NULL;

	_mesa_init_renderbuffer(&srb->base, 0);
	srb->base.Format = format;
	srb->base._BaseFormat = _mesa_get_format_base_format(format);
	srb->base.DataType = _mesa_get_format_datatype(format);
	srb->base.Delete = savage_delete_renderbuffer;
	srb->base.AllocStorage = savage_alloc_storage;
	srb->cpp = _mesa_get_format_bytes(format);
	return srb;
}

static void
savage_map_renderbuffer(struct gl_context *ctx, struct gl_renderbuffer *rb,
    GLuint x, GLuint y, GLuint w, GLuint h, GLbitfield mode,
    GLubyte **mapOut, GLint *rowStrideOut, bool flip_y)
{
	struct savage_context *sctx = savage_context(ctx);
	struct savage_renderbuffer *srb = savage_renderbuffer(rb);
	uint8_t *base;

	(void)w;
	(void)h;
	(void)mode;

	if (srb->bo == NULL) {
		*mapOut = NULL;
		*rowStrideOut = 0;
		return;
	}

	/* Wait for pending GPU rendering before CPU reads/writes */
	(void)savage_batch_flush(&sctx->batch, SAVAGE_CMDBUF_WAIT_IDLE);
	(void)savage_bo_wait(srb->bo, -1);

	base = savage_bo_map(srb->bo);
	if (base == NULL) {
		*mapOut = NULL;
		*rowStrideOut = 0;
		return;
	}

	srb->mapped = base;
	if (flip_y) {
		*mapOut = base + (rb->Height - 1u - y) * srb->pitch + x * srb->cpp;
		*rowStrideOut = -(GLint)srb->pitch;
	} else {
		*mapOut = base + y * srb->pitch + x * srb->cpp;
		*rowStrideOut = (GLint)srb->pitch;
	}
}

static void
savage_unmap_renderbuffer(struct gl_context *ctx, struct gl_renderbuffer *rb)
{
	struct savage_renderbuffer *srb = savage_renderbuffer(rb);
	(void)ctx;
	srb->mapped = NULL;
}

static uint32_t
savage_pack_clear_color(mesa_format fmt, const union gl_color_union *color)
{
	uint8_t r = (uint8_t)(CLAMP(color->f[0], 0.0f, 1.0f) * 255.0f);
	uint8_t g = (uint8_t)(CLAMP(color->f[1], 0.0f, 1.0f) * 255.0f);
	uint8_t b = (uint8_t)(CLAMP(color->f[2], 0.0f, 1.0f) * 255.0f);
	uint8_t a = (uint8_t)(CLAMP(color->f[3], 0.0f, 1.0f) * 255.0f);

	if (fmt == MESA_FORMAT_B5G6R5_UNORM) {
		return (((uint32_t)(r >> 3) << 11) |
		        ((uint32_t)(g >> 2) << 5) |
		        ((uint32_t)(b >> 3)));
	}
	return ((uint32_t)a << 24) | ((uint32_t)r << 16) |
	       ((uint32_t)g << 8) | b;
}

static void
savage_clear(struct gl_context *ctx, GLbitfield mask)
{
	struct savage_context *sctx = savage_context(ctx);
	struct gl_framebuffer *fb = ctx->DrawBuffer;
	GLbitfield sw_mask = 0;
	uint16_t x = (uint16_t)fb->_Xmin;
	uint16_t y = (uint16_t)(fb->Height - fb->_Ymax);
	uint16_t w = (uint16_t)(fb->_Xmax - fb->_Xmin);
	uint16_t h = (uint16_t)(fb->_Ymax - fb->_Ymin);

	if (w == 0 || h == 0)
		return;

	if (mask & BUFFER_BIT_BACK_LEFT) {
		struct gl_renderbuffer *rb = fb->Attachment[BUFFER_BACK_LEFT].Renderbuffer;
		struct savage_renderbuffer *srb = rb ? savage_renderbuffer(rb) : NULL;
		if (srb && srb->bo && ctx->Color.ColorMask == 0xffffffffu) {
			uint32_t col = savage_pack_clear_color(rb->Format,
			    &ctx->Color.ClearColor);
			(void)savage_batch_emit_fill_rect(&sctx->batch, srb->bo,
			    srb->pitch / srb->cpp, x, y, w, h, col);
		} else {
			sw_mask |= BUFFER_BIT_BACK_LEFT;
		}
	}

	if (mask & BUFFER_BIT_DEPTH) {
		struct gl_renderbuffer *rb = fb->Attachment[BUFFER_DEPTH].Renderbuffer;
		struct savage_renderbuffer *srb = rb ? savage_renderbuffer(rb) : NULL;
		if (srb && srb->bo && ctx->Depth.Mask) {
			uint32_t zval = (srb->cpp == 2) ?
			    (uint32_t)(ctx->Depth.Clear * 65535.0) :
			    (uint32_t)(ctx->Depth.Clear * 16777215.0);
			(void)savage_batch_emit_fill_rect(&sctx->batch, srb->bo,
			    srb->pitch / srb->cpp, x, y, w, h, zval);
		} else {
			sw_mask |= BUFFER_BIT_DEPTH;
		}
	}

	sw_mask |= mask & ~(BUFFER_BIT_BACK_LEFT | BUFFER_BIT_DEPTH);
	if (sw_mask)
		_swrast_Clear(ctx, sw_mask);
}

void
savage_init_renderbuffer_funcs(struct dd_function_table *functions)
{
	functions->MapRenderbuffer = savage_map_renderbuffer;
	functions->UnmapRenderbuffer = savage_unmap_renderbuffer;
	functions->Clear = savage_clear;
}
