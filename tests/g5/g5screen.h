/* g5screen.h - the G5 tests' screen: GEM's, read back pixel by pixel
 * (the NetBSD edition's N6d; the bare-metal edition's tests/g5/g5screen.h)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bare-metal edition's tests read DISPLAY$ through Vsetscreen; here the screen
 * is GEM.PRG's memfd, which libvdi maps in every program under it
 * (gemsys_screen): the same pixels the display shows, XRGB8888.
 */
#ifndef TESTS_G5_SCREEN_H
#define TESTS_G5_SCREEN_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <osbind.h>
#include "../../gem/lib/sys/gemsys.h"

static unsigned g5_bits;

static inline void g5_map(const uint8_t **fb, unsigned *pitch)
{
    void *a = NULL;
    unsigned w, h, bits = 0;
    size_t p = 0;

    gemsys_screen(&a, &w, &h, &bits, &p);
    *fb = (const uint8_t *)a;
    *pitch = (unsigned)p;
    g5_bits = bits;
}

static inline uint32_t g5px_at(const uint8_t *fb, unsigned pitch, int x, int y)
{
    return *(const volatile uint32_t *)(fb + (size_t)y * pitch + (size_t)x * 4) & 0xFFFFFF;
}

#define g5px(x, y)  g5px_at(fb, pitch, (x), (y))

#endif
