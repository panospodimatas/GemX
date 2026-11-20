/* appb.c - the gem0a gate's second program: it answers APPA (N6a; from
 * the bare-metal edition's tests/g5/appb.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Registers, waits for APPA's message and answers it, each value one
 * more; sends it 40 bytes; answers its poke (0x4F4A, with 0x4F4B and the
 * value one more); waits to be told to end.  Each check prints "GEM0A ok:
 * ..." or "GEM0A FAIL: ...".
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("GEM0A %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

int main(void)
{
    short id = appl_init();
    check(id > 0, "APPB: appl_init");
    short m[8] = { 0 };
    short rd = appl_read(id, 16, m);
    short a = appl_find("APPA");
    check(rd == 1 && m[0] == 0x4144 && m[1] == a && m[7] == 5, "APPB: appl_read waited for APPA's message");
    short ans[8] = { 0x4F48, id, 0, 0, 0, 0, 0, 0 };
    for (int k = 3; k < 8; k++)
        ans[k] = (short)(m[k] + 1);
    short big[20];
    for (int k = 0; k < 20; k++)
        big[k] = (short)(100 + k);
    check(appl_write(m[1], 16, ans) == 1 && appl_write(m[1], 40, big) == 1,
          "APPB: its answer, then 40 bytes, into APPA's queue");
    for (;;) {
        short e[8] = { 0 };
        rd = appl_read(id, 16, e);
        if (rd == 1 && e[0] == 0x4F4A) {
            short p[8] = { 0x4F4B, id, 0, (short)(e[3] + 1), 0, 0, 0, 0 };
            appl_write(e[1], 16, p);
            continue;
        }
        check(rd == 1 && e[0] == 0x4F49 && e[1] == a, "APPB: told to end");
        break;
    }
    check(appl_exit() == 1, "APPB: appl_exit");
    printf("GEM0A: APPB, %d failed\n", failed);
    return failed;
}
