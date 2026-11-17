/*
	@(#)FlyDial/evnt.c
	@(#)Julian F. Reschke, 19. Juli 1992
*/

#include <aes.h>
#include <string.h>

#include <flydial\evntevnt.h>

/* OpenTOS: the AES's evnt_multi, the event's fields one by one */
int evnt_event (MEVENT *e)
{
	int mx, my, mb, ks, kr, br, r;

	r = evnt_multi (e->e_flags, e->e_bclk, e->e_bmsk, e->e_bst,
		e->e_m1flags, e->e_m1.g_x, e->e_m1.g_y, e->e_m1.g_w, e->e_m1.g_h,
		e->e_m2flags, e->e_m2.g_x, e->e_m2.g_y, e->e_m2.g_w, e->e_m2.g_h,
		e->e_mepbuf, (int)(e->e_time & 0xFFFF), (int)(e->e_time >> 16),
		&mx, &my, &mb, &ks, &kr, &br);
	e->e_mx = mx;
	e->e_my = my;
	e->e_mb = mb;
	e->e_ks = ks;
	e->e_kr = kr;
	e->e_br = br;
	return r;
}
