/* avrecv.c - the gem0e gate's receiver: messages with pointers from other programs (N6e, D17)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Registers as AVRECV and takes what AVSEND (a native 64-bit program) and
 * AVST (an ST-mode one) send: each pointer read both ways -- the ST's
 * (msg[k] << 16 | msg[k+1]) and a 64-bit program's (*(char **)&msg[k],
 * where the protocol leaves the words after it free) -- must give the
 * sender's text, from global memory (0x70000000-0x7FFFFFFF), though the
 * senders' texts were their own private memory.  BUBBLEGEM_SHOW is
 * answered with BUBBLEGEM_ACK, its pointer echoed as it came.  It ends
 * after AVST's last message.  "AVRECV ok: ..." or "AVRECV FAIL: ...".
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <aes.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("AVRECV %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

static const char *st_way(const short *m, int k)
{
    return (const char *)(uintptr_t)((uint32_t)(uint16_t)m[k] << 16 | (uint16_t)m[k + 1]);
}

#if UINTPTR_MAX > 0xffffffffu /* lib/tos/tos.h's TOS_GLOBAL and its size */
#define GLOBAL_LO 0x70000000UL
#define GLOBAL_HI 0x80000000UL
#else    /* (32-bit ARM, X18) */
#define GLOBAL_LO 0x40000000UL
#define GLOBAL_HI 0x48000000UL
#endif

static int global(const char *p)
{
    return (uintptr_t)p >= GLOBAL_LO && (uintptr_t)p < GLOBAL_HI;
}

int main(void)
{
    short me = appl_init();
    if (me <= 0)
        return 1;
    int done = 0, seen = 0;
    for (int k = 0; k < 300 && !(done && seen >= 4); k++) {     /* AVSEND's may come after AVST's end */
        short m[8], mx, my, mb, ks, key, cl;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my, &mb,
                                 &ks, &key, &cl);
        if (!(which & MU_MESAG))
            continue;
        switch ((unsigned short)m[0]) {
        case 0x4711: {                      /* VA_START */
            const char *a = st_way(m, 3), *b = *(char **)(void *)&m[3];
            printf("AVRECV = VA_START from %d: \"%s\" (ST way %p, 64-bit way %p)\n", m[1], global(a) ? a : "?",
                   (void *)a, (void *)b);
            check(global(a) && a == b && (!strcmp(a, "hello from native") || !strcmp(a, "hello from ST")),
                  m[1] == appl_find("AVSEND") ? "VA_START from a native program (written the 64-bit way): its text, "
                                                "in global memory, read both ways"
                                              : "VA_START from an ST-mode program (written the ST's way): its text, "
                                                "in global memory, read both ways");
            seen++;
            break;
        }
        case 0x4722: {                      /* AV_STARTPROG: two pointers, the ST's way */
            const char *prog = st_way(m, 3), *cmd = st_way(m, 5);
            printf("AVRECV = AV_STARTPROG: \"%s\" \"%s\", %d\n", global(prog) ? prog : "?", global(cmd) ? cmd : "?",
                   m[7]);
            check(global(prog) && global(cmd) && !strcmp(prog, "/usr/local/apps/Thing.prg") &&
                      !strcmp(cmd, "-v file.txt") && m[7] == 77,
                  "AV_STARTPROG: two pointers (the ST's way), both texts in global memory; msg[7] as it was");
            seen++;
            break;
        }
        case 0xBABB: {                      /* BUBBLEGEM_SHOW: the text at msg[5..6]; ACK echoes it */
            const char *t = st_way(m, 5);
            check(global(t) && !strcmp(t, "A bubble of help") && m[3] == 10 && m[4] == 20,
                  "BUBBLEGEM_SHOW: its help text in global memory, the mouse's place as it was");
            short a[8] = { (short)0xBABC, me, 0, 0, 0, m[5], m[6], m[7] };
            appl_write(m[1], 16, a);
            seen++;
            break;
        }
        case 0x4F4B:                        /* AVST: the end */
            done = 1;
            break;
        }
    }
    check(seen == 4, "four messages with pointers taken");
    appl_exit();
    printf("AVRECV: %d failed\n", failed);
    return failed;
}
