/* pimui.c - the account dialog and the sync of Calendar and Contacts (X11d4); pimui.h says what it does
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pimui.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "pim.h"
#include "res_pimui.h"

#define TAG0 1000
#define EVERY (15 * 60)                 /* seconds between two syncs of their own */

struct _pimui_t {
    char kind[16], tag[16];
    bool_t trace;
    pthread_t thread;
    volatile int running, done;         /* the thread's: started, ended (its result in res) */
    bool_t asked;                       /* the person asked for this one: a message when it fails */
    PimSyncResult res;
    real64_t last;                      /* when the last one started (ctime), -1 never */
    char status[300];
};

static bool_t i_packs;

static void i_trace(const PimUI *ui, const char *fmt, ...)
{
    va_list ap;
    if (!ui->trace)
        return;
    va_start(ap, fmt);
    printf("%s: ", ui->tag);
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

PimUI *pimui_create(const char *kind, bool_t trace, const char *tag)
{
    PimUI *ui = calloc(1, sizeof(PimUI));
    if (!i_packs) {
        gui_respack(res_pimui_respack);
        i_packs = TRUE;
    }
    snprintf(ui->kind, sizeof(ui->kind), "%s", kind);
    snprintf(ui->tag, sizeof(ui->tag), "%s", tag);
    ui->trace = trace;
    ui->last = -1;
    return ui;
}

void pimui_destroy(PimUI **ui)
{
    if ((*ui)->running)
        pthread_join((*ui)->thread, NULL);
    free(*ui);
    *ui = NULL;
}

const char *pimui_status(const PimUI *ui)
{
    return ui->status;
}

/* ---- dialogs ---- */

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static Layout *i_buttons(Window *window, int n, const char *const *names, Button **first)
{
    Layout *row = layout_create((uint32_t)n + 1, 1);
    for (int i = 0; i < n; i++) {
        Button *b = button_push();
        button_text(b, names[i]);
        button_tag(b, (uint32_t)(TAG0 + i));
        button_OnClick(b, listener(window, i_OnButton, Window));
        layout_button(row, b, (uint32_t)i + 1, 0);
        layout_hmargin(row, (uint32_t)i, 8);
        if (i == 0)
            *first = b;
    }
    layout_hexpand(row, 0);
    return row;
}

static int i_modal(Window *w, Window *parent)
{
    V2Df o = window_get_origin(parent);
    S2Df ps = window_get_size(parent);
    uint32_t r;
    window_origin(w, v2df(o.x + ps.width / 6, o.y + ps.height / 6));
    r = window_modal(w, parent);
    window_hide(w);
    window_destroy(&w);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static Label *i_label(const char *text)
{
    Label *l = label_create();
    label_text(l, text);
    return l;
}

static void i_message(Window *parent, const char *text)
{
    const char *const ok[] = { TXT_PIM_OK };
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2);
    Label *l = i_label(text);
    Button *first = NULL;
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, i_buttons(w, 1, ok, &first), 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 340);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, first);
    window_title(w, gui_text(TXT_PIM_ACCOUNT));
    i_modal(w, parent);
}

void pimui_account(PimUI *ui, Window *parent)
{
    const char *const names[] = { TXT_PIM_SAVE, TXT_PIM_REMOVE, TXT_PIM_CANCEL };
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 3), *f = layout_create(2, 3);
    Edit *url = edit_create(), *user = edit_create(), *pass = edit_create();
    Label *hint = i_label(TXT_PIM_HINT);
    Button *first = NULL;
    PimAccount a;
    if (pim_account_load(ui->kind, &a) != 0)
        memset(&a, 0, sizeof(a));
    edit_text(url, a.url);
    edit_text(user, a.user);
    edit_text(pass, a.password);
    edit_passmode(pass, TRUE);
    layout_label(f, i_label(TXT_PIM_SERVER), 0, 0);
    layout_edit(f, url, 1, 0);
    layout_label(f, i_label(TXT_PIM_USER), 0, 1);
    layout_edit(f, user, 1, 1);
    layout_label(f, i_label(TXT_PIM_PASSWORD), 0, 2);
    layout_edit(f, pass, 1, 2);
    layout_hsize(f, 1, 320);
    layout_hmargin(f, 0, 10);
    layout_vmargin(f, 0, 6);
    layout_vmargin(f, 1, 6);
    label_multiline(hint, TRUE);
    layout_layout(main, f, 0, 0);
    layout_label(main, hint, 0, 1);
    layout_layout(main, i_buttons(w, 3, names, &first), 0, 2);
    layout_hsize(main, 0, 420);
    layout_vmargin(main, 0, 10);
    layout_vmargin(main, 1, 14);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, first);
    window_title(w, gui_text(TXT_PIM_ACCOUNT));
    window_focus(w, guicontrol(url));
    /* (the fields read before the window goes: i_modal destroys it) */
    {
        V2Df o = window_get_origin(parent);
        S2Df ps = window_get_size(parent);
        uint32_t t;
        int r;
        window_origin(w, v2df(o.x + ps.width / 6, o.y + ps.height / 6));
        t = window_modal(w, parent);
        r = t >= TAG0 ? (int)(t - TAG0) : -1;
        if (r == 0 && edit_get_text(url)[0]) {
            snprintf(a.url, sizeof(a.url), "%s", edit_get_text(url));
            snprintf(a.user, sizeof(a.user), "%s", edit_get_text(user));
            snprintf(a.password, sizeof(a.password), "%s", edit_get_text(pass));
            if (pim_account_save(ui->kind, &a) == 0)
                i_trace(ui, "account %s as %s", a.url, a.user);
            ui->last = -1;                  /* (synced at the next round) */
        } else if (r == 1) {
            pim_account_delete(ui->kind);
            ui->status[0] = 0;
            i_trace(ui, "account removed");
        }
        window_hide(w);
        window_destroy(&w);
    }
}

/* ---- the sync ---- */

static void *i_run(void *data)
{
    PimUI *ui = data;
    pim_sync(ui->kind, &ui->res);
    __atomic_store_n(&ui->done, 1, __ATOMIC_RELEASE);
    return NULL;
}

static void i_start(PimUI *ui, real64_t ctime, bool_t asked)
{
    if (ui->running)
        return;
    ui->asked = asked;
    ui->last = ctime;
    ui->done = 0;
    memset(&ui->res, 0, sizeof(ui->res));
    if (pthread_create(&ui->thread, NULL, i_run, ui) != 0)
        return;
    ui->running = 1;
    snprintf(ui->status, sizeof(ui->status), "%s", gui_text(TXT_PIM_SYNCING));
    i_trace(ui, "sync started");
}

void pimui_sync(PimUI *ui, Window *parent)
{
    PimAccount a;
    if (pim_account_load(ui->kind, &a) != 0) {
        i_message(parent, gui_text(TXT_PIM_NO_ACCOUNT));
        return;
    }
    i_start(ui, ui->last < 0 ? 0 : ui->last, TRUE);
    ui->last = -2;                          /* (pimui_update puts the round's time) */
}

bool_t pimui_update(PimUI *ui, Window *parent, real64_t ctime)
{
    if (ui->running) {
        if (!__atomic_load_n(&ui->done, __ATOMIC_ACQUIRE))
            return FALSE;
        pthread_join(ui->thread, NULL);
        ui->running = 0;
        if (ui->last == -2)
            ui->last = ctime;
        char when[16];
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        strftime(when, sizeof(when), "%H:%M", &tm);
        if (ui->res.error[0]) {
            snprintf(ui->status, sizeof(ui->status), gui_text(TXT_PIM_NOT_SYNCED), ui->res.error);
            i_trace(ui, "sync failed: %s", ui->res.error);
            if (ui->asked) {
                char text[400];
                snprintf(text, sizeof(text), gui_text(TXT_PIM_FAILED), ui->res.error);
                i_message(parent, text);
            }
        } else {
            if (ui->res.conflicts)
                snprintf(ui->status, sizeof(ui->status), gui_text(TXT_PIM_SYNCED_CONFLICT), when,
                         ui->res.got + ui->res.deleted_here, ui->res.sent + ui->res.deleted_there, ui->res.conflicts);
            else
                snprintf(ui->status, sizeof(ui->status), gui_text(TXT_PIM_SYNCED), when,
                         ui->res.got + ui->res.deleted_here, ui->res.sent + ui->res.deleted_there);
            i_trace(ui, "synced: got %d, sent %d, deleted here %d, there %d, conflicts %d", ui->res.got, ui->res.sent,
                    ui->res.deleted_here, ui->res.deleted_there, ui->res.conflicts);
        }
        return TRUE;
    }
    if (ui->last == -2)
        ui->last = ctime;
    if (ui->last < 0 || ctime - ui->last >= EVERY) {
        PimAccount a;
        if (pim_account_load(ui->kind, &a) == 0)
            i_start(ui, ctime, FALSE);
        else
            ui->last = ctime;               /* (no account: looked for again a quarter of an hour on) */
    }
    return FALSE;
}
