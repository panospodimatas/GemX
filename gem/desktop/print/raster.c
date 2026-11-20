/* GemX -- printing's raster: PWG raster in, a printer's language out (the bare-metal edition's progs/print, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The queue's PWG raster (lib/vdi/vdiprint.c), read a line at a time, and
 * written again for a printer that wants something else:
 *   URF     Apple's raster (AirPrint): "UNIRAST\0", the page count, then
 *           each page's 32-byte header (bits a pixel, sGray 0 or sRGB 1,
 *           one side 1, long edge 3, short edge 2, the width, height and
 *           resolution) and its lines in PWG's own code;
 *   PCL     HP's: PCL 5 raster at the page's resolution -- one bit a pixel,
 *           the grey in an 8x8 ordered dither, for a printer without colour;
 *           24-bit RGB by pixel (Configure Image Data) for one with it --
 *           each row TIFF's PackBits (compression mode 2), the paper's size
 *           and both sides asked for, a form feed a page;
 *   ESC/P 2 Epson's: raster graphics (ESC .) in RLE, one bit a dot, black
 *           alone or cyan, magenta, yellow and black dithered, the page's
 *           resolution as its unit, the paper moved down a row at a time.
 * A blank row is skipped, not sent.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "print.h"

/* ---- PWG raster in ------------------------------------------------------------------------------ */

struct pwg_in {
    FILE *f;
    int w, h, bpp, dpi, y, repeat;
    uint8_t hdr[1796];
    uint8_t *line;
    char media[64];
};

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* the next page's header: 1, or 0 none */
static int pwg_page(struct pwg_in *r)
{
    if (fread(r->hdr, 1, sizeof(r->hdr), r->f) != sizeof(r->hdr))
        return 0;
    r->w = (int)be32(r->hdr + 372);
    r->h = (int)be32(r->hdr + 376);
    r->bpp = (int)be32(r->hdr + 388) / 8;
    r->dpi = (int)be32(r->hdr + 276);
    memcpy(r->media, r->hdr + 1732, 63);
    r->media[63] = 0;
    if (r->w <= 0 || r->w > 40000 || r->h <= 0 || (r->bpp != 1 && r->bpp != 3))
        return 0;
    free(r->line);
    r->line = malloc((size_t)r->w * r->bpp);
    r->y = r->repeat = 0;
    return r->line != NULL;
}

/* the page's next line into r->line: 1, or 0 */
static int pwg_line(struct pwg_in *r)
{
    if (r->y >= r->h)
        return 0;
    r->y++;
    if (r->repeat > 0) {
        r->repeat--;
        return 1;
    }
    int c = getc(r->f);
    if (c == EOF)
        return 0;
    r->repeat = c;
    size_t at = 0, n = (size_t)r->w * r->bpp;
    while (at < n) {
        int k = getc(r->f);
        if (k == EOF)
            return 0;
        if (k < 128) {
            uint8_t px[3];
            if (fread(px, 1, (size_t)r->bpp, r->f) != (size_t)r->bpp)
                return 0;
            for (int i = 0; i <= k && at < n; i++, at += (size_t)r->bpp)
                memcpy(r->line + at, px, (size_t)r->bpp);
        } else if (k == 128) {
            memset(r->line + at, 0xFF, n - at);
            at = n;
        } else {
            size_t m = (size_t)(257 - k) * r->bpp;
            if (at + m > n || fread(r->line + at, 1, m, r->f) != m)
                return 0;
            at += m;
        }
    }
    return 1;
}

/* ---- the codes out ------------------------------------------------------------------------------ */

/* PWG's (and URF's) line: its repeat, then runs of pixels */
static void pwg_code(FILE *f, const uint8_t *px, int n, int bpp, int repeat)
{
    putc(repeat - 1, f);
    for (int i = 0; i < n;) {
        int r = 1;
        while (i + r < n && r < 128 && !memcmp(px + (size_t)(i + r) * bpp, px + (size_t)i * bpp, (size_t)bpp))
            r++;
        if (r >= 2) {
            putc(r - 1, f);
            fwrite(px + (size_t)i * bpp, 1, (size_t)bpp, f);
            i += r;
            continue;
        }
        int l = 1;
        while (i + l < n && l < 128 &&
               !(i + l + 1 < n && !memcmp(px + (size_t)(i + l) * bpp, px + (size_t)(i + l + 1) * bpp, (size_t)bpp)))
            l++;
        putc(l == 1 ? 0 : 257 - l, f);
        fwrite(px + (size_t)i * bpp, 1, (size_t)(l * bpp), f);
        i += l;
    }
}

/* TIFF's PackBits: n-1 then n bytes as they are (n 1-128), 1-n then a byte n times (n 2-128); its length */
static size_t packbits(const uint8_t *in, size_t n, uint8_t *out)
{
    size_t o = 0;
    for (size_t i = 0; i < n;) {
        size_t r = 1;
        while (i + r < n && r < 128 && in[i + r] == in[i])
            r++;
        if (r >= 2) {
            out[o++] = (uint8_t)(1 - (int)r);
            out[o++] = in[i];
            i += r;
            continue;
        }
        size_t l = 1;
        while (i + l < n && l < 128 && !(i + l + 1 < n && in[i + l] == in[i + l + 1]))
            l++;
        out[o++] = (uint8_t)(l - 1);
        memcpy(out + o, in + i, l);
        o += l, i += l;
    }
    return o;
}

static const uint8_t bayer8[8][8] = {
    { 0, 32, 8, 40, 2, 34, 10, 42 }, { 48, 16, 56, 24, 50, 18, 58, 26 },
    { 12, 44, 4, 36, 14, 46, 6, 38 }, { 60, 28, 52, 20, 62, 30, 54, 22 },
    { 3, 35, 11, 43, 1, 33, 9, 41 }, { 51, 19, 59, 27, 49, 17, 57, 25 },
    { 15, 47, 7, 39, 13, 45, 5, 37 }, { 63, 31, 55, 23, 61, 29, 53, 21 },
};

/* a level (0 none, 255 full) at x, y: a dot or not */
static int dot(int level, int x, int y)
{
    return level * 64 > (bayer8[y & 7][x & 7] * 4 + 2) * 255 / 4;
}

static int grey(const uint8_t *px, int bpp)
{
    return bpp == 1 ? px[0] : (px[0] * 2126 + px[1] * 7152 + px[2] * 722 + 5000) / 10000;
}

/* PCL 5's paper sizes */
static int pcl_size(const char *media)
{
    return strstr(media, "letter") ? 2 : strstr(media, "legal") ? 3 : strstr(media, "a3") ? 27 :
           strstr(media, "a5") ? 25 : strstr(media, "ledger") ? 6 : strstr(media, "executive") ? 1 : 26;
}

int raster_convert(const char *in, const char *out, int fmt, int color, int copies, const char *sides,
                   char *err, size_t err_room)
{
    struct pwg_in r;
    memset(&r, 0, sizeof(r));
    r.f = fopen(in, "rb");
    char sync[4];
    if (!r.f || fread(sync, 1, 4, r.f) != 4 || memcmp(sync, "RaS2", 4)) {
        snprintf(err, err_room, "the job's raster is not PWG raster");
        if (r.f)
            fclose(r.f);
        return -1;
    }
    FILE *o = fopen(out, "wb");
    if (!o) {
        fclose(r.f);
        snprintf(err, err_room, "no room for the printer's data");
        return -1;
    }
    int duplex = sides && strstr(sides, "two-sided"), tumble = sides && strstr(sides, "short");
    int pages = 0;
    if (fmt == RAST_URF) {                  /* the page count first: a pass to count them */
        while (pwg_page(&r)) {
            pages++;
            while (pwg_line(&r))
                ;
        }
        fseek(r.f, 4, SEEK_SET);
        uint8_t fh[12] = { 'U', 'N', 'I', 'R', 'A', 'S', 'T', 0, (uint8_t)(pages >> 24), (uint8_t)(pages >> 16),
                           (uint8_t)(pages >> 8), (uint8_t)pages };
        fwrite(fh, 1, sizeof(fh), o);
    } else if (fmt == RAST_PCL) {
        fprintf(o, "\033E\033&l%dX", copies > 0 ? copies : 1);
        if (duplex)
            fprintf(o, "\033&l%dS", tumble ? 2 : 1);
    } else {
        fputs("\033@", o);
    }
    pages = 0;
    uint8_t *prev = NULL, *bits = NULL, *pack = NULL, *cmyk[4] = { NULL };
    while (pwg_page(&r)) {
        int w = r.w, bpp = r.bpp, rowb = (w + 7) / 8;
        free(prev);
        free(bits);
        free(pack);
        prev = malloc((size_t)w * 3);
        bits = malloc((size_t)w * 3 + 8);
        pack = malloc((size_t)w * 3 * 2 + 16);
        for (int c = 0; c < 4; c++) {
            free(cmyk[c]);
            cmyk[c] = malloc((size_t)rowb);
        }
        if (!prev || !bits || !pack || !cmyk[3])
            break;
        pages++;
        int skip = 0, pending = 0;
        int rgb = fmt == RAST_PCL && color && bpp == 3;
        if (fmt == RAST_URF) {
            uint8_t ph[32] = { 0 };
            ph[0] = (uint8_t)(bpp * 8);
            ph[1] = bpp == 3 ? 1 : 0;
            ph[2] = (uint8_t)(duplex ? (tumble ? 2 : 3) : 1);
            ph[3] = 4;                      /* normal quality */
            uint32_t v[3] = { (uint32_t)w, (uint32_t)r.h, (uint32_t)r.dpi };
            for (int k = 0; k < 3; k++)
                for (int b = 0; b < 4; b++)
                    ph[12 + 4 * k + b] = (uint8_t)(v[k] >> (24 - 8 * b));
            fwrite(ph, 1, sizeof(ph), o);
        } else if (fmt == RAST_PCL) {
            fprintf(o, "\033&l%dA\033&l0O\033&l0E\033*t%dR\033*r%dS\033*r%dT\033*p0x0Y", pcl_size(r.media), r.dpi, w,
                    r.h);
            if (rgb)
                fwrite("\033*v6W\000\003\010\010\010\010", 1, 11, o);
            fputs("\033*r1A\033*b2M", o);
        } else {
            /* graphics mode; the unit (ESC ( U: 1/3600 inch times), unidirectional; the page's length and
             * margins, in it */
            uint8_t s[] = { 033, '(', 'G', 1, 0, 1, 033, '(', 'U', 1, 0, (uint8_t)(3600 / r.dpi), 033, 'U', 0,
                            033, '(', 'C', 2, 0, (uint8_t)r.h, (uint8_t)(r.h >> 8),
                            033, '(', 'c', 4, 0, 0, 0, (uint8_t)r.h, (uint8_t)(r.h >> 8) };
            fwrite(s, 1, sizeof(s), o);
        }
        for (int y = 0; y < r.h; y++) {
            if (!pwg_line(&r))
                break;
            const uint8_t *px = r.line;
            if (fmt == RAST_URF) {
                if (pending && pending < 256 && !memcmp(px, prev, (size_t)w * bpp)) {
                    pending++;
                    continue;
                }
                if (pending)
                    pwg_code(o, prev, w, bpp, pending);
                memcpy(prev, px, (size_t)w * bpp);
                pending = 1;
                continue;
            }
            /* blank: white across */
            int blank = 1;
            for (int x = 0; x < w * bpp && blank; x++)
                blank = px[x] >= 0xF8;
            if (blank) {
                skip++;
                continue;
            }
            if (fmt == RAST_PCL) {
                if (skip)
                    fprintf(o, "\033*b%dY", skip);
                skip = 0;
                size_t n;
                if (rgb) {
                    n = packbits(px, (size_t)w * 3, pack);
                } else {
                    memset(bits, 0, (size_t)rowb);
                    for (int x = 0; x < w; x++)
                        if (dot(255 - grey(px + (size_t)x * bpp, bpp), x, y))
                            bits[x >> 3] |= (uint8_t)(0x80 >> (x & 7));
                    n = packbits(bits, (size_t)rowb, pack);
                }
                fprintf(o, "\033*b%dW", (int)n);
                fwrite(pack, 1, n, o);
                continue;
            }
            /* ESC/P 2: K alone, or C, M, Y and K, each its own pass of the row */
            int planes = color && bpp == 3 ? 4 : 1;
            for (int c = 0; c < 4; c++)
                memset(cmyk[c], 0, (size_t)rowb);
            for (int x = 0; x < w; x++) {
                const uint8_t *p = px + (size_t)x * bpp;
                if (planes == 1) {
                    if (dot(255 - grey(p, bpp), x, y))
                        cmyk[3][x >> 3] |= (uint8_t)(0x80 >> (x & 7));
                    continue;
                }
                int cc = 255 - p[0], mm = 255 - p[1], yy = 255 - p[2];
                int k = cc < mm ? (cc < yy ? cc : yy) : (mm < yy ? mm : yy);
                int lv[4] = { cc - k, mm - k, yy - k, k };
                for (int q = 0; q < 4; q++)
                    if (dot(lv[q], x + q * 3, y))
                        cmyk[q][x >> 3] |= (uint8_t)(0x80 >> (x & 7));
            }
            if (skip) {
                uint8_t v[] = { 033, '(', 'v', 2, 0, (uint8_t)skip, (uint8_t)(skip >> 8) };
                fwrite(v, 1, sizeof(v), o);
            }
            skip = 0;
            static const int sel[4] = { 2, 1, 4, 0 };       /* ESC r: cyan, magenta, yellow, black */
            for (int c = planes == 1 ? 3 : 0; c < 4; c++) {
                int any = 0;
                for (int b = 0; b < rowb && !any; b++)
                    any = cmyk[c][b] != 0;
                if (!any)
                    continue;
                size_t n = packbits(cmyk[c], (size_t)rowb, pack);
                uint8_t g[] = { 033, 'r', (uint8_t)sel[c], 033, '.', 1, (uint8_t)(3600 / r.dpi),
                                (uint8_t)(3600 / r.dpi), 1, (uint8_t)w, (uint8_t)(w >> 8) };
                fwrite(g, 1, sizeof(g), o);
                fwrite(pack, 1, n, o);
                putc('\r', o);
            }
            static const uint8_t down[] = { 033, '(', 'v', 2, 0, 1, 0 };     /* a row down */
            fwrite(down, 1, sizeof(down), o);
        }
        if (fmt == RAST_URF) {
            if (pending)
                pwg_code(o, prev, w, bpp, pending);
        } else if (fmt == RAST_PCL) {
            fputs("\033*rB\f", o);
        } else {
            putc('\f', o);
        }
    }
    if (fmt == RAST_PCL)
        fputs("\033E", o);
    else if (fmt == RAST_ESCP)
        fputs("\033@", o);
    free(prev);
    free(bits);
    free(pack);
    for (int c = 0; c < 4; c++)
        free(cmyk[c]);
    free(r.line);
    fclose(r.f);
    int bad = ferror(o);
    if (fclose(o) || bad || !pages) {
        snprintf(err, err_room, pages ? "the printer's data not written" : "the job's raster has no pages");
        return -1;
    }
    return 0;
}
