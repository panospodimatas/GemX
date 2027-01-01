/* GemX -- a window's frame: its parts' places (G5e, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG draws the frames and finds what a click is on; AES.SLB's
 * wind_calc answers from the same sums.  A part is a box of the AES's
 * cell and 3 more pixels -- 19 square -- its lines shared with its
 * neighbours': the title bar (the closer, the name, the fuller), the info
 * line, the right bar (an arrow up, the track, an arrow down), the bottom
 * bar (left, the track, right), the sizer in the corner; 1 pixel of frame
 * round it all.  Kinds are GEM's.
 */
#ifndef WFRAME_H
#define WFRAME_H

#include <stdint.h>

#define WF_BOX          19                  /* a part: the 16-pixel cell and 3 */
#define WF_STEP         (WF_BOX - 1)        /* each part's line shared */
#define WF_MENU_H       19                  /* the menu bar, above the desktop */

#define WK_NAME         0x0001
#define WK_CLOSER       0x0002
#define WK_FULLER       0x0004
#define WK_MOVER        0x0008
#define WK_INFO         0x0010
#define WK_SIZER        0x0020
#define WK_UPARROW      0x0040
#define WK_DNARROW      0x0080
#define WK_VSLIDE       0x0100
#define WK_LFARROW      0x0200
#define WK_RTARROW      0x0400
#define WK_HSLIDE       0x0800

struct wrect {
    int16_t x, y, w, h;
};

static inline int wf_title(int kind)
{
    return (kind & (WK_NAME | WK_CLOSER | WK_FULLER | WK_MOVER)) != 0;
}

static inline int wf_hbar(int kind)
{
    return (kind & (WK_LFARROW | WK_RTARROW | WK_HSLIDE)) != 0;
}

/* the right bar: its arrows or track, or the sizer alone with no bottom bar */
static inline int wf_vbar(int kind)
{
    return (kind & (WK_UPARROW | WK_DNARROW | WK_VSLIDE)) || ((kind & WK_SIZER) && !wf_hbar(kind));
}

static inline int wf_top(int kind)
{
    return (wf_title(kind) ? WF_STEP : 0) + ((kind & WK_INFO) ? WF_STEP : 0);
}

/* wind_calc: 0 (WC_BORDER) the frame round a work area; 1 (WC_WORK) the
 * work area in a frame */
static inline struct wrect wf_calc(int type, int kind, struct wrect r)
{
    int t = wf_top(kind), right = wf_vbar(kind) ? WF_STEP : 0, bottom = wf_hbar(kind) ? WF_STEP : 0;
    if (type == 0)
        return (struct wrect){ (int16_t)(r.x - 1), (int16_t)(r.y - 1 - t), (int16_t)(r.w + 2 + right),
                               (int16_t)(r.h + 2 + t + bottom) };
    return (struct wrect){ (int16_t)(r.x + 1), (int16_t)(r.y + 1 + t), (int16_t)(r.w - 2 - right),
                           (int16_t)(r.h - 2 - t - bottom) };
}

/* The parts, as a click finds them */
enum wf_part {
    WP_NONE, WP_WORK, WP_CLOSER, WP_NAME, WP_FULLER, WP_INFO, WP_UP, WP_VTRACK, WP_DOWN,
    WP_LEFT, WP_HTRACK, WP_RIGHT, WP_SIZER, WP_FRAME
};

/* each part's box, from the frame b; w==0 where the kind has none */
struct wf_parts {
    struct wrect closer, name, fuller, info, up, vtrack, down, left, htrack, right, sizer, work;
    struct wrect line;                      /* the line over a status bar (WF_STATUSBAR), in the work area */
};

static inline struct wf_parts wf_layout(int kind, struct wrect b)
{
    struct wf_parts p = { 0 };
    int x0 = b.x, y0 = b.y, x1 = b.x + b.w - 1, y1 = b.y + b.h - 1;    /* the frame's own lines */
    int y = y0;
    if (wf_title(kind)) {
        int l = x0, r = x1;
        if (kind & WK_CLOSER) {
            p.closer = (struct wrect){ (int16_t)l, (int16_t)y, WF_BOX, WF_BOX };
            l += WF_STEP;
        }
        if (kind & WK_FULLER) {
            p.fuller = (struct wrect){ (int16_t)(r - WF_STEP), (int16_t)y, WF_BOX, WF_BOX };
            r -= WF_STEP;
        }
        p.name = (struct wrect){ (int16_t)l, (int16_t)y, (int16_t)(r - l + 1), WF_BOX };
        y += WF_STEP;
    }
    if (kind & WK_INFO) {
        p.info = (struct wrect){ (int16_t)x0, (int16_t)y, (int16_t)(x1 - x0 + 1), WF_BOX };
        y += WF_STEP;
    }
    int vb = wf_vbar(kind), hb = wf_hbar(kind);
    int vx = x1 - WF_STEP, hy = y1 - WF_STEP;                  /* the bars' outer boxes' left and top */
    int vend = hb ? hy : y1;                                   /* the right bar's last line */
    int hend = vb ? vx : x1;
    if (vb) {
        int t = y;
        int bottom = vend;
        if ((kind & WK_SIZER) && !hb) {                        /* the sizer at the right bar's foot */
            p.sizer = (struct wrect){ (int16_t)vx, (int16_t)(y1 - WF_STEP), WF_BOX, WF_BOX };
            bottom = y1 - WF_STEP;
        }
        if (kind & WK_UPARROW) {
            p.up = (struct wrect){ (int16_t)vx, (int16_t)t, WF_BOX, WF_BOX };
            t += WF_STEP;
        }
        if (kind & WK_DNARROW) {
            p.down = (struct wrect){ (int16_t)vx, (int16_t)(bottom - WF_STEP), WF_BOX, WF_BOX };
            bottom -= WF_STEP;
        }
        p.vtrack = (struct wrect){ (int16_t)vx, (int16_t)t, WF_BOX, (int16_t)(bottom - t + 1) };
    }
    if (hb) {
        int l = x0, right = hend;
        if (kind & WK_SIZER) {                                 /* the corner */
            p.sizer = (struct wrect){ (int16_t)(x1 - WF_STEP), (int16_t)hy, WF_BOX, WF_BOX };
            right = x1 - WF_STEP;
        }
        if (kind & WK_LFARROW) {
            p.left = (struct wrect){ (int16_t)l, (int16_t)hy, WF_BOX, WF_BOX };
            l += WF_STEP;
        }
        if (kind & WK_RTARROW) {
            p.right = (struct wrect){ (int16_t)(right - WF_STEP), (int16_t)hy, WF_BOX, WF_BOX };
            right -= WF_STEP;
        }
        p.htrack = (struct wrect){ (int16_t)l, (int16_t)hy, (int16_t)(right - l + 1), WF_BOX };
    }
    p.work = wf_calc(1, kind, b);
    return p;
}

static inline int wf_in(struct wrect r, int x, int y)
{
    return r.w > 0 && r.h > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

/* WF_STATUSBAR: a window whose last bar rows are the program's status bar.  Its work area is all of the frame below
 * the title and the info line, the bars lie in it: the bottom bar across the window, over the status bar and sharing
 * its first row (p.line, the frame's); the right bar from the title to the bottom bar, or to that row; the sizer at
 * the status bar's right end, as high as it is.  What has no room is left out: the right bar, then the bottom one */
static inline struct wf_parts wf_layout_status(int kind, struct wrect b, int bar)
{
    const int title = WK_NAME | WK_CLOSER | WK_FULLER | WK_MOVER | WK_INFO;
    struct wf_parts p = wf_layout(kind & title, b);
    int x0 = b.x, x1 = b.x + b.w - 1, y1 = b.y + b.h - 1, y = p.work.y - 1;    /* the frame's lines; the title's last */
    if (p.work.w <= 0 || p.work.h <= 0)
        return p;
    if (bar > p.work.h)
        bar = p.work.h;
    int foot = y1 - bar, vx = x1 - WF_STEP, wide = b.w > 2 * WF_BOX;
    p.line = (struct wrect){ p.work.x, (int16_t)foot, p.work.w, 1 };
    if ((kind & WK_SIZER) && wide)
        p.sizer = (struct wrect){ (int16_t)vx, (int16_t)foot, WF_BOX, (int16_t)(bar + 1) };
    int across = ((kind & WK_LFARROW) != 0) + ((kind & WK_RTARROW) != 0) + 1;
    int hb = wf_hbar(kind) && foot - WF_STEP >= y && x1 - x0 >= across * WF_STEP;
    int end = hb ? foot - WF_STEP : foot;                      /* the right bar's last line */
    int down = ((kind & WK_UPARROW) != 0) + ((kind & WK_DNARROW) != 0) + 1;
    if ((kind & (WK_UPARROW | WK_DNARROW | WK_VSLIDE)) && wide && end - y >= down * WF_STEP) {
        int t = y, bottom = end;
        if (kind & WK_UPARROW) {
            p.up = (struct wrect){ (int16_t)vx, (int16_t)t, WF_BOX, WF_BOX };
            t += WF_STEP;
        }
        if (kind & WK_DNARROW) {
            p.down = (struct wrect){ (int16_t)vx, (int16_t)(bottom - WF_STEP), WF_BOX, WF_BOX };
            bottom -= WF_STEP;
        }
        p.vtrack = (struct wrect){ (int16_t)vx, (int16_t)t, WF_BOX, (int16_t)(bottom - t + 1) };
    }
    if (hb) {
        int l = x0, right = x1;
        if (kind & WK_LFARROW) {
            p.left = (struct wrect){ (int16_t)l, (int16_t)end, WF_BOX, WF_BOX };
            l += WF_STEP;
        }
        if (kind & WK_RTARROW) {
            p.right = (struct wrect){ (int16_t)(right - WF_STEP), (int16_t)end, WF_BOX, WF_BOX };
            right -= WF_STEP;
        }
        p.htrack = (struct wrect){ (int16_t)l, (int16_t)end, (int16_t)(right - l + 1), WF_BOX };
    }
    return p;
}

/* The frame's parts that lie in the work area (a status bar's window), out: how many */
static inline int wf_holes(const struct wf_parts *p, struct wrect out[8])
{
    if (p->line.w <= 0)
        return 0;
    const struct wrect r[8] = { p->line, p->sizer, p->up, p->vtrack, p->down, p->left, p->htrack, p->right };
    int n = 0;
    for (int k = 0; k < 8; k++)
        if (r[k].w > 0 && r[k].h > 0)
            out[n++] = r[k];
    return n;
}

/* x, y in the work area, on none of the frame's parts: the program's */
static inline int wf_in_work(const struct wf_parts *p, int x, int y)
{
    struct wrect r[8];
    int n = wf_holes(p, r);
    for (int k = 0; k < n; k++)
        if (wf_in(r[k], x, y))
            return 0;
    return wf_in(p->work, x, y);
}

/* A slider in a track: its place (0-1000) and size (1-1000, -1 a box's)
 * to its box in the track, along v (1) or h (0). */
static inline struct wrect wf_slider(struct wrect track, int v, int pos, int size)
{
    int len = v ? track.h : track.w;
    int s = size < 0 ? WF_BOX : len * (size > 1000 ? 1000 : size) / 1000;
    if (s < WF_BOX)
        s = WF_BOX;
    if (s > len)
        s = len;
    int at = (len - s) * (pos < 0 ? 0 : pos > 1000 ? 1000 : pos) / 1000;
    if (v)
        return (struct wrect){ track.x, (int16_t)(track.y + at), track.w, (int16_t)s };
    return (struct wrect){ (int16_t)(track.x + at), track.y, (int16_t)s, track.h };
}

#endif
