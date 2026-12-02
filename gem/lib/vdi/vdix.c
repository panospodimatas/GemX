/* vdix.c - the VDI's other dialects: NVDI 5's colours, colour tables and bitmaps, MATRIX's true colour,
 * EdDI's off-screen bitmaps, NVDI's Bezier curves, NVDI's and SpeedoGDOS's font calls, GEM/3's, PC-GEM's,
 * GDOS's and the printers' escapes (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each call two ways, as the rest of the VDI: its C binding (a program recompiled for GemX) fills a
 * parameter block and calls vdi(); vdi_call gives the opcodes it does not answer itself to vdix(), the
 * escapes vdi_escape does not to vdix_escape (GEM68's Atari programs, a binding's arrays).  A pointer in
 * the block is four words at contrl[7] (the second at contrl[11]), as the VDI's own MFDBs.
 *
 * Colours: NVDI 5's COLOR_RGB guns are 0-65535, MATRIX's 0-1000; set on an attribute (text, fill, line,
 * marker, raster), the colour is the workstation's own direct pen (vdi_int.h's VDI_XPEN), which the
 * attribute's index colour calls take back.  The screen's pixels are xRGB, 32 bits: v_color2value's
 * value.  Fonts: the workstation's FreeType face (vditext.c) answers kerning, advances, outlines (its
 * curves as NVDI's Bezier points) and glyph indexes; its caches are FreeType's own (the cache calls
 * answer and keep nothing).
 */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <sound.h>
#include "vdi_int.h"

/* ---- a parameter block's pointers and longs ------------------------------------------------------------- */

/* a big-endian word and long (Speedo's headers are) */
static void be16(uint8_t *p, int v)
{
	p[0] = (uint8_t)(v >> 8), p[1] = (uint8_t)v;
}

static void be32(uint8_t *p, long v)
{
	p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static void *ptr_at(const short *c)
{
	uint64_t a = (uint16_t)c[0] | (uint64_t)(uint16_t)c[1] << 16 | (uint64_t)(uint16_t)c[2] << 32 |
		     (uint64_t)(uint16_t)c[3] << 48;
	return (void *)(uintptr_t)a;
}

static void ptr_put(short *c, const void *p)
{
	uint64_t a = (uint64_t)(uintptr_t)p;
	c[0] = (short)a, c[1] = (short)(a >> 16), c[2] = (short)(a >> 32), c[3] = (short)(a >> 48);
}

static long long_at(const short *w)
{
	return (long)(int32_t)((uint32_t)(uint16_t)w[0] << 16 | (uint16_t)w[1]);
}

static void long_put(short *w, long v)
{
	w[0] = (short)((unsigned long)v >> 16), w[1] = (short)v;
}

static short gun(unsigned v16)		/* 0-65535 as 0-1000 */
{
	return (short)((v16 * 1000UL + 32767) / 65535);
}

static unsigned short gun16(short v)	/* 0-1000 as 0-65535 */
{
	return (unsigned short)(v < 0 ? 0 : v > 1000 ? 65535 : (v * 65535L + 500) / 1000);
}

/* an entry (four words at e: reserved, red, green, blue) as a pen's levels, and back */
static void entry_in(const short *e, short out[3])
{
	out[0] = gun((uint16_t)e[1]), out[1] = gun((uint16_t)e[2]), out[2] = gun((uint16_t)e[3]);
}

static void entry_out(const short in[3], short *e)
{
	e[0] = 0, e[1] = (short)gun16(in[0]), e[2] = (short)gun16(in[1]), e[3] = (short)gun16(in[2]);
}

/* ---- NVDI 5's colours by attribute ------------------------------------------------------------------------ */

static short *attr_pen(struct ws *w, int kind)
{
	static short raster[2];
	switch (kind) {
	case 0: return &w->t_color;
	case 1: return &w->f_color;
	case 2: return &w->l_color;
	case 3: return &w->m_color;
	default: return &raster[0];
	}
}

/* fg (bg = 0) or bg (1) of attribute kind 0-4 set to levels */
static void set_xcolor(struct ws *w, int kind, int bg, const short lv[3])
{
	int k = kind + 5 * bg;
	memcpy(w->xpen[k], lv, sizeof(w->xpen[k]));
	if (!bg && kind < 4)
		*attr_pen(w, kind) = (short)VDI_XPEN(k);
}

static void get_xcolor(struct ws *w, int kind, int bg, short lv[3])
{
	short pen = bg ? (short)VDI_XPEN(5 + kind) : kind < 4 ? *attr_pen(w, kind) : (short)VDI_XPEN(kind);
	if (bg && !w->xpen[5 + kind][0] && !w->xpen[5 + kind][1] && !w->xpen[5 + kind][2])
		pen = WHITE;			/* a background never set: white */
	memcpy(lv, vdi_ws_rgb(w, pen), 3 * sizeof(short));
}

static uint32_t value_of(const short lv[3])
{
	return vdi_level_byte(lv[0]) << 16 | vdi_level_byte(lv[1]) << 8 | vdi_level_byte(lv[2]);
}

/* ---- Bezier curves: NVDI's points and flags as cairo's path ------------------------------------------------ */

static int bez_quality = 100, bez_on;

static int bez_flag(const short *in, int i)
{
	return (i & 1 ? in[i / 2] : in[i / 2] >> 8) & 0xff;
}

static void bez_path(struct ws *w, const short *pt, const short *in, int n, short *io, short *po, short *c)
{
	cairo_t *cr = w->cr;
	int moves = 0, pts = 0;
	double x1 = 1e9, y1 = 1e9, x2 = -1e9, y2 = -1e9;

	cairo_new_path(cr);
	for (int i = 0; i < n; i++) {
		int f = bez_flag(in, i);
		double x = pt[2 * i] + 0.5, y = pt[2 * i + 1] + 0.5;
		x1 = fmin(x1, x), y1 = fmin(y1, y), x2 = fmax(x2, x), y2 = fmax(y2, y);
		if (i == 0 || (f & 2)) {
			cairo_move_to(cr, x, y);
			moves++;
		} else
			cairo_line_to(cr, x, y);
		if ((f & 1) && i + 3 < n) {		/* a curve: this point, two controls, its end */
			cairo_curve_to(cr, pt[2 * i + 2] + 0.5, pt[2 * i + 3] + 0.5, pt[2 * i + 4] + 0.5,
				       pt[2 * i + 5] + 0.5, pt[2 * i + 6] + 0.5, pt[2 * i + 7] + 0.5);
			for (int k = 1; k <= 3; k++) {
				x1 = fmin(x1, pt[2 * (i + k)]), y1 = fmin(y1, pt[2 * (i + k) + 1]);
				x2 = fmax(x2, pt[2 * (i + k)]), y2 = fmax(y2, pt[2 * (i + k) + 1]);
			}
			i += 3;
			pts += 3 * bez_quality / 10;
		}
		pts++;
	}
	io[0] = (short)pts, io[1] = (short)moves;
	c[4] = 2;
	po[0] = (short)x1, po[1] = (short)y1, po[2] = (short)x2, po[3] = (short)y2;
	c[2] = 2;
}

/* ---- GEM's bit image files (.IMG): v_bit_image ------------------------------------------------------------ */

/* the file's pixels as pen indexes, w by h; NULL a file it is not */
static uint8_t *img_load(const char *path, int *pw, int *ph)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = n > 16 ? malloc((size_t)n) : NULL;
	if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) {
		fclose(f);
		free(b);
		return NULL;
	}
	fclose(f);
#define W(k) ((int)(b[2 * (k)] << 8 | b[2 * (k) + 1]))
	int hlen = W(1) * 2, planes = W(2), patlen = W(3), w = W(6), h = W(7);
	if (planes < 1 || planes > 8 || w < 1 || h < 1 || hlen >= n) {
		free(b);
		return NULL;
	}
	int bpl = (w + 7) / 8;
	uint8_t *line = calloc((size_t)bpl * planes, 1), *out = calloc((size_t)w * h, 1);
	long p = hlen;
	int y = 0;
	while (out && line && y < h && p < n) {
		int rep = 1;
		if (p + 3 < n && b[p] == 0 && b[p + 1] == 0 && b[p + 2] == 0xff) {	/* a scan line repeated */
			rep = b[p + 3];
			p += 4;
		}
		for (int pl = 0; pl < planes; pl++) {
			uint8_t *d = line + (size_t)pl * bpl;
			int x = 0;
			while (x < bpl && p < n) {
				uint8_t c = b[p++];
				if (c == 0) {			/* a pattern run */
					int cnt = b[p++];
					for (int k = 0; k < cnt; k++)
						for (int j = 0; j < patlen && x < bpl; j++)
							d[x++] = b[p + j];
					p += patlen;
				} else if (c == 0x80) {		/* a bit string */
					int cnt = b[p++];
					for (int k = 0; k < cnt && x < bpl; k++)
						d[x++] = b[p++];
				} else {			/* a solid run */
					int cnt = c & 0x7f;
					for (int k = 0; k < cnt && x < bpl; k++)
						d[x++] = c & 0x80 ? 0xff : 0;
				}
			}
		}
		for (int r = 0; r < rep && y < h; r++, y++)
			for (int x = 0; x < w; x++) {
				int v = 0;
				for (int pl = 0; pl < planes; pl++)
					v |= ((line[(size_t)pl * bpl + x / 8] >> (7 - (x & 7))) & 1) << pl;
				out[(size_t)y * w + x] = (uint8_t)(planes == 1 ? (v ? BLACK : WHITE) : v);
			}
	}
#undef W
	free(b);
	free(line);
	*pw = w, *ph = h;
	return out;
}

static void bit_image(struct ws *w, const char *path, const short *xy)
{
	int iw, ih;
	uint8_t *px = img_load(path, &iw, &ih);
	if (!px)
		return;
	int x1 = xy[0] < xy[2] ? xy[0] : xy[2], y1 = xy[1] < xy[3] ? xy[1] : xy[3];
	int dw = abs(xy[2] - xy[0]) + 1, dh = abs(xy[3] - xy[1]) + 1;
	for (int y = 0; y < dh; y++)
		for (int x = 0; x < dw; x++) {
			int sx = x * iw / dw, sy = y * ih / dh;
			vdi_source_pen(w, px[(size_t)sy * iw + sx]);
			cairo_rectangle(w->cr, x1 + x, y1 + y, 1, 1);
			cairo_fill(w->cr);
		}
	free(px);
	vdi_flush(w);
}

/* ---- PC-GEM's v_sound: a square wave, frequency Hz for duration ticks (18.2 a second) --------------------- */

static int muted;

struct tone { int freq, ms; };

static void *tone_thread(void *a)
{
	struct tone t = *(struct tone *)a;
	free(a);
	int s = snd_open(48000, 1, 16);
	if (s < 0)
		return NULL;
	int n = 48000 * t.ms / 1000, half = t.freq > 0 ? 24000 / t.freq : 0;
	int16_t buf[4800];
	for (int i = 0; i < n; ) {
		int k = 0;
		for (; k < 4800 && i < n; k++, i++)
			buf[k] = (int16_t)(half && (i / half) % 2 ? 6000 : -6000);
		snd_write(s, buf, (size_t)k * 2);
	}
	snd_drain(s);
	snd_close(s);
	return NULL;
}

static void sound(int freq, int ticks)
{
	pthread_t th;
	struct tone *t = malloc(sizeof(*t));
	if (!t || muted || freq <= 0 || ticks <= 0) {
		free(t);
		return;
	}
	t->freq = freq, t->ms = ticks * 1000 / 18;
	if (pthread_create(&th, NULL, tone_thread, t))
		free(t);
	else
		pthread_detach(th);
}

/* ---- the escapes vdi_escape does not answer ---------------------------------------------------------------- */

static short orient, copies = 1, tray_in, tray_out, page_id, gray_over = -1, calib, pat_angle;
static long halftone[3];

static const struct { const char *name; long w, h; } pages[] = {	/* tenths of a millimetre... in points */
	{ "A4", 595, 842 }, { "A5", 420, 595 }, { "A3", 842, 1191 }, { "Letter", 612, 792 },
	{ "Legal", 612, 1008 }, { "B5", 499, 709 },
};

static void str_out(short *io, const char *s, short *c)
{
	int n = 0;
	for (; s[n] && n < 120; n++)
		io[n] = (unsigned char)s[n];
	io[n] = 0;
	c[4] = (short)(n + 1);
}

static void str_in(const short *in, int n, char *out, size_t cap)
{
	size_t k = 0;
	for (int i = 0; i < n && in[i] && k + 1 < cap; i++)
		out[k++] = (char)in[i];
	out[k] = 0;
}

void vdix_escape(struct ws *w, short sub, short *c, short *in, short *pt, short *io, short *po)
{
	char s[256];
	(void)po;
	switch (sub) {
	case 21:				/* v_output_window: the screen's is shown already */
	case 22:				/* v_clear_disp_list */
		break;
	case 23:				/* v_bit_image(aspect, xs, ys, ha, va; name; xy) */
		str_in(in + 5, c[3] - 5, s, sizeof(s));
		bit_image(w, s, pt);
		break;
	case 24:				/* vq_scan: no slices on a screen */
		memset(io, 0, 5 * sizeof(short));
		c[4] = 5;
		break;
	case 25:				/* v_alpha_text: at the alpha cursor, as v_curtext */
		vdi_escape(w, 12, c, in, pt, io, po);
		break;
	case 27:				/* v_orient */
		if (in[0] >= 0)
			orient = in[0];
		io[0] = orient, c[4] = 1;
		break;
	case 28:				/* v_copies */
		if (in[0] > 0)
			copies = in[0];
		io[0] = copies, c[4] = 1;
		break;
	case 29:				/* v_tray(input, output) */
		tray_in = in[0], tray_out = in[1];
		io[0] = tray_in, io[1] = tray_out, c[4] = 2;
		break;
	case 32:				/* v_ps_halftone(index, angle, frequency) */
		halftone[0] = in[0], halftone[1] = in[1], halftone[2] = in[2];
		io[0] = in[0], c[4] = 1;
		break;
	case 36: {				/* vq_tray_names(; input name, output name) -> the trays */
		char *a = ptr_at(c + 7), *b = ptr_at(c + 11);
		if (a) strcpy(a, "Default");
		if (b) strcpy(b, "Default");
		io[0] = tray_in, io[1] = tray_out, c[4] = 2;
		break;
	}
	case 37:				/* v_page_size(page_id) */
		if (in[0] >= 0 && in[0] < (short)(sizeof(pages) / sizeof(pages[0])))
			page_id = in[0];
		io[0] = page_id, c[4] = 1;
		break;
	case 38: {				/* vq_page_name(page_id; name) -> width, height (longs, points) */
		int k = in[0] >= 0 && in[0] < (short)(sizeof(pages) / sizeof(pages[0])) ? in[0] : 0;
		char *name = ptr_at(c + 7);
		if (name)
			strcpy(name, pages[k].name);
		io[0] = (short)k;
		long_put(io + 1, pages[k].w * 1000 / 72 * 254 / 10);	/* micrometres: points are 1/72 inch */
		long_put(io + 3, pages[k].h * 1000 / 72 * 254 / 10);
		c[4] = 5;
		break;
	}
	case 39:				/* vq_prn_scaling: no scaling (-1) */
		long_put(io, -1);
		c[4] = 2;
		break;
	case 60:				/* vs_palette (PC-GEM's CGA palettes): the pens are the palette */
		io[0] = in[0], c[4] = 1;
		break;
	case 61:				/* v_sound(frequency, duration) */
		sound(in[0], in[1]);
		break;
	case 62:				/* vs_mute(action): -1 asks, 0 on, 1 off */
		if (in[0] >= 0)
			muted = in[0] != 0;
		io[0] = (short)muted, c[4] = 1;
		break;
	case 76:				/* vs_calibrate(flag; table): no calibration */
		calib = in[0];
		io[0] = 0, c[4] = 1;
		break;
	case 77:				/* vq_calibrate */
		io[0] = calib, c[4] = 1;
		break;
	case 81:				/* vt_resolution(xres, yres): no tablet, its asked resolution */
		io[0] = in[0], io[1] = in[1], c[4] = 2;
		break;
	case 99:				/* v_bez_qual(32, 1, percent) -> its quality */
		bez_quality = in[2] < 0 ? 0 : in[2] > 100 ? 100 : in[2];
		io[0] = (short)bez_quality, c[4] = 1;
		break;
	case 101:				/* TOS's v_offset(offset); GEM/3's v_xbit_image (more words) */
		if (c[3] > 1) {
			str_in(in + 9, c[3] - 9, s, sizeof(s));
			bit_image(w, s, pt);
		}
		break;
	case 102:				/* TOS's v_fontinit(header); GEM/3's vs_bkcolor(colour) (one word) */
		if (c[3] == 1)
			w->xpen[9][0] = vdi_ws_rgb(w, vdi_clamp_pen(in[0]))[0], io[0] = in[0], c[4] = 1;
		break;
	case 2103:				/* vs_document_info(type; string): kept by no one */
		io[0] = 1, c[4] = 1;
		break;
	case 18500: {				/* GEM/3's v_setrgbi(primtype, r, g, b, i): a pen of that kind's colour */
		short lv[3] = { in[1], in[2], in[3] };
		int kind = in[0] == 1 ? 2 : in[0] == 2 ? 3 : in[0] == 3 ? 0 : 1;
		set_xcolor(w, kind, 0, lv);
		break;
	}
	case 18501: {				/* GEM/3's v_topbot(height): text sized by its cell's top and bottom */
		short tin[1] = { in[0] }, tc[16] = { 12, 1, 0, 0, 0, 0, c[6] }, pt0[2] = { 0, in[0] };
		vdi_text(w, 12, 0, tc, tin, pt0, io, po);
		c[2] = 2;
		break;
	}
	}
}

/* ---- the font calls ---------------------------------------------------------------------------------------- */

static short skew, error_mode, track_mode, pair_mode, char_map = 1, out_mode, back_map, use_fonts = 1;
static short map_table[224];

/* the face at the workstation's size: FreeType's 26.6 */
static FT_Face sized_face(struct ws *w)
{
	FT_Face f = vdi_ws_face(w);
	if (f)
		FT_Set_Pixel_Sizes(f, 0, (FT_UInt)(vdi_ws_em(w) + 0.5));
	return f;
}

/* an outline's points and NVDI's flags: lines a point each, a cubic a point, two controls, its end
 * (a conic's control raised to two cubic ones) */
struct outl { short *pts; char *flags; int n, max, ox, oy; FT_Vector last; };

static void outl_put(struct outl *o, FT_Pos x, FT_Pos y, int flag)
{
	if (o->n >= o->max)
		return;
	o->pts[2 * o->n] = (short)(o->ox + x / 64), o->pts[2 * o->n + 1] = (short)(o->oy - y / 64);
	if (o->flags)
		o->flags[o->n] = (char)flag;
	o->n++;
}

static int o_move(const FT_Vector *to, void *u) { struct outl *o = u; outl_put(o, to->x, to->y, 2); o->last = *to; return 0; }
static int o_line(const FT_Vector *to, void *u) { struct outl *o = u; outl_put(o, to->x, to->y, 0); o->last = *to; return 0; }

static int o_cubic(const FT_Vector *c1, const FT_Vector *c2, const FT_Vector *to, void *u)
{
	struct outl *o = u;
	if (o->n > 0 && o->flags)
		o->flags[o->n - 1] |= 1;		/* the curve starts at the last point */
	outl_put(o, c1->x, c1->y, 0);
	outl_put(o, c2->x, c2->y, 0);
	outl_put(o, to->x, to->y, 0);
	o->last = *to;
	return 0;
}

static int o_conic(const FT_Vector *c, const FT_Vector *to, void *u)
{
	struct outl *o = u;
	FT_Vector c1 = { o->last.x + 2 * (c->x - o->last.x) / 3, o->last.y + 2 * (c->y - o->last.y) / 3 };
	FT_Vector c2 = { to->x + 2 * (c->x - to->x) / 3, to->y + 2 * (c->y - to->y) / 3 };
	return o_cubic(&c1, &c2, to, u);
}

static int outline(struct ws *w, unsigned ch, int ox, int oy, short *pts, char *flags, int max)
{
	FT_Face f = sized_face(w);
	static const FT_Outline_Funcs fn = { o_move, o_line, o_conic, o_cubic, 0, 0 };
	struct outl o = { pts, flags, 0, max, ox, oy, { 0, 0 } };
	if (!f || !pts || FT_Load_Char(f, ch, FT_LOAD_NO_BITMAP) || f->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
		return 0;
	FT_Outline_Decompose(&f->glyph->outline, &fn, &o);
	return o.n;
}

static void font_call(struct ws *w, short op, short sub, short *c, short *in, short *pt, short *io, short *po)
{
	FT_Face f;
	char s[256];

	switch (op) {
	case 190:				/* vqt_char_index(src, src_mode, dst_mode): Unicode (1) and the font's (0) */
		f = sized_face(w);
		io[0] = (short)(f && in[1] == 1 && in[2] == 0 ? FT_Get_Char_Index(f, (FT_ULong)(uint16_t)in[0]) :
				in[1] == in[2] ? in[0] : -1);
		c[4] = 1;
		break;
	case 224:				/* vs_backmap, vs_outmode, vs_use_fonts */
		if (sub == 100) back_map = in[0], io[0] = back_map;
		else if (sub == 101) out_mode = in[0], io[0] = out_mode;
		else use_fonts = in[0], io[0] = use_fonts;
		c[4] = 1;
		break;
	case 225:				/* vqt_drv_avail: FreeType */
		io[0] = 1, c[4] = 1;
		break;
	case 226:				/* the cache's folder and files: FreeType's own, nothing kept */
		if (sub == 2) {
			char *p = ptr_at(c + 7);
			if (p)
				strcpy(p, "/System/GEM/share/fonts/cache");
		}
		io[0] = 0, c[4] = 1;
		break;
	case 229: {				/* vqt_xfntinfo(flags, id, index; info) */
		struct { long size; short format, id, index; char font_name[50], family_name[50], style_name[50];
			 char file_name1[200], file_name2[200], file_name3[200]; short pt_cnt, pt_sizes[64]; } *x = ptr_at(c + 7);
		short nin[1] = { in[2] > 0 ? in[2] : 1 }, nc[16] = { 130, 0, 0, 1, 0, 0, c[6] }, nio[40];
		vdi_text(w, 130, 0, nc, nin, pt, nio, po);
		/* NVDI's: an index 0 asks by the id (in[1]) -- Papyrus's font list, one call a font */
		for (short i = 1; in[2] <= 0 && in[1] > 0 && nio[0] != in[1] && i < 1024; i++) {
			nin[0] = i, nc[3] = 1, nio[0] = 0;
			vdi_text(w, 130, 0, nc, nin, pt, nio, po);
			if (!nio[0] && i > 1)
				break;		/* (past the last font: none of that id) */
		}
		if (x) {
			memset(x, 0, sizeof(*x));
			x->size = (long)sizeof(*x);
			x->format = 4, x->id = nio[0], x->index = nin[0];
			for (int i = 0; i < 32 && nio[1 + i]; i++)
				x->font_name[i] = x->family_name[i] = (char)nio[1 + i];
			strcpy(x->style_name, "Regular");
			/* the family and the style apart (GemX's vqt_xname, D99): "Fira Code" and "Bold", as NVDI gives
			 * them -- a program's font list a family a line, its styles beside (Papyrus) */
			short xin[1] = { nin[0] }, xc[16] = { 130, 0, 0, 1, 0, 0xAD, c[6] }, xio[103];
			memset(xio, 0, sizeof(xio));
			vdi_text(w, 130, 0xAD, xc, xin, pt, xio, po);
			if (xio[1]) {
				for (int i = 0; i < 49; i++)
					x->family_name[i] = (char)xio[1 + i];
				for (int i = 0; i < 49; i++)
					x->style_name[i] = (char)xio[50 + i];
				x->family_name[49] = x->style_name[49] = 0;
			}
			x->pt_cnt = 4, x->pt_sizes[0] = 8, x->pt_sizes[1] = 10, x->pt_sizes[2] = 12, x->pt_sizes[3] = 18;
		}
		io[0] = nio[0], c[4] = 1;
		break;
	}
	case 230:				/* vst_name(format; name) / vqt_name_and_id (100) -> id, its name */
		str_in(in + 1, c[3] - 1, s, sizeof(s));
		io[0] = sub == 100 ? vdi_font_by_name(w, s) : vdi_font_by_name(w, s);
		if (!io[0])
			io[0] = vdi_ws_font_id(w);
		str_out(io + 1, s, c);
		c[4]++;
		break;
	case 231:				/* vst_width(width): the font keeps its proportions; its cell */
	case 252:				/* vst_setsize(width) */
	case 246: {				/* vst_arbpt(points): any size */
		short tin[1] = { op == 246 ? in[0] : (short)(in[0] * 72 / 96) }, tc[16] = { 107, 0, 0, 1, 0, 0, c[6] };
		vdi_text(w, 107, 0, tc, tin, pt, io, po);
		c[2] = 2, c[4] = 1;
		break;
	}
	case 232: {				/* vqt_fontheader(; buffer, path): the current font's Speedo header */
		/* NVDI gives a font's header in Speedo's form (420 bytes, big-endian) for every vector font; programs
		 * take their measures from it (Papyrus: the em, the font's box, so its lines' spacing).  Made here from
		 * FreeType's face, its units the font's own (ORUs); no file behind it, its path empty */
		uint8_t *hd = ptr_at(c + 7);
		f = sized_face(w);
		if (hd) {
			memset(hd, 0, 420);
			if (f && FT_IS_SCALABLE(f)) {
				short space = 0;
				if (!FT_Load_Char(f, ' ', FT_LOAD_NO_SCALE))
					space = (short)f->glyph->advance.x;
				memcpy(hd, "D1.0\r\n\0\0", 8);				/* FH_FMVER */
				be32(hd + 12, 0), be16(hd + 18, 420);			/* FH_FBFSZ, FH_HEDSZ */
				snprintf((char *)hd + 24, 70, "%s %s", f->family_name ? f->family_name : "",
					 f->style_name ? f->style_name : "");		/* FH_FNTNM */
				snprintf((char *)hd + 104, 70, "GemX");		/* FH_LAYNM */
				be16(hd + 252, 224), be16(hd + 254, (int)f->num_glyphs), be16(hd + 256, 0);
				snprintf((char *)hd + 266, 32, "%s", f->family_name ? f->family_name : "");	/* FH_SFNTN */
				snprintf((char *)hd + 298, 16, "%s", f->style_name ? f->style_name : "");	/* FH_SFACN */
				be16(hd + 330, f->units_per_EM);			/* FH_ORUPM */
				be16(hd + 332, space);					/* FH_WDWTH */
				be16(hd + 334, f->units_per_EM), be16(hd + 336, f->units_per_EM / 2);	/* em, en */
				be16(hd + 338, f->units_per_EM / 5), be16(hd + 340, f->units_per_EM / 2);	/* thin, figure */
				be16(hd + 342, (int)f->bbox.xMin), be16(hd + 344, (int)f->bbox.yMin);	/* FH_FXMIN, FYMIN */
				be16(hd + 346, (int)f->bbox.xMax), be16(hd + 348, (int)f->bbox.yMax);	/* FH_FXMAX, FYMAX */
				be16(hd + 350, f->underline_position), be16(hd + 352, f->underline_thickness);
				/* the classification: italic, monospace (bit 1); the transformations (a Y offset in ORUs, X and
				 * Y scales in 1/4096): small caps, superiors, inferiors, numerators and denominators as
				 * Bitstream's fonts give them -- zero scales would draw them at no size at all */
				hd[263] = (uint8_t)((f->style_flags & FT_STYLE_FLAG_ITALIC ? 1 : 0) | (FT_IS_FIXED_WIDTH(f) ? 2 : 0));
				static const short tr[11][3] = {
					{ 0, 3277, 3277 }, { 1, 2458, 2458 }, { 1, 2458, 2458 }, { 1, 2458, 2458 },
					{ -1, 2458, 2458 }, { 1, 2458, 2458 }, { 0, 2458, 2458 }, { 1, 2867, 2867 },
					{ 0, 2867, 2867 }, { 1, 3277, 3277 }, { 0, 3277, 3277 } };
				for (int t = 0; t < 11; t++) {	/* offsets: a third of an em up, a sixth down, ... */
					int up = tr[t][0] > 0 ? f->units_per_EM / 3 : tr[t][0] < 0 ? -f->units_per_EM / 6 : 0;
					be16(hd + 354 + 6 * t, up), be16(hd + 356 + 6 * t, tr[t][1]), be16(hd + 358 + 6 * t, tr[t][2]);
				}
			}
		}
		if (ptr_at(c + 11))
			*(char *)ptr_at(c + 11) = 0;
		break;
	}
	case 241:				/* v_ftext, v_ftext_offset */
		f = sized_face(w);
		if (f && FT_IS_SCALABLE(f) && c[3] > 0) {
			/* each character where the program measured it: at the advances vqt_advance32 gives (a program
			 * lays its line out from them -- cairo's own, unhinted, made Papyrus's links wider than it
			 * measured, and at Whole page the space after each was lost: "updatesin"), or v_ftext_offset's
			 * offsets from x, y */
			int n = c[3], offs = c[1] >= 1 + n;
			long *at = malloc((size_t)n * sizeof(long)), x = 0;
			if (!at)
				goto plain;
			for (int i = 0; i < n; i++) {
				at[i] = x;
				if (!FT_Load_Char(f, (FT_ULong)(uint16_t)in[i], FT_LOAD_DEFAULT))
					x += f->glyph->advance.x;	/* 26.6, vqt_advance's */
			}
			short ha = w->t_halign;
			long shift = offs ? 0 : ha == 1 ? -x / 2 : ha == 2 ? -x : 0;
			w->t_halign = 0;
			for (int i = 0; i < n; i++) {
				short one[16] = { 8, 1, 0, 1, 0, 0, c[6] };
				short p[2] = { (short)(pt[0] + (offs ? pt[2 + 2 * i] : (short)((at[i] + shift + 32) >> 6))),
					       (short)(pt[1] + (offs ? pt[3 + 2 * i] : 0)) };
				vdi_text(w, 8, 0, one, in + i, p, io, po);
			}
			w->t_halign = ha;
			free(at);
			break;
		}
	plain:
		/* fall through: a bitmap font, v_gtext's */
	case 233: {				/* v_mono_ftext: v_gtext's */
		short tc[16] = { 8, 1, 0, c[3], 0, 0, c[6] };
		vdi_text(w, 8, 0, tc, in, pt, io, po);
		break;
	}
	case 234:				/* vqt_trackkern -> x, y (fix31): no track kerning */
		long_put(io, 0), long_put(io + 2, 0);
		c[4] = 4;
		break;
	case 235: {				/* vqt_pairkern(ch1, ch2) -> x, y (fix31): the font's kerning */
		FT_Vector k = { 0, 0 };
		f = sized_face(w);
		if (f && FT_HAS_KERNING(f))
			FT_Get_Kerning(f, FT_Get_Char_Index(f, (FT_ULong)(uint16_t)in[0]),
				       FT_Get_Char_Index(f, (FT_ULong)(uint16_t)in[1]), FT_KERNING_DEFAULT, &k);
		long_put(io, k.x * 1024), long_put(io + 2, k.y * 1024);	/* 26.6 as 16.16 */
		c[4] = 4;
		break;
	}
	case 236:				/* vst_charmap / vst_map_mode */
		if (in[0] >= 0)
			char_map = in[0];
		io[0] = char_map, c[4] = 1;
		break;
	case 237:				/* vst_kern / vst_track_offset -> tracks, pairs */
		track_mode = in[0], pair_mode = in[1];
		io[0] = 0, io[1] = 0, c[4] = 2;
		break;
	case 239: {				/* v_getbitmap_info(ch) -> advances, offsets, size, the bitmap */
		static uint8_t *bm;
		f = sized_face(w);
		memset(io, 0, 12 * sizeof(short));
		if (f && !FT_Load_Char(f, (FT_ULong)(uint16_t)in[0], FT_LOAD_RENDER | FT_LOAD_TARGET_MONO)) {
			FT_GlyphSlot g = f->glyph;
			long_put(io, g->advance.x * 1024), long_put(io + 2, g->advance.y * 1024);
			long_put(io + 4, (long)g->bitmap_left << 16), long_put(io + 6, (long)g->bitmap_top << 16);	/* NVDI: y up */
			io[8] = (short)g->bitmap.width, io[9] = (short)g->bitmap.rows;
			free(bm);			/* NVDI's form: rows of whole words, the first pixel the top bit */
			size_t row = (g->bitmap.width + 15) / 16 * 2, n = row * g->bitmap.rows;
			bm = n ? calloc(1, n) : NULL;
			for (unsigned y = 0; bm && y < g->bitmap.rows; y++)
				memcpy(bm + y * row, g->bitmap.buffer + (long)y * g->bitmap.pitch,
				       row < (size_t)abs(g->bitmap.pitch) ? row : (size_t)abs(g->bitmap.pitch));
		}
		ptr_put(c + 7, bm);
		c[4] = 10;
		break;
	}
	case 240:				/* vqt_f_extent (0), vqt_real_extent (4200): vqt_extent's */
	{
		short tc[16] = { 116, 0, 0, c[3], 0, 0, c[6] };
		vdi_text(w, 116, 0, tc, in, pt, io, po);
		if (sub == 4200 && c[1] > 0)	/* at x, y */
			for (int k = 0; k < 4; k++)
				po[2 * k] = (short)(po[2 * k] + pt[0]), po[2 * k + 1] = (short)(po[2 * k + 1] + pt[1]);
		c[2] = 4;
		break;
	}
	case 242:				/* v_killoutline(component): nothing kept */
		break;
	case 243: {				/* v_getoutline (0), v_get_outline (1), v_fgetoutline (31) */
		short *pts = ptr_at(c + 7);
		char *flags = ptr_at(c + 11);
		int max = sub == 0 ? in[1] : in[3], ox = sub == 0 ? 0 : in[1], oy = sub == 0 ? 0 : in[2];
		io[0] = (short)outline(w, (uint16_t)in[0], ox, oy, pts, flags, max);
		c[4] = 1;
		break;
	}
	case 245:				/* vst_error(mode; errorvar) */
		error_mode = in[0];
		if (ptr_at(c + 7))
			*(short *)ptr_at(c + 7) = 0;
		break;
	case 247: {				/* vqt_advance(ch) -> advances, remainders; 32: fix31 */
		f = sized_face(w);
		long ax = 0, ay = 0;
		if (f && !FT_Load_Char(f, (FT_ULong)(uint16_t)in[0], FT_LOAD_DEFAULT))
			ax = f->glyph->advance.x, ay = f->glyph->advance.y;
		po[0] = (short)(ax / 64), po[1] = (short)(ay / 64), po[2] = (short)(ax % 64 * 1000 / 64), po[3] = 0;
		c[2] = 2;
		long_put(io, ax * 1024), long_put(io + 2, ay * 1024);
		c[4] = 4;
		break;
	}
	case 248: {				/* vqt_devinfo / vq_devinfo (0) / vq_ext_devinfo (4242): device's driver */
		char *a = ptr_at(c + 7), *b = ptr_at(c + 11);
		int screen = in[0] < 11;
		if (a) strcpy(a, screen ? "SCREEN.SYS" : "PRINTER.SYS");
		if (b) strcpy(b, screen ? "GemX screen" : "GemX printer");
		io[0] = 1, c[4] = 1;
		break;
	}
	case 251:				/* v_flushcache */
		io[0] = 0, c[4] = 1;
		break;
	case 253:				/* vst_skew(skew): kept */
		skew = in[0];
		io[0] = skew, c[4] = 1;
		break;
	case 254:				/* vqt_get_table(; map): the characters as themselves */
		for (int i = 0; i < 224; i++)
			map_table[i] = (short)(i + 32);
		ptr_put(c + 7, map_table);
		break;
	case 255:				/* vqt_cachesize (0) / vqt_cacheinfo (100) */
		long_put(io, 8L << 20), long_put(io + 2, 0), long_put(io + 4, 8L << 20), long_put(io + 6, 8L << 20);
		c[4] = 8;
		break;
	}
}

#define T_COLORIZE_GEMX 16                 /* gem.h's T_COLORIZE */

/* ---- vr_transfer_bits: NVDI's bitmaps, 1, 8 or 32 bits a pixel, scaled ------------------------------------- */

static uint32_t gc_pixel(const GCBITMAP *b, long x, long y)
{
	const unsigned char *row = b->addr + y * b->width;
	switch (b->bits) {
	case 1: {
		int on = (row[x >> 3] >> (7 - (x & 7))) & 1;
		return on ? 0 : 0xFFFFFF;
	}
	case 8: {
		int i = row[x];
		if (b->ctab && i < b->ctab->no_colors) {
			const COLOR_RGB *e = &b->ctab->colors[i].rgb;
			return (uint32_t)(e->red >> 8) << 16 | (uint32_t)(e->green >> 8) << 8 | (e->blue >> 8);
		}
		return i * 0x010101u;
	}
	default:
		return ((const uint32_t *)row)[x] & 0xFFFFFF;
	}
}

static void transfer(struct ws *w, GCBITMAP *src, GCBITMAP *dst, const short *sr, const short *dr, short mode)
{
	MFDB screen = w->bm_surf ? w->bm : (MFDB){ vdi_scr.fb, (short)vdi_scr.w, (short)vdi_scr.h, 0, 0, 32, 0, 0, 0 };
	uint8_t *dbase = dst ? dst->addr : screen.fd_addr;
	long dpitch = dst ? dst->width : (w->bm_surf ? (long)w->bm.fd_wdwidth * 64 : (long)vdi_scr.pitch);
	long dbits = dst ? dst->bits : 32;
	int sw = sr[2] - sr[0] + 1, sh = sr[3] - sr[1] + 1, dw = dr[2] - dr[0] + 1, dh = dr[3] - dr[1] + 1;
	if (!src || !dbase || dbits != 32 || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0)
		return;
	vdi_flush(w);
	for (int y = 0; y < dh; y++)
		for (int x = 0; x < dw; x++) {
			long sx = sr[0] + (long)x * sw / dw, sy = sr[1] + (long)y * sh / dh;
			uint32_t v = gc_pixel(src, sx, sy), *d = (uint32_t *)(dbase + (dr[1] + y) * dpitch) + dr[0] + x;
			switch (mode & ~T_COLORIZE_GEMX) {
			case 1: if (v != 0xFFFFFF) *d = 0xFF000000u | v; break;	/* transparent: white is not drawn */
			case 2: *d ^= v; break;					/* XOR (T_LOGIC_XOR) */
			default: *d = 0xFF000000u | v;
			}
		}
	if (!dst)
		vdi_mark(dr[0], dr[1], dr[2], dr[3]);
}

static int clip16(const short *clip, const short *a, const short *b, short *ca, short *cb)
{
	/* the rectangle a (and its image b, the same size) cut to clip */
	short x1 = a[0] > clip[0] ? a[0] : clip[0], y1 = a[1] > clip[1] ? a[1] : clip[1];
	short x2 = a[2] < clip[2] ? a[2] : clip[2], y2 = a[3] < clip[3] ? a[3] : clip[3];
	if (x1 > x2 || y1 > y2)
		return 0;
	ca[0] = x1, ca[1] = y1, ca[2] = x2, ca[3] = y2;
	cb[0] = (short)(b[0] + x1 - a[0]), cb[1] = (short)(b[1] + y1 - a[1]);
	cb[2] = (short)(b[2] - (a[2] - x2)), cb[3] = (short)(b[3] - (a[3] - y2));
	return 1;
}

/* ---- the dispatcher ----------------------------------------------------------------------------------------- */

static long ctab_id = 1;

void vdix(struct ws *w, VDIPB *pb)
{
	short *c = pb->contrl, *in = pb->intin, *pt = pb->ptsin, *io = pb->intout, *po = pb->ptsout;
	short op = c[0], sub = c[5], lv[3];

	switch (op) {
	case -1:				/* GEM/3's v_set_app_buff (6), v_get_driver_info (4) */
		if (sub == 4)
			str_out(io, in[1] == 1 ? "GemX" : "SCREEN", c);
		else
			io[0] = 1, c[4] = 1;
		break;
	case 6:					/* v_bez (13) */
	case 9:					/* v_bez_fill (13) */
		bez_path(w, pt, in, c[1], io, po, c);
		if (op == 6) {
			vdi_source_pen(w, w->l_color);
			cairo_set_line_width(w->cr, w->l_width > 0 ? w->l_width : 1);
			cairo_stroke(w->cr);
		} else
			vdi_fill_path(w, w->f_perimeter);
		vdi_flush(w);
		break;
	case 11:				/* v_bez_on / v_bez_off (13): its quality's depth, or 0 */
		bez_on = c[1] > 0;
		io[0] = bez_on ? 7 : 0, c[4] = 1;
		break;
	case 51: case 52: case 53: case 54: case 55: case 56:	/* MATRIX's vs?_rgb, vr?_rgb (0-1000) */
		lv[0] = in[0], lv[1] = in[1], lv[2] = in[2];
		set_xcolor(w, op == 51 || op == 54 ? 1 : op == 52 || op == 55 ? 0 : 2, op >= 54, lv);
		break;
	case 57: case 59: {			/* vs_pixcol(x, y; index), vs_pixrgb(x, y; r, g, b) */
		short pen = op == 57 ? vdi_clamp_pen(in[0]) : (short)VDI_XPEN(4);
		if (op == 59)
			w->xpen[4][0] = in[0], w->xpen[4][1] = in[1], w->xpen[4][2] = in[2];
		vdi_source_pen(w, pen);
		cairo_rectangle(w->cr, pt[0], pt[1], 1, 1);
		cairo_fill(w->cr);
		vdi_flush(w);
		break;
	}
	case 58: case 60: {			/* vq_pixcol, vq_pixrgb(x, y) */
		MFDB scr = w->bm_surf ? w->bm : (MFDB){ vdi_scr.fb, (short)vdi_scr.w, (short)vdi_scr.h, 0, 0, 32, 0, 0, 0 };
		long pitch = w->bm_surf ? (long)w->bm.fd_wdwidth * 64 : (long)vdi_scr.pitch;
		uint32_t v = 0;
		vdi_flush(w);
		if (pt[0] >= 0 && pt[1] >= 0 && pt[0] < scr.fd_w && pt[1] < scr.fd_h)
			v = ((uint32_t *)((uint8_t *)scr.fd_addr + pt[1] * pitch))[pt[0]] & 0xFFFFFF;
		if (op == 60) {
			io[0] = (short)((v >> 16) * 1000 / 255), io[1] = (short)((v >> 8 & 255) * 1000 / 255);
			io[2] = (short)((v & 255) * 1000 / 255), c[4] = 3;
		} else {
			int best = 0;
			for (int i = 0; i < PENS; i++)
				if (vdi_ws_pen_pixel(w, (short)i) == v) {
					best = i;
					break;
				}
			io[0] = (short)best, c[4] = 1;
		}
		break;
	}
	case 61: case 62: case 63: {		/* vrun_rect, vrun_parallel, vrun_triangle: filled in the fill's colour */
		int n = op == 61 ? 2 : op == 62 ? 4 : 3;
		if (op == 61)
			cairo_rectangle(w->cr, pt[0], pt[1], pt[2] - pt[0] + 1, pt[3] - pt[1] + 1);
		else {
			cairo_move_to(w->cr, pt[0] + 0.5, pt[1] + 0.5);
			for (int k = 1; k < n; k++)
				cairo_line_to(w->cr, pt[2 * k] + 0.5, pt[2 * k + 1] + 0.5);
			cairo_close_path(w->cr);
		}
		vdi_source_pen(w, w->f_color);
		cairo_fill(w->cr);
		vdi_flush(w);
		break;
	}
	case 64: case 65:			/* vs_colors(first, count, rgb...), vq_colors */
		for (int k = 0; k < in[1] && in[0] + k < PENS && in[0] + k >= 0; k++) {
			short *pen = w->pens[in[0] + k];
			if (op == 64)
				pen[0] = in[2 + 3 * k], pen[1] = in[3 + 3 * k], pen[2] = in[4 + 3 * k];
			else
				io[3 * k] = pen[0], io[3 * k + 1] = pen[1], io[3 * k + 2] = pen[2], c[4] = (short)(3 * (k + 1));
		}
		break;
	case 100: {				/* EdDI's v_opnbm (1), v_resize_bm (2), v_open_bm (3) */
		if (sub == 2) {
			io[0] = (short)vdi_resize_bitmap(w, in[0], in[1], ptr_at(c + 7));
			c[4] = 1;
			break;
		}
		MFDB *bm = ptr_at(c + 7), tmp = { 0 };
		int width = sub == 1 ? in[11] + 1 : in[3], height = sub == 1 ? in[12] + 1 : in[4];
		if (sub == 1 && bm && bm->fd_w > 0)
			width = bm->fd_w, height = bm->fd_h;
		if (sub == 3) {			/* a GCBITMAP: its size, its memory if it has some */
			GCBITMAP *g = ptr_at(c + 7);
			if (g) {
				width = (int)(g->xmax - g->xmin), height = (int)(g->ymax - g->ymin);
				tmp.fd_addr = g->addr;
			}
			bm = &tmp;
		}
		short h = vdi_open_bitmap(sub == 1 ? in : NULL, sub == 1 ? io : NULL, bm, width, height);
		c[6] = h;
		if (sub == 3) {
			GCBITMAP *g = ptr_at(c + 7);
			if (g && h) {
				g->addr = tmp.fd_addr, g->width = (long)tmp.fd_wdwidth * 64, g->bits = 32;
				g->px_format = PX_PREF32_GEMX;
			}
		}
		if (sub == 1)
			c[4] = 45, c[2] = 6;
		break;
	}
	case 132: {				/* PC-GEM's vqt_justified(x, y, length, word_space, char_space; string) */
		int n = c[3] - 2, len = in[0];
		short ext[8], tc[16] = { 116, 0, 0, (short)n, 0, 0, c[6] };
		vdi_text(w, 116, 0, tc, in + 2, pt, io, ext);
		int natural = ext[2] - ext[0] + 1;
		for (int k = 0; k < n; k++)
			po[2 * k] = (short)(pt[0] + (long)k * (len > natural ? len : natural) / (n > 0 ? n : 1)), po[2 * k + 1] = pt[1];
		c[2] = (short)n;
		break;
	}
	case 133:				/* GEM/3's vs_grayoverride(gray) */
		gray_over = in[0];
		io[0] = gray_over, c[4] = 1;
		break;
	case 134:				/* GEM/3's v_pat_rotate(angle); Milan's vex_wheelv (no words: a vector) */
		if (c[3] >= 1) {
			pat_angle = in[0];
			io[0] = pat_angle, c[4] = 1;
		} else
			ptr_put(c + 9, NULL);	/* no wheel's vector before: the program's is never called */
		break;
	case 138: {				/* NVDI's v_setrgb(type, r, g, b) (0-65535) */
		short e[4] = { 0, in[1], in[2], in[3] };
		entry_in(e, lv);
		set_xcolor(w, in[0] >= 0 && in[0] <= 4 ? in[0] : 1, 0, lv);
		break;
	}
	case 170:				/* vr_transfer_bits(mode; src, dst bitmaps; rects) */
		transfer(w, ptr_at(c + 7), ptr_at(c + 11), pt, pt + 4, in[0]);
		break;
	case 171: {				/* vr_clip_rects{,32}_by_{dst,src}: clip; rects in ptsin (16 bits) */
		short *clip = pt, *s = pt + 4, *d = pt + 8;
		int by_src = sub == 1 || sub == 3;
		io[0] = by_src ? (short)clip16(clip, s, d, po, po + 4) : (short)clip16(clip, d, s, po + 4, po);
		c[4] = 1, c[2] = 4;
		break;
	}
	case 180: {				/* v_create_driver_info(id) -> its pointer */
		ptr_put(io, v_create_driver_info(c[6], in[0]));
		c[4] = 4;
		break;
	}
	case 181:				/* v_delete_driver_info(; info) */
		io[0] = v_delete_driver_info(c[6], ptr_at(c + 7)), c[4] = 1;
		break;
	case 182:				/* v_read_default_settings (0), v_write_default_settings (1) */
		io[0] = sub ? v_write_default_settings(c[6], ptr_at(c + 7)) : v_read_default_settings(c[6], ptr_at(c + 7));
		c[4] = 1;
		break;
	case 200: case 201: {			/* vs?_fg_color, vs?_bg_color(space (long), entry): sub the attribute */
		entry_in(in + 2, lv);
		set_xcolor(w, sub >= 0 && sub <= 4 ? sub : 0, op == 201, lv);
		io[0] = 0, c[4] = 1;
		break;
	}
	case 202: case 203:			/* vq?_fg_color, vq?_bg_color -> space (long), entry */
		get_xcolor(w, sub >= 0 && sub <= 4 ? sub : 0, op == 203, lv);
		long_put(io, CSPACE_RGB);
		entry_out(lv, io + 2);
		c[4] = 6;
		break;
	case 204:
		switch (sub) {
		case 0:				/* v_color2value(space, entry) -> value (long) */
			entry_in(in + 2, lv);
			long_put(io, (long)value_of(lv));
			c[4] = 2;
			break;
		case 1: {			/* v_value2color(value) -> space, entry */
			unsigned long v = (unsigned long)long_at(in);
			lv[0] = (short)((v >> 16 & 255) * 1000 / 255), lv[1] = (short)((v >> 8 & 255) * 1000 / 255);
			lv[2] = (short)((v & 255) * 1000 / 255);
			long_put(io, CSPACE_RGB);
			entry_out(lv, io + 2);
			c[4] = 6;
			break;
		}
		case 2:				/* v_color2nearest(space, entry) -> space, the nearest: true colour's itself */
			long_put(io, CSPACE_RGB);
			memcpy(io + 2, in + 2, 4 * sizeof(short));
			c[4] = 6;
			break;
		case 3:				/* vq_px_format -> space, format */
			long_put(io, CSPACE_RGB);
			long_put(io + 2, PX_PREF32_GEMX);
			c[4] = 4;
			break;
		}
		break;
	case 205:
		switch (sub) {
		case 0: {			/* vs_ctab(; ctab): the pens */
			COLOR_TAB *t = ptr_at(c + 7);
			for (long k = 0; t && k < t->no_colors && k < PENS; k++)
				entry_in((const short *)&t->colors[k], w->pens[k]);
			io[0] = t != NULL, c[4] = 1;
			break;
		}
		case 1:				/* vs_ctab_entry(index, space (long), entry) */
			if (in[0] >= 0 && in[0] < PENS)
				entry_in(in + 3, w->pens[in[0]]);
			io[0] = 1, c[4] = 1;
			break;
		case 2:				/* vs_dflt_ctab */
			vdi_pens_init(w->pens);
			io[0] = 1, c[4] = 1;
			break;
		}
		break;
	case 206:
		switch (sub) {
		case 0: case 7: {		/* vq_ctab, vq_dflt_ctab(length (long); ctab) */
			COLOR_TAB *t = ptr_at(c + 7);
			long room = long_at(in);
			short dflt[PENS][3];
			if (sub == 7)
				vdi_pens_init(dflt);
			if (t && room >= (long)(sizeof(COLOR_TAB) + PENS * sizeof(COLOR_ENTRY))) {
				memset(t, 0, sizeof(*t));
				t->magic = 0x63746162L, t->length = (long)(sizeof(COLOR_TAB) + PENS * sizeof(COLOR_ENTRY));
				t->format = 1, t->map_id = ctab_id, t->color_space = CSPACE_RGB, t->no_colors = PENS;
				for (int k = 0; k < PENS; k++)
					entry_out(sub == 7 ? dflt[k] : w->pens[k], (short *)&t->colors[k]);
				io[0] = 1;
			} else
				io[0] = 0;
			c[4] = 1;
			break;
		}
		case 1:				/* vq_ctab_entry(index) -> space, entry */
			long_put(io, CSPACE_RGB);
			entry_out(w->pens[in[0] >= 0 && in[0] < PENS ? in[0] : 1], io + 2);
			c[4] = 6;
			break;
		case 2:				/* vq_ctab_id */
		case 6:				/* v_get_ctab_id: a new one */
			long_put(io, sub == 6 ? ++ctab_id : ctab_id);
			c[4] = 2;
			break;
		case 3: case 4:			/* v_ctab_idx2vdi, v_ctab_vdi2idx: the pens are the table's */
			io[0] = in[0], c[4] = 1;
			break;
		case 5:				/* v_ctab_idx2value(index) -> its pixel */
			long_put(io, (long)vdi_ws_pen_pixel(w, vdi_clamp_pen(in[0])));
			c[4] = 2;
			break;
		case 8: {			/* v_create_ctab(space, format) -> a table of the pens */
			size_t n = sizeof(COLOR_TAB) + PENS * sizeof(COLOR_ENTRY);
			COLOR_TAB *t = calloc(1, n);
			if (t) {
				t->magic = 0x63746162L, t->length = (long)n, t->format = 1, t->map_id = ++ctab_id;
				t->color_space = CSPACE_RGB, t->no_colors = PENS;
				for (int k = 0; k < PENS; k++)
					entry_out(w->pens[k], (short *)&t->colors[k]);
			}
			ptr_put(io, t);
			c[4] = 4;
			break;
		}
		case 9:				/* v_delete_ctab(; ctab) */
			free(ptr_at(c + 7));
			io[0] = 1, c[4] = 1;
			break;
		}
		break;
	case 207: case 209: {			/* vs_/vq_ hilite, min, max, weight colours */
		short *lvp = sub == 0 ? w->x_hilite : sub == 1 ? w->x_min : sub == 2 ? w->x_max : w->x_weight;
		if (op == 207) {
			entry_in(in + 2, lvp);
			io[0] = 1, c[4] = 1;
		} else {
			long_put(io, CSPACE_RGB);
			entry_out(lvp, io + 2);
			c[4] = 6;
		}
		break;
	}
	case 208:				/* v_create_itab (0) -> a reference; v_delete_itab (1) */
		if (sub == 0) {
			ptr_put(io, malloc(1));
			c[4] = 4;
		} else {
			free(ptr_at(c + 7));
			io[0] = 1, c[4] = 1;
		}
		break;
	default:
		if (op >= 190 && op <= 255)
			font_call(w, op, sub, c, in, pt, io, po);
	}
}

/* ---- the C bindings -------------------------------------------------------------------------------------- */

static void call(short op, short sub, short h, short npt, short *pt, short nin, short *in, short *io, short *po,
		 const void *p1, const void *p2, short *c_out)
{
	short c[16] = { op, npt, 0, nin, 0, sub, h }, dio[16], dpo[16], din[4], dpt[4];
	if (p1)
		ptr_put(c + 7, p1);
	if (p2)
		ptr_put(c + 11, p2);
	VDIPB pb = { c, in ? in : din, pt ? pt : dpt, io ? io : dio, po ? po : dpo };
	vdi(&pb);
	if (c_out)
		memcpy(c_out, c, sizeof(c));
}

#define SETCOLOR(name, op, sub) \
	short name(short h, long space, COLOR_ENTRY *e) \
	{ short in[6], io[1] = { 0 }; long_put(in, space); memcpy(in + 2, e, 8); \
	  call(op, sub, h, 0, NULL, 6, in, io, NULL, NULL, NULL, NULL); return io[0]; }
#define QCOLOR(name, op, sub) \
	long name(short h, COLOR_ENTRY *e) \
	{ short io[6] = { 0 }; call(op, sub, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); \
	  memcpy(e, io + 2, 8); return long_at(io); }

SETCOLOR(vst_fg_color, 200, 0) SETCOLOR(vsf_fg_color, 200, 1) SETCOLOR(vsl_fg_color, 200, 2)
SETCOLOR(vsm_fg_color, 200, 3) SETCOLOR(vsr_fg_color, 200, 4)
SETCOLOR(vst_bg_color, 201, 0) SETCOLOR(vsf_bg_color, 201, 1) SETCOLOR(vsl_bg_color, 201, 2)
SETCOLOR(vsm_bg_color, 201, 3) SETCOLOR(vsr_bg_color, 201, 4)
QCOLOR(vqt_fg_color, 202, 0) QCOLOR(vqf_fg_color, 202, 1) QCOLOR(vql_fg_color, 202, 2)
QCOLOR(vqm_fg_color, 202, 3) QCOLOR(vqr_fg_color, 202, 4)
QCOLOR(vqt_bg_color, 203, 0) QCOLOR(vqf_bg_color, 203, 1) QCOLOR(vql_bg_color, 203, 2)
QCOLOR(vqm_bg_color, 203, 3) QCOLOR(vqr_bg_color, 203, 4)
SETCOLOR(vs_hilite_color, 207, 0) SETCOLOR(vs_min_color, 207, 1) SETCOLOR(vs_max_color, 207, 2)
SETCOLOR(vs_weight_color, 207, 3)
QCOLOR(vq_hilite_color, 209, 0) QCOLOR(vq_min_color, 209, 1) QCOLOR(vq_max_color, 209, 2)
QCOLOR(vq_weight_color, 209, 3)

unsigned long v_color2value(short h, long space, COLOR_ENTRY *e)
{ short in[6], io[2] = { 0 }; long_put(in, space); memcpy(in + 2, e, 8); call(204, 0, h, 0, NULL, 6, in, io, NULL, NULL, NULL, NULL); return (unsigned long)long_at(io) & 0xffffffffUL; }
long v_value2color(short h, unsigned long value, COLOR_ENTRY *e)
{ short in[2], io[6] = { 0 }; long_put(in, (long)value); call(204, 1, h, 0, NULL, 2, in, io, NULL, NULL, NULL, NULL); memcpy(e, io + 2, 8); return long_at(io); }
long v_color2nearest(short h, long space, COLOR_ENTRY *e, COLOR_ENTRY *nearest)
{ short in[6], io[6] = { 0 }; long_put(in, space); memcpy(in + 2, e, 8); call(204, 2, h, 0, NULL, 6, in, io, NULL, NULL, NULL, NULL); memcpy(nearest, io + 2, 8); return long_at(io); }
long vq_px_format(short h, unsigned long *px_format)
{ short io[4] = { 0 }; call(204, 3, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); if (px_format) *px_format = (unsigned long)long_at(io + 2); return long_at(io); }
short vs_ctab(short h, COLOR_TAB *t) { short io[1] = { 0 }; call(205, 0, h, 0, NULL, 0, NULL, io, NULL, t, NULL, NULL); return io[0]; }
short vs_ctab_entry(short h, short index, long space, COLOR_ENTRY *e)
{ short in[7] = { index }, io[1] = { 0 }; long_put(in + 1, space); memcpy(in + 3, e, 8); call(205, 1, h, 0, NULL, 7, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short vs_dflt_ctab(short h) { short io[1] = { 0 }; call(205, 2, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); return io[0]; }
short vq_ctab(short h, long len, COLOR_TAB *t) { short in[2], io[1] = { 0 }; long_put(in, len); call(206, 0, h, 0, NULL, 2, in, io, NULL, t, NULL, NULL); return io[0]; }
long vq_ctab_entry(short h, short index, COLOR_ENTRY *e) { short in[1] = { index }, io[6] = { 0 }; call(206, 1, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); memcpy(e, io + 2, 8); return long_at(io); }
long vq_ctab_id(short h) { short io[2] = { 0 }; call(206, 2, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); return long_at(io); }
short v_ctab_idx2vdi(short h, short index) { short in[1] = { index }, io[1] = { 0 }; call(206, 3, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short v_ctab_vdi2idx(short h, short index) { short in[1] = { index }, io[1] = { 0 }; call(206, 4, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }
unsigned long v_ctab_idx2value(short h, short index) { short in[1] = { index }, io[2] = { 0 }; call(206, 5, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return (unsigned long)long_at(io) & 0xffffffffUL; }
long v_get_ctab_id(short h) { short io[2] = { 0 }; call(206, 6, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); return long_at(io); }
short vq_dflt_ctab(short h, long len, COLOR_TAB *t) { short in[2], io[1] = { 0 }; long_put(in, len); call(206, 7, h, 0, NULL, 2, in, io, NULL, t, NULL, NULL); return io[0]; }
COLOR_TAB *v_create_ctab(short h, long space, unsigned long px_format)
{ short in[4], io[4] = { 0 }; long_put(in, space); long_put(in + 2, (long)px_format); call(206, 8, h, 0, NULL, 4, in, io, NULL, NULL, NULL, NULL); return ptr_at(io); }
short v_delete_ctab(short h, COLOR_TAB *t) { short io[1] = { 0 }; call(206, 9, h, 0, NULL, 0, NULL, io, NULL, t, NULL, NULL); return io[0]; }
ITAB_REF v_create_itab(short h, COLOR_TAB *t, short bits) { short in[1] = { bits }, io[4] = { 0 }; call(208, 0, h, 0, NULL, 1, in, io, NULL, t, NULL, NULL); return ptr_at(io); }
short v_delete_itab(short h, ITAB_REF itab) { short io[1] = { 0 }; call(208, 1, h, 0, NULL, 0, NULL, io, NULL, itab, NULL, NULL); return io[0]; }
void v_setrgb(short h, short type, short r, short g, short b) { short in[4] = { type, r, g, b }; call(138, 0, h, 0, NULL, 4, in, NULL, NULL, NULL, NULL, NULL); }
void vr_transfer_bits(short h, GCBITMAP *src, GCBITMAP *dst, short *sr, short *dr, short mode)
{ short in[1] = { mode }, pt[8]; memcpy(pt, sr, 8); memcpy(pt + 4, dr, 8); call(170, 0, h, 4, pt, 1, in, NULL, NULL, src, dst, NULL); }

static short clip_call(short sub, short h, const RECT16 *clip, const RECT16 *s, const RECT16 *d, RECT16 *cs, RECT16 *cd)
{
	short pt[12], io[1] = { 0 }, po[8] = { 0 };
	memcpy(pt, clip, 8), memcpy(pt + 4, s, 8), memcpy(pt + 8, d, 8);
	call(171, sub, h, 6, pt, 0, NULL, io, po, NULL, NULL, NULL);
	memcpy(cs, po, 8), memcpy(cd, po + 4, 8);
	return io[0];
}

short vr_clip_rects_by_dst(short h, RECT16 *clip, RECT16 *s, RECT16 *d, RECT16 *cs, RECT16 *cd) { return clip_call(0, h, clip, s, d, cs, cd); }
short vr_clip_rects_by_src(short h, RECT16 *clip, RECT16 *s, RECT16 *d, RECT16 *cs, RECT16 *cd) { return clip_call(1, h, clip, s, d, cs, cd); }

static short clip32(int by_src, const RECT32 *clip, const RECT32 *s, const RECT32 *d, RECT32 *cs, RECT32 *cd)
{
	const RECT32 *a = by_src ? s : d, *b = by_src ? d : s;
	RECT32 *ca = by_src ? cs : cd, *cb = by_src ? cd : cs;
	long x1 = a->x1 > clip->x1 ? a->x1 : clip->x1, y1 = a->y1 > clip->y1 ? a->y1 : clip->y1;
	long x2 = a->x2 < clip->x2 ? a->x2 : clip->x2, y2 = a->y2 < clip->y2 ? a->y2 : clip->y2;
	if (x1 > x2 || y1 > y2)
		return 0;
	*ca = (RECT32){ x1, y1, x2, y2 };
	*cb = (RECT32){ b->x1 + x1 - a->x1, b->y1 + y1 - a->y1, b->x2 - (a->x2 - x2), b->y2 - (a->y2 - y2) };
	return 1;
}

short vr_clip_rects32_by_dst(short h, RECT32 *clip, RECT32 *s, RECT32 *d, RECT32 *cs, RECT32 *cd) { (void)h; return clip32(0, clip, s, d, cs, cd); }
short vr_clip_rects32_by_src(short h, RECT32 *clip, RECT32 *s, RECT32 *d, RECT32 *cs, RECT32 *cd) { (void)h; return clip32(1, clip, s, d, cs, cd); }

#define RGB3(name, op) void name(short h, short r, short g, short b) { short in[3] = { r, g, b }; call(op, 0, h, 0, NULL, 3, in, NULL, NULL, NULL, NULL, NULL); }
RGB3(vsf_rgb, 51) RGB3(vst_rgb, 52) RGB3(vsl_rgb, 53) RGB3(vrf_rgb, 54) RGB3(vrt_rgb, 55) RGB3(vrl_rgb, 56)

void vs_pixcol(short h, short x, short y, short color) { short in[1] = { color }, pt[2] = { x, y }; call(57, 0, h, 1, pt, 1, in, NULL, NULL, NULL, NULL, NULL); }
short vq_pixcol(short h, short x, short y) { short pt[2] = { x, y }, io[1] = { 0 }; call(58, 0, h, 1, pt, 0, NULL, io, NULL, NULL, NULL, NULL); return io[0]; }
void vs_pixrgb(short h, short x, short y, short r, short g, short b) { short in[3] = { r, g, b }, pt[2] = { x, y }; call(59, 0, h, 1, pt, 3, in, NULL, NULL, NULL, NULL, NULL); }
void vq_pixrgb(short h, short x, short y, short *r, short *g, short *b)
{ short pt[2] = { x, y }, io[3] = { 0 }; call(60, 0, h, 1, pt, 0, NULL, io, NULL, NULL, NULL, NULL); *r = io[0], *g = io[1], *b = io[2]; }
void vrun_rect(short h, short *pxy) { call(61, 0, h, 2, pxy, 0, NULL, NULL, NULL, NULL, NULL, NULL); }
void vrun_parallel(short h, short *pxy) { call(62, 0, h, 4, pxy, 0, NULL, NULL, NULL, NULL, NULL, NULL); }
void vrun_triangle(short h, short *pxy) { call(63, 0, h, 3, pxy, 0, NULL, NULL, NULL, NULL, NULL, NULL); }

void vs_colors(short h, short first, short count, const short *rgb)
{
	short *in = malloc(sizeof(short) * (size_t)(2 + 3 * (count > 0 ? count : 0)));
	if (!in)
		return;
	in[0] = first, in[1] = count;
	memcpy(in + 2, rgb, sizeof(short) * 3 * (size_t)(count > 0 ? count : 0));
	call(64, 0, h, 0, NULL, (short)(2 + 3 * count), in, NULL, NULL, NULL, NULL, NULL);
	free(in);
}

void vq_colors(short h, short first, short count, short *rgb)
{
	short in[2] = { first, count };
	call(65, 0, h, 0, NULL, 2, in, rgb, NULL, NULL, NULL, NULL);
}

void v_opnbm(short *work_in, MFDB *bitmap, short *handle, short *work_out)
{
	short c[16];
	short po[12];
	short h = *handle;
	short in[20];
	memcpy(in, work_in, sizeof(in));
	call(100, 1, h, 0, NULL, 20, in, work_out, po, bitmap, NULL, c);
	*handle = c[6];
}

short v_resize_bm(short h, short width, short height, long byte_width, unsigned char *addr)
{
	short in[4] = { width, height }, io[1] = { 0 };
	long_put(in + 2, byte_width);
	call(100, 2, h, 0, NULL, 4, in, io, NULL, addr, NULL, NULL);
	return io[0];
}

short v_open_bm(short base_handle, GCBITMAP *bitmap, short zero, short flags, short pixel_width, short pixel_height)
{
	short in[6] = { zero, flags, pixel_width, pixel_height }, c[16];
	call(100, 3, base_handle, 0, NULL, 6, in, NULL, NULL, bitmap, NULL, c);
	return c[6];
}

void v_clsbm(short h) { call(101, 1, h, 0, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL); }

static void bez_pack(short *in, const char *bezarr, int count)
{
	for (int i = 0; i < count; i += 2)
		in[i / 2] = (short)((unsigned char)bezarr[i] << 8 | (i + 1 < count ? (unsigned char)bezarr[i + 1] : 0));
}

static void bez(short op, short h, short count, short *xy, char *bezarr, short *extent, short *totpts, short *totmoves)
{
	short *in = calloc((size_t)count / 2 + 1, sizeof(short)), io[2] = { 0 }, po[4] = { 0 };
	if (!in)
		return;
	bez_pack(in, bezarr, count);
	call(op, 13, h, count, xy, (short)((count + 1) / 2), in, io, po, NULL, NULL, NULL);
	free(in);
	if (extent) memcpy(extent, po, 8);
	if (totpts) *totpts = io[0];
	if (totmoves) *totmoves = io[1];
}

void v_bez(short h, short count, short *xy, char *b, short *ext, short *tp, short *tm) { bez(6, h, count, xy, b, ext, tp, tm); }
void v_bez_fill(short h, short count, short *xy, char *b, short *ext, short *tp, short *tm) { bez(9, h, count, xy, b, ext, tp, tm); }
short v_bez_on(short h) { short pt[2] = { 0 }, io[1] = { 0 }; call(11, 13, h, 1, pt, 0, NULL, io, NULL, NULL, NULL, NULL); return io[0]; }
void v_bez_off(short h) { call(11, 13, h, 0, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL); }
short v_bez_qual(short h, short percent, short *actual)
{ short in[3] = { 32, 1, percent }, io[1] = { 0 }; call(5, 99, h, 0, NULL, 3, in, io, NULL, NULL, NULL, NULL); if (actual) *actual = io[0]; return io[0]; }

/* the escapes */
static short esc1(short sub, short h, short v) { short in[1] = { v }, io[2] = { 0 }; call(5, sub, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }

static void str_words(short *in, const char *s, int max)
{
	int k = 0;
	for (; s && s[k] && k < max - 1; k++)
		in[k] = (unsigned char)s[k];
	in[k] = 0;
}

void v_output_window(short h, short *pxy) { call(5, 21, h, 2, pxy, 0, NULL, NULL, NULL, NULL, NULL, NULL); }
void v_bit_image(short h, const char *file, short aspect, short xs, short ys, short ha, short va, short *pxy)
{
	short in[200] = { aspect, xs, ys, ha, va };
	str_words(in + 5, file, 190);
	call(5, 23, h, 2, pxy, (short)(5 + strlen(file) + 1), in, NULL, NULL, NULL, NULL, NULL);
}
void vq_scan(short h, short *gs, short *gp, short *as, short *ap, short *df)
{ short io[5] = { 0 }; call(5, 24, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); *gs = io[0], *gp = io[1], *as = io[2], *ap = io[3], *df = io[4]; }
void v_alpha_text(short h, const char *s)
{ short in[200]; str_words(in, s, 200); call(5, 25, h, 0, NULL, (short)strlen(s), in, NULL, NULL, NULL, NULL, NULL); }
short v_orient(short h, short o) { return esc1(27, h, o); }
short v_copies(short h, short n) { return esc1(28, h, n); }
short v_tray(short h, short input, short output, short *si, short *so)
{ short in[2] = { input, output }, io[2] = { 0 }; call(5, 29, h, 0, NULL, 2, in, io, NULL, NULL, NULL, NULL); if (si) *si = io[0]; if (so) *so = io[1]; return 1; }
short v_ps_halftone(short h, short index, short angle, short freq)
{ short in[3] = { index, angle, freq }, io[1] = { 0 }; call(5, 32, h, 0, NULL, 3, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short vq_tray_names(short h, char *in_name, char *out_name, short *input, short *output)
{ short io[2] = { 0 }; call(5, 36, h, 0, NULL, 0, NULL, io, NULL, in_name, out_name, NULL); *input = io[0], *output = io[1]; return 1; }
short v_page_size(short h, short id) { return esc1(37, h, id); }
short vq_page_name(short h, short id, char *name, long *pw, long *ph)
{ short in[1] = { id }, io[5] = { 0 }; call(5, 38, h, 0, NULL, 1, in, io, NULL, name, NULL, NULL); *pw = long_at(io + 1), *ph = long_at(io + 3); return io[0]; }
long vq_prn_scaling(short h) { short io[2] = { 0 }; call(5, 39, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); return long_at(io); }
void vs_palette(short h, short palette) { esc1(60, h, palette); }
void v_sound(short h, short freq, short dur) { short in[2] = { freq, dur }; call(5, 61, h, 0, NULL, 2, in, NULL, NULL, NULL, NULL, NULL); }
short vs_mute(short h, short action) { return esc1(62, h, action); }
void vs_calibrate(short h, short flag, short *rgb) { short in[1] = { flag }; (void)rgb; call(5, 76, h, 0, NULL, 1, in, NULL, NULL, NULL, NULL, NULL); }
short vq_calibrate(short h, short *flag) { short io[1] = { 0 }; call(5, 77, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); *flag = io[0]; return 1; }
void vt_resolution(short h, short xres, short yres, short *xs, short *ys)
{ short in[2] = { xres, yres }, io[2] = { 0 }; call(5, 81, h, 0, NULL, 2, in, io, NULL, NULL, NULL, NULL); *xs = io[0], *ys = io[1]; }
void v_offset(short h, short offset) { esc1(101, h, offset); }
void v_xbit_image(short h, const char *file, short aspect, short xs, short ys, short ha, short va, short rotate,
		  short bg, short fg, short *xy)
{
	short in[200] = { aspect, xs, ys, ha, va, rotate, bg, fg, 0 };
	str_words(in + 9, file, 190);
	call(5, 101, h, 2, xy, (short)(9 + strlen(file) + 1), in, NULL, NULL, NULL, NULL, NULL);
}
void v_fontinit(short h, const void *fh) { short in[2] = { 0, 0 }; call(5, 102, h, 0, NULL, 2, in, NULL, NULL, fh, NULL, NULL); }
void vs_bkcolor(short h, short color) { esc1(102, h, color); }
void vs_document_info(short h, short type, const char *s, short wchar)
{ short in[200] = { type }; (void)wchar; str_words(in + 1, s, 198); call(5, 2103, h, 0, NULL, (short)(1 + strlen(s)), in, NULL, NULL, NULL, NULL, NULL); }
void v_setrgbi(short h, short primtype, short r, short g, short b, short i)
{ short in[5] = { primtype, r, g, b, i }; call(5, 18500, h, 0, NULL, 5, in, NULL, NULL, NULL, NULL, NULL); }
void v_topbot(short h, short height, short *cw, short *ch, short *cellw, short *cellh)
{ short in[1] = { height }, po[4] = { 0 }; call(5, 18501, h, 0, NULL, 1, in, NULL, po, NULL, NULL, NULL); *cw = po[0], *ch = po[1], *cellw = po[2], *cellh = po[3]; }
void v_etext(short h, short x, short y, const char *s, short *offsets)
{
	short pt[2] = { x, y }, in[256];
	(void)offsets;
	str_words(in, s, 256);
	call(8, 0, h, 1, pt, (short)strlen(s), in, NULL, NULL, NULL, NULL, NULL);
}
void vsf_xperimeter(short h, short on, short style) { short in[2] = { on, style }; call(104, 0, h, 0, NULL, 2, in, NULL, NULL, NULL, NULL, NULL); }
short vst_ex_load_fonts(short h, short select, short font_max, short font_free)
{ short in[3] = { select, font_max, font_free }, io[1] = { 0 }; call(119, 0, h, 0, NULL, 3, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short vqt_justified(short h, short x, short y, const char *s, short length, short ws, short cs, short *offsets)
{
	short pt[2] = { x, y }, in[260] = { length, (short)(ws | cs << 8) }, c[16];
	str_words(in + 2, s, 256);
	call(132, 0, h, 1, pt, (short)(2 + strlen(s)), in, NULL, offsets, NULL, NULL, c);
	return c[2];
}
short vs_grayoverride(short h, short gray) { short in[1] = { gray }, io[1] = { 0 }; call(133, 0, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }
void vex_wheelv(short h, void *nv, void **ov) { short c[16]; call(134, 0, h, 0, NULL, 0, NULL, NULL, NULL, nv, NULL, c); if (ov) *ov = ptr_at(c + 9); }
short v_pat_rotate(short h, short angle) { short in[1] = { angle }, io[1] = { 0 }; call(134, 0, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short v_set_app_buff(short h, void *address, short n) { short in[1] = { n }, io[1] = { 0 }; call(-1, 6, h, 0, NULL, 1, in, io, NULL, address, NULL, NULL); return io[0]; }
short v_get_driver_info(short device_id, short select, char *info)
{
	short in[2] = { device_id, select }, io[130] = { 0 }, c[16];
	call(-1, 4, 1, 0, NULL, 2, in, io, NULL, NULL, NULL, c);
	int k = 0;
	for (; k < c[4] && io[k]; k++)
		info[k] = (char)io[k];
	info[k] = 0;
	return 1;
}

/* the fonts */
short vqt_char_index(short h, short src, short sm, short dm) { short in[3] = { src, sm, dm }, io[1] = { 0 }; call(190, 0, h, 0, NULL, 3, in, io, NULL, NULL, NULL, NULL); return io[0]; }
static short f1(short op, short sub, short h, short v) { short in[1] = { v }, io[2] = { 0 }; call(op, sub, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); return io[0]; }
short vs_backmap(short h, short mode) { return f1(224, 100, h, mode); }
short vs_outmode(short h, short mode) { return f1(224, 101, h, mode); }
short vs_use_fonts(short h, short mode) { return f1(224, 105, h, mode); }
short vqt_drv_avail(short h) { return f1(225, 0, h, 0); }
short v_set_cachedir(short h, const char *p) { (void)p; return f1(226, 1, h, 0); }
short v_get_cachedir(short h, char *p) { short io[1] = { 0 }; call(226, 2, h, 0, NULL, 0, NULL, io, NULL, p, NULL, NULL); return io[0]; }
short v_def_cachedir(short h) { return f1(226, 3, h, 0); }
short v_clr_cachedir(short h) { return f1(226, 4, h, 0); }
short v_delete_cache(short h) { return f1(226, 5, h, 0); }
short v_save_cache(short h, const char *f) { (void)f; return f1(226, 6, h, 0); }
short v_load_cache(short h, const char *f, short mode) { (void)f; return f1(226, 7, h, mode); }
short vst_name(short h, short format, const char *name, char *ret)
{
	short in[64] = { format }, io[64] = { 0 }, c[16];
	str_words(in + 1, name, 62);
	call(230, 0, h, 0, NULL, (short)(1 + strlen(name)), in, io, NULL, NULL, NULL, c);
	if (ret) {
		int k = 0;
		for (; k < 32 && io[1 + k]; k++)
			ret[k] = (char)io[1 + k];
		ret[k] = 0;
	}
	return io[0];
}
short vst_width(short h, short width, short *cw, short *ch, short *cellw, short *cellh)
{ short in[1] = { width }, po[4] = { 0 }, io[1] = { 0 }; call(231, 0, h, 0, NULL, 1, in, io, po, NULL, NULL, NULL); *cw = po[0], *ch = po[1], *cellw = po[2], *cellh = po[3]; return io[0]; }
void v_mono_ftext(short h, short x, short y, const char *s) { short pt[2] = { x, y }, in[256]; str_words(in, s, 256); call(233, 0, h, 1, pt, (short)strlen(s), in, NULL, NULL, NULL, NULL, NULL); }
void vqt_trackkern(short h, long *x, long *y) { short io[4] = { 0 }; call(234, 0, h, 0, NULL, 0, NULL, io, NULL, NULL, NULL, NULL); *x = long_at(io), *y = long_at(io + 2); }
void vqt_pairkern(short h, short a, short b, long *x, long *y) { short in[2] = { a, b }, io[4] = { 0 }; call(235, 0, h, 0, NULL, 2, in, io, NULL, NULL, NULL, NULL); *x = long_at(io), *y = long_at(io + 2); }
short vst_charmap(short h, short mode) { return f1(236, 0, h, mode); }
short vst_map_mode(short h, short mode) { return f1(236, 0, h, mode); }
void vst_kern(short h, short tm, short pm, short *tracks, short *pairs)
{ short in[2] = { tm, pm }, io[2] = { 0 }; call(237, 0, h, 0, NULL, 2, in, io, NULL, NULL, NULL, NULL); *tracks = io[0], *pairs = io[1]; }
void vst_track_offset(short h, long off, short pm, short *tracks, short *pairs)
{ short in[4] = { 0, pm }, io[2] = { 0 }; (void)off; call(237, 0, h, 0, NULL, 4, in, io, NULL, NULL, NULL, NULL); *tracks = io[0], *pairs = io[1]; }
void v_getbitmap_info(short h, short ch, long *ax, long *ay, long *xo, long *yo, short *w, short *ht, short **bm)
{
	short in[1] = { ch }, io[10] = { 0 }, c[16];
	call(239, 0, h, 0, NULL, 1, in, io, NULL, NULL, NULL, c);
	*ax = long_at(io), *ay = long_at(io + 2), *xo = long_at(io + 4), *yo = long_at(io + 6);
	*w = io[8], *ht = io[9];
	*bm = ptr_at(c + 7);
}
void vqt_real_extent_unicode(short h, short x, short y, const short *s, short n, short *extent)
{ short pt[2] = { x, y }; call(240, 4200, h, 1, pt, n, (short *)s, NULL, extent, NULL, NULL, NULL); }
void v_killoutline(short h, void *comp) { call(242, 0, h, 0, NULL, 0, NULL, NULL, NULL, comp, NULL, NULL); }
short v_getoutline(short h, short ch, short *xy, char *bez_, short maxverts, short *numverts)
{ short in[2] = { ch, maxverts }, io[1] = { 0 }; call(243, 0, h, 0, NULL, 2, in, io, NULL, xy, bez_, NULL); *numverts = io[0]; return io[0] > 0; }
short v_get_outline(short h, short index, short xo, short yo, short *pts, char *flags, short max)
{ short in[4] = { index, xo, yo, max }, io[1] = { 0 }; call(243, 1, h, 0, NULL, 4, in, io, NULL, pts, flags, NULL); return io[0]; }
short v_fgetoutline(short h, short ch, short xo, short yo, short *pts, char *flags, short max)
{ short in[4] = { ch, xo, yo, max }, io[1] = { 0 }; call(243, 31, h, 0, NULL, 4, in, io, NULL, pts, flags, NULL); return io[0]; }
short vst_error(short h, short mode, short *ev) { short in[1] = { mode }; call(245, 0, h, 0, NULL, 1, in, NULL, NULL, ev, NULL, NULL); return 0; }
void vqt_advance(short h, short ch, short *ax, short *ay, short *xr, short *yr)
{ short in[1] = { ch }, po[4] = { 0 }; call(247, 0, h, 0, NULL, 1, in, NULL, po, NULL, NULL, NULL); *ax = po[0], *ay = po[1], *xr = po[2], *yr = po[3]; }
void vqt_advance32(short h, short ch, long *ax, long *ay)
{ short in[1] = { ch }, io[4] = { 0 }; call(247, 0, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); *ax = long_at(io), *ay = long_at(io + 2); }
short vq_devinfo(short h, short device, short *exists, char *file, char *name)
{ short in[1] = { device }, io[1] = { 0 }; call(248, 0, h, 0, NULL, 1, in, io, NULL, file, name, NULL); *exists = io[0]; return io[0]; }
short vq_ext_devinfo(short h, short device, short *exists, char *path, char *file, char *name)
{ short in[1] = { device }, io[1] = { 0 }; if (path) *path = 0; call(248, 4242, h, 0, NULL, 1, in, io, NULL, file, name, NULL); *exists = io[0]; return io[0]; }
void v_flushcache(short h) { f1(251, 0, h, 0); }
short vst_skew(short h, short s) { return f1(253, 0, h, s); }
void vqt_get_table(short h, short **map) { short c[16]; call(254, 0, h, 0, NULL, 0, NULL, NULL, NULL, NULL, NULL, c); *map = ptr_at(c + 7); }
void vqt_cachesize(short h, short which, long *size) { short in[1] = { which }, io[8] = { 0 }; call(255, 0, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL); *size = long_at(io); }
short vqt_cacheinfo(short h, short which, long *size, long *used, long *free_, long *largest)
{
	short in[1] = { which }, io[8] = { 0 };
	call(255, 100, h, 0, NULL, 1, in, io, NULL, NULL, NULL, NULL);
	*size = long_at(io), *used = long_at(io + 2), *free_ = long_at(io + 4), *largest = long_at(io + 6);
	return 1;
}
