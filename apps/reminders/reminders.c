/*
 * reminders.c - REMINDERS.PRG, Gem-X's to-do list (X11e; D23): libpim's VTODOs in a NAppGUI window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     REMINDERS
 *
 * One window: on the left the reminders, each with its box (ticked: done), the ones to do first by when they are
 * due (late ones red, the ones done grey and shown only when asked for); on the right the one selected, its
 * title, its day and time (or the whole day), its priority, its notes, and Save.  The reminders are libpim's
 * (lib/pim: a VTODO each under ~/.local/share/gemx/pim/reminders, what the form does not show kept), synced with
 * a CalDAV server's calendar of to-dos (apps/pimui; the calendar's account when they have none of their own).
 * The folder is read again when it changes (a sync, Calendar's import of an .ics with to-dos).
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New reminder ^N, Sync now ^R, Account..., Quit ^Q
 *   Edit: Save ^S, Done / not done ^K, Delete reminder ^D
 *
 * Its words are NAppGUI's resources (res/res_reminders: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("REMINDERS: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "pim.h"
#include "pimui.h"
#include "res_pimui.h"
#include "res_reminders.h"

#define TAG0 1000
#define SHOWN_MAX 4096

typedef struct _app_t {
    Window *window;
    Menu *menu;
    ListBox *list;
    Button *show_done;
    Label *count;
    Edit *title, *due_date, *due_time, *note;
    Button *due;
    PopUp *priority;
    PimTodos todos;
    size_t shown[SHOWN_MAX];            /* the list's rows: their reminders */
    uint32_t nshown;
    char current[160];                  /* the UID in the form, "" a new one */
    PimUI *sync;
    char sync_shown[300];
    bool_t trace, list_due, fresh;      /* (fresh: a new one in the form, not saved yet: kept there) */
    time_t dir_mtime;
    real64_t checked;
    const char_t *lang_mark;
} App;

static const int i_prio[] = { 0, 1, 5, 9 };     /* the popup's: none, high, medium, low (RFC 5545's numbers) */

static void i_ui_language(void)
{
    const char *l = getenv("LC_ALL");
    char lang[8] = { 0 };
    if (!l || !*l)
        l = getenv("LANG");
    for (int k = 0; l && l[k] && l[k] != '.' && l[k] != '@' && l[k] != '_' && k < 7; k++)
        lang[k] = (char)tolower((unsigned char)l[k]);
    if (!strcmp(lang, "c") || !strcmp(lang, "posix") || !strncmp(lang, "en", 2))
        lang[0] = 0;
    gui_language(lang);
}

static void i_trace(App *app, const char *fmt, ...)
{
    va_list ap;
    if (!app->trace)
        return;
    va_start(ap, fmt);
    printf("REMINDERS: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* ---- a question ---- */

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static int i_ask(App *app, const char *text, int n, const char *const *names)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *row = layout_create((uint32_t)n + 1, 1);
    Label *l = label_create();
    Button *first = NULL;
    V2Df o = window_get_origin(app->window);
    S2Df ps = window_get_size(app->window);
    uint32_t r;
    for (int i = 0; i < n; i++) {
        Button *b = button_push();
        button_text(b, names[i]);
        button_tag(b, (uint32_t)(TAG0 + i));
        button_OnClick(b, listener(w, i_OnButton, Window));
        layout_button(row, b, (uint32_t)i + 1, 0);
        layout_hmargin(row, (uint32_t)i, 8);
        if (!first)
            first = b;
    }
    layout_hexpand(row, 0);
    label_text(l, text);
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, row, 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 320);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, first);
    window_title(w, gui_text(TXT_REMINDERS));
    window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    r = window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static void i_message(App *app, const char *text)
{
    const char *const ok[] = { TXT_OK };
    i_ask(app, text, 1, ok);
}

/* ---- the reminders ---- */

static time_t i_dir_mtime(void)
{
    struct stat st;
    return stat(pim_dir(PIM_REMINDERS), &st) == 0 ? st.st_mtime : 0;
}

static PimTodo *i_find(App *app, const char *uid)
{
    for (size_t k = 0; k < app->todos.n; k++)
        if (!strcmp(app->todos.v[k].uid, uid))
            return &app->todos.v[k];
    return NULL;
}

/* the due day as the list says it: "today 10:00", "2026-11-21", ... */
static void i_due_text(const PimTodo *t, char *out, size_t n)
{
    struct tm tm, now;
    time_t nw = time(NULL);
    char d[16], h[8];
    out[0] = 0;
    if (!t->has_due)
        return;
    localtime_r(&t->due, &tm);
    localtime_r(&nw, &now);
    if (tm.tm_year == now.tm_year && tm.tm_yday == now.tm_yday)
        snprintf(d, sizeof(d), "%s", gui_text(TXT_TODAY));
    else
        strftime(d, sizeof(d), "%Y-%m-%d", &tm);
    strftime(h, sizeof(h), "%H:%M", &tm);
    snprintf(out, n, t->due_allday ? "%s" : "%s %s", d, h);
}

static bool_t i_late(const PimTodo *t)
{
    time_t now = time(NULL);
    if (!t->has_due || t->done)
        return FALSE;
    return t->due_allday ? t->due + 86400 <= now : t->due <= now;
}

static void i_form(App *app, const PimTodo *t)
{
    static const PimTodo none;
    char buf[32];
    struct tm tm;
    uint32_t prio = 0;
    if (!t)
        t = &none;
    snprintf(app->current, sizeof(app->current), "%s", t->uid);
    edit_text(app->title, t->summary);
    button_state(app->due, t->has_due ? ekGUI_ON : ekGUI_OFF);
    buf[0] = 0;
    if (t->has_due) {
        localtime_r(&t->due, &tm);
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    }
    edit_text(app->due_date, buf);
    buf[0] = 0;
    if (t->has_due && !t->due_allday)
        strftime(buf, sizeof(buf), "%H:%M", &tm);
    edit_text(app->due_time, buf);
    /* RFC 5545: 1-4 high, 5 medium, 6-9 low */
    prio = t->priority <= 0 || t->priority > 9 ? 0 : t->priority < 5 ? 1 : t->priority == 5 ? 2 : 3;
    popup_selected(app->priority, prio);
    edit_text(app->note, t->description ? t->description : "");
    if (t->uid[0])
        i_trace(app, "showing \"%s\"", t->summary);
}

static void i_fill_list(App *app)
{
    char text[400], due[40];
    uint32_t sel = UINT32_MAX;
    int open = 0;
    bool_t done_too = button_get_state(app->show_done) == ekGUI_ON;
    listbox_clear(app->list);
    app->nshown = 0;
    for (size_t k = 0; k < app->todos.n && app->nshown < SHOWN_MAX; k++) {
        const PimTodo *t = &app->todos.v[k];
        if (!t->done)
            open++;
        if (t->done && !done_too)
            continue;
        i_due_text(t, due, sizeof(due));
        snprintf(text, sizeof(text), due[0] ? "%s   (%s)" : "%s", t->summary[0] ? t->summary : gui_text(TXT_UNTITLED), due);
        listbox_add_elem(app->list, text, NULL);
        listbox_check(app->list, app->nshown, t->done ? TRUE : FALSE);
        if (t->done)
            listbox_color(app->list, app->nshown, color_rgb(140, 140, 140));
        else if (i_late(t))
            listbox_color(app->list, app->nshown, color_rgb(200, 0, 0));
        if (app->current[0] && !strcmp(t->uid, app->current))
            sel = app->nshown;
        app->shown[app->nshown++] = k;
    }
    snprintf(text, sizeof(text), gui_text(TXT_COUNT), open);
    if (app->sync && pimui_status(app->sync)[0])
        snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n%s", pimui_status(app->sync));
    snprintf(app->sync_shown, sizeof(app->sync_shown), "%s", app->sync ? pimui_status(app->sync) : "");
    label_text(app->count, text);
    /* the one shown gone from the list (done, the done ones hidden; deleted): the list's first shown instead */
    if (sel == UINT32_MAX && app->nshown && !app->fresh)
        sel = 0;
    if (sel != UINT32_MAX) {
        listbox_select(app->list, sel, TRUE);
        i_form(app, &app->todos.v[app->shown[sel]]);
    } else if (app->current[0] && !app->fresh) {
        i_form(app, NULL);
    }
}

static void i_reload(App *app)
{
    pim_todos_free(&app->todos);
    pim_todos_load(&app->todos);
    pim_todos_sort(&app->todos);
    app->dir_mtime = i_dir_mtime();
    i_fill_list(app);
}

static bool_t i_parse(const char *date, const char *hm, time_t *t, int *allday)
{
    struct tm tm = { 0 };
    int y, m, d, h = 0, mi = 0;
    if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
        return FALSE;
    *allday = !hm[0];
    if (hm[0] && (sscanf(hm, "%d:%d", &h, &mi) != 2 || h < 0 || h > 23 || mi < 0 || mi > 59))
        return FALSE;
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_isdst = -1;
    *t = mktime(&tm);
    return TRUE;
}

/* ---- actions ---- */

static void i_save(App *app)
{
    PimTodo *t = app->current[0] ? i_find(app, app->current) : NULL, fresh;
    bool_t has_due = button_get_state(app->due) == ekGUI_ON || edit_get_text(app->due_date)[0];
    time_t due = 0;
    int allday = 0;
    if (has_due && !i_parse(edit_get_text(app->due_date), edit_get_text(app->due_time), &due, &allday)) {
        i_message(app, gui_text(TXT_BAD_DUE));
        return;
    }
    if (!t) {
        if (!edit_get_text(app->title)[0] && !has_due && !edit_get_text(app->note)[0])
            return;                     /* (Ctrl+S on an empty form makes nothing) */
        memset(&fresh, 0, sizeof(fresh));
        t = &fresh;
    }
    snprintf(t->summary, sizeof(t->summary), "%s", edit_get_text(app->title)[0] ? edit_get_text(app->title)
                                                                                : gui_text(TXT_UNTITLED));
    t->has_due = has_due;
    t->due = due;
    t->due_allday = allday;
    t->priority = i_prio[popup_get_selected(app->priority) & 3];
    free(t->description);
    t->description = edit_get_text(app->note)[0] ? strdup(edit_get_text(app->note)) : NULL;
    if (pim_todo_save(t) != 0) {
        i_message(app, gui_text(TXT_NOT_SAVED));
        return;
    }
    snprintf(app->current, sizeof(app->current), "%s", t->uid);
    app->fresh = FALSE;
    i_trace(app, "saved %s \"%s\"", t->uid, t->summary);
    if (t == &fresh)
        pim_todo_clear(&fresh);
    i_reload(app);
}

static void i_toggle(App *app, PimTodo *t)
{
    t->done = !t->done;
    t->completed = 0;
    if (pim_todo_save(t) == 0)
        i_trace(app, "%s %s \"%s\"", t->done ? "done" : "not done", t->uid, t->summary);
    snprintf(app->current, sizeof(app->current), "%s", t->uid);
    i_reload(app);
}

static void i_new(App *app)
{
    app->current[0] = 0;
    app->fresh = TRUE;
    listbox_select(app->list, listbox_get_selected(app->list), FALSE);
    i_form(app, NULL);
    window_focus(app->window, guicontrol(app->title));
    i_trace(app, "new reminder");
}

static void i_delete(App *app)
{
    PimTodo *t = app->current[0] ? i_find(app, app->current) : NULL;
    const char *const yn[] = { TXT_DELETE, TXT_CANCEL };
    char q[400];
    if (!t)
        return;
    snprintf(q, sizeof(q), gui_text(TXT_DELETE_ASK), t->summary);
    if (i_ask(app, q, 2, yn) == 0 && pim_todo_delete(t->uid) == 0) {
        i_trace(app, "deleted %s", t->uid);
        app->current[0] = 0;
    }
    i_reload(app);
}

static void i_mNew(App *app, Event *e) { unref(e); i_new(app); }
static void i_mSave(App *app, Event *e) { unref(e); i_save(app); }
static void i_mDelete(App *app, Event *e) { unref(e); i_delete(app); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }
static void i_mSync(App *app, Event *e) { unref(e); pimui_sync(app->sync, app->window); }
static void i_mAccount(App *app, Event *e) { unref(e); pimui_account(app->sync, app->window); }

static void i_mToggle(App *app, Event *e)
{
    PimTodo *t = app->current[0] ? i_find(app, app->current) : NULL;
    unref(e);
    if (t)
        i_toggle(app, t);
}

static void i_OnSelect(App *app, Event *e)
{
    uint32_t k = listbox_get_selected(app->list);
    unref(e);
    if (k < app->nshown) {
        app->fresh = FALSE;
        i_form(app, &app->todos.v[app->shown[k]]);
    }
}

static void i_OnShowDone(App *app, Event *e)
{
    unref(e);
    app->list_due = TRUE;
}

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

/* ---- the window ---- */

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
#define CTRL ekMKEY_CONTROL

static Menu *i_menubar(App *app)
{
    Menu *bar = menu_create(), *file = menu_create(), *edit = menu_create();
    i_item(file, TXT_NEW_REMINDER, L(i_mNew), ekKEY_N, CTRL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_PIM_SYNC_NOW, L(i_mSync), ekKEY_R, CTRL);
    i_item(file, TXT_PIM_ACCOUNT_DOTS, L(i_mAccount), ekKEY_UNDEF, 0);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(edit, TXT_SAVE, L(i_mSave), ekKEY_S, CTRL);
    i_item(edit, TXT_TOGGLE_DONE, L(i_mToggle), ekKEY_K, CTRL);
    i_item(edit, TXT_DELETE_REMINDER, L(i_mDelete), ekKEY_D, CTRL);
    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_EDIT, edit);
    return bar;
}

static Button *i_push(const char *text, Listener *l)
{
    Button *b = button_push();
    button_text(b, text);
    button_OnClick(b, l);
    return b;
}

static Label *i_label(const char *text)
{
    Label *l = label_create();
    label_text(l, text);
    return l;
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(2, 1), *left = layout_create(1, 4), *lbtn = layout_create(2, 1),
           *right = layout_create(1, 2), *f = layout_create(2, 5), *dues = layout_create(3, 1), *rbtn = layout_create(2, 1);
    gui_respack(res_reminders_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->sync = pimui_create(PIM_REMINDERS, app->trace, "REMINDERS");

    app->list = listbox_create();
    listbox_checkbox(app->list, TRUE);
    listbox_size(app->list, s2df(260, 360));
    listbox_OnSelect(app->list, L(i_OnSelect));
    app->show_done = button_check();
    button_text(app->show_done, TXT_SHOW_DONE);
    button_OnClick(app->show_done, L(i_OnShowDone));
    app->count = label_create();
    label_text(app->count, "");
    layout_button(lbtn, i_push(TXT_NEW, L(i_mNew)), 0, 0);
    layout_button(lbtn, i_push(TXT_DELETE, L(i_mDelete)), 1, 0);
    layout_hmargin(lbtn, 0, 6);
    layout_listbox(left, app->list, 0, 0);
    layout_button(left, app->show_done, 0, 1);
    layout_label(left, app->count, 0, 2);
    layout_layout(left, lbtn, 0, 3);
    layout_halign(left, 0, 1, ekLEFT);
    layout_halign(left, 0, 2, ekJUSTIFY);
    layout_halign(left, 0, 3, ekLEFT);
    layout_vmargin(left, 0, 6);
    layout_vmargin(left, 1, 6);
    layout_vmargin(left, 2, 6);
    layout_vexpand(left, 0);

    app->title = edit_create();
    app->due = button_check();
    button_text(app->due, TXT_DUE_CHECK);
    app->due_date = edit_create();
    app->due_time = edit_create();
    edit_tooltip(app->due_date, TXT_DUE_HINT);
    edit_tooltip(app->due_time, TXT_DUE_HINT);
    app->priority = popup_create();
    popup_add_elem(app->priority, TXT_NONE, NULL);
    popup_add_elem(app->priority, TXT_HIGH, NULL);
    popup_add_elem(app->priority, TXT_MEDIUM, NULL);
    popup_add_elem(app->priority, TXT_LOW, NULL);
    app->note = edit_multiline();
    layout_button(dues, app->due, 0, 0);
    layout_edit(dues, app->due_date, 1, 0);
    layout_edit(dues, app->due_time, 2, 0);
    layout_hsize(dues, 1, 110);
    layout_hsize(dues, 2, 70);
    layout_hmargin(dues, 0, 8);
    layout_hmargin(dues, 1, 6);
    layout_label(f, i_label(TXT_TITLE), 0, 0);
    layout_edit(f, app->title, 1, 0);
    layout_label(f, i_label(TXT_DUE), 0, 1);
    layout_layout(f, dues, 1, 1);
    layout_label(f, i_label(TXT_PRIORITY), 0, 2);
    layout_popup(f, app->priority, 1, 2);
    layout_label(f, i_label(TXT_NOTES), 0, 3);
    layout_edit(f, app->note, 1, 3);
    layout_halign(f, 1, 1, ekLEFT);
    layout_halign(f, 1, 2, ekLEFT);
    layout_valign(f, 0, 3, ekTOP);
    layout_hsize(f, 1, 330);
    layout_vsize(f, 3, 160);
    layout_hmargin(f, 0, 10);
    for (uint32_t k = 0; k < 3; k++)
        layout_vmargin(f, k, 8);
    layout_button(rbtn, i_push(TXT_SAVE, L(i_mSave)), 1, 0);
    layout_hexpand(rbtn, 0);
    layout_layout(right, f, 0, 0);
    layout_layout(right, rbtn, 0, 1);
    layout_vmargin(right, 0, 12);
    layout_valign(right, 0, 0, ekTOP);
    layout_vexpand(right, 0);

    layout_layout(main, left, 0, 0);
    layout_layout(main, right, 1, 0);
    layout_hmargin(main, 0, 14);
    layout_valign(main, 1, 0, ekJUSTIFY);
    layout_hexpand(main, 1);
    layout_margin(main, 10);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_REMINDERS));
    window_origin(app->window, v2df(90, 60));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_reload(app);
    app->lang_mark = gui_text(TXT_REMINDERS);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->list));
    i_trace(app, "ready, %u reminders", (unsigned)app->todos.n);
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    /* a box ticked or not in the list: the reminder done or not */
    for (uint32_t k = 0; k < app->nshown; k++) {
        PimTodo *t = &app->todos.v[app->shown[k]];
        if ((listbox_checked(app->list, k) ? 1 : 0) != (t->done ? 1 : 0)) {
            i_toggle(app, t);
            break;
        }
    }
    if (app->list_due) {
        app->list_due = FALSE;
        i_fill_list(app);
    }
    if (pimui_update(app->sync, app->window, ctime))
        i_reload(app);
    else if (strcmp(pimui_status(app->sync), app->sync_shown) != 0)
        i_fill_list(app);
    if (ctime - app->checked > 2) {
        app->checked = ctime;
        if (i_dir_mtime() != app->dir_mtime) {
            i_trace(app, "the reminders changed: read again");
            i_reload(app);
        }
    }
    if (gui_text(TXT_REMINDERS) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_REMINDERS);
        window_title(app->window, gui_text(TXT_REMINDERS));
        i_fill_list(app);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    pimui_destroy(&a->sync);
    pim_todos_free(&a->todos);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
