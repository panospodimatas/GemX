/*
 * plot.c - NetSurf's embedding: the plotters, on cairo
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The context's priv is the cairo_t the host drew with (engine.c's
 * nsembed_draw), its clip the host's view: a plotter's clip is that
 * clip narrowed, so the host's saved state is restored and saved again
 * each time (cairo has no "the clip, but smaller" to take back).
 * Lines one pixel wide are put on the pixels' centres, as NetSurf's
 * core expects of them.
 */

#include <math.h>
#include <stdbool.h>
#include <cairo.h>

#include "utils/utils.h"
#include "utils/log.h"
#include "netsurf/plotters.h"

#include "ot.h"

static struct rect clip_now;

#define CR(ctx) ((cairo_t *)(ctx)->priv)

static void dash(cairo_t *cr, plot_operation_type_t type)
{
	static const double dot[] = { 1.0, 2.0 }, dashes[] = { 8.0, 2.0 };

	switch (type) {
	case PLOT_OP_TYPE_DOT:
		cairo_set_dash(cr, dot, 2, 0);
		break;
	case PLOT_OP_TYPE_DASH:
		cairo_set_dash(cr, dashes, 2, 0);
		break;
	default:
		cairo_set_dash(cr, NULL, 0, 0);
		break;
	}
}

static void width(cairo_t *cr, plot_style_fixed w)
{
	cairo_set_line_width(cr, w == 0 ? 1.0 : plot_style_fixed_to_double(w));
}

static nserror ot_clip(const struct redraw_context *ctx, const struct rect *clip)
{
	cairo_t *cr = CR(ctx);

	cairo_restore(cr);
	cairo_save(cr);
	cairo_new_path(cr);
	cairo_rectangle(cr, clip->x0, clip->y0, clip->x1 - clip->x0, clip->y1 - clip->y0);
	cairo_clip(cr);
	clip_now = *clip;
	return NSERROR_OK;
}

static nserror ot_arc(const struct redraw_context *ctx, const plot_style_t *style, int x, int y, int radius,
		      int angle1, int angle2)
{
	cairo_t *cr = CR(ctx);

	ot_set_colour(cr, style->fill_colour);
	cairo_set_dash(cr, NULL, 0, 0);
	cairo_set_line_width(cr, 1);
	cairo_new_path(cr);
	cairo_arc(cr, x, y, radius, (angle1 + 90) * (M_PI / 180), (angle2 + 90) * (M_PI / 180));
	cairo_stroke(cr);
	return NSERROR_OK;
}

static nserror ot_disc(const struct redraw_context *ctx, const plot_style_t *style, int x, int y, int radius)
{
	cairo_t *cr = CR(ctx);

	cairo_new_path(cr);
	if (style->fill_type != PLOT_OP_TYPE_NONE) {
		ot_set_colour(cr, style->fill_colour);
		cairo_arc(cr, x, y, radius, 0, M_PI * 2);
		cairo_fill(cr);
	}
	if (style->stroke_type != PLOT_OP_TYPE_NONE) {
		ot_set_colour(cr, style->stroke_colour);
		dash(cr, style->stroke_type);
		width(cr, style->stroke_width);
		cairo_arc(cr, x, y, radius, 0, M_PI * 2);
		cairo_stroke(cr);
	}
	return NSERROR_OK;
}

static nserror ot_line(const struct redraw_context *ctx, const plot_style_t *style, const struct rect *l)
{
	cairo_t *cr = CR(ctx);

	if (style->stroke_type == PLOT_OP_TYPE_NONE)
		return NSERROR_OK;
	ot_set_colour(cr, style->stroke_colour);
	dash(cr, style->stroke_type);
	width(cr, style->stroke_width);
	cairo_new_path(cr);
	cairo_move_to(cr, l->x0 == l->x1 ? l->x0 + 0.5 : l->x0, l->y0 == l->y1 ? l->y0 + 0.5 : l->y0);
	cairo_line_to(cr, l->x0 == l->x1 ? l->x1 + 0.5 : l->x1, l->y0 == l->y1 ? l->y1 + 0.5 : l->y1);
	cairo_stroke(cr);
	return NSERROR_OK;
}

static nserror ot_rectangle(const struct redraw_context *ctx, const plot_style_t *style, const struct rect *r)
{
	cairo_t *cr = CR(ctx);

	cairo_new_path(cr);
	if (style->fill_type != PLOT_OP_TYPE_NONE) {
		ot_set_colour(cr, style->fill_colour);
		cairo_rectangle(cr, r->x0, r->y0, r->x1 - r->x0, r->y1 - r->y0);
		cairo_fill(cr);
	}
	if (style->stroke_type != PLOT_OP_TYPE_NONE) {
		ot_set_colour(cr, style->stroke_colour);
		dash(cr, style->stroke_type);
		width(cr, style->stroke_width);
		cairo_rectangle(cr, r->x0 + 0.5, r->y0 + 0.5, r->x1 - r->x0, r->y1 - r->y0);
		cairo_stroke(cr);
	}
	return NSERROR_OK;
}

static nserror ot_polygon(const struct redraw_context *ctx, const plot_style_t *style, const int *p, unsigned int n)
{
	cairo_t *cr = CR(ctx);
	unsigned int i;

	if (n == 0)
		return NSERROR_OK;
	ot_set_colour(cr, style->fill_colour);
	cairo_new_path(cr);
	cairo_move_to(cr, p[0], p[1]);
	for (i = 1; i < n; i++)
		cairo_line_to(cr, p[i * 2], p[i * 2 + 1]);
	cairo_close_path(cr);
	cairo_fill(cr);
	return NSERROR_OK;
}

static nserror ot_path(const struct redraw_context *ctx, const plot_style_t *style, const float *p, unsigned int n,
		       const float transform[6])
{
	cairo_t *cr = CR(ctx);
	cairo_matrix_t old, m;
	unsigned int i;

	if (n == 0)
		return NSERROR_OK;
	if (p[0] != PLOTTER_PATH_MOVE)
		return NSERROR_INVALID;
	cairo_get_matrix(cr, &old);
	cairo_matrix_init(&m, transform[0], transform[1], transform[2], transform[3], transform[4], transform[5]);
	cairo_transform(cr, &m);
	cairo_new_path(cr);
	for (i = 0; i < n;) {
		if (p[i] == PLOTTER_PATH_MOVE) {
			cairo_move_to(cr, p[i + 1], p[i + 2]);
			i += 3;
		} else if (p[i] == PLOTTER_PATH_CLOSE) {
			cairo_close_path(cr);
			i++;
		} else if (p[i] == PLOTTER_PATH_LINE) {
			cairo_line_to(cr, p[i + 1], p[i + 2]);
			i += 3;
		} else if (p[i] == PLOTTER_PATH_BEZIER) {
			cairo_curve_to(cr, p[i + 1], p[i + 2], p[i + 3], p[i + 4], p[i + 5], p[i + 6]);
			i += 7;
		} else {
			cairo_new_path(cr);
			cairo_set_matrix(cr, &old);
			return NSERROR_INVALID;
		}
	}
	/* the path in the transform's space, the pen in the page's */
	cairo_set_matrix(cr, &old);
	width(cr, style->stroke_width);
	cairo_set_dash(cr, NULL, 0, 0);
	if (style->fill_colour != NS_TRANSPARENT) {
		ot_set_colour(cr, style->fill_colour);
		if (style->stroke_colour != NS_TRANSPARENT) {
			cairo_fill_preserve(cr);
			ot_set_colour(cr, style->stroke_colour);
			cairo_stroke(cr);
		} else {
			cairo_fill(cr);
		}
	} else if (style->stroke_colour != NS_TRANSPARENT) {
		ot_set_colour(cr, style->stroke_colour);
		cairo_stroke(cr);
	} else {
		cairo_new_path(cr);
	}
	return NSERROR_OK;
}

static nserror ot_bitmap(const struct redraw_context *ctx, struct bitmap *bitmap, int x, int y, int w, int h,
			 colour bg, bitmap_flags_t flags)
{
	cairo_t *cr = CR(ctx);
	bool rx = (flags & BITMAPF_REPEAT_X) != 0, ry = (flags & BITMAPF_REPEAT_Y) != 0;
	struct rect area = clip_now;
	int iw, ih;

	(void)bg;
	if (w <= 0 || h <= 0 || bitmap == NULL)
		return NSERROR_OK;
	/* what to fill: the clip, or the image's own place when it does not repeat */
	if (!rx) {
		area.x0 = max(area.x0, x);
		area.x1 = min(area.x1, x + w);
	}
	if (!ry) {
		area.y0 = max(area.y0, y);
		area.y1 = min(area.y1, y + h);
	}
	if (area.x1 <= area.x0 || area.y1 <= area.y0)
		return NSERROR_OK;
	iw = cairo_image_surface_get_width(bitmap->surface);
	ih = cairo_image_surface_get_height(bitmap->surface);
	cairo_save(cr);
	cairo_new_path(cr);
	cairo_rectangle(cr, area.x0, area.y0, area.x1 - area.x0, area.y1 - area.y0);
	cairo_clip(cr);
	cairo_translate(cr, x, y);
	if (iw != w || ih != h)
		cairo_scale(cr, (double)w / iw, (double)h / ih);
	cairo_set_source_surface(cr, bitmap->surface, 0, 0);
	if (rx || ry)
		cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
	else
		cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
	if (iw != w || ih != h)
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
	cairo_paint(cr);
	cairo_restore(cr);
	return NSERROR_OK;
}

static nserror ot_text(const struct redraw_context *ctx, const struct plot_font_style *fstyle, int x, int y,
		       const char *text, size_t length)
{
	return ot_font_paint(CR(ctx), x, y, text, length, fstyle);
}

void ot_plot_caret(cairo_t *cr, int x, int y, int h)
{
	cairo_set_dash(cr, NULL, 0, 0);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_set_line_width(cr, 1);
	cairo_new_path(cr);
	cairo_move_to(cr, x + 0.5, y);
	cairo_line_to(cr, x + 0.5, y + h - 1);
	cairo_stroke(cr);
}

const struct plotter_table ot_plotters = {
	.clip = ot_clip,
	.arc = ot_arc,
	.disc = ot_disc,
	.line = ot_line,
	.rectangle = ot_rectangle,
	.polygon = ot_polygon,
	.path = ot_path,
	.bitmap = ot_bitmap,
	.text = ot_text,
	.option_knockout = true,
};
