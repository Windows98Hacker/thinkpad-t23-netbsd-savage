/* SPDX-License-Identifier: MIT */
/*
 * Mesa Amber 21.3 OpenGL context, renderbuffer, and hardware state structs
 * for S3 SuperSavage / Savage4 DRI2 driver.
 */

#ifndef _SAVAGE_CONTEXT_H_
#define _SAVAGE_CONTEXT_H_

#include <stdint.h>
#include <stdbool.h>

#include "main/mtypes.h"
#include "main/renderbuffer.h"
#include "dri_util.h"

#include "savage_screen.h"
#include "savage_bufmgr.h"
#include "savage_state.h"

#define SAVAGE_MAX_TMUS 2

struct savage_renderbuffer {
	struct gl_renderbuffer  base;
	struct savage_bo       *bo;
	uint32_t                pitch;
	uint32_t                cpp;
	void                   *mapped;
};

static inline struct savage_renderbuffer *
savage_renderbuffer(struct gl_renderbuffer *rb)
{
	return (struct savage_renderbuffer *)rb;
}

struct savage_texture_object {
	struct gl_texture_object base;
	struct savage_bo        *bo;
	uint32_t                 hw_format;
	uint32_t                 width_log2;
	uint32_t                 height_log2;
	bool                     dirty;
};

static inline struct savage_texture_object *
savage_texture_object(struct gl_texture_object *obj)
{
	return (struct savage_texture_object *)obj;
}

struct savage_context {
	struct gl_context       glCtx; /* MUST be first for Mesa casts */
	struct savage_screen   *screen;
	__DRIcontext           *dri_ctx;
	__DRIdrawable          *dri_draw;
	__DRIdrawable          *dri_read;

	struct savage_batch     batch;
	struct savage_hw_state  hw_state;
	uint32_t                dirty_state;

	/* Cached software fallback flags */
	uint32_t                fallback_mask;
};

static inline struct savage_context *
savage_context(struct gl_context *ctx)
{
	return (struct savage_context *)ctx;
}

/* Context & DRI2 drawable lifecycle (savage_context.c) */
GLboolean savage_create_context(gl_api api, const struct gl_config *mesaVis,
    __DRIcontext *driContextPriv, const struct __DriverContextConfig *ctx_config,
    unsigned *error, void *sharedContextPrivate);
void      savage_destroy_context(__DRIcontext *driContextPriv);
GLboolean savage_create_buffer(__DRIscreen *driScrnPriv,
    __DRIdrawable *driDrawPriv, const struct gl_config *mesaVis,
    GLboolean isPixmap);
void      savage_destroy_buffer(__DRIdrawable *driDrawPriv);
GLboolean savage_make_current(__DRIcontext *driContextPriv,
    __DRIdrawable *driDrawPriv, __DRIdrawable *driReadPriv);
GLboolean savage_unbind_context(__DRIcontext *driContextPriv);
void      savage_update_renderbuffers(__DRIcontext *driCtx,
    __DRIdrawable *drawable);

/* Renderbuffer hooks (savage_renderbuffer.c) */
struct savage_renderbuffer *savage_create_renderbuffer(mesa_format format);
void savage_init_renderbuffer_funcs(struct dd_function_table *functions);

/* Texture hooks (savage_tex.c) */
void savage_init_texture_funcs(struct dd_function_table *functions);
void savage_validate_textures(struct gl_context *ctx);

/* Triangle / TNL hooks (savage_tris.c) */
void savage_init_tri_funcs(struct gl_context *ctx);

#endif /* _SAVAGE_CONTEXT_H_ */
