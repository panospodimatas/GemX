/* linea.c - Line-A for programs recompiled for Gem-X: the ST's graphics primitives on GEM's screen
 * (tos.hyp coverage; <linea.h>)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The screen is GEM's framebuffer (screen.c's: 32 or 16 bits a pixel), written directly, as Line-A wrote
 * the ST's video memory; the copier shows it whole (the "direct" flag).  A colour is an ST colour index,
 * 0-15, shown in the ST palette (xbiosx.c: Setpalette, Setcolor); reading a pixel back finds its index.
 * The writing modes are the ST's: 0 replace, 1 transparent, 2 XOR, 3 reverse transparent.  Forms in memory
 * (BitBlt, copy raster) are the ST's planar ones; the screen is any form whose address is the screen's.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "fonthdr.h"
#include "tos.h"
#include "linea.h"

extern const Fonthead fnt_st_6x6, fnt_st_8x8, fnt_st_8x16;

static __LINEA vars;
static VDIESC esc;
static const __FONT *fonts[4];
static short contrl[16], intin[128], ptsin[256], intout[16], ptsout[16];
static long (*funcs[16])(void);

__LINEA *__aline;
const __FONT **__fonts;
long (**__funcs)(void);
LINEA *Linea;
VDIESC *Vdiesc;
const FONT_HDR **Fonts;

/* ---- the screen ------------------------------------------------------------------------------------ */

static struct {
	uint8_t		*fb;
	unsigned	w, h, bits;
	size_t		pitch;
	int		ok;
} S;

static int screen(void)
{
	void *fb;

	if (S.ok)
		return 1;
	if (tos_screen(&fb, &S.w, &S.h, &S.bits, &S.pitch) || (S.bits != 32 && S.bits != 16))
		return 0;
	S.fb = fb;
	S.ok = 1;
	return 1;
}

static uint32_t rgb_of(int index)
{
	uint32_t c = tos_st_rgb(index & 15);	/* 0x00RRGGBB */
	if (S.bits == 16)
		return (c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x001f);
	return c;
}

static int on_screen(int x, int y)
{
	int x0 = 0, y0 = 0, x1 = (int)S.w - 1, y1 = (int)S.h - 1;

	if (vars.CLIP) {
		if (vars.XMINCL > x0) x0 = vars.XMINCL;
		if (vars.YMINCL > y0) y0 = vars.YMINCL;
		if (vars.XMAXCL < x1) x1 = vars.XMAXCL;
		if (vars.YMAXCL < y1) y1 = vars.YMAXCL;
	}
	return x >= x0 && x <= x1 && y >= y0 && y <= y1;
}

static uint32_t raw_get(int x, int y)
{
	uint8_t *p = S.fb + (size_t)y * S.pitch;
	return S.bits == 32 ? ((uint32_t *)p)[x] & 0xffffff : ((uint16_t *)p)[x];
}

static void raw_put(int x, int y, uint32_t v)
{
	uint8_t *p = S.fb + (size_t)y * S.pitch;
	if (S.bits == 32)
		((uint32_t *)p)[x] = v | 0xff000000u;
	else
		((uint16_t *)p)[x] = (uint16_t)v;
}

/* a pixel's colour index: the palette's entry it shows, 0 none */
static int index_at(int x, int y)
{
	uint32_t v = raw_get(x, y);
	for (int i = 0; i < 16; i++)
		if (rgb_of(i) == v)
			return i;
	return 0;
}

/* one pixel in a writing mode: on is the pattern's (or the line's) bit there */
static void plot(int x, int y, int color, int on, int mode)
{
	if (!on_screen(x, y))
		return;
	switch (mode & 3) {
	case 0:				/* replace: the background (0) where the pattern is off */
		raw_put(x, y, rgb_of(on ? color : 0));
		break;
	case 1:				/* transparent */
		if (on)
			raw_put(x, y, rgb_of(color));
		break;
	case 2:				/* XOR: the index's bits flipped */
		if (on)
			raw_put(x, y, rgb_of(index_at(x, y) ^ (color ? color : 15)));
		break;
	case 3:				/* reverse transparent */
		if (!on)
			raw_put(x, y, rgb_of(color));
		break;
	}
}

static int color_bits(void)
{
	return (vars.COLBIT0 & 1) | (vars.COLBIT1 & 1) << 1 | (vars.COLBIT2 & 1) << 2 | (vars.COLBIT3 & 1) << 3;
}

static int pattern_on(int x, int y)
{
	if (!vars.PATPTR)
		return 1;
	unsigned short w = (unsigned short)vars.PATPTR[y & vars.PATMSK];
	return (w >> (15 - (x & 15))) & 1;
}

static void span(int x1, int x2, int y, int color)
{
	if (x1 > x2) {
		int t = x1;
		x1 = x2, x2 = t;
	}
	for (int x = x1; x <= x2; x++)
		plot(x, y, color, pattern_on(x, y), vars.WMODE);
}

/* ---- $A000 .. $A00F ----------------------------------------------------------------------------------- */

__LINEA *linea0(void)
{
	if (!__aline) {
		vars.CONTRL = contrl, vars.INTIN = intin, vars.PTSIN = ptsin;
		vars.INTOUT = intout, vars.PTSOUT = ptsout;
		vars.LNMASK = -1, vars.LSTLIN = -1;
		fonts[0] = (const __FONT *)&fnt_st_6x6;
		fonts[1] = (const __FONT *)&fnt_st_8x8;
		fonts[2] = (const __FONT *)&fnt_st_8x16;
		__aline = Linea = &vars;
		__fonts = Fonts = fonts;
		__funcs = funcs;
		Vdiesc = &esc;
	}
	vars.VPLANES = 4;
	if (screen()) {
		vars.VWRAP = (short)(S.pitch > 32767 ? 32767 : S.pitch);
		esc.v_rez_hz = (short)S.w, esc.v_rez_vt = (short)S.h, esc.bytes_lin = vars.VWRAP;
	}
	esc.v_cel_ht = 16, esc.v_cel_wr = (short)(vars.VWRAP * 16);
	esc.v_cel_mx = (short)(esc.v_rez_hz / 8 - 1), esc.v_cel_my = (short)(esc.v_rez_vt / 16 - 1);
	esc.cur_font = esc.def_font = fonts[2];
	esc.font_ring[0] = fonts[0], esc.font_ring[1] = fonts[1], esc.font_ring[2] = fonts[2];
	esc.font_count = 3;
	esc.v_fnt_ad = fnt_st_8x16.dat_table, esc.v_off_ad = fnt_st_8x16.off_table;
	esc.v_fnt_st = 0, esc.v_fnt_nd = 255, esc.v_fnt_wd = 256;
	return &vars;
}

void linea1(void)
{
	if (screen() && on_screen(vars.PTSIN[0], vars.PTSIN[1]))
		raw_put(vars.PTSIN[0], vars.PTSIN[1], rgb_of(vars.INTIN[0]));
}

short linea2(void)
{
	if (!screen() || vars.PTSIN[0] < 0 || vars.PTSIN[1] < 0 || vars.PTSIN[0] >= (int)S.w || vars.PTSIN[1] >= (int)S.h)
		return 0;
	return (short)index_at(vars.PTSIN[0], vars.PTSIN[1]);
}

void linea3(void)
{
	int x = vars.X1, y = vars.Y1, dx = abs(vars.X2 - x), dy = -abs(vars.Y2 - y);
	int sx = x < vars.X2 ? 1 : -1, sy = y < vars.Y2 ? 1 : -1, err = dx + dy, color = color_bits();
	unsigned short mask = (unsigned short)vars.LNMASK;

	if (!screen())
		return;
	for (;;) {
		int last = x == vars.X2 && y == vars.Y2;
		mask = (unsigned short)(mask << 1 | mask >> 15);
		if (!last || vars.LSTLIN)
			plot(x, y, color, mask & 1, vars.WMODE);
		if (last)
			break;
		int e2 = 2 * err;
		if (e2 >= dy)
			err += dy, x += sx;
		if (e2 <= dx)
			err += dx, y += sy;
	}
	vars.LNMASK = (short)mask;
}

void linea4(void)
{
	if (screen())
		span(vars.X1, vars.X2, vars.Y1, color_bits());
}

void linea5(void)
{
	int y1 = vars.Y1 < vars.Y2 ? vars.Y1 : vars.Y2, y2 = vars.Y1 < vars.Y2 ? vars.Y2 : vars.Y1;
	if (!screen())
		return;
	for (int y = y1; y <= y2; y++)
		span(vars.X1, vars.X2, y, color_bits());
}

/* one scan line (Y1) of the polygon PTSIN's CONTRL[1] points: its spans between the edges' crossings */
void linea6(void)
{
	int n = vars.CONTRL[1], y = vars.Y1, xs[256], k = 0;

	if (!screen() || n < 2 || n > 128)
		return;
	for (int i = 0; i < n; i++) {
		int x1 = vars.PTSIN[2 * i], y1 = vars.PTSIN[2 * i + 1];
		int x2 = vars.PTSIN[2 * ((i + 1) % n)], y2 = vars.PTSIN[2 * ((i + 1) % n) + 1];
		if (y1 == y2 || y < (y1 < y2 ? y1 : y2) || y >= (y1 < y2 ? y2 : y1))
			continue;
		xs[k++] = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
	}
	for (int i = 1; i < k; i++)
		for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) {
			int t = xs[j];
			xs[j] = xs[j - 1], xs[j - 1] = t;
		}
	for (int i = 0; i + 1 < k; i += 2)
		span(xs[i], xs[i + 1], y, color_bits());
}

/* ---- forms: the ST's planar ones, or the screen ------------------------------------------------------- */

static int is_screen(const void *form)
{
	return S.ok && (const uint8_t *)form >= S.fb && (const uint8_t *)form < S.fb + S.pitch * S.h;
}

/* a form's pixel's index: planes of words, nxwd bytes from one plane's word to the next pixel group's,
 * nxln a line, nxpl from one plane to the next */
static int form_get(const void *form, int x, int y, int planes, int nxwd, int nxln, int nxpl)
{
	if (is_screen(form))
		return (x >= 0 && y >= 0 && x < (int)S.w && y < (int)S.h) ? index_at(x, y) : 0;
	const uint8_t *row = (const uint8_t *)form + (long)y * nxln + (long)(x >> 4) * nxwd;
	int v = 0;
	for (int p = 0; p < planes; p++) {
		unsigned short w = *(const unsigned short *)(row + (long)p * nxpl);
		v |= ((w >> (15 - (x & 15))) & 1) << p;
	}
	return v;
}

static void form_put(void *form, int x, int y, int planes, int nxwd, int nxln, int nxpl, int v)
{
	if (is_screen(form)) {
		if (on_screen(x, y))
			raw_put(x, y, rgb_of(v));
		return;
	}
	uint8_t *row = (uint8_t *)form + (long)y * nxln + (long)(x >> 4) * nxwd;
	for (int p = 0; p < planes; p++) {
		unsigned short *w = (unsigned short *)(row + (long)p * nxpl), bit = (unsigned short)(0x8000 >> (x & 15));
		*w = (unsigned short)(((v >> p) & 1) ? *w | bit : *w & ~bit);
	}
}

/* a logic operation, 0-15, on a source and a destination bit */
static int logic(int op, int s, int d)
{
	return (op >> (3 - (s << 1 | d))) & 1;
}

void linea7(BITBLT *b)
{
	screen();
	for (int y = 0; y < b->b_ht; y++)
		for (int x = 0; x < b->b_wd; x++) {
			int sx = b->s_xmin + x, sy = b->s_ymin + y, dx = b->d_xmin + x, dy = b->d_ymin + y;
			int s = b->s_form ? form_get(b->s_form, sx, sy, b->plane_ct, b->s_nxwd, b->s_nxln, b->s_nxpl) : 0;
			int d = form_get(b->d_form, dx, dy, b->plane_ct, b->d_nxwd, b->d_nxln, b->d_nxpl), r = 0;
			for (int p = 0; p < b->plane_ct; p++) {
				int op = b->op_tab[((b->fg_col >> p) & 1) << 1 | ((b->bg_col >> p) & 1)] & 15;
				int sbit = (s >> p) & 1;
				if (b->p_addr) {		/* a pattern ANDed with the source */
					unsigned short pw = (unsigned short)b->p_addr[(dy & b->p_mask) * (b->p_nxln / 2)];
					sbit &= (pw >> (15 - (dx & 15))) & 1;
				}
				r |= logic(op, sbit, (d >> p) & 1) << p;
			}
			form_put(b->d_form, dx, dy, b->plane_ct, b->d_nxwd, b->d_nxln, b->d_nxpl, r);
		}
}

/* one character from a font's form: SOURCEX, SOURCEY, DELX, DELY of FBASE (FWIDTH bytes a line, 16-bit
 * words, the leftmost pixel a word's bit 15) to DESTX, DESTY, in TEXTFG on TEXTBG */
void linea8(void)
{
	const uint16_t *f = vars.FBASE;
	if (!screen() || !f)
		return;
	for (int y = 0; y < vars.DELY; y++)
		for (int x = 0; x < vars.DELX; x++) {
			int sx = vars.SOURCEX + x, sy = vars.SOURCEY + y;
			int on = (f[(long)sy * (vars.FWIDTH / 2) + (sx >> 4)] >> (15 - (sx & 15))) & 1;
			int px = vars.DESTX + x, py = vars.DESTY + y;
			if ((vars.STYLE & 8) && y == vars.DELY - 1)
				on = 1;			/* underlined */
			if (!on_screen(px, py))
				continue;
			switch (vars.WMODE & 3) {
			case 0: raw_put(px, py, rgb_of(on ? vars.TEXTFG : vars.TEXTBG)); break;
			case 1: if (on) raw_put(px, py, rgb_of(vars.TEXTFG)); break;
			case 2: if (on) raw_put(px, py, rgb_of(index_at(px, py) ^ 15)); break;
			case 3: if (!on) raw_put(px, py, rgb_of(vars.TEXTFG)); break;
			}
		}
}

/* the mouse is GEM's: its shown/hidden count and form kept for the program */
static int hidden;
static MFORM mform;

void linea9(void)
{
	if (vars.INTIN[0] == 0)
		hidden = 0;
	else if (hidden > 0)
		hidden--;
	esc.m_hid_ct = (short)hidden;
}

void lineaa(void)
{
	esc.m_hid_ct = (short)++hidden;
}

void lineab(void)
{
	memcpy(&mform, vars.INTIN, sizeof(mform));
	esc.m_pos_hx = mform.mf_xhot, esc.m_pos_hy = mform.mf_yhot;
}

/* sprites: sixteen by sixteen, the background under it saved (libtos's, the save block its key) */
#define SAVES 16
static struct { const void *ssb; int x, y; uint32_t px[16][16]; int used; } saves[SAVES];

void lineac(void *ssb)
{
	for (int i = 0; i < SAVES; i++)
		if (saves[i].used && saves[i].ssb == ssb) {
			for (int y = 0; y < 16; y++)
				for (int x = 0; x < 16; x++)
					if (on_screen(saves[i].x + x, saves[i].y + y))
						raw_put(saves[i].x + x, saves[i].y + y, saves[i].px[y][x]);
			saves[i].used = 0;
			return;
		}
}

void linead(short x, short y, const SDB *sdb, void *ssb)
{
	int slot = -1;
	if (!screen() || !sdb)
		return;
	x = (short)(x - sdb->xhot), y = (short)(y - sdb->yhot);
	for (int i = 0; i < SAVES && slot < 0; i++)
		if (!saves[i].used || saves[i].ssb == ssb)
			slot = i;
	if (slot >= 0) {
		saves[slot].ssb = ssb, saves[slot].x = x, saves[slot].y = y, saves[slot].used = 1;
		for (int j = 0; j < 16; j++)
			for (int i = 0; i < 16; i++)
				saves[slot].px[j][i] = on_screen(x + i, y + j) ? raw_get(x + i, y + j) : 0;
	}
	for (int j = 0; j < 16; j++) {
		unsigned short m = (unsigned short)sdb->image[2 * j], d = (unsigned short)sdb->image[2 * j + 1];
		for (int i = 0; i < 16; i++) {
			int mb = (m >> (15 - i)) & 1, db = (d >> (15 - i)) & 1;
			if (!on_screen(x + i, y + j))
				continue;
			if (sdb->form == -1) {		/* XOR form */
				if (mb)
					raw_put(x + i, y + j, rgb_of(sdb->bgcol));
				if (db)
					raw_put(x + i, y + j, rgb_of(index_at(x + i, y + j) ^ (sdb->fgcol & 15)));
			} else {			/* VDI form */
				if (mb)
					raw_put(x + i, y + j, rgb_of(sdb->bgcol));
				if (db)
					raw_put(x + i, y + j, rgb_of(sdb->fgcol));
			}
		}
	}
}

/* copy raster: INTIN[0] the logic operation (COPYTRAN 0) or the writing mode (COPYTRAN 1, INTIN[1..2] the
 * colours of a monochrome source); PTSIN the source's and the destination's corners; the MFDBs' addresses
 * at CONTRL[7..10] and CONTRL[11..14] (<linea.h>) */
struct mfdb { void *fd_addr; short fd_w, fd_h, fd_wdwidth, fd_stand, fd_nplanes, r1, r2, r3; };

void lineae(void)
{
	struct mfdb *src, *dst;
	memcpy(&src, &vars.CONTRL[7], sizeof(src));
	memcpy(&dst, &vars.CONTRL[11], sizeof(dst));
	if (!screen() || !src || !dst)
		return;
	int w = vars.PTSIN[2] - vars.PTSIN[0] + 1, h = vars.PTSIN[3] - vars.PTSIN[1] + 1;
	void *sf = src->fd_addr ? src->fd_addr : S.fb, *df = dst->fd_addr ? dst->fd_addr : S.fb;
	int sp = src->fd_addr ? src->fd_nplanes : 4, dp = dst->fd_addr ? dst->fd_nplanes : 4;
	int snl = src->fd_wdwidth * 2 * (src->fd_nplanes ? src->fd_nplanes : 1), dnl = dst->fd_wdwidth * 2 * (dp ? dp : 1);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int sx = vars.PTSIN[0] + x, sy = vars.PTSIN[1] + y, dx = vars.PTSIN[4] + x, dy = vars.PTSIN[5] + y;
			/* the ST's interleaved planes: a group of planes words, nxwd 2 * planes, nxpl 2 */
			int s = form_get(sf, sx, sy, sp, 2 * sp, snl, 2);
			int d = form_get(df, dx, dy, dp, 2 * dp, dnl, 2), r = 0;
			if (vars.COPYTRAN) {		/* monochrome source in two colours, a writing mode */
				int on = s & 1, fg = vars.INTIN[1], bg = vars.INTIN[2];
				switch (vars.INTIN[0] & 3) {
				case 0: r = on ? fg : bg; break;
				case 1: r = on ? fg : d; break;
				case 2: r = on ? d ^ 15 : d; break;
				case 3: r = on ? d : fg; break;
				}
			} else {
				for (int p = 0; p < 4; p++)
					r |= logic(vars.INTIN[0] & 15, (s >> p) & 1, (d >> p) & 1) << p;
			}
			form_put(df, dx, dy, dp, 2 * dp, dnl, 2, r);
		}
}

/* seed fill from PTSIN[0..1]: INTIN[0] < 0 fills the seed's colour's area, else up to that colour; in the
 * fill pattern and the colour bits; SEEDABORT asked between lines */
void lineaf(void)
{
	int sx = vars.PTSIN[0], sy = vars.PTSIN[1], edge = vars.INTIN[0], color = color_bits();
	if (!screen() || !on_screen(sx, sy))
		return;
	int seed = index_at(sx, sy), w = (int)S.w, h = (int)S.h;
	uint8_t *done = calloc((size_t)w * h, 1);
	int *stack = malloc(sizeof(int) * 2 * 65536), top = 0;
	if (!done || !stack) {
		free(done), free(stack);
		return;
	}
#define FILLABLE(x, y) (on_screen(x, y) && !done[(y) * w + (x)] && \
			(edge < 0 ? index_at(x, y) == seed : index_at(x, y) != (edge & 15)))
	stack[top++] = sx, stack[top++] = sy;
	while (top) {
		int y = stack[--top], x = stack[--top], l = x, r = x;
		if (!FILLABLE(x, y))
			continue;
		while (FILLABLE(l - 1, y))
			l--;
		while (FILLABLE(r + 1, y))
			r++;
		for (int i = l; i <= r; i++) {
			done[y * w + i] = 1;
			plot(i, y, color, pattern_on(i, y), vars.WMODE);
		}
		if (vars.SEEDABORT && vars.SEEDABORT())
			break;
		for (int ny = y - 1; ny <= y + 1; ny += 2)
			if (ny >= 0 && ny < h)
				for (int i = l; i <= r; i++)
					if (FILLABLE(i, ny) && top < 2 * 65536 - 2)
						stack[top++] = i, stack[top++] = ny;
	}
#undef FILLABLE
	free(done), free(stack);
}

/* ---- Pure C's names ------------------------------------------------------------------------------------ */

void linea_init(void)
{
	linea0();
}

void put_pixel(int x, int y, int color)
{
	linea0();
	vars.PTSIN[0] = (short)x, vars.PTSIN[1] = (short)y, vars.INTIN[0] = (short)color;
	linea1();
}

int get_pixel(int x, int y)
{
	linea0();
	vars.PTSIN[0] = (short)x, vars.PTSIN[1] = (short)y;
	return linea2();
}

void draw_line(int x1, int y1, int x2, int y2)
{
	vars.X1 = (short)x1, vars.Y1 = (short)y1, vars.X2 = (short)x2, vars.Y2 = (short)y2;
	linea3();
}

void horizontal_line(int x1, int y1, int x2)
{
	vars.X1 = (short)x1, vars.Y1 = (short)y1, vars.X2 = (short)x2;
	linea4();
}

void filled_rect(int x1, int y1, int x2, int y2)
{
	vars.X1 = (short)x1, vars.Y1 = (short)y1, vars.X2 = (short)x2, vars.Y2 = (short)y2;
	linea5();
}

void filled_polygon(int *xy, int count)
{
	int ymin = 32767, ymax = -32768;
	if (count > 128)
		count = 128;
	for (int i = 0; i < count; i++) {
		vars.PTSIN[2 * i] = (short)xy[2 * i], vars.PTSIN[2 * i + 1] = (short)xy[2 * i + 1];
		ymin = xy[2 * i + 1] < ymin ? xy[2 * i + 1] : ymin;
		ymax = xy[2 * i + 1] > ymax ? xy[2 * i + 1] : ymax;
	}
	vars.CONTRL[1] = (short)count;
	for (int y = ymin; y <= ymax; y++) {
		vars.Y1 = (short)y;
		linea6();
	}
}

void bit_blt(BITBLT *b)
{
	linea7(b);
}

/* a character of the current font (Vdiesc's cur_font): its place in the font's form, then the blitter */
void text_blt(int x, int y, unsigned char c)
{
	const __FONT *f;
	linea0();
	f = esc.cur_font ? esc.cur_font : fonts[2];
	if (c < f->first_ade || c > f->last_ade)
		return;
	int i = c - f->first_ade;
	vars.FBASE = f->dat_table, vars.FWIDTH = (short)f->form_width;
	vars.SOURCEX = (short)f->off_table[i], vars.SOURCEY = 0;
	vars.DELX = (short)(f->off_table[i + 1] - f->off_table[i]), vars.DELY = (short)f->form_height;
	vars.DESTX = (short)x, vars.DESTY = (short)y;
	linea8();
}

void show_mouse(int flag)
{
	vars.INTIN[0] = (short)flag;
	linea9();
}

void hide_mouse(void)
{
	lineaa();
}

void transform_mouse(MFORM *m)
{
	memcpy(vars.INTIN, m, sizeof(*m));
	lineab();
}

void undraw_sprite(SFORM *ssb)
{
	lineac(ssb);
}

void draw_sprite(int x, int y, SDB *sdb, SFORM *ssb)
{
	linead((short)x, (short)y, sdb, ssb);
}

void copy_raster(void)
{
	lineae();
}

void seed_fill(int x, int y, int color)
{
	vars.PTSIN[0] = (short)x, vars.PTSIN[1] = (short)y, vars.INTIN[0] = (short)color;
	lineaf();
}
