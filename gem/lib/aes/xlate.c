/* GemX -- libaes: the messages that carry pointers, made good in every
 * program (N6e, plan D17).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A message between two programs that carries a pointer (the AV
 * protocol, BubbleGEM, OLGA's file names: their specifications'
 * layouts, freemint.github.io/tos.hyp) needs what it points to in memory
 * both see: GEM's global memory (Mxalloc's global flag, sys/tos: one
 * object at 0x70000000 in every process of the one user's).  The
 * protocols ask the sender to have put it there; a program written for
 * a 64-bit machine, or one that never did, has not.  So appl_write's
 * message is looked at here: each pointer's data is copied into a block
 * of global memory of the sender's and the pointer made to point at the
 * copy.
 *
 * A pointer in two words is written two ways: the ST's (msg[k] the high
 * word, msg[k+1] the low, explicit shifts) and a 64-bit program's
 * (*(char **)&msg[k]: eight bytes from msg[k], the low word first).  The
 * copy is put at an address whose two halves are the same word
 * (0x70007000, 0x70017001 ... one every 0x10001 bytes), so both ways read
 * it alike; where the two words after the pointer are free in the
 * protocol they are zeroed, so the 64-bit way's high half is 0.  Which
 * way the sender wrote is told by which value is memory of its.
 *
 * Echoes -- BUBBLEGEM_ACK, OLGA_NOTIFIED give the sender its pointer
 * back, to free -- are made good on the way in: the copy's address
 * becomes the sender's own pointer again.  The copies are a ring, the
 * oldest reused first; the block is the program's, given back 30 seconds after its end (GemX:
 * ot_global_linger), so that a sender that ends right after appl_write -- a launcher's VA_START --
 * leaves its message's data for the receiver.
 * OLGA's embedding messages (an OLGAObjectInfo with pointers in it) are
 * left as they are.
 */
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <osbind.h>
#include <gemxsys.h>
#include "aes_int.h"

#if UINTPTR_MAX > 0xffffffffu                    /* lib/tos/tos.h's TOS_GLOBAL and its size */
#define GLOBAL_LO   0x70000000UL
#define GLOBAL_HI   0x80000000UL
#else                                           /* (32-bit ARM, X18) */
#define GLOBAL_LO   0x40000000UL
#define GLOBAL_HI   0x48000000UL
#endif
#define BLOCK       (1UL << 20)                 /* the program's global block: 15 copies or so */
#define STEP        0x10001UL                   /* between two addresses whose halves are alike */
#define SLOTS       16

enum { STR, BYTES4 };                           /* a NUL-ended string; msg[5] four-byte entries (OLGA_ACTIVATE) */

struct ptrmsg {
    uint16_t type;
    uint8_t  at[2];                             /* the pointers' first words, 0 none */
    uint8_t  zero;                              /* bit k: words k+2, k+3 free, zeroed for the 64-bit way */
    uint8_t  kind;
    uint16_t max;                               /* the protocol's limit, 0 none */
};

static const struct ptrmsg table[] = {
    /* the AV protocol (proto_av) */
    { 0x4700, { 6, 0 }, 0, STR, 0 },            /* AV_PROTOKOLL: the program's name */
    { 0x4701, { 6, 0 }, 0, STR, 0 },            /* VA_PROTOSTATUS: the server's name */
    { 0x4704, { 3, 0 }, 1 << 3, STR, 256 },     /* AV_STATUS */
    { 0x4705, { 3, 0 }, 1 << 3, STR, 256 },     /* VA_SETSTATUS */
    { 0x4711, { 3, 0 }, 1 << 3, STR, 0 },       /* VA_START: the command line */
    { 0x4717, { 3, 0 }, 1 << 3, STR, 0 },       /* VA_OBJECT */
    { 0x4720, { 3, 5 }, 0, STR, 0 },            /* AV_OPENWIND: the path, the wildcards */
    { 0x4722, { 3, 5 }, 0, STR, 0 },            /* AV_STARTPROG: the program, its command line */
    { 0x4725, { 6, 0 }, 0, STR, 0 },            /* VA_DRAGACCWIND: the objects' names */
    { 0x4728, { 4, 0 }, 0, STR, 0 },            /* AV_COPY_DRAGGED: the destination */
    { 0x4730, { 3, 0 }, 1 << 3, STR, 0 },       /* AV_PATH_UPDATE */
    { 0x4733, { 5, 0 }, 0, STR, 0 },            /* VA_THAT_IZIT: the object's name */
    { 0x4734, { 6, 0 }, 0, STR, 0 },            /* AV_DRAG_ON_WINDOW: the objects' names */
    { 0x4738, { 3, 0 }, 1 << 3, STR, 0 },       /* AV_STARTED */
    { 0x4740, { 3, 5 }, 0, STR, 0 },            /* AV_XWIND: the folder, the mask */
    { 0x4751, { 3, 0 }, 0, STR, 0 },            /* AV_VIEW (msg[5] its viewer or editor) */
    { 0x4753, { 3, 0 }, 1 << 3, STR, 0 },       /* AV_FILEINFO */
    { 0x4754, { 3, 0 }, 1 << 3, STR, 0 },       /* VA_FILECHANGED */
    { 0x4755, { 3, 5 }, 0, STR, 0 },            /* AV_COPYFILE: the sources, the destination */
    { 0x4757, { 3, 0 }, 1 << 3, STR, 0 },       /* AV_DELFILE */
    { 0x4760, { 3, 0 }, 1 << 3, STR, 0 },       /* VA_PATH_UPDATE */
    /* BubbleGEM (proto_bubblegem): the help text, 255 characters at most */
    { 0xBABB, { 5, 0 }, 0, STR, 256 },          /* BUBBLEGEM_SHOW */
    /* OLGA (proto_olga): the file names, the command line, the objects' text */
    { 0x1238, { 3, 0 }, 0, STR, 0 },            /* OLGA_UPDATE */
    { 0x123a, { 3, 5 }, 0, STR, 0 },            /* OLGA_RENAME */
    { 0x123d, { 3, 0 }, 0, STR, 0 },            /* OLGA_LINK */
    { 0x123e, { 3, 0 }, 0, STR, 0 },            /* OLGA_UNLINK */
    { 0x123f, { 3, 0 }, 0, STR, 0 },            /* OLGA_UPDATED */
    { 0x1240, { 3, 5 }, 0, STR, 0 },            /* OLGA_RENAMELINK */
    { 0x1241, { 3, 5 }, 0, STR, 0 },            /* OLGA_LINKRENAMED */
    { 0x1243, { 6, 0 }, 0, STR, 0 },            /* OLGA_OBJECTS */
    { 0x1244, { 3, 0 }, 1 << 3, STR, 0 },       /* OLGA_BREAKLINK */
    { 0x1245, { 3, 0 }, 0, STR, 0 },            /* OLGA_LINKBROKEN */
    { 0x1246, { 6, 0 }, 0, STR, 0 },            /* OLGA_START: the command line (and msg[4..5]: below) */
    { 0x1248, { 3, 0 }, 0, STR, 0 },            /* OLGA_INFO */
    { 0x124a, { 3, 0 }, 0, BYTES4, 0 },         /* OLGA_ACTIVATE: msg[5] extensions of four bytes */
    { 0x1252, { 3, 0 }, 1 << 3, STR, 0 },       /* OLGA_NOTIFY */
};

/* the copies: where each is, what it was a copy of, which way it was written */
static uint8_t *block;
static int tried;
static uintptr_t slot_at[SLOTS];
static unsigned nslots, next;
static struct { uintptr_t copy, orig; int wide; } made[SLOTS];

static void block_get(void)
{
    if (tried)
        return;
    tried = 1;
    void *b = Mxalloc((long)BLOCK, 0x28);       /* global (FreeMiNT's flag): in every process */
    if (!b || (long)b < 0)
        return;
    ot_global_linger(b, 30);                    /* read by the receiver after the sender ended */
    block = b;
    uintptr_t a = (uintptr_t)b, end = a + BLOCK;
    for (uintptr_t h = a >> 16; nslots < SLOTS; h++) {
        uintptr_t s = h << 16 | h;              /* its two halves alike */
        if (s < a)
            continue;
        if (s + 256 > end)
            break;
        slot_at[nslots++] = s;
    }
}

static size_t slot_room(unsigned k)
{
    uintptr_t end = (uintptr_t)block + BLOCK, s = slot_at[k];
    return (size_t)((s + STEP < end ? s + STEP : end) - s - 1);
}

/* the bytes at p readable here (mapped), n of them */
static int readable(uintptr_t p, size_t n)
{
    static long pg;
    if (!pg)
        pg = sysconf(_SC_PAGESIZE);
    if (!p || p < 0x1000)
        return 0;
    uintptr_t a = p & ~(uintptr_t)(pg - 1);
    char v[64];
    size_t len = (size_t)((p + n + pg - 1) & ~(uintptr_t)(pg - 1)) - a;
    if (len / pg > sizeof(v))
        len = sizeof(v) * pg;
    return mincore((void *)a, len, v) == 0;
}

/* the length of what p points to (with its NUL), or 0 if it cannot be read whole within max */
static size_t data_len(uintptr_t p, int kind, const int16_t *msg, size_t max)
{
    if (kind == BYTES4)
        return msg[5] > 0 && (size_t)msg[5] * 4 <= max && readable(p, (size_t)msg[5] * 4) ? (size_t)msg[5] * 4 : 0;
    for (size_t n = 0; n < max; n++) {
        if (((p + n) & 4095) == 0 || n == 0)
            if (!readable(p + n, 1))
                return 0;
        if (!((const char *)p)[n])
            return n + 1;
    }
    return 0;
}

/* the pointer at msg[k], whichever way it was written; *wide: the 64-bit way's */
static uintptr_t pointer_at(const int16_t *msg, int k, int *wide)
{
    uintptr_t st = (uintptr_t)(uint16_t)msg[k] << 16 | (uint16_t)msg[k + 1];
    *wide = 0;
#if UINTPTR_MAX > 0xffffffffu
    uintptr_t w = 0;
    if (k + 3 <= 7)
        for (int j = 3; j >= 0; j--)
            w = w << 16 | (uint16_t)msg[k + j];
    if (w >= 0x100000000ULL && readable(w, 1)) {
        *wide = 1;                              /* a 64-bit program's own memory: only that way fits */
        return w;
    }
    if (readable(st, 1))
        return st;
    if (w && readable(w, 1)) {
        *wide = 1;
        return w;
    }
    return 0;
#else                                           /* (32-bit ARM, X18: a native pointer, *(char **)&msg[k], the low word first) */
    uintptr_t w = (uintptr_t)(uint16_t)msg[k + 1] << 16 | (uint16_t)msg[k];
    if (readable(st, 1))
        return st;
    if (readable(w, 1)) {
        *wide = 1;
        return w;
    }
    return 0;
#endif
}

static void one(int16_t *msg, const struct ptrmsg *t, int k)
{
    int wide;
    uintptr_t p = pointer_at(msg, k, &wide);
    if (!p)
        return;                                 /* NULL, or not the sender's: left as it is */
    block_get();
    if (!nslots)
        return;
    unsigned s = next++ % nslots;
    size_t room = slot_room(s), max = t->max && t->max < room ? t->max : room;
    size_t n = data_len(p, t->kind, msg, max);
    if (!n)
        return;
    memcpy((void *)slot_at[s], (const void *)p, n);
    if (t->kind == STR)
        ((char *)slot_at[s])[n - 1] = 0;
    made[s].copy = slot_at[s];
    made[s].orig = p;
    made[s].wide = wide;
    uint16_t half = (uint16_t)(slot_at[s] >> 16);
    msg[k] = (int16_t)half;                     /* the ST's way and the 64-bit way read the same */
    msg[k + 1] = (int16_t)half;
    if (t->zero & (1 << k))
        msg[k + 2] = msg[k + 3] = 0;
}

void aes_xlate_out(int16_t *msg)
{
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++)
        if (table[i].type == (uint16_t)msg[0]) {
            for (int j = 0; j < 2 && table[i].at[j]; j++)
                one(msg, &table[i], table[i].at[j]);
            if (table[i].type == 0x1246 && msg[3] == 3) {   /* OLGA_START, OLS_NAME: the program at msg[4..5] */
                static const struct ptrmsg name = { 0x1246, { 4, 0 }, 0, STR, 0 };
                one(msg, &name, 4);
            }
            return;
        }
}

/* an echo of a copy of this program's: its own pointer again, the way it wrote it */
void aes_xlate_in(int16_t *msg)
{
    int k = (uint16_t)msg[0] == 0xBABC ? 5 : (uint16_t)msg[0] == 0x1253 ? 3 : -1;  /* BUBBLEGEM_ACK, OLGA_NOTIFIED */
    if (k < 0 || !nslots)
        return;
    uintptr_t a = (uintptr_t)(uint16_t)msg[k] << 16 | (uint16_t)msg[k + 1];
    for (unsigned s = 0; s < nslots; s++)
        if (made[s].copy && made[s].copy == a) {
            uintptr_t o = made[s].orig;
            if (made[s].wide && k + (int)sizeof(void *) / 2 - 1 <= 7)
                for (int j = 0; j < (int)sizeof(void *) / 2; j++)    /* the machine's way: 4 words, 2 on 32-bit ARM */
                    msg[k + j] = (int16_t)((uint64_t)o >> (16 * j));
            else {
                msg[k] = (int16_t)(o >> 16);
                msg[k + 1] = (int16_t)o;
            }
            return;
        }
}
