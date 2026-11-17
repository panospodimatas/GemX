/* OpenTOS -- VDI.SLB's raster functions, and what cairo does not draw:
 * cell arrays, the contour fill, a pixel read (G4d, design.md D23, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A memory form (MFDB) is GEM's; its address is 64 bits, and so is each
 * MFDB's pointer in the parameter block: contrl[7-10] the source's,
 * contrl[11-14] the destination's, low word first (abi.md §8).  An MFDB
 * whose address is 0 is the screen.  The screen's own form -- the device
 * form -- is DISPLAY$'s, 32 bits a pixel; a form of 1 to 8 planes is the
 * ST's interleaved words in the device form, plane after plane in the
 * standard form, vr_trnfm turning one into the other.  vro_cpyfm's logic
 * operations work on a 32-bit form's pixels inverted, white their 0 bits
 * as on the ST, so ALL_WHITE is white and S_OR_D lays black ink over
 * white; on a form of planes, on the pens' bits.  vrt_cpyfm draws a
 * one-plane form in two pens.  A printer's page (D117) is not pixels to
 * read: a form copied onto it is drawn as an image (vdiprint.c), and the
 * page itself copied, read or filled up to a contour gives nothing.
 */
#include <stdlib.h>
#include <string.h>
#include "vdi_int.h"

/* ---- forms ------------------------------------------------------------------- */

/* fd_wdwidth is a row's 16-bit words a plane, as GEM's: a row is
 * fd_wdwidth * 2 * planes bytes, a 32-plane form's too -- but the
 * screen's, which is DISPLAY$'s pitch. */
static MFDB screen_form_of(const struct ws *w)
{
    if (w && w->bm_surf)                    /* EdDI: a bitmap's workstation's "screen" is its bitmap */
        return w->bm;
    MFDB m = { vdi_scr.fb, (short)vdi_scr.w, (short)vdi_scr.h, (short)((vdi_scr.w + 15) / 16),
               0, 32, 0, 0, 0 };
    return m;
}
#define screen_form() screen_form_of(w)

static size_t row_bytes(const MFDB *m)
{
    return m->fd_addr == (void *)vdi_scr.fb ? vdi_scr.pitch : (size_t)m->fd_wdwidth * 2 * m->fd_nplanes;
}

static MFDB *mfdb_at(const short *c)
{
    uint64_t a = (uint16_t)c[0] | (uint64_t)(uint16_t)c[1] << 16 | (uint64_t)(uint16_t)c[2] << 32 |
                 (uint64_t)(uint16_t)c[3] << 48;
    return (MFDB *)(uintptr_t)a;
}

/* A pixel of a form, as a 32-bit value: a 32-plane form's own; a form of
 * planes, the pen its bits make, as the pen's colour. */
static uint32_t pen_rgb(unsigned pen)
{
    if (vdi_scr.indexed)
        return vdi_pen_pixel((short)(pen & (PENS - 1)));
    const short *p = vdi_scr.pen[pen & (PENS - 1)];
    return vdi_level_byte(p[0]) << 16 | vdi_level_byte(p[1]) << 8 | vdi_level_byte(p[2]);
}

static uint32_t *row32(const MFDB *m, int y)
{
    return (uint32_t *)((uint8_t *)m->fd_addr + (size_t)y * row_bytes(m));
}

/* the bit of pixel x in plane k of an interleaved (device) form's row */
static unsigned plane_bit(const MFDB *m, int x, int y, int k)
{
    const uint16_t *r = (const uint16_t *)((const uint8_t *)m->fd_addr + (size_t)y * row_bytes(m));
    return (r[(x / 16) * m->fd_nplanes + k] >> (15 - x % 16)) & 1;
}

static void plane_set(MFDB *m, int x, int y, int k, unsigned v)
{
    uint16_t *r = (uint16_t *)((uint8_t *)m->fd_addr + (size_t)y * row_bytes(m));
    uint16_t bit = (uint16_t)(0x8000 >> (x % 16));
    if (v)
        r[(x / 16) * m->fd_nplanes + k] |= bit;
    else
        r[(x / 16) * m->fd_nplanes + k] &= (uint16_t)~bit;
}

static uint32_t get_px(const MFDB *m, int x, int y)
{
    if (m->fd_nplanes == 32)
        return row32(m, y)[x] & 0xFFFFFF;
    unsigned pen = 0;
    for (int k = 0; k < m->fd_nplanes; k++)
        pen |= plane_bit(m, x, y, k) << k;
    return pen;                         /* a pen, for a form of planes */
}

static void put_px(MFDB *m, int x, int y, uint32_t v)
{
    if (m->fd_nplanes == 32) {
        row32(m, y)[x] = v & 0xFFFFFF;
        return;
    }
    for (int k = 0; k < m->fd_nplanes; k++)
        plane_set(m, x, y, k, (v >> k) & 1);
}

/* ---- vro_cpyfm: the sixteen logic operations ------------------------------- */

static uint32_t logic(int op, uint32_t s, uint32_t d)
{
    switch (op & 15) {
    case 0:  return 0;
    case 1:  return s & d;
    case 2:  return s & ~d;
    case 3:  return s;
    case 4:  return ~s & d;
    case 5:  return d;
    case 6:  return s ^ d;
    case 7:  return s | d;
    case 8:  return ~(s | d);
    case 9:  return ~(s ^ d);
    case 10: return ~d;
    case 11: return s | ~d;
    case 12: return ~s;
    case 13: return ~s | d;
    case 14: return ~(s & d);
    default: return 0xFFFFFFFF;
    }
}

/* A form onto a printer's page (D117): its rectangle an image, drawn
 * there by the logic operation's nearest of cairo's (vdiprint.c); the
 * page as a source gives nothing.  0: into memory, as ever. */
static int prn_cpyfm(struct ws *w, int op, const short *pxy, MFDB *src, MFDB *dst, int two_pens, short fg,
                     short bg)
{
    if (dst && dst->fd_addr)
        return 0;
    if (!src || !src->fd_addr)
        return 1;
    int sx = pxy[0] < pxy[2] ? pxy[0] : pxy[2], sy = pxy[1] < pxy[3] ? pxy[1] : pxy[3];
    int wd = abs(pxy[2] - pxy[0]) + 1, ht = abs(pxy[3] - pxy[1]) + 1;
    int dx = pxy[4] < pxy[6] ? pxy[4] : pxy[6], dy = pxy[5] < pxy[7] ? pxy[5] : pxy[7];
    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, wd, ht);
    if (cairo_surface_status(img)) {
        cairo_surface_destroy(img);
        return 1;
    }
    uint32_t *d = (uint32_t *)cairo_image_surface_get_data(img);
    int stride = cairo_image_surface_get_stride(img) / 4;
    int inv = !two_pens && ((op & 15) == NOT_S || (op & 15) == NOTS_AND_D || (op & 15) == NOTS_OR_D);
    for (int y = 0; y < ht; y++)
        for (int x = 0; x < wd; x++) {
            int sxx = sx + x, syy = sy + y;
            uint32_t v = 0;
            if (sxx >= 0 && syy >= 0 && sxx < src->fd_w && syy < src->fd_h) {
                uint32_t s = get_px(src, sxx, syy);
                if (two_pens) {
                    int bit = src->fd_nplanes == 32 ? s != 0 : (int)(s & 1);
                    switch (op) {
                    case MD_REPLACE: v = 0xFF000000u | vdi_ws_pen_pixel(w, bit ? fg : bg); break;
                    case MD_TRANS:   v = bit ? 0xFF000000u | vdi_ws_pen_pixel(w, fg) : 0; break;
                    case MD_XOR:     v = bit ? 0xFFFFFFFFu : 0; break;
                    default:         v = bit ? 0 : 0xFF000000u | vdi_ws_pen_pixel(w, fg); break;
                    }
                } else {
                    v = src->fd_nplanes == 32 ? s : vdi_ws_pen_pixel(w, (short)(s & (PENS - 1)));
                    v = 0xFF000000u | (inv ? ~v & 0xFFFFFF : v);
                }
            }
            d[y * stride + x] = v;
        }
    cairo_surface_mark_dirty(img);
    vdi_prn_cpyfm_draw(w, img, two_pens ? (op == MD_XOR ? S_XOR_D : S_ONLY) : op, dx, dy);
    cairo_surface_destroy(img);
    return 1;
}

/* pxy: the source rectangle, then the destination's (its size the
 * source's); clipped to both forms and to the workstation's clip when the
 * destination is the screen. */
static void cpyfm(struct ws *w, int op, const short *pxy, MFDB *src, MFDB *dst, int two_pens,
                  short fg, short bg)
{
    if (w->prn && prn_cpyfm(w, op, pxy, src, dst, two_pens, fg, bg))
        return;                             /* a printer's page (D117) */
    MFDB ss = screen_form(), ds = screen_form();
    if (!src || !src->fd_addr)
        src = &ss;
    if (!dst || !dst->fd_addr)
        dst = &ds;
    int sx = pxy[0] < pxy[2] ? pxy[0] : pxy[2], sy = pxy[1] < pxy[3] ? pxy[1] : pxy[3];
    int wd = abs(pxy[2] - pxy[0]) + 1, ht = abs(pxy[3] - pxy[1]) + 1;
    int dx = pxy[4] < pxy[6] ? pxy[4] : pxy[6], dy = pxy[5] < pxy[7] ? pxy[5] : pxy[7];
    /* clip: the forms, then the workstation's on the screen */
    int cx1 = 0, cy1 = 0, cx2 = dst->fd_w - 1, cy2 = dst->fd_h - 1;
    if (dst == &ds && w->clip) {
        int x1 = w->cx1 < w->cx2 ? w->cx1 : w->cx2, x2 = w->cx1 < w->cx2 ? w->cx2 : w->cx1;
        int y1 = w->cy1 < w->cy2 ? w->cy1 : w->cy2, y2 = w->cy1 < w->cy2 ? w->cy2 : w->cy1;
        cx1 = x1 > cx1 ? x1 : cx1, cy1 = y1 > cy1 ? y1 : cy1;
        cx2 = x2 < cx2 ? x2 : cx2, cy2 = y2 < cy2 ? y2 : cy2;
    }
    uint32_t mask = dst->fd_nplanes == 32 ? vdi_scr.invert : 0xFFFFFFFF;  /* what a pixel has */
    vdi_flush(w);
    int down = !(dst->fd_addr == src->fd_addr && dy > sy);  /* overlapping: the right order */
    int right = !(dst->fd_addr == src->fd_addr && dy == sy && dx > sx);
    if (!two_pens && op == S_ONLY && src->fd_nplanes == 32 && dst->fd_nplanes == 32 && !vdi_scr.indexed) {
        /* the common copy -- menus' and dialogs' save-under, scrolling: each row's clipped span at
         * once, the destination never read (the screen's reads are uncached); as the loop below */
        int i0 = 0, i1 = wd - 1;
        i0 = -sx > i0 ? -sx : i0;
        i0 = cx1 - dx > i0 ? cx1 - dx : i0;
        i1 = src->fd_w - 1 - sx < i1 ? src->fd_w - 1 - sx : i1;
        i1 = cx2 - dx < i1 ? cx2 - dx : i1;
        for (int j = 0; i0 <= i1 && j < ht; j++) {
            int y = down ? j : ht - 1 - j;
            int syy = sy + y, dyy = dy + y;
            if (syy < 0 || syy >= src->fd_h || dyy < cy1 || dyy > cy2)
                continue;
            const uint32_t *s = row32(src, syy) + sx;
            uint32_t *d = row32(dst, dyy) + dx;
            if (right)
                for (int i = i0; i <= i1; i++)
                    d[i] = s[i] & 0xFFFFFF;
            else
                for (int i = i1; i >= i0; i--)
                    d[i] = s[i] & 0xFFFFFF;
        }
        cairo_surface_mark_dirty(vdi_scr.surf);
        return;
    }
    for (int j = 0; j < ht; j++) {
        int y = down ? j : ht - 1 - j;
        int syy = sy + y, dyy = dy + y;
        if (syy < 0 || syy >= src->fd_h || dyy < cy1 || dyy > cy2)
            continue;
        for (int i = 0; i < wd; i++) {
            int x = right ? i : wd - 1 - i;
            int sxx = sx + x, dxx = dx + x;
            if (sxx < 0 || sxx >= src->fd_w || dxx < cx1 || dxx > cx2)
                continue;
            uint32_t s = get_px(src, sxx, syy);
            if (two_pens) {                 /* vrt_cpyfm: a one-plane form */
                int bit = src->fd_nplanes == 32 ? s != 0 : (int)(s & 1);
                switch (op) {
                case MD_REPLACE: put_px(dst, dxx, dyy, dst->fd_nplanes == 32 ? pen_rgb((unsigned)(bit ? fg : bg))
                                                                              : (uint32_t)(bit ? fg : bg)); break;
                case MD_TRANS: if (bit) put_px(dst, dxx, dyy, dst->fd_nplanes == 32 ? pen_rgb((unsigned)fg) : (uint32_t)fg); break;
                case MD_XOR:   if (bit) put_px(dst, dxx, dyy, ~get_px(dst, dxx, dyy) & mask); break;
                default:       if (!bit) put_px(dst, dxx, dyy, dst->fd_nplanes == 32 ? pen_rgb((unsigned)fg) : (uint32_t)fg); break;
                }
                continue;
            }
            if (src->fd_nplanes != 32 && dst->fd_nplanes == 32 && !vdi_scr.indexed)
                s = pen_rgb(s);             /* pens to colours */
            if (dst->fd_nplanes == 32 && vdi_scr.indexed)   /* indexes: white 0 already */
                put_px(dst, dxx, dyy, logic(op, s, get_px(dst, dxx, dyy)) & mask);
            else if (dst->fd_nplanes == 32) /* on the pixels inverted: white 0 bits */
                put_px(dst, dxx, dyy, ~logic(op, ~s, ~get_px(dst, dxx, dyy)));
            else
                put_px(dst, dxx, dyy, logic(op, s, get_px(dst, dxx, dyy)));
        }
    }
    cairo_surface_mark_dirty(vdi_scr.surf);
}

/* ---- vr_trnfm: standard form <-> device form ---------------------------------- */

static void trnfm(MFDB *src, MFDB *dst)
{
    if (!src || !dst || !src->fd_addr || !dst->fd_addr)
        return;
    int planes = src->fd_nplanes, wpl = src->fd_wdwidth, h = src->fd_h;
    size_t pw = (size_t)wpl * h;        /* a plane's words */
    if (planes == 32 || planes == 1) {  /* the same either way */
        memmove(dst->fd_addr, src->fd_addr, pw * 2 * planes);
    } else {
        uint16_t *tmp = malloc(pw * planes * 2);
        if (!tmp)
            return;
        const uint16_t *s = src->fd_addr;
        for (int y = 0; y < h; y++)
            for (int g = 0; g < wpl; g++)
                for (int k = 0; k < planes; k++) {
                    /* standard: plane after plane; device: a group's words in turn */
                    size_t std = (size_t)k * pw + (size_t)y * wpl + g;
                    size_t dev = ((size_t)y * wpl + g) * planes + k;
                    if (src->fd_stand)
                        tmp[dev] = s[std];
                    else
                        tmp[std] = s[dev];
                }
        memcpy(dst->fd_addr, tmp, pw * planes * 2);
        free(tmp);
    }
    dst->fd_stand = !src->fd_stand;
}

/* ---- cell arrays -------------------------------------------------------------- */

/* v_cellarray: a row length, a count of rows, the pens; drawn into the
 * rectangle, each cell its share. */
static void cellarray(struct ws *w, const short *pxy, int rowlen, int elused, int nrows,
                      const short *pens)
{
    int x1 = pxy[0] < pxy[2] ? pxy[0] : pxy[2], x2 = pxy[0] < pxy[2] ? pxy[2] : pxy[0];
    int y1 = pxy[1] < pxy[3] ? pxy[1] : pxy[3], y2 = pxy[1] < pxy[3] ? pxy[3] : pxy[1];
    if (elused <= 0 || nrows <= 0)
        return;
    double cw = (double)(x2 - x1 + 1) / elused, ch = (double)(y2 - y1 + 1) / nrows;
    for (int r = 0; r < nrows; r++)
        for (int e = 0; e < elused; e++) {
            vdi_source_pen(w, pens[r * rowlen + e]);
            double ax = x1 + e * cw, ay = y1 + r * ch;
            cairo_rectangle(w->cr, (int)ax, (int)ay, (int)(ax + cw) - (int)ax, (int)(ay + ch) - (int)ay);
            cairo_fill(w->cr);
        }
}

/* The pen whose colour a pixel is, or -1: none exactly. */
static short pen_of(uint32_t rgb)
{
    for (int i = 0; i < PENS; i++)
        if (pen_rgb((unsigned)i) == rgb)
            return (short)i;
    return -1;
}

/* vq_cellarray: the pens of the cells' centres. */
static void q_cellarray(struct ws *w, const short *pxy, int rowlen, int nrows, short *pens, short *el_used,
                        short *rows_used, short *invalid)
{
    MFDB s = screen_form();
    int x1 = pxy[0] < pxy[2] ? pxy[0] : pxy[2], x2 = pxy[0] < pxy[2] ? pxy[2] : pxy[0];
    int y1 = pxy[1] < pxy[3] ? pxy[1] : pxy[3], y2 = pxy[1] < pxy[3] ? pxy[3] : pxy[1];
    int bad = 0;
    double cw = (double)(x2 - x1 + 1) / rowlen, ch = (double)(y2 - y1 + 1) / nrows;
    vdi_flush(w);
    for (int r = 0; r < nrows; r++)
        for (int e = 0; e < rowlen; e++) {
            int x = x1 + (int)(e * cw + cw / 2), y = y1 + (int)(r * ch + ch / 2);
            short p = x < s.fd_w && y < s.fd_h ? pen_of(get_px(&s, x, y)) : -1;
            bad |= p < 0;
            pens[r * rowlen + e] = p;
        }
    *el_used = (short)rowlen;
    *rows_used = (short)nrows;
    *invalid = (short)bad;
}

/* ---- v_contourfill ------------------------------------------------------------ */

/* From (x, y): pen >= 0, fill up to pixels of that pen's colour; -1, the
 * area of the seed's colour.  A scanline fill marking what it fills, then
 * the fill's source (pattern, pen) painted through the marks. */
static void contourfill(struct ws *w, int x, int y, short pen)
{
    MFDB s = screen_form();
    if (x < 0 || y < 0 || x >= s.fd_w || y >= s.fd_h)
        return;
    vdi_flush(w);
    uint32_t seed = get_px(&s, x, y), edge = pen >= 0 ? pen_rgb((unsigned)pen) : 0;
    int cx1 = 0, cy1 = 0, cx2 = s.fd_w - 1, cy2 = s.fd_h - 1;
    if (w->clip) {
        cx1 = w->cx1 < w->cx2 ? w->cx1 : w->cx2, cx2 = w->cx1 < w->cx2 ? w->cx2 : w->cx1;
        cy1 = w->cy1 < w->cy2 ? w->cy1 : w->cy2, cy2 = w->cy1 < w->cy2 ? w->cy2 : w->cy1;
    }
#define INSIDE(px) (pen >= 0 ? (px) != edge : (px) == seed)
    if (!INSIDE(seed) || x < cx1 || x > cx2 || y < cy1 || y > cy2)
        return;
    size_t n = (size_t)s.fd_w * s.fd_h;
    uint8_t *mark = calloc(n, 1);
    int *stack = malloc(sizeof(int) * 2 * 65536);
    if (!mark || !stack) {
        free(mark);
        free(stack);
        return;
    }
    int sp = 0;
    stack[sp++] = x, stack[sp++] = y;
    while (sp) {
        int py = stack[--sp], px = stack[--sp];
        int l = px, r = px;
        while (l > cx1 && !mark[(size_t)py * s.fd_w + l - 1] && INSIDE(get_px(&s, l - 1, py)))
            l--;
        while (r < cx2 && !mark[(size_t)py * s.fd_w + r + 1] && INSIDE(get_px(&s, r + 1, py)))
            r++;
        for (int i = l; i <= r; i++)
            mark[(size_t)py * s.fd_w + i] = 1;
        for (int d = -1; d <= 1; d += 2) {
            int ny = py + d;
            if (ny < cy1 || ny > cy2)
                continue;
            for (int i = l; i <= r; i++)
                if (!mark[(size_t)ny * s.fd_w + i] && INSIDE(get_px(&s, i, ny)) &&
                    (i == l || !INSIDE(get_px(&s, i - 1, ny)) || mark[(size_t)ny * s.fd_w + i - 1]) &&
                    sp < 2 * 65536 - 2)
                    stack[sp++] = i, stack[sp++] = ny;
        }
    }
#undef INSIDE
    /* the marks as rectangles of runs, filled with the fill's source */
    for (int yy = cy1; yy <= cy2; yy++)
        for (int xx = cx1; xx <= cx2; xx++) {
            if (!mark[(size_t)yy * s.fd_w + xx])
                continue;
            int e = xx;
            while (e + 1 <= cx2 && mark[(size_t)yy * s.fd_w + e + 1])
                e++;
            cairo_rectangle(w->cr, xx, yy, e - xx + 1, 1);
            xx = e;
        }
    free(mark);
    free(stack);
    vdi_fill_path(w, 0);
}

/* ---- the opcodes ------------------------------------------------------------- */

void vdi_raster(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po)
{
    (void)po;
    switch (op) {
    case 109:                                       /* vro_cpyfm(mode, pxy, src, dst) */
        cpyfm(w, in[0], pt, mfdb_at(c + 7), mfdb_at(c + 11), 0, 0, 0);
        break;
    case 121:                                       /* vrt_cpyfm(mode, pxy, src, dst, pens) */
        cpyfm(w, in[0], pt, mfdb_at(c + 7), mfdb_at(c + 11), 1, vdi_clamp_pen(in[1]),
              vdi_clamp_pen(in[2]));
        break;
    case 110:                                       /* vr_trnfm(src, dst) */
        trnfm(mfdb_at(c + 7), mfdb_at(c + 11));
        break;
    case 10: {                                      /* v_cellarray, in its own writing mode */
        short mode = w->wrmode;
        if (c[10] >= MD_REPLACE && c[10] <= MD_ERASE)
            w->wrmode = c[10];
        cellarray(w, pt, c[7], c[8], c[9], in);
        w->wrmode = mode;
        vdi_flush(w);
        break;
    }
    case 27:                                        /* vq_cellarray */
        if (w->prn) {                           /* a page: nothing to read */
            c[9] = c[10] = 0, c[11] = 1;
            break;
        }
        q_cellarray(w, pt, c[7], c[8], io, &c[9], &c[10], &c[11]);
        c[4] = (short)(c[7] * c[8]);
        break;
    case 103:                                       /* v_contourfill(x, y; pen) */
        if (w->prn)
            break;
        contourfill(w, pt[0], pt[1], in[0]);
        vdi_flush(w);
        break;
    case 105: {                                     /* v_get_pixel(x, y) */
        if (w->prn) {                           /* a page: white */
            io[0] = io[1] = 0, io[2] = 0;
            c[4] = 3;
            break;
        }
        MFDB s = screen_form();
        vdi_flush(w);
        uint32_t v = pt[0] >= 0 && pt[1] >= 0 && pt[0] < s.fd_w && pt[1] < s.fd_h ? get_px(&s, pt[0], pt[1]) : 0;
        io[0] = (short)(v >> 16);               /* true colour: the pixel's value */
        io[1] = (short)(v & 0xFFFF);
        io[2] = pen_of(v);                      /* and its pen, -1 if none */
        if (vdi_scr.indexed) {                  /* an indexed screen: the index, the pen */
            io[0] = (short)v;
            io[1] = io[2];
        }
        c[4] = 3;
        break;
    }
    }
}
