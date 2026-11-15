/* avst.c - the gem0e gate's ST-mode sender: pointers written the ST's way (N6e, D17)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built in ST mode (its ELF note: below 2 GB), as an old Atari source is:
 * pointers in two words, high word first.  Sends AVRECV VA_START,
 * AV_STARTPROG (two pointers and msg[7]) and BUBBLEGEM_SHOW, its texts
 * its own private memory; BUBBLEGEM_ACK must bring back its own pointer
 * (libaes's aes_xlate_in), so that it can free it.  Then 0x4F4B, the
 * end.  "AVST ok: ..." or "AVST FAIL: ...".
 */
#include <stdint.h>
#include <stdio.h>
#include <aes.h>

static char line[] = "hello from ST", prog[] = "/usr/local/apps/Thing.prg", cmd[] = "-v file.txt",
            bubble[] = "A bubble of help";
static int failed;

static void put(short *m, int k, const char *p)
{
    m[k] = (short)((uintptr_t)p >> 16);
    m[k + 1] = (short)(uintptr_t)p;
}

static void check(int ok, const char *what)
{
    printf("AVST %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

int main(void)
{
    short me = appl_init();
    short r = -1;
    for (int k = 0; k < 100 && (r = appl_find("AVRECV")) < 0; k++)
        evnt_timer(100);
    check((uintptr_t)line < 0x80000000UL, "ST mode: its memory below 2 GB, a pointer in two words");
    short m[8] = { 0x4711, me, 0, 0, 0, 0, 0, 0 };
    put(m, 3, line);
    appl_write(r, 16, m);
    short s[8] = { 0x4722, me, 0, 0, 0, 0, 0, 77 };
    put(s, 3, prog);
    put(s, 5, cmd);
    appl_write(r, 16, s);
    short b[8] = { (short)0xBABB, me, 0, 10, 20, 0, 0, 0 };
    put(b, 5, bubble);
    appl_write(r, 16, b);
    int acked = 0;
    for (int k = 0; k < 100 && !acked; k++) {
        short a[8], mx, my, mb, ks, key, cl;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, a, 100, &mx, &my, &mb,
                                 &ks, &key, &cl);
        if ((which & MU_MESAG) && (unsigned short)a[0] == 0xBABC) {
            const char *back = (const char *)(uintptr_t)((uint32_t)(uint16_t)a[5] << 16 | (uint16_t)a[6]);
            printf("AVST = BUBBLEGEM_ACK: %p, its own %p\n", (void *)back, (void *)bubble);
            check(back == bubble, "BUBBLEGEM_ACK: its own pointer back (the copy's address made its again)");
            acked = 1;
        }
    }
    check(acked, "BUBBLEGEM_ACK came");
    short e[8] = { 0x4F4B, me, 0, 0, 0, 0, 0, 0 };
    appl_write(r, 16, e);
    appl_exit();
    printf("AVST: %d failed\n", failed);
    return failed;
}
