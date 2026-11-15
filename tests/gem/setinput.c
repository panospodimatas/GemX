/* setinput.c - the gem0n gate's: the double-click speed, the cursor's
 * blink and the keyboard layout chosen, as the Desktop's Settings choose
 * them (D19, N7j)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   setinput SPEED BLINK      (SPEED 0-4, BLINK yes or no)
 *   setinput kbd LAYOUT       (US, GR, SA ...)
 *
 * The first: INPUT.INF written, GEM.PRG's double-click speed (evnt_dclick)
 * and every program told (AP_INPUT) -- the Desktop page's steps.  The
 * second: the layout in force (the _AKP cookie, GEM.PRG's keyboard).
 * Prints "SETINPUT: ..." or why not.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include "theme.h"
#include "gemsys.h"

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: setinput SPEED BLINK | setinput kbd LAYOUT\n");
        return 2;
    }
    short ap = appl_init();
    if (ap < 0) {
        printf("SETINPUT: no GEM\n");
        return 1;
    }
    if (!strcmp(argv[1], "kbd")) {
        long rc = gemsys_keyb_set(argv[2]);
        char now[9] = "";
        gemsys_keyb_name(now);
        printf("SETINPUT: keyboard %s (%ld)\n", now, rc);
    } else {
        int speed = atoi(argv[1]), blink = !strcmp(argv[2], "yes");
        if (theme_save_input(speed, blink) != 0) {
            printf("SETINPUT: cannot write INPUT.INF\n");
            appl_exit();
            return 1;
        }
        evnt_dclick((short)speed, 1);
        short msg[8] = { AP_INPUT, ap, 0, 0, 0, 0, 0, 0 };
        shel_write(SHW_BROADCAST, 0, 0, (char *)msg, NULL);
        printf("SETINPUT: double click %d, blink %s\n", speed, blink ? "yes" : "no");
    }
    appl_exit();
    return 0;
}
