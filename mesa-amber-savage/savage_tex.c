/* SPDX-License-Identifier: MIT */
/*
 * Texture object management & S3TC/RGB565/ARGB8888 GEM upload for S3 Savage4
 * / SuperSavage (2 TMUs: base texture + Unreal Gold lightmap).
 */

#include <stdlib.h>

#include "main/formats.h"
#include "main/teximage.h"
#include "main/texobj.h"
#include "main/texstore.h"
#include "swrast/s_texfetch.h"

#include "savage_context.h"

/* S3 Savage4 / SuperSavage hardware texture format codes */
#define SAVAGE_TEXFMT_RGB565     0u
#define SAVAGE_TEXFMT_ARGB1555   1u
#define SAVAGE_TEXFMT_ARGB4444   2u
#define SAVAGE_TEXFMT_ARGB8888   3u
#define SAVAGE_TEXFMT_DXT1       4u  /* S3TC BC1 - Unreal Gold S3TC pack! */
#define SAVAGE_TEXFMT_DXT3       5u  /* S3TC BC2 */
#define SAVAGE_TEXFMT_DXT5       6u  /* S3TC BC3 */

static struct gl_texture_object *
savage_new_texture_object(struct gl_context *ctx, GLuint name, GLenum target)
{
	struct savage_texture_object *stex = calloc(1, sizeof(*stex));
	if (stex == NULL)
		return NULL;

	_mesa_initialize_texture_object(ctx, &stex->base, name, target);
	stex->dirty = true;
	return &stex->base;
}

static void
savage_delete_texture_object(struct gl_context *ctx,
    struct gl_texture_object *texObj)
{
	struct savage_texture_object *stex = savage_texture_object(texObj);

	savage_bo_unref(stex->bo);
	stex->bo = NULL;
	_mesa_delete_texture_object(ctx, texObj);
}

static mesa_format
savage_choose_texture_format(struct gl_context *ctx, GLenum target,
    GLint internalFormat, GLenum format, GLenum type)
{
	(void)ctx;
	(void)target;
	(void)format;
	(void)type;

	switch (internalFormat) {
	case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:
	case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:
		return MESA_FORMAT_RGB_DXT1;
	case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:
		return MESA_FORMAT_RGBA_DXT3;
	case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:
		return MESA_FORMAT_RGBA_DXT5;
	case GL_RGB:
	case GL_RGB5:
		return MESA_FORMAT_B5G6R5_UNORM;
	case GL_RGB5_A1:
		return MESA_FORMAT_B5G5R5A1_UNORM;
	case GL_RGBA4:
		return MESA_FORMAT_B4G4R4A4_UNORM;
	case GL_RGBA:
	case GL_RGBA8:
	default:
		return MESA_FORMAT_B8G8R8A8_UNORM;
	}
}

static uint32_t
savage_hw_tex_format(mesa_format fmt)
{
	switch (fmt) {
	case MESA_FORMAT_B5G6R5_UNORM:   return SAVAGE_TEXFMT_RGB565;
	case MESA_FORMAT_B5G5R5A1_UNORM: return SAVAGE_TEXFMT_ARGB1555;
	case MESA_FORMAT_B4G4R4A4_UNORM: return SAVAGE_TEXFMT_ARGB4444;
	case MESA_FORMAT_RGB_DXT1:
	case MESA_FORMAT_RGBA_DXT1:      return SAVAGE_TEXFMT_DXT1;
	case MESA_FORMAT_RGBA_DXT3:      return SAVAGE_TEXFMT_DXT3;
	case MESA_FORMAT_RGBA_DXT5:      return SAVAGE_TEXFMT_DXT5;
	default:                         return SAVAGE_TEXFMT_ARGB8888;
	}
}

static void
savage_upload_texture(struct savage_context *sctx,
    struct savage_texture_object *stex)
{
	struct gl_texture_image *img = stex->base.Image[0][stex->base.Attrib.BaseLevel];
	struct swrast_texture_image *swimg;
	uint64_t bytes;

	if (img == NULL)
		return;

	swimg = swrast_texture_image(img);
	if (swimg == NULL || swimg->Buffer == NULL)
		return;

	bytes = _mesa_format_image_size(img->TexFormat,
	    img->Width, img->Height, 1);
	if (bytes == 0)
		return;

	if (stex->bo == NULL || stex->bo->size < bytes) {
		savage_bo_unref(stex->bo);
		stex->bo = savage_bo_alloc(sctx->screen->drm_fd, bytes,
		    SAVAGE_GEM_DOMAIN_VRAM, 0);
	}
	if (stex->bo == NULL)
		return;

	if (savage_bo_pwrite(stex->bo, 0, bytes, swimg->Buffer) == 0) {
		stex->hw_format = savage_hw_tex_format(img->TexFormat);
		stex->width_log2 = img->WidthLog2;
		stex->height_log2 = img->HeightLog2;
		stex->dirty = false;
	}
}

void
savage_validate_textures(struct gl_context *ctx)
{
	struct savage_context *sctx = savage_context(ctx);
	uint32_t tex_descr = 0;
	unsigned u;

	for (u = 0; u < SAVAGE_MAX_TMUS; u++) {
		struct gl_texture_unit *unit = &ctx->Texture.Unit[u];
		struct gl_texture_object *obj = unit->_Current;
		uint32_t reg_ctrl = (u == 0) ? SAVAGE_REG_TEXCTRL0 : SAVAGE_REG_TEXCTRL1;
		uint32_t reg_addr = (u == 0) ? SAVAGE_REG_TEXADDR0 : SAVAGE_REG_TEXADDR1;
		uint32_t reg_blend = (u == 0) ? SAVAGE_REG_TEXBLEND0 : SAVAGE_REG_TEXBLEND1;

		if (obj == NULL || !unit->_Current) {
			(void)savage_batch_emit_reg(&sctx->batch, reg_ctrl, 0);
			continue;
		}

		struct savage_texture_object *stex = savage_texture_object(obj);
		if (stex->dirty || stex->bo == NULL)
			savage_upload_texture(sctx, stex);

		if (stex->bo == NULL) {
			(void)savage_batch_emit_reg(&sctx->batch, reg_ctrl, 0);
			continue;
		}

		uint32_t ctrl = (1u << 0) | /* Enable TMU */
		                ((stex->width_log2 & 0xfu) << 4) |
		                ((stex->height_log2 & 0xfu) << 8);

		tex_descr |= (1u << u) | ((stex->hw_format & 0x7u) << (8 + u * 4));

		(void)savage_batch_emit_reg(&sctx->batch, reg_ctrl, ctrl);
		(void)savage_batch_emit_reg_reloc(&sctx->batch, reg_addr,
		    stex->bo, 0, SAVAGE_RELOC_TYPE_TEX_ADDR, 0);
		/* Default modulate combine (base * lightmap in Unreal Gold) */
		(void)savage_batch_emit_reg(&sctx->batch, reg_blend, 0x00000001u);
	}

	(void)savage_batch_emit_reg(&sctx->batch, SAVAGE_REG_TEXDESCR, tex_descr);
}

void
savage_init_texture_funcs(struct dd_function_table *functions)
{
	functions->NewTextureObject = savage_new_texture_object;
	functions->DeleteTexture = savage_delete_texture_object;
	functions->ChooseTextureFormat = savage_choose_texture_format;
}
