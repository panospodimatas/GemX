/*
 * NAppGUI's draw2d on GEM (G13, design.md D64): the drawing context,
 * a cairo context -- GTK's, but for its text (textlay.c).
 * The bare-metal edition's port of NAppGUI's dctx_gtk.c, MIT (as NAppGUI's).
 *
 * File: dctx_gemx.c
 *
 */

#include "dctx_gemx.inl"
#include "../dctx.h"
#include "../dctxh.h"
#include "../dctx.inl"
#include "../color.h"
#include "../font.h"
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <core/heap.h>

/*---------------------------------------------------------------------------*/

DCtx *dctx_create(void)
{
    DCtx *ctx = heap_new0(DCtx);
    cairo_matrix_init_identity(&ctx->transform);
    cairo_matrix_init_identity(&ctx->pattern_matrix);
    return ctx;
}

/*---------------------------------------------------------------------------*/

void dctx_destroy(DCtx **ctx)
{
    cassert_no_null(ctx);
    cassert_no_null(*ctx);

    /* Image-based context */
    if ((*ctx)->surface != NULL)
    {
        cairo_surface_destroy((*ctx)->surface);
        cairo_destroy((*ctx)->cairo);
    }
    else
    {
        cassert((*ctx)->cairo == NULL);
    }

    if ((*ctx)->lpattern != NULL)
        cairo_pattern_destroy((*ctx)->lpattern);

    if ((*ctx)->font != NULL)
        font_destroy(&(*ctx)->font);

    heap_delete(ctx, DCtx);
}

/*---------------------------------------------------------------------------*/

void dctx_set_gcontext(DCtx *ctx, void *gcontext, const real32_t width, const real32_t height, const uint32_t dpi, const real32_t scale, const real32_t offset_x, const real32_t offset_y, const uint32_t background, const bool_t reset)
{
    cassert_no_null(ctx);
    cassert_no_null(gcontext);
    unref(background);
    unref(dpi);
    unref(scale);
    ctx->offset_x = (double)offset_x;
    ctx->offset_y = (double)offset_y;
    ctx->width = (uint32_t)width;
    ctx->height = (uint32_t)height;
    ctx->cairo = cast(gcontext, cairo_t);
    cairo_translate(ctx->cairo, -(double)offset_x, -(double)offset_y);
    cairo_get_matrix(ctx->cairo, &ctx->origin);
    ctx->raster_mode = FALSE;
    _dctx_init(ctx, reset);
}

/*---------------------------------------------------------------------------*/

void dctx_unset_gcontext(DCtx *ctx)
{
    cassert_no_null(ctx);
    cassert_unref(ctx->cairo != NULL, ctx);
    cairo_translate(ctx->cairo, ctx->offset_x, ctx->offset_y);
    ctx->cairo = NULL;
}

/*---------------------------------------------------------------------------*/

void dctx_set_flipped(DCtx *ctx, const bool_t flipped)
{
    unref(ctx);
    unref(flipped);
    cassert(FALSE);
}

/*---------------------------------------------------------------------------*/

void dctx_size(const DCtx *ctx, uint32_t *width, uint32_t *height)
{
    cassert_no_null(ctx);
    ptr_assign(width, ctx->width);
    ptr_assign(height, ctx->height);
}

/*---------------------------------------------------------------------------*/

void dctx_offset(const DCtx *ctx, real32_t *offset_x, real32_t *offset_y)
{
    cassert_no_null(ctx);
    cassert_no_null(offset_x);
    cassert_no_null(offset_y);
    *offset_x = (real32_t)ctx->offset_x;
    *offset_y = (real32_t)ctx->offset_y;
}

/*---------------------------------------------------------------------------*/

real32_t dctx_scale(const DCtx *ctx)
{
    unref(ctx);
    return 1.f;
}

/*---------------------------------------------------------------------------*/

void dctx_line_dash(const DCtx *ctx, real32_t *pattern, uint32_t *size)
{
    int i;
    cassert_no_null(ctx);
    cassert_no_null(size);
    for (i = 0; i < ctx->dash_count && pattern != NULL; ++i)
        pattern[i] = (real32_t)ctx->line_dash[i];
    *size = (uint32_t)ctx->dash_count;
}

/*---------------------------------------------------------------------------*/

real32_t dctx_text_width(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->text_width;
}

/*---------------------------------------------------------------------------*/

align_t dctx_text_intalign(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->text_intalign;
}

/*---------------------------------------------------------------------------*/

color_t dctx_text_color(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->text_color;
}

/*---------------------------------------------------------------------------*/

color_t dctx_line_color(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->stroke_color;
}

/*---------------------------------------------------------------------------*/

color_t dctx_background_color(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->fill_color;
}

/*---------------------------------------------------------------------------*/

ellipsis_t dctx_text_trim(const DCtx *ctx)
{
    cassert_no_null(ctx);
    return ctx->ellipsis;
}

/*---------------------------------------------------------------------------*/

void *dctx_native(DCtx *ctx)
{
    cassert_no_null(ctx);
    return cast(ctx->cairo, void);
}

/*---------------------------------------------------------------------------*/

void *dctx_internal_bitmap(DCtx *ctx)
{
    cassert_no_null(ctx);
    return cast(ctx->surface, void);
}

/*---------------------------------------------------------------------------*/

void dctx_data_imp(DCtx *ctx, void *data, FPtr_destroy func_destroy_data)
{
    unref(ctx);
    unref(data);
    unref(func_destroy_data);
    cassert(FALSE);
}

/*---------------------------------------------------------------------------*/

void *dctx_get_data_imp(const DCtx *ctx)
{
    unref(ctx);
    cassert(FALSE);
    return NULL;
}

/*---------------------------------------------------------------------------*/

DCtx *dctx_bitmap(const uint32_t width, const uint32_t height, const pixformat_t format)
{
    DCtx *ctx = heap_new0(DCtx);
    cairo_format_t pf = CAIRO_FORMAT_INVALID;
    switch (format)
    {
    case ekGRAY8:
    case ekRGB24:
        pf = CAIRO_FORMAT_RGB24;
        break;
    case ekRGBA32:
        pf = CAIRO_FORMAT_ARGB32;
        break;
    case ekINDEX1:
    case ekINDEX2:
    case ekINDEX4:
    case ekINDEX8:
    case ekFIMAGE:
    default:
        cassert_default(format);
    }

    ctx->format = format;
    ctx->offset_x = 0;
    ctx->offset_y = 0;
    ctx->width = width;
    ctx->height = height;
    ctx->surface = cairo_image_surface_create(pf, (int)width, (int)height);
    ctx->cairo = cairo_create(ctx->surface);
    cairo_matrix_init_identity(&ctx->origin);
    cairo_matrix_init_identity(&ctx->transform);
    cairo_matrix_init_identity(&ctx->pattern_matrix);
    _dctx_init(ctx, TRUE);
    return ctx;
}

/*---------------------------------------------------------------------------*/

void _dctx_transform(DCtx *ctx, const T2Df *t2d, const bool_t cartesian)
{
    cairo_matrix_t transform;
    cassert_no_null(ctx);
    cassert_no_null(t2d);
    transform.xx = (double)t2d->i.x;
    transform.yx = (double)t2d->i.y;
    transform.xy = (double)t2d->j.x;
    transform.yy = (double)t2d->j.y;
    transform.x0 = (double)t2d->p.x;
    transform.y0 = (double)t2d->p.y;
    ctx->transform = transform;
    ctx->cartesian_system = cartesian;

    if (ctx->raster_mode == FALSE)
    {
        cairo_set_matrix(ctx->cairo, &ctx->origin);
        cairo_transform(ctx->cairo, &transform);
        _dctx_gradient_transform(ctx);
    }
}

/*---------------------------------------------------------------------------*/

static ___INLINE void i_color(cairo_t *cairo, const color_t color, color_t *source_color)
{
    real32_t r, g, b, a;
    color_get_rgbaf(color, &r, &g, &b, &a);
    cairo_set_source_rgba(cairo, (double)r, (double)g, (double)b, (double)a);
    *source_color = color;
}

/*---------------------------------------------------------------------------*/

void draw_clear(DCtx *ctx, const color_t color)
{
    cassert_no_null(ctx);
    i_color(ctx->cairo, color, &ctx->source_color);
    cairo_paint(ctx->cairo);
}

/*---------------------------------------------------------------------------*/

void draw_antialias(DCtx *ctx, const bool_t on)
{
    cassert_no_null(ctx);
    cairo_set_antialias(ctx->cairo, on ? CAIRO_ANTIALIAS_GOOD : CAIRO_ANTIALIAS_NONE);
}

/*---------------------------------------------------------------------------*/

void _dctx_gradient_transform(DCtx *ctx)
{
    cassert_no_null(ctx);
    if (ctx->lpattern != NULL)
    {
        cairo_matrix_t matrix = ctx->pattern_matrix;
        cairo_matrix_invert(&matrix);
        cairo_matrix_multiply(&matrix, &ctx->transform, &matrix);
        cairo_pattern_set_matrix(ctx->lpattern, &matrix);
    }
}
