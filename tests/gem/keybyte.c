/* keybyte.c - the gem0n gate's: each key's word as evnt_keybd gives it, its byte in GemX's PC code page
 * (CODEPAGE, D33), and its character (ot_key_unicode)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * keybyte [PAGE]: CODEPAGE as GEM.PRG gave it said, then PAGE's in force when given (before the first key:
 * libaes reads it then); a box drawn as fieldt's, then each key said as "KEYBYTE: WORD U+CODE" until
 * Return, then "KEYBYTE: done".
 */
#include <stdio.h>
#include <stdlib.h>
#include <aes.h>

static OBJECT tree[1] = {
    { -1, -1, -1, G_BOX, OF_LASTOB, OS_OUTLINED, { .index = 0x21100L }, 0, 0, 300, 80 },
};

int main(int argc, char **argv)
{
    const char *given = getenv("CODEPAGE");
    printf("KEYBYTE: CODEPAGE %s, ATARICP %s\n", given ? given : "(none)",
           getenv("ATARICP") ? getenv("ATARICP") : "(none)");
    if (argc > 1)
        setenv("CODEPAGE", argv[1], 1);
    if (appl_init() < 0) {
        printf("KEYBYTE: no GEM\n");
        return 1;
    }
    short x, y, w, h;
    form_center(tree, &x, &y, &w, &h);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(tree, 0, 8, x, y, w, h);
    wind_update(BEG_UPDATE);                /* the keys this program's, as form_do takes them: the screen and */
    wind_update(BEG_MCTRL);                 /* the mouse and keys (another program's start and end between) */
    printf("KEYBYTE: ready\n");
    fflush(stdout);
    for (int n = 0; n < 32; n++) {
        short key = evnt_keybd();
        if ((key & 0xFF00) == 0x1C00)       /* Return */
            break;
        printf("KEYBYTE: %04X U+%04lX\n", (unsigned)(unsigned short)key, ot_key_unicode());
        fflush(stdout);
    }
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    printf("KEYBYTE: done\n");
    fflush(stdout);
    appl_exit();
    return 0;
}
