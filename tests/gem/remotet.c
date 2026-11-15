/* remotet.c - the vnc0 gate's: a program that is not VNCSRV.PRG asking GEM.PRG to take a key as a
 * viewer's (N9e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ot_remote with an "x": GEM.PRG gives the viewer's input only to /System/GEM/libexec/VNCSRV.PRG, so this one
 * is refused.  Prints "REMOTET: refused" or "REMOTET: taken".
 */
#include <stdio.h>
#include <aes.h>

int main(void)
{
    if (appl_init() < 0) {
        printf("REMOTET: no GEM\n");
        return 1;
    }
    short r = ot_remote(1, 0x2D78, 0, 0, 'x');
    printf("REMOTET: %s\n", r ? "taken" : "refused");
    appl_exit();
    return r ? 1 : 0;
}
