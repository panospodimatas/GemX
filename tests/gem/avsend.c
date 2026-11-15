/* avsend.c - the gem0e gate's native sender: VA_START written the 64-bit way (N6e, D17)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program built for a 64-bit machine, its memory above 4 GB: its
 * VA_START's command line is its own (not global) and the pointer is
 * stored as such programs store one, *(char **)&msg[3].  libaes copies
 * the text into global memory on the way (aes_xlate_out).
 */
#include <stdio.h>
#include <aes.h>

static char line[] = "hello from native";

int main(void)
{
    short me = appl_init();
    short r = -1;
    for (int k = 0; k < 100 && (r = appl_find("AVRECV")) < 0; k++)
        evnt_timer(100);
    short m[8] = { 0x4711, me, 0, 0, 0, 0, 0, 0 };
    *(char **)(void *)&m[3] = line;
    printf("AVSEND: VA_START to %d, the line at %p\n", r, (void *)line);
    int ok = r > 0 && appl_write(r, 16, m) == 1;
    appl_exit();
    return ok ? 0 : 1;
}
