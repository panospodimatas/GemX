/* GemX -- System Info: the computer as its hardware describes itself (gem/desktop/sysinfo.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SYSINFO_H
#define SYSINFO_H

#include <stdio.h>

#define SI_ROWS         14
#define SI_VALUE        256

/* a line of the summary: its label (English, N_: translated where it is shown) and its value */
struct si_row {
    const char *label;
    char value[SI_VALUE];
};

/* the summary, at most max lines: what the computer is, its firmware, processor, memory, graphics, display, disks,
 * network, sound, battery (a laptop's), and the system; the lines' count */
int si_summary(struct si_row *rows, int max);

/* every detail, as text: each part of the summary in full, and the PCI and USB devices */
void si_report(FILE *f);

#endif
