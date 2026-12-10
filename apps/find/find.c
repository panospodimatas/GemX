/*
 * find.c - FIND.PRG, the Desktop's Find everywhere (X25b; D50): libpim's one search over the contacts, the
 * events, the reminders and the notes, in pimui's window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     FIND [WORDS ...]
 *
 * The Desktop's File > Find everywhere starts it (and it is among the applications).  Its window is the one
 * Calendar, Contacts, Reminders and Notes show for Edit > Find everywhere (apps/pimui: pimui_find): a field, the
 * hits of every kind as it is typed, the best first; Open (Return, a double click) starts the hit's own program
 * showing it (pimui_open_hit: "--show UID") and the window comes back with the same words; Close (Escape) ends
 * it.  The words named on the command line are in the field at the start.  With AXTRACE in the environment (the
 * gates') it says on its standard output what it did ("FIND: ...").
 */
#include <aesxcl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pim.h"
#include "pimui.h"

int main(int argc, char **argv)
{
    char q[256] = "";
    PimHit h;
    int trace = getenv("AXTRACE") != NULL;

    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "FIND: no AES\n");
        return 1;
    }
    pimui_words();
    for (int k = 1; k < argc; k++) {
        size_t l = strlen(q);
        snprintf(q + l, sizeof(q) - l, "%s%s", l ? " " : "", argv[k]);
    }
    if (trace)
        printf("FIND: ready\n"), fflush(stdout);
    while (pimui_find(trace ? "FIND" : NULL, q, sizeof(q), &h))
        pimui_open_hit(&h);
    if (trace)
        printf("FIND: ended\n"), fflush(stdout);
    ax_done();
    return 0;
}
