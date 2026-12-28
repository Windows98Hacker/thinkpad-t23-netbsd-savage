/* SPDX-License-Identifier: MIT */
/*
 * Mesa Amber 21.3 OpenGL 1.2 context initialization and DRI2 buffer binding
 * for S3 SuperSavage IX/C (IBM ThinkPad T23).
 */

#include <stdlib.h>
#include <string.h>

#include "main/context.h"
#include "main/extensions.h"
#include "main/framebuffer.h"
#include "main/renderbuffer.h"
#include "main/state.h"
#include "main/version.h"
#include "drivers/common/driverfuncs.h"
#include "drivers/common/meta.h"
#include "swrast/swrast.h"
#include "swrast_setup/swrast_setup.h"
#include "tnl/tnl.h"
#include "vbo/vbo.h"

#include "savage_context.h"

static const GLubyte *
savage_get_string(struct gl_context *ctx, GLenum name)
{
	struct savage_context *sctx = savage_context(ctx);

	switch (name) {
	case GL_VENDOR:
		return (const GLubyte *)"S3 Graphics / NetBSD Mesa Amber Port";
	case GL_RENDERER:
		if (sctx->screen->family == S3_SUPERSAVAGE)
			return (const GLubyte *)"S3 SuperSavage IX/C (DRI2/GEM)";
		return (const GLubyte *)"S3 Savage4 (DRI2/GEM)";
	default:
		return NULL;
	}
}

static void
savage_flush(struct gl_context *ctx, unsigned flags)
{
	struct savage_context *sctx = savage_context(ctx);
	(void)flags;
	(void)savage_batch_flush(&sctx->batch, 0);
}

static void
savage_finish(struct gl_context *ctx)
{
	struct savage_context *sctx = savage_context(ctx);
	(void)savage_batch_flush(&sctx->batch, SAVAGE_CMDBUF_WAIT_IDLE);
}

static void
savage_init_extensions(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;

	/* Core extensions required/used by Unreal Engine 1 OpenGLDrv */
	ctx->Extensions.ARB_multitexture = true;
	ctx->Extensions.EXT_texture_env_combine = true;
	ctx->Extensions.EXT_texture_env_add = true;
	ctx->Extensions.EXT_fog_coord = true;
	ctx->Extensions.EXT_secondary_color = true;
	ctx->Extensions.NV_texgen_reflection = true;

	if (sctx->screen->has_s3tc) {
		ctx->Extensions.EXT_texture_compression_s3tc = true;
		ctx->Extensions.ANGLE_texture_compression_dxt = true;
	}
}

static void
savage_init_limits(struct savage_context *sctx)
{
	struct gl_context *ctx = &sctx->glCtx;
	unsigned tmus = sctx->screen->num_tmus ? sctx->screen->num_tmus : 2;
	if (tmus > SAVAGE_MAX_TMUS)
		tmus = SAVAGE_MAX_TMUS;

	ctx->Const.MaxTextureUnits = tmus;
	ctx->Const.MaxTextureCoordUnits = tmus;
	ctx->Const.MaxTextureImageUnits = tmus;
	ctx->Const.MaxTextureLevels = 12; /* Up to 2048x2048 (Unreal S3TC!) */
	ctx->Const.MaxViewportWidth = 2048;
	ctx->Const.MaxViewportHeight = 2048;
	ctx->Const.MaxTextureMaxAnisotropy = 1.0f;
}

GLboolean
savage_create_context(gl_api api, const struct gl_config *mesaVis,
    __DRIcontext *driContextPriv, const struct __DriverContextConfig *ctx_config,
    unsigned *error, void *sharedContextPrivate)
{
	struct savage_screen *sscreen =
	    driContextPriv->driScreenPriv->driverPrivate;
	struct savage_context *sctx;
	struct gl_context *ctx;
	struct dd_function_table functions;

	(void)ctx_config;

	if (api != API_OPENGL_COMPAT) {
		*error = __DRI_CTX_ERROR_BAD_API;
		return GL_FALSE;
	}

	sctx = calloc(1, sizeof(*sctx));
	if (sctx == NULL) {
		*error = __DRI_CTX_ERROR_NO_MEMORY;
		return GL_FALSE;
	}

	sctx->screen = sscreen;
	sctx->dri_ctx = driContextPriv;
	driContextPriv->driverPrivate = sctx;

	if (savage_batch_init(&sctx->batch, sscreen->drm_fd) != 0) {
		free(sctx);
		*error = __DRI_CTX_ERROR_NO_MEMORY;
		return GL_FALSE;
	}

	_mesa_init_driver_functions(&functions);
	functions.GetString = savage_get_string;
	functions.Flush = savage_flush;
	functions.Finish = savage_finish;
	savage_init_renderbuffer_funcs(&functions);
	savage_init_texture_funcs(&functions);
	savage_init_state_funcs(&functions);

	ctx = &sctx->glCtx;
	if (!_mesa_initialize_context(ctx, api, mesaVis,
	    (struct gl_context *)sharedContextPrivate, &functions)) {
		savage_batch_fini(&sctx->batch);
		free(sctx);
		*error = __DRI_CTX_ERROR_NO_MEMORY;
		return GL_FALSE;
	}

	savage_init_limits(sctx);
	savage_init_extensions(sctx);

	_swrast_CreateContext(ctx);
	_vbo_CreateContext(ctx);
	_tnl_CreateContext(ctx);
	_swsetup_CreateContext(ctx);
	_mesa_meta_init(ctx);

	savage_init_tri_funcs(ctx);
	savage_init_hw_state(sctx);

	_mesa_compute_version(ctx);
	_mesa_initialize_dispatch_tables(ctx);
	_mesa_initialize_vbo_vtxfmt(ctx);

	*error = __DRI_CTX_ERROR_SUCCESS;
	return GL_TRUE;
}

void
savage_destroy_context(__DRIcontext *driContextPriv)
{
	struct savage_context *sctx = driContextPriv->driverPrivate;

	if (sctx == NULL)
		return;

	(void)savage_batch_flush(&sctx->batch, SAVAGE_CMDBUF_WAIT_IDLE);
	_mesa_meta_free(&sctx->glCtx);
	_swsetup_DestroyContext(&sctx->glCtx);
	_tnl_DestroyContext(&sctx->glCtx);
	_vbo_DestroyContext(&sctx->glCtx);
	_swrast_DestroyContext(&sctx->glCtx);
	_mesa_free_context_data(&sctx->glCtx, true);

	savage_batch_fini(&sctx->batch);
	free(sctx);
	driContextPriv->driverPrivate = NULL;
}

GLboolean
savage_create_buffer(__DRIscreen *driScrnPriv, __DRIdrawable *driDrawPriv,
    const struct gl_config *mesaVis, GLboolean isPixmap)
{
	struct gl_framebuffer *fb;
	mesa_format color_fmt;

	(void)driScrnPriv;
	if (isPixmap)
		return GL_FALSE;

	fb = CALLOC_STRUCT(gl_framebuffer);
	if (fb == NULL)
		return GL_FALSE;

	_mesa_initialize_window_framebuffer(fb, mesaVis);

	if (mesaVis->redBits == 5)
		color_fmt = MESA_FORMAT_B5G6R5_UNORM;
	else if (mesaVis->alphaBits == 0)
		color_fmt = MESA_FORMAT_B8G8R8X8_UNORM;
	else
		color_fmt = MESA_FORMAT_B8G8R8A8_UNORM;

	_mesa_attach_and_own_rb(fb, BUFFER_FRONT_LEFT,
	    &savage_create_renderbuffer(color_fmt)->base);

	if (mesaVis->doubleBufferMode) {
		_mesa_attach_and_own_rb(fb, BUFFER_BACK_LEFT,
		    &savage_create_renderbuffer(color_fmt)->base);
	}

	if (mesaVis->depthBits == 16) {
		_mesa_attach_and_own_rb(fb, BUFFER_DEPTH,
		    &savage_create_renderbuffer(MESA_FORMAT_Z_UNORM16)->base);
	} else if (mesaVis->depthBits == 24) {
		struct savage_renderbuffer *ds =
		    savage_create_renderbuffer(MESA_FORMAT_Z24_UNORM_S8_UINT);
		_mesa_attach_and_own_rb(fb, BUFFER_DEPTH, &ds->base);
		if (mesaVis->stencilBits == 8)
			_mesa_attach_and_reference_rb(fb, BUFFER_STENCIL, &ds->base);
	}

	driDrawPriv->driverPrivate = fb;
	return GL_TRUE;
}

void
savage_destroy_buffer(__DRIdrawable *driDrawPriv)
{
	struct gl_framebuffer *fb = driDrawPriv->driverPrivate;

	if (fb != NULL) {
		_mesa_reference_framebuffer(&fb, NULL);
		driDrawPriv->driverPrivate = NULL;
	}
}

void
savage_update_renderbuffers(__DRIcontext *driCtx, __DRIdrawable *drawable)
{
	struct savage_context *sctx = driCtx->driverPrivate;
	__DRIscreen *screen = driCtx->driScreenPriv;
	struct gl_framebuffer *fb = drawable->driverPrivate;
	unsigned int attachments[8];
	int count = 0;
	__DRIbuffer *buffers;
	int i, buf_count = 0;

	if (screen->dri2.loader == NULL ||
	    screen->dri2.loader->getBuffers == NULL)
		return;

	attachments[count++] = __DRI_BUFFER_FRONT_LEFT;
	if (fb->Attachment[BUFFER_BACK_LEFT].Renderbuffer != NULL)
		attachments[count++] = __DRI_BUFFER_BACK_LEFT;
	if (fb->Attachment[BUFFER_DEPTH].Renderbuffer != NULL)
		attachments[count++] = __DRI_BUFFER_DEPTH;

	buffers = screen->dri2.loader->getBuffers(drawable,
	    &drawable->w, &drawable->h, attachments, count,
	    &buf_count, drawable->loaderPrivate);
	if (buffers == NULL)
		return;

	for (i = 0; i < buf_count; i++) {
		gl_buffer_index idx;
		struct gl_renderbuffer *rb;
		struct savage_renderbuffer *srb;

		switch (buffers[i].attachment) {
		case __DRI_BUFFER_FRONT_LEFT: idx = BUFFER_FRONT_LEFT; break;
		case __DRI_BUFFER_BACK_LEFT:  idx = BUFFER_BACK_LEFT;  break;
		case __DRI_BUFFER_DEPTH:      idx = BUFFER_DEPTH;      break;
		default: continue;
		}

		rb = fb->Attachment[idx].Renderbuffer;
		if (rb == NULL)
			continue;
		srb = savage_renderbuffer(rb);

		if (srb->bo != NULL && srb->bo->flink_name == buffers[i].name)
			continue;

		savage_bo_unref(srb->bo);
		srb->bo = savage_bo_from_flink(sctx->screen->drm_fd,
		    buffers[i].name);
		srb->pitch = buffers[i].pitch;
		srb->cpp = buffers[i].cpp;
		rb->Width = drawable->w;
		rb->Height = drawable->h;
	}

	_mesa_resize_framebuffer(&sctx->glCtx, fb, drawable->w, drawable->h);
	sctx->dirty_state |= SAVAGE_DIRTY_BUFFERS;
}

GLboolean
savage_make_current(__DRIcontext *driContextPriv, __DRIdrawable *driDrawPriv,
    __DRIdrawable *driReadPriv)
{
	struct savage_context *sctx = driContextPriv->driverPrivate;

	if (driDrawPriv != NULL && driReadPriv != NULL) {
		struct gl_framebuffer *draw_fb = driDrawPriv->driverPrivate;
		struct gl_framebuffer *read_fb = driReadPriv->driverPrivate;

		sctx->dri_draw = driDrawPriv;
		sctx->dri_read = driReadPriv;
		savage_update_renderbuffers(driContextPriv, driDrawPriv);
		if (driReadPriv != driDrawPriv)
			savage_update_renderbuffers(driContextPriv, driReadPriv);

		_mesa_make_current(&sctx->glCtx, draw_fb, read_fb);
	} else {
		_mesa_make_current(&sctx->glCtx, NULL, NULL);
	}

	return GL_TRUE;
}

GLboolean
savage_unbind_context(__DRIcontext *driContextPriv)
{
	struct savage_context *sctx = driContextPriv->driverPrivate;

	if (sctx != NULL)
		(void)savage_batch_flush(&sctx->batch, 0);
	return GL_TRUE;
}
