/* launch.c - the gem0m gate's: a program started by GEM.PRG, as the
 * Desktop starts one (D19, N8d)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   launch PROGRAM [ARGUMENT]
 *
 * shel_write(SHW_EXEC): GEM.PRG starts PROGRAM with its environment -- the
 * LANG the settings last gave it -- its output GEM.PRG's.  Prints
 * "LAUNCH: PROGRAM" or why not.
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: launch PROGRAM [ARGUMENT]\n");
        return 2;
    }
    if (appl_init() < 0) {
        printf("LAUNCH: no GEM\n");
        return 1;
    }
    char tail[128] = { 0 };
    size_t n = argc == 3 ? strlen(argv[2]) : 0;  /* " ARGUMENT", as GEM.PRG makes its own programs' tails */
    if (n > 123)
        n = 123;
    if (n) {
        tail[1] = ' ';
        memcpy(tail + 2, argv[2], n);
        n++;
    }
    tail[0] = (char)n;
    tail[1 + n] = '\r';
    short ok = shel_write(SHW_EXEC, 1, 0, argv[1], tail);
    printf(ok ? "LAUNCH: %s\n" : "LAUNCH: %s not started\n", argv[1]);
    appl_exit();
    return ok ? 0 : 1;
}
