/* gbxhello.c - the app0 and app1 gates' application: a bundle's program (N9b)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Made a bundle by the gates (HELLO.GBX/HELLO.PRG, "My big application.gbx/My big application.prg",
 * signed by tools/mkgbx.py) or left a program on its own ("My big program.prg"), installed by appinst or
 * the Desktop into /usr/local/apps; run, it says where it runs from -- on its output, and on a line of
 * /tmp/gbxhello.log (the Desktop starts it with no output a gate reads).
 */
#include <stdio.h>

int main(int argc, char **argv)
{
    FILE *f = fopen("/tmp/gbxhello.log", "a");
    (void)argc;
    printf("GBXHELLO: running as %s\n", argv[0]);
    if (f) {
        fprintf(f, "GBXHELLO: running as %s\n", argv[0]);
        fclose(f);
    }
    return 0;
}
