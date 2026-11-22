/* setlang.c - the gem0m gate's: the language chosen, as the Desktop's
 * Settings choose it (D19, N8d)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   setlang LOCALE          (el_GR)
 *
 * Writes the person's choice (~/.config/gemx/LANG.INF: locale and
 * language, what GEM.PRG reads at its start), gives GEM.PRG the new LANG
 * for the programs started from now on (SWM_ENVIRON) and has every program
 * told (ot_lang_changed: AP_LANG) -- the Desktop's Settings' steps.
 * Prints "SETLANG: LANG" or why not.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: setlang LOCALE\n");
        return 2;
    }
    if (appl_init() < 0) {
        printf("SETLANG: no GEM\n");
        return 1;
    }
    char path[512], lang[32], env[48];
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/LANG.INF", home ? home : "");
    FILE *f = fopen(path, "w");
    if (!f) {
        printf("SETLANG: cannot write %s\n", path);
        appl_exit();
        return 1;
    }
    int ll = (int)strcspn(argv[1], "_");        /* "el" of "el_GR", "hsb" of "hsb_DE" */
    fprintf(f, "# the language and locale chosen in the Desktop (the gate's)\nlanguage = %.*s\nlocale = %.15s\n",
            ll < 4 ? ll : 3, argv[1], argv[1]);
    fclose(f);
    snprintf(lang, sizeof(lang), "%.15s.UTF-8", argv[1]);
    snprintf(env, sizeof(env), "LANG=%s", lang);
    shel_write(SWM_ENVIRON, ENVIRON_CHANGE, 0, env, NULL);
    setenv("LANG", lang, 1);
    ot_lang_changed();
    printf("SETLANG: %s\n", lang);
    appl_exit();
    return 0;
}
