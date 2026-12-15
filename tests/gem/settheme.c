/* settheme.c - the gem0l gate's: the appearance chosen, as the Desktop's
 * Appearance dialog chooses it (N7i)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   settheme NAME [FONT]
 *   settheme --desktop BG FG       ("" ""  the theme's own)
 *   settheme --mono FONT SCHEME    ("Fira Code 12" night; "" "" the theme's own)
 *   settheme --show
 *
 * Writes the person's choice (~/.config/gemx/THEME.INF, light, the
 * theme's own accent; FONT, "Noto Sans 12", the text font of GTK's
 * programs, N8d) and asks GEM.PRG to read it again (ot_theme_changed):
 * every program is told (AP_THEME) and the screen drawn again.  Prints
 * "SETTHEME: NAME" or why not.  --desktop: the person's desktop colour and
 * its labels' (2026-11-11), the same way.  --mono: the editor's and terminal's font and colour scheme
 * (B14b: THEME.INF's mono-font and colors, Appearance's), the same way.  --show, without GEM: the
 * desktop colours the person gets (their THEME.INF over the theme's),
 * "SETTHEME: desktop #rrggbb, labels #rrggbb".
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>
#include "theme.h"

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--show")) {
        const struct theme *t = theme_get();
        struct theme_rgba d = t->color[TC_DESKTOP], l = t->color[TC_DESKTOP_TEXT];
        printf("SETTHEME: desktop #%02x%02x%02x, labels #%02x%02x%02x\n", d.r, d.g, d.b, l.r, l.g, l.b);
        return 0;
    }
    int desk = argc == 4 && !strcmp(argv[1], "--desktop"), mono = argc == 4 && !strcmp(argv[1], "--mono");
    if (!desk && !mono && argc != 2 && argc != 3) {
        fprintf(stderr, "usage: settheme NAME [FONT] | --desktop BG FG | --mono FONT SCHEME | --show\n");
        return 2;
    }
    if (appl_init() < 0) {
        printf("SETTHEME: no GEM\n");
        return 1;
    }
    if (mono ? theme_save_mono(argv[2], argv[3]) != 0
        : desk ? theme_save_desktop(argv[2], argv[3]) != 0
               : theme_save_choice(argv[1], "light", "") != 0 || (argc == 3 && theme_save_font(argv[2]) != 0)) {
        printf("SETTHEME: cannot write %s\n", theme_user_file());
        appl_exit();
        return 1;
    }
    ot_theme_changed();
    if (mono)
        printf("SETTHEME: mono %s, colors %s\n", argv[2], argv[3]);
    else
        printf("SETTHEME: %s\n", desk ? argv[2] : argv[1]);
    appl_exit();
    return 0;
}
