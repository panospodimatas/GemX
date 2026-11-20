/* GemX -- VDI.SLB on a TOS program's own screen: G3c's bitplanes and
 * palette (G4h, design.md D23, D33, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program that has made a screen of its machine's (an XBIOS screen
 * call, G3c) draws into it with the VDI too: libc.slb says what it is
 * (__ad_vscreen).  cairo draws into a shadow of it, 32 bits a pixel, a
 * pixel's colour index in its low byte (1-8 planes) or its colour (the
 * Falcon's 16 bits); each vdi() call brings the shadow up to the planes
 * first -- what the program drew itself -- and puts what it drew into the
 * planes after, the lines that changed.  libc.slb's own thread shows the
 * planes through the palette, so a pen's colour changed (vs_color) changes
 * what is on the screen already: indexed colour with a live palette.
 *
 * A pen is a colour index as TOS's VDI maps them: on 4 planes pen 1
 * (black) is index 15, pens 2-15 TOS's order; on 8, pen 1 is 255 and 255
 * is 15; on 2, pen 1 is 3.  Nothing is antialiased: an index has no
 * shades.
 */
#include <stdlib.h>
#include <string.h>
#include "vdi_int.h"

#include "../sys/gemsys.h"

/* The bare-metal edition (C9b3): the screen drawn through the shadow is the framebuffer
 * when it has 16 bits a pixel (RGB565, the Falcon's form -- while its
 * own VDI is the screen's); a 32-bit one is drawn straight (vdi.c).  No
 * indexed screens, so no palette. */
static int __ad_vscreen(void **base, unsigned *w, unsigned *h, unsigned *planes, size_t *line, int *rez)
{
    unsigned bits;

    if (gemsys_screen(base, w, h, &bits, line) || bits != 16)
        return 0;
    *planes = 16;
    *rez = 0;
    return 1;
}

static void __xb_vsetrgb(long index, long count, const long *rgb)
{
    (void)index; (void)count; (void)rgb;
}

static void __xb_vgetrgb(long index, long count, long *rgb)
{
    (void)index; (void)count;
    *rgb = 0;
}

static const uint8_t map2[4] = { 0, 3, 1, 2 };
static const uint8_t map4[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };

/* A pen's colour index (1-8 planes). */
unsigned vdi_virt_index(short pen)
{
    unsigned p = (unsigned short)pen;
    switch (vdi_scr.planes) {
    case 1: return p ? 1 : 0;
    case 2: return p < 4 ? map2[p] : 3;
    case 4: return p < 16 ? map4[p] : 15;
    default:
        if (p == 1)
            return 255;
        if (p < 16)
            return map4[p];
        return p == 255 ? 15 : p & 255;
    }
}

/* ---- the lines, between the shadow and the planes ---------------------------- */

static void planes_to_row(const uint8_t *src, uint32_t *dst)
{
    unsigned w = vdi_scr.w, np = vdi_scr.planes;
    if (np == 16) {
        const uint16_t *p = (const uint16_t *)src;
        for (unsigned x = 0; x < w; x++) {
            unsigned v = p[x], r = v >> 11, g = (v >> 5) & 63, b = v & 31;
            dst[x] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
        }
        return;
    }
    const uint16_t *p = (const uint16_t *)src;
    for (unsigned g = 0; g < w / 16; g++, p += np)
        for (unsigned i = 0; i < 16; i++) {
            unsigned c = 0;
            for (unsigned k = 0; k < np; k++)
                c |= ((p[k] >> (15 - i)) & 1u) << k;
            dst[g * 16 + i] = c;
        }
}

static void row_to_planes(const uint32_t *src, uint8_t *dst)
{
    unsigned w = vdi_scr.w, np = vdi_scr.planes;
    if (np == 16) {
        uint16_t *p = (uint16_t *)dst;
        for (unsigned x = 0; x < w; x++) {
            uint32_t v = src[x];
            p[x] = (uint16_t)(((v >> 19) & 31) << 11 | ((v >> 10) & 63) << 5 | ((v >> 3) & 31));
        }
        return;
    }
    uint16_t *p = (uint16_t *)dst;
    for (unsigned g = 0; g < w / 16; g++, p += np) {
        for (unsigned k = 0; k < np; k++)
            p[k] = 0;
        for (unsigned i = 0; i < 16; i++) {
            unsigned c = src[g * 16 + i] & 0xFF;
            for (unsigned k = 0; k < np; k++)
                if (c & (1u << k))
                    p[k] |= (uint16_t)(0x8000 >> i);
        }
    }
}

/* What the program drew into its planes itself, into the shadow. */
void vdi_virt_in(void)
{
    mtx_lock(&vdi_scr.vlock);
    int changed = 0;
    for (unsigned y = 0; y < vdi_scr.h; y++) {
        const uint8_t *pl = vdi_scr.vbase + y * vdi_scr.vline;
        uint8_t *was = vdi_scr.vcopy + y * vdi_scr.vline;
        if (!memcmp(pl, was, vdi_scr.vline))
            continue;
        memcpy(was, pl, vdi_scr.vline);
        planes_to_row(pl, (uint32_t *)(vdi_scr.fb + (size_t)y * vdi_scr.pitch));
        changed = 1;
    }
    if (changed)
        cairo_surface_mark_dirty(vdi_scr.surf);
    mtx_unlock(&vdi_scr.vlock);
}

/* What the VDI drew, into the planes: the lines that changed. */
void vdi_virt_out(void)
{
    mtx_lock(&vdi_scr.vlock);
    cairo_surface_flush(vdi_scr.surf);
    for (unsigned y = 0; y < vdi_scr.h; y++) {
        row_to_planes((const uint32_t *)(vdi_scr.fb + (size_t)y * vdi_scr.pitch), vdi_scr.vrow);
        uint8_t *was = vdi_scr.vcopy + y * vdi_scr.vline;
        if (!memcmp(vdi_scr.vrow, was, vdi_scr.vline))
            continue;
        memcpy(was, vdi_scr.vrow, vdi_scr.vline);
        memcpy(vdi_scr.vbase + y * vdi_scr.vline, vdi_scr.vrow, vdi_scr.vline);
    }
    mtx_unlock(&vdi_scr.vlock);
}

/* ---- the screen ---------------------------------------------------------------- */

/* The program's own screen, if it has one: the shadow made, the pens as
 * the palette has them; 1, or 0 (DISPLAY$ then). */
int vdi_virt_open(void)
{
    void *base;
    unsigned w, h, planes;
    size_t line;
    int rez;
    if (!__ad_vscreen(&base, &w, &h, &planes, &line, &rez))
        return 0;
    uint8_t *shadow = calloc((size_t)w * h, 4);
    uint8_t *copy = malloc(line * h), *row = malloc(line);
    if (!shadow || !copy || !row) {
        free(shadow);
        free(copy);
        free(row);
        return 0;
    }
    memset(copy, 0xA5, line * h);           /* every line read in first */
    vdi_scr.virt = 1;
    vdi_scr.planes = planes;
    vdi_scr.indexed = planes <= 8;
    vdi_scr.rez = rez;
    vdi_scr.vbase = base;
    vdi_scr.vline = line;
    vdi_scr.vcopy = copy;
    vdi_scr.vrow = row;
    vdi_scr.fb = shadow;
    vdi_scr.w = w;
    vdi_scr.h = h;
    vdi_scr.pitch = w * 4;
    vdi_scr.invert = vdi_scr.indexed ? (1u << planes) - 1 : 0xFFFFFF;
    mtx_init(&vdi_scr.vlock, mtx_plain);
    return 1;
}

/* The pens as the palette has them (after the pens' defaults are set). */
void vdi_virt_pens(void)
{
    if (!vdi_scr.indexed)
        return;
    unsigned n = 1u << vdi_scr.planes;
    for (unsigned i = 0; i < n && i < PENS; i++) {
        long rgb = 0;
        __xb_vgetrgb((long)vdi_virt_index((short)i), 1, &rgb);
        vdi_scr.pen[i][0] = (short)(((rgb >> 16) & 255) * 1000 / 255);
        vdi_scr.pen[i][1] = (short)(((rgb >> 8) & 255) * 1000 / 255);
        vdi_scr.pen[i][2] = (short)((rgb & 255) * 1000 / 255);
    }
}

/* vs_color on an indexed screen: the palette's entry too, so what is drawn
 * in the pen already changes. */
void vdi_virt_color(short pen)
{
    if (!vdi_scr.indexed || pen < 0 || (unsigned)pen >= (1u << vdi_scr.planes))
        return;
    const short *p = vdi_scr.pen[pen];
    long rgb = (long)(vdi_level_byte(p[0]) << 16 | vdi_level_byte(p[1]) << 8 | vdi_level_byte(p[2]));
    __xb_vsetrgb((long)vdi_virt_index(pen), 1, &rgb);
}

void vdi_virt_close(void)
{
    if (!vdi_scr.virt)
        return;
    vdi_virt_out();
    free(vdi_scr.vcopy);
    free(vdi_scr.vrow);
    mtx_destroy(&vdi_scr.vlock);
    /* the shadow is vdi_scr.fb: freed by the screen's closing */
}
