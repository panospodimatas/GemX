/* history.c - NetsurfWPE's local history window: the page's back and forward list (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NetSurf's local history (the toolbar's History button) draws the core's history tree of a browser
 * window, with thumbnails.  WebKit keeps a list instead (back, current, forward); this draws it in the
 * front end's same window, through its core window calls (desktop/local_history.h, the program's here as
 * browser_window_* are): one row per page, its title, the current one marked; a click goes there.
 */
#include <stdlib.h>
#include <string.h>

#include "utils/errors.h"
#include "utils/nsurl.h"
#include "netsurf/browser_window.h"
#include "netsurf/core_window.h"
#include "netsurf/plotters.h"
#include "netsurf/plot_style.h"
#include "netsurf/mouse.h"
#include "netsurf/keypress.h"
#include "desktop/local_history.h"

#include "nswpe.h"
#include "gtk/local_history.h"

#define ROW     22                      /* a row's height, in pixels */
#define WIDTH   420
#define PAD     8

struct local_history_session {
    struct core_window_callback_table *cw_t;
    void *cw;
    struct browser_window *bw;
    GList *items;                       /* WebKitBackForwardListItem, oldest first */
    WebKitBackForwardListItem *current;
};

static void refresh(struct local_history_session *s)
{
    WebKitBackForwardList *l;
    GList *back, *fwd;

    g_list_free_full(s->items, g_object_unref);
    s->items = NULL;
    s->current = NULL;
    if (s->bw && nswpe_view(s->bw)) {
        l = webkit_web_view_get_back_forward_list(nswpe_view(s->bw));
        back = webkit_back_forward_list_get_back_list(l);       /* nearest first */
        fwd = webkit_back_forward_list_get_forward_list(l);     /* nearest first */
        for (GList *i = back; i; i = i->next)
            s->items = g_list_prepend(s->items, g_object_ref(i->data));
        s->current = webkit_back_forward_list_get_current_item(l);
        if (s->current)
            s->items = g_list_append(s->items, g_object_ref(s->current));
        for (GList *i = fwd; i; i = i->next)
            s->items = g_list_append(s->items, g_object_ref(i->data));
        g_list_free(back);
        g_list_free(fwd);
    }
    if (s->cw_t) {
        struct rect r = { 0, 0, WIDTH, ROW * (int)MAX(1, g_list_length(s->items)) };
        s->cw_t->update_size(s->cw, WIDTH, r.y1);
        s->cw_t->invalidate(s->cw, &r);
    }
}

nserror local_history_init(struct core_window_callback_table *cw_t, void *core_window_handle, struct browser_window *bw,
                           struct local_history_session **session)
{
    struct local_history_session *s = calloc(1, sizeof(*s));
    if (!s)
        return NSERROR_NOMEM;
    s->cw_t = cw_t;
    s->cw = core_window_handle;
    s->bw = bw;
    *session = s;
    refresh(s);
    return NSERROR_OK;
}

nserror local_history_fini(struct local_history_session *session)
{
    if (session) {
        g_list_free_full(session->items, g_object_unref);
        free(session);
    }
    return NSERROR_OK;
}

nserror local_history_set(struct local_history_session *session, struct browser_window *bw)
{
    session->bw = bw;
    refresh(session);
    return NSERROR_OK;
}

nserror local_history_get_size(struct local_history_session *session, int *width, int *height)
{
    *width = WIDTH;
    *height = ROW * (int)MAX(1, g_list_length(session->items));
    return NSERROR_OK;
}

nserror local_history_redraw(struct local_history_session *session, int x, int y, struct rect *clip,
                             const struct redraw_context *ctx)
{
    plot_style_t back = { .fill_type = PLOT_OP_TYPE_SOLID, .fill_colour = 0xFFFFFF };
    plot_style_t mark = { .fill_type = PLOT_OP_TYPE_SOLID, .fill_colour = 0xF0D8B8 };  /* 0xBBGGRR */
    plot_font_style_t font = { .family = PLOT_FONT_FAMILY_SANS_SERIF, .size = 10 * PLOT_STYLE_SCALE,
                               .weight = 400, .flags = FONTF_NONE, .background = 0xFFFFFF, .foreground = 0x000000 };
    struct rect r;
    int row = 0;

    ctx->plot->rectangle(ctx, &back, clip);
    for (GList *i = session->items; i; i = i->next, row++) {
        WebKitBackForwardListItem *it = i->data;
        const char *t = webkit_back_forward_list_item_get_title(it);
        if (!t || !*t)
            t = webkit_back_forward_list_item_get_uri(it);
        r.x0 = x;
        r.y0 = y + row * ROW;
        r.x1 = x + WIDTH;
        r.y1 = r.y0 + ROW;
        if (r.y1 < clip->y0 || r.y0 > clip->y1)
            continue;
        if (it == session->current) {
            ctx->plot->rectangle(ctx, &mark, &r);
            font.background = mark.fill_colour;
            font.weight = 700;
        } else {
            font.background = back.fill_colour;
            font.weight = 400;
        }
        ctx->plot->text(ctx, &font, x + PAD, r.y0 + ROW - 6, t, strlen(t));
    }
    return NSERROR_OK;
}

static WebKitBackForwardListItem *item_at(struct local_history_session *s, int y)
{
    return y < 0 ? NULL : g_list_nth_data(s->items, (guint)(y / ROW));
}

nserror local_history_mouse_action(struct local_history_session *session, enum browser_mouse_state mouse, int x, int y)
{
    WebKitBackForwardListItem *it;

    (void)x;
    if (!(mouse & (BROWSER_MOUSE_CLICK_1 | BROWSER_MOUSE_CLICK_2)) || !session->bw)
        return NSERROR_OK;
    it = item_at(session, y);
    if (it && it != session->current)
        webkit_web_view_go_to_back_forward_list_item(nswpe_view(session->bw), it);
    nsgtk_local_history_hide();
    return NSERROR_OK;
}

bool local_history_keypress(struct local_history_session *session, uint32_t key)
{
    (void)session;
    if (key == NS_KEY_ESCAPE) {
        nsgtk_local_history_hide();
        return true;
    }
    return false;
}

nserror local_history_get_url(struct local_history_session *session, int x, int y, struct nsurl **url_out)
{
    WebKitBackForwardListItem *it = item_at(session, y);
    (void)x;
    if (!it)
        return NSERROR_NOT_FOUND;
    return nsurl_create(webkit_back_forward_list_item_get_uri(it), url_out);
}

nserror local_history_scroll_to_cursor(struct local_history_session *session)
{
    (void)session;
    return NSERROR_OK;
}
