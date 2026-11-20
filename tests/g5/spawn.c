/* spawn.c - the gem0d gate's shell part: programs started through the AES
 * and their end (the NetBSD edition's N6d)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * shel_write starts CHILD (tests/g5/child.c) with a tail: GEM.PRG starts
 * it with posix_spawn (through GEMDOS's Pexec 100) and watches it with
 * kqueue (EVFILT_PROC); CHILD checks its shel_read, opens a window and
 * says so (0x5A01), answers this one's SHW_BROADCAST (0x5A02, 0x5A03) and
 * ends with 3; then CH_EXIT reaches this program, the parent: msg[3] the
 * child's ap_id, msg[4] its code.  Each check prints "G5S ok: ..." or
 * "G5S FAIL: ...".
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("G5S %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

/* a message of this type within ms: 1, its words in m */
static int wait_msg(short type, short m[8], long ms)
{
    for (long left = ms; left > 0; left -= 100) {
        short mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == type)
            return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    (void)argc;
    short me = appl_init();
    char cmd[256];
    const char *slash = strrchr(argv[0], '/');
    snprintf(cmd, sizeof(cmd), "%.*schild", slash ? (int)(slash - argv[0] + 1) : 0, argv[0]);
    char tail[16] = { 6, ' ', 'h', 'e', 'l', 'l', 'o', 0 };
    short r = shel_write(SHW_EXEC, 1, 0, cmd, tail);
    check(r > 0, "shel_write: CHILD started beside it");
    short m[8];
    int got = wait_msg(0x5A01, m, 15000);
    short child = got ? m[1] : -1;
    check(got && m[3] == 1 && m[4] > 0, "CHILD: its shel_read (its command, the tail), a window of its own");
    short b[8] = { 0x5A02, me, 0, 42, 0, 0, 0, 0 };
    shel_write(SHW_BROADCAST, 0, 0, b, NULL);
    got = wait_msg(0x5A03, m, 10000);
    check(got && m[1] == child && m[3] == 42, "SHW_BROADCAST: the message to every program, CHILD answered it");
    got = wait_msg(CH_EXIT, m, 10000);
    printf("G5S = CH_EXIT: child %d, code %d\n", m[3], m[4]);
    check(got && m[3] == child && m[4] == 3, "CH_EXIT: CHILD ended with 3, its parent told (kqueue's NOTE_EXIT)");
    appl_exit();
    printf("G5S: %d failed\n", failed);
    return failed;
}
