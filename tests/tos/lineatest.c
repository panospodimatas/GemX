/*	lineatest.c - gate gemlib0's Line-A program: the ST's graphics primitives on GEM's screen, from a
 *	program recompiled for Gem-X (<linea.h>, libtos's linea.c)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	Run under GEM.PRG /X: it draws -- pixels, a dashed line, a patterned rectangle, a filled triangle,
 *	text in the ST's 8x16 font, a seed fill, a sprite drawn and undrawn -- reads pixels back (get_pixel's
 *	colour indexes), prints one line a check, waits five seconds for the gate's screenshot, ends with 42
 *	when every check passed.
 */
#include <stdio.h>
#include <unistd.h>

#include <aes.h>
#include <linea.h>
#include <osbind.h>

static int failed;

static void check(const char *what, int ok, long got)
{
	printf("LINEA: %-56s %s", what, ok ? "ok" : "FAILED");
	if (!ok)
		printf(" (%ld)", got);
	printf("\n");
	fflush(stdout);
	failed |= !ok;
}

static short solid[1] = { (short)0xFFFF };

int main(void)
{
	/* a GEM program that draws with Line-A, as the Desktop's screen is up when one runs: the AES first,
	 * the mouse hidden while it draws (Line-A's own pixels, nobody else's) */
	appl_init();
	graf_mouse(M_OFF, NULL);
	evnt_timer(1000);
	linea_init();
	check("linea_init: the variables, three fonts", Linea != NULL && Fonts != NULL && Fonts[2] != NULL &&
	      Fonts[2]->form_height == 16, 0);
	check("the screen: its size in Vdiesc", Vdiesc->v_rez_hz >= 640 && Vdiesc->v_rez_vt >= 400, Vdiesc->v_rez_hz);

	put_pixel(50, 50, 2);			/* green, the ST's palette */
	check("put_pixel, get_pixel: colour 2", get_pixel(50, 50) == 2, get_pixel(50, 50));

	Linea->fg_bp_1 = 1, Linea->fg_bp_2 = 0, Linea->fg_bp_3 = 0, Linea->fg_bp_4 = 0;	/* colour 1, red */
	Linea->ln_mask = (short)0xFFFF, Linea->wrt_mode = 0, Linea->lstlin = 1;
	draw_line(60, 60, 260, 60);
	check("draw_line: red from 60 to 260", get_pixel(60, 60) == 1 && get_pixel(260, 60) == 1 && get_pixel(160, 60) == 1,
	      get_pixel(160, 60));

	Linea->fg_bp_1 = 0, Linea->fg_bp_3 = 1;	/* colour 4, blue */
	Linea->patptr = solid, Linea->patmsk = 0, Linea->clip = 0;
	filled_rect(60, 80, 260, 140);
	check("filled_rect: blue", get_pixel(60, 80) == 4 && get_pixel(260, 140) == 4 && get_pixel(160, 110) == 4,
	      get_pixel(160, 110));

	int tri[6] = { 300, 140, 400, 140, 350, 80 };
	Linea->fg_bp_3 = 0, Linea->fg_bp_2 = 1;	/* colour 2, green */
	filled_polygon(tri, 3);
	check("filled_polygon: a green triangle", get_pixel(350, 130) == 2 && get_pixel(300, 82) != 2, get_pixel(350, 130));

	Linea->text_fg = 15, Linea->text_bg = 0, Linea->wrt_mode = 0, Linea->style = 0;
	const char *s = "Line-A on Gem-X";
	for (int i = 0; s[i]; i++)
		text_blt(60 + 8 * i, 160, (unsigned char)s[i]);
	int ink = 0;
	for (int y = 160; y < 176; y++)
		for (int x = 60; x < 60 + 8 * 15; x++)
			ink += get_pixel(x, y) == 15;
	check("text_blt: the ST's 8x16 font", ink > 150, ink);

	Linea->fg_bp_2 = 0, Linea->fg_bp_1 = 1, Linea->fg_bp_3 = 1;	/* colour 5 */
	Linea->wrt_mode = 0;
	draw_line(450, 80, 550, 80);
	draw_line(550, 80, 550, 140);
	draw_line(550, 140, 450, 140);
	draw_line(450, 140, 450, 80);
	Linea->fg_bp_1 = 0, Linea->fg_bp_3 = 0, Linea->fg_bp_4 = 1;	/* colour 8 inside */
	seed_fill(500, 110, 5);
	check("seed_fill: up to the colour-5 box", get_pixel(500, 110) == 8 && get_pixel(449, 110) != 8, get_pixel(500, 110));

	SDB sdb = { 0, 0, 1, 0, 1, { 0 } };
	SSB ssb;
	for (int i = 0; i < 16; i++)
		sdb.image[2 * i] = (short)0xFFFF, sdb.image[2 * i + 1] = (short)(i < 8 ? 0xFF00 : 0x00FF);
	int under = get_pixel(600, 100);
	draw_sprite(600, 100, &sdb, &ssb);
	check("draw_sprite: its data colour 1", get_pixel(600, 100) == 1, get_pixel(600, 100));
	undraw_sprite(&ssb);
	check("undraw_sprite: the background back", get_pixel(600, 100) == under, get_pixel(600, 100));

	printf("LINEA: %s\n", failed ? "FAILED" : "every check ok");
	fflush(stdout);
	sleep(5);
	graf_mouse(M_ON, NULL);
	appl_exit();
	return failed ? 1 : 42;
}
