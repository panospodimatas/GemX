/* OpenTOS -- an icon theme's .ICO files read (G6b, design.md D72).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The Desktop's icons are files, a theme a folder of them
 * (the Desktop bundle's RESOURCE/ICONS/<theme>/, Tango2's the default): Windows's .ICO, each made
 * from a theme's PNG by tools/mktheme.py, or any other.  ico_load() gives the image of
 * the size asked for with the most colours -- 32, 24, 8, 4 or 1 bit a
 * pixel, in a BMP's form with its AND mask (a PNG's, Vista's 256-pixel
 * ones, is passed over) -- as 0xAARRGGBB pixels, the top row first.
 * Included by DESKTOP.PRG and by its gate's viewer.
 */
#ifndef ICOFILE_H
#define ICOFILE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline unsigned ico_u16(const uint8_t *p)
{
    return (unsigned)(p[0] | p[1] << 8);
}

static inline uint32_t ico_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* one image of a BMP's form at d (n bytes), w x h, into out; 0 done */
static inline int ico_bmp(const uint8_t *d, uint32_t n, int w, int h, uint32_t *out)
{
    if (n < 40)
        return -1;
    uint32_t hs = ico_u32(d), ncol = ico_u32(d + 32);
    unsigned bpp = ico_u16(d + 14);
    if (bpp <= 8 && !ncol)
        ncol = 1u << bpp;
    if (bpp > 8)
        ncol = 0;
    uint32_t pal = hs, px = hs + 4 * ncol;
    uint32_t stride = ((uint32_t)w * bpp + 31) / 32 * 4, mstride = ((uint32_t)w + 31) / 32 * 4;
    uint32_t mask = px + stride * (uint32_t)h;
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)
        return -1;
    if (mask + (bpp == 32 ? 0 : mstride * (uint32_t)h) > n)
        return -1;
    for (int y = 0; y < h; y++) {
        const uint8_t *r = d + px + (uint32_t)(h - 1 - y) * stride;        /* a BMP's rows: the bottom first */
        const uint8_t *m = d + mask + (uint32_t)(h - 1 - y) * mstride;
        for (int x = 0; x < w; x++) {
            uint32_t c;
            if (bpp == 32) {
                c = ico_u32(r + 4 * x);                             /* B, G, R, A */
            } else if (bpp == 24) {
                c = 0xFF000000u | (uint32_t)r[3 * x + 2] << 16 | (uint32_t)r[3 * x + 1] << 8 | r[3 * x];
            } else {
                unsigned v = bpp == 8 ? r[x] : bpp == 4 ? (r[x / 2] >> (x % 2 ? 0 : 4)) & 15
                                                        : (r[x / 8] >> (7 - x % 8)) & 1;
                if (v >= ncol)
                    return -1;
                const uint8_t *p = d + pal + 4 * v;
                c = 0xFF000000u | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
            }
            if (bpp != 32 && (m[x / 8] >> (7 - x % 8)) & 1)
                c &= 0x00FFFFFFu;                                   /* the AND mask's: see-through */
            out[y * w + x] = c;
        }
    }
    return 0;
}

/* the size x size image with the most colours of an .ICO file's n bytes at d, into out; 0 done */
static inline int ico_parse(const uint8_t *d, size_t n, int size, uint32_t *out)
{
    if (n < 6 || ico_u16(d) != 0 || ico_u16(d + 2) != 1)
        return -1;
    unsigned count = ico_u16(d + 4), best_bpp = 0;
    int best = -1;
    for (unsigned k = 0; k < count && 6 + 16 * (k + 1) <= n; k++) {
        const uint8_t *e = d + 6 + 16 * k;
        uint32_t size_k = ico_u32(e + 8), off = ico_u32(e + 12);
        if ((e[0] ? e[0] : 256) != size || off + size_k > n || off + 40 > n)
            continue;
        if (!memcmp(d + off, "\x89PNG", 4))
            continue;
        unsigned bpp = ico_u16(d + off + 14);
        if (bpp > best_bpp)
            best_bpp = bpp, best = (int)k;
    }
    if (best < 0)
        return -1;
    const uint8_t *e = d + 6 + 16 * (unsigned)best;
    return ico_bmp(d + ico_u32(e + 12), ico_u32(e + 8), size, size, out);
}

/* the same, of the file at path */
static inline int ico_load(const char *path, int size, uint32_t *out)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    static uint8_t d[64 * 1024];
    size_t n = fread(d, 1, sizeof(d), f);
    fclose(f);
    return ico_parse(d, n, size, out);
}

/* a selected icon's colour: half the highlight's navy, as Windows's */
static inline uint32_t ico_selected(uint32_t c)
{
    uint32_t r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    return (c & 0xFF000000u) | (r / 2) << 16 | (g / 2) << 8 | (b + 128) / 2;
}

#endif
