/*
 * NAppGUI's draw2d on GEM (G13, design.md D64): text laid out without
 * Pango.  A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: textlay.c
 *
 * What GTK's PangoLayout did for draw2d: a text's lines -- broken at its
 * newlines, and at spaces (or anywhere in a word too long) to fit a width
 * when there is one and no ellipsis -- each as wide as cairo's scaled font
 * advances it, a line's height the font's ascent and descent; drawn
 * aligned in the layout's width, cut with an ellipsis when asked, an
 * underline or a stroke through it as the font's style says.  Left to
 * right only (D64: complex scripts later).
 */

#include "textlay.inl"
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <string.h>

typedef struct _line_t Line;

struct _line_t
{
    uint32_t start;
    uint32_t len;
    real32_t width;
};

/*---------------------------------------------------------------------------*/

real32_t _textlay_width(const OSFont *font, const char_t *text, const uint32_t nbytes)
{
    char_t buf[256];
    char_t *s = buf;
    cairo_text_extents_t te;
    cassert_no_null(font);
    if (nbytes == 0)
        return 0;
    if (nbytes >= sizeof(buf))
        s = cast(bmem_malloc(nbytes + 1), char_t);
    memcpy(s, text, nbytes);
    s[nbytes] = 0;
    cairo_scaled_font_text_extents(font->scaled, cast_const(s, char), &te);
    if (s != buf)
        bmem_free(cast(s, byte_t));
    return (real32_t)te.x_advance;
}

/*---------------------------------------------------------------------------*/

static uint32_t i_utf8_len(const char_t *s)
{
    unsigned char c = (unsigned char)*s;
    if (c < 0xC0)
        return 1;
    if (c < 0xE0)
        return 2;
    if (c < 0xF0)
        return 3;
    return 4;
}

/*---------------------------------------------------------------------------*/

static void i_add(Line **lines, uint32_t *n, uint32_t *cap, const uint32_t start, const uint32_t len, const real32_t width)
{
    if (*n == *cap)
    {
        uint32_t ncap = *cap ? *cap * 2 : 16;
        Line *nl = cast(bmem_malloc(ncap * sizeof(Line)), Line);
        if (*lines != NULL)
        {
            memcpy(nl, *lines, *n * sizeof(Line));
            bmem_free(cast(*lines, byte_t));
        }
        *lines = nl;
        *cap = ncap;
    }
    (*lines)[*n].start = start;
    (*lines)[*n].len = len;
    (*lines)[*n].width = width;
    *n += 1;
}

/*---------------------------------------------------------------------------*/

/* The lines; wrap: the width to wrap at (< 0 none), in the font's units */
static Line *i_lines(const OSFont *font, const char_t *text, const real32_t wrap, uint32_t *nlines)
{
    Line *lines = NULL;
    uint32_t n = 0, cap = 0;
    uint32_t i = 0, total = (uint32_t)strlen(text);
    while (i <= total)
    {
        uint32_t end = i;
        while (end < total && text[end] != '\n')
            end++;
        if (wrap <= 0)
        {
            i_add(&lines, &n, &cap, i, end - i, _textlay_width(font, text + i, end - i));
        }
        else
        {
            /* the paragraph i..end in lines no wider than wrap */
            uint32_t ls = i;
            while (ls < end || ls == i)
            {
                uint32_t last_fit = ls, k = ls;
                real32_t fit_w = 0;
                while (k < end)
                {
                    uint32_t we = k;
                    real32_t w;
                    while (we < end && text[we] == ' ')
                        we++;
                    while (we < end && text[we] != ' ')
                        we += i_utf8_len(text + we);
                    w = _textlay_width(font, text + ls, we - ls);
                    if (w > wrap && last_fit > ls)
                        break;
                    if (w > wrap)
                    {
                        /* a word wider than the line: as many characters as fit, one at least */
                        uint32_t c = ls;
                        last_fit = ls + i_utf8_len(text + ls);
                        while (c < we)
                        {
                            uint32_t nc = c + i_utf8_len(text + c);
                            if (_textlay_width(font, text + ls, nc - ls) > wrap && c > ls)
                                break;
                            last_fit = nc;
                            c = nc;
                        }
                        fit_w = _textlay_width(font, text + ls, last_fit - ls);
                        break;
                    }
                    last_fit = we;
                    fit_w = w;
                    k = we;
                }
                if (last_fit == ls && ls < end)
                {
                    last_fit = end;
                    fit_w = _textlay_width(font, text + ls, end - ls);
                }
                {
                    /* the line without its trailing spaces */
                    uint32_t le = last_fit;
                    while (le > ls && text[le - 1] == ' ')
                        le--;
                    if (le != last_fit)
                        fit_w = _textlay_width(font, text + ls, le - ls);
                    i_add(&lines, &n, &cap, ls, le - ls, fit_w);
                }
                ls = last_fit;
                while (ls < end && text[ls] == ' ')
                    ls++;
                if (ls >= end)
                    break;
            }
        }
        i = end + 1;
    }
    *nlines = n;
    return lines;
}

/*---------------------------------------------------------------------------*/

void _textlay_extents(const OSFont *font, const char_t *text, const real32_t xscale, const real32_t refwidth, real32_t *width, real32_t *height)
{
    uint32_t n = 0, i;
    real32_t w = 0;
    Line *lines = NULL;
    cassert_no_null(font);
    cassert_no_null(text);
    lines = i_lines(font, text, refwidth < 0 ? -1 : refwidth / xscale, &n);
    for (i = 0; i < n; ++i)
    {
        if (lines[i].width > w)
            w = lines[i].width;
    }
    if (lines != NULL)
        bmem_free(cast(lines, byte_t));
    ptr_assign(width, (real32_t)(uint32_t)(w * xscale + .999f));
    ptr_assign(height, (real32_t)n * font->height);
}

/*---------------------------------------------------------------------------*/

/* text[0..len) cut with an ellipsis to fit max, into buf */
static void i_ellipsize(const OSFont *font, const char_t *text, const uint32_t len, const real32_t max, const ellipsis_t ellipsis, char_t *buf, const uint32_t size)
{
    static const char_t *ELLIP = "\xE2\x80\xA6";
    uint32_t keep_l = len, keep_r = 0;
    for (;;)
    {
        uint32_t o = 0;
        if (ellipsis == ekELLIPEND)
        {
            memcpy(buf, text, keep_l);
            o = keep_l;
            memcpy(buf + o, ELLIP, 3);
            o += 3;
        }
        else if (ellipsis == ekELLIPBEGIN)
        {
            memcpy(buf, ELLIP, 3);
            o = 3;
            memcpy(buf + o, text + len - keep_r, keep_r);
            o += keep_r;
        }
        else
        {
            memcpy(buf, text, keep_l);
            o = keep_l;
            memcpy(buf + o, ELLIP, 3);
            o += 3;
            memcpy(buf + o, text + len - keep_r, keep_r);
            o += keep_r;
        }
        buf[o] = 0;
        if (_textlay_width(font, buf, o) <= max || (keep_l == 0 && keep_r == 0))
            return;
        /* one character fewer, from the end (or the start, or the middle) */
        if (ellipsis == ekELLIPEND)
        {
            while (keep_l > 0 && ((unsigned char)text[keep_l - 1] & 0xC0) == 0x80)
                keep_l--;
            if (keep_l > 0)
                keep_l--;
        }
        else if (ellipsis == ekELLIPBEGIN)
        {
            if (keep_r == 0 && keep_l == len)
            {
                keep_l = 0;
                keep_r = len;
            }
            if (keep_r > 0)
            {
                keep_r--;
                while (keep_r > 0 && ((unsigned char)text[len - keep_r] & 0xC0) == 0x80)
                    keep_r--;
            }
        }
        else
        {
            if (keep_r == 0 && keep_l == len)
            {
                keep_l = len / 2;
                keep_r = len - keep_l;
            }
            if (keep_l >= keep_r && keep_l > 0)
            {
                while (keep_l > 0 && ((unsigned char)text[keep_l - 1] & 0xC0) == 0x80)
                    keep_l--;
                if (keep_l > 0)
                    keep_l--;
            }
            else if (keep_r > 0)
            {
                keep_r--;
                while (keep_r > 0 && ((unsigned char)text[len - keep_r] & 0xC0) == 0x80)
                    keep_r--;
            }
        }
        if (keep_l + keep_r + 4 > size)
            return;
    }
}

/*---------------------------------------------------------------------------*/

void _textlay_draw(cairo_t *cairo, const OSFont *font, const char_t *text, const double x, const double y, const real32_t xscale, const real32_t width, const align_t intalign, const ellipsis_t ellipsis, const bool_t path)
{
    bool_t cut = (bool_t)(width >= 0 && ellipsis != ekELLIPNONE && ellipsis != ekELLIPMLINE);
    real32_t lwidth = width >= 0 ? width / xscale : -1;
    uint32_t n = 0, i;
    real32_t maxw = 0;
    Line *lines = NULL;
    cassert_no_null(font);
    lines = i_lines(font, text, cut ? -1 : lwidth, &n);
    for (i = 0; i < n; ++i)
    {
        if (lines[i].width > maxw)
            maxw = lines[i].width;
    }
    if (lwidth < 0)
        lwidth = maxw;
    cairo_set_scaled_font(cairo, font->scaled);
    for (i = 0; i < n; ++i)
    {
        char_t buf[1024];
        const char_t *s = text + lines[i].start;
        uint32_t len = lines[i].len;
        real32_t lw = lines[i].width;
        double lx = x, ly = y + (double)((real32_t)i * font->height + font->ascent);
        if (len >= sizeof(buf) - 8)
            len = sizeof(buf) - 8;
        if (cut == TRUE && lw > lwidth)
        {
            i_ellipsize(font, s, len, lwidth, ellipsis, buf, sizeof(buf));
            lw = _textlay_width(font, buf, (uint32_t)strlen(buf));
        }
        else
        {
            memcpy(buf, s, len);
            buf[len] = 0;
        }
        if (intalign == ekCENTER)
            lx += (double)((lwidth - lw) / 2);
        else if (intalign == ekRIGHT)
            lx += (double)(lwidth - lw);
        cairo_move_to(cairo, lx, ly);
        if (path == TRUE)
            cairo_text_path(cairo, cast_const(buf, char));
        else
            cairo_show_text(cairo, cast_const(buf, char));
        if (path == FALSE && (font->style & (ekFUNDERLINE | ekFSTRIKEOUT)) != 0)
        {
            double t = font->size / 14. < 1. ? 1. : font->size / 14.;
            if (font->style & ekFUNDERLINE)
                cairo_rectangle(cairo, lx, ly + (double)font->descent / 2, (double)lw, t);
            if (font->style & ekFSTRIKEOUT)
                cairo_rectangle(cairo, lx, ly - (double)font->ascent * .3, (double)lw, t);
            cairo_fill(cairo);
        }
    }
    if (lines != NULL)
        bmem_free(cast(lines, byte_t));
}
