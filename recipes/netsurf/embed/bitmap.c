/*
 * bitmap.c - NetSurf's embedding: images, as cairo surfaces (the bitmap table)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * A bitmap is a cairo image surface, ARGB32: premultiplied, a native
 * 32-bit word (B, G, R, A bytes on the Pi), the layout engine.c tells
 * the core (bitmap_set_format) so that the decoders write it so.  A
 * thumbnail (render) is the page drawn smaller into it.
 */

#include <stdbool.h>
#include <stdlib.h>
#include <cairo.h>

#include "utils/utils.h"
#include "utils/errors.h"
#include "netsurf/bitmap.h"
#include "netsurf/content.h"
#include "netsurf/plotters.h"

#include "ot.h"

static void *ot_bitmap_create(int width, int height, enum gui_bitmap_flags flags)
{
	struct bitmap *b;

	if (width <= 0 || height <= 0)
		return NULL;
	b = calloc(1, sizeof(*b));
	if (b == NULL)
		return NULL;
	b->opaque = (flags & BITMAP_OPAQUE) != 0;
	b->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
	if (cairo_surface_status(b->surface) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(b->surface);
		free(b);
		return NULL;
	}
	return b;
}

static void ot_bitmap_destroy(void *p)
{
	struct bitmap *b = p;

	if (b != NULL) {
		cairo_surface_destroy(b->surface);
		free(b);
	}
}

static void ot_bitmap_set_opaque(void *p, bool opaque)
{
	((struct bitmap *)p)->opaque = opaque;
}

static bool ot_bitmap_get_opaque(void *p)
{
	return ((struct bitmap *)p)->opaque;
}

static unsigned char *ot_bitmap_get_buffer(void *p)
{
	struct bitmap *b = p;

	cairo_surface_flush(b->surface);
	return cairo_image_surface_get_data(b->surface);
}

static size_t ot_bitmap_get_rowstride(void *p)
{
	return (size_t)cairo_image_surface_get_stride(((struct bitmap *)p)->surface);
}

static int ot_bitmap_get_width(void *p)
{
	return cairo_image_surface_get_width(((struct bitmap *)p)->surface);
}

static int ot_bitmap_get_height(void *p)
{
	return cairo_image_surface_get_height(((struct bitmap *)p)->surface);
}

static void ot_bitmap_modified(void *p)
{
	cairo_surface_mark_dirty(((struct bitmap *)p)->surface);
}

static nserror ot_bitmap_render(struct bitmap *b, struct hlcache_handle *content)
{
	int dw = cairo_image_surface_get_width(b->surface), dh = cairo_image_surface_get_height(b->surface);
	int cw = content_get_width(content), ch;
	cairo_surface_t *s;
	cairo_t *cr;
	struct redraw_context ctx = { .interactive = false, .background_images = true, .plot = &ot_plotters };

	/* the page as wide as it is, but no wider than 1024, then scaled to the thumbnail */
	cw = cw < dw ? dw : cw > 1024 ? 1024 : cw;
	ch = (cw * dh + dw / 2) / dw;
	if (cw <= 0 || ch <= 0)
		return NSERROR_INVALID;
	s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, cw, ch);
	if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(s);
		return NSERROR_NOMEM;
	}
	cr = cairo_create(s);
	ctx.priv = cr;
	content_scaled_redraw(content, cw, ch, &ctx);
	cairo_destroy(cr);
	cr = cairo_create(b->surface);
	cairo_scale(cr, (double)dw / cw, (double)dh / ch);
	cairo_set_source_surface(cr, s, 0, 0);
	cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
	cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	return NSERROR_OK;
}

struct gui_bitmap_table ot_bitmap_table = {
	.create = ot_bitmap_create,
	.destroy = ot_bitmap_destroy,
	.set_opaque = ot_bitmap_set_opaque,
	.get_opaque = ot_bitmap_get_opaque,
	.get_buffer = ot_bitmap_get_buffer,
	.get_rowstride = ot_bitmap_get_rowstride,
	.get_width = ot_bitmap_get_width,
	.get_height = ot_bitmap_get_height,
	.modified = ot_bitmap_modified,
	.render = ot_bitmap_render,
};
