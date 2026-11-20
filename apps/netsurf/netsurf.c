/*
 * netsurf.c - NETSURF.PRG, the web browser: NetSurf's engine (NETSURF.SLB) in a NAppGUI window
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The bare-metal edition's (apps/netsurf), GemX's NetSurf since 2026-11-17: /Applications/NetSurf.gbx/NetSurf.prg over
 * NAppGUI on the AES, its engine libnsembed.so.0 (recipes/netsurf/embed), in place of NetSurf's GTK 3 front
 * end.  Its first page may be a path from the root ("/home/name/page.html"), as its file selector's choice.
 *
 * The window: a row of buttons (back, forward, reload, stop, home) and
 * the address field, the page (a NAppGUI view NETSURF.SLB draws in
 * with cairo, nsembed.h) and the status line.  Its menus: NetSurf
 * (the program's name first, as every GemX program's), Navigate.
 * The engine's timers and fetches run in the program's update, every
 * 20 ms (osmain_sync).  The page it opens first is its argument -- an
 * address or a GEMDOS name -- else about:welcome.  With NAPPGUI_TRACE
 * in the environment it says on its standard output what it showed
 * ("NETSURF: shown <address> \"<title>\""), for a gate (tests/qemu/ns64.py).
 * Its own words -- the menus', the buttons' -- are NAppGUI's resources
 * (res/res_netsurf: English, the default; GemX's other languages po/LL.po),
 * in the person's language, chosen again at once (AP_LANG).
 */

#include <nappgui.h>
#include <osapp/osmain.h>
#include <draw2d/dctxh.h>
#include <cairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netsurf/nsembed.h>
#include "nsembed_nap.h"
#include "res_netsurf.h"

/* scrap.c: GEM's scrap */
char *ns_clip_get(void *data, size_t *len);
void ns_clip_put(void *data, const char *text, size_t len);

#define HOME "about:welcome"
#define LINE 40                 /* a wheel's notch or an arrow key, in pixels */

typedef struct _app_t App;

struct _app_t {
    Window *window;
    Menu *menu;
    View *view;
    Edit *address;
    Label *status;
    Cell *back, *forward, *stop;   /* the buttons' cells: enabled or not */
    nsembed *ns;
    bool_t due;                 /* the view to be drawn again */
    bool_t busy;
    bool_t trace;
    int shown[3];               /* the buttons' states as last set: back, forward, stop */
    int width, height;          /* the page's whole size, the scroll bars' range */
    char title[256];
    char asked[1024];           /* the address last taken from the field */
};

static App *i_APP;

static void i_trace(App *app, const char *what)
{
    if (app->trace) {
        printf("NETSURF: %s\n", what);
        fflush(stdout);
    }
}

/* ---- what the engine asks of the window (struct nsembed_host) ----------------------------------------------- */

static void i_redraw(void *data, int x0, int y0, int x1, int y1)
{
    unref(x0), unref(y0), unref(x1), unref(y1);
    ((App *)data)->due = TRUE;      /* once, at the next update: NAppGUI's view has no part to draw */
}

static void i_extent(void *data, int width, int height)
{
    App *app = data;
    app->width = width;
    app->height = height;
    view_content_size(app->view, s2df((real32_t)width, (real32_t)height), s2df(LINE, LINE));
    app->due = TRUE;
}

static void i_get_scroll(void *data, int *x, int *y)
{
    V2Df pos;
    view_viewport(((App *)data)->view, &pos, NULL);
    *x = (int)pos.x;
    *y = (int)pos.y;
}

static void i_set_scroll(void *data, int x, int y)
{
    App *app = data;
    view_scroll_x(app->view, (real32_t)x);
    view_scroll_y(app->view, (real32_t)y);
    app->due = TRUE;
}

static void i_get_size(void *data, int *width, int *height)
{
    App *app = data;
    S2Df size = {0, 0};
    real32_t bw = 0, bh = 0;
    view_viewport(app->view, NULL, &size);
    view_scroll_size(app->view, &bw, &bh);
    *width = (int)(size.width - bw);
    *height = (int)(size.height - bh);
    if (*width < 0)
        *width = 0;
    if (*height < 0)
        *height = 0;
}

static void i_title(void *data, const char *title)
{
    App *app = data;
    char t[300];
    snprintf(app->title, sizeof(app->title), "%s", title);
    snprintf(t, sizeof(t), "%s - NetSurf", title);
    window_title(app->window, t);
}

static void i_url(void *data, const char *url)
{
    App *app = data;
    app->asked[0] = 0;      /* a page is there: the field's next address is new again */
    edit_text(app->address, url);
}

static void i_status(void *data, const char *text)
{
    label_text(((App *)data)->status, text);
}

static void i_buttons(App *app)
{
    Cell *cells[3];
    int now[3];
    cells[0] = app->back, cells[1] = app->forward, cells[2] = app->stop;
    now[0] = nsembed_can_back(app->ns), now[1] = nsembed_can_forward(app->ns), now[2] = app->busy;
    for (int i = 0; i < 3; i++) {
        if (now[i] != app->shown[i]) {
            app->shown[i] = now[i];
            cell_enabled(cells[i], now[i] ? TRUE : FALSE);
        }
    }
}

static void i_busy(void *data, int busy)
{
    App *app = data;
    app->busy = busy ? TRUE : FALSE;
    if (app->ns != NULL)
        i_buttons(app);
    if (!busy && app->ns != NULL && app->trace) {
        char t[2400];
        snprintf(t, sizeof(t), "shown %s \"%s\"", nsembed_get_url(app->ns), nsembed_get_title(app->ns));
        i_trace(app, t);
    }
}

static void i_pointer(void *data, enum nsembed_pointer shape)
{
    window_cursor(((App *)data)->window, nsembed_nap_cursor(shape), NULL, 0, 0);
}

/* ---- the view's events -------------------------------------------------------------------------------------- */

static void i_OnDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    cairo_t *cr = (cairo_t *)dctx_native(p->ctx);
    /* NAppGUI's context is the content's, scrolled: the page's own coordinates */
    if (cr != NULL)
        nsembed_draw(app->ns, cr, (int)p->x, (int)p->y, (int)(p->x + p->width + 1), (int)(p->y + p->height + 1));
}

static void i_OnSize(App *app, Event *e)
{
    unref(e);
    nsembed_resized(app->ns);
}

static void i_OnDown(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    window_focus(app->window, guicontrol(app->view));
    nsembed_focus(app->ns, 1);
    nsembed_mouse(app->ns, NSEMBED_MOUSE_DOWN, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
}

static void i_OnUp(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    nsembed_mouse(app->ns, NSEMBED_MOUSE_UP, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
}

static void i_OnMove(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    nsembed_mouse(app->ns, NSEMBED_MOUSE_MOVE, 0, (int)p->x, (int)p->y);
}

static void i_OnDrag(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    nsembed_mouse(app->ns, NSEMBED_MOUSE_MOVE, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
}

static void i_scroll_by(App *app, int dx, int dy)
{
    int x, y, w, h;
    i_get_scroll(app, &x, &y);
    i_get_size(app, &w, &h);
    x += dx;
    y += dy;
    if (x > app->width - w)
        x = app->width - w;
    if (y > app->height - h)
        y = app->height - h;
    i_set_scroll(app, x < 0 ? 0 : x, y < 0 ? 0 : y);
}

static void i_OnWheel(App *app, Event *e)
{
    const EvWheel *p = event_params(e, EvWheel);
    /* NAppGUI's dy > 0: away from the person, the page's top */
    i_scroll_by(app, 0, p->dy > 0 ? -3 * LINE : 3 * LINE);
}

static void i_OnKeyDown(App *app, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    uint32_t k = nsembed_nap_key(p->key, p->modifiers, p->ch);
    int w, h;
    if (k != 0 && nsembed_key(app->ns, k))
        return;
    /* not the page's: the view scrolls */
    i_get_size(app, &w, &h);
    switch (p->key) {
    case ekKEY_UP:
        i_scroll_by(app, 0, -LINE);
        break;
    case ekKEY_DOWN:
        i_scroll_by(app, 0, LINE);
        break;
    case ekKEY_LEFT:
        i_scroll_by(app, -LINE, 0);
        break;
    case ekKEY_RIGHT:
        i_scroll_by(app, LINE, 0);
        break;
    case ekKEY_PAGEUP:
        i_scroll_by(app, 0, -(h - LINE));
        break;
    case ekKEY_PAGEDOWN:
    case ekKEY_SPACE:
        i_scroll_by(app, 0, h - LINE);
        break;
    case ekKEY_HOME:
        i_set_scroll(app, 0, 0);
        break;
    case ekKEY_END:
        i_scroll_by(app, 0, app->height);
        break;
    case ekKEY_BACK:
        nsembed_back(app->ns);
        break;
    default:
        break;
    }
}

static void i_OnScroll(App *app, Event *e)
{
    unref(e);
    app->due = TRUE;
}

/* ---- the buttons, the address and the menus ----------------------------------------------------------------- */

static void i_go(App *app, const char *url)
{
    if (url != NULL && *url)
        nsembed_navigate(app->ns, url);
    window_focus(app->window, guicontrol(app->view));
}

static void i_OnAddress(App *app, Event *e)
{
    const EvText *p = event_params(e, EvText);
    /* Return gives OnChange, and the focus leaving the field (to the page) again: the same address once */
    if (strcmp(p->text, app->asked) == 0 || strcmp(p->text, nsembed_get_url(app->ns)) == 0)
        return;
    snprintf(app->asked, sizeof(app->asked), "%s", p->text);
    i_go(app, p->text);
}

static void i_OnBack(App *app, Event *e)
{
    unref(e);
    nsembed_back(app->ns);
}

static void i_OnForward(App *app, Event *e)
{
    unref(e);
    nsembed_forward(app->ns);
}

static void i_OnReload(App *app, Event *e)
{
    unref(e);
    nsembed_reload(app->ns);
}

static void i_OnStop(App *app, Event *e)
{
    unref(e);
    nsembed_stop(app->ns);
}

static void i_OnHome(App *app, Event *e)
{
    unref(e);
    i_go(app, HOME);
}

static void i_OnOpenFile(App *app, Event *e)
{
    const char_t *types[] = {"htm", "html", "txt", "png", "jpg", "gif", "svg"};
    const char_t *file = comwin_open_file(app->window, gui_text(TXT_OPEN_FILE), types, sizeof(types) / sizeof(types[0]), NULL, NULL);
    unref(e);
    if (file != NULL)
        i_go(app, file);
}

static void i_OnLocation(App *app, Event *e)
{
    unref(e);
    window_focus(app->window, guicontrol(app->address));
    edit_select(app->address, 0, -1);       /* the whole address, to be typed over */
}

static void i_OnQuit(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

static MenuItem *i_item(Menu *menu, const char *text, Listener *l, vkey_t key, uint32_t mod)
{
    MenuItem *it = menuitem_create();
    menuitem_text(it, text);
    menuitem_OnClick(it, l);
    if (key != ekKEY_UNDEF)
        menuitem_key(it, key, mod);
    menu_add_item(menu, it);
    return it;
}

static void i_menu_title(Menu *bar, const char *text, Menu *sub)
{
    MenuItem *it = menuitem_create();
    menuitem_text(it, text);
    menuitem_submenu(it, &sub);
    menu_add_item(bar, it);
}

#define L(fn) listener(app, fn, App)

static Menu *i_menubar(App *app)
{
    Menu *bar = menu_create(), *file = menu_create(), *nav = menu_create();
    i_item(file, TXT_OPEN_FILE_DOTS, L(i_OnOpenFile), ekKEY_O, ekMKEY_CONTROL);
    i_item(file, TXT_OPEN_LOCATION, L(i_OnLocation), ekKEY_L, ekMKEY_CONTROL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_OnQuit), ekKEY_Q, ekMKEY_CONTROL);
    i_item(nav, TXT_BACK, L(i_OnBack), ekKEY_LEFT, ekMKEY_ALT);
    i_item(nav, TXT_FORWARD, L(i_OnForward), ekKEY_RIGHT, ekMKEY_ALT);
    i_item(nav, TXT_RELOAD, L(i_OnReload), ekKEY_R, ekMKEY_CONTROL);
    i_item(nav, TXT_STOP, L(i_OnStop), ekKEY_ESCAPE, 0);
    i_item(nav, TXT_HOME, L(i_OnHome), ekKEY_HOME, ekMKEY_ALT);
    i_menu_title(bar, TXT_NETSURF, file);
    i_menu_title(bar, TXT_NAVIGATE, nav);
    return bar;
}

static Cell *i_button(Layout *row, uint32_t col, const char *text, Listener *l)
{
    Button *b = button_push();
    button_text(b, text);
    button_OnClick(b, l);
    layout_button(row, b, col, 0);
    return layout_cell(row, col, 0);
}

/* ---- the program -------------------------------------------------------------------------------------------- */

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 3), *bar = layout_create(6, 1);
    struct nsembed_host host;
    char first[1024];
    int e;

    gui_respack(res_netsurf_respack);
    gui_language("");                   /* the person's (the bare-metal edition's osapp) */
    i_APP = app;
    app->shown[0] = app->shown[1] = app->shown[2] = -1;
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->back = i_button(bar, 0, "<", L(i_OnBack));
    app->forward = i_button(bar, 1, ">", L(i_OnForward));
    i_button(bar, 2, TXT_RELOAD, L(i_OnReload));
    app->stop = i_button(bar, 3, TXT_STOP, L(i_OnStop));
    i_button(bar, 4, TXT_HOME, L(i_OnHome));
    app->address = edit_create();
    edit_OnChange(app->address, L(i_OnAddress));
    layout_edit(bar, app->address, 5, 0);
    layout_hexpand(bar, 5);
    for (uint32_t c = 0; c < 5; c++)
        layout_hmargin(bar, c, 3);

    app->view = view_custom(TRUE, TRUE);
    view_size(app->view, s2df(720, 440));
    view_OnDraw(app->view, L(i_OnDraw));
    view_OnSize(app->view, L(i_OnSize));
    view_OnDown(app->view, L(i_OnDown));
    view_OnUp(app->view, L(i_OnUp));
    view_OnMove(app->view, L(i_OnMove));
    view_OnDrag(app->view, L(i_OnDrag));
    view_OnWheel(app->view, L(i_OnWheel));
    view_OnKeyDown(app->view, L(i_OnKeyDown));
    view_OnScroll(app->view, L(i_OnScroll));
    view_allow_tab(app->view, TRUE);
    app->status = label_create();
    label_text(app->status, "");

    layout_layout(main, bar, 0, 0);
    layout_view(main, app->view, 0, 1);
    layout_label(main, app->status, 0, 2);
    layout_vmargin(main, 0, 3);
    layout_vmargin(main, 1, 2);
    layout_hexpand(main, 0);
    layout_vexpand(main, 1);
    layout_margin4(main, 3, 4, 2, 4);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, TXT_NETSURF);
    window_origin(app->window, v2df(30, 40));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);

    /* -v first: NetSurf's log on the standard error (its fetches, curl's words) */
    first[0] = 0;
    if (osapp_argc() > 1)
        osapp_argv(1, first, sizeof(first));
    if (strcmp(first, "-v") == 0)
        setenv("NETSURF_LOG", "((level:INFO && cat:netsurf) || cat:fetch)", 1);
    e = nsembed_init(NULL, NULL);
    if (e != 0) {
        char t[64];
        snprintf(t, sizeof(t), gui_text(TXT_NOT_STARTED), e);
        label_text(app->status, t);
        i_trace(app, t);
    }
    memset(&host, 0, sizeof(host));
    host.data = app;
    host.redraw = i_redraw;
    host.extent = i_extent;
    host.get_scroll = i_get_scroll;
    host.set_scroll = i_set_scroll;
    host.get_size = i_get_size;
    host.title = i_title;
    host.url = i_url;
    host.status = i_status;
    host.busy = i_busy;
    host.pointer = i_pointer;
    host.clip_get = ns_clip_get;
    host.clip_put = ns_clip_put;
    if (strcmp(first, "-v") == 0) {
        first[0] = '\0';
        if (osapp_argc() > 2)
            osapp_argv(2, first, sizeof(first));
    }
    app->ns = nsembed_create(&host, NULL);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->view));
    i_trace(app, app->ns != NULL ? "ready" : "no browser");
    if (app->ns != NULL) {
        i_buttons(app);
        nsembed_navigate(app->ns, first[0] ? first : HOME);
    }
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    unref(ctime);
    nsembed_poll();
    if (app->ns != NULL)
        i_buttons(app);
    if (app->due) {
        app->due = FALSE;
        view_update(app->view);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    nsembed_destroy(a->ns);
    nsembed_fini();
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.02, i_create, i_destroy, i_update, "", App)
