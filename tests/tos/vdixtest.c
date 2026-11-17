/*	vdixtest.c - gate gemlib0's VDI dialects program: NVDI 5's colours and tables, EdDI's off-screen bitmaps,
 *	NVDI's Bezier curves and font calls, MATRIX's true colour, vr_transfer_bits, the printers' escapes,
 *	from a program recompiled for Gem-X (libvdi's vdix.c)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	Run under GEM.PRG /X beside a GEM program with a window (alone, a windowless program gets no frame of
 *	GEM.PRG's shown: GEM.PRG's follow-up); one line a check; draws in the screen's top left, keeps it five
 *	seconds for the gate's screenshot; ends with 42 when every check passed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <aes.h>
#include <vdi.h>

static int failed;

static void check(const char *what, int ok, long got)
{
	printf("VDIX: %-60s %s", what, ok ? "ok" : "FAILED");
	if (!ok)
		printf(" (%ld)", got);
	printf("\n");
	fflush(stdout);
	failed |= !ok;
}

static int near(short a, short b)
{
	return abs(a - b) <= 8;
}

int main(void)
{
	short d, h, wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57], r, g, b;

	appl_init();
	evnt_timer(1000);			/* the program beside it (the gate's TUT11) up first: drawn over its window */
	h = graf_handle(&d, &d, &d, &d);
	v_opnvwk(wi, &h, wo);
	check("v_opnvwk", h > 0, h);
	graf_mouse(M_OFF, NULL);
	wind_update(BEG_UPDATE);

	/* NVDI 5's colours: a fill's foreground in RGB, drawn, read back */
	COLOR_ENTRY orange = { .rgb = { 0, 65535, 32768, 0 } }, got;
	vsf_interior(h, FIS_SOLID);
	check("vsf_fg_color", vsf_fg_color(h, CSPACE_RGB, &orange) == 0, 0);
	check("vqf_fg_color: the same", vqf_fg_color(h, &got) == CSPACE_RGB && got.rgb.red > 65000 &&
	      got.rgb.green > 32000 && got.rgb.green < 33500 && got.rgb.blue < 300, got.rgb.green);
	short bar[4] = { 20, 40, 120, 80 };
	v_bar(h, bar);
	vq_pixrgb(h, 70, 60, &r, &g, &b);
	check("v_bar in it: vq_pixrgb (MATRIX's)", near(r, 1000) && near(g, 500) && near(b, 0), g);
	vsf_color(h, BLUE);
	check("vsf_color: the index again", (vqf_fg_color(h, &got), got.rgb.blue > 60000 && got.rgb.red < 1000), got.rgb.red);
	check("v_color2value: xRGB", v_color2value(h, CSPACE_RGB, &orange) == 0xFF8000UL, (long)v_color2value(h, CSPACE_RGB, &orange));
	unsigned long fmt = 0;
	check("vq_px_format: RGB, 32 bits", vq_px_format(h, &fmt) == CSPACE_RGB && fmt == PX_PREF32_GEMX, (long)fmt);

	/* colour tables */
	COLOR_TAB *t = malloc(sizeof(COLOR_TAB) + 256 * sizeof(COLOR_ENTRY));
	check("vq_ctab: 256 colours", vq_ctab(h, (long)(sizeof(COLOR_TAB) + 256 * sizeof(COLOR_ENTRY)), t) == 1 &&
	      t->no_colors == 256 && t->magic == 0x63746162L, t ? t->no_colors : -1);
	COLOR_ENTRY green = { .rgb = { 0, 0, 65535, 0 } };
	vs_ctab_entry(h, 20, CSPACE_RGB, &green);
	check("vs_ctab_entry, vq_ctab_entry", vq_ctab_entry(h, 20, &got) == CSPACE_RGB && got.rgb.green > 65000, got.rgb.green);
	free(t);

	/* MATRIX's true colour and pixels */
	vsl_rgb(h, 0, 0, 1000);
	short line[4] = { 20, 90, 120, 90 };
	v_pline(h, 2, line);
	vq_pixrgb(h, 70, 90, &r, &g, &b);
	check("vsl_rgb, v_pline: blue", near(b, 1000) && near(r, 0), b);
	vs_pixrgb(h, 130, 40, 1000, 0, 1000);
	vq_pixrgb(h, 130, 40, &r, &g, &b);
	check("vs_pixrgb, vq_pixrgb: magenta", near(r, 1000) && near(g, 0) && near(b, 1000), g);

	/* NVDI's Bezier curves */
	short bez[8] = { 140, 80, 160, 30, 200, 30, 220, 80 };
	char flags[4] = { 1, 0, 0, 0 };
	short ext[4], pts = 0, moves = 0;
	vsl_rgb(h, 0, 600, 0);
	v_bez(h, 4, bez, flags, ext, &pts, &moves);
	check("v_bez: its extent, one move", ext[0] == 140 && ext[2] == 220 && moves == 1, ext[2]);
	vq_pixrgb(h, 180, 42, &r, &g, &b);
	check("v_bez: the curve drawn near its top", g > 300 || (vq_pixrgb(h, 180, 41, &r, &g, &b), g > 300) ||
	      (vq_pixrgb(h, 180, 43, &r, &g, &b), g > 300), g);

	/* EdDI's off-screen bitmap: drawn, copied to the screen */
	short bwi[20] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 63, 31 }, bwo[57], bh = h;
	MFDB bm = { 0 }, screen = { 0 };
	v_opnbm(bwi, &bm, &bh, bwo);
	check("v_opnbm: a bitmap 64 x 32", bh > 0 && bh != h && bm.fd_addr != NULL && bm.fd_w == 64 && bm.fd_nplanes == 32, bh);
	COLOR_ENTRY red = { .rgb = { 0, 65535, 0, 0 } };
	vsf_interior(bh, FIS_SOLID);
	vsf_fg_color(bh, CSPACE_RGB, &red);
	short all[4] = { 0, 0, 63, 31 };
	v_bar(bh, all);
	check("drawn in its memory: red", (((unsigned *)bm.fd_addr)[5] & 0xFFFFFF) == 0xFF0000, (long)(((unsigned *)bm.fd_addr)[5] & 0xFFFFFF));
	short cp[8] = { 0, 0, 63, 31, 240, 40, 303, 71 };
	vro_cpyfm(h, S_ONLY, cp, &bm, &screen);
	vq_pixrgb(h, 270, 55, &r, &g, &b);
	check("vro_cpyfm from it to the screen", near(r, 1000) && near(g, 0), r);
	v_clsbm(bh);

	/* vr_transfer_bits: an 8-bit bitmap in a colour table's colours, scaled to the screen */
	unsigned char px[16];
	memset(px, 1, sizeof(px));
	COLOR_TAB *ct = calloc(1, sizeof(COLOR_TAB) + 2 * sizeof(COLOR_ENTRY));
	ct->no_colors = 2, ct->colors[1].rgb = (COLOR_RGB){ 0, 0, 0, 65535 };
	GCBITMAP src = { 0x6362746dL, sizeof(GCBITMAP), 0, 0, px, 4, 8, 0, 0, 0, 4, 4, ct, NULL, 0, 0 };
	short sr[4] = { 0, 0, 3, 3 }, dr[4] = { 320, 40, 351, 71 };
	vr_transfer_bits(h, &src, NULL, sr, dr, 0);
	vq_pixrgb(h, 335, 55, &r, &g, &b);
	check("vr_transfer_bits: blue, scaled 8 times", near(b, 1000) && near(r, 0), b);
	free(ct);
	RECT16 clip = { 0, 0, 99, 99 }, s16 = { 50, 50, 149, 149 }, d16 = { 10, 10, 109, 109 }, cs, cd;
	check("vr_clip_rects_by_dst", vr_clip_rects_by_dst(h, &clip, &s16, &d16, &cs, &cd) == 1 && cd.x2 == 99 &&
	      cs.x2 == 139, cs.x2);

	/* NVDI's and SpeedoGDOS's fonts */
	char name[64];
	vst_load_fonts(h, 0);			/* NVDI's vst_name looks among the loaded fonts */
	short id = vst_name(h, 4, "Noto Sans", name);
	check("vst_name: Noto Sans", id > 1, id);
	short cw, ch, cellw, cellh;
	vst_point(h, 20, &cw, &ch, &cellw, &cellh);
	long ax = 0, ay = 0;
	vqt_advance32(h, 'W', &ax, &ay);
	check("vqt_advance32: W's advance (fix31)", ax > (10L << 16) && ax < (40L << 16), ax >> 16);
	check("vqt_char_index: A's glyph", vqt_char_index(h, 'A', 1, 0) > 0, vqt_char_index(h, 'A', 1, 0));
	short xy[600];
	char bezf[300];
	short nv = 0;
	check("v_getoutline: O's outline", v_getoutline(h, 'O', xy, bezf, 300, &nv) && nv > 8, nv);
	long kx, ky;
	vqt_pairkern(h, 'A', 'V', &kx, &ky);
	check("vqt_pairkern: answered", 1, kx);

	/* the printers' escapes, on the screen */
	long pw = 0, ph = 0;
	check("vq_page_name: A4", vq_page_name(h, 0, name, &pw, &ph) == 0 && !strcmp(name, "A4") && pw > 200000, pw);
	check("v_copies, vs_mute", v_copies(h, 2) == 2 && vs_mute(h, -1) == 0, 0);
	check("vqt_drv_avail, vs_grayoverride", vqt_drv_avail(h) == 1 && vs_grayoverride(h, 3) == 3, 0);

	wind_update(END_UPDATE);
	printf("VDIX: %s\n", failed ? "FAILED" : "every check ok");
	fflush(stdout);
	sleep(5);
	graf_mouse(M_ON, NULL);
	v_clsvwk(h);
	appl_exit();
	return failed ? 1 : 42;
}
