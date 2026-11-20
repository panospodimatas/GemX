/*
 * font.c - NetSurf's embedding: text, measured and drawn (the layout table)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The faces are C:\SYSTEM\FONTS's, the VDI's own: Noto Sans for
 * sans-serif, serif and the rest, Fira Code for monospace, each in a
 * regular and a bold; italic is the face slanted by cairo's matrix.
 * A character the face lacks comes from GNU Unifont (UNIFONT.OTF).
 * A font is a FreeType face at a size in pixels -- CSS points at
 * NetSurf's 96 dpi -- as cairo's scaled font.  Every character's
 * advance is cairo's, kept in the font's table once asked, and the
 * text is drawn glyph by glyph at the very places these advances
 * give, so that what NetSurf's layout measured is what is drawn.
 * No kerning, no shaping beyond that (no HarfBuzz in the bare-metal edition).
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <cairo.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H

#include "utils/utils.h"
#include "utils/log.h"
#include "utils/nsoption.h"
#include "utils/utf8.h"
#include "netsurf/layout.h"
#include "netsurf/plot_style.h"
#include "netsurf/browser.h"

#include "ot.h"

#include <fontconfig/fontconfig.h>

#define FACE_SANS 0
#define FACE_MONO 1

/* NetBSD edition (N8c, D19): the faces by fontconfig, as Pango finds them -- the bare-metal edition read C:\SYSTEM\FONTS's files */
static const char *const face_families[2] = { "Noto Sans", "Fira Code" };

static FT_Library ft;
static FT_Face faces[2][2];		/* [family][bold] */
static cairo_font_face_t *cfaces[2][2];
static FT_Face uni;			/* the fallback */
static cairo_font_face_t *cuni;
static bool font_ready;

/* a character's glyph: which face (0 the font's, 1 the fallback), its index, its advance */
struct glyph {
	uint32_t cp;
	uint32_t index;
	float advance;
	uint8_t fallback;
	uint8_t used;
};

#define GLYPHS 512			/* each font's table: a power of two */

struct ot_font {
	int family, bold, italic, px;
	cairo_scaled_font_t *main, *fallback;
	FT_Face face;
	struct glyph glyphs[GLYPHS];
	double ascent, descent;
};

#define FONTS 48
static struct ot_font *fonts[FONTS];
static int nfonts, next_out;

static FT_Face load_face(const char *family, int bold)
{
	FT_Face f = NULL;
	FcPattern *pat = FcPatternCreate(), *match = NULL;
	FcResult result = FcResultNoMatch;
	FcChar8 *path = NULL;
	int index = 0;

	if (pat == NULL)
		return NULL;
	FcPatternAddString(pat, FC_FAMILY, (const FcChar8 *)family);
	FcPatternAddInteger(pat, FC_WEIGHT, bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
	FcConfigSubstitute(NULL, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	match = FcFontMatch(NULL, pat, &result);
	FcPatternDestroy(pat);
	if (match == NULL || FcPatternGetString(match, FC_FILE, 0, &path) != FcResultMatch ||
	    (FcPatternGetInteger(match, FC_INDEX, 0, &index), FT_New_Face(ft, (const char *)path, index, &f) != 0)) {
		NSLOG(netsurf, ERROR, "font %s%s: not loaded", family, bold ? " bold" : "");
		if (match != NULL)
			FcPatternDestroy(match);
		return NULL;
	}
	FcPatternDestroy(match);
	FT_Select_Charmap(f, FT_ENCODING_UNICODE);
	return f;
}

static bool font_init(void)
{
	int fam, b;

	if (font_ready)
		return true;
	if (FT_Init_FreeType(&ft) != 0)
		return false;
	for (fam = 0; fam < 2; fam++)
		for (b = 0; b < 2; b++) {
			faces[fam][b] = load_face(face_families[fam], b);
			if (faces[fam][b] == NULL && b == 1)
				faces[fam][b] = faces[fam][0];		/* no bold: the regular */
			if (faces[fam][b] == NULL && fam == 1)
				faces[fam][b] = faces[0][b];		/* no monospace: the sans */
			if (faces[fam][b] == NULL)
				return false;
			cfaces[fam][b] = cairo_ft_font_face_create_for_ft_face(faces[fam][b], 0);
			if (b == 1 && faces[fam][1] == faces[fam][0])	/* a bold made of the regular */
				cairo_ft_font_face_set_synthesize(cfaces[fam][1], CAIRO_FT_SYNTHESIZE_BOLD);
		}
	uni = load_face("Unifont", 0);
	cuni = uni ? cairo_ft_font_face_create_for_ft_face(uni, 0) : NULL;
	font_ready = true;
	return true;
}

static cairo_scaled_font_t *scaled(cairo_font_face_t *face, int px, int italic)
{
	cairo_matrix_t fm, ctm;
	cairo_font_options_t *o = cairo_font_options_create();
	cairo_scaled_font_t *sf;

	cairo_matrix_init_scale(&fm, px, px);
	if (italic) {
		cairo_matrix_t skew;

		cairo_matrix_init(&skew, 1, 0, -0.2, 1, 0, 0);	/* the top leaning right */
		cairo_matrix_multiply(&fm, &skew, &fm);
	}
	cairo_matrix_init_identity(&ctm);
	cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_ON);
	cairo_font_options_set_antialias(o, CAIRO_ANTIALIAS_GRAY);
	sf = cairo_scaled_font_create(face, &fm, &ctm, o);
	cairo_font_options_destroy(o);
	return sf;
}

/* the font for a style: made once, kept (the oldest goes when the list is full) */
static struct ot_font *font_for(const plot_font_style_t *fs)
{
	int family = fs->family == PLOT_FONT_FAMILY_MONOSPACE ? FACE_MONO : FACE_SANS;
	int bold = fs->weight >= 600;
	int italic = (fs->flags & (FONTF_ITALIC | FONTF_OBLIQUE)) != 0;
	int px = (int)(((int64_t)fs->size * browser_get_dpi() + 36 * PLOT_STYLE_SCALE) / (72 * PLOT_STYLE_SCALE));
	struct ot_font *f;
	cairo_font_extents_t fe;
	int i;

	if (!font_init())
		return NULL;
	if (px < 1)
		px = 1;
	for (i = 0; i < nfonts; i++) {
		f = fonts[i];
		if (f->family == family && f->bold == bold && f->italic == italic && f->px == px)
			return f;
	}
	f = calloc(1, sizeof(*f));
	if (f == NULL)
		return NULL;
	f->family = family;
	f->bold = bold;
	f->italic = italic;
	f->px = px;
	f->face = faces[family][bold];
	f->main = scaled(cfaces[family][bold], px, italic);
	f->fallback = cuni ? scaled(cuni, px, italic) : NULL;
	cairo_scaled_font_extents(f->main, &fe);
	f->ascent = fe.ascent;
	f->descent = fe.descent;
	if (nfonts < FONTS) {
		fonts[nfonts++] = f;
	} else {
		struct ot_font *old = fonts[next_out];

		cairo_scaled_font_destroy(old->main);
		if (old->fallback)
			cairo_scaled_font_destroy(old->fallback);
		free(old);
		fonts[next_out] = f;
		next_out = (next_out + 1) % FONTS;
	}
	return f;
}

/* a character's glyph in a font */
static const struct glyph *glyph_of(struct ot_font *f, uint32_t cp)
{
	uint32_t h = (cp * 2654435761u) & (GLYPHS - 1);
	struct glyph *g = &f->glyphs[h];
	cairo_glyph_t cg = { 0, 0, 0 };
	cairo_text_extents_t te;
	FT_UInt idx;

	if (g->used && g->cp == cp)
		return g;
	/* one way in, the last one kept: the table is a cache, not a set */
	idx = FT_Get_Char_Index(f->face, cp);
	g->cp = cp;
	g->used = 1;
	g->fallback = 0;
	if (idx == 0 && cp >= 0x20 && uni != NULL && f->fallback != NULL) {
		FT_UInt u = FT_Get_Char_Index(uni, cp);

		if (u != 0) {
			idx = u;
			g->fallback = 1;
		}
	}
	g->index = idx;
	cg.index = idx;
	cairo_scaled_font_glyph_extents(g->fallback ? f->fallback : f->main, &cg, 1, &te);
	g->advance = (float)te.x_advance;
	return g;
}

static uint32_t next_char(const char *s, size_t len, size_t *i)
{
	uint32_t cp = utf8_to_ucs4(s + *i, len - *i);

	*i = utf8_next(s, len, *i);
	if (cp == 0xA0)
		cp = ' ';			/* no-break space: drawn as a space */
	return cp;
}

static nserror ot_font_width(const plot_font_style_t *fs, const char *s, size_t len, int *width)
{
	struct ot_font *f = font_for(fs);
	double x = 0;
	size_t i = 0;

	if (f == NULL) {
		*width = (int)len * 8;
		return NSERROR_OK;
	}
	while (i < len)
		x += glyph_of(f, next_char(s, len, &i))->advance;
	*width = (int)lround(x);
	return NSERROR_OK;
}

static nserror ot_font_position(const plot_font_style_t *fs, const char *s, size_t len, int x,
				size_t *char_offset, int *actual_x)
{
	struct ot_font *f = font_for(fs);
	double cur = 0, prev = 0;
	size_t i = 0, at = 0;

	if (f == NULL) {
		*char_offset = (size_t)x / 8 < len ? (size_t)x / 8 : len;
		*actual_x = (int)*char_offset * 8;
		return NSERROR_OK;
	}
	while (i < len) {
		size_t start = i;

		prev = cur;
		cur += glyph_of(f, next_char(s, len, &i))->advance;
		if (cur > x) {
			/* the nearer of this character's two edges */
			if (x - prev <= cur - x) {
				*char_offset = start;
				*actual_x = (int)lround(prev);
			} else {
				*char_offset = i;
				*actual_x = (int)lround(cur);
			}
			return NSERROR_OK;
		}
		at = i;
	}
	*char_offset = at;
	*actual_x = (int)lround(cur);
	return NSERROR_OK;
}

static nserror ot_font_split(const plot_font_style_t *fs, const char *s, size_t len, int x,
			     size_t *char_offset, int *actual_x)
{
	struct ot_font *f = font_for(fs);
	double cur = 0, space_x = 0;
	size_t i = 0, space = 0;

	if (f == NULL) {
		*char_offset = len;
		*actual_x = (int)len * 8;
		return NSERROR_OK;
	}
	while (i < len) {
		size_t start = i;
		uint32_t cp = next_char(s, len, &i);

		if (cp == ' ' && s[start] == ' ') {
			space = start;
			space_x = cur;
		}
		cur += glyph_of(f, cp)->advance;
		if (cur > x && space != 0) {
			/* past the width, and a space was met: split at the last one */
			*char_offset = space;
			*actual_x = (int)lround(space_x);
			return NSERROR_OK;
		}
	}
	*char_offset = len;
	*actual_x = (int)lround(cur);
	return NSERROR_OK;
}

struct gui_layout_table ot_layout_table = {
	.width = ot_font_width,
	.position = ot_font_position,
	.split = ot_font_split,
};

/* draws the text with its baseline's left end at (x, y), in the style's colour */
nserror ot_font_paint(cairo_t *cr, int x, int y, const char *s, size_t len, const plot_font_style_t *fs)
{
	struct ot_font *f = font_for(fs);
	cairo_glyph_t run[128];
	double pen = x;
	int n = 0, fb = -1;
	size_t i = 0;

	if (f == NULL || len == 0)
		return NSERROR_OK;
	ot_set_colour(cr, fs->foreground);
	while (i < len) {
		const struct glyph *g = glyph_of(f, next_char(s, len, &i));

		if (n == (int)(sizeof(run) / sizeof(run[0])) || (n > 0 && g->fallback != fb)) {
			cairo_set_scaled_font(cr, fb ? f->fallback : f->main);
			cairo_show_glyphs(cr, run, n);
			n = 0;
		}
		fb = g->fallback;
		run[n].index = g->index;
		run[n].x = pen;
		run[n].y = y;
		n++;
		pen += g->advance;
	}
	if (n > 0) {
		cairo_set_scaled_font(cr, fb ? f->fallback : f->main);
		cairo_show_glyphs(cr, run, n);
	}
	return NSERROR_OK;
}

void ot_font_fini(void)
{
	int i;

	for (i = 0; i < nfonts; i++) {
		cairo_scaled_font_destroy(fonts[i]->main);
		if (fonts[i]->fallback)
			cairo_scaled_font_destroy(fonts[i]->fallback);
		free(fonts[i]);
	}
	nfonts = next_out = 0;
}
