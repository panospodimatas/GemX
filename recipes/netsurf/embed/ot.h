/*
 * ot.h - NetSurf's embedding (the NetBSD edition's N8c; the bare-metal edition's frontend): what its files share
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#ifndef NETSURF_GEMX_OT_H
#define NETSURF_GEMX_OT_H

#include <stddef.h>
#include <cairo.h>
#include "utils/errors.h"
#include "netsurf/types.h"
#include "netsurf/plot_style.h"

struct gui_layout_table;
struct gui_bitmap_table;
struct gui_misc_table;
struct gui_fetch_table;
struct gui_file_table;
struct gui_window_table;
struct gui_clipboard_table;
struct plotter_table;

/* a NetSurf colour (0xBBGGRR) as cairo's source */
static inline void ot_set_colour(cairo_t *cr, colour c)
{
	cairo_set_source_rgb(cr, (c & 0xff) / 255.0, ((c >> 8) & 0xff) / 255.0, ((c >> 16) & 0xff) / 255.0);
}

/* font.c */
extern struct gui_layout_table ot_layout_table;
nserror ot_font_paint(cairo_t *cr, int x, int y, const char *s, size_t len, const plot_font_style_t *fs);
void ot_font_fini(void);

/* bitmap.c: a bitmap is a cairo image surface, ARGB32 premultiplied */
struct bitmap {
	cairo_surface_t *surface;
	bool opaque;
};
extern struct gui_bitmap_table ot_bitmap_table;

/* plot.c: the context's priv is the cairo_t */
extern const struct plotter_table ot_plotters;
void ot_plot_caret(cairo_t *cr, int x, int y, int h);

/* schedule.c */
nserror ot_schedule(int t, void (*callback)(void *p), void *p);
int ot_schedule_run(void);		/* ms to the next one, -1 none */

/* files.c: mime types, resources (file: addresses: the core's POSIX table) */
extern struct gui_fetch_table ot_fetch_table;
extern char ot_resources[256];		/* "/System/share/netsurf/" */
extern char ot_home[256];			/* "$HOME/.config/netsurf/" */

#endif
