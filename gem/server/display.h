/* GemBSD -- GEM.PRG's display (display.c, N6b; display_kms.c, N12).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEM_DISPLAY_H
#define GEM_DISPLAY_H

#include <stdint.h>
#include "../lib/sys/gemsys.h"

/* the display opened, its size: 0, or -1 (none: the screen is drawn, not shown) */
int  display_open(unsigned *w, unsigned *h);
void display_close(void);               /* the text console back */
int  display_active(void);
/* N12: KMS's descriptor for the loop to wait on (-1: none), and what to do when it is readable (a flip done) */
int  display_fd(void);
void display_event(void);
/* the marked tiles of the screen (src, w x h, pitch bytes a row) copied to the display, all of it
 * when all; how many tiles */
int  display_copy(const uint8_t *src, unsigned w, unsigned h, unsigned pitch, struct gem_dirty *d, int all);

#endif
