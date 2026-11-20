/* The bare-metal edition's G10d (its C9b6d): a program written for FlyDials, as a Pure C program of the 1990s
 * used it (otcc -mcompat=purec -lflydial): FLYDIAL.SLB.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Two of FlyDials' alerts, each with its image and buttons; G9TEST.PRG's
 * FLYDIAL script reads them over RFB and answers each by Return, the
 * default button (tests/qemu/gem64.py).
 */
#include <aes.h>
#include <vdi.h>
#include <stdio.h>
#include <stdlib.h>
#include <flydial\flydial.h>

int main(void)
{
	int first, second;

	appl_init();
	graf_mouse(ARROW, NULL);
	DialInit(malloc, free);

	first = DialAlert(ImInfo(), "FlyDials on GemX|an alert with its image|and two buttons", 1,
		"[Cancel|[OK");
	printf("FLYTEST: first alert %d\n", first);
	second = DialAlertf(ImQuestionMark(), "[Yes|[No", 0, "Alert %d of %d", 2, 2);
	printf("FLYTEST: second alert %d\n", second);

	DialExit();
	appl_exit();
	printf("FLYTEST done, %d\n", (first == 1) + (second == 0) == 2 ? 0 : 1);
	return 0;
}
