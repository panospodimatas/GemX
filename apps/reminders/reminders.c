/*
 * reminders.c - REMINDERS.PRG, GemX's to-do list (X11e; D23; on AESXCL since X22): libpim's VTODOs in an AESXCL
 * form
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     REMINDERS [--show UID]
 *
 * One window: on the left the reminders, each with its box (ticked: done), the ones to do first by when they are
 * due (late ones red, the ones done grey and shown only when asked for); on the right the one selected, its
 * title, its day and time (or the whole day), its priority, its notes, and Save.  The reminders are libpim's
 * (lib/pim: a VTODO each in ~/.local/share/gemx/pim/pim.db, what the form does not show kept), synced with a
 * CalDAV server's calendar of to-dos (apps/pimui; the calendar's account when they have none of their own).  They
 * are read again when pim.db changes (a sync, Calendar's import of an .ics with to-dos).  Edit > Find everywhere
 * (X25b) is libpim's one search, pimui's window: a reminder chosen there is shown here (a done one with the done
 * ones), anything else opened in its own program; --show UID (the others' and the Desktop's Find's way) shows it.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New reminder ^N, Sync now ^R, Account..., Quit ^Q
 *   Edit: Save ^S, Done / not done ^K, Delete reminder ^D, Find everywhere... Shift+^F, Links... ^L
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("REMINDERS: ...").
 */
#include <aesxcl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "pim.h"
#include "pimui.h"

#define TICK_MS 50
#define SHOWN_MAX 4096

static struct {
    AxControl *form, *list, *show_done, *count, *status, *timer;
    AxControl *title, *due, *due_date, *due_time, *priority, *note;
    AxControl *l_title, *l_due, *l_priority, *l_notes, *b_new, *b_delete, *b_save;
    AxControl *m_file, *m_new, *m_sync, *m_account, *m_quit, *m_edit, *m_save, *m_toggle, *m_delete;
    AxControl *m_everywhere, *m_links;
    const char *show_due;               /* --show's UID: shown at the first round */
    PimTodos todos;
    size_t shown[SHOWN_MAX];            /* the list's rows: their reminders */
    int nshown;
    char current[160];                  /* the UID in the form, "" a new one */
    PimUI *sync;
    char sync_shown[300];
    int trace, list_due, fresh;         /* (fresh: a new one in the form, not saved yet: kept there) */
    int in_tick;
    long long version;              /* pim.db's when last read (pim_version): another's change seen */
    double checked;
} app;

static const int prios[] = { 0, 1, 5, 9 };      /* the list's: none, high, medium, low (RFC 5545's numbers) */

static const char *T(const char *id)
{
    return ax_tr(id);
}

static void trace(const char *fmt, ...)
{
    va_list ap;
    if (!app.trace)
        return;
    va_start(ap, fmt);
    printf("REMINDERS: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* the bundle's word pack: lang beside the program */
static void words(void)
{
    char exe[PATH_MAX], dir[PATH_MAX + 8];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0)
        return;
    exe[n] = 0;
    char *sl = strrchr(exe, '/');
    if (sl)
        *sl = 0;
    snprintf(dir, sizeof(dir), "%s/lang", exe);
    ax_lang_load(dir);
}

/* ---- a question ---- */

static int ask(const char *text, int n, const char *const *names)
{
    return pimui_ask(T("TXT_REMINDERS"), text, n, names);
}

static void message(const char *text)
{
    const char *ok[] = { T("TXT_OK") };
    ask(text, 1, ok);
}

/* ---- the reminders ---- */

static PimTodo *find(const char *uid)
{
    for (size_t k = 0; k < app.todos.n; k++)
        if (!strcmp(app.todos.v[k].uid, uid))
            return &app.todos.v[k];
    return NULL;
}

/* the due day as the list says it: "today 10:00", "2026-11-21", ... */
static void due_text(const PimTodo *t, char *out, size_t n)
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
        snprintf(d, sizeof(d), "%s", T("TXT_TODAY"));
    else
        strftime(d, sizeof(d), "%Y-%m-%d", &tm);
    strftime(h, sizeof(h), "%H:%M", &tm);
    if (t->due_allday)
        snprintf(out, n, "%s", d);
    else
        snprintf(out, n, "%s %s", d, h);
}

/* past its due time (a whole day's: past that day), not done */
static int late(const PimTodo *t)
{
    time_t now = time(NULL);
    if (!t->has_due || t->done)
        return 0;
    return t->due_allday ? t->due + 86400 <= now : t->due <= now;
}

static void show(const PimTodo *t)
{
    static const PimTodo none;
    char buf[32];
    struct tm tm;
    int prio;
    if (!t)
        t = &none;
    snprintf(app.current, sizeof(app.current), "%s", t->uid);
    ax_set_text(app.title, t->summary);
    ax_set_checked(app.due, t->has_due);
    buf[0] = 0;
    if (t->has_due) {
        localtime_r(&t->due, &tm);
        strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    }
    ax_set_text(app.due_date, buf);
    buf[0] = 0;
    if (t->has_due && !t->due_allday)
        strftime(buf, sizeof(buf), "%H:%M", &tm);
    ax_set_text(app.due_time, buf);
    /* RFC 5545: 1-4 high, 5 medium, 6-9 low */
    prio = t->priority <= 0 || t->priority > 9 ? 0 : t->priority < 5 ? 1 : t->priority == 5 ? 2 : 3;
    ax_set_item_index(app.priority, prio);
    ax_set_text(app.note, t->description ? t->description : "");
    if (t->uid[0])
        trace("showing \"%s\"", t->summary);
}

static void fill_list(void)
{
    char text[400], due[40];
    int sel = -1, open = 0, done_too = ax_checked(app.show_done);
    ax_begin_update(app.form);
    ax_items_clear(app.list);
    app.nshown = 0;
    for (size_t k = 0; k < app.todos.n && app.nshown < SHOWN_MAX; k++) {
        const PimTodo *t = &app.todos.v[k];
        if (!t->done)
            open++;
        if (t->done && !done_too)
            continue;
        due_text(t, due, sizeof(due));
        if (due[0])
            snprintf(text, sizeof(text), "%s   (%s)", t->summary[0] ? t->summary : T("TXT_UNTITLED"), due);
        else
            snprintf(text, sizeof(text), "%s", t->summary[0] ? t->summary : T("TXT_UNTITLED"));
        ax_items_add(app.list, text);
        ax_set_item_checked(app.list, app.nshown, t->done);
        if (t->done)
            ax_set_item_color(app.list, app.nshown, 0x8C8C8C);     /* (grey: rgb 140, 140, 140) */
        else if (late(t))
            ax_set_item_color(app.list, app.nshown, 0xC80000);     /* (red: rgb 200, 0, 0) */
        if (app.current[0] && !strcmp(t->uid, app.current))
            sel = app.nshown;
        app.shown[app.nshown++] = k;
    }
    snprintf(text, sizeof(text), T("TXT_COUNT"), open);
    ax_set_caption(app.count, text);
    snprintf(app.sync_shown, sizeof(app.sync_shown), "%s", app.sync ? pimui_status(app.sync) : "");
    pimui_label_text(app.status, app.sync_shown);
    /* the one shown gone from the list (done, the done ones hidden; deleted): the list's first shown instead */
    if (sel < 0 && app.nshown && !app.fresh)
        sel = 0;
    if (sel >= 0) {
        ax_set_item_index(app.list, sel);
        show(&app.todos.v[app.shown[sel]]);
    } else if (app.current[0] && !app.fresh) {
        show(NULL);
    }
    ax_end_update(app.form);
}

static void reload(void)
{
    pim_todos_free(&app.todos);
    pim_todos_load(&app.todos);
    pim_todos_sort(&app.todos);
    app.version = pim_version();
    fill_list();
}

static int parse(const char *date, const char *hm, time_t *t, int *allday)
{
    struct tm tm = { 0 };
    int y, m, d, h = 0, mi = 0;
    if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
        return 0;
    *allday = !hm[0];
    if (hm[0] && (sscanf(hm, "%d:%d", &h, &mi) != 2 || h < 0 || h > 23 || mi < 0 || mi > 59))
        return 0;
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_isdst = -1;
    *t = mktime(&tm);
    return 1;
}

/* ---- actions ---- */

static void save(void)
{
    PimTodo *t = app.current[0] ? find(app.current) : NULL, fresh;
    int has_due = ax_checked(app.due) || ax_text(app.due_date)[0];
    time_t due = 0;
    int allday = 0, prio = ax_item_index(app.priority);
    if (has_due && !parse(ax_text(app.due_date), ax_text(app.due_time), &due, &allday)) {
        message(T("TXT_BAD_DUE"));
        return;
    }
    if (!t) {
        if (!ax_text(app.title)[0] && !has_due && !ax_text(app.note)[0])
            return;                     /* (Ctrl+S on an empty form makes nothing) */
        memset(&fresh, 0, sizeof(fresh));
        t = &fresh;
    }
    snprintf(t->summary, sizeof(t->summary), "%s", ax_text(app.title)[0] ? ax_text(app.title) : T("TXT_UNTITLED"));
    t->has_due = has_due;
    t->due = due;
    t->due_allday = allday;
    t->priority = prios[prio < 0 ? 0 : prio & 3];
    free(t->description);
    t->description = ax_text(app.note)[0] ? strdup(ax_text(app.note)) : NULL;
    if (pim_todo_save(t) != 0) {
        message(T("TXT_NOT_SAVED"));
        return;
    }
    snprintf(app.current, sizeof(app.current), "%s", t->uid);
    app.fresh = 0;
    trace("saved %s \"%s\"", t->uid, t->summary);
    if (t == &fresh)
        pim_todo_clear(&fresh);
    reload();
}

static void toggle(PimTodo *t)
{
    t->done = !t->done;
    t->completed = 0;
    if (pim_todo_save(t) == 0)
        trace("%s %s \"%s\"", t->done ? "done" : "not done", t->uid, t->summary);
    snprintf(app.current, sizeof(app.current), "%s", t->uid);
    app.fresh = 0;
    reload();
}

static void new_reminder(void)
{
    app.current[0] = 0;
    app.fresh = 1;
    ax_set_item_index(app.list, -1);
    show(NULL);
    ax_set_focus(app.title);
    trace("new reminder");
}

static void delete_reminder(void)
{
    PimTodo *t = app.current[0] ? find(app.current) : NULL;
    const char *yn[] = { T("TXT_DELETE"), T("TXT_CANCEL") };
    char q[400];
    if (!t)
        return;
    snprintf(q, sizeof(q), T("TXT_DELETE_ASK"), t->summary);
    if (ask(q, 2, yn) == 0 && pim_todo_delete(t->uid) == 0) {
        trace("deleted %s", t->uid);
        app.current[0] = 0;
    }
    reload();
}

static void on_new(AxControl *s, void *d) { new_reminder(); }
static void on_save(AxControl *s, void *d) { save(); }
static void on_delete(AxControl *s, void *d) { delete_reminder(); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }
static void on_sync(AxControl *s, void *d) { pimui_sync(app.sync); }
static void on_account(AxControl *s, void *d) { pimui_account(app.sync); }

static void on_toggle(AxControl *s, void *d)
{
    PimTodo *t = app.current[0] ? find(app.current) : NULL;
    if (t)
        toggle(t);
}

static void on_select(AxControl *s, void *d)
{
    int k = ax_item_index(app.list);
    if (k >= 0 && k < app.nshown) {
        app.fresh = 0;
        show(&app.todos.v[app.shown[k]]);
    }
}

/* a box ticked or not in the list: that reminder done or not */
static void on_check(AxControl *s, void *d)
{
    for (int k = 0; k < app.nshown; k++) {
        PimTodo *t = &app.todos.v[app.shown[k]];
        if ((ax_item_checked(app.list, k) ? 1 : 0) != (t->done ? 1 : 0)) {
            toggle(t);
            break;
        }
    }
}

static void on_show_done(AxControl *s, void *d)
{
    app.list_due = 1;
}

/* the reminder UID shown (a done one: the done ones shown too) */
static void show_uid(const char *uid)
{
    PimTodo *t = find(uid);
    if (!t) {
        trace("no reminder %s", uid);
        return;
    }
    if (t->done && !ax_checked(app.show_done))
        ax_set_checked(app.show_done, 1);
    app.list_due = 0;
    app.fresh = 0;
    snprintf(app.current, sizeof(app.current), "%s", uid);
    fill_list();
}

/* Find everywhere: libpim's one search (pimui's window); a reminder here, the rest in their programs */
static void on_everywhere(AxControl *s, void *d)
{
    static char q[256];
    PimHit h;
    if (!pimui_find(app.trace ? "REMINDERS" : NULL, q, sizeof(q), &h))
        return;
    if (!strcmp(h.kind, PIM_REMINDERS))
        show_uid(h.uid);
    else
        pimui_open_hit(&h);
}

/* Links (X25c): what this reminder is linked with (pimui's window); one opened, here or in its program */
static void on_links(AxControl *s, void *d)
{
    PimTodo *t = app.current[0] ? find(app.current) : NULL;
    char uid[sizeof(t->uid)], summary[sizeof(t->summary)];
    PimHit h;
    if (!t)
        return;
    snprintf(uid, sizeof(uid), "%s", t->uid);     /* (the list read again under the window: T not kept) */
    snprintf(summary, sizeof(summary), "%s", t->summary);
    if (pimui_links(app.trace ? "REMINDERS" : NULL, PIM_REMINDERS, uid, summary, &h))
        pimui_go(&h, PIM_REMINDERS, show_uid);
}

/* ---- the round ---- */

static void on_tick(AxControl *s, void *d)
{
    double now = pimui_now();
    if (app.in_tick || pimui_busy())
        return;                         /* (a dialog is up: its work waits for it) */
    app.in_tick = 1;
    if (app.show_due) {                 /* (--show: once the window runs) */
        show_uid(app.show_due);
        app.show_due = NULL;
    }
    if (app.list_due) {
        app.list_due = 0;
        fill_list();
    }
    if (pimui_update(app.sync, now))
        reload();
    else if (strcmp(pimui_status(app.sync), app.sync_shown) != 0)
        fill_list();
    if (now - app.checked > 2) {
        app.checked = now;
        if (pim_version() != app.version) {
            trace("the reminders changed: read again");
            reload();
        }
    }
    app.in_tick = 0;
}

/* ---- the form ---- */

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    int prio = ax_item_index(app.priority);
    ax_set_caption(app.form, T("TXT_REMINDERS"));
    ax_set_caption(app.show_done, T("TXT_SHOW_DONE"));
    ax_set_caption(app.l_title, T("TXT_TITLE"));
    ax_set_caption(app.l_due, T("TXT_DUE"));
    ax_set_caption(app.due, T("TXT_DUE_CHECK"));
    ax_set_hint(app.due_date, T("TXT_DUE_HINT"));
    ax_set_hint(app.due_time, T("TXT_DUE_HINT"));
    ax_set_caption(app.l_priority, T("TXT_PRIORITY"));
    ax_items_clear(app.priority);
    ax_items_add(app.priority, T("TXT_NONE"));
    ax_items_add(app.priority, T("TXT_HIGH"));
    ax_items_add(app.priority, T("TXT_MEDIUM"));
    ax_items_add(app.priority, T("TXT_LOW"));
    ax_set_item_index(app.priority, prio < 0 ? 0 : prio);
    ax_set_caption(app.l_notes, T("TXT_NOTES"));
    ax_set_caption(app.b_new, T("TXT_NEW"));
    ax_set_caption(app.b_delete, T("TXT_DELETE"));
    ax_set_caption(app.b_save, T("TXT_SAVE"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_new, T("TXT_NEW_REMINDER"));
    ax_set_caption(app.m_sync, T("TXT_PIM_SYNC_NOW"));
    ax_set_caption(app.m_account, T("TXT_PIM_ACCOUNT_DOTS"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_edit, T("TXT_EDIT"));
    ax_set_caption(app.m_save, T("TXT_SAVE"));
    ax_set_caption(app.m_toggle, T("TXT_TOGGLE_DONE"));
    ax_set_caption(app.m_delete, T("TXT_DELETE_REMINDER"));
    ax_set_caption(app.m_everywhere, T("TXT_PIM_FIND_DOTS"));
    ax_set_caption(app.m_links, T("TXT_PIM_LINKS_DOTS"));
    if (s)                              /* (a language changed: the list's words too) */
        fill_list();
}

static AxControl *button(const char *name, int x, int y, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, app.form, name);
    ax_set_bounds(b, x, y, 90, 28);
    ax_on_click(b, fn, NULL);
    return b;
}

static AxControl *label(const char *name, int y)
{
    AxControl *l = ax_create(AX_LABEL, app.form, name);
    ax_set_bounds(l, 284, y + 3, 80, 20);
    return l;
}

static AxControl *item(AxControl *menu, const char *name, const char *keys, AxNotifyEvent fn)
{
    AxControl *it = ax_create(AX_MENUITEM, menu, name);
    if (keys)
        ax_set_short_cut(it, keys);
    if (fn)
        ax_on_click(it, fn, NULL);
    return it;
}

static void separator(AxControl *menu, const char *name)
{
    ax_set_caption(ax_create(AX_MENUITEM, menu, name), "-");
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "RemindersForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, 714, 486);
    ax_set_left(f, 90);
    ax_set_top(f, 60);

    app.list = ax_create(AX_CHECKLISTBOX, f, "Reminders");
    ax_set_bounds(app.list, 10, 10, 260, 360);
    ax_set_anchors(app.list, AX_AKLEFT | AX_AKTOP | AX_AKBOTTOM);
    ax_on_click(app.list, on_select, NULL);
    ax_on_click_check(app.list, on_check, NULL);
    app.show_done = ax_create(AX_CHECKBOX, f, "ShowDone");
    ax_set_bounds(app.show_done, 10, 376, 260, 22);
    ax_set_anchors(app.show_done, AX_AKLEFT | AX_AKBOTTOM);
    ax_on_click(app.show_done, on_show_done, NULL);
    app.count = ax_create(AX_LABEL, f, "Count");
    ax_set_bounds(app.count, 10, 404, 260, 18);
    ax_set_anchors(app.count, AX_AKLEFT | AX_AKBOTTOM);
    app.status = ax_create(AX_LABEL, f, "SyncStatus");
    ax_set_bounds(app.status, 10, 424, 260, 18);
    ax_set_anchors(app.status, AX_AKLEFT | AX_AKBOTTOM);
    ax_set_font(app.status, NULL, 8, -1);
    app.b_new = button("New", 10, 448, on_new);
    app.b_delete = button("Delete", 106, 448, on_delete);
    ax_set_anchors(app.b_new, AX_AKLEFT | AX_AKBOTTOM);
    ax_set_anchors(app.b_delete, AX_AKLEFT | AX_AKBOTTOM);

    app.l_title = label("TitleLabel", 10);
    app.title = ax_create(AX_EDIT, f, "Title");
    ax_set_bounds(app.title, 370, 10, 330, 24);
    ax_set_anchors(app.title, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    ax_set_focus_control(app.l_title, app.title);
    app.l_due = label("DueLabel", 42);
    app.due = ax_create(AX_CHECKBOX, f, "OnADay");
    ax_set_bounds(app.due, 370, 43, 120, 22);
    app.due_date = ax_create(AX_EDIT, f, "DueDate");
    ax_set_bounds(app.due_date, 496, 42, 110, 24);
    app.due_time = ax_create(AX_EDIT, f, "DueTime");
    ax_set_bounds(app.due_time, 612, 42, 70, 24);
    app.l_priority = label("PriorityLabel", 74);
    app.priority = ax_create(AX_COMBOBOX, f, "Priority");
    ax_set_style(app.priority, AX_CSDROPDOWNLIST);
    ax_set_bounds(app.priority, 370, 74, 160, 24);
    ax_set_focus_control(app.l_priority, app.priority);
    app.l_notes = label("NotesLabel", 106);
    app.note = ax_create(AX_MEMO, f, "Notes");
    ax_set_bounds(app.note, 370, 106, 330, 160);
    ax_set_anchors(app.note, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    ax_set_scroll_bars(app.note, AX_SSVERTICAL);
    ax_set_focus_control(app.l_notes, app.note);
    app.b_save = button("Save", 610, 278, on_save);
    ax_set_anchors(app.b_save, AX_AKTOP | AX_AKRIGHT);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_new = item(app.m_file, "NewItem", "Ctrl+N", on_new);
    separator(app.m_file, "Line1");
    app.m_sync = item(app.m_file, "SyncItem", "Ctrl+R", on_sync);
    app.m_account = item(app.m_file, "AccountItem", NULL, on_account);
    separator(app.m_file, "Line2");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_edit = item(menu, "EditMenu", NULL, NULL);
    app.m_save = item(app.m_edit, "SaveItem", "Ctrl+S", on_save);
    app.m_toggle = item(app.m_edit, "ToggleItem", "Ctrl+K", on_toggle);
    app.m_delete = item(app.m_edit, "DeleteItem", "Ctrl+D", on_delete);
    app.m_everywhere = item(app.m_edit, "EverywhereItem", "Ctrl+Shift+F", on_everywhere);
    app.m_links = item(app.m_edit, "LinksItem", "Ctrl+L", on_links);
    ax_set_menu(f, menu);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, on_tick, NULL);
    ax_set_enabled(app.timer, 1);

    relabel(NULL, NULL);
    ax_on_language_change(f, relabel, NULL);
    ax_set_focus(app.list);
}

int main(int argc, char **argv)
{
    app.trace = getenv("AXTRACE") != NULL;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "REMINDERS: no AES\n");
        return 1;
    }
    words();
    app.sync = pimui_create(PIM_REMINDERS, app.trace, "REMINDERS");
    make_form();
    reload();
    app.checked = pimui_now();
    app.show_due = pimui_show_arg(argc, argv);
    trace("ready, %u reminders", (unsigned)app.todos.n);
    ax_run();
    trace("ended");
    pimui_destroy(&app.sync);
    pim_todos_free(&app.todos);
    ax_done();
    return 0;
}
