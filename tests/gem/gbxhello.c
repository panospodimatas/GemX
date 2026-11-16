/* gbxhello.c - the app0 and app1 gates' application: a bundle's program (N9b; Gem-X X8b)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Made a bundle by the gates (HELLO.GBX/HELLO.PRG, "My big application.gbx/My big application.prg",
 * signed by tools/mkgbx.py) or left a program on its own ("My big program.prg"), installed by appinst or
 * the Desktop into /Applications; run, it says where it runs from -- on its output, and on a line of
 * /tmp/gbxhello.log (the Desktop starts it with no output a gate reads).  Its path whole, the kernel's
 * (/proc/self/exe): a console program runs in the Console's window, which gives it its name alone as
 * argv[0] and the home folder as its folder.
 */
#define _GNU_SOURCE
#include <limits.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char real[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", real, sizeof(real) - 1);
    const char *me = n > 0 ? (real[n] = 0, real) : argv[0];
    FILE *f = fopen("/tmp/gbxhello.log", "a");
    (void)argc;
    printf("GBXHELLO: running as %s\n", me);
    if (f) {
        fprintf(f, "GBXHELLO: running as %s\n", me);
        fclose(f);
    }
    return 0;
}
