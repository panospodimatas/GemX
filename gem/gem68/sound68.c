/* OpenTOS -- GEM68's sound: the Falcon's DMA sound and the ST's YM2149
 * (C9f1; OpenTOS's lib/libc/sys/xbsound.c and ym2149.c, its D34).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Gem-X (tos.hyp coverage): the engine is libtos's (xbsound.c), the one a
 * program recompiled for Gem-X plays through; GEM68 gives it the 68000's
 * memory -- its addresses, its 16-bit samples big-endian -- and the
 * arguments from the program's stack.  Played through <sound.h>'s streams.
 */
#include <stdint.h>
#include <xbsound.h>
#include "gem68.h"

static uint8_t rb68(uintptr_t a)
{
    return rb((uint32_t)a);
}

static void wl68(uintptr_t a, int n, long v)
{
    wl((uint32_t)a + 4u * (uint32_t)n, (uint32_t)v);
}

static const struct tos_xbmem mem68 = { rb68, wl68, 1 };

/* XBIOS 0x80-0x8D, their words and longs from the 68000's stack at sp */
uint32_t falcon_sound68(uint32_t sp)
{
    long a[6] = { rw(sp) };
    switch (a[0]) {
    case 0x83:                              /* Setbuffer(reg, beg, end) */
        a[1] = (int16_t)rw(sp + 2), a[2] = rl(sp + 4), a[3] = rl(sp + 8);
        break;
    case 0x8D:                              /* Buffptr(ptr) */
        a[1] = rl(sp + 2);
        break;
    default:                                /* words */
        for (int i = 1; i < 6; i++)
            a[i] = (int16_t)rw(sp + 2u * (uint32_t)i);
    }
    return (uint32_t)tos_xbsound(a, &mem68);
}

/* XBIOS 28-30 and 32, their arguments from the 68000's stack at sp */
uint32_t ym68(uint32_t sp)
{
    long a[3] = { rw(sp) };
    if (a[0] == 32) {                       /* Dosound(list): a long; -1 asks */
        uint32_t l = rl(sp + 2);
        a[1] = l == 0xFFFFFFFFu ? -1 : (long)l;
    } else {
        a[1] = rw(sp + 2), a[2] = rw(sp + 4);
    }
    return (uint32_t)tos_xbsound(a, &mem68);
}
