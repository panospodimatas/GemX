/* linea68.c - GEM68's Line-A: an Atari program's $A000-$A00F, on libtos's Line-A (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The program's Line-A variables are the 68000's, big-endian, at LINEA_VARS (gem68.h): each call takes
 * them into libtos's (<linea.h>), with the arrays and the pattern they point to, calls libtos's Line-A --
 * which draws on GEM's screen, as a program recompiled for GemX draws (linea.c) -- and gives the line mask
 * and an answer back.  The screen is the program's screen address (Physbase's SCREEN) or GEM's; a form
 * elsewhere in the 68000's memory (BitBlt's, copy raster's) is word-swapped into a native copy and back.
 * The three ST system fonts are copied into the 68000's memory at $A000 (A1's table), their forms in the
 * 68000's order; a text blit from one of them uses libtos's own.  The palette is the ST high resolution's:
 * colour 0 white, 1 black, as Getrez says.  SEEDABORT is the program's routine, called (g68_call).
 */
#include <stdlib.h>
#include <string.h>

#include <linea.h>
#include <osbind.h>
#include "gem68.h"
#include "m68k.h"

/* the 68000's LINEA structure's offsets (<linea.h>'s fields in the Atari's layout) */
enum {
	VPLANES = 0, VWRAP = 2, CONTRL = 4, INTIN = 8, PTSIN = 12, INTOUT = 16, PTSOUT = 20, COLBIT0 = 24,
	LSTLIN = 32, LNMASK = 34, WMODE = 36, X1 = 38, Y1 = 40, X2 = 42, Y2 = 44, PATPTR = 46, PATMSK = 50,
	MFILL = 52, CLIP = 54, XMINCL = 56, YMINCL = 58, XMAXCL = 60, YMAXCL = 62, SOURCEX = 72, SOURCEY = 74,
	DESTX = 76, DESTY = 78, DELX = 80, DELY = 82, FBASE = 84, FWIDTH = 88, STYLE = 90, TEXTFG = 106,
	TEXTBG = 114, COPYTRAN = 116, SEEDABORT = 118,
};

#define V(o)	(LINEA_VARS + (o))

static __LINEA *L;
static short pattern[256], font_rows[64 * 1024];
static uint32_t font68[3];			/* the fonts' headers in the 68000's memory */
static uint32_t seed_abort68;

static int seed_abort(void)
{
	return seed_abort68 ? (int)g68_call(seed_abort68, 0) : 0;
}

/* a font's header and form into the 68000's memory: its words big-endian, its pointers the 68000's */
static uint32_t font_to68(const FONT_HDR *f)
{
	int n = f->last_ade - f->first_ade + 2;
	size_t form = (size_t)f->form_width * f->form_height;
	uint32_t h = g68_alloc_mode(92 + 2u * (uint32_t)n + (uint32_t)form, 3);	/* GEM68's own: Fast RAM, not a program's TPA */
	if (!h)
		return 0;
	uint32_t off = h + 92, dat = off + 2u * (uint32_t)n;
	ww(h, (uint16_t)f->font_id), ww(h + 2, (uint16_t)f->size);
	for (int k = 0; k < 32; k++)
		wb(h + 4 + (uint32_t)k, (uint8_t)f->name[k]);
	const unsigned short *w16 = &f->first_ade;		/* first_ade .. flags: 16 words */
	for (int k = 0; k < 16; k++)
		ww(h + 36 + 2u * (uint32_t)k, w16[k]);
	wl(h + 68, 0), wl(h + 72, off), wl(h + 76, dat);	/* hor_table, off_table, dat_table */
	ww(h + 80, f->form_width), ww(h + 82, f->form_height);
	wl(h + 84, 0), ww(h + 88, 0);				/* next_font, reserved */
	for (int k = 0; k < n; k++)
		ww(off + 2u * (uint32_t)k, f->off_table[k]);
	for (size_t k = 0; k < form / 2; k++)
		ww(dat + 2u * (uint32_t)k, f->dat_table[k]);
	return h;
}

/* the 68000's variables into libtos's; the arrays and the pattern copied */
static void vars_in(void)
{
	static short intin[256], ptsin[512];
	uint32_t ai = rl(V(INTIN)), ap = rl(V(PTSIN)), pat = rl(V(PATPTR)), fb = rl(V(FBASE));
	for (int k = 0; k < 256 && ai; k++)
		intin[k] = (int16_t)rw(ai + 2u * (uint32_t)k);
	for (int k = 0; k < 512 && ap; k++)
		ptsin[k] = (int16_t)rw(ap + 2u * (uint32_t)k);
	L->INTIN = intin, L->PTSIN = ptsin;
	L->COLBIT0 = (int16_t)rw(V(COLBIT0)), L->COLBIT1 = (int16_t)rw(V(COLBIT0 + 2));
	L->COLBIT2 = (int16_t)rw(V(COLBIT0 + 4)), L->COLBIT3 = (int16_t)rw(V(COLBIT0 + 6));
	L->LSTLIN = (int16_t)rw(V(LSTLIN)), L->LNMASK = (int16_t)rw(V(LNMASK)), L->WMODE = (int16_t)rw(V(WMODE));
	L->X1 = (int16_t)rw(V(X1)), L->Y1 = (int16_t)rw(V(Y1)), L->X2 = (int16_t)rw(V(X2)), L->Y2 = (int16_t)rw(V(Y2));
	L->PATMSK = (int16_t)rw(V(PATMSK)), L->MFILL = (int16_t)rw(V(MFILL));
	for (int k = 0; k <= (L->PATMSK & 255) && pat; k++)
		pattern[k] = (int16_t)rw(pat + 2u * (uint32_t)k);
	L->PATPTR = pat ? pattern : NULL;
	L->CLIP = (int16_t)rw(V(CLIP)), L->XMINCL = (int16_t)rw(V(XMINCL)), L->YMINCL = (int16_t)rw(V(YMINCL));
	L->XMAXCL = (int16_t)rw(V(XMAXCL)), L->YMAXCL = (int16_t)rw(V(YMAXCL));
	L->SOURCEX = (int16_t)rw(V(SOURCEX)), L->SOURCEY = (int16_t)rw(V(SOURCEY));
	L->DESTX = (int16_t)rw(V(DESTX)), L->DESTY = (int16_t)rw(V(DESTY));
	L->DELX = (int16_t)rw(V(DELX)), L->DELY = (int16_t)rw(V(DELY)), L->FWIDTH = (int16_t)rw(V(FWIDTH));
	L->STYLE = (int16_t)rw(V(STYLE)), L->TEXTFG = (int16_t)rw(V(TEXTFG)), L->TEXTBG = (int16_t)rw(V(TEXTBG));
	L->COPYTRAN = (int16_t)rw(V(COPYTRAN));
	seed_abort68 = rl(V(SEEDABORT));
	L->SEEDABORT = seed_abort68 ? seed_abort : NULL;
	/* the font form: one of ours (libtos's own), or the program's rows, swapped */
	L->FBASE = NULL;
	for (int k = 0; k < 3; k++)
		if (font68[k] && fb == rl(font68[k] + 76))
			L->FBASE = Fonts[k]->dat_table;
	if (!L->FBASE && fb && L->FWIDTH > 0) {
		size_t words = (size_t)(L->SOURCEY + L->DELY) * (size_t)L->FWIDTH / 2;
		if (words > sizeof(font_rows) / 2)
			words = sizeof(font_rows) / 2;
		for (size_t k = 0; k < words; k++)
			font_rows[k] = (int16_t)rw(fb + 2u * (uint32_t)k);
		L->FBASE = font_rows;
	}
}

/* a 68000's form: the screen (its screen's address or none), or a native copy of its first rows */
struct form68 { uint32_t at; void *host; size_t words; };

static void *form_in(struct form68 *f, uint32_t at, long rows, long nxln)
{
	f->at = at, f->host = NULL, f->words = 0;
	if (!at || at == SCREEN || at == rl(0x44E))	/* _v_bas_ad: Logbase's */
		return Physbase();
	f->words = (size_t)(rows > 0 ? rows : 0) * (size_t)(nxln > 0 ? nxln : 0) / 2;
	f->host = malloc(f->words * 2 + 2);
	for (size_t k = 0; f->host && k < f->words; k++)
		((short *)f->host)[k] = (int16_t)rw(at + 2u * (uint32_t)k);
	return f->host;
}

static void form_out(struct form68 *f, int write_back)
{
	for (size_t k = 0; write_back && f->host && k < f->words; k++)
		ww(f->at + 2u * (uint32_t)k, (uint16_t)((short *)f->host)[k]);
	free(f->host);
	f->host = NULL;
}

static void bitblt68(uint32_t b)
{
	BITBLT x;
	struct form68 s, d;
	memset(&x, 0, sizeof(x));
	x.b_wd = (int16_t)rw(b), x.b_ht = (int16_t)rw(b + 2), x.plane_ct = (int16_t)rw(b + 4);
	x.fg_col = (int16_t)rw(b + 6), x.bg_col = (int16_t)rw(b + 8);
	for (int k = 0; k < 4; k++)
		x.op_tab[k] = (char)rb(b + 10 + (uint32_t)k);
	x.s_xmin = (int16_t)rw(b + 14), x.s_ymin = (int16_t)rw(b + 16);
	x.s_nxwd = (int16_t)rw(b + 22), x.s_nxln = (int16_t)rw(b + 24), x.s_nxpl = (int16_t)rw(b + 26);
	x.d_xmin = (int16_t)rw(b + 28), x.d_ymin = (int16_t)rw(b + 30);
	x.d_nxwd = (int16_t)rw(b + 36), x.d_nxln = (int16_t)rw(b + 38), x.d_nxpl = (int16_t)rw(b + 40);
	uint32_t p = rl(b + 42);
	x.p_nxln = (int16_t)rw(b + 46), x.p_nxpl = (int16_t)rw(b + 48), x.p_mask = (int16_t)rw(b + 50);
	if (p) {
		for (int k = 0; k <= (x.p_mask & 255); k++)
			pattern[k] = (int16_t)rw(p + 2u * (uint32_t)k * (uint32_t)(x.p_nxln / 2 > 0 ? x.p_nxln / 2 : 1));
		x.p_addr = pattern, x.p_nxln = 2;
	}
	x.s_form = form_in(&s, rl(b + 18), x.s_ymin + x.b_ht, x.s_nxln);
	x.d_form = form_in(&d, rl(b + 32), x.d_ymin + x.b_ht, x.d_nxln);
	linea7(&x);
	form_out(&s, 0);
	form_out(&d, 1);
}

/* copy raster's MFDBs: the 68000's (a long and words), at CONTRL[7..8] and [9..10] */
static void raster68(void)
{
	uint32_t c = rl(V(CONTRL));
	struct { void *addr; short w, h, wd, stand, planes, r1, r2, r3; } m[2];
	struct form68 f[2];
	for (int k = 0; k < 2; k++) {
		uint32_t at = c ? rl(c + 14 + 4u * (uint32_t)k) : 0;
		memset(&m[k], 0, sizeof(m[k]));
		if (at) {
			m[k].w = (int16_t)rw(at + 4), m[k].h = (int16_t)rw(at + 6), m[k].wd = (int16_t)rw(at + 8);
			m[k].stand = (int16_t)rw(at + 10), m[k].planes = (int16_t)rw(at + 12);
			uint32_t fa = rl(at);
			m[k].addr = fa && fa != SCREEN ? form_in(&f[k], fa, m[k].h, (long)m[k].wd * 2 * m[k].planes) : NULL;
			if (!fa || fa == SCREEN)
				f[k].host = NULL, f[k].words = 0;
		} else
			f[k].host = NULL, f[k].words = 0;
	}
	void *src = &m[0], *dst = &m[1];
	memcpy(&L->CONTRL[7], &src, sizeof(src));
	memcpy(&L->CONTRL[11], &dst, sizeof(dst));
	linea0();
	lineae();
	form_out(&f[0], 0);
	form_out(&f[1], 1);
}

void linea(uint16_t op)
{
	op &= 0x0F;
	if (!L) {
		static const unsigned short mono[16] = { 0x777, 0x000 };	/* ST high's: white, black */
		L = linea0();
		Setpalette(mono);
		for (int k = 0; k < 3; k++)
			font68[k] = font_to68(Fonts[k]);
		uint32_t tab = LINEA_VARS + 0x100;			/* A1: the fonts */
		for (int k = 0; k < 3; k++)
			wl(tab + 4u * (uint32_t)k, font68[k]);
		/* A2: the sixteen routines' addresses, as TOS's -- a program may JSR one instead of its $A00n (HiSoft
		 * BASIC's compiled programs: the empty table sent them to address 0 and a line-F bomb, 2026-12-01);
		 * each a stub in the ROM, $A00n and RTS, so the call comes here all the same */
		for (uint32_t k = 0; k < 16; k++) {
			uint32_t stub = LINEA_STUBS + 4u * k;
			ww(stub, (uint16_t)(0xA000 | k));
			ww(stub + 2, 0x4E75);
			wl(LINEA_VARS + 0x200 + 4u * k, stub);
		}
		/* the arrays the variables point to, as TOS's VDI's: CONTRL 16, INTIN 128, PTSIN 256, INTOUT and PTSOUT 16 words */
		static const struct { int off, words; } arr[] = { { CONTRL, 16 }, { INTIN, 128 }, { PTSIN, 256 },
								    { INTOUT, 16 }, { PTSOUT, 16 } };
		for (size_t k = 0; k < sizeof(arr) / sizeof(arr[0]); k++) {
			uint32_t a = g68_alloc_mode(2u * (uint32_t)arr[k].words, 3);	/* (Fast RAM, as the fonts) */
			if (a)
				memset(G.mem + A(a), 0, 2u * (uint32_t)arr[k].words);
			wl(V(arr[k].off), a);
		}
		ww(V(LNMASK), 0xFFFF);
		ww(V(LSTLIN), 0xFFFF);
	}
	if (op == 0) {				/* $A000: A0 D0 the variables, A1 the fonts, A2 the routines */
		m68k_set_reg(M68K_REG_D0, LINEA_VARS);
		m68k_set_reg(M68K_REG_A0, LINEA_VARS);
		m68k_set_reg(M68K_REG_A1, LINEA_VARS + 0x100);
		m68k_set_reg(M68K_REG_A2, LINEA_VARS + 0x200);
		/* the screen's memory (SCREEN): one plane, as the high resolution's, the display's size -- a program
		 * drawing its windows into it by VWRAP (ALICE) is shown in them (aes68.c g68_screen_flush) */
		int w = Vdiesc && Vdiesc->v_rez_hz > 0 ? Vdiesc->v_rez_hz : 640;
		int h = Vdiesc && Vdiesc->v_rez_vt > 0 ? Vdiesc->v_rez_vt : 400;
		uint32_t wrap = (uint32_t)(w + 15) / 16 * 2;
		if (wrap * (uint32_t)h > ROM_BASE - SCREEN)
			h = (int)((ROM_BASE - SCREEN) / wrap);
		G.fb_wrap = wrap, G.fb_h = (uint32_t)h, G.fb_bytes = wrap * (uint32_t)h;
		ww(V(VPLANES), 1);
		ww(V(VWRAP), (uint16_t)wrap);
		ww(LINEA_VARS - 46, 16);	/* v_cel_ht: the text cell, 8 by 16 */
		ww(LINEA_VARS - 44, (uint16_t)(w / 8 - 1));	/* v_cel_mx, v_cel_my: the columns, rows */
		ww(LINEA_VARS - 42, (uint16_t)(h / 16 - 1));
		ww(LINEA_VARS - 40, (uint16_t)(wrap * 16));	/* v_cel_wr: a text line's bytes */
		ww(LINEA_VARS - 12, (uint16_t)w), ww(LINEA_VARS - 4, (uint16_t)h);	/* v_rez_hz, v_rez_vt */
		ww(LINEA_VARS - 2, (uint16_t)wrap);	/* bytes_lin */
		wl(LINEA_VARS - 22, font68[2]);				/* the current font: 8x16 */
		return;
	}
	vars_in();
	switch (op) {
	case 1: linea1(); break;
	case 2: m68k_set_reg(M68K_REG_D0, (unsigned)(uint16_t)linea2()); break;
	case 3: linea3(); ww(V(LNMASK), (uint16_t)L->LNMASK); break;
	case 4: linea4(); break;
	case 5: linea5(); break;
	case 6: L->CONTRL[1] = (int16_t)(rl(V(CONTRL)) ? rw(rl(V(CONTRL)) + 2) : 0); linea6(); break;
	case 7: bitblt68(m68k_get_reg(NULL, M68K_REG_A6)); break;
	case 8: linea8(); break;
	case 9: linea9(); break;
	case 10: lineaa(); break;
	case 11: lineab(); break;
	case 12:				/* undraw sprite: A2 the save block (its key) */
		lineac((void *)(uintptr_t)m68k_get_reg(NULL, M68K_REG_A2));
		break;
	case 13: {				/* draw sprite: D0, D1 where; A0 the definition; A2 the save block */
		uint32_t a0 = m68k_get_reg(NULL, M68K_REG_A0);
		SDB s;
		s.xhot = (int16_t)rw(a0), s.yhot = (int16_t)rw(a0 + 2), s.form = (int16_t)rw(a0 + 4);
		s.bgcol = (int16_t)rw(a0 + 6), s.fgcol = (int16_t)rw(a0 + 8);
		for (int k = 0; k < 32; k++)
			s.image[k] = (int16_t)rw(a0 + 10 + 2u * (uint32_t)k);
		linead((short)m68k_get_reg(NULL, M68K_REG_D0), (short)m68k_get_reg(NULL, M68K_REG_D1), &s,
		       (void *)(uintptr_t)m68k_get_reg(NULL, M68K_REG_A2));
		break;
	}
	case 14: raster68(); break;
	case 15: lineaf(); break;
	}
}
