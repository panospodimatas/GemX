/* textt.c - text on GemX (X4; the NetBSD edition's N7b test, its fontconfig and HarfBuzz part): the lib0
 * gate's checks of fontconfig, HarfBuzz and cairo's FreeType fonts together
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each check prints "TEXTT ok: ..." or "TEXTT FAIL: ..."; it ends with "TEXTT done, N failed"
 * and that count as its status:
 *   - fontconfig: "Noto Sans" found in /System/Fonts (D26), its name matched in any case;
 *   - HarfBuzz: a Greek word shaped with that font, every glyph a letter;
 *   - the shaped glyphs drawn by cairo through cairo-ft and fontconfig's pattern: ink where they
 *     are.  (Pango and gdk-pixbuf come with GTK, X6.)
 */
#include <cairo.h>
#include <cairo-ft.h>
#include <fontconfig/fontconfig.h>
#include <hb.h>
#include <stdio.h>
#include <string.h>

static int failed;

static void check(int ok, const char *what)
{
	printf("TEXTT %s: %s\n", ok ? "ok" : "FAIL", what);
	fflush(stdout);
	if (!ok)
		failed++;
}

int main(void)
{
	char what[300];
	FcResult res;
	FcChar8 *file = NULL, *family = NULL;

	/* fontconfig: the name in another case still finds the face (D27) */
	FcInit();
	FcPattern *pat = FcNameParse((const FcChar8 *)"noto sans");
	FcConfigSubstitute(NULL, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	FcPattern *match = FcFontMatch(NULL, pat, &res);
	if (match) {
		FcPatternGetString(match, FC_FILE, 0, &file);
		FcPatternGetString(match, FC_FAMILY, 0, &family);
	}
	snprintf(what, sizeof(what), "fontconfig %d: noto sans is %s (%s)", FcGetVersion(), file ? (char *)file : "-",
		 family ? (char *)family : "-");
	check(file && !strncmp((char *)file, "/System/Fonts/", 14) && family && !strcmp((char *)family, "Noto Sans"), what);

	/* HarfBuzz */
	hb_blob_t *blob = file ? hb_blob_create_from_file((const char *)file) : hb_blob_get_empty();
	hb_face_t *face = hb_face_create(blob, 0);
	hb_font_t *font = hb_font_create(face);
	hb_buffer_t *buf = hb_buffer_create();
	unsigned n = 0;

	hb_font_set_scale(font, 24 * 64, 24 * 64);
	hb_buffer_add_utf8(buf, "\xce\x93\xce\xb5\xce\xb9\xce\xb1", -1, 0, -1);	/* "Γεια" */
	hb_buffer_guess_segment_properties(buf);
	hb_shape(font, buf, NULL, 0);
	hb_glyph_info_t *gi = hb_buffer_get_glyph_infos(buf, &n);
	hb_glyph_position_t *gp = hb_buffer_get_glyph_positions(buf, NULL);
	int all = n == 4;
	for (unsigned k = 0; k < n; k++)
		all &= gi[k].codepoint != 0;
	snprintf(what, sizeof(what), "HarfBuzz %s: a Greek word shaped, %u glyphs, none missing", hb_version_string(), n);
	check(all && hb_buffer_get_script(buf) == HB_SCRIPT_GREEK, what);

	/* those glyphs drawn by cairo with the face fontconfig chose */
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 160, 40);
	cairo_t *cr = cairo_create(s);
	cairo_font_face_t *cff = match ? cairo_ft_font_face_create_for_pattern(match) : NULL;
	cairo_glyph_t glyphs[16];
	double x = 4;
	long ink = 0;

	cairo_set_source_rgb(cr, 1, 1, 1);
	cairo_paint(cr);
	cairo_set_source_rgb(cr, 0, 0, 0);
	if (cff) {
		cairo_set_font_face(cr, cff);
		cairo_set_font_size(cr, 24);
	}
	for (unsigned k = 0; k < n && k < 16; k++) {
		glyphs[k].index = gi[k].codepoint;
		glyphs[k].x = x + gp[k].x_offset / 64.0;
		glyphs[k].y = 30 - gp[k].y_offset / 64.0;
		x += gp[k].x_advance / 64.0;
	}
	cairo_show_glyphs(cr, glyphs, n < 16 ? (int)n : 16);
	cairo_surface_flush(s);
	unsigned char *px = cairo_image_surface_get_data(s);
	int stride = cairo_image_surface_get_stride(s);
	for (int y = 0; y < 40; y++)
		for (int xx = 0; xx < 160; xx++)
			ink += px[y * stride + xx * 4 + 1] < 128;
	snprintf(what, sizeof(what), "cairo-ft: the shaped glyphs drawn with fontconfig's face (%.0f px wide, %ld dark pixels)",
		 x - 4, ink);
	check(cff && cairo_status(cr) == CAIRO_STATUS_SUCCESS && x - 4 > 30 && x - 4 < 120 && ink > 50, what);

	if (cff)
		cairo_font_face_destroy(cff);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
	hb_buffer_destroy(buf);
	hb_font_destroy(font);
	hb_face_destroy(face);
	hb_blob_destroy(blob);
	if (match)
		FcPatternDestroy(match);
	FcPatternDestroy(pat);
	printf("TEXTT done, %d failed\n", failed);
	return failed;
}
