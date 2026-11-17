/* FlyDials' widgets on show (FLYSHOW.PRG), a Pure C program of the 1990s
 * (-mcompat=purec -lflydial) over FlyDials' own test resource, FLYTEST.RSC.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The dialog of FlyDials' fldial.c, done as it does it: its extended
 * objects (the title, the "ear" that flies the dialog, underlined
 * shortcuts, check boxes, a frame with its title, a popup button and its
 * cycle button) through ObjcTreeInit, DialStart and DialDo; the popup by
 * JazzSelect.  Before it, an alert with FlyDials' image.  G9TEST.PRG's
 * FLYSHOW script takes the shots: Return for the alert, a click for the
 * popup, Return for OK.
 */
#include <aes.h>
#include <vdi.h>
#include <stdio.h>
#include <stdlib.h>
#include <flydial\flydial.h>

#define FINECTRL 0
#define FCOK     3
#define HUGO     6
#define FCSECSIZ 15
#define FCCYCLE  16
#define SECSIZES 1

int main(void)
{
	DIALINFO DD;
	OBJECT *T, *T1;
	int but, a;

	appl_init();
	graf_mouse(ARROW, NULL);
	DialInit(malloc, free);
	if (!rsrc_load("FLYTEST.RSC")) {
		printf("FLYSHOW: no FLYTEST.RSC\n");
		return 1;
	}
	rsrc_gaddr(0, FINECTRL, &T);
	rsrc_gaddr(0, SECSIZES, &T1);

	a = DialAlert(ImInfo(), "FlyDials' alert:|its image, text wrapped|and three buttons", 2,
		"[Cancel|[Retry|[OK");
	printf("FLYSHOW: alert %d\n", a);

	DialCenter(T);
	ObjcTreeInit(T);
	DialStart(T, &DD);
	T[FCSECSIZ].ob_spec = T1[3].ob_spec;
	DialDraw(&DD);
	do {
		long newspec = T[FCSECSIZ].ob_spec.index;

		but = DialDo(&DD, 0);
		switch (but & 0x7fff) {
		case HUGO:
		case FCSECSIZ:
			JazzSelect(T, FCSECSIZ, HUGO, T1, 1, 0, &newspec);
			break;
		case FCCYCLE:
			JazzSelect(T, FCSECSIZ, HUGO, T1, 1, -2, &newspec);
			break;
		}
		if (newspec != T[FCSECSIZ].ob_spec.index && newspec) {
			int x, y;

			ObjcOffset(T, FCSECSIZ, &x, &y);
			T[FCSECSIZ].ob_spec.index = newspec;
			objc_draw(T, FCSECSIZ, 1, x + 1, y + 1, T[FCSECSIZ].ob_width - 2, T[FCSECSIZ].ob_height - 2);
		}
	} while (!(T[but & 0x7fff].ob_flags & EXIT));
	DialEnd(&DD);
	printf("FLYSHOW: exit %d, sector size \"%s\"\n", but & 0x7fff, T[FCSECSIZ].ob_spec.free_string);

	rsrc_free();
	DialExit();
	appl_exit();
	printf("FLYSHOW done\n");
	return 0;
}
