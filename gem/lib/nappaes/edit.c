/* OpenTOS -- NAPPAES.SLB: the text editor of NAppGUI's edit boxes and text views (design.md D84).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * An edit box is the AES's editor object (G_EDIT, MagiC's, an XEDITINFO
 * of edit_create) in a box of the control's own: a frame, the padding in
 * the editor's background, the text's area -- one line, or several for a
 * multi-line one, wrapped at words.  The AES editor draws the text, in its
 * font and pens, and the cursor; what NAppGUI needs beyond it is here, in
 * a text engine (NaeEdit) that edit boxes and text views share:
 *
 *  - the text is the engine's own buffer, UTF-8, of any length; the
 *    editor is handed, each time it is drawn, only the part that shows --
 *    the line from its first column shown (one line: scrolled sideways so
 *    the cursor shows), or the rows shown (several: the paragraphs broken
 *    into rows at words where they wrap, scrolled by whole rows) -- so its
 *    buffer is small, its first line and column always 0, and the cursor
 *    put where it is in that part (edit_set_cursor);
 *  - the keys are worked here, on that buffer: the editor's edit_evnt
 *    would edit the part it holds, and NAppGUI wants what it does not do
 *    yet -- a selection (Shift with the arrows, Home and End, the mouse,
 *    Ctrl+A, a double click; drawn over the editor's text in the
 *    theme's selection colours), words (Ctrl with the arrows, Backspace
 *    and Delete), the clipboard (GEM's scrap directory, SCRAP.TXT: Ctrl+C,
 *    Ctrl+X, Ctrl+V), characters past ASCII (a key's Latin-1 as UTF-8);
 *  - a click is placed with the editor's own measure (the VDI, the
 *    editor's font), at the nearer edge of the character under it;
 *  - a password (passmode) is the real text kept here and bullets
 *    (U+2022), one per character, handed to the editor; it is not copied.
 *
 * What is the control's, not the engine's, goes through the host the
 * control hands in (NaeEditHost): where the control is on the screen, its
 * tree placed, a redraw, the engine's rows or scroll changed, a mouse
 * drag followed.
 */
#include <aes.h>
#include <vdi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nappaes_int.h"

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

/* AES.SLB's editor maker under its own name: NAppGUI's gui layer has an edit_create() too, and a
 * NAPPAES.SLB that called edit_create() would be bound to that one (D84) */
XEDITINFO *aes_edit_create(void);

static void i_faces(void);

/* the line of the default text (Noto Sans 10 points), the height an edit box is made for */
static short i_line_height(void);

static int i_equ_nocase(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z')
            x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z')
            y = (char)(y + 32);
        if (x != y)
            return 0;
        a++, b++;
    }
    return *a == *b;
}

/* r clipped to clip, in c: whether anything is left */
static int i_intersect(const GRECT *r, const GRECT *clip, GRECT *c)
{
    short x1 = r->g_x > clip->g_x ? r->g_x : clip->g_x;
    short y1 = r->g_y > clip->g_y ? r->g_y : clip->g_y;
    short x2 = (short)((r->g_x + r->g_w < clip->g_x + clip->g_w ? r->g_x + r->g_w : clip->g_x + clip->g_w));
    short y2 = (short)((r->g_y + r->g_h < clip->g_y + clip->g_h ? r->g_y + r->g_h : clip->g_y + clip->g_h));
    if (x2 <= x1 || y2 <= y1)
        return 0;
    c->g_x = x1;
    c->g_y = y1;
    c->g_w = (short)(x2 - x1);
    c->g_h = (short)(y2 - y1);
    return 1;
}

/* the bytes of a row handed to the editor, or measured (its line_text's) */
#define i_ROOM 512
#define i_TAB 4

struct nae_edit_t
{
    OBJECT *tree;
    NaeEditHost host;
    void *ctx;
    XEDITINFO *info;
    int multi;
    int wrap;
    int passmode;
    int align;
    char *text;
    uint32_t len;
    uint32_t cap;
    uint32_t caret;
    uint32_t anchor;
    uint32_t *rows;
    uint32_t nrows;
    uint32_t rcap;
    uint32_t first;
    uint32_t xoff;
    int32_t goal_x;
    int16_t ax;
    int16_t ay;
    int16_t aw;
    int16_t ah;
    short font_id;
    short points;
    short mono;
    int16_t lheight;
    short tpen;
    short bpen;
    char *disp;
    uint32_t dcap;
};

/* GEM's 16 pens, as the VDI starts them */
static const uint8_t i_PENS[16][3] = {
    {255, 255, 255}, {0, 0, 0}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {0, 255, 255}, {255, 255, 0}, {255, 0, 255}, {192, 192, 192}, {128, 128, 128}, {128, 0, 0}, {0, 128, 0}, {0, 0, 128}, {0, 128, 128}, {128, 128, 0}, {128, 0, 128}};

static short i_SANS = -1;
static short i_SANS_BOLD = -1;
static short i_MONO = 1;                   /* Fira Code (D96), else font 1, Terminus */

/*---------------------------------------------------------------------------*/

static short i_pen_of(const uint32_t color, const short defpen)
{
    uint8_t r = (uint8_t)(color >> 16), g = (uint8_t)(color >> 8), b = (uint8_t)color;
    uint32_t i, best = 0, dbest = UINT32_MAX;
    if ((color >> 24) == 0)
        return defpen;
    for (i = 0; i < 16; ++i)
    {
        int32_t dr = (int32_t)r - (int32_t)i_PENS[i][0];
        int32_t dg = (int32_t)g - (int32_t)i_PENS[i][1];
        int32_t db = (int32_t)b - (int32_t)i_PENS[i][2];
        uint32_t d = (uint32_t)(dr * dr + dg * dg + db * db);
        if (d < dbest)
        {
            dbest = d;
            best = i;
        }
    }
    return (short)best;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_pen_color(const short pen)
{
    uint32_t i = (pen >= 0 && pen < 16) ? (uint32_t)pen : 0;
    return 0xFF000000u | (uint32_t)(i_PENS[i][0] << 16) | (uint32_t)(i_PENS[i][1] << 8) | i_PENS[i][2];
}

/*---------------------------------------------------------------------------*/

/* the VDI's faces: Noto Sans (the AES's text, D53) and its bold; the
 * monospace Fira Code (D96), else font 1, Terminus */
static void i_faces(void)
{
    if (i_SANS < 0)
    {
        short vh = nae_vh, k;
        i_SANS = 1;
        for (k = 1; k <= 64; ++k)
        {
            char name[33] = "";
            short id = vqt_name(vh, k, name);
            if (id > 0 && i_MONO == 1 && strcmp(name, "Fira Code") == 0)
                i_MONO = id;
            if (id <= 0 || strncmp(name, "Noto Sans", 9) != 0)
                continue;
            if (strstr(name, "Bold") != NULL)
            {
                if (i_SANS_BOLD < 0)
                    i_SANS_BOLD = id;
            }
            else if (i_SANS == 1)
            {
                i_SANS = id;
            }
        }
        if (i_SANS_BOLD < 0)
            i_SANS_BOLD = i_SANS;
    }
}

/*---------------------------------------------------------------------------*/

static void i_vfont(const NaeEdit *buf)
{
    short vh = nae_vh, cw, ch, bw, bh, ha, va;
    vst_font(vh, buf->font_id);
    vst_point(vh, buf->points, &cw, &ch, &bw, &bh);
    vst_effects(vh, 0);
    vst_alignment(vh, 0, 5, &ha, &va);
}

/*---------------------------------------------------------------------------*/

static inline int i_cont(const char c)
{
    return (int)(((uint8_t)c & 0xC0) == 0x80);
}

/*---------------------------------------------------------------------------*/

static uint32_t i_next(const NaeEdit *buf, const uint32_t p)
{
    uint32_t q = p;
    if (q >= buf->len)
        return buf->len;
    q += 1;
    while (q < buf->len && i_cont(buf->text[q]) == 1)
        q += 1;
    return q;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_prev(const NaeEdit *buf, const uint32_t p)
{
    uint32_t q = p;
    if (q == 0)
        return 0;
    q -= 1;
    while (q > 0 && i_cont(buf->text[q]) == 1)
        q -= 1;
    return q;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_byte_of(const NaeEdit *buf, const uint32_t cpos)
{
    uint32_t p = 0, n = 0;
    while (p < buf->len && n < cpos)
    {
        p = i_next(buf, p);
        n += 1;
    }
    return p;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_chars(const NaeEdit *buf, const uint32_t from, const uint32_t to)
{
    uint32_t p, n = 0;
    for (p = from; p < to && p < buf->len; ++p)
    {
        if (i_cont(buf->text[p]) == 0)
            n += 1;
    }
    return n;
}

/*---------------------------------------------------------------------------*/

/* [from, to) as the editor shows it, its columns from 'from': tabs to the
 * next stop (the editor's line_text), a password's bullets */
static uint32_t i_disp(const NaeEdit *buf, const uint32_t from, const uint32_t to, char *out, const uint32_t room)
{
    uint32_t k = 0, p = from;
    while (p < to && p < buf->len && k + 9 < room)
    {
        char c = buf->text[p];
        if (buf->passmode == 1)
        {
            out[k++] = (char)0xE2;
            out[k++] = (char)0x80;
            out[k++] = (char)0xA2;
            p = i_next(buf, p);
        }
        else if (c == '\t')
        {
            do
            {
                out[k++] = ' ';
            } while (k % i_TAB != 0);
            p += 1;
        }
        else if (c == '\n' || c == '\r')
        {
            out[k++] = ' ';
            p += 1;
        }
        else
        {
            uint32_t n = i_next(buf, p) - p;
            memcpy(out + k, buf->text + p, n);
            k += n;
            p += n;
        }
    }
    out[k] = '\0';
    return k;
}

/*---------------------------------------------------------------------------*/

static int16_t i_width(const NaeEdit *buf, const uint32_t from, const uint32_t to)
{
    char s[i_ROOM];
    short ext[8];
    if (to <= from)
        return 0;
    i_disp(buf, from, to, s, i_ROOM);
    if (s[0] == '\0')
        return 0;
    i_vfont(buf);
    vqt_extent(nae_vh, s, ext);
    return (int16_t)(ext[2] - ext[0]);
}

/*---------------------------------------------------------------------------*/

static void i_reserve(NaeEdit *buf, const uint32_t n)
{
    if (n + 1 > buf->cap)
    {
        uint32_t cap = buf->cap * 2;
        char *text = NULL;
        if (cap < n + 1)
            cap = n + 1;
        text = (char *)(malloc(cap));
        memcpy(text, buf->text, buf->len + 1);
        free(buf->text);
        buf->text = text;
        buf->cap = cap;
    }
}

/*---------------------------------------------------------------------------*/

static void i_disp_reserve(NaeEdit *buf, const uint32_t n)
{
    if (n > buf->dcap)
    {
        if (buf->disp != NULL)
            free(buf->disp);
        buf->disp = (char *)(malloc(n));
        buf->disp[0] = '\0';
        buf->dcap = n;
        /* the editor never holds the buffer freed */
        edit_set_buf(buf->tree, 1, buf->disp, (long)buf->dcap);
    }
}

/*---------------------------------------------------------------------------*/

static void i_put(NaeEdit *buf, const uint32_t at, const char *s, const uint32_t n)
{
    i_reserve(buf, buf->len + n);
    memmove(buf->text + at + n, buf->text + at, buf->len - at + 1);
    memcpy(buf->text + at, s, n);
    buf->len += n;
}

/*---------------------------------------------------------------------------*/

static void i_cut(NaeEdit *buf, const uint32_t at, const uint32_t n)
{
    memmove(buf->text + at, buf->text + at + n, buf->len - at - n + 1);
    buf->len -= n;
}

/*---------------------------------------------------------------------------*/

static void i_push_row(NaeEdit *buf, const uint32_t start)
{
    if (buf->nrows == buf->rcap)
    {
        uint32_t n = buf->rcap * 2;
        buf->rows = (uint32_t *)realloc(buf->rows, n * sizeof(uint32_t));
        buf->rcap = n;
    }
    buf->rows[buf->nrows++] = start;
}

/*---------------------------------------------------------------------------*/

/* the row of pos: the last that starts at it or before (at a wrap, the
 * next row's) */
static uint32_t i_row_of(const NaeEdit *buf, const uint32_t pos)
{
    uint32_t lo = 0, hi = buf->nrows;
    while (hi - lo > 1)
    {
        uint32_t mid = (lo + hi) / 2;
        if (buf->rows[mid] <= pos)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_row_end(const NaeEdit *buf, const uint32_t r)
{
    uint32_t e = (r + 1 < buf->nrows) ? buf->rows[r + 1] : buf->len;
    if (e > buf->rows[r] && buf->text[e - 1] == '\n')
        e -= 1;
    return e;
}

/*---------------------------------------------------------------------------*/

/* where the cursor may go in a row: a wrapped row's end before its last
 * character (its space), the next row's start being the same place */
static uint32_t i_row_vend(const NaeEdit *buf, const uint32_t r)
{
    uint32_t e = i_row_end(buf, r);
    if (r + 1 < buf->nrows && e == buf->rows[r + 1] && e > buf->rows[r])
        e = i_prev(buf, e);
    return e;
}

/*---------------------------------------------------------------------------*/

static inline int i_space(const char c)
{
    return (int)(c == ' ' || c == '\t');
}

/*---------------------------------------------------------------------------*/

/* the end of the row that starts at s, its words as fit (its spaces with
 * them); a word wider than the row broken where it fills it */
static uint32_t i_fit(const NaeEdit *buf, const uint32_t s, const uint32_t pe)
{
    int16_t avail = (int16_t)(buf->aw - 4);
    uint32_t last = s, p = s;
    while (p < pe)
    {
        uint32_t q = p;
        while (q < pe && i_space(buf->text[q]) == 0)
            q = i_next(buf, q);

        /* (a row no longer than the editor's line: i_ROOM's bytes) */
        if (q > p && (q - s > i_ROOM - 16 || i_width(buf, s, q) > avail))
        {
            if (last == s)
            {
                uint32_t q2 = i_next(buf, s);
                while (q2 < q)
                {
                    uint32_t n = i_next(buf, q2);
                    if (n - s > i_ROOM - 16 || i_width(buf, s, n) > avail)
                        break;
                    q2 = n;
                }
                return q2;
            }
            return last;
        }

        while (q < pe && i_space(buf->text[q]) == 1)
            q += 1;
        last = q;
        p = q;
    }
    return pe;
}

/*---------------------------------------------------------------------------*/

static void i_layout_para(NaeEdit *buf, const uint32_t ps, const uint32_t pe)
{
    uint32_t s = ps;
    i_push_row(buf, s);
    if (buf->wrap == 1 && buf->aw > 12)
    {
        while (s < pe)
        {
            uint32_t q = i_fit(buf, s, pe);
            if (q >= pe)
                break;
            i_push_row(buf, q);
            s = q;
        }
    }
}

/*---------------------------------------------------------------------------*/

/* the rows again from the paragraph of 'from' (what is before it the same) */
static void i_relayout(NaeEdit *buf, const uint32_t from)
{
    uint32_t r = 0, p = 0;
    if (buf->multi == 0)
    {
        buf->nrows = 1;
        buf->rows[0] = 0;
        return;
    }

    if (from > 0 && buf->nrows > 0)
    {
        r = i_row_of(buf, from);
        while (r > 0 && buf->text[buf->rows[r] - 1] != '\n')
            r -= 1;
        p = buf->rows[r];
    }

    buf->nrows = r;
    for (;;)
    {
        uint32_t pe = p;
        while (pe < buf->len && buf->text[pe] != '\n')
            pe += 1;
        i_layout_para(buf, p, pe);
        if (pe >= buf->len)
            break;
        p = pe + 1;
    }
}

/*---------------------------------------------------------------------------*/

static uint32_t i_nvis(const NaeEdit *buf)
{
    int16_t n = buf->lheight > 0 ? (int16_t)(buf->ah / buf->lheight) : 1;
    return n < 1 ? 1 : (uint32_t)n;
}

/*---------------------------------------------------------------------------*/

static void i_clamp_first(NaeEdit *buf)
{
    uint32_t nvis = i_nvis(buf);
    uint32_t maxf = buf->nrows > nvis ? buf->nrows - nvis : 0;
    if (buf->first > maxf)
        buf->first = maxf;
}

/*---------------------------------------------------------------------------*/

static void i_on_change(NaeEdit *buf)
{
    if (buf->host.changed != NULL)
        buf->host.changed(buf->ctx);
}

/*---------------------------------------------------------------------------*/

/* scrolled so the cursor shows -> 1 moved */
static int i_show_caret(NaeEdit *buf)
{
    if (buf->multi == 1)
    {
        uint32_t r = i_row_of(buf, buf->caret), nvis = i_nvis(buf), first = buf->first;
        int changed = 0;
        if (r < first)
            first = r;
        else if (r >= first + nvis)
            first = r - nvis + 1;
        changed = (int)(first != buf->first);
        buf->first = first;
        i_clamp_first(buf);
        return changed;
    }
    else
    {
        int16_t avail = (int16_t)(buf->aw - 4);
        uint32_t xoff = buf->xoff;
        int changed = 0;
        if (avail < 1)
            avail = 1;
        if (xoff > buf->len)
            xoff = 0;
        if (buf->caret < xoff)
            xoff = buf->caret;
        while (buf->caret - xoff > i_ROOM - 16)
            xoff = i_next(buf, xoff);
        while (xoff < buf->caret && i_width(buf, xoff, buf->caret) > avail)
            xoff = i_next(buf, xoff);
        while (xoff > 0 && i_width(buf, i_prev(buf, xoff), buf->len) <= avail)
            xoff = i_prev(buf, xoff);
        changed = (int)(xoff != buf->xoff);
        buf->xoff = xoff;
        return changed;
    }
}

/*---------------------------------------------------------------------------*/

static void i_sel(const NaeEdit *buf, uint32_t *a, uint32_t *b)
{
    *a = buf->anchor < buf->caret ? buf->anchor : buf->caret;
    *b = buf->anchor < buf->caret ? buf->caret : buf->anchor;
}

/*---------------------------------------------------------------------------*/

/* the text changed at 'at': its rows, the cursor shown */
static void i_edited(NaeEdit *buf, const uint32_t at)
{
    buf->goal_x = -1;
    i_relayout(buf, at);
    i_clamp_first(buf);
    i_show_caret(buf);
    i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

static int i_delete_sel(NaeEdit *buf)
{
    uint32_t a, b;
    i_sel(buf, &a, &b);
    if (a < b)
    {
        i_cut(buf, a, b - a);
        buf->caret = a;
        buf->anchor = a;
        return 1;
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

/* s typed: the selection replaced */
static void i_type(NaeEdit *buf, const char *s, const uint32_t n, uint32_t *from, uint32_t *to)
{
    uint32_t at;
    i_delete_sel(buf);
    at = buf->caret;
    i_put(buf, at, s, n);
    buf->caret = at + n;
    buf->anchor = buf->caret;
    *from = at;
    *to = at + n;
    i_edited(buf, at);
}

/*---------------------------------------------------------------------------*/

static void i_move(NaeEdit *buf, const uint32_t pos, const int extend, const int keep_goal)
{
    buf->caret = pos > buf->len ? buf->len : pos;
    if (extend == 0)
        buf->anchor = buf->caret;
    if (keep_goal == 0)
        buf->goal_x = -1;
    if (i_show_caret(buf) == 1)
        i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

static int i_is_word(const char c)
{
    uint8_t u = (uint8_t)c;
    return (int)(u >= 0x80 || (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || u == '_');
}

/*---------------------------------------------------------------------------*/

static uint32_t i_word_left(const NaeEdit *buf, const uint32_t pos)
{
    uint32_t p = pos;
    while (p > 0 && i_is_word(buf->text[i_prev(buf, p)]) == 0)
        p = i_prev(buf, p);
    while (p > 0 && i_is_word(buf->text[i_prev(buf, p)]) == 1)
        p = i_prev(buf, p);
    return p;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_word_right(const NaeEdit *buf, const uint32_t pos)
{
    uint32_t p = pos;
    while (p < buf->len && i_is_word(buf->text[p]) == 0)
        p = i_next(buf, p);
    while (p < buf->len && i_is_word(buf->text[p]) == 1)
        p = i_next(buf, p);
    return p;
}

/*---------------------------------------------------------------------------*/

/* the place in [rs, re) nearest dx pixels from the row's start */
static uint32_t i_place(const NaeEdit *buf, const uint32_t rs, const uint32_t re, const int32_t dx)
{
    uint32_t p = rs;
    int32_t wprev = 0;
    if (dx <= 0)
        return rs;
    while (p < re)
    {
        uint32_t n = i_next(buf, p);
        int32_t w = (int32_t)i_width(buf, rs, n);
        if ((wprev + w) / 2 >= dx)
            return p;
        /* past what a row shows (i_ROOM's bytes): no wider */
        if (n - rs >= i_ROOM - 16)
            return n;
        wprev = w;
        p = n;
    }
    return re;
}

/*---------------------------------------------------------------------------*/

static void i_screen_area(const NaeEdit *buf, GRECT *area)
{
    buf->host.screen(buf->ctx, &area->g_x, &area->g_y);
    area->g_x = (short)(area->g_x + buf->ax);
    area->g_y = (short)(area->g_y + buf->ay);
    area->g_w = buf->aw;
    area->g_h = buf->ah;
}

/*---------------------------------------------------------------------------*/

/* the editor object's rectangle on the screen: the area (one line: as high
 * as a line, in its middle, moved right by the alignment) */
static void i_geom(const NaeEdit *buf, GRECT *g)
{
    GRECT area;
    i_screen_area(buf, &area);
    if (buf->multi == 1)
    {
        *g = area;
        if (g->g_h < buf->lheight)
            g->g_h = buf->lheight;
    }
    else
    {
        int16_t shift = 0;
        if (buf->align == NAE_ALIGN_RIGHT || buf->align == NAE_ALIGN_CENTER)
        {
            int16_t tw = (int16_t)(i_width(buf, buf->xoff, buf->len) + 4);
            if (tw < area.g_w)
                shift = buf->align == NAE_ALIGN_RIGHT ? (int16_t)(area.g_w - tw) : (int16_t)((area.g_w - tw) / 2);
        }
        g->g_x = (short)(area.g_x + shift);
        g->g_y = (short)(area.g_y + (area.g_h - buf->lheight) / 2);
        g->g_w = (short)(area.g_w - shift);
        g->g_h = buf->lheight;
    }
}

/*---------------------------------------------------------------------------*/

static uint32_t i_hit(const NaeEdit *buf, const int16_t mx, const int16_t my)
{
    GRECT g;
    int32_t dx;
    i_geom(buf, &g);
    dx = (int32_t)mx - (int32_t)(g.g_x + 2);
    if (buf->multi == 0)
    {
        return i_place(buf, buf->xoff, buf->len, dx);
    }
    else
    {
        int32_t k = my >= g.g_y ? ((int32_t)my - g.g_y) / buf->lheight : -1;
        int32_t r = (int32_t)buf->first + k;
        if (r < 0)
            r = 0;
        if (r >= (int32_t)buf->nrows)
            r = (int32_t)buf->nrows - 1;
        return i_place(buf, buf->rows[r], i_row_vend(buf, (uint32_t)r), dx);
    }
}

/*---------------------------------------------------------------------------*/

static uint32_t i_vmove(NaeEdit *buf, const int32_t drows)
{
    uint32_t r = i_row_of(buf, buf->caret);
    int32_t t = (int32_t)r + drows;
    if (buf->goal_x < 0)
        buf->goal_x = (int32_t)i_width(buf, buf->rows[r], buf->caret);
    if (t < 0)
        return 0;
    if (t >= (int32_t)buf->nrows)
        return buf->len;
    return i_place(buf, buf->rows[t], i_row_vend(buf, (uint32_t)t), buf->goal_x);
}

/*---------------------------------------------------------------------------*/

/* the scrap's file: GEM's scrap directory's SCRAP.TXT */
static int i_scrap_path(char *path, const uint32_t size)
{
    char dir[128];
    uint32_t n;
    dir[0] = '\0';
    if (scrp_read(dir) == 0 || dir[0] == '\0')
        return 0;
    n = (uint32_t)strlen(dir);
    if (n + 12 >= size)
        return 0;
    memcpy(path, dir, n);
    if (path[n - 1] != '\\' && path[n - 1] != '/')
        path[n++] = '/';                    /* Gem-X: the scrap folder a Linux path */
    memcpy(path + n, "SCRAP.TXT", 10);
    return 1;
}

/*---------------------------------------------------------------------------*/

static void i_copy(const NaeEdit *buf)
{
    uint32_t a, b;
    char path[160];
    i_sel(buf, &a, &b);
    if (a < b && buf->passmode == 0 && i_scrap_path(path, sizeof(path)) == 1)
    {
        FILE *f = fopen(path, "wb");
        if (f != NULL)
        {
            fwrite(buf->text + a, 1, (size_t)(b - a), f);
            fclose(f);
        }
    }
}

/*---------------------------------------------------------------------------*/

static int i_paste(NaeEdit *buf, uint32_t *from, uint32_t *to)
{
    char path[160];
    FILE *f = NULL;
    long size = 0;
    int done = 0;
    if (i_scrap_path(path, sizeof(path)) == 0)
        return 0;
    f = fopen(path, "rb");
    if (f == NULL)
        return 0;
    if (fseek(f, 0, SEEK_END) == 0)
        size = ftell(f);
    if (size > 0 && size <= 4 * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0)
    {
        char *data = (char *)(malloc((uint32_t)size + 1));
        uint32_t n = (uint32_t)fread(data, 1, (size_t)size, f), i, k = 0;
        /* its CRs out; a line's box takes its first line */
        for (i = 0; i < n; ++i)
        {
            char c = data[i];
            if (c == '\n' && buf->multi == 0)
                break;
            if (c == '\r' || ((uint8_t)c < 32 && c != '\t' && c != '\n'))
                continue;
            data[k++] = c;
        }
        if (k > 0)
        {
            i_type(buf, data, k, from, to);
            done = 1;
        }
        free(data);
    }
    fclose(f);
    return done;
}

/*---------------------------------------------------------------------------*/

static int i_backspace(NaeEdit *buf, const int word)
{
    if (i_delete_sel(buf) == 1)
    {
        i_edited(buf, buf->caret);
        return 1;
    }

    if (buf->caret > 0)
    {
        uint32_t from = word == 1 ? i_word_left(buf, buf->caret) : i_prev(buf, buf->caret);
        i_cut(buf, from, buf->caret - from);
        buf->caret = from;
        buf->anchor = from;
        i_edited(buf, from);
        return 1;
    }

    return 0;
}

/*---------------------------------------------------------------------------*/

static int i_delete(NaeEdit *buf, const int word)
{
    if (i_delete_sel(buf) == 1)
    {
        i_edited(buf, buf->caret);
        return 1;
    }

    if (buf->caret < buf->len)
    {
        uint32_t to = word == 1 ? i_word_right(buf, buf->caret) : i_next(buf, buf->caret);
        i_cut(buf, buf->caret, to - buf->caret);
        buf->anchor = buf->caret;
        i_edited(buf, buf->caret);
        return 1;
    }

    return 0;
}

/*---------------------------------------------------------------------------*/

NaeEdit *nae_edit_create(OBJECT *tree, const int multi, const NaeEditHost *host, void *ctx)
{
    NaeEdit *buf = calloc(1, sizeof(NaeEdit));
    look_open();
    i_faces();
    buf->tree = tree;
    buf->host = *host;
    buf->ctx = ctx;
    buf->multi = multi;
    buf->wrap = multi;
    buf->passmode = 0;
    buf->align = NAE_ALIGN_LEFT;
    buf->cap = 64;
    buf->text = (char *)(malloc(buf->cap));
    buf->text[0] = '\0';
    buf->rcap = 16;
    buf->rows = (uint32_t *)malloc(buf->rcap * sizeof(uint32_t));
    buf->rows[0] = 0;
    buf->nrows = 1;
    buf->goal_x = -1;
    buf->font_id = i_SANS;
    buf->points = 10;
    buf->mono = 0;
    buf->lheight = i_line_height();
    buf->tpen = BLACK;
    buf->bpen = WHITE;
    buf->info = aes_edit_create();

    /* 0 the control's box (placed by the host), 1 the editor */
    tree[0].ob_type = G_IBOX;
    tree[0].ob_spec.index = 0;
    tree[0].ob_head = 1;
    tree[0].ob_tail = 1;
    tree[1].ob_type = G_EDIT;
    tree[1].ob_spec.indirect = buf->info;
    tree[1].ob_next = 0;
    tree[1].ob_head = -1;
    tree[1].ob_tail = -1;
    i_disp_reserve(buf, i_ROOM + 1);
    edit_set_format(tree, 1, i_TAB, 0);
    edit_set_font(tree, 1, buf->font_id, buf->points, buf->lheight, buf->mono);
    edit_set_colour(tree, 1, buf->tpen, buf->bpen);
    return buf;
}

/*---------------------------------------------------------------------------*/

void nae_edit_destroy(NaeEdit **buf)
{
    edit_delete((*buf)->info);
    free((*buf)->text);
    free((*buf)->disp);
    free((*buf)->rows);
    free(*buf);
    *buf = NULL;
}

/*---------------------------------------------------------------------------*/

void nae_edit_area(NaeEdit *buf, const int16_t x, const int16_t y, const int16_t width, const int16_t height)
{
    if (buf->ax != x || buf->ay != y || buf->aw != width || buf->ah != height)
    {
        int relayout = (int)(buf->multi == 1 && buf->wrap == 1 && buf->aw != width);
        buf->ax = x;
        buf->ay = y;
        buf->aw = width;
        buf->ah = height;
        if (relayout == 1)
            i_relayout(buf, 0);
        i_clamp_first(buf);
        if (buf->multi == 0)
            i_show_caret(buf);
        i_on_change(buf);
    }
}

/*---------------------------------------------------------------------------*/

void nae_edit_font(NaeEdit *buf, const char *family, const float size, const uint32_t style)
{
    int mono = 0;
    short points = (short)(size * .75f + .5f);
    if (family != NULL)
        mono = (int)(strcmp(family, "__MONOSPACE__") == 0 || i_equ_nocase(family, "Terminus") ||
                     i_equ_nocase(family, "Unifont") ||
                     i_equ_nocase(family, "Fira Code"));
    if (points < 6)
        points = 6;
    i_faces();
    buf->font_id = mono == 1 ? i_MONO : ((style & NAE_FBOLD) ? i_SANS_BOLD : i_SANS);
    buf->points = points;
    buf->mono = mono == 1 ? 1 : 0;
    if (buf->font_id == i_SANS && points == 10)
    {
        buf->lheight = i_line_height();
    }
    else
    {
        short ext[8];
        i_vfont(buf);
        vqt_extent(nae_vh, (char *)"Ag", ext);
        buf->lheight = (int16_t)(ext[5] - ext[1]);
        if (buf->lheight <= 0)
            buf->lheight = (int16_t)(points * 4 / 3 + 4);
    }
    i_relayout(buf, 0);
    i_clamp_first(buf);
    i_show_caret(buf);
    i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

void nae_edit_colors(NaeEdit *buf, const uint32_t text, const uint32_t back)
{
    buf->tpen = i_pen_of(text, BLACK);
    buf->bpen = i_pen_of(back, WHITE);
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_back_color(const NaeEdit *buf)
{
    return i_pen_color(buf->bpen);
}

/*---------------------------------------------------------------------------*/

void nae_edit_passmode(NaeEdit *buf, const int passmode)
{
    if (buf->passmode != passmode)
    {
        buf->passmode = passmode;
        i_relayout(buf, 0);
        i_show_caret(buf);
        i_on_change(buf);
    }
}

/*---------------------------------------------------------------------------*/

void nae_edit_wrap(NaeEdit *buf, const int wrap)
{
    if (buf->multi == 1 && buf->wrap != wrap)
    {
        buf->wrap = wrap;
        i_relayout(buf, 0);
        i_clamp_first(buf);
        i_on_change(buf);
    }
}

/*---------------------------------------------------------------------------*/

void nae_edit_align(NaeEdit *buf, const int align)
{
    buf->align = align;
}

/*---------------------------------------------------------------------------*/

int16_t nae_edit_line_height(const NaeEdit *buf)
{
    return buf->lheight;
}

/*---------------------------------------------------------------------------*/

void nae_edit_set_text(NaeEdit *buf, const char *text)
{
    uint32_t n = text != NULL ? (uint32_t)strlen(text) : 0;
    i_reserve(buf, n);
    memcpy(buf->text, text != NULL ? text : "", n + 1);
    buf->len = n;
    buf->caret = n;
    buf->anchor = n;
    buf->first = 0;
    buf->xoff = 0;
    buf->goal_x = -1;
    i_relayout(buf, 0);
    i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

void nae_edit_append(NaeEdit *buf, const char *text)
{
    uint32_t at, n = text != NULL ? (uint32_t)strlen(text) : 0;
    at = buf->len;
    if (n > 0)
        i_put(buf, at, text, n);
    buf->caret = buf->len;
    buf->anchor = buf->len;
    buf->goal_x = -1;
    i_relayout(buf, at);
    i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

void nae_edit_insert(NaeEdit *buf, const char *text, uint32_t *from, uint32_t *to)
{
    uint32_t f = 0, t = 0, n = text != NULL ? (uint32_t)strlen(text) : 0;
    if (n > 0)
    {
        i_type(buf, text, n, &f, &t);
    }
    else if (i_delete_sel(buf) == 1)
    {
        f = t = buf->caret;
        i_edited(buf, f);
    }
    if (from != NULL)
        *from = f;
    if (to != NULL)
        *to = t;
}

/*---------------------------------------------------------------------------*/

void nae_edit_replace(NaeEdit *buf, const uint32_t from, const uint32_t to, const char *text)
{
    uint32_t n = text != NULL ? (uint32_t)strlen(text) : 0;
    i_cut(buf, from, to - from);
    if (n > 0)
        i_put(buf, from, text, n);
    buf->caret = from + n;
    buf->anchor = buf->caret;
    i_edited(buf, from);
}

/*---------------------------------------------------------------------------*/

const char *nae_edit_text(const NaeEdit *buf)
{
    return buf->text;
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_nchars(const NaeEdit *buf)
{
    return i_chars(buf, 0, buf->len);
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_char_pos(const NaeEdit *buf, const uint32_t byte)
{
    return i_chars(buf, 0, byte);
}

/*---------------------------------------------------------------------------*/

void nae_edit_select(NaeEdit *buf, const int32_t start, const int32_t end)
{
    uint32_t nch, st, ed;
    nch = i_chars(buf, 0, buf->len);
    st = (start < 0 || (uint32_t)start > nch) ? nch : (uint32_t)start;
    ed = (end < 0 || (uint32_t)end > nch) ? nch : (uint32_t)end;
    buf->anchor = i_byte_of(buf, st);
    buf->caret = i_byte_of(buf, ed);
    buf->goal_x = -1;
    i_show_caret(buf);
    i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

void nae_edit_selection(const NaeEdit *buf, uint32_t *start, uint32_t *end)
{
    uint32_t a, b;
    i_sel(buf, &a, &b);
    if (start != NULL)
        *start = i_chars(buf, 0, a);
    if (end != NULL)
        *end = i_chars(buf, 0, b);
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_caret(const NaeEdit *buf)
{
    return i_chars(buf, 0, buf->caret);
}

/*---------------------------------------------------------------------------*/

void nae_edit_set_caret(NaeEdit *buf, const uint32_t cpos)
{
    i_move(buf, i_byte_of(buf, cpos), 0, 0);
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_rows(const NaeEdit *buf)
{
    return buf->nrows;
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_visible_rows(const NaeEdit *buf)
{
    return i_nvis(buf);
}

/*---------------------------------------------------------------------------*/

uint32_t nae_edit_first(const NaeEdit *buf)
{
    return buf->first;
}

/*---------------------------------------------------------------------------*/

void nae_edit_set_first(NaeEdit *buf, const uint32_t first)
{
    buf->first = first;
    i_clamp_first(buf);
}

/*---------------------------------------------------------------------------*/

int nae_edit_scroll(NaeEdit *buf, const int32_t rows)
{
    int32_t first;
    uint32_t before;
    if (buf->multi == 0)
        return 0;
    before = buf->first;
    first = (int32_t)buf->first + rows;
    buf->first = first < 0 ? 0 : (uint32_t)first;
    i_clamp_first(buf);
    if (buf->first != before)
    {
        i_on_change(buf);
        return 1;
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

void nae_edit_show_caret(NaeEdit *buf)
{
    if (i_show_caret(buf) == 1)
        i_on_change(buf);
}

/*---------------------------------------------------------------------------*/

int nae_edit_key(NaeEdit *buf, const EVNT *ev, const int editable, int *changed, uint32_t *ins_from, uint32_t *ins_to)
{
    uint32_t c = (uint32_t)((uint16_t)ev->key & 0xFF);
    uint32_t scan = (uint32_t)(((uint16_t)ev->key >> 8) & 0xFF);
    int shift = (int)((ev->kstate & 3) != 0);
    int ctrl = (int)((ev->kstate & 4) != 0);
    uint32_t a, b;
    *changed = 0;
    *ins_from = 0;
    *ins_to = 0;
    i_sel(buf, &a, &b);

    if (ctrl == 1)
    {
        switch (scan)
        {
        case 0x1E: /* Ctrl+A */
            buf->anchor = 0;
            i_move(buf, buf->len, 1, 0);
            return 1;
        case 0x2E: /* Ctrl+C */
            i_copy(buf);
            return 1;
        case 0x2D: /* Ctrl+X */
            *changed = nae_edit_clipboard(buf, NAE_CLIP_CUT, editable, ins_from, ins_to);
            return 1;
        case 0x2F: /* Ctrl+V */
            *changed = nae_edit_clipboard(buf, NAE_CLIP_PASTE, editable, ins_from, ins_to);
            return 1;
        default:
            break;
        }
    }

    switch (scan)
    {
    case 0x4B: /* left */
        if (a != b && shift == 0)
            i_move(buf, a, 0, 0);
        else
            i_move(buf, ctrl == 1 ? i_word_left(buf, buf->caret) : i_prev(buf, buf->caret), shift, 0);
        return 1;

    case 0x4D: /* right */
        if (a != b && shift == 0)
            i_move(buf, b, 0, 0);
        else
            i_move(buf, ctrl == 1 ? i_word_right(buf, buf->caret) : i_next(buf, buf->caret), shift, 0);
        return 1;

    case 0x48: /* up */
    case 0x50: /* down */
        if (buf->multi == 1)
            i_move(buf, i_vmove(buf, scan == 0x48 ? -1 : 1), shift, 1);
        return 1;

    case 0x49: /* page up */
    case 0x51: /* page down */
        if (buf->multi == 1)
        {
            int32_t n = (int32_t)i_nvis(buf);
            i_move(buf, i_vmove(buf, scan == 0x49 ? -n : n), shift, 1);
        }
        return 1;

    case 0x47: /* Home */
        if (ctrl == 1 || buf->multi == 0)
            i_move(buf, 0, shift, 0);
        else
            i_move(buf, buf->rows[i_row_of(buf, buf->caret)], shift, 0);
        return 1;

    case 0x4F: /* End */
        if (ctrl == 1 || buf->multi == 0)
            i_move(buf, buf->len, shift, 0);
        else
            i_move(buf, i_row_vend(buf, i_row_of(buf, buf->caret)), shift, 0);
        return 1;

    case 0x0E: /* Backspace */
        if (editable == 1)
            *changed = i_backspace(buf, ctrl);
        return 1;

    case 0x53: /* Delete */
        if (editable == 1)
            *changed = i_delete(buf, ctrl);
        return 1;

    case 0x1C: /* Return */
    case 0x72:
        if (buf->multi == 1 && editable == 1)
        {
            i_type(buf, "\n", 1, ins_from, ins_to);
            *changed = 1;
        }
        return buf->multi;

    case 0x01: /* Escape, Tab: the window's */
    case 0x0F:
        return 0;

    default:
        break;
    }

    if (c == 8 || c == 127)
    {
        if (editable == 1)
            *changed = c == 8 ? i_backspace(buf, ctrl) : i_delete(buf, ctrl);
        return 1;
    }

    if (ctrl == 0 && c >= 32)
    {
        if (editable == 1)
        {
            /* a key's character: ASCII, or Latin-1's as UTF-8 */
            char s[2];
            uint32_t n = 1;
            if (c < 0x80)
            {
                s[0] = (char)c;
            }
            else
            {
                s[0] = (char)(0xC0 | (c >> 6));
                s[1] = (char)(0x80 | (c & 0x3F));
                n = 2;
            }
            i_type(buf, s, n, ins_from, ins_to);
            *changed = 1;
        }
        return 1;
    }

    return 0;
}

/*---------------------------------------------------------------------------*/

int nae_edit_clipboard(NaeEdit *buf, const int clipboard, const int editable, uint32_t *ins_from, uint32_t *ins_to)
{
    uint32_t f = 0, t = 0;
    int changed = 0;
    switch (clipboard)
    {
    case NAE_CLIP_COPY:
        i_copy(buf);
        break;

    case NAE_CLIP_CUT:
        if (buf->passmode == 0)
        {
            i_copy(buf);
            if (editable == 1 && i_delete_sel(buf) == 1)
            {
                f = t = buf->caret;
                i_edited(buf, f);
                changed = 1;
            }
        }
        break;

    case NAE_CLIP_PASTE:
        if (editable == 1)
            changed = i_paste(buf, &f, &t);
        break;

    default:
        break;
    }

    if (ins_from != NULL)
        *ins_from = f;
    if (ins_to != NULL)
        *ins_to = t;
    return changed;
}

/*---------------------------------------------------------------------------*/

/* the button held: the selection's end follows the mouse (rows scrolled at
 * the area's top and bottom) */
static int i_OnDrag(void *data, const int16_t x, const int16_t y)
{
    NaeEdit *buf = (NaeEdit *)data;
    GRECT area;
    uint32_t pos;
    int scrolled = 0;
    i_screen_area(buf, &area);
    if (buf->multi == 1)
    {
        if (y < area.g_y && buf->first > 0)
        {
            buf->first -= 1;
            scrolled = 1;
        }
        else if (y >= area.g_y + area.g_h && buf->first + i_nvis(buf) < buf->nrows)
        {
            buf->first += 1;
            scrolled = 1;
        }
    }

    if (buf->multi == 0 && x < area.g_x && buf->xoff > 0)
        pos = i_prev(buf, buf->xoff);
    else
        pos = i_hit(buf, x, y);

    if (pos != buf->caret || scrolled == 1)
    {
        buf->caret = pos;
        i_show_caret(buf);
        i_on_change(buf);
        buf->host.redraw(buf->ctx);
    }

    return 1;
}

/*---------------------------------------------------------------------------*/

void nae_edit_press(NaeEdit *buf, const EVNT *ev)
{
    uint32_t pos;
    pos = i_hit(buf, ev->mx, ev->my);
    buf->goal_x = -1;
    if (ev->mclicks >= 2)
    {
        /* a double click: the word */
        uint32_t a = pos, b = pos;
        while (a > 0 && i_is_word(buf->text[i_prev(buf, a)]) == 1)
            a = i_prev(buf, a);
        while (b < buf->len && i_is_word(buf->text[b]) == 1)
            b = i_next(buf, b);
        buf->anchor = a;
        buf->caret = b;
    }
    else
    {
        buf->caret = pos;
        if ((ev->kstate & 3) == 0)
            buf->anchor = pos;
    }

    i_show_caret(buf);
    i_on_change(buf);
    buf->host.redraw(buf->ctx);
    if (ev->mclicks < 2)
        buf->host.track(i_OnDrag, buf);
}

/*---------------------------------------------------------------------------*/

/* the editor's buffer: the part that shows; *off the cursor's place in it,
 * *shown if its row shows */
static void i_display(NaeEdit *buf, uint32_t *off, int *shown)
{
    char tmp[i_ROOM];
    *off = 0;
    *shown = 0;
    if (buf->multi == 0)
    {
        uint32_t n;
        i_disp_reserve(buf, i_ROOM + 1);
        n = i_disp(buf, buf->xoff, buf->len, buf->disp, i_ROOM);
        if (buf->caret >= buf->xoff)
        {
            uint32_t o = i_disp(buf, buf->xoff, buf->caret, tmp, i_ROOM);
            *off = o < n ? o : n;
            *shown = 1;
        }
    }
    else
    {
        uint32_t nvis = i_nvis(buf), v, k = 0;
        uint32_t crow = i_row_of(buf, buf->caret);
        i_disp_reserve(buf, nvis * (i_ROOM + 1) + 1);
        buf->disp[0] = '\0';
        for (v = 0; v < nvis; ++v)
        {
            uint32_t r = buf->first + v, rs, re, n;
            if (r >= buf->nrows)
                break;
            if (v > 0)
                buf->disp[k++] = '\n';
            rs = buf->rows[r];
            re = i_row_end(buf, r);
            n = i_disp(buf, rs, re, buf->disp + k, i_ROOM);
            if (r == crow)
            {
                uint32_t o = i_disp(buf, rs, buf->caret, tmp, i_ROOM);
                *off = k + (o < n ? o : n);
                *shown = 1;
            }
            k += n;
        }
        buf->disp[k] = '\0';
    }
}

/*---------------------------------------------------------------------------*/

static void i_sel_text(const NaeEdit *buf, const char *s, const int16_t x, const int16_t y, const short pen, const GRECT *clip)
{
    short vh = nae_vh;
    short pxy[4];
    pxy[0] = clip->g_x;
    pxy[1] = clip->g_y;
    pxy[2] = (short)(clip->g_x + clip->g_w - 1);
    pxy[3] = (short)(clip->g_y + clip->g_h - 1);
    i_vfont(buf);
    vs_clip(vh, 1, pxy);
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, pen);
    v_gtext(vh, x, y, (char *)s);
    vswr_mode(vh, MD_REPLACE);
    vs_clip(vh, 0, pxy);
}

/*---------------------------------------------------------------------------*/

/* a row's part of the selection: the theme's selection over the editor's
 * text, the text again in its colour (the line's end a little box) */
static void i_sel_row(const NaeEdit *buf, const uint32_t rs, const uint32_t re, const uint32_t a, const uint32_t b, const int16_t tx, const int16_t ty, const GRECT *clip)
{
    uint32_t s = a > rs ? a : rs;
    uint32_t e = b < re ? b : re;
    int eol = (int)(buf->multi == 1 && b > re && re < buf->len && buf->text[re] == '\n' && a <= re);
    GRECT r, c;
    int16_t x1, x2;
    if (s > e || (s == e && eol == 0))
        return;
    x1 = (int16_t)(tx + i_width(buf, rs, s));
    x2 = (int16_t)(tx + i_width(buf, rs, e) + (eol == 1 ? 4 : 0));
    r.g_x = x1;
    r.g_y = ty;
    r.g_w = (short)(x2 - x1);
    r.g_h = buf->lheight;
    if (i_intersect(&r, clip, &c) == 0)
        return;
    bar(c.g_x, c.g_y, c.g_w, c.g_h, LOOK_PEN(TC_SELECTED));
    if (e > s)
    {
        char str[i_ROOM];
        i_disp(buf, rs, e, str, i_ROOM);
        i_sel_text(buf, str, tx, ty, LOOK_PEN(TC_SELECTED_TEXT), &c);
    }
}

/*---------------------------------------------------------------------------*/

void nae_edit_draw(NaeEdit *buf, const GRECT *clip, const int caret, const int selection, const int enabled)
{
    GRECT area, c, g;
    OBJECT *tree = NULL;
    uint32_t off = 0, a, b;
    int shown = 0;
    i_screen_area(buf, &area);
    if (i_intersect(&area, clip, &c) == 0)
        return;

    bar(c.g_x, c.g_y, c.g_w, c.g_h, buf->bpen);
    i_display(buf, &off, &shown);
    i_geom(buf, &g);
    i_sel(buf, &a, &b);

    /* the editor object at its place in the control's tree */
    tree = buf->tree;
    buf->host.place(buf->ctx);
    tree[1].ob_x = (short)(g.g_x - tree[0].ob_x);
    tree[1].ob_y = (short)(g.g_y - tree[0].ob_y);
    tree[1].ob_width = g.g_w;
    tree[1].ob_height = g.g_h;
    edit_set_buf(tree, 1, buf->disp, (long)buf->dcap);
    edit_set_format(tree, 1, i_TAB, 0);
    edit_set_font(tree, 1, buf->font_id, buf->points, buf->lheight, buf->mono);
    edit_set_colour(tree, 1, enabled == 1 ? buf->tpen : LBLACK, buf->bpen);
    if (caret == 1 && shown == 1 && (a == b || selection == 0))
    {
        edit_open(tree, 1);
        edit_set_cursor(tree, 1, buf->disp + off);
    }
    else
    {
        edit_close(tree, 1);
    }

    objc_draw(tree, 1, 0, c.g_x, c.g_y, c.g_w, c.g_h);

    if (selection == 1 && a < b)
    {
        int16_t tx = (int16_t)(g.g_x + 2);
        if (buf->multi == 0)
        {
            i_sel_row(buf, buf->xoff, buf->len, a, b, tx, g.g_y, &c);
        }
        else
        {
            uint32_t nvis = i_nvis(buf), v;
            for (v = 0; v < nvis; ++v)
            {
                uint32_t r = buf->first + v;
                if (r >= buf->nrows)
                    break;
                i_sel_row(buf, buf->rows[r], i_row_end(buf, r), a, b, tx, (int16_t)(g.g_y + (int16_t)v * buf->lheight), &c);
            }
        }
    }
}

static short i_line_height(void)
{
    static short h = 0;
    if (h <= 0) {
        short ext[8], cw, ch, bw, bh, ha, va;
        look_open();
        i_faces();
        vst_font(nae_vh, i_SANS);
        vst_point(nae_vh, 10, &cw, &ch, &bw, &bh);
        vst_effects(nae_vh, 0);
        vst_alignment(nae_vh, 0, 5, &ha, &va);
        vqt_extent(nae_vh, (char *)"Ag", ext);
        h = (short)(ext[5] - ext[1]);
        if (h <= 0)
            h = 16;
    }
    return h;
}
