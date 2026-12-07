/* GemX -- AES.SLB's resources: a .RSC made native (G5c, design.md
 * D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A .RSC is GEM's: a header of 18 words, then the objects (24 bytes
 * each, ob_spec an offset), TEDINFOs (28), ICONBLKs (34), BITBLKs (14),
 * the trees' and free strings' and free images' tables of offsets, the
 * strings and the images -- in the ST's byte order (an Atari's) or a PC's,
 * whichever makes sense of the header.  rsrc_load reads one into native
 * structures with 64-bit pointers into a copy of the file, its image
 * words in the program's own order, and fixes every object's place from
 * characters to pixels by the AES's 8x16 cell (rsrc_obfix).  Its strings
 * are UTF-8, as every string the AES takes: an old file's, in its
 * machine's character set (an Atari's umlauts and ß, a PC's code page),
 * made so as they are read.  One resource a program at a time, as GEM's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include "aes_int.h"
#include "codepages.h"     /* the bare-metal edition's, as GemX carries it */

struct rsc {
    uint8_t  *file;                         /* the file's copy: strings, images */
    size_t    size;
    OBJECT   *obj;
    TEDINFO  *ted;
    ICONBLK  *ib;
    BITBLK   *bb;
    OBJECT  **trees;                        /* global[]'s ap_ptree */
    char    **frstr;
    BITBLK  **frimg;
    int       nobs, ntree, nted, nib, nbb, nstring, nimages;
    char    **conv;                         /* strings made UTF-8, each its own block */
    int       nconv, capconv;
    const uint16_t *page;                   /* the file's character set: 80h-FFh */
};

static struct rsc rs;

static unsigned w16(const uint8_t *p, int be)
{
    return be ? (unsigned)p[0] << 8 | p[1] : (unsigned)p[1] << 8 | p[0];
}

static unsigned long w32(const uint8_t *p, int be)
{
    return be ? (unsigned long)w16(p, 1) << 16 | w16(p + 2, 1) : (unsigned long)w16(p + 2, 0) << 16 | w16(p, 0);
}

/* the header's sense in byte order be */
static int header_ok(const uint8_t *f, size_t n, int be)
{
    if (n < 36)
        return 0;
    unsigned obj = w16(f + 2, be), ted = w16(f + 4, be), ib = w16(f + 6, be), bb = w16(f + 8, be);
    unsigned frstr = w16(f + 10, be), frimg = w16(f + 16, be), tr = w16(f + 18, be);
    unsigned nobs = w16(f + 20, be), ntree = w16(f + 22, be), nted = w16(f + 24, be), nib = w16(f + 26, be);
    unsigned nbb = w16(f + 28, be), nstr = w16(f + 30, be), nimg = w16(f + 32, be), size = w16(f + 34, be);
    return size <= n && size >= 36 && obj + nobs * 24u <= size && ted + nted * 28u <= size &&
           ib + nib * 34u <= size && bb + nbb * 14u <= size && tr + ntree * 4u <= size &&
           frstr + nstr * 4u <= size && frimg + nimg * 4u <= size && ntree <= nobs && nobs < 8192;
}

/* the image words at off, n bytes, swapped into the program's own order
 * (an ST's file's), each word once */
static void swap_words(uint8_t *done, size_t off, size_t n)
{
    for (size_t k = off; k + 1 < off + n && k + 1 < rs.size; k += 2) {
        if (done[k / 2])
            continue;
        done[k / 2] = 1;
        uint8_t t = rs.file[k];
        rs.file[k] = rs.file[k + 1];
        rs.file[k + 1] = t;
    }
}

static void *at(unsigned long off)
{
    return off && off < rs.size ? rs.file + off : NULL;
}

/* the file's character set (D33): a file keeps its origin's -- an ST's the
 * Atari's (ATARICP, GemX's names, ST by default), a PC's GemX's PC code
 * page (CODEPAGE, 858 by default) */
static const uint16_t *file_page(int be)
{
    if (!be)
        return codepage_now();
    const char *v = getenv("ATARICP");
    const uint16_t *t = v ? atari_set_high(v) : NULL;
    return t ? t : atari_st_high;
}

/* s as it is when it reads as UTF-8 (ASCII, or a resource made for
 * GemX); else its bytes in the file's character set, made UTF-8 in a
 * block of its own of room bytes at least (an edited field's) -- an old
 * resource's umlauts, ß, ... */
static char *utf8_of(char *s, size_t room)
{
    if (!s)
        return s;
    const unsigned char *u = (const unsigned char *)s;
    int ok = 1;
    for (size_t i = 0; u[i] && ok;) {
        unsigned c = u[i];
        int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        if (more < 0) {
            ok = 0;
            break;
        }
        i++;
        for (int k = 0; k < more; k++, i++)
            if ((u[i] & 0xC0) != 0x80)
                ok = 0;
    }
    if (ok)
        return s;
    size_t n = strlen(s), need = 3 * n + 1;
    char *o = malloc(need > room ? need : room);
    if (!o || (rs.nconv == rs.capconv && !(rs.conv = realloc(rs.conv, sizeof(char *) * (size_t)(rs.capconv += 64))))) {
        free(o);
        return s;
    }
    rs.conv[rs.nconv++] = o;
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = u[i] < 0x80 ? u[i] : rs.page[u[i] - 0x80];
        if (!c)
            c = '?';                        /* a byte its set leaves undefined */
        if (c < 0x80) {
            o[k++] = (char)c;
        } else if (c < 0x800) {
            o[k++] = (char)(0xC0 | c >> 6);
            o[k++] = (char)(0x80 | (c & 0x3F));
        } else {
            o[k++] = (char)(0xE0 | c >> 12);
            o[k++] = (char)(0x80 | (c >> 6 & 0x3F));
            o[k++] = (char)(0x80 | (c & 0x3F));
        }
    }
    o[k] = 0;
    return o;
}

void aes_rsrc_free(void)
{
    for (int i = 0; i < rs.nconv; i++)
        free(rs.conv[i]);
    free(rs.conv);
    free(rs.file);
    free(rs.obj);
    free(rs.ted);
    free(rs.ib);
    free(rs.bb);
    free(rs.trees);
    free(rs.frstr);
    free(rs.frimg);
    memset(&rs, 0, sizeof(rs));
}

/* rsrc_obfix: an object's x, y, w, h from characters (low byte) and
 * pixels (high byte) to pixels; 80 characters wide the screen's width. */
short aes_rsrc_obfix(OBJECT *t, short obj)
{
    short cw = 8, ch = 16;
    short *v[4] = { &t[obj].ob_x, &t[obj].ob_y, &t[obj].ob_width, &t[obj].ob_height };
    for (int k = 0; k < 4; k++) {
        unsigned u = (unsigned short)*v[k];
        int lo = (int)(u & 0xFF), hi = (signed char)(u >> 8);
        if ((k == 0 || k == 2) && lo == 80)
            *v[k] = (short)aes_screen_width();
        else
            *v[k] = (short)(lo * (k & 1 ? ch : cw) + hi);
    }
    return 1;
}

/* A resource in memory (a file's bytes, n of them), made native: 0 or 1. */
static int make(const uint8_t *f, size_t n)
{
    int be = header_ok(f, n, 1) ? 1 : header_ok(f, n, 0) ? 0 : -1;
    if (be < 0)
        return 0;
    aes_rsrc_free();
    rs.page = file_page(be);
    rs.size = w16(f + 34, be);
    rs.file = malloc(rs.size);
    if (!rs.file)
        return 0;
    memcpy(rs.file, f, rs.size);
    const uint8_t *h = f;
    unsigned o_obj = w16(h + 2, be), o_ted = w16(h + 4, be), o_ib = w16(h + 6, be), o_bb = w16(h + 8, be);
    unsigned o_frstr = w16(h + 10, be), o_frimg = w16(h + 16, be), o_tr = w16(h + 18, be);
    rs.nobs = (int)w16(h + 20, be), rs.ntree = (int)w16(h + 22, be), rs.nted = (int)w16(h + 24, be);
    rs.nib = (int)w16(h + 26, be), rs.nbb = (int)w16(h + 28, be), rs.nstring = (int)w16(h + 30, be);
    rs.nimages = (int)w16(h + 32, be);
    rs.obj = calloc((size_t)rs.nobs + 1, sizeof(OBJECT));
    rs.ted = calloc((size_t)rs.nted + 1, sizeof(TEDINFO));
    rs.ib = calloc((size_t)rs.nib + 1, sizeof(ICONBLK));
    rs.bb = calloc((size_t)rs.nbb + 1, sizeof(BITBLK));
    rs.trees = calloc((size_t)rs.ntree + 1, sizeof(OBJECT *));
    rs.frstr = calloc((size_t)rs.nstring + 1, sizeof(char *));
    rs.frimg = calloc((size_t)rs.nimages + 1, sizeof(BITBLK *));
    uint8_t *done = calloc(rs.size / 2 + 1, 1);
    if (!rs.obj || !rs.ted || !rs.ib || !rs.bb || !rs.trees || !rs.frstr || !rs.frimg || !done) {
        free(done);
        aes_rsrc_free();
        return 0;
    }
    int swap = be;                          /* AArch64 is little-endian: an ST's words swapped */
    for (int i = 0; i < rs.nted; i++) {
        const uint8_t *p = f + o_ted + i * 28;
        TEDINFO *t = &rs.ted[i];
        short *s = &t->te_font;
        for (int k = 0; k < 8; k++)
            s[k] = (short)w16(p + 12 + 2 * k, be);
        /* the text in UTF-8 with room for its field's length in UTF-8 */
        t->te_ptext = utf8_of(at(w32(p, be)), t->te_txtlen > 0 ? 3 * (size_t)t->te_txtlen + 1 : 0);
        t->te_ptmplt = utf8_of(at(w32(p + 4, be)), 0);
        t->te_pvalid = at(w32(p + 8, be));
    }
    for (int i = 0; i < rs.nib; i++) {
        const uint8_t *p = f + o_ib + i * 34;
        ICONBLK *b = &rs.ib[i];
        unsigned long m = w32(p, be), d = w32(p + 4, be);
        b->ib_pmask = at(m);
        b->ib_pdata = at(d);
        b->ib_ptext = utf8_of(at(w32(p + 8, be)), 0);
        short *s = &b->ib_char;
        for (int k = 0; k < 11; k++)
            s[k] = (short)w16(p + 12 + 2 * k, be);
        size_t bytes = (size_t)((b->ib_wicon + 15) / 16 * 2) * (size_t)b->ib_hicon;
        if (swap && m)
            swap_words(done, m, bytes);
        if (swap && d)
            swap_words(done, d, bytes);
    }
    for (int i = 0; i < rs.nbb; i++) {
        const uint8_t *p = f + o_bb + i * 14;
        BITBLK *b = &rs.bb[i];
        unsigned long d = w32(p, be);
        b->bi_pdata = at(d);
        short *s = &b->bi_wb;
        for (int k = 0; k < 5; k++)
            s[k] = (short)w16(p + 4 + 2 * k, be);
        if (swap && d)
            swap_words(done, d, (size_t)b->bi_wb * (size_t)b->bi_hl);
    }
    free(done);
    for (int i = 0; i < rs.nobs; i++) {
        const uint8_t *p = f + o_obj + i * 24;
        OBJECT *o = &rs.obj[i];
        o->ob_next = (short)w16(p, be);
        o->ob_head = (short)w16(p + 2, be);
        o->ob_tail = (short)w16(p + 4, be);
        o->ob_type = (unsigned short)w16(p + 6, be);
        o->ob_flags = (unsigned short)w16(p + 8, be);
        o->ob_state = (unsigned short)w16(p + 10, be);
        unsigned long spec = w32(p + 12, be);
        o->ob_x = (short)w16(p + 16, be);
        o->ob_y = (short)w16(p + 18, be);
        o->ob_width = (short)w16(p + 20, be);
        o->ob_height = (short)w16(p + 22, be);
        switch (o->ob_type & 0xFF) {
        case G_TEXT: case G_BOXTEXT: case G_FTEXT: case G_FBOXTEXT:
            o->ob_spec.tedinfo = spec >= o_ted && spec < o_ted + rs.nted * 28u ? &rs.ted[(spec - o_ted) / 28] : NULL;
            break;
        case G_ICON: case G_CICON:
            o->ob_spec.iconblk = spec >= o_ib && spec < o_ib + rs.nib * 34u ? &rs.ib[(spec - o_ib) / 34] : NULL;
            if ((o->ob_type & 0xFF) == G_CICON)
                o->ob_type = (unsigned short)((o->ob_type & 0xFF00) | G_ICON);  /* its mono icon (G5c) */
            break;
        case G_IMAGE:
            o->ob_spec.bitblk = spec >= o_bb && spec < o_bb + rs.nbb * 14u ? &rs.bb[(spec - o_bb) / 14] : NULL;
            break;
        case G_STRING: case G_TITLE: case G_BUTTON:
            o->ob_spec.free_string = utf8_of(at(spec), 0);
            break;
        default:                                    /* G_BOX, G_IBOX, G_BOXCHAR: the word itself */
            o->ob_spec.index = (long)spec;
            break;
        }
        aes_rsrc_obfix(rs.obj, (short)i);
    }
    for (int i = 0; i < rs.ntree; i++) {
        unsigned long off = w32(f + o_tr + 4 * i, be);
        rs.trees[i] = off >= o_obj && off < o_obj + rs.nobs * 24u ? &rs.obj[(off - o_obj) / 24] : NULL;
    }
    for (int i = 0; i < rs.nstring; i++)
        rs.frstr[i] = utf8_of(at(w32(f + o_frstr + 4 * i, be)), 0);
    for (int i = 0; i < rs.nimages; i++) {
        unsigned long off = w32(f + o_frimg + 4 * i, be);
        rs.frimg[i] = off >= o_bb && off < o_bb + rs.nbb * 14u ? &rs.bb[(off - o_bb) / 14] : NULL;
    }
    aes_set_ptree(rs.trees);
    return 1;
}

/* path in the person's language first (G7c, D75): its folder's <LL>\ --
 * APP\EL\APP.RSC for LANG's el, /APP/EL/APP.RSC for a Linux path -- then
 * path itself */
static FILE *open_lang(const char *path)
{
    const char *v = getenv("LANGUAGE");
    if (!v || !*v)
        v = getenv("LC_ALL");
    if (!v || !*v)
        v = getenv("LANG");
    if (v && v[0] >= 'a' && v[0] <= 'z' && v[1] >= 'a' && v[1] <= 'z' && (!v[2] || v[2] == '_' || v[2] == '.')) {
        const char *b = NULL;               /* the folder's end: the last \, / or the drive's : */
        for (const char *c = path; *c; c++)
            if (*c == '\\' || *c == '/' || *c == ':')
                b = c;
        size_t dl = b ? (size_t)(b - path + 1) : 0;
        char sep = strchr(path, '/') && !strchr(path, '\\') ? '/' : '\\';   /* the path's own */
        char p[256];
        snprintf(p, sizeof(p), "%.*s%c%c%c%s", (int)dl, path, v[0] - 32, v[1] - 32, sep, path + dl);
        FILE *fp = fopen(p, "rb");
        if (fp)
            return fp;
    }
    return fopen(path, "rb");
}

short aes_rsrc_load(const char *name)
{
    FILE *fp = open_lang(name);
    if (!fp) {                              /* the program's own directory */
        char p[256];
        aes_own_dir(p, sizeof(p));
        strncat(p, name, sizeof(p) - strlen(p) - 1);
        fp = open_lang(p);
    }
    if (!fp)
        return 0;
    static uint8_t buf[65536];
    size_t n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    return (short)make(buf, n);
}

short aes_rsrc_rcfix(const void *rc)
{
    const uint8_t *f = rc;
    size_t n = header_ok(f, 65535, 1) ? w16(f + 34, 1) : header_ok(f, 65535, 0) ? w16(f + 34, 0) : 0;
    return n ? (short)make(f, n) : 0;
}

short aes_rsrc_gaddr(short type, short i, void **addr)
{
    *addr = NULL;
    switch (type) {
    case R_TREE: if (i >= 0 && i < rs.ntree) *addr = rs.trees[i]; break;
    case R_OBJECT: if (i >= 0 && i < rs.nobs) *addr = &rs.obj[i]; break;
    case R_TEDINFO: if (i >= 0 && i < rs.nted) *addr = &rs.ted[i]; break;
    case R_ICONBLK: if (i >= 0 && i < rs.nib) *addr = &rs.ib[i]; break;
    case R_BITBLK: if (i >= 0 && i < rs.nbb) *addr = &rs.bb[i]; break;
    case R_STRING: if (i >= 0 && i < rs.nstring) *addr = rs.frstr[i]; break;
    case R_IMAGEDATA: if (i >= 0 && i < rs.nimages && rs.frimg[i]) *addr = rs.frimg[i]->bi_pdata; break;
    case R_OBSPEC: if (i >= 0 && i < rs.nobs) *addr = &rs.obj[i].ob_spec; break;
    case R_TEPTEXT: if (i >= 0 && i < rs.nted) *addr = &rs.ted[i].te_ptext; break;
    case R_TEPTMPLT: if (i >= 0 && i < rs.nted) *addr = &rs.ted[i].te_ptmplt; break;
    case R_TEPVALID: if (i >= 0 && i < rs.nted) *addr = &rs.ted[i].te_pvalid; break;
    case R_IBPMASK: if (i >= 0 && i < rs.nib) *addr = &rs.ib[i].ib_pmask; break;
    case R_IBPDATA: if (i >= 0 && i < rs.nib) *addr = &rs.ib[i].ib_pdata; break;
    case R_IBPTEXT: if (i >= 0 && i < rs.nib) *addr = &rs.ib[i].ib_ptext; break;
    case R_BIPDATA: if (i >= 0 && i < rs.nbb) *addr = &rs.bb[i].bi_pdata; break;
    case R_FRSTR: if (i >= 0 && i < rs.nstring) *addr = &rs.frstr[i]; break;
    case R_FRIMG: if (i >= 0 && i < rs.nimages) *addr = &rs.frimg[i]; break;
    }
    return *addr != NULL;
}

short aes_rsrc_saddr(short type, short i, void *addr)
{
    switch (type) {
    case R_TREE: if (i >= 0 && i < rs.ntree) { rs.trees[i] = addr; return 1; } break;
    case R_STRING:
    case R_FRSTR: if (i >= 0 && i < rs.nstring) { rs.frstr[i] = addr; return 1; } break;
    case R_FRIMG: if (i >= 0 && i < rs.nimages) { rs.frimg[i] = addr; return 1; } break;
    case R_OBSPEC: if (i >= 0 && i < rs.nobs) { rs.obj[i].ob_spec.indirect = addr; return 1; } break;
    }
    return 0;
}
