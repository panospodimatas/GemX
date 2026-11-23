/*
 * calendar.c - CALENDAR.PRG, GemX's calendar (X11d2; D23): libpim's events in a NAppGUI window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     CALENDAR [file.ics ...]
 *
 * One window: the month as a grid of six weeks, Monday first (a click selects a day, a double click makes an
 * event on it; the arrows move the selected day, Page Up and Page Down the month), and beside it the selected
 * day's events with New, Edit and Delete.  An event's dialog: its title, place, all-day or its times, its
 * repetition (none, daily, weekly, monthly, yearly, or the file's own rule kept), its notes.  The events are
 * libpim's (lib/pim: a file each under ~/.local/share/gemx/pim/calendar, the times in their zones, shown in
 * the machine's); .ics files named on the command line (the Desktop's documents) and File > Import are
 * imported, File > Export writes the whole calendar as one .ics.  The folder is read again when it changes
 * (a sync, another program).
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New event... ^N, Import..., Export..., Sync now ^R, Account..., Quit ^Q
 *   Edit: Edit event... ^E, Delete event
 *   View: Today ^T, Previous month, Next month
 *
 * Its words are NAppGUI's resources (res/res_calendar: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("CALENDAR: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <ucontext.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "pim.h"
#include "pimui.h"
#include "res_pimui.h"
#include "res_calendar.h"

#define TAG0 1000
/* the grid's keys and clicks ask for a dialog; it opens at the next round (i_update): a modal window run
 * inside a view's own key or mouse event ends the program when it closes (NAppGUI's GTK view, X11d2) */
enum { DUE_NONE, DUE_NEW, DUE_EDIT, DUE_DELETE };
#define DAY_MAX 64

typedef struct _app_t {
    Window *window;
    Menu *menu;
    View *grid;
    Label *title, *day, *zone;
    ListBox *list;
    Font *font, *small, *bold;
    PimEvents events;
    PimOccurrence *occ;
    size_t nocc;
    int year, month;                    /* the month shown */
    int sy, sm, sd;                     /* the day selected */
    time_t from;                        /* the grid's first day's midnight */
    size_t day_occ[DAY_MAX];            /* the list's rows: their occurrences */
    uint32_t nday;
    PimUI *sync;                        /* the account and its sync (apps/pimui) */
    char sync_shown[300];
    bool_t trace, args_due;
    int due;                            /* a dialog the grid asked for, opened at the next round (DUE_...) */
    time_t dir_mtime;
    real64_t checked;
    const char_t *lang_mark;
} App;

static App *i_APP;
static void i_zone_line(App *app);

/* the language: LANG's (D19), as Notepad's */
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
    printf("CALENDAR: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* a crash on the standard error (the gates', NAPPGUI_TRACE): the faulting instruction's object and offset, the
 * address it touched, and the words on the stack that point into code (the callers, and some noise) -- for
 * llvm-addr2line on the build machine */
static void i_where(const char *what, uintptr_t ip)
{
    Dl_info di;
    if (ip && dladdr((void *)ip, &di) && di.dli_fname)
        fprintf(stderr, "CALENDAR: %s %s+0x%lx %s\n", what, di.dli_fname, (unsigned long)(ip - (uintptr_t)di.dli_fbase),
                di.dli_sname ? di.dli_sname : "");
}

static void i_crash(int sig, siginfo_t *si, void *ctx)
{
    ucontext_t *uc = ctx;
#if defined(__aarch64__)
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.sp;
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    i_where("faulted in", (uintptr_t)uc->uc_mcontext.pc);
    i_where("called from", (uintptr_t)uc->uc_mcontext.regs[30]);
#elif defined(__arm__)
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.arm_sp;
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    i_where("faulted in", (uintptr_t)uc->uc_mcontext.arm_pc);
    i_where("called from", (uintptr_t)uc->uc_mcontext.arm_lr);
#else
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.gregs[REG_RSP];
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    i_where("faulted in", (uintptr_t)uc->uc_mcontext.gregs[REG_RIP]);
#endif
    for (int k = 0; k < 400; k++) {
        Dl_info di;
        uintptr_t w = sp[k];
        if (w > 0x10000 && dladdr((void *)w, &di) && di.dli_fname && di.dli_sname)
            i_where("stack", w);
    }
    fflush(stderr);
    signal(sig, SIG_DFL);
    raise(sig);
}

static const char *i_home(void)
{
    const char *h = getenv("HOME");
    return h && h[0] == '/' ? h : "/";
}

/* ---- days ---------------------------------------------------------------------------------------------------- */

static time_t i_midnight(int y, int m, int d)
{
    struct tm tm = { 0 };
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

/* Y-M-D moved by N days (mktime's normalising) */
static void i_add_days(int *y, int *m, int *d, int n)
{
    struct tm tm = { 0 };
    tm.tm_year = *y - 1900;
    tm.tm_mon = *m - 1;
    tm.tm_mday = *d + n;
    tm.tm_hour = 12;
    tm.tm_isdst = -1;
    mktime(&tm);
    *y = tm.tm_year + 1900;
    *m = tm.tm_mon + 1;
    *d = tm.tm_mday;
}

static void i_date_of(time_t t, int *y, int *m, int *d)
{
    struct tm tm;
    localtime_r(&t, &tm);
    *y = tm.tm_year + 1900;
    *m = tm.tm_mon + 1;
    *d = tm.tm_mday;
}

static int i_days_in(int y, int m)
{
    static const int n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}

static const char *i_month_name(int m)
{
    const char *const names[] = { TXT_M1, TXT_M2, TXT_M3, TXT_M4, TXT_M5, TXT_M6, TXT_M7, TXT_M8, TXT_M9,
                                         TXT_M10, TXT_M11, TXT_M12 };
    return gui_text(names[m - 1]);
}

/* the grid's cell K (0 ... 41) as a date */
static void i_cell_date(const App *app, int k, int *y, int *m, int *d)
{
    struct tm tm;
    localtime_r(&app->from, &tm);
    *y = tm.tm_year + 1900;
    *m = tm.tm_mon + 1;
    *d = tm.tm_mday;
    i_add_days(y, m, d, k);
}

static bool_t i_meets(const PimOccurrence *o, time_t d0, time_t d1)
{
    return o->start < d1 && (o->end > d0 || (o->end == o->start && o->start >= d0));
}

static void i_hm(time_t t, char *out, size_t n)
{
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(out, n, "%H:%M", &tm);
}

/* ---- the events ---------------------------------------------------------------------------------------------- */

static time_t i_dir_mtime(void)
{
    struct stat st;
    return stat(pim_dir(PIM_CALENDAR), &st) == 0 ? st.st_mtime : 0;
}

static void i_fill_day(App *app)
{
    time_t d0 = i_midnight(app->sy, app->sm, app->sd), d1;
    int y = app->sy, m = app->sm, d = app->sd;
    char text[400], line[1024] = "";
    i_add_days(&y, &m, &d, 1);
    d1 = i_midnight(y, m, d);
    listbox_clear(app->list);
    app->nday = 0;
    for (size_t k = 0; k < app->nocc && app->nday < DAY_MAX; k++) {
        const PimOccurrence *o = &app->occ[k];
        if (!i_meets(o, d0, d1))
            continue;
        if (o->ev->allday) {
            snprintf(text, sizeof(text), "%s   %s", gui_text(TXT_ALL_DAY), o->ev->summary);
        } else {
            char a[8], b[8];
            i_hm(o->start, a, sizeof(a));
            i_hm(o->end, b, sizeof(b));
            snprintf(text, sizeof(text), "%s\xe2\x80\x93%s   %s", a, b, o->ev->summary);
        }
        listbox_add_elem(app->list, text, NULL);
        app->day_occ[app->nday++] = k;
        if (strlen(line) + strlen(o->ev->summary) + 4 < sizeof(line)) {
            if (line[0])
                strcat(line, " | ");
            strcat(line, o->ev->summary);
        }
    }
    if (app->nday)
        listbox_select(app->list, 0, TRUE);
    snprintf(text, sizeof(text), "%d %s %d%s", app->sd, i_month_name(app->sm), app->sy,
             app->nday ? "" : "");
    label_text(app->day, app->nday ? text : text);
    i_trace(app, "day %04d-%02d-%02d, %u events%s%s", app->sy, app->sm, app->sd, (unsigned)app->nday,
            line[0] ? ": " : "", line);
}

static void i_reload(App *app)
{
    char text[128];
    int y = app->year, m = app->month, d = 1;
    struct tm tm;
    time_t first = i_midnight(app->year, app->month, 1);
    localtime_r(&first, &tm);
    i_add_days(&y, &m, &d, -((tm.tm_wday + 6) % 7));      /* back to its week's Monday */
    app->from = i_midnight(y, m, d);
    i_add_days(&y, &m, &d, 42);
    free(app->occ);
    app->occ = NULL;
    pim_events_free(&app->events);
    pim_events_load(&app->events);
    app->nocc = pim_occurrences(&app->events, app->from, i_midnight(y, m, d), &app->occ);
    app->dir_mtime = i_dir_mtime();
    snprintf(text, sizeof(text), gui_text(TXT_MONTH_YEAR), i_month_name(app->month), app->year);
    label_text(app->title, text);
    i_zone_line(app);
    i_fill_day(app);
    view_update(app->grid);
}

/* the line under the list: the zone, and the sync's state */
static void i_zone_line(App *app)
{
    char text[500];
    const char *st = app->sync ? pimui_status(app->sync) : "";
    snprintf(text, sizeof(text), gui_text(TXT_ZONE), pim_zone());
    if (st[0])
        snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n%s", st);
    label_text(app->zone, text);
    snprintf(app->sync_shown, sizeof(app->sync_shown), "%s", st);
}

static void i_show_month(App *app, int y, int m)
{
    if (m < 1) {
        m = 12;
        y--;
    } else if (m > 12) {
        m = 1;
        y++;
    }
    app->year = y;
    app->month = m;
    if (app->sy != y || app->sm != m) {     /* the selected day the same day of the new month (or its last) */
        app->sy = y;
        app->sm = m;
        if (app->sd > i_days_in(y, m))
            app->sd = i_days_in(y, m);
    }
    i_trace(app, "month %04d-%02d", y, m);
    i_reload(app);
}

static void i_select(App *app, int y, int m, int d)
{
    app->sy = y;
    app->sm = m;
    app->sd = d;
    if (y != app->year || m != app->month)
        i_show_month(app, y, m);
    else {
        i_fill_day(app);
        view_update(app->grid);
    }
}

/* ---- dialogs ------------------------------------------------------------------------------------------------- */

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static Button *i_first;

static Layout *i_buttons(Window *window, int n, const char *const *names)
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
            i_first = b;
    }
    layout_hexpand(row, 0);
    return row;
}

static Label *i_label(const char *text)
{
    Label *l = label_create();
    label_text(l, text);
    return l;
}

static int i_run(Window *window, Window *parent)
{
    V2Df o = window_get_origin(parent);
    S2Df ps = window_get_size(parent);
    uint32_t r;
    window_origin(window, v2df(o.x + ps.width / 6, o.y + ps.height / 8));
    r = window_modal(window, parent);
    window_hide(window);
    window_destroy(&window);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static int i_ask(App *app, const char *text, int n, const char *const *names)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2);
    Label *l = i_label(text);
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, i_buttons(w, n, names), 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 320);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, i_first);
    window_title(w, gui_text(TXT_CALENDAR));
    return i_run(w, app->window);
}

static void i_message(App *app, const char *text)
{
    const char *const ok[] = { TXT_OK };
    i_ask(app, text, 1, ok);
}

static bool_t i_parse_date(const char *s, int *y, int *m, int *d)
{
    return sscanf(s, "%d-%d-%d", y, m, d) == 3 && *y >= 1900 && *y < 2200 && *m >= 1 && *m <= 12 && *d >= 1 &&
           *d <= i_days_in(*y, *m);
}

static bool_t i_parse_time(const char *s, int *h, int *mi)
{
    return sscanf(s, "%d:%d", h, mi) == 2 && *h >= 0 && *h < 24 && *mi >= 0 && *mi < 60;
}

static const char *const i_rules[] = { "", "FREQ=DAILY", "FREQ=WEEKLY", "FREQ=MONTHLY", "FREQ=YEARLY" };

/* the event's dialog: E changed and saved (TRUE), deleted (*deleted), or nothing */
static bool_t i_event_dialog(App *app, PimEvent *e, bool_t is_new, bool_t *deleted)
{
    const char *const new_names[] = { TXT_SAVE, TXT_CANCEL };
    const char *const old_names[] = { TXT_SAVE, TXT_DELETE, TXT_CANCEL };
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *f = layout_create(2, 7), *starts = layout_create(2, 1),
           *ends = layout_create(2, 1);
    Edit *title = edit_create(), *place = edit_create(), *sdate = edit_create(), *stime = edit_create(),
         *edate = edit_create(), *etime = edit_create(), *notes = edit_multiline();
    Button *allday = button_check();
    PopUp *repeat = popup_create();
    char buf[64], custom[320];
    int y, m, d, h, mi, r, rule = 0, n = is_new ? 2 : 3;
    bool_t saved = FALSE;
    struct tm tm;
    time_t end_shown = e->allday && e->end > e->start ? e->end - 1 : e->end;

    *deleted = FALSE;
    edit_text(title, e->summary);
    edit_text(place, e->location);
    localtime_r(&e->start, &tm);
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    edit_text(sdate, buf);
    strftime(buf, sizeof(buf), "%H:%M", &tm);
    edit_text(stime, buf);
    localtime_r(&end_shown, &tm);
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    edit_text(edate, buf);
    strftime(buf, sizeof(buf), "%H:%M", &tm);
    edit_text(etime, buf);
    edit_text(notes, e->description ? e->description : "");
    button_text(allday, TXT_ALL_DAY_CHECK);
    button_state(allday, e->allday ? ekGUI_ON : ekGUI_OFF);
    popup_add_elem(repeat, TXT_NEVER, NULL);
    popup_add_elem(repeat, TXT_DAILY, NULL);
    popup_add_elem(repeat, TXT_WEEKLY, NULL);
    popup_add_elem(repeat, TXT_MONTHLY, NULL);
    popup_add_elem(repeat, TXT_YEARLY, NULL);
    for (int k = 0; k < 5; k++)
        if (!strcmp(e->rrule, i_rules[k]))
            rule = k;
    if (e->rrule[0] && rule == 0) {             /* a rule of the file's own: kept unless another is chosen */
        snprintf(custom, sizeof(custom), gui_text(TXT_CUSTOM), e->rrule);
        popup_add_elem(repeat, custom, NULL);
        rule = 5;
    }
    popup_selected(repeat, (uint32_t)rule);

    layout_edit(starts, sdate, 0, 0);
    layout_edit(starts, stime, 1, 0);
    layout_hsize(starts, 0, 110);
    layout_hsize(starts, 1, 70);
    layout_hmargin(starts, 0, 6);
    layout_edit(ends, edate, 0, 0);
    layout_edit(ends, etime, 1, 0);
    layout_hsize(ends, 0, 110);
    layout_hsize(ends, 1, 70);
    layout_hmargin(ends, 0, 6);
    layout_label(f, i_label(TXT_TITLE_LABEL), 0, 0);
    layout_edit(f, title, 1, 0);
    layout_label(f, i_label(TXT_LOCATION_LABEL), 0, 1);
    layout_edit(f, place, 1, 1);
    layout_button(f, allday, 1, 2);
    layout_label(f, i_label(TXT_STARTS_LABEL), 0, 3);
    layout_layout(f, starts, 1, 3);
    layout_label(f, i_label(TXT_ENDS_LABEL), 0, 4);
    layout_layout(f, ends, 1, 4);
    layout_label(f, i_label(TXT_REPEAT_LABEL), 0, 5);
    layout_popup(f, repeat, 1, 5);
    layout_label(f, i_label(TXT_NOTES_LABEL), 0, 6);
    layout_edit(f, notes, 1, 6);
    layout_halign(f, 1, 3, ekLEFT);
    layout_halign(f, 1, 4, ekLEFT);
    layout_halign(f, 1, 5, ekLEFT);
    layout_valign(f, 0, 6, ekTOP);
    layout_hsize(f, 1, 300);
    layout_vsize(f, 6, 70);
    layout_hmargin(f, 0, 10);
    for (uint32_t k = 0; k < 6; k++)
        layout_vmargin(f, k, 6);
    layout_layout(main, f, 0, 0);
    layout_layout(main, i_buttons(w, n, is_new ? new_names : old_names), 0, 1);
    layout_vmargin(main, 0, 14);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, i_first);
    window_title(w, gui_text(is_new ? TXT_NEW_EVENT : TXT_EVENT));
    window_focus(w, guicontrol(title));
    for (;;) {
        V2Df o = window_get_origin(app->window);
        S2Df ps = window_get_size(app->window);
        uint32_t t;
        window_origin(w, v2df(o.x + ps.width / 6, o.y + ps.height / 10));
        t = window_modal(w, app->window);
        r = t >= TAG0 ? (int)(t - TAG0) : -1;
        if (r == n - 1 || r < 0)
            break;                              /* Cancel, Escape */
        if (r == 1) {                           /* Delete */
            char q[400];
            const char *const yn[] = { TXT_DELETE, TXT_CANCEL };
            window_hide(w);
            snprintf(q, sizeof(q), gui_text(e->rrule[0] ? TXT_DELETE_SERIES : TXT_DELETE_ASK), e->summary);
            if (i_ask(app, q, 2, yn) == 0) {
                *deleted = pim_event_delete(e->uid) == 0;
                break;
            }
            continue;
        }
        /* Save: the fields read and checked */
        bool_t ad = button_get_state(allday) == ekGUI_ON;
        int y2, m2, d2, h2 = 0, mi2 = 0;
        h = mi = 0;
        if (!i_parse_date(edit_get_text(sdate), &y, &m, &d) || !i_parse_date(edit_get_text(edate), &y2, &m2, &d2) ||
            (!ad && (!i_parse_time(edit_get_text(stime), &h, &mi) || !i_parse_time(edit_get_text(etime), &h2, &mi2)))) {
            i_message(app, gui_text(TXT_BAD_DATE));
            continue;
        }
        struct tm a = { 0 }, b = { 0 };
        a.tm_year = y - 1900, a.tm_mon = m - 1, a.tm_mday = d, a.tm_hour = h, a.tm_min = mi, a.tm_isdst = -1;
        b.tm_year = y2 - 1900, b.tm_mon = m2 - 1, b.tm_mday = d2, b.tm_hour = h2, b.tm_min = mi2, b.tm_isdst = -1;
        time_t s = mktime(&a), en = mktime(&b);
        if (ad)
            en = i_midnight(y2, m2, d2 + 1);    /* (the day after the last: mktime normalises) */
        if (en < s || (ad && en <= s)) {
            i_message(app, gui_text(TXT_BAD_END));
            continue;
        }
        snprintf(e->summary, sizeof(e->summary), "%s", edit_get_text(title)[0] ? edit_get_text(title)
                                                                                 : gui_text(TXT_UNTITLED_EVENT));
        snprintf(e->location, sizeof(e->location), "%s", edit_get_text(place));
        free(e->description);
        e->description = edit_get_text(notes)[0] ? strdup(edit_get_text(notes)) : NULL;
        if (e->allday != ad)
            e->tzid[0] = 0;                     /* (libpim sets the person's zone for times) */
        e->allday = ad;
        e->start = s;
        e->end = en;
        rule = (int)popup_get_selected(repeat);
        if (rule < 5)
            snprintf(e->rrule, sizeof(e->rrule), "%s", i_rules[rule]);
        if (pim_event_save(e) != 0) {
            i_message(app, gui_text(TXT_NOT_SAVED));
            continue;
        }
        saved = TRUE;
        break;
    }
    window_hide(w);
    window_destroy(&w);
    return saved;
}

/* ---- actions ------------------------------------------------------------------------------------------------- */

static void i_new_event(App *app)
{
    PimEvent e;
    struct tm tm = { 0 };
    bool_t deleted;
    memset(&e, 0, sizeof(e));
    tm.tm_year = app->sy - 1900;
    tm.tm_mon = app->sm - 1;
    tm.tm_mday = app->sd;
    tm.tm_hour = 9;
    tm.tm_isdst = -1;
    e.start = mktime(&tm);
    e.end = e.start + 3600;
    snprintf(e.summary, sizeof(e.summary), "%s", gui_text(TXT_UNTITLED_EVENT));
    if (i_event_dialog(app, &e, TRUE, &deleted)) {
        char when[32];
        struct tm st;
        localtime_r(&e.start, &st);
        strftime(when, sizeof(when), e.allday ? "%Y-%m-%d" : "%Y-%m-%d %H:%M", &st);
        i_trace(app, "saved %s \"%s\" %s%s%s", e.uid, e.summary, when, e.rrule[0] ? " " : "", e.rrule);
    }
    pim_event_clear(&e);
    i_reload(app);
}

/* the list's selected event (the day's first when none is) */
static PimEvent *i_selected_event(App *app)
{
    uint32_t k = listbox_get_selected(app->list);
    if (!app->nday)
        return NULL;
    if (k >= app->nday)
        k = 0;
    return (PimEvent *)app->occ[app->day_occ[k]].ev;
}

static void i_edit_event(App *app)
{
    PimEvent *e = i_selected_event(app);
    bool_t deleted;
    if (!e)
        return;
    if (i_event_dialog(app, e, FALSE, &deleted)) {
        char when[32];
        struct tm st;
        localtime_r(&e->start, &st);
        strftime(when, sizeof(when), e->allday ? "%Y-%m-%d" : "%Y-%m-%d %H:%M", &st);
        i_trace(app, "saved %s \"%s\" %s%s%s", e->uid, e->summary, when, e->rrule[0] ? " " : "", e->rrule);
    } else if (deleted) {
        i_trace(app, "deleted %s", e->uid);
    }
    i_reload(app);
}

static void i_delete_event(App *app)
{
    PimEvent *e = i_selected_event(app);
    const char *const yn[] = { TXT_DELETE, TXT_CANCEL };
    char q[400];
    if (!e)
        return;
    snprintf(q, sizeof(q), gui_text(e->rrule[0] ? TXT_DELETE_SERIES : TXT_DELETE_ASK), e->summary);
    if (i_ask(app, q, 2, yn) == 0 && pim_event_delete(e->uid) == 0)
        i_trace(app, "deleted %s", e->uid);
    i_reload(app);
}

static void i_import(App *app, const char *path)
{
    char text[600];
    int n = pim_ics_import(path);
    i_trace(app, "imported %d from %s", n, path);
    i_reload(app);
    if (n < 0)
        snprintf(text, sizeof(text), gui_text(TXT_NOT_READ), path);
    else
        snprintf(text, sizeof(text), gui_text(TXT_IMPORTED), n, path);
    i_message(app, text);
}

static void i_mNew(App *app, Event *e) { unref(e); i_new_event(app); }
static void i_mEdit(App *app, Event *e) { unref(e); i_edit_event(app); }
static void i_mDelete(App *app, Event *e) { unref(e); i_delete_event(app); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }
static void i_mSync(App *app, Event *e) { unref(e); pimui_sync(app->sync, app->window); }
static void i_mAccount(App *app, Event *e) { unref(e); pimui_account(app->sync, app->window); }
static void i_mPrev(App *app, Event *e) { unref(e); i_show_month(app, app->year, app->month - 1); }
static void i_mNext(App *app, Event *e) { unref(e); i_show_month(app, app->year, app->month + 1); }

static void i_mToday(App *app, Event *e)
{
    int y, m, d;
    unref(e);
    i_date_of(time(NULL), &y, &m, &d);
    i_select(app, y, m, d);
}

static void i_mImport(App *app, Event *e)
{
    const char_t *types[] = { "ics" };
    const char_t *path;
    unref(e);
    path = comwin_open_file(app->window, gui_text(TXT_IMPORT), types, 1, i_home(), NULL);
    if (path)
        i_import(app, path);
}

static void i_mExport(App *app, Event *e)
{
    const char_t *types[] = { "ics" };
    const char_t *path;
    char text[600];
    unref(e);
    path = comwin_save_file(app->window, gui_text(TXT_EXPORT), types, 1, i_home(), "calendar.ics");
    if (!path)
        return;
    int n = pim_ics_export(path);
    i_trace(app, "exported %d to %s", n, path);
    if (n < 0)
        snprintf(text, sizeof(text), gui_text(TXT_NOT_SAVED));
    else
        snprintf(text, sizeof(text), gui_text(TXT_EXPORTED), n, path);
    i_message(app, text);
}

/* ---- the month's grid ---------------------------------------------------------------------------------------- */

#define HEAD 22.f

static void i_OnDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    const char *const days[] = { TXT_D1, TXT_D2, TXT_D3, TXT_D4, TXT_D5, TXT_D6, TXT_D7 };
    real32_t cw = p->width / 7, ch = (p->height - HEAD) / 6;
    int ty, tm_, td;
    i_date_of(time(NULL), &ty, &tm_, &td);
    draw_fill_color(p->ctx, color_rgb(255, 255, 255));
    draw_rect(p->ctx, ekFILL, 0, 0, p->width, p->height);
    draw_font(p->ctx, app->font);
    draw_text_color(p->ctx, color_rgb(64, 64, 64));
    draw_text_halign(p->ctx, ekCENTER);
    for (int k = 0; k < 7; k++) {
        draw_text_width(p->ctx, cw);
        draw_text(p->ctx, gui_text(days[k]), cw * (real32_t)k, 3);
    }
    draw_text_halign(p->ctx, ekLEFT);
    draw_line_color(p->ctx, color_rgb(176, 176, 176));
    for (int k = 0; k < 42; k++) {
        int y, m, d, c = k % 7, r = k / 7;
        real32_t x0 = cw * (real32_t)c, y0 = HEAD + ch * (real32_t)r;
        char num[8];
        i_cell_date(app, k, &y, &m, &d);
        bool_t sel = y == app->sy && m == app->sm && d == app->sd, today = y == ty && m == tm_ && d == td;
        color_t bg = sel ? color_rgb(204, 224, 255) : m != app->month ? color_rgb(240, 240, 240) : color_rgb(255, 255, 255);
        draw_fill_color(p->ctx, bg);
        draw_rect(p->ctx, ekFILL, x0, y0, cw, ch);
        draw_rect(p->ctx, ekSTROKE, x0, y0, cw, ch);
        if (today) {
            draw_fill_color(p->ctx, color_rgb(208, 32, 32));
            draw_rect(p->ctx, ekFILL, x0 + 2, y0 + 2, 22, 16);
        }
        snprintf(num, sizeof(num), "%d", d);
        draw_font(p->ctx, today ? app->bold : app->font);
        draw_text_color(p->ctx, today ? color_rgb(255, 255, 255) : m != app->month ? color_rgb(150, 150, 150)
                                                                                   : color_rgb(0, 0, 0));
        draw_text_width(p->ctx, -1);
        draw_text(p->ctx, num, x0 + 5, y0 + 3);
        /* the day's events, as many as fit */
        time_t d0 = i_midnight(y, m, d);
        int y1 = y, m1 = m, dd1 = d, shown = 0, total = 0, limit, more;
        size_t mine[48];
        i_add_days(&y1, &m1, &dd1, 1);
        time_t d1 = i_midnight(y1, m1, dd1);
        int fit = (int)((ch - 20) / 15);
        for (size_t o = 0; o < app->nocc && total < 48; o++)
            if (i_meets(&app->occ[o], d0, d1))
                mine[total++] = o;
        /* as many as fit, the last line "+N more" when they do not all */
        limit = total > fit ? (fit > 1 ? fit - 1 : 0) : total;
        more = total - limit;
        draw_font(p->ctx, app->small);
        draw_text_width(p->ctx, cw - 6);
        draw_text_trim(p->ctx, ekELLIPEND);
        for (int i = 0; i < limit; i++) {
            const PimOccurrence *oc = &app->occ[mine[i]];
            char text[300];
            real32_t ly = y0 + 20 + 15 * (real32_t)shown;
            if (oc->ev->allday) {
                draw_fill_color(p->ctx, color_rgb(128, 160, 255));
                draw_rect(p->ctx, ekFILL, x0 + 2, ly, cw - 4, 14);
                draw_text_color(p->ctx, color_rgb(255, 255, 255));
                snprintf(text, sizeof(text), "%s", oc->ev->summary);
            } else {
                char a[8];
                i_hm(oc->start, a, sizeof(a));
                draw_text_color(p->ctx, color_rgb(0, 0, 160));
                snprintf(text, sizeof(text), "%s %s", a, oc->ev->summary);
            }
            draw_text(p->ctx, text, x0 + 3, ly);
            shown++;
        }
        if (more) {
            char text[32];
            snprintf(text, sizeof(text), gui_text(TXT_MORE), more);
            draw_text_color(p->ctx, color_rgb(96, 96, 96));
            draw_text(p->ctx, text, x0 + 3, y0 + 20 + 15 * (real32_t)shown);
        }
        draw_text_trim(p->ctx, ekELLIPNONE);
    }
}

static void i_OnDown(App *app, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    S2Df size;
    view_get_size(app->grid, &size);
    if (p->y < HEAD)
        return;
    int c = (int)(p->x / (size.width / 7)), r = (int)((p->y - HEAD) / ((size.height - HEAD) / 6)), y, m, d;
    if (c < 0 || c > 6 || r < 0 || r > 5)
        return;
    i_cell_date(app, r * 7 + c, &y, &m, &d);
    i_select(app, y, m, d);
    if (p->count >= 2)
        app->due = DUE_NEW;
}

static void i_OnKeyDown(App *app, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    int y = app->sy, m = app->sm, d = app->sd, n = 0;
    switch (p->key) {
    case ekKEY_LEFT: n = -1; break;
    case ekKEY_RIGHT: n = 1; break;
    case ekKEY_UP: n = -7; break;
    case ekKEY_DOWN: n = 7; break;
    case ekKEY_PAGEUP:
        i_show_month(app, app->year, app->month - 1);
        return;
    case ekKEY_PAGEDOWN:
        i_show_month(app, app->year, app->month + 1);
        return;
    case ekKEY_RETURN:
        app->due = app->nday ? DUE_EDIT : DUE_NEW;
        return;
    case ekKEY_SUPR:                        /* Delete: the list's event, asked first */
        app->due = DUE_DELETE;
        return;
    default:
        return;
    }
    i_add_days(&y, &m, &d, n);
    i_select(app, y, m, d);
}

/* ---- the window ---------------------------------------------------------------------------------------------- */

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
    Menu *bar = menu_create(), *file = menu_create(), *edit = menu_create(), *view = menu_create();
    i_item(file, TXT_NEW_EVENT_DOTS, L(i_mNew), ekKEY_N, CTRL);
    i_item(file, TXT_IMPORT_DOTS, L(i_mImport), ekKEY_UNDEF, 0);
    i_item(file, TXT_EXPORT_DOTS, L(i_mExport), ekKEY_UNDEF, 0);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_PIM_SYNC_NOW, L(i_mSync), ekKEY_R, CTRL);
    i_item(file, TXT_PIM_ACCOUNT_DOTS, L(i_mAccount), ekKEY_UNDEF, 0);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(edit, TXT_EDIT_EVENT_DOTS, L(i_mEdit), ekKEY_E, CTRL);
    i_item(edit, TXT_DELETE_EVENT, L(i_mDelete), ekKEY_UNDEF, 0);
    i_item(view, TXT_TODAY, L(i_mToday), ekKEY_T, CTRL);
    i_item(view, TXT_PREV_MONTH, L(i_mPrev), ekKEY_UNDEF, 0);
    i_item(view, TXT_NEXT_MONTH, L(i_mNext), ekKEY_UNDEF, 0);
    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_EDIT, edit);
    i_menu_title(bar, TXT_VIEW, view);
    return bar;
}

static void i_OnNew(App *app, Event *e) { unref(e); i_new_event(app); }
static void i_OnEdit(App *app, Event *e) { unref(e); i_edit_event(app); }
static void i_OnDelete(App *app, Event *e) { unref(e); i_delete_event(app); }
static void i_OnPrev(App *app, Event *e) { unref(e); i_show_month(app, app->year, app->month - 1); }
static void i_OnNext(App *app, Event *e) { unref(e); i_show_month(app, app->year, app->month + 1); }
static void i_OnToday(App *app, Event *e) { i_mToday(app, e); }

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

static Button *i_push(const char *text, Listener *l)
{
    Button *b = button_push();
    button_text(b, text);
    button_OnClick(b, l);
    return b;
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 2), *top = layout_create(5, 1), *body = layout_create(2, 1),
           *side = layout_create(1, 4), *btns = layout_create(3, 1);
    uint32_t argc = osapp_argc();
    gui_respack(res_calendar_respack);
    i_ui_language();
    i_APP = app;
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    if (app->trace) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = i_crash;
        sa.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGBUS, &sa, NULL);
        sigaction(SIGABRT, &sa, NULL);
        sigaction(SIGILL, &sa, NULL);
    }
    app->sync = pimui_create(PIM_CALENDAR, app->trace, "CALENDAR");
    app->font = font_system(font_regular_size(), 0);
    app->small = font_system(font_small_size(), 0);
    app->bold = font_system(font_regular_size(), ekFBOLD);
    i_date_of(time(NULL), &app->sy, &app->sm, &app->sd);
    app->year = app->sy;
    app->month = app->sm;

    app->title = label_create();
    label_font(app->title, font_system(font_regular_size() + 4, ekFBOLD));
    label_text(app->title, "");
    layout_button(top, i_push("<", L(i_OnPrev)), 0, 0);
    layout_button(top, i_push(">", L(i_OnNext)), 1, 0);
    layout_button(top, i_push(TXT_TODAY, L(i_OnToday)), 2, 0);
    layout_label(top, app->title, 3, 0);
    layout_hmargin(top, 0, 4);
    layout_hmargin(top, 1, 8);
    layout_hmargin(top, 2, 16);
    layout_hexpand(top, 3);
    layout_halign(top, 3, 0, ekJUSTIFY);          /* (the labels made empty: their cells the room there is) */

    app->grid = view_create();
    view_size(app->grid, s2df(560, 430));
    view_OnDraw(app->grid, listener(app, i_OnDraw, App));
    view_OnDown(app->grid, listener(app, i_OnDown, App));
    view_OnKeyDown(app->grid, listener(app, i_OnKeyDown, App));

    app->day = label_create();
    label_font(app->day, font_system(font_regular_size(), ekFBOLD));
    label_text(app->day, "");
    app->list = listbox_create();
    listbox_size(app->list, s2df(230, 330));
    app->zone = label_create();
    label_font(app->zone, app->small);
    label_text(app->zone, "");
    layout_button(btns, i_push(TXT_NEW, L(i_OnNew)), 0, 0);
    layout_button(btns, i_push(TXT_EDIT_BUTTON, L(i_OnEdit)), 1, 0);
    layout_button(btns, i_push(TXT_DELETE, L(i_OnDelete)), 2, 0);
    layout_hmargin(btns, 0, 6);
    layout_hmargin(btns, 1, 6);
    layout_label(side, app->day, 0, 0);
    layout_listbox(side, app->list, 0, 1);
    layout_layout(side, btns, 0, 2);
    layout_label(side, app->zone, 0, 3);
    layout_vmargin(side, 0, 6);
    layout_vmargin(side, 1, 8);
    layout_vmargin(side, 2, 8);
    layout_vexpand(side, 1);
    layout_halign(side, 0, 2, ekLEFT);
    layout_halign(side, 0, 0, ekJUSTIFY);
    layout_halign(side, 0, 3, ekJUSTIFY);

    layout_view(body, app->grid, 0, 0);
    layout_layout(body, side, 1, 0);
    layout_hmargin(body, 0, 10);
    layout_hexpand(body, 0);
    layout_valign(body, 1, 0, ekJUSTIFY);
    layout_layout(main, top, 0, 0);
    layout_layout(main, body, 0, 1);
    layout_vmargin(main, 0, 8);
    layout_vexpand(main, 1);
    layout_margin(main, 8);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_CALENDAR));
    window_origin(app->window, v2df(30, 44));
    window_OnClose(app->window, listener(app, i_OnClose, App));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_reload(app);
    app->lang_mark = gui_text(TXT_CALENDAR);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->grid));
    i_trace(app, "ready, zone %s, month %04d-%02d, %u events", pim_zone(), app->year, app->month,
            (unsigned)app->events.n);
    unref(argc);
    app->args_due = TRUE;                       /* (the documents named: imported at the first round, below) */
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    if (app->due) {
        int due = app->due;
        app->due = DUE_NONE;
        if (due == DUE_NEW)
            i_new_event(app);
        else if (due == DUE_EDIT)
            i_edit_event(app);
        else
            i_delete_event(app);
    }
    if (app->args_due) {
        /* the .ics files named on the command line, imported once the window runs: their message is a modal
         * window, which cannot run while the application is being made */
        uint32_t argc = osapp_argc();
        app->args_due = FALSE;
        for (uint32_t k = 1; k < argc; k++) {
            char arg[1024];
            osapp_argv(k, arg, sizeof(arg));
            if (arg[0])
                i_import(app, arg);
        }
    }
    if (pimui_update(app->sync, app->window, ctime))
        i_reload(app);                          /* (a sync ended: the folder read again) */
    if (strcmp(pimui_status(app->sync), app->sync_shown) != 0)
        i_zone_line(app);
    if (ctime - app->checked > 2) {             /* the folder changed (a sync, another program): read again */
        app->checked = ctime;
        if (i_dir_mtime() != app->dir_mtime) {
            i_trace(app, "the calendar changed: read again");
            i_reload(app);
        }
    }
    if (gui_text(TXT_CALENDAR) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_CALENDAR);
        window_title(app->window, gui_text(TXT_CALENDAR));
        i_reload(app);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    pimui_destroy(&a->sync);
    free(a->occ);
    pim_events_free(&a->events);
    font_destroy(&a->font);
    font_destroy(&a->small);
    font_destroy(&a->bold);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
