/* OpenTOS -- G5g1's started program (CHILD.PRG): SHELL.PRG's shel_write
 * starts it with the tail " hello".
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Its shel_read checked, a window of its own opened (for appl_control's
 * APC_TOP), SHELL told (message 0x5A01: whether its command and tail were
 * right, and its window); then SHELL's broadcast waited for (0x5A02) and
 * answered (0x5A03), and it ends.
 */
#ifndef G5DIR
#define G5DIR "/home/gate/g5"     /* where tests/qemu/gem0d.py copies the programs */
#endif
#include <stdio.h>
#include <string.h>
#include <aes.h>

int main(void)
{
    short me = appl_init();
    char cmd[128] = "", tail[128] = "";
    shel_read(cmd, tail);
    int ok = (strstr(cmd, "CHILD.PRG") != NULL || strstr(cmd, "/child") != NULL) && tail[0] == 6 && !memcmp(tail + 1, " hello", 6);   /* Gem-X: G5DIR/child */
    printf("CHILD: %s, tail %d \"%.*s\"\n", cmd, tail[0], tail[0] > 0 && tail[0] < 120 ? tail[0] : 0, tail + 1);
    short w = wind_create(NAME, 0, 19, 640, 461);
    wind_set_str(w, WF_NAME, "Child");
    wind_open(w, 300, 150, 200, 120);
    short shell = appl_find("SPAWN   ");     /* GemBSD: its parent, tests/g5/spawn.c */
    if (shell < 0)
        shell = appl_find("SHELL   ");
    short m[8] = { 0x5A01, me, 0, (short)ok, w, 0, 0, 0 };
    appl_write(shell, 16, m);
    for (int k = 0; k < 200; k++) {         /* (ten seconds at most) */
        short e[8], mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, e, 50, &mx, &my, &mb,
                                 &ks, &key, &clicks);
        if ((which & MU_MESAG) && e[0] == 0x5A02) {
            short r[8] = { 0x5A03, me, 0, e[3], 0, 0, 0, 0 };
            appl_write(shell, 16, r);
            break;
        }
    }
    wind_close(w);
    wind_delete(w);
    appl_exit();
    return 3;                               /* GemBSD: the code its parent's CH_EXIT must say (spawn.c) */
}
