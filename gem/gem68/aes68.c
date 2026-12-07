/* GemX -- GEM68's TRAP #2: an Atari program's AES and VDI on GemX's GEM
 * (G11, design.md D77, D78).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM86's way (D78) for the 68000's programs: the process is a native GEM
 * program, each call AES.SLB's or VDI.SLB's, translated at the boundary --
 * here from big-endian words and 32-bit pointers into the ST's memory.
 *   - arrays of words (int_in, a message, a mouse form, VDI's arrays) are
 *     copied and their bytes turned;
 *   - a string goes over in UTF-8 and comes back in the Atari's set;
 *   - a tree is shadowed: a native copy made for the call -- its strings in
 *     UTF-8, its images' words turned into buffers of the shadow's own --
 *     and what the AES changed written back after;
 *   - a resource file is the ST's, loaded into the program's memory as TOS
 *     loads it (its offsets made addresses, its places from characters to
 *     pixels), so the program finds its trees where it looks;
 *   - a G_USERDEF's routine is the program's, called in the 68000 with its
 *     PARMBLK's address on the stack, as TOS's AES calls it.
 * The VDI's memory forms of the program's are turned into native words for
 * the call and back; one the screen was copied into is kept natively, as
 * GEM86 keeps it.  Line-A is not here (its init answers with a block of
 * zeros; its drawing draws nothing).
 */
#include <aes.h>
#include <dirent.h>
#include <gemsys.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <vdi.h>
#include "gem68.h"
#include "m68k.h"

/* the program's wind_update locks.  A child it runs (Pexec 4, 6: HiSoft BASIC's Run, a compiler's) is TOS's: its
 * text on the screen, its keys from the BIOS -- here a Console window, which gets no key or click while the
 * parent holds the screen or the mouse; so they are let go for the child's run and taken again after (2026-12-01) */
static int locks_update, locks_mctrl;

void g68_locks_release(void)
{
    for (int k = 0; k < locks_mctrl; k++)
        wind_update(END_MCTRL);
    for (int k = 0; k < locks_update; k++)
        wind_update(END_UPDATE);
}

/* a child's windows (made while G.child): closed and deleted at its end, if it left them -- its parent's stay */
static short child_win[16];
static int nchild_win;

void g68_child_windows(void)
{
    for (int k = 0; k < nchild_win; k++) {
        wind_close(child_win[k]);
        wind_delete(child_win[k]);
    }
    nchild_win = 0;
}

/* ---- the screen's memory: Physbase's SCREEN, one plane, the display's size (linea68.c's VWRAP) ----------------
 * A program that draws its windows' insides itself, into the screen's memory -- ALICE's editor, inside the
 * rectangles wind_get gives it, at Line-A's VWRAP bytes a line -- shown as TOS's high resolution shows it: what
 * it wrote since the last look, copied to GEM's screen inside its own windows' visible rectangles (a bit 1
 * black, 0 white), their tiles marked for the copier.  Before, those bytes went nowhere: ALICE's editor stayed
 * the desktop's green (2026-12-07) */
static short own_win[64];
static int nown_win;
static int fb_x0 = 0x7FFFFFFF, fb_x1 = -1, fb_y0 = 0x7FFFFFFF, fb_y1 = -1;     /* (x in bytes) */
static uint64_t fb_last;

void g68_screen_wrote(uint32_t off, int n)
{
    int y = (int)(off / G.fb_wrap), x = (int)(off % G.fb_wrap), x1 = x + n - 1;
    if (x1 >= (int)G.fb_wrap)
        x = 0, x1 = (int)G.fb_wrap - 1;     /* (a long across a line's end) */
    if (y < fb_y0) fb_y0 = y;
    if (y > fb_y1) fb_y1 = y;
    if (x < fb_x0) fb_x0 = x;
    if (x1 > fb_x1) fb_x1 = x1;
}

void g68_screen_flush(void)
{
    if (fb_y1 < 0)
        return;
    int x0 = fb_x0 * 8, x1 = fb_x1 * 8 + 7, y0 = fb_y0, y1 = fb_y1;
    fb_x0 = fb_y0 = 0x7FFFFFFF, fb_x1 = fb_y1 = -1;
    fb_last = g68_now_us();
    void *fbp;
    unsigned w, h, bits;
    size_t pitch;
    if (!nown_win || gemsys_screen(&fbp, &w, &h, &bits, &pitch) || (bits != 32 && bits != 16))
        return;
    struct gem_dirty *d = gemsys_dirty();
    if (x1 >= (int)w) x1 = (int)w - 1;
    if (y1 >= (int)h) y1 = (int)h - 1;
    for (int k = 0; k < nown_win; k++) {                /* its windows' visible rectangles */
        short rx, ry, rw, rh;
        for (wind_get(own_win[k], WF_FIRSTXYWH, &rx, &ry, &rw, &rh); rw > 0 && rh > 0;
             wind_get(own_win[k], WF_NEXTXYWH, &rx, &ry, &rw, &rh)) {
            int ax = rx > x0 ? rx : x0, ay = ry > y0 ? ry : y0;
            int bx = rx + rw - 1 < x1 ? rx + rw - 1 : x1, by = ry + rh - 1 < y1 ? ry + rh - 1 : y1;
            if (ax < 0) ax = 0;
            if (ay < 0) ay = 0;
            if (ax > bx || ay > by)
                continue;
            for (int y = ay; y <= by; y++) {
                const uint8_t *src = G.mem + SCREEN + (size_t)y * G.fb_wrap;
                uint8_t *row = (uint8_t *)fbp + (size_t)y * pitch;
                for (int x = ax; x <= bx; x++) {
                    int on = src[x >> 3] >> (7 - (x & 7)) & 1;
                    if (bits == 32)
                        ((uint32_t *)row)[x] = on ? 0xFF000000u : 0xFFFFFFFFu;
                    else
                        ((uint16_t *)row)[x] = on ? 0x0000 : 0xFFFF;
                }
            }
            for (int r = d ? ay / d->tile_h : 0; d && r <= by / d->tile_h && r < d->rows; r++)
                for (int c = ax / d->tile_w; c <= bx / d->tile_w && c < d->cols; c++)
                    __atomic_store_n(&d->tile[r * d->cols + c], 1, __ATOMIC_RELEASE);
        }
    }
}

/* the run loop's: written meanwhile, shown every 20 ms (a trap's call shows it at once, gem68.c) */
void g68_screen_tick(void)
{
    if (fb_y1 >= 0 && g68_now_us() - fb_last >= 20000)
        g68_screen_flush();
}

void g68_locks_retake(void)
{
    for (int k = 0; k < locks_update; k++)
        wind_update(BEG_UPDATE);
    for (int k = 0; k < locks_mctrl; k++)
        wind_update(BEG_MCTRL);
}

#define MAX_OBJS    2048
#define MAX_TREES   64
#define TXT         256
#define PARMBLK_AT  (OSAREA + 0x1C00)       /* a G_USERDEF's PARMBLK, in the ST's memory */

/* FreeGEM's and MagiC's shortcut marks ("_X", "[X") are not drawn here */
static void unmark(char *s)
{
    char *d = s;
    for (; *s; s++) {
        if (*s == '_' && s[1] && s[1] != ' ' && s[1] != ']')
            s++;
        *d++ = *s;
    }
    *d = 0;
}

/* words of the program's turned into a native buffer: n of them at addr */
static short *words_in(uint32_t addr, size_t n)
{
    if (!addr || !n)
        return NULL;
    short *w = malloc(n * 2);
    if (w)
        for (size_t i = 0; i < n; i++)
            w[i] = (short)rw(addr + 2 * i);
    return w;
}

static void words_out(const short *w, uint32_t addr, size_t n)
{
    for (size_t i = 0; w && addr && i < n; i++)
        ww(addr + 2 * i, (uint16_t)w[i]);
}

static short cell_w = 8, cell_h = 16, scr_w = 640, scr_h = 480;

static void screen_facts(void)
{
    short wc, hc, wb, hb, x, y, w, h;
    graf_handle(&wc, &hc, &wb, &hb);
    if (wc > 0)
        cell_w = wc, cell_h = hc;
    if (wind_get(0, WF_CURRXYWH, &x, &y, &w, &h) && w > 0)
        scr_w = (short)(x + w), scr_h = (short)(y + h);
}

/* ---- trees ------------------------------------------------------------------------- */

struct spec {
    TEDINFO ted;
    ICONBLK ib;
    BITBLK bb;
    USERBLK ub;
    char text[TXT], tmplt[TXT], valid[TXT];
    short *img[2];                          /* an icon's mask and data, a BITBLK's data: turned */
    uint32_t spec, code, parm;
    unsigned short added_state, added_flags;    /* GEM68's own, never written back (cell_shortcuts) */
};

struct shadow {
    uint32_t at;
    int n, cap;
    OBJECT *o;
    struct spec *s;
};

static struct shadow trees[MAX_TREES];
static struct shadow *menu_tree;

static short userdef(PARMBLK *pb);

static void free_images(struct shadow *t)
{
    for (int i = 0; t->s && i < t->cap; i++) {
        free(t->s[i].img[0]);
        free(t->s[i].img[1]);
        t->s[i].img[0] = t->s[i].img[1] = NULL;
    }
}

static struct shadow *shadow_of(uint32_t at)
{
    struct shadow *free_one = NULL;
    for (int i = 0; i < MAX_TREES; i++) {
        if (trees[i].o && trees[i].at == at)
            return &trees[i];
        if (!trees[i].o && !free_one)
            free_one = &trees[i];
    }
    if (!free_one) {
        free_one = &trees[menu_tree == &trees[0] ? 1 : 0];
        free_images(free_one);
        free(free_one->o);
        free(free_one->s);
        memset(free_one, 0, sizeof(*free_one));
    }
    free_one->at = at;
    return free_one;
}

/* An exit button's shortcut as Papyrus marks it: a child of its own, a USERDEF one system-font cell wide and a line
 * or two high, under the letter where the Atari's 8-pixel font puts it, the program drawing the line.  The theme's
 * font is not 8 pixels a letter, and the line came out beside the letter ("_Cancel").  Here the button gets MagiC's
 * shortcut instead -- WHITEBAK and the letter's index, the AES underlining it in its own font -- and the child is
 * hidden; neither is written back to the program's tree (unshadow) */
static void cell_shortcuts(struct shadow *t)
{
    for (int i = 0; i < t->n; i++) {
        t->s[i].added_state = t->s[i].added_flags = 0;
    }
    for (int i = 0; i < t->n; i++) {
        OBJECT *b = &t->o[i];
        int k = b->ob_head;
        if ((b->ob_type & 0xFF) != G_BUTTON || !(b->ob_flags & OF_EXIT) || (b->ob_state & 0xFF40) ||
            !b->ob_spec.free_string || k < 0 || k != b->ob_tail)
            continue;
        OBJECT *u = &t->o[k];
        if ((u->ob_type & 0xFF) != G_USERDEF || u->ob_width != 8 || u->ob_height < 1 || u->ob_height > 2 ||
            (u->ob_flags & OF_HIDETREE) || u->ob_y < b->ob_height / 2)
            continue;
        int len = 0;                            /* characters, UTF-8 */
        for (const char *p = b->ob_spec.free_string; *p; p++)
            len += ((unsigned char)*p & 0xC0) != 0x80;
        int start = (b->ob_width - 8 * len) / 2, idx = u->ob_x - start;
        if (idx < 0 || idx % 8 || idx / 8 >= len || idx / 8 > 0x3F)
            continue;
        int byte = 0;                           /* the AES's index: the letter's byte in the UTF-8 string */
        for (const char *p = b->ob_spec.free_string; *p && idx >= 0; p++)
            if (((unsigned char)*p & 0xC0) != 0x80 && (idx -= 8) < 0)
                byte = (int)(p - b->ob_spec.free_string);
        t->s[i].added_state = (unsigned short)(OS_WHITEBAK | byte << 8);
        t->s[k].added_flags = OF_HIDETREE;
        b->ob_state |= t->s[i].added_state;
        u->ob_flags |= OF_HIDETREE;
    }
}

static OBJECT *shadow(uint32_t at)
{
    at = A(at);
    if (!at)
        return NULL;
    int n = 0;
    while (n < MAX_OBJS && !(rw(at + 24u * n + 8) & 0x20))
        n++;
    n++;
    struct shadow *t = shadow_of(at);
    if (t->cap < n) {
        free_images(t);
        OBJECT *o = realloc(t->o, (size_t)n * sizeof(OBJECT));
        struct spec *s = realloc(t->s, (size_t)n * sizeof(struct spec));
        if (!o || !s) {
            free(o ? o : t->o);
            free(s ? s : t->s);
            memset(t, 0, sizeof(*t));
            return NULL;
        }
        memset(s + t->cap, 0, (size_t)(n - t->cap) * sizeof(struct spec));
        t->o = o, t->s = s, t->cap = n;
    }
    t->n = n;
    for (int i = 0; i < n; i++) {
        uint32_t a = at + 24u * i;
        OBJECT *o = &t->o[i];
        struct spec *s = &t->s[i];
        o->ob_next = (short)rw(a), o->ob_head = (short)rw(a + 2), o->ob_tail = (short)rw(a + 4);
        o->ob_type = rw(a + 6), o->ob_flags = rw(a + 8), o->ob_state = rw(a + 10);
        o->ob_x = (short)rw(a + 16), o->ob_y = (short)rw(a + 18);
        o->ob_width = (short)rw(a + 20), o->ob_height = (short)rw(a + 22);
        uint32_t spec = rl(a + 12);
        if (o->ob_flags & 0x100)
            spec = spec ? rl(spec) : 0;
        o->ob_flags &= (unsigned short)~0x100;
        s->spec = spec;
        o->ob_spec.index = 0;
        switch (o->ob_type & 0xFF) {
        case G_TEXT: case G_BOXTEXT: case G_FTEXT: case G_FBOXTEXT:
            if (!spec)
                break;
            to_utf8(rl(spec), s->text, TXT);
            to_utf8(rl(spec + 4), s->tmplt, TXT);
            to_utf8(rl(spec + 8), s->valid, TXT);
            s->ted = (TEDINFO){ s->text, s->tmplt, s->valid, (short)rw(spec + 12), (short)rw(spec + 14),
                                (short)rw(spec + 16), (short)rw(spec + 18), (short)rw(spec + 20),
                                (short)rw(spec + 22), (short)rw(spec + 24), (short)rw(spec + 26) };
            o->ob_spec.tedinfo = &s->ted;
            break;
        case G_IMAGE: {
            if (!spec)
                break;
            short wb = (short)rw(spec + 4), hl = (short)rw(spec + 6);
            free(s->img[0]);
            s->img[0] = words_in(rl(spec), (size_t)(wb > 0 ? wb : 0) / 2 * (size_t)(hl > 0 ? hl : 0));
            s->bb = (BITBLK){ s->img[0], wb, hl, (short)rw(spec + 8), (short)rw(spec + 10), (short)rw(spec + 12) };
            o->ob_spec.bitblk = &s->bb;
            break;
        }
        case G_ICON: case G_CICON: {
            if (!spec)
                break;
            short wi = (short)rw(spec + 22), hi = (short)rw(spec + 24);
            size_t words = (size_t)((wi + 15) / 16) * (size_t)(hi > 0 ? hi : 0);
            free(s->img[0]);
            free(s->img[1]);
            s->img[0] = words_in(rl(spec), words);
            s->img[1] = words_in(rl(spec + 4), words);
            to_utf8(rl(spec + 8), s->text, TXT);
            s->ib = (ICONBLK){ s->img[0], s->img[1], s->text, (short)rw(spec + 12), (short)rw(spec + 14),
                               (short)rw(spec + 16), (short)rw(spec + 18), (short)rw(spec + 20), wi, hi,
                               (short)rw(spec + 26), (short)rw(spec + 28), (short)rw(spec + 30), (short)rw(spec + 32) };
            o->ob_type = (unsigned short)((o->ob_type & 0xFF00) | G_ICON);
            o->ob_spec.iconblk = &s->ib;
            break;
        }
        case G_USERDEF:
            if (!spec)
                break;
            s->code = rl(spec), s->parm = rl(spec + 4);
            s->ub = (USERBLK){ userdef, (long)i };
            o->ob_spec.userblk = &s->ub;
            break;
        case G_STRING: case G_BUTTON: case G_TITLE:
            to_utf8(spec, s->text, TXT);
            unmark(s->text);
            o->ob_spec.free_string = s->text;
            break;
        default:
            o->ob_spec.index = (long)spec;
            break;
        }
    }
    /* links only inside the tree: a program's broken tree (a wrong address, Works's spelling dialog) drawn as it
     * comes or not at all, never walked past its end -- the AES would wander on forever */
    for (int i = 0; i < n; i++) {
        OBJECT *o = &t->o[i];
        if (o->ob_next < -1 || o->ob_next >= n)
            o->ob_next = -1;
        if (o->ob_head < -1 || o->ob_head >= n || o->ob_tail < -1 || o->ob_tail >= n)
            o->ob_head = o->ob_tail = -1;
    }
    cell_shortcuts(t);
    return t->o;
}

/* GEM68TRACE=5: a tree objc_draw draws, object by object */
static void trace_tree(uint32_t at)
{
    static int ttrace = -1;
    if (ttrace < 0)
        ttrace = getenv("GEM68TRACE") && atoi(getenv("GEM68TRACE")) >= 5;
    struct shadow *t = ttrace && at ? shadow_of(A(at)) : NULL;
    for (int i = 0; t && i < t->n; i++) {
        OBJECT *o = &t->o[i];
        fprintf(stderr, "GEM68:   tree %06X #%d type %04X flags %04X state %04X %d,%d %dx%d spec %08X \"%s\" "
                "(next %d head %d tail %d)\n", (unsigned)A(at), i, o->ob_type, o->ob_flags, o->ob_state, o->ob_x,
                o->ob_y, o->ob_width, o->ob_height, (unsigned)t->s[i].spec, t->s[i].text, o->ob_next, o->ob_head,
                o->ob_tail);
    }
}

static struct shadow *shadow_native(const OBJECT *o)
{
    for (int i = 0; i < MAX_TREES; i++)
        if (trees[i].o == o)
            return &trees[i];
    return NULL;
}

static void unshadow(const OBJECT *native)
{
    struct shadow *t = native ? shadow_native(native) : NULL;
    if (!t)
        return;
    for (int i = 0; i < t->n; i++) {
        uint32_t a = t->at + 24u * i;
        const OBJECT *o = &t->o[i];
        ww(a, (uint16_t)o->ob_next), ww(a + 2, (uint16_t)o->ob_head), ww(a + 4, (uint16_t)o->ob_tail);
        ww(a + 8, (uint16_t)((o->ob_flags & ~0x100u & ~(unsigned)t->s[i].added_flags) | (rw(a + 8) & 0x100u)));
        ww(a + 10, (uint16_t)(o->ob_state & ~(unsigned)t->s[i].added_state));
        ww(a + 16, (uint16_t)o->ob_x), ww(a + 18, (uint16_t)o->ob_y);
        ww(a + 20, (uint16_t)o->ob_width), ww(a + 22, (uint16_t)o->ob_height);
        unsigned type = rw(a + 6) & 0xFF;
        if ((type == G_FTEXT || type == G_FBOXTEXT) && t->s[i].spec) {
            uint32_t td = t->s[i].spec;
            uint16_t room = rw(td + 24);
            from_utf8(t->s[i].text, rl(td), room ? room : 1);
        }
    }
}

/* a G_USERDEF drawn: the program's routine, its PARMBLK's address on the stack */
static short userdef(PARMBLK *pb)
{
    struct shadow *t = shadow_native(pb->pb_tree);
    if (!t || pb->pb_obj < 0 || pb->pb_obj >= t->n || !t->s[pb->pb_obj].code)
        return 0;
    uint32_t b = PARMBLK_AT;
    wl(b, t->at);
    ww(b + 4, (uint16_t)pb->pb_obj);
    ww(b + 6, (uint16_t)pb->pb_prevstate), ww(b + 8, (uint16_t)pb->pb_currstate);
    ww(b + 10, (uint16_t)pb->pb_x), ww(b + 12, (uint16_t)pb->pb_y);
    ww(b + 14, (uint16_t)pb->pb_w), ww(b + 16, (uint16_t)pb->pb_h);
    ww(b + 18, (uint16_t)pb->pb_xc), ww(b + 20, (uint16_t)pb->pb_yc);
    ww(b + 22, (uint16_t)pb->pb_wc), ww(b + 24, (uint16_t)pb->pb_hc);
    wl(b + 26, t->s[pb->pb_obj].parm);
    return (short)g68_call(t->s[pb->pb_obj].code, b);
}

/* ---- resources: the ST's, in the program's memory ------------------------------------- */

enum { RT_OB = 1, RT_TEDINFO, RT_ICONBLK, RT_BITBLK, RT_FREESTR, RT_STRING, RT_IMAGEDATA, RT_FREEIMG,
       RT_TRINDEX, R_NOBS, R_NTREE, R_NTED, R_NICON, R_NBITBLK, R_NSTRING, R_IMAGES, RS_SIZE };

static uint32_t rsc;                        /* the loaded resource's address, 0 none */
static uint32_t global_at;

static uint16_t hdr(int k) { return rw(rsc + 2u * k); }
static uint32_t at_of(int rt, int i, int size) { return rsc + hdr(rt) + (uint32_t)(size * i); }

static uint32_t fix_long(uint32_t a)
{
    uint32_t v = rl(a);
    if (v == 0xFFFFFFFFu || (!v && 0))
        return 0;
    v += rsc;
    wl(a, v);
    return v;
}

static void fix_chpos(uint32_t a, int k)
{
    uint16_t v = rw(a);
    int off = (v >> 8) & 0xFF, pos = v & 0xFF;
    switch (k) {
    case 0: pos *= cell_w; break;
    case 1: pos *= cell_h; break;
    case 2: pos = pos == 80 ? scr_w : pos * cell_w; break;
    case 3: pos = pos == 25 ? scr_h : pos * cell_h; break;
    }
    pos += off > 128 ? off - 256 : off;
    ww(a, (uint16_t)pos);
}

static void obfix(uint32_t obj)
{
    for (int k = 0; k < 4; k++)
        fix_chpos(obj + 16 + 2u * k, k);
}

static void set_global_rsc(void)
{
    if (!global_at)
        return;
    wl(global_at + 10, rsc ? rsc + hdr(RT_TRINDEX) : 0);
    wl(global_at + 14, rsc);
    ww(global_at + 18, rsc ? hdr(RS_SIZE) : 0);
}

/* a file the program names, on C: or else beside the program: its Linux path in path; its Atari name, as the
 * program can use it again ("C:\GAMES\HI.RSC"), in aname when asked; 0 found, -1 not */
static int find_file(uint32_t name, char *path, size_t cap, char *aname, size_t acap)
{
    char u[TXT];
    to_utf8(name, u, sizeof(u));
    gem68_name(name, path, cap);                    /* (GemX: the name on C:, its Linux path) */
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        if (aname)
            snprintf(aname, acap, "%s", u);
        return 0;
    }
    const char *b = u;
    for (const char *p = u; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    snprintf(path, cap, "%s/%s", G.dir, b);         /* (GemX: beside the program, a Linux path) */
    f = fopen(path, "rb");
    if (f) {
        fclose(f);
        if (aname) {
            snprintf(aname, acap, "%s", G.prog);    /* "C:\GAMES\HI.PRG": its folder's, the file's name */
            char *e = strrchr(aname, '\\');
            if (e)
                snprintf(e + 1, acap - (size_t)(e + 1 - aname), "%s", b);
        }
        return 0;
    }
    return -1;
}

static short rsrc68_load(uint32_t name)
{
    char path[512];
    int missing = find_file(name, path, sizeof(path), NULL, 0);
    if (getenv("GEM68TRACE")) {             /* the name asked for, the file tried */
        char u[TXT];
        to_utf8(name, u, sizeof(u));
        fprintf(stderr, "GEM68: rsrc_load \"%s\": %s%s\n", u, path, missing ? " (not there)" : "");
    }
    if (missing)
        return 0;
    FILE *f = fopen(path, "rb");
    uint8_t h[36];
    if (!f || fread(h, 1, 36, f) != 36) {
        if (f)
            fclose(f);
        return 0;
    }
    uint32_t size = (uint32_t)(h[2 * RS_SIZE] << 8 | h[2 * RS_SIZE + 1]);
    if (rsc)
        g68_free(rsc);
    rsc = g68_alloc_mode(size + 16, 3);     /* Fast RAM first, else ST-RAM: TOS 4's AES; a program that took all
                                             * of ST-RAM (Timeworks Publisher) still gets its resource */
    if (!rsc || fseek(f, 0, SEEK_SET) || fread(G.mem + rsc, 1, size, f) != size) {
        fclose(f);
        rsc = 0;
        return 0;
    }
    fclose(f);
    for (int i = hdr(R_NTREE) - 1; i >= 0; i--)
        fix_long(at_of(RT_TRINDEX, i, 4));
    for (int i = hdr(R_NTED) - 1; i >= 0; i--) {
        uint32_t t = at_of(RT_TEDINFO, i, 28);
        fix_long(t), fix_long(t + 4), fix_long(t + 8);
    }
    for (int i = hdr(R_NICON) - 1; i >= 0; i--) {
        uint32_t ib = at_of(RT_ICONBLK, i, 34);
        fix_long(ib), fix_long(ib + 4), fix_long(ib + 8);
    }
    for (int i = hdr(R_NBITBLK) - 1; i >= 0; i--)
        fix_long(at_of(RT_BITBLK, i, 14));
    for (int i = hdr(R_NSTRING) - 1; i >= 0; i--)
        fix_long(at_of(RT_FREESTR, i, 4));
    for (int i = hdr(R_IMAGES) - 1; i >= 0; i--)
        fix_long(at_of(RT_FREEIMG, i, 4));
    for (int i = hdr(R_NOBS) - 1; i >= 0; i--) {
        uint32_t o = at_of(RT_OB, i, 24);
        obfix(o);
        unsigned type = rw(o + 6) & 0xFF;
        if (type != G_BOX && type != G_IBOX && type != G_BOXCHAR)
            fix_long(o + 12);
    }
    set_global_rsc();
    return 1;
}

static uint32_t get_addr(int type, int index)
{
    if (!rsc)
        return 0;
    switch (type) {
    case R_TREE: return rl(at_of(RT_TRINDEX, index, 4));
    case R_OBJECT: return at_of(RT_OB, index, 24);
    case R_TEDINFO: case R_TEPTEXT: return at_of(RT_TEDINFO, index, 28);
    case R_ICONBLK: case R_IBPMASK: return at_of(RT_ICONBLK, index, 34);
    case R_BITBLK: case R_BIPDATA: return at_of(RT_BITBLK, index, 14);
    case R_OBSPEC: return at_of(RT_OB, index, 24) + 12;
    case R_TEPTMPLT: return at_of(RT_TEDINFO, index, 28) + 4;
    case R_TEPVALID: return at_of(RT_TEDINFO, index, 28) + 8;
    case R_IBPDATA: return at_of(RT_ICONBLK, index, 34) + 4;
    case R_IBPTEXT: return at_of(RT_ICONBLK, index, 34) + 8;
    case R_STRING: return rl(at_of(RT_FREESTR, index, 4));
    case R_IMAGEDATA: return rl(at_of(RT_FREEIMG, index, 4));
    case R_FRSTR: return at_of(RT_FREESTR, index, 4);
    case R_FRIMG: return at_of(RT_FREEIMG, index, 4);
    default: return 0;
    }
}

/* ---- the AES -------------------------------------------------------------------------- */

static void put_ptr(short *in, const void *p)
{
    uint64_t a = (uint64_t)(uintptr_t)p;
    for (int k = 0; k < 4; k++)
        in[k] = (short)(a >> (16 * k));
}

/* a key as the program's set has it (UTF-8's bytes come a key each, D75) */
static short key_set(short key)
{
    uint8_t b = (uint8_t)key;
    if (b < 0xC0 || (key & 0xFF00))
        return key;
    char u[5] = { (char)b };
    int need = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1, n = 1;
    while (n <= need) {
        short m[8], mx, my, mb, ks, k, cl;
        short ev = evnt_multi(MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 0, &mx, &my, &mb, &ks,
                              &k, &cl);
        if (!(ev & MU_KEYBD))
            return 0;
        u[n++] = (char)k;
    }
    u[n] = 0;
    uint32_t tmp = OSAREA + 0x1F00;
    from_utf8(u, tmp, 2);
    return rb(tmp);
}

/* The console's keys from the AES (bios.c con_in): a program -- or a child it runs, a compiler's "Continue (Y/N)?"
 * -- that reads the BIOS's keyboard with no terminal, its text drawn on the screen as on TOS; the keys go to
 * GEM68's own window as any GEM program's.  wait: 1 the next key, waited for; 0 one if there is one.  A TOS key
 * (scan code in bits 16-23, the character in 0-7), or -1.  Only MU_KEYBD: the parent's messages stay queued. */
long g68_aes_key(int wait)
{
    short m[8], mx, my, mb, ks, k = 0, cl;
    short ev = evnt_multi(wait ? MU_KEYBD : MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 0, &mx, &my,
                          &mb, &ks, &k, &cl);
    if (!(ev & MU_KEYBD))
        return -1;
    k = key_set(k);
    return (long)((uint16_t)k >> 8) << 16 | (uint8_t)k;
}

/* Geneva's x_sprintf and x_sscanf for an Atari program: its arguments (args: their address on its stack)
 * as Geneva took them -- %d %u %x %c a word, %ld %lu %lx a long, %s a string's address */
static short geneva_format(int print, uint32_t buf, uint32_t fmt, uint32_t args)
{
    char f[512], out[1024], in[1024];
    size_t k = 0;
    to_utf8(fmt, f, sizeof(f));
    if (!print)
        to_utf8(buf, in, sizeof(in));
    const char *s = in;
    for (const char *p = f; *p && k + 64 < sizeof(out); p++) {
        if (*p != '%') {
            if (print)
                out[k++] = *p;
            else if (*s == *p)
                s++;
            continue;
        }
        int lng = 0;
        if (*++p == 'l')
            lng = 1, p++;
        if (*p == '%') {
            if (print)
                out[k++] = '%';
            continue;
        }
        if (print) {
            long v = lng ? (int32_t)rl(args) : (int16_t)rw(args);
            char t[512];
            if (*p == 's') {
                to_utf8(rl(args), t, sizeof(t));
                args += 4;
            } else {
                snprintf(t, sizeof(t), *p == 'x' ? "%lx" : *p == 'u' ? "%lu" : *p == 'c' ? "%c" : "%ld",
                         *p == 'u' || *p == 'x' ? (lng ? (unsigned long)(uint32_t)v : (unsigned long)(uint16_t)v) : v);
                args += lng || *p == 's' ? 4 : 2;
            }
            k += (size_t)snprintf(out + k, sizeof(out) - k, "%s", t);
        } else {
            uint32_t to = rl(args);
            args += 4;
            while (*s == ' ')
                s++;
            if (*p == 's') {
                size_t n = strcspn(s, " ");
                char w[512];
                snprintf(w, sizeof(w), "%.*s", (int)n, s);
                from_utf8(w, to, 256);
                s += n;
            } else {
                char *e;
                long v = strtol(s, &e, *p == 'x' ? 16 : 10);
                if (e == s)
                    break;
                s = e;
                if (lng)
                    wl(to, (uint32_t)v);
                else
                    ww(to, (uint16_t)v);
            }
        }
    }
    if (print) {
        out[k] = 0;
        from_utf8(out, buf, sizeof(out));
    }
    return 1;
}

static void gdos_assign(void);

/* WF_NEWDESK's tree, a 68k program's (2026-11-22): the desktop the program's while it runs, as on TOS -- GEM.PRG
 * told so (the Desktop's "1": no tree of the AES's), and its WM_REDRAW for the desktop (handle 0) answered here, the
 * tree drawn in the desktop's visible rectangles, never given the program, which TOS never sends it (Timeworks
 * Publisher's tool box and story list: wiped when its full-screen window closed) */
static uint32_t desk68;
static short desk68_root;

static void desk68_draw(const short *m)
{
    OBJECT *t = shadow(desk68);
    if (!t)
        return;
    short x, y, w, h;
    wind_get(0, WF_FIRSTXYWH, &x, &y, &w, &h);
    for (int k = 0; k < 256 && w > 0 && h > 0; k++) {
        short x0 = x > m[4] ? x : m[4], y0 = y > m[5] ? y : m[5];
        short x1 = x + w < m[4] + m[6] ? x + w : m[4] + m[6], y1 = y + h < m[5] + m[7] ? y + h : m[5] + m[7];
        if (x1 > x0 && y1 > y0)
            objc_draw(t, desk68_root, MAX_DEPTH, x0, y0, (short)(x1 - x0), (short)(y1 - y0));
        wind_get(0, WF_NEXTXYWH, &x, &y, &w, &h);
    }
    unshadow(t);
}

void aes68(uint32_t pb)
{
    uint32_t a_c = rl(pb), a_g = rl(pb + 4), a_in = rl(pb + 8), a_out = rl(pb + 12), a_ai = rl(pb + 16),
             a_ao = rl(pb + 20);
    if (!a_c)
        return;
    global_at = A(a_g);
    gdos_assign();                          /* (before the AES draws: its fonts loaded with the GDOS's) */
    static short tos_form;
    if (!tos_form)
        tos_form = ot_form_redraws(1);      /* FMD_FINISH tells the windows under it, as TOS's form_dial */
    short op = (short)rw(a_c);
    short in[40] = { 0 }, io[40] = { 0 };
    uint32_t ai68[8] = { 0 };
    void *ai[8] = { NULL }, *ao[4] = { NULL };
    for (int k = 0; k < 16 && a_in; k++)
        in[k] = (short)rw(a_in + 2u * k);
    for (int k = 0; k < 4 && a_ai; k++) {
        ai68[k] = rl(a_ai + 4u * k);
        ai[k] = P(ai68[k]);
    }
    if (menu_tree)
        shadow(menu_tree->at);
    char s1[1024] = "", s2[1024] = "", s3[TXT] = "";
    short msg[8] = { 0 }, form[37];
    OBJECT *tree = NULL;
    int done = 0, aes_out = 1;
    uint32_t ret = 0;
    if (op == 101)                          /* wind_open: a window of its own (bios.c console_window) */
        G.windowed = 1;
    switch (op) {
    case 30: case 31: case 32: case 33:
    case 40: case 41: case 42: case 43: case 44: case 45: case 46: case 47:
    case 50: case 54: case 55: case 56: case 75: case 76:
        tree = shadow(ai68[0]);
        ai[0] = tree;
        if (op == 42)
            trace_tree(ai68[0]);
        if (op == 30)
            menu_tree = in[0] && tree ? shadow_native(tree) : NULL;
        break;
    case 34:
        tree = shadow(ai68[0]);
        ai[0] = tree;
        to_utf8(ai68[1], s1, sizeof(s1));
        ai[1] = s1;
        break;
    case 35: case 52: case 13: case 81: case 121:
        to_utf8(ai68[0], s1, sizeof(s1));
        if (op == 52)
            unmark(s1);
        ai[0] = s1;
        break;
    case 11: case 12: {                     /* appl_read, appl_write: words, turned */
        int n = in[1] < 0 ? 0 : in[1] > 1024 ? 1024 : in[1];
        static short buf[512];
        if (op == 12)
            for (int k = 0; k < n / 2; k++)
                buf[k] = (short)rw(ai68[0] + 2u * k);
        ai[0] = buf;
        break;
    }
    case 23: case 25:                       /* evnt_mesag, evnt_multi: the message in words */
        ai[0] = msg;
        break;
    case 78:                                /* graf_mouse: a form of the program's */
        if (in[0] == 255 && ai68[0]) {
            for (int k = 0; k < 37; k++)
                form[k] = (short)rw(ai68[0] + 2u * k);
            ai[0] = form;
        }
        break;
    case 80:
        ai[0] = s1;
        break;
    case 90: case 91: {                     /* fsel_(ex)input: C:'s path as its Linux path, given back as C:'s (D31) */
        char t[512];
        ot_fsel_drive(gem68_croot(), 'C');      /* (shown as C:, kept to it) */
        to_utf8(ai68[0], t, sizeof(t));
        gem68_path(t[0] ? t : "*.*", s1, sizeof(s1));
        to_utf8(ai68[1], s2, sizeof(s2));
        ai[0] = s1, ai[1] = s2;
        if (op == 91) {
            to_utf8(ai68[2], s3, sizeof(s3));
            ai[2] = s3;
        }
        break;
    }
    case 105:
        if (in[1] == WF_NAME || in[1] == WF_INFO) {
            to_utf8((uint32_t)(uint16_t)in[2] << 16 | (uint16_t)in[3], s1, 128);
            put_ptr(in + 2, s1);
        } else if (in[1] == WF_NEWDESK && in[0] == 0) {
            desk68 = (uint32_t)(uint16_t)in[2] << 16 | (uint16_t)in[3];
            desk68_root = in[4];
            in[2] = (short)(desk68 != 0), in[3] = in[4] = in[5] = 0;    /* GEM.PRG: the desktop this program's, or not */
        } else if (in[1] == WF_NEWDESK) {
            io[0] = 1;
            done = 1;
        }
        break;
    case 110:
        to_utf8(ai68[0], s1, sizeof(s1));
        io[0] = rsrc68_load(ai68[0]);
        done = 1;
        break;
    case 111:
        if (rsc)
            g68_free(rsc);
        io[0] = rsc != 0;
        rsc = 0;
        set_global_rsc();
        done = 1;
        break;
    case 112:
        ret = get_addr(in[0], in[1]);
        io[0] = ret != 0;
        done = 1;
        break;
    case 113: {
        uint32_t a = get_addr(in[0], in[1]);
        if (a && in[0] != R_TREE && in[0] != R_STRING && in[0] != R_IMAGEDATA)
            wl(a, ai68[0]);
        io[0] = a != 0;
        done = 1;
        break;
    }
    case 114:
        if (ai68[0])
            obfix(A(ai68[0]) + 24u * (uint16_t)in[0]);
        io[0] = 1;
        done = 1;
        break;
    case 124: {                             /* shel_find */
        char path[512], aname[512];
        io[0] = !find_file(ai68[0], path, sizeof(path), aname, sizeof(aname));
        if (io[0])
            from_utf8(aname, ai68[0], 128);         /* (the Atari's name, C:...) */
        done = 1;
        break;
    }
    case 125: {                             /* shel_envrn(where, name) */
        char name[64];
        to_utf8(ai68[1], name, sizeof(name));
        size_t nl = strlen(name);
        uint32_t e = rl(G.basepage + 0x2C), found = 0;
        for (int g = 0; nl && g < 512 && rb(e); g++) {
            uint32_t l = 0;
            while (rb(e + l))
                l++;
            int same = 1;
            for (size_t k = 0; k < nl; k++)
                same &= (rb(e + k) | 0x20) == ((uint8_t)name[k] | 0x20);
            if (same) {
                found = e + (uint32_t)nl;
                break;
            }
            e += l + 1;
        }
        if (ai68[0])
            wl(ai68[0], found);
        io[0] = 1;
        done = 1;
        break;
    }
    case 120:                               /* shel_read */
        if (ai68[0])
            from_utf8(G.prog, ai68[0], 128);
        if (ai68[1])
            memcpy(G.mem + A(ai68[1]), G.mem + G.basepage + 0x80, 128);
        io[0] = 1;
        done = 1;
        break;
    case 10:                                /* appl_init: GEM68's one connection to GEM.PRG, made at the first and
                                             * kept until GEM68 ends -- the program's next appl_init (after its
                                             * appl_exit) and a child's (Pexec 4, 6) get the same ap_id */
        if (G.connected) {
            G.gem = 1;
            io[0] = (short)gl_apid;
            if (a_g) {
                ww(a_g, (uint16_t)gl_apversion);
                ww(a_g + 2, 1);
                ww(a_g + 4, (uint16_t)gl_apid);
                ww(a_g + 20, 4);
                screen_facts();
                set_global_rsc();
            }
            done = 1;
        }
        break;
    case 19:                                /* appl_exit: what it drew on the desktop redrawn; the connection kept.
                                             * TOS's single program keeps its windows over an appl_exit -- HiSoft
                                             * BASIC's before it runs what it compiled, appl_init again after; here
                                             * the connection's end took its window with it (2026-12-01) */
        form_dial(FMD_FINISH, 0, 0, 0, 0, 0, 0, scr_w, scr_h);
        io[0] = 1;
        G.gem = 0;
        done = 1;
        break;
    case 0x7183: case 0x7184:               /* Geneva's x_sprintf, x_sscanf(; buf, fmt, args): the 68000's */
        io[0] = geneva_format(op == 0x7183, ai68[0], ai68[1], ai68[2]);
        done = 1;
        break;
    case 0x7186: {                          /* x_malloc(size (long); &addr): the 68000's memory */
        uint32_t a = g68_alloc_mode((uint32_t)((uint16_t)in[0] << 16 | (uint16_t)in[1]), 3);
        if (ai68[0])
            wl(ai68[0], a);
        io[0] = a ? 0 : -39;
        done = 1;
        break;
    }
    case 0x7187:                            /* x_mfree(; addr) */
        io[0] = (short)(g68_free(ai68[0]) ? 0 : -40);
        done = 1;
        break;
    case 0x7188:                            /* x_mshrink(size; addr): its block keeps its room */
        io[0] = 0;
        done = 1;
        break;
    case 0x7189: {                          /* x_realloc(size; &addr): a new block, the old one's bytes */
        uint32_t size = (uint32_t)((uint16_t)in[0] << 16 | (uint16_t)in[1]), old = ai68[0] ? rl(ai68[0]) : 0;
        uint32_t a = g68_alloc_mode(size, 3);
        if (a && old) {
            memmove(G.mem + A(a), G.mem + A(old), size);
            g68_free(old);
        }
        if (a && ai68[0])
            wl(ai68[0], a);
        io[0] = a ? 0 : -39;
        done = 1;
        break;
    }
    default:
        break;
    }
    if (!done && ai68[0] && (op == 31 || op == 32 || op == 33 || op == 34 || op == 40 || op == 41 || op == 42 ||
                             op == 43 || op == 44 || op == 45 || op == 46 || op == 47 || op == 55 || op == 56)) {
        /* an object past the tree's end: TOS's AES reads (and writes) whatever is there; the native AES has only
         * the shadow's objects, and CIRMAKER's menu_text loop (its USERLIBM not read) ran GEM68 off them */
        struct shadow *t = shadow_of(A(ai68[0]));
        if (t->o && (in[0] < 0 || in[0] >= t->n || (op == 40 && (in[1] < 0 || in[1] >= t->n)))) {
            io[0] = 0;
            done = 1;
        }
    }
    if (!done) {
        /* control[1], the intin words, the program's own: the AES tells some calls of another dialect by it --
         * appl_getinfo from GEM/3's xgrf_stepcalc (6), form_popup from xfrm_popup -- and a flat 16 made every Atari
         * program's appl_getinfo(0) GEM/3's: font height 0, Papyrus's popups' text a pixel high (2026-12-01) */
        short nin = (short)rw(a_c + 2);
        short ctl[5] = { op, nin < 0 ? 0 : nin > 16 ? 16 : nin, (short)rw(a_c + 4), 4, (short)rw(a_c + 8) };
        AESPB apb = { ctl, NULL, in, io, ai, ao };
        static int atrace = -1;             /* GEM68TRACE=3: the AES's calls too, and the messages they give; 4 each
                                             * call as it begins as well (one that waits seen) */
        if (atrace < 0)
            atrace = getenv("GEM68TRACE") ? atoi(getenv("GEM68TRACE")) : 0;
        if (atrace >= 4)
            fprintf(stderr, "GEM68: AES %d begins (in %d %d %d %d %d)\n", op, in[0], in[1], in[2], in[3], in[4]);
        /* AES 4's window messages (WM_UNTOPPED, WM_ONTOP, WM_BOTTOMED) only to a program that knows AES 4 -- one that
         * asked appl_getinfo or told shel_write(9) the messages it understands; TOS 1-3's programs never had them
         * (Alice Pascal: "Error: Code not handled" for WM_ONTOP at its start, 2026-11-22) */
        static int aes4;
        if (op == 130 || (op == 121 && in[0] == 9))
            aes4 = 1;
        /* the screen's lock let go while the program waits for an event, taken again when it comes: TOS had one
         * program, and one that kept BEG_UPDATE while it waited (Publisher: wind_update(BEG_UPDATE) at its start, no
         * END_UPDATE ever) stopped nobody; under GemX it stopped every other program's drawing -- the Desktop's dock
         * below its desk too (2026-12-07).  A short poll (a timer under 20 ms) keeps it. */
        int lent = 0;
        if (locks_update > 0 && (op == 20 || op == 21 || op == 22 || op == 23 ||
                                 (op == 24 && ((uint32_t)(uint16_t)in[0] | (uint32_t)(uint16_t)in[1] << 16) >= 20) ||
                                 (op == 25 && (!(in[0] & MU_TIMER) ||
                                               ((uint32_t)(uint16_t)in[14] | (uint32_t)(uint16_t)in[15] << 16) >= 20)))) {
            for (; lent < locks_update; lent++)
                wind_update(END_UPDATE);
        }
        for (;;) {
            aes(&apb);
            int got = op == 23 || (op == 25 && (io[0] & MU_MESAG));
            if (got && !aes4 && (msg[0] == 30 || msg[0] == 31 || msg[0] == 33)) {
                if (op == 25 && (io[0] & ~MU_MESAG)) {
                    io[0] &= ~MU_MESAG;
                    break;
                }
                continue;
            }
            if (desk68 && got && msg[0] == WM_REDRAW && msg[3] == 0) {
                desk68_draw(msg);           /* the program's desk, drawn here; the message not its */
                if (op == 25 && (io[0] & ~MU_MESAG)) {
                    io[0] &= ~MU_MESAG;
                    break;
                }
                continue;
            }
            break;
        }
        for (; lent > 0; lent--)
            wind_update(BEG_UPDATE);
        aes_out = ctl[2];
        atrace = atrace >= 3 ? atrace : 0;
        if (atrace && !(op == 25 && io[0] == MU_TIMER))
            fprintf(stderr, "GEM68: AES %d (in %d %d %d %d %d; %d %d) -> %d %d %d%s\n", op, in[0], in[1], in[2], in[3],
                    in[4], in[14], in[15], io[0], io[1], io[2],
                    (op == 23 || (op == 25 && (io[0] & MU_MESAG))) ? " msg" : "");
        if (atrace && (op == 23 || (op == 25 && (io[0] & MU_MESAG))))
            fprintf(stderr, "GEM68:   msg %d %d %d %d %d %d %d %d\n", msg[0], msg[1], msg[2], msg[3], msg[4], msg[5],
                    msg[6], msg[7]);
        if (G.child && op == 100 && io[0] > 0 && nchild_win < 16)
            child_win[nchild_win++] = io[0];
        if (op == 103)
            for (int k = 0; k < nchild_win; k++)
                if (child_win[k] == in[0])
                    child_win[k--] = child_win[--nchild_win];
        if (op == 100 && io[0] > 0 && nown_win < 64)
            own_win[nown_win++] = io[0];
        if (op == 103)
            for (int k = 0; k < nown_win; k++)
                if (own_win[k] == in[0])
                    own_win[k--] = own_win[--nown_win];
        if (op == 107 && io[0] > 0) {       /* wind_update's locks, counted: a child's run lets them go (below) */
            switch (in[0] & 0xFF) {
            case END_UPDATE: locks_update -= locks_update > 0; break;
            case BEG_UPDATE: locks_update++; break;
            case END_MCTRL: locks_mctrl -= locks_mctrl > 0; break;
            case BEG_MCTRL: locks_mctrl++; break;
            }
        }
        if (op == 20)
            io[0] = key_set(io[0]);
        else if (op == 25 && (io[0] & MU_KEYBD))
            io[5] = key_set(io[5]);
        if (tree)
            unshadow(tree);
        if (menu_tree && menu_tree->o != tree)
            unshadow(menu_tree->o);
        if ((op == 23 || (op == 25 && (io[0] & MU_MESAG))) && ai68[0])
            words_out(msg, ai68[0], 8);
        if (op == 11 && ai68[0]) {
            short *buf = ai[0];
            int n = in[1] < 0 ? 0 : in[1] > 1024 ? 1024 : in[1];
            for (int k = 0; k < n / 2; k++)
                ww(ai68[0] + 2u * k, (uint16_t)buf[k]);
        }
        if (op == 80 && io[0])
            from_utf8(s1, ai68[0], strlen(s1) + 1);
        if ((op == 90 || op == 91) && io[0]) {
            char c[600];
            gem68_cname(s1, c, sizeof(c));
            from_utf8(c, ai68[0], strlen(c) + 1 < 128 ? strlen(c) + 1 : 128);
            from_utf8(s2, ai68[1], 13);
        }
        if (op == 10 && io[0] >= 0)
            gem68_menu_title(G.prog);       /* the menu bar's first title: its name, and (68K) (D130) */
        if (op == 10 && a_g && io[0] >= 0) {
            ww(a_g, (uint16_t)gl_apversion);
            ww(a_g + 2, 1);
            ww(a_g + 4, (uint16_t)gl_apid);
            ww(a_g + 20, 4);
            screen_facts();
            set_global_rsc();
            G.gem = 1, G.connected = 1;
        }
    }
    int nout = (int)rw(a_c + 4);
    if (nout < aes_out)
        nout = aes_out > 7 ? 7 : aes_out;
    if (nout > 16)
        nout = 16;
    for (int k = 0; k < nout && a_out; k++)
        ww(a_out + 2u * k, (uint16_t)io[k]);
    if (op == 112 && a_ao)
        wl(a_ao, ret);
}

/* ---- the VDI --------------------------------------------------------------------------- */

#define FORMS 8
static struct form {
    uint32_t at;
    short w, h;
    MFDB m;
} forms[FORMS];

static struct form *form_of(uint32_t at, short w, short h, int make)
{
    struct form *free_one = NULL;
    for (int i = 0; i < FORMS; i++) {
        if (forms[i].at == at && forms[i].w == w && forms[i].h == h)
            return &forms[i];
        if (!forms[i].at && !free_one)
            free_one = &forms[i];
    }
    if (!make)
        return NULL;
    if (!free_one) {
        free_one = &forms[0];
        free(forms[0].m.fd_addr);
    }
    short wd = (short)((w + 15) / 16);
    void *px = calloc((size_t)wd * 16 * (size_t)(h > 0 ? h : 1), 4);
    if (!px) {
        free_one->at = 0;
        return NULL;
    }
    *free_one = (struct form){ at, w, h, { px, w, h, wd, 0, 32, 0, 0, 0 } };
    return free_one;
}

static void form_drop(uint32_t at, short w, short h)
{
    struct form *k = form_of(at, w, h, 0);
    if (k) {
        free(k->m.fd_addr);
        k->at = 0;
    }
}

static short point_of(uint8_t c)
{
    unsigned u = c < 0x80 ? c : G.cs[c - 0x80];
    return (short)(u ? u : '?');
}

/* vqt_xfntinfo's structure, the VDI's (vdix.c's layout), and where the program wants it */
static struct { long size; short format, id, index; char font_name[50], family_name[50], style_name[50];
                char file_name1[200], file_name2[200], file_name3[200]; short pt_cnt, pt_sizes[64]; } xfnt;
static uint32_t xfnt_at;
static int charmap = 1;                     /* vst_charmap's: 1 characters (the Atari's set), 0 the font's indexes */

/* the program's pointer in contrl[k], contrl[k+1] (an Atari binding's: two words, the high first) */
static uint32_t ptr68(const short *c, int k)
{
    return (uint32_t)(uint16_t)c[k] << 16 | (uint16_t)c[k + 1];
}

/* a native pointer where the VDI looks for one: four words from contrl[k] (vdix.c's ptr_at) */
static void ptr_put(short *c, int k, const void *p)
{
    uint64_t a = (uint64_t)(uintptr_t)p;
    for (int i = 0; i < 4; i++)
        c[k + i] = (short)(a >> (16 * i));
}

/* the calls whose pointers come back after the call: where the program's are */
static uint32_t out68[3];
static short outline_pts[2 * 4096];
static char outline_flags[4096], devinfo[3][256];
static short errvar;
static uint8_t fontheader[420];

/* GDOS's fonts (2026-11-22), read once before the first vst_load_fonts and given the VDI (vdi_gdos_fonts) as the
 * program's workstations' fonts, as GDOS loads them:
 *   - C:\ASSIGN.SYS, if the person has one: its PATH and the font files it names under its devices;
 *   - else the GEM fonts (.FNT) the program brought in its own folder -- a GDOS program's, which its installer put
 *     in ASSIGN.SYS (Timeworks Publisher's PUBLISH\GEMSYS) -- read where they are, nothing written, the folder as
 *     it was copied: the folder (up to 3 below the program's, never C:'s root) with the most;
 *   - none: the system's fonts. */
static int gdos_on;                         /* GDOS's fonts given the VDI */

/* an .FNT a GEM font: its 88-byte header making sense in either byte order, as the VDI reads it (vditext.c) --
 * not DEGAS's .FNT, say */
static int gem_fnt(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    uint8_t b[88];
    size_t n = fread(b, 1, sizeof(b), f);
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    fclose(f);
    if (n < sizeof(b) || size < 88)
        return 0;
    for (int be = 0; be < 2; be++) {
#define G16(o) (be ? (unsigned)(b[o] << 8 | b[(o) + 1]) : (unsigned)(b[(o) + 1] << 8 | b[o]))
#define G32(o) (be ? (unsigned long)G16(o) << 16 | G16((o) + 2) : (unsigned long)G16((o) + 2) << 16 | G16(o))
        int first = (short)G16(36), last = (short)G16(38), top = (short)G16(40), fh = (short)G16(82);
        unsigned long fw = G16(80), off = G32(72), dat = G32(76);
        if (first >= 0 && first <= last && last <= 255 && fh >= 1 && fh <= 255 && top >= 0 && top <= fh && fw >= 1 &&
            off + 2ul * (unsigned long)(last - first + 2) <= (unsigned long)size &&
            dat + fw * (unsigned long)fh <= (unsigned long)size)
            return 1;
#undef G16
#undef G32
    }
    return 0;
}

static char own_dir[700], own_names[64][16];
static int own_n;

/* the folder under dir (depth more) with the most GEM fonts: own_dir, own_names, own_n */
static void own_fonts(const char *dir, int depth)
{
    DIR *d = opendir(dir);
    if (!d)
        return;
    char names[64][16], sub[16][256];
    int n = 0, nsub = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (e->d_name[0] == '.')
            continue;
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        struct stat st;
        if (lstat(p, &st))
            continue;
        size_t l = strlen(e->d_name);
        if (S_ISDIR(st.st_mode) && nsub < 16 && l < sizeof(sub[0]))
            snprintf(sub[nsub++], sizeof(sub[0]), "%s", e->d_name);
        else if (S_ISREG(st.st_mode) && l > 4 && l < sizeof(names[0]) && !strcasecmp(e->d_name + l - 4, ".FNT") &&
                 n < 64 && gem_fnt(p))
            snprintf(names[n++], sizeof(names[0]), "%s", e->d_name);
    }
    closedir(d);
    if (n > own_n) {
        snprintf(own_dir, sizeof(own_dir), "%s", dir);
        memcpy(own_names, names, sizeof(names));
        own_n = n;
    }
    for (int i = 0; i < nsub && depth > 0; i++) {
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", dir, sub[i]);
        own_fonts(p, depth - 1);
    }
}

/* Print to PDF's save dialog (vdi_prn_ask): an Atari program prints on device 21 with no print dialog of its own, so
 * where the PDF goes is asked at its first page -- the file selector in ~/Documents, the name the VDI made
 * (PAPYRUS <date> <time>.pdf) to keep or change; Cancel prints nothing.  Only into ~/Documents and its folders: GEM68's
 * Landlock lets it write nowhere else (drive68.c); without GEM (a TOS program) the VDI's name as it is */
static int pdf_ask(char *path, unsigned long room)
{
    if (!G.connected)
        return 1;
    const char *home = getenv("HOME");
    char docs[600], dir[700], file[200];
    snprintf(docs, sizeof(docs), "%s/Documents/", home && *home ? home : "");
    const char *slash = strrchr(path, '/');
    snprintf(file, sizeof(file), "%s", slash ? slash + 1 : path);
    snprintf(dir, sizeof(dir), "%s*.pdf", docs);
    for (;;) {
        short button = 0;
        graf_mouse(ARROW, NULL);
        if (!fsel_exinput(dir, file, &button, "Print to PDF") || !button || !file[0])
            return 0;
        /* the name ends .pdf, whatever was typed or the selector's field cut ("... 1931.pd") */
        size_t fl = strlen(file);
        if (fl < 4 || strcasecmp(file + fl - 4, ".pdf")) {
            char *dot = strrchr(file, '.');
            if (dot && (!strcasecmp(dot, ".p") || !strcasecmp(dot, ".pd")))
                *dot = 0;
            strncat(file, ".pdf", sizeof(file) - strlen(file) - 1);
        }
        char full[1000], *end = strrchr(dir, '/');
        snprintf(full, sizeof(full), "%.*s/%s", end ? (int)(end - dir) : 0, dir, file);
        if (!strncmp(full, docs, strlen(docs)) && strlen(full) < room) {
            snprintf(path, room, "%s", full);
            return 1;
        }
        form_alert(1, "[1][Atari programs save their PDF|files in Documents or its folders.][ OK ]");
        snprintf(dir, sizeof(dir), "%s*.pdf", docs);
    }
}

static void gdos_assign(void)
{
    static int done;
    if (done)
        return;
    done = 1;
    /* the printer: device 21 the default -- Print to PDF unless one is set up (D47) -- its files named after the
     * Atari program, ~/Documents/PAPYRUS <date>.pdf */
    const char *slash = strrchr(G.prog, '/'), *bs = strrchr(G.prog, '\\');
    const char *base = bs && (!slash || bs > slash) ? bs + 1 : slash ? slash + 1 : G.prog;
    vdi_prn_name(base);
    vdi_prn_ask(pdf_ask);                   /* Print to PDF: the save dialog at the first page (the user's) */
    char p[700];
    snprintf(p, sizeof(p), "%s/ASSIGN.SYS", gem68_croot());
    FILE *f = fopen(p, "r");
    if (!f) {
        snprintf(p, sizeof(p), "%s/assign.sys", gem68_croot());
        f = fopen(p, "r");
    }
    if (!f) {                               /* no GDOS set up: the program's own fonts, if it brought any */
        char at[600], dir[700];
        snprintf(at, sizeof(at), "%s", G.prog);     /* "C:\PUBLISH\PUBLISH.PRG": its folder, not C:'s root */
        char *sl = strrchr(at, '\\');
        if (!sl || sl - at <= 2)
            return;
        *sl = 0;
        gem68_path(at, dir, sizeof(dir));
        own_fonts(dir, 3);
        if (own_n) {
            const char *np[64];
            for (int i = 0; i < own_n; i++)
                np[i] = own_names[i];
            vdi_gdos_fonts(own_dir, np, own_n);
            gdos_on = 1;
            if (getenv("GEM68TRACE"))
                fprintf(stderr, "GEM68: GDOS fonts: the program's own, %d in %s\n", own_n, own_dir);
        }
        return;
    }
    char line[256], dir[700] = "", names[64][16];
    const char *np[64];
    int n = 0;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t')
            s++;
        char *e = s + strcspn(s, ";\r\n");
        *e = 0;
        while (e > s && (e[-1] == ' ' || e[-1] == '\t'))
            *--e = 0;
        if (!*s)
            continue;
        if (!strncasecmp(s, "path", 4) && strchr(s, '=')) {
            char *q = strchr(s, '=') + 1;
            while (*q == ' ')
                q++;
            gem68_path(q, dir, sizeof(dir));
            continue;
        }
        if ((*s >= '0' && *s <= '9') || strlen(s) >= sizeof(names[0]))
            continue;                       /* a device's line (01p SCREEN.SYS): its fonts follow it */
        int seen = 0;
        for (int i = 0; i < n; i++)
            seen |= !strcasecmp(names[i], s);
        if (!seen && n < 64) {
            snprintf(names[n], sizeof(names[0]), "%s", s);
            np[n] = names[n];
            n++;
        }
    }
    fclose(f);
    if (dir[0]) {
        vdi_gdos_fonts(dir, np, n);
        gdos_on = 1;
    }
}

/* The screen an Atari program may draw on: all of it but the dock (and whatever else the desk's work area leaves
 * out at its sides) -- the program's clip, or none, cut to it.  An Atari program fills "its" screen with the clip off
 * (Calamus's desktop, v_clrwk), and over the dock nothing drew it again (2026-12-07); any program, so the screen's
 * workstations, not a list.  The clip asked for kept, the program's: given back cut each time */
static struct { char scr, on; short r[4]; } ws68[64];

static int scr_bounds(short b[4])
{
    static short keep[4];
    static struct timespec at;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (!keep[2] || (now.tv_sec - at.tv_sec) * 1000 + (now.tv_nsec - at.tv_nsec) / 1000000 > 500) {
        short x, y, w, h;
        if (wind_get(0, WF_WORKXYWH, &x, &y, &w, &h) && w > 0 && h > 0) {
            keep[0] = x, keep[1] = 0, keep[2] = (short)(x + w - 1), keep[3] = (short)(y + h - 1);
            at = now;
        }
    }
    memcpy(b, keep, sizeof(keep));
    return keep[2] > 0;
}

/* the workstation's clip, cut to the bounds: on, always (an empty cut, a rectangle drawn nowhere) */
static void clip_cut(short h)
{
    short b[4], r[4];
    if (h <= 0 || h >= 64 || !ws68[h].scr || !scr_bounds(b))
        return;
    if (ws68[h].on) {
        r[0] = ws68[h].r[0] > b[0] ? ws68[h].r[0] : b[0];
        r[1] = ws68[h].r[1] > b[1] ? ws68[h].r[1] : b[1];
        r[2] = ws68[h].r[2] < b[2] ? ws68[h].r[2] : b[2];
        r[3] = ws68[h].r[3] < b[3] ? ws68[h].r[3] : b[3];
        if (r[2] < r[0] || r[3] < r[1])
            r[0] = r[1] = -2, r[2] = r[3] = -2;
    } else
        memcpy(r, b, sizeof(r));
    vs_clip(h, 1, r);
}

void vdi68(uint32_t pb)
{
    uint32_t a_c = rl(pb), a_in = rl(pb + 4), a_pt = rl(pb + 8), a_io = rl(pb + 12), a_po = rl(pb + 16);
    if (!a_c)
        return;
    short c[16] = { 0 };
    for (int k = 0; k < 11; k++)
        c[k] = (short)rw(a_c + 2u * k);
    short op = c[0];
    int npt = c[1] < 0 ? 0 : c[1] > 512 ? 512 : c[1], nin = c[3] < 0 ? 0 : c[3] > 1024 ? 1024 : c[3];
    static short in[1024], pt[1024], io[1024], po[1024];
    for (int k = 0; k < nin && a_in; k++)
        in[k] = (short)rw(a_in + 2u * k);
    for (int k = 0; k < 2 * npt && a_pt; k++)
        pt[k] = (short)rw(a_pt + 2u * k);
    MFDB src, dst;
    short *turned[2] = { NULL, NULL };
    uint32_t form_at[2] = { 0, 0 };
    size_t form_words[2] = { 0, 0 };
    gdos_assign();                          /* C:\ASSIGN.SYS's fonts, if it has one: before the first font loaded */
    switch (op) {
    case 8: case 116:
        for (int k = 0; k < nin; k++)
            in[k] = point_of((uint8_t)in[k]);
        break;
    case 240: case 241:                     /* vqt_f_extent, v_ftext: the Atari's set, unless vst_charmap(0) asked for
                                             * the font's own indexes */
        if (charmap)
            for (int k = 0; k < nin; k++)
                in[k] = point_of((uint8_t)in[k]);
        break;
    case 236:                               /* vst_charmap(mode): 0 the font's indexes, else characters (kept) */
        if (nin > 0)
            charmap = in[0] != 0;
        break;
    case 11:
        if (c[5] == 10)
            for (int k = 2; k < nin; k++)
                in[k] = point_of((uint8_t)in[k]);
        break;
    case 117:
        in[0] = point_of((uint8_t)in[0]);
        break;
    case 109: case 110: case 121: {         /* two MFDBs: the program's forms' words turned */
        MFDB *m[2] = { &src, &dst };
        for (int j = 0; j < 2; j++) {
            uint32_t f = (uint32_t)(uint16_t)c[7 + 2 * j] << 16 | (uint16_t)c[8 + 2 * j];
            memset(m[j], 0, sizeof(MFDB));
            if (f) {
                uint32_t addr = rl(f);
                m[j]->fd_w = (short)rw(f + 4), m[j]->fd_h = (short)rw(f + 6);
                m[j]->fd_wdwidth = (short)rw(f + 8), m[j]->fd_stand = (short)rw(f + 10);
                m[j]->fd_nplanes = (short)rw(f + 12);
                /* the screen's own address -- Physbase's and Logbase's SCREEN, _v_bas_ad -- is the screen, as 0 is:
                 * HiSoft BASIC scrolls its editor with MFDBs at Logbase, and the copy went from the 68000's screen
                 * block to itself, nowhere to be seen (the user's, 2026-12-01; Line-A's raster copy had it already) */
                if (addr && (A(addr) == SCREEN || A(addr) == A(rl(0x44E))))
                    addr = 0;
                if (addr) {
                    form_at[j] = A(addr);
                    form_words[j] = (size_t)(m[j]->fd_wdwidth > 0 ? m[j]->fd_wdwidth : 0) *
                                    (size_t)(m[j]->fd_h > 0 ? m[j]->fd_h : 0) *
                                    (size_t)(m[j]->fd_nplanes > 0 && m[j]->fd_nplanes <= 8 ? m[j]->fd_nplanes : 1);
                }
            }
        }
        MFDB *ps = &src, *pd = &dst;
        if (op == 109 && !form_at[0] && form_at[1] && dst.fd_nplanes != 32) {
            struct form *k = form_of(form_at[1], dst.fd_w, dst.fd_h, 0);
            if (!k && (k = form_of(form_at[1], dst.fd_w, dst.fd_h, 1)) != NULL) {
                /* a new copy holds what the program's form holds -- its planes' pens in colour, an untouched form's
                 * zeros white, as on an Atari -- not zero bytes, black here: Pure C swaps the screen with its user
                 * screen by three XOR copies (Esc), and the screen went black for good */
                MFDB plan = dst;
                plan.fd_addr = dst.fd_stand ? NULL : words_in(form_at[1], form_words[1]);
                short p[8] = { 0, 0, (short)(dst.fd_w - 1), (short)(dst.fd_h - 1),
                               0, 0, (short)(dst.fd_w - 1), (short)(dst.fd_h - 1) };
                if (plan.fd_addr)
                    vro_cpyfm(c[6], S_ONLY, p, &plan, &k->m);
                else
                    vro_cpyfm(c[6], ALL_WHITE, p, &k->m, &k->m);
                free(plan.fd_addr);
            }
            if (k)
                pd = &k->m;
        } else if (op == 109 && form_at[0] && !form_at[1] && form_of(form_at[0], src.fd_w, src.fd_h, 0)) {
            ps = &form_of(form_at[0], src.fd_w, src.fd_h, 0)->m;
        } else {
            if (form_at[1])
                form_drop(form_at[1], dst.fd_w, dst.fd_h);
            for (int j = 0; j < 2; j++)
                if (form_at[j]) {
                    turned[j] = words_in(form_at[j], form_words[j]);
                    m[j]->fd_addr = turned[j];
                }
        }
        uint64_t a = (uint64_t)(uintptr_t)ps, b = (uint64_t)(uintptr_t)pd;
        for (int k = 0; k < 4; k++)
            c[7 + k] = (short)(a >> (16 * k)), c[11 + k] = (short)(b >> (16 * k));
        break;
    }
    case 245:                               /* vst_error(mode; errorvar): the program's word, set to 0 (no errors) */
        out68[0] = ptr68(c, 7);
        errvar = 0;
        ptr_put(c, 7, out68[0] ? &errvar : NULL);
        break;
    case 226:                               /* the font cache's folder and files: none kept, nothing given */
        ptr_put(c, 7, NULL), ptr_put(c, 11, NULL);
        break;
    case 243: {                             /* v_getoutline(ch, maxverts; xyarray, bezarray) -> count */
        out68[0] = ptr68(c, 7), out68[1] = ptr68(c, 9);
        int most = nin > 1 ? in[1] : 0;
        if (most < 0 || most > 4096)
            in[1] = most = 4096;
        ptr_put(c, 7, outline_pts), ptr_put(c, 11, outline_flags);
        break;
    }
    case 248:                               /* vq_devinfo / vq_ext_devinfo: the path, file and device names, the
                                             * program's strings (contrl[7..8], [9..10], [11..12]) */
        out68[0] = ptr68(c, 7), out68[1] = ptr68(c, 9), out68[2] = ptr68(c, 11);
        memset(devinfo, 0, sizeof(devinfo));
        ptr_put(c, 7, devinfo[0]), ptr_put(c, 11, devinfo[1]);
        break;
    case 5:                                 /* the escapes with the program's strings (vq_tray_names, vq_page_name):
                                             * no printer here gives them, the pointers none */
        if (c[5] == 36 || c[5] == 38)
            ptr_put(c, 7, NULL), ptr_put(c, 11, NULL);
        break;
    case 206: case 208:                     /* NVDI 5's colour tables: one of the program's never freed here */
        if ((op == 206 && c[5] == 9) || (op == 208 && c[5] == 1)) {
            ww(a_c + 8, 0);
            return;
        }
        break;
    case 229:                               /* vqt_xfntinfo: the program's XFNT_INFO (contrl[7..8]), filled after */
        /* (Atari's NVDI binding: the pointer in intin[3..4]; a C binding's in contrl[7..8]) */
        xfnt_at = nin >= 5 ? (uint32_t)(uint16_t)in[3] << 16 | (uint16_t)in[4] : ptr68(c, 7);
        memset(&xfnt, 0, sizeof(xfnt));
        {
            uint64_t a = xfnt_at ? (uint64_t)(uintptr_t)&xfnt : 0;
            for (int k = 0; k < 4; k++)
                c[7 + k] = (short)(a >> (16 * k));
        }
        break;
    case 232:                               /* vqt_fontheader(buffer: intin[0..1] in Atari's binding, else contrl[7..8]):
                                             * the VDI's Speedo header (420 bytes, big-endian), into the program's buffer */
        out68[0] = nin >= 2 ? (uint32_t)(uint16_t)in[0] << 16 | (uint16_t)in[1] : ptr68(c, 7);
        memset(fontheader, 0, sizeof(fontheader));
        ptr_put(c, 7, fontheader), ptr_put(c, 11, NULL);
        break;
    case 118: case 125: case 126: case 127: {   /* vex_*: kept, given back, never called */
        static uint32_t vec[4];
        int w = op == 118 ? 0 : op - 124;
        uint32_t old = vec[w];
        vec[w] = (uint32_t)(uint16_t)c[7] << 16 | (uint16_t)c[8];
        ww(a_c + 18, (uint16_t)(old >> 16)), ww(a_c + 20, (uint16_t)old);
        if (op == 118 && a_io) {
            ww(a_io, 20);
            ww(a_c + 8, 1);
        }
        return;
    }
    default:
        break;
    }
    if (op == 100 && c[5] >= 1 && c[5] <= 3) {  /* EdDI's off-screen bitmaps: not for the 68000's memory -- refused,
                                             * as a VDI without EdDI refuses them (the program draws on the screen) */
        if (a_io)
            ww(a_io, 0);
        ww(a_c + 12, 0), ww(a_c + 8, 1);
        return;
    }
    if ((op == 129 || op == 3) && c[6] > 0 && c[6] < 64 && ws68[c[6]].scr) {
        if (op == 129) {                    /* vs_clip: the program's kept, the cut one given */
            ws68[c[6]].on = nin > 0 && in[0] && npt >= 2;
            if (ws68[c[6]].on)
                for (int k = 0; k < 4; k++)
                    ws68[c[6]].r[k] = pt[k];
            if (ws68[c[6]].on && ws68[c[6]].r[2] < ws68[c[6]].r[0]) {
                short t = ws68[c[6]].r[0];
                ws68[c[6]].r[0] = ws68[c[6]].r[2], ws68[c[6]].r[2] = t;
            }
            if (ws68[c[6]].on && ws68[c[6]].r[3] < ws68[c[6]].r[1]) {
                short t = ws68[c[6]].r[1];
                ws68[c[6]].r[1] = ws68[c[6]].r[3], ws68[c[6]].r[3] = t;
            }
        } else {                            /* v_clrwk: the bounds white, not the whole screen */
            short b[4];
            if (scr_bounds(b)) {
                short h = c[6], at[5] = { 0 };
                vqf_attributes(h, at);      /* interior, pen, style, mode, perimeter: the program's, given back */
                vs_clip(h, 1, b);
                vsf_interior(h, 1), vsf_color(h, 0), vswr_mode(h, 1);
                vr_recfl(h, b);
                vsf_interior(h, at[0]), vsf_color(h, at[1]), vsf_style(h, at[2]), vswr_mode(h, at[3]);
            }
        }
        clip_cut(c[6]);
        return;
    }
    VDIPB vpb = { c, in, pt, io, po };
    vdi(&vpb);
    if ((op == 100 && c[5] == 0) || (op == 1 && nin > 0 && in[0] >= 1 && in[0] <= 10)) {
        if (c[6] > 0 && c[6] < 64) {        /* a screen workstation: drawn inside the bounds from the start */
            ws68[c[6]].scr = 1, ws68[c[6]].on = 0;
            clip_cut(c[6]);
        }
    } else if ((op == 101 || op == 2) && c[6] > 0 && c[6] < 64)
        ws68[c[6]].scr = 0;
    for (int j = 0; j < 2; j++) {
        if (turned[j] && j == 1)
            words_out(turned[j], form_at[j], form_words[j]);
        free(turned[j]);
    }
    int nio = c[4] < 0 ? 0 : c[4] > 1024 ? 1024 : c[4], npo = c[2] < 0 ? 0 : c[2] > 512 ? 512 : c[2];
    if (op == 232 && out68[0] && A(out68[0]) + sizeof(fontheader) <= MEM_SIZE)  /* the bytes as they are: Speedo's
                                                                                  * big-endian, the 68000's too */
        memcpy(G.mem + A(out68[0]), fontheader, sizeof(fontheader));
    if (op == 245 && out68[0])
        ww(out68[0], (uint16_t)errvar);
    if (op == 243) {                        /* the outline's points (words) and their flags (bytes), the program's */
        int n = nio ? io[0] : 0;
        if (n < 0 || n > 4096)
            n = 0;
        for (int k = 0; k < 2 * n && out68[0]; k++)
            ww(out68[0] + 2u * (uint32_t)k, (uint16_t)outline_pts[k]);
        for (int k = 0; k < n && out68[1]; k++)
            wb(out68[1] + (uint32_t)k, (uint8_t)outline_flags[k]);
    }
    if (op == 248)
        for (int k = 0; k < 3; k++)
            if (out68[k])
                from_utf8(devinfo[k], out68[k], 128);
    if (op == 229 && xfnt_at) {             /* XFNT_INFO in the Atari's order: size, format, id, index, the names */
        uint32_t x = xfnt_at;
        wl(x, 890), ww(x + 4, (uint16_t)xfnt.format), ww(x + 6, (uint16_t)xfnt.id), ww(x + 8, (uint16_t)xfnt.index);
        from_utf8(xfnt.font_name, x + 10, 50), from_utf8(xfnt.family_name, x + 60, 50);
        from_utf8(xfnt.style_name, x + 110, 50), from_utf8(xfnt.file_name1, x + 160, 200);
        wb(x + 360, 0), wb(x + 560, 0);
        ww(x + 760, (uint16_t)xfnt.pt_cnt);
        for (int k = 0; k < 64; k++)
            ww(x + 762 + 2u * (uint32_t)k, (uint16_t)xfnt.pt_sizes[k]);
    }
    if (op == 130)                          /* the name's characters (1-32) in the Atari's set; NVDI's words after as they are */
        for (int k = 1; k < nio && k <= 32; k++) {
            unsigned cp = (unsigned short)io[k];
            uint8_t b = '?';
            if (cp < 0x80)
                b = (uint8_t)cp;
            else
                for (int i = 0; i < 128; i++)
                    if (G.cs[i] == cp)
                        b = (uint8_t)(0x80 + i);
            io[k] = b;
        }
    /* NVDI's fix31 answers where Atari's binding reads them (gemlib's n_*.c); the VDI here gives them in intout */
    if (op == 247) {                        /* vqt_advance32: ptsout[4..7] (vqt_advance's words in [0..3]) */
        for (int k = 0; k < 4; k++)
            po[4 + k] = io[k];
        npo = 4, nio = 0;
    }
    if ((op == 246 || op == 252) && nin >= 2 && nio >= 1) {    /* vst_arbpt32, vst_setsize32: the size as fix31 */
        io[1] = 0;
        nio = 2;
    }
    if (op == 239 && nio >= 10) {           /* v_getbitmap_info: width, height, the advances and offsets, the bitmap
                                             * (rows of words) copied where the 68000 sees it */
        static uint32_t bits68, room68;
        short w = io[8], h = io[9], f[8];
        memcpy(f, io, sizeof(f));
        io[0] = w, io[1] = h;
        memcpy(io + 2, f, sizeof(f));
        uint64_t na = 0;
        for (int k = 0; k < 4; k++)
            na |= (uint64_t)(uint16_t)c[7 + k] << (16 * k);
        uint32_t n = (uint32_t)((w + 15) / 16 * 2) * (uint32_t)(h > 0 ? h : 0), at = 0;
        if (na && n) {
            if (n > room68) {
                if (bits68)
                    g68_free(bits68);
                room68 = n < 8192 ? 8192 : n;
                bits68 = g68_alloc_mode(room68, 3);
                if (!bits68)
                    room68 = 0;
            }
            if (bits68 && A(bits68) + n <= MEM_SIZE) {
                memcpy(G.mem + A(bits68), (const void *)(uintptr_t)na, n);
                at = bits68;
            }
        }
        io[10] = (short)(at >> 16), io[11] = (short)at;
        nio = 12;
    }
    /* vqt_fontinfo: the Atari's 256 characters at most (point_of maps them), not Unicode's 65535 -- read as -1, a loop
     * over a font's characters never ended (Timeworks Publisher's FONTWID.PRG wrote its width table for ever) */
    if (op == 131 && nio > 1 && (uint16_t)io[1] > 255)
        io[1] = 255;
    for (int k = 0; k < nio && a_io; k++)
        ww(a_io + 2u * k, (uint16_t)io[k]);
    for (int k = 0; k < 2 * npo && a_po; k++)
        ww(a_po + 2u * k, (uint16_t)po[k]);
    ww(a_c + 4, (uint16_t)npo), ww(a_c + 8, (uint16_t)nio);
    static int vtrace = -1;                 /* GEM68TRACE=2: the VDI's calls too */
    if (vtrace < 0)
        vtrace = getenv("GEM68TRACE") && atoi(getenv("GEM68TRACE")) >= 2;
    if (vtrace && op != 8 && op != 116)
        fprintf(stderr, "GEM68: VDI %d/%d (in %d: %d %d; pts %d: %d %d %d %d) -> out %d: %d %d\n", op, c[5], nin,
                nin ? in[0] : 0, nin > 1 ? in[1] : 0, npt, npt ? pt[0] : 0, npt ? pt[1] : 0, npt > 1 ? pt[2] : 0,
                npt > 1 ? pt[3] : 0, nio, nio ? io[0] : 0, nio > 1 ? io[1] : 0);
    if (vtrace && op == 239 && nio >= 12)
        fprintf(stderr, "GEM68:   bitmap %dx%d adv %d/%d off %d.%d/%d.%d at %x\n", io[0], io[1], io[2], io[4], io[6],
                (uint16_t)io[7], io[8], (uint16_t)io[9], (unsigned)((uint16_t)io[10] << 16 | (uint16_t)io[11]));
    if (vtrace && (op == 121 || op == 109) && npt >= 4)
        fprintf(stderr, "GEM68:   from %d,%d-%d,%d to %d,%d-%d,%d\n", pt[0], pt[1], pt[2], pt[3], pt[4], pt[5], pt[6],
                pt[7]);
    if (vtrace && (op == 246 || op == 131 || op == 107 || op == 12 || op == 252))
        fprintf(stderr, "GEM68:   ptsout %d: %d %d %d %d %d %d %d %d %d %d\n", npo, po[0], po[1], po[2], po[3], po[4],
                po[5], po[6], po[7], po[8], po[9]);
    if (op == 1 || op == 100)
        ww(a_c + 12, (uint16_t)c[6]);
    if ((op == 1 || op == 100) && c[5] == 0 && c[6] > 0 && gdos_on)
        vdi_ws_gdos(c[6]);                  /* the program's workstation: the GDOS's fonts its */
    if ((op == 1 || op == 100) && nio > 13 && a_io)
        ww(a_io + 2u * 13, 16);
    /* a pixel's size: the ST high resolution's square 372 um, not the screen's 265 -- the same square pixel to a
     * program drawing circles, and the size the ST's files were made at (1st Word Plus's IMG pictures, which it
     * shows only at their own pixel size) -- the screen's only: a printer's its own (Timeworks Publisher's
     * FONTWID.PRG reckons the printer's dots per inch from it: "Error in DPI" at 372 um) */
    if ((op == 100 || (op == 1 && nin > 0 && in[0] >= 1 && in[0] <= 10)) && nio > 4 && a_io)
        ww(a_io + 2u * 3, 372), ww(a_io + 2u * 4, 372);
    if (op == 102 && in[0] == 1 && nio > 4 && a_io)
        ww(a_io + 2u * 4, (uint16_t)(G.planes ? G.planes : 4));
}

/* ---- Line-A: linea68.c ------------------------------------------------------------------- */
