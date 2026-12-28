/* SPDX-License-Identifier: MIT */
/*
 * Software T&L (Mesa _tnl) -> S3 SuperSavage hardware triangle rasterization
 * via validated BCI packets (SAVAGE_PKT_DRAW_PRIM).
 */

#include <string.h>

#include "main/mtypes.h"
#include "tnl/tnl.h"
#include "tnl/t_context.h"
#include "tnl/t_pipeline.h"
#include "swrast/swrast.h"

#include "savage_context.h"

static inline uint32_t
savage_pack_argb(const GLfloat c[4])
{
	uint8_t r = (uint8_t)(CLAMP(c[0], 0.0f, 1.0f) * 255.0f);
	uint8_t g = (uint8_t)(CLAMP(c[1], 0.0f, 1.0f) * 255.0f);
	uint8_t b = (uint8_t)(CLAMP(c[2], 0.0f, 1.0f) * 255.0f);
	uint8_t a = (uint8_t)(CLAMP(c[3], 0.0f, 1.0f) * 255.0f);
	return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static void
savage_extract_vertex(struct gl_context *ctx, const struct vertex_buffer *VB,
    GLuint idx, struct savage_hw_vertex *out)
{
	const GLfloat *win = (const GLfloat *)
	    ((const uint8_t *)VB->AttribPtr[_TNL_ATTRIB_POS]->data +
	     idx * VB->AttribPtr[_TNL_ATTRIB_POS]->stride);
	const GLfloat *col = VB->AttribPtr[_TNL_ATTRIB_COLOR0] ?
	    (const GLfloat *)((const uint8_t *)VB->AttribPtr[_TNL_ATTRIB_COLOR0]->data +
	     idx * VB->AttribPtr[_TNL_ATTRIB_COLOR0]->stride) : NULL;
	const GLfloat *tc0 = VB->AttribPtr[_TNL_ATTRIB_TEX0] ?
	    (const GLfloat *)((const uint8_t *)VB->AttribPtr[_TNL_ATTRIB_TEX0]->data +
	     idx * VB->AttribPtr[_TNL_ATTRIB_TEX0]->stride) : NULL;
	const GLfloat *tc1 = VB->AttribPtr[_TNL_ATTRIB_TEX1] ?
	    (const GLfloat *)((const uint8_t *)VB->AttribPtr[_TNL_ATTRIB_TEX1]->data +
	     idx * VB->AttribPtr[_TNL_ATTRIB_TEX1]->stride) : NULL;
	GLfloat fb_h = (GLfloat)ctx->DrawBuffer->Height;

	out->x = win[0];
	out->y = fb_h - win[1]; /* Flip OpenGL bottom-left to Savage top-left */
	out->z = win[2];
	out->rhw = win[3];
	out->color = col ? savage_pack_argb(col) : 0xffffffffu;
	out->specular = 0xff000000u; /* Fog factor = 1.0 in alpha */
	out->u0 = tc0 ? tc0[0] : 0.0f;
	out->v0 = tc0 ? tc0[1] : 0.0f;
	out->u1 = tc1 ? tc1[0] : 0.0f;
	out->v1 = tc1 ? tc1[1] : 0.0f;
}

static GLboolean
savage_run_render(struct gl_context *ctx, struct tnl_pipeline_stage *stage)
{
	struct savage_context *sctx = savage_context(ctx);
	TNLcontext *tnl = TNL_CONTEXT(ctx);
	struct vertex_buffer *VB = &tnl->vb;
	GLuint p;

	(void)stage;

	if (sctx->fallback_mask != 0)
		return GL_TRUE; /* Fall back to _swrast */

	savage_emit_hw_state(sctx);

	for (p = 0; p < VB->PrimitiveCount; p++) {
		GLuint start = VB->Primitive[p].start;
		GLuint count = VB->Primitive[p].count;
		GLenum mode = VB->Primitive[p].mode & PRIM_MODE_MASK;
		uint32_t hw_prim;
		struct savage_hw_vertex chunk[96];
		GLuint i;

		if (count < 3)
			continue;

		switch (mode) {
		case GL_TRIANGLES:      hw_prim = SAVAGE_PRIM_TRILIST;  break;
		case GL_TRIANGLE_STRIP: hw_prim = SAVAGE_PRIM_TRISTRIP; break;
		case GL_TRIANGLE_FAN:   hw_prim = SAVAGE_PRIM_TRIFAN;   break;
		default:
			/* Points/lines/quads handled via swrast fallback for now */
			return GL_TRUE;
		}

		/*
		 * For TRILIST, emit in chunks of up to 96 vertices (32 tris)
		 * directly into the validated BCI batch.
		 */
		if (hw_prim == SAVAGE_PRIM_TRILIST) {
			for (i = 0; i + 2 < count; ) {
				GLuint n = count - i;
				GLuint j;
				if (n > 96)
					n = 96;
				n -= (n % 3);
				for (j = 0; j < n; j++)
					savage_extract_vertex(ctx, VB, start + i + j, &chunk[j]);
				(void)savage_batch_emit_draw_prim(&sctx->batch,
				    SAVAGE_PRIM_TRILIST, chunk, n);
				i += n;
			}
		} else {
			/* Expand strips/fans into triangle list chunks safely */
			GLuint out_n = 0;
			for (i = 2; i < count; i++) {
				GLuint v0, v1, v2;
				if (hw_prim == SAVAGE_PRIM_TRIFAN) {
					v0 = start;
					v1 = start + i - 1;
					v2 = start + i;
				} else {
					/* Preserve winding on odd strip tris */
					if (i & 1u) {
						v0 = start + i - 1;
						v1 = start + i - 2;
						v2 = start + i;
					} else {
						v0 = start + i - 2;
						v1 = start + i - 1;
						v2 = start + i;
					}
				}
				savage_extract_vertex(ctx, VB, v0, &chunk[out_n++]);
				savage_extract_vertex(ctx, VB, v1, &chunk[out_n++]);
				savage_extract_vertex(ctx, VB, v2, &chunk[out_n++]);
				if (out_n == 96) {
					(void)savage_batch_emit_draw_prim(&sctx->batch,
					    SAVAGE_PRIM_TRILIST, chunk, out_n);
					out_n = 0;
				}
			}
			if (out_n >= 3) {
				(void)savage_batch_emit_draw_prim(&sctx->batch,
				    SAVAGE_PRIM_TRILIST, chunk, out_n);
			}
		}
	}

	return GL_FALSE; /* Rendered in hardware; skip _tnl_render_stage */
}

static const struct tnl_pipeline_stage savage_render_stage = {
	"savage hardware render",
	NULL,
	NULL,
	NULL,
	NULL,
	savage_run_render
};

static const struct tnl_pipeline_stage *savage_pipeline[] = {
	&_tnl_vertex_transform_stage,
	&_tnl_normal_transform_stage,
	&_tnl_lighting_stage,
	&_tnl_fog_coordinate_stage,
	&_tnl_texgen_stage,
	&_tnl_texture_transform_stage,
	&savage_render_stage,
	&_tnl_render_stage, /* Software fallback when savage_run_render returns GL_TRUE */
	NULL,
};

void
savage_init_tri_funcs(struct gl_context *ctx)
{
	_tnl_destroy_pipeline(ctx);
	_tnl_install_pipeline(ctx, savage_pipeline);
}
