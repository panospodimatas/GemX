/*
 * calendar.c - CALENDAR.PRG, GemX's calendar (X11d2; D23; on AESXCL since X22): libpim's events in an AESXCL form
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     CALENDAR [file.ics ...] [--show UID]
 *
 * One window: the month as a grid of six weeks, Monday first (a click selects a day, a double click makes an
 * event on it; the arrows move the selected day, Page Up and Page Down the month), and beside it the selected
 * day's events with New, Edit and Delete.  An event's dialog: its title, place, all-day or its times, its
 * repetition (none, daily, weekly, monthly, yearly, or the file's own rule kept), its notes.  The events are
 * libpim's (lib/pim: a row each in ~/.local/share/gemx/pim/pim.db, the times in their zones, shown in the
 * machine's); .ics files named on the command line (the Desktop's documents) and File > Import are imported,
 * File > Export writes the whole calendar as one .ics.  The events are read again when pim.db changes (a sync,
 * another program).  Edit > Find everywhere (X25b) is libpim's one search, pimui's window: an event chosen there
 * is shown here (its first day selected, it in the day's list), anything else opened in its own program;
 * --show UID (the others' and the Desktop's Find's way) shows that event.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New event... ^N, Import..., Export..., Sync now ^R, Account..., Quit ^Q
 *   Edit: Edit event... ^E, Delete event, Find everywhere... Shift+^F, Links... ^L
 *   View: Today ^T, Previous month, Next month
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), the month drawn in a paint box; its words its
 * pack in the bundle (lang/strings.msg, the English, and lang/po/LL.po), in the person's language and again when
 * it changes.  With AXTRACE in the environment (the gates') it says on its standard output what
 * it did ("CALENDAR: ...").
 */
#include <aesxcl.h>
#include <dlfcn.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <ucontext.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "pim.h"
#include "pimui.h"

#define MR0 100                         /* the dialogs' ModalResults */
#define MR_SAVED 200
#define MR_DELETED 201
#define TICK_MS 50
#define HEAD 22                         /* the grid's row of the days' names */
/* the grid's keys and clicks ask for a dialog; it opens at the next round (on_tick), not inside the paint box's
 * own key or mouse event */
enum { DUE_NONE, DUE_NEW, DUE_EDIT, DUE_DELETE };
#define DAY_MAX 64

static struct {
    AxControl *form, *grid, *title, *day, *zone, *status, *list, *timer;
    AxControl *b_prev, *b_next, *b_today, *b_new, *b_edit, *b_delete;
    AxControl *m_file, *m_new, *m_import, *m_export, *m_sync, *m_account, *m_quit;
    AxControl *m_edit, *m_edit_event, *m_delete_event, *m_view, *m_today, *m_prev, *m_next;
    AxControl *m_everywhere, *m_links;
    const char *show_due;               /* --show's UID: shown at the first round */
    PimEvents events;
    PimOccurrence *occ;
    size_t nocc;
    int year, month;                    /* the month shown */
    int sy, sm, sd;                     /* the day selected */
    time_t from;                        /* the grid's first day's midnight */
    size_t day_occ[DAY_MAX];            /* the list's rows: their occurrences */
    int nday;
    PimUI *sync;                        /* the account and its sync (apps/pimui) */
    char sync_shown[300];
    int trace, args_due, busy, in_tick;
    int due;                            /* a dialog the grid asked for, opened at the next round (DUE_...) */
    int argc;
    char **argv;
    long long version;              /* pim.db's when last read (pim_version): another's change seen */
    double checked;
} app;

static void zone_line(void);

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
    printf("CALENDAR: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* a crash on the standard error (the gates'): the faulting instruction's object and offset, the address it
 * touched, and the words on the stack that point into code (the callers, and some noise) -- for llvm-addr2line on
 * the build machine */
static void where(const char *what, uintptr_t ip)
{
    Dl_info di;
    if (ip && dladdr((void *)ip, &di) && di.dli_fname)
        fprintf(stderr, "CALENDAR: %s %s+0x%lx %s\n", what, di.dli_fname, (unsigned long)(ip - (uintptr_t)di.dli_fbase),
                di.dli_sname ? di.dli_sname : "");
}

static void crash(int sig, siginfo_t *si, void *ctx)
{
    ucontext_t *uc = ctx;
#if defined(__aarch64__)
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.sp;
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    where("faulted in", (uintptr_t)uc->uc_mcontext.pc);
    where("called from", (uintptr_t)uc->uc_mcontext.regs[30]);
#elif defined(__arm__)
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.arm_sp;
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    where("faulted in", (uintptr_t)uc->uc_mcontext.arm_pc);
    where("called from", (uintptr_t)uc->uc_mcontext.arm_lr);
#elif defined(__riscv)                  /* (X27h: musl's __gregs, the pc first, ra and sp after it) */
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.__gregs[2];
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    where("faulted in", (uintptr_t)uc->uc_mcontext.__gregs[0]);
    where("called from", (uintptr_t)uc->uc_mcontext.__gregs[1]);
#elif defined(__x86_64__)
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.gregs[REG_RSP];
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    where("faulted in", (uintptr_t)uc->uc_mcontext.gregs[REG_RIP]);
#else
    uintptr_t *sp = (uintptr_t *)uc->uc_mcontext.gregs[REG_ESP];
    fprintf(stderr, "CALENDAR: signal %d at %p\n", sig, si->si_addr);
    where("faulted in", (uintptr_t)uc->uc_mcontext.gregs[REG_EIP]);
#endif
    for (int k = 0; k < 400; k++) {
        Dl_info di;
        uintptr_t w = sp[k];
        if (w > 0x10000 && dladdr((void *)w, &di) && di.dli_fname && di.dli_sname)
            where("stack", w);
    }
    fflush(stderr);
    signal(sig, SIG_DFL);
    raise(sig);
}

static const char *home(void)
{
    const char *h = getenv("HOME");
    return h && h[0] == '/' ? h : "/";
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

/* ---- days ---------------------------------------------------------------------------------------------------- */

static time_t midnight(int y, int m, int d)
{
    struct tm tm = { 0 };
    tm.tm_year = y - 1900;
    tm.tm_mon = m - 1;
    tm.tm_mday = d;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

/* Y-M-D moved by N days (mktime's normalising) */
static void add_days(int *y, int *m, int *d, int n)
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

static void date_of(time_t t, int *y, int *m, int *d)
{
    struct tm tm;
    localtime_r(&t, &tm);
    *y = tm.tm_year + 1900;
    *m = tm.tm_mon + 1;
    *d = tm.tm_mday;
}

static int days_in(int y, int m)
{
    static const int n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}

static const char *month_name(int m)
{
    char id[8];
    snprintf(id, sizeof(id), "TXT_M%d", m);
    return T(id);
}

/* the grid's cell K (0 ... 41) as a date */
static void cell_date(int k, int *y, int *m, int *d)
{
    date_of(app.from, y, m, d);
    add_days(y, m, d, k);
}

static int meets(const PimOccurrence *o, time_t d0, time_t d1)
{
    return o->start < d1 && (o->end > d0 || (o->end == o->start && o->start >= d0));
}

static void hm(time_t t, char *out, size_t n)
{
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(out, n, "%H:%M", &tm);
}

/* ---- the events ---------------------------------------------------------------------------------------------- */

static void fill_day(void)
{
    time_t d0 = midnight(app.sy, app.sm, app.sd), d1;
    int y = app.sy, m = app.sm, d = app.sd;
    char text[400], line[1024] = "";
    add_days(&y, &m, &d, 1);
    d1 = midnight(y, m, d);
    ax_items_clear(app.list);
    app.nday = 0;
    for (size_t k = 0; k < app.nocc && app.nday < DAY_MAX; k++) {
        const PimOccurrence *o = &app.occ[k];
        if (!meets(o, d0, d1))
            continue;
        if (o->ev->allday) {
            snprintf(text, sizeof(text), "%s   %s", T("TXT_ALL_DAY"), o->ev->summary);
        } else {
            char a[8], b[8];
            hm(o->start, a, sizeof(a));
            hm(o->end, b, sizeof(b));
            snprintf(text, sizeof(text), "%s\xe2\x80\x93%s   %s", a, b, o->ev->summary);
        }
        ax_items_add(app.list, text);
        app.day_occ[app.nday++] = k;
        if (strlen(line) + strlen(o->ev->summary) + 4 < sizeof(line)) {
            if (line[0])
                strcat(line, " | ");
            strcat(line, o->ev->summary);
        }
    }
    if (app.nday)
        ax_set_item_index(app.list, 0);
    snprintf(text, sizeof(text), "%d %s %d", app.sd, month_name(app.sm), app.sy);
    pimui_label_text(app.day, text);
    trace("day %04d-%02d-%02d, %u events%s%s", app.sy, app.sm, app.sd, (unsigned)app.nday, line[0] ? ": " : "", line);
}

static void reload(void)
{
    char text[128];
    int y = app.year, m = app.month, d = 1;
    struct tm tm;
    time_t first = midnight(app.year, app.month, 1);
    localtime_r(&first, &tm);
    add_days(&y, &m, &d, -((tm.tm_wday + 6) % 7));      /* back to its week's Monday */
    app.from = midnight(y, m, d);
    add_days(&y, &m, &d, 42);
    free(app.occ);
    app.occ = NULL;
    pim_events_free(&app.events);
    pim_events_load(&app.events);
    app.nocc = pim_occurrences(&app.events, app.from, midnight(y, m, d), &app.occ);
    app.version = pim_version();
    snprintf(text, sizeof(text), T("TXT_MONTH_YEAR"), month_name(app.month), app.year);
    ax_set_caption(app.title, text);
    zone_line();
    fill_day();
    ax_repaint(app.grid);
}

/* the lines under the list: the zone, and the sync's state */
static void zone_line(void)
{
    char text[200];
    const char *st = app.sync ? pimui_status(app.sync) : "";
    snprintf(text, sizeof(text), T("TXT_ZONE"), pim_zone());
    ax_set_caption(app.zone, text);
    pimui_label_text(app.status, st);
    snprintf(app.sync_shown, sizeof(app.sync_shown), "%s", st);
}

static void show_month(int y, int m)
{
    if (m < 1) {
        m = 12;
        y--;
    } else if (m > 12) {
        m = 1;
        y++;
    }
    app.year = y;
    app.month = m;
    if (app.sy != y || app.sm != m) {   /* the selected day the same day of the new month (or its last) */
        app.sy = y;
        app.sm = m;
        if (app.sd > days_in(y, m))
            app.sd = days_in(y, m);
    }
    trace("month %04d-%02d", y, m);
    reload();
}

static void select_day(int y, int m, int d)
{
    app.sy = y;
    app.sm = m;
    app.sd = d;
    if (y != app.year || m != app.month)
        show_month(y, m);
    else {
        fill_day();
        ax_repaint(app.grid);
    }
}

/* ---- dialogs ------------------------------------------------------------------------------------------------- */

static int ask(const char *text, int n, const char *const *names)
{
    return pimui_ask(T("TXT_CALENDAR"), text, n, names);
}

static void message(const char *text)
{
    const char *ok[] = { T("TXT_OK") };
    ask(text, 1, ok);
}

static int parse_date(const char *s, int *y, int *m, int *d)
{
    return sscanf(s, "%d-%d-%d", y, m, d) == 3 && *y >= 1900 && *y < 2200 && *m >= 1 && *m <= 12 && *d >= 1 &&
           *d <= days_in(*y, *m);
}

static int parse_time(const char *s, int *h, int *mi)
{
    return sscanf(s, "%d:%d", h, mi) == 2 && *h >= 0 && *h < 24 && *mi >= 0 && *mi < 60;
}

static const char *const rules[] = { "", "FREQ=DAILY", "FREQ=WEEKLY", "FREQ=MONTHLY", "FREQ=YEARLY" };

/* the event's dialog, open: its controls and the event */
static struct {
    AxControl *form, *title, *place, *allday, *sdate, *stime, *edate, *etime, *repeat, *notes;
    PimEvent *e;
} dlg;

static int ask_delete(const PimEvent *e)
{
    const char *yn[] = { T("TXT_DELETE"), T("TXT_CANCEL") };
    char q[400];
    snprintf(q, sizeof(q), T(e->rrule[0] ? "TXT_DELETE_SERIES" : "TXT_DELETE_ASK"), e->summary);
    return ask(q, 2, yn) == 0;
}

/* Save: the fields read and checked, the event saved; the dialog stays when they are not right */
static void on_dlg_save(AxControl *s, void *d)
{
    PimEvent *e = dlg.e;
    int ad = ax_checked(dlg.allday);
    int y, m, dd, h = 0, mi = 0, y2, m2, d2, h2 = 0, mi2 = 0, rule;
    if (!parse_date(ax_text(dlg.sdate), &y, &m, &dd) || !parse_date(ax_text(dlg.edate), &y2, &m2, &d2) ||
        (!ad && (!parse_time(ax_text(dlg.stime), &h, &mi) || !parse_time(ax_text(dlg.etime), &h2, &mi2)))) {
        message(T("TXT_BAD_DATE"));
        return;
    }
    struct tm a = { 0 }, b = { 0 };
    a.tm_year = y - 1900, a.tm_mon = m - 1, a.tm_mday = dd, a.tm_hour = h, a.tm_min = mi, a.tm_isdst = -1;
    b.tm_year = y2 - 1900, b.tm_mon = m2 - 1, b.tm_mday = d2, b.tm_hour = h2, b.tm_min = mi2, b.tm_isdst = -1;
    time_t st = mktime(&a), en = mktime(&b);
    if (ad)
        en = midnight(y2, m2, d2 + 1);  /* (the day after the last: mktime normalises) */
    if (en < st || (ad && en <= st)) {
        message(T("TXT_BAD_END"));
        return;
    }
    snprintf(e->summary, sizeof(e->summary), "%s", ax_text(dlg.title)[0] ? ax_text(dlg.title) : T("TXT_UNTITLED_EVENT"));
    snprintf(e->location, sizeof(e->location), "%s", ax_text(dlg.place));
    free(e->description);
    e->description = ax_text(dlg.notes)[0] ? strdup(ax_text(dlg.notes)) : NULL;
    if (e->allday != ad)
        e->tzid[0] = 0;                 /* (libpim sets the person's zone for times) */
    e->allday = ad;
    e->start = st;
    e->end = en;
    rule = ax_item_index(dlg.repeat);
    if (rule >= 0 && rule < 5)
        snprintf(e->rrule, sizeof(e->rrule), "%s", rules[rule]);
    if (pim_event_save(e) != 0) {
        message(T("TXT_NOT_SAVED"));
        return;
    }
    ax_set_modal_result(dlg.form, MR_SAVED);
}

static void on_dlg_delete(AxControl *s, void *d)
{
    if (ask_delete(dlg.e) && pim_event_delete(dlg.e->uid) == 0)
        ax_set_modal_result(dlg.form, MR_DELETED);
}

static AxControl *dlg_label(AxControl *f, const char *name, const char *id, int y)
{
    AxControl *l = ax_create(AX_LABEL, f, name);
    ax_set_bounds(l, 14, y + 3, 92, 20);
    ax_set_caption(l, T(id));
    return l;
}

static AxControl *dlg_edit(AxControl *f, const char *name, int x, int y, int w, const char *text)
{
    AxControl *e = ax_create(AX_EDIT, f, name);
    ax_set_bounds(e, x, y, w, 24);
    ax_set_text(e, text);
    return e;
}

static AxControl *dlg_button(AxControl *f, const char *name, const char *id, int *right, int y)
{
    AxControl *b = ax_create(AX_BUTTON, f, name);
    int w = ax_canvas_text_width(T(id)) + 28;
    if (w < 90)
        w = 90;
    *right -= w;
    ax_set_bounds(b, *right, y, w, 28);
    ax_set_caption(b, T(id));
    *right -= 8;
    return b;
}

/* the event's dialog: 1 E changed and saved, 2 deleted, 0 nothing */
static int event_dialog(PimEvent *e, int is_new)
{
    AxControl *f, *l;
    char buf[64], custom[320];
    int rule = 0, right = 434, r;
    struct tm tm;
    time_t end_shown = e->allday && e->end > e->start ? e->end - 1 : e->end;

    memset(&dlg, 0, sizeof(dlg));
    dlg.e = e;
    f = dlg.form = ax_create(AX_FORM, NULL, "EventForm");
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T(is_new ? "TXT_NEW_EVENT" : "TXT_EVENT"));
    l = dlg_label(f, "TitleLabel", "TXT_TITLE_LABEL", 14);
    dlg.title = dlg_edit(f, "Title", 110, 14, 324, e->summary);
    ax_set_focus_control(l, dlg.title);
    l = dlg_label(f, "LocationLabel", "TXT_LOCATION_LABEL", 46);
    dlg.place = dlg_edit(f, "Location", 110, 46, 324, e->location);
    ax_set_focus_control(l, dlg.place);
    dlg.allday = ax_create(AX_CHECKBOX, f, "AllDay");
    ax_set_bounds(dlg.allday, 110, 78, 324, 22);
    ax_set_caption(dlg.allday, T("TXT_ALL_DAY_CHECK"));
    ax_set_checked(dlg.allday, e->allday);
    localtime_r(&e->start, &tm);
    dlg_label(f, "StartsLabel", "TXT_STARTS_LABEL", 108);
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    dlg.sdate = dlg_edit(f, "StartDate", 110, 108, 110, buf);
    strftime(buf, sizeof(buf), "%H:%M", &tm);
    dlg.stime = dlg_edit(f, "StartTime", 226, 108, 70, buf);
    localtime_r(&end_shown, &tm);
    dlg_label(f, "EndsLabel", "TXT_ENDS_LABEL", 140);
    strftime(buf, sizeof(buf), "%Y-%m-%d", &tm);
    dlg.edate = dlg_edit(f, "EndDate", 110, 140, 110, buf);
    strftime(buf, sizeof(buf), "%H:%M", &tm);
    dlg.etime = dlg_edit(f, "EndTime", 226, 140, 70, buf);
    l = dlg_label(f, "RepeatLabel", "TXT_REPEAT_LABEL", 172);
    dlg.repeat = ax_create(AX_COMBOBOX, f, "Repeat");
    ax_set_style(dlg.repeat, AX_CSDROPDOWNLIST);
    ax_set_bounds(dlg.repeat, 110, 172, 240, 24);
    ax_set_focus_control(l, dlg.repeat);
    ax_items_add(dlg.repeat, T("TXT_NEVER"));
    ax_items_add(dlg.repeat, T("TXT_DAILY"));
    ax_items_add(dlg.repeat, T("TXT_WEEKLY"));
    ax_items_add(dlg.repeat, T("TXT_MONTHLY"));
    ax_items_add(dlg.repeat, T("TXT_YEARLY"));
    for (int k = 0; k < 5; k++)
        if (!strcmp(e->rrule, rules[k]))
            rule = k;
    if (e->rrule[0] && rule == 0) {     /* a rule of the file's own: kept unless another is chosen */
        snprintf(custom, sizeof(custom), T("TXT_CUSTOM"), e->rrule);
        ax_items_add(dlg.repeat, custom);
        rule = 5;
    }
    ax_set_item_index(dlg.repeat, rule);
    l = dlg_label(f, "NotesLabel", "TXT_NOTES_LABEL", 204);
    dlg.notes = ax_create(AX_MEMO, f, "Notes");
    ax_set_bounds(dlg.notes, 110, 204, 324, 70);
    ax_set_scroll_bars(dlg.notes, AX_SSVERTICAL);
    ax_set_text(dlg.notes, e->description ? e->description : "");
    ax_set_focus_control(l, dlg.notes);

    AxControl *cancel = dlg_button(f, "Cancel", "TXT_CANCEL", &right, 290);
    ax_set_cancel(cancel, 1);
    ax_set_modal_result(cancel, AX_MRCANCEL);
    if (!is_new)
        ax_on_click(dlg_button(f, "Delete", "TXT_DELETE", &right, 290), on_dlg_delete, NULL);
    AxControl *save = dlg_button(f, "Save", "TXT_SAVE", &right, 290);
    ax_set_default(save, 1);
    ax_on_click(save, on_dlg_save, NULL);
    ax_set_client_size(f, 448, 332);    /* (the title the focus as it opens: the first field) */
    r = pimui_modal(f);
    ax_free(f);
    memset(&dlg, 0, sizeof(dlg));
    return r == MR_SAVED ? 1 : r == MR_DELETED ? 2 : 0;
}

/* ---- actions ------------------------------------------------------------------------------------------------- */

static void saved_line(const PimEvent *e)
{
    char when[32];
    struct tm st;
    localtime_r(&e->start, &st);
    strftime(when, sizeof(when), e->allday ? "%Y-%m-%d" : "%Y-%m-%d %H:%M", &st);
    trace("saved %s \"%s\" %s%s%s", e->uid, e->summary, when, e->rrule[0] ? " " : "", e->rrule);
}

static void new_event(void)
{
    PimEvent e;
    struct tm tm = { 0 };
    memset(&e, 0, sizeof(e));
    tm.tm_year = app.sy - 1900;
    tm.tm_mon = app.sm - 1;
    tm.tm_mday = app.sd;
    tm.tm_hour = 9;
    tm.tm_isdst = -1;
    e.start = mktime(&tm);
    e.end = e.start + 3600;
    snprintf(e.summary, sizeof(e.summary), "%s", T("TXT_UNTITLED_EVENT"));
    if (event_dialog(&e, 1) == 1)
        saved_line(&e);
    pim_event_clear(&e);
    reload();
}

/* the list's selected event (the day's first when none is) */
static PimEvent *selected_event(void)
{
    int k = ax_item_index(app.list);
    if (!app.nday)
        return NULL;
    if (k < 0 || k >= app.nday)
        k = 0;
    return (PimEvent *)app.occ[app.day_occ[k]].ev;
}

static void edit_event(void)
{
    PimEvent *e = selected_event();
    int r;
    if (!e)
        return;
    r = event_dialog(e, 0);
    if (r == 1)
        saved_line(e);
    else if (r == 2)
        trace("deleted %s", e->uid);
    reload();
}

static void delete_event(void)
{
    PimEvent *e = selected_event();
    if (!e)
        return;
    if (ask_delete(e) && pim_event_delete(e->uid) == 0)
        trace("deleted %s", e->uid);
    reload();
}

static void import(const char *path)
{
    char text[600];
    int n = pim_ics_import(path);
    trace("imported %d from %s", n, path);
    reload();
    if (n < 0)
        snprintf(text, sizeof(text), T("TXT_NOT_READ"), path);
    else
        snprintf(text, sizeof(text), T("TXT_IMPORTED"), n, path);
    message(text);
}

static void on_new(AxControl *s, void *d) { new_event(); }
static void on_edit(AxControl *s, void *d) { edit_event(); }
static void on_delete(AxControl *s, void *d) { delete_event(); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

/* the event UID shown: its (first) day selected, it chosen in the day's list */
static void show_uid(const char *uid)
{
    const PimEvent *e = NULL;
    int y, m, d;
    for (size_t k = 0; k < app.events.n && !e; k++)
        if (!strcmp(app.events.v[k].uid, uid))
            e = &app.events.v[k];
    if (!e) {
        trace("no event %s", uid);
        return;
    }
    date_of(e->start, &y, &m, &d);
    select_day(y, m, d);
    for (int k = 0; k < app.nday; k++)
        if (!strcmp(app.occ[app.day_occ[k]].ev->uid, uid)) {
            ax_set_item_index(app.list, k);
            trace("showing \"%s\"", app.occ[app.day_occ[k]].ev->summary);
            break;
        }
}

/* Find everywhere: libpim's one search (pimui's window); an event here, the rest in their programs */
static void on_everywhere(AxControl *s, void *d)
{
    static char q[256];
    PimHit h;
    if (!pimui_find(app.trace ? "CALENDAR" : NULL, q, sizeof(q), &h))
        return;
    if (!strcmp(h.kind, PIM_CALENDAR))
        show_uid(h.uid);
    else
        pimui_open_hit(&h);
}

/* Links (X25c): what the chosen event is linked with (pimui's window); one opened, here or in its program */
static void on_links(AxControl *s, void *d)
{
    PimEvent *e = selected_event();
    char uid[sizeof(e->uid)], summary[sizeof(e->summary)];
    PimHit h;
    if (!e)
        return;
    snprintf(uid, sizeof(uid), "%s", e->uid);     /* (the month read again under the window: E not kept) */
    snprintf(summary, sizeof(summary), "%s", e->summary);
    if (pimui_links(app.trace ? "CALENDAR" : NULL, PIM_CALENDAR, uid, summary, &h))
        pimui_go(&h, PIM_CALENDAR, show_uid);
}
static void on_sync(AxControl *s, void *d) { pimui_sync(app.sync); }
static void on_account(AxControl *s, void *d) { pimui_account(app.sync); }
static void on_prev(AxControl *s, void *d) { show_month(app.year, app.month - 1); }
static void on_next(AxControl *s, void *d) { show_month(app.year, app.month + 1); }

static void on_today(AxControl *s, void *d)
{
    int y, m, dd;
    date_of(time(NULL), &y, &m, &dd);
    select_day(y, m, dd);
}

static void on_import(AxControl *s, void *d)
{
    AxControl *dl = ax_create(AX_OPENDIALOG, app.form, "ImportDialog");
    ax_set_title(dl, T("TXT_IMPORT"));
    ax_set_filter(dl, "*.ics|*.ics");
    ax_set_initial_dir(dl, home());
    ax_set_options(dl, AX_OFFILEMUSTEXIST);
    app.busy++;
    int ok = ax_execute(dl);
    app.busy--;
    if (ok && ax_file_name(dl)[0]) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s", ax_file_name(dl));
        ax_free(dl);
        import(path);
        return;
    }
    ax_free(dl);
}

static void on_export(AxControl *s, void *d)
{
    AxControl *dl = ax_create(AX_SAVEDIALOG, app.form, "ExportDialog");
    char path[PATH_MAX], text[PATH_MAX + 100];
    ax_set_title(dl, T("TXT_EXPORT"));
    ax_set_filter(dl, "*.ics|*.ics");
    ax_set_initial_dir(dl, home());
    ax_set_file_name(dl, "calendar.ics");
    ax_set_default_ext(dl, "ics");
    ax_set_options(dl, AX_OFOVERWRITEPROMPT);
    app.busy++;
    int ok = ax_execute(dl);
    app.busy--;
    snprintf(path, sizeof(path), "%s", ok ? ax_file_name(dl) : "");
    ax_free(dl);
    if (!path[0])
        return;
    int n = pim_ics_export(path);
    trace("exported %d to %s", n, path);
    if (n < 0)
        snprintf(text, sizeof(text), "%s", T("TXT_NOT_SAVED"));
    else
        snprintf(text, sizeof(text), T("TXT_EXPORTED"), n, path);
    message(text);
}

/* ---- the month's grid ---------------------------------------------------------------------------------------- */

static void on_paint(AxControl *s, void *d)
{
    AxCanvas *cv = ax_canvas(s);
    int w = ax_width(s), h = ax_height(s), ty, tmo, td;
    double cw = w / 7.0, ch = (h - HEAD) / 6.0;
    if (!cv)
        return;
    date_of(time(NULL), &ty, &tmo, &td);
    ax_cv_pen(cv, 0xFFFFFF, 1, AX_PSCLEAR);
    ax_cv_brush(cv, 0xFFFFFF, AX_BSSOLID);
    ax_cv_fill_rect(cv, 0, 0, w, h);
    ax_cv_brush(cv, 0, AX_BSCLEAR);
    ax_cv_font(cv, "", 0, 0, 0x404040);
    for (int k = 0; k < 7; k++) {
        char id[8];
        snprintf(id, sizeof(id), "TXT_D%d", k + 1);
        ax_cv_text_rect(cv, (int)(cw * k), 0, (int)(cw * (k + 1)), HEAD, T(id),
                        AX_TFCENTER | AX_TFVCENTER | AX_TFSINGLELINE);
    }
    for (int k = 0; k < 42; k++) {
        int y, m, dd, c = k % 7, r = k / 7;
        int x0 = (int)(cw * c), x1 = (int)(cw * (c + 1)), y0 = HEAD + (int)(ch * r), y1 = HEAD + (int)(ch * (r + 1));
        char num[8];
        cell_date(k, &y, &m, &dd);
        int sel = y == app.sy && m == app.sm && dd == app.sd, today = y == ty && m == tmo && dd == td;
        uint32_t bg = sel ? 0xCCE0FF : m != app.month ? 0xF0F0F0 : 0xFFFFFF;
        ax_cv_pen(cv, 0xB0B0B0, 1, AX_PSSOLID);
        ax_cv_brush(cv, bg, AX_BSSOLID);
        ax_cv_rectangle(cv, x0, y0, (c == 6 ? w : x1 + 1), (r == 5 ? h : y1 + 1));
        if (today) {
            ax_cv_brush(cv, 0xD02020, AX_BSSOLID);
            ax_cv_fill_rect(cv, x0 + 2, y0 + 2, x0 + 24, y0 + 18);
        }
        snprintf(num, sizeof(num), "%d", dd);
        ax_cv_brush(cv, 0, AX_BSCLEAR);
        ax_cv_font(cv, "", 0, today ? AX_FSBOLD : 0, today ? 0xFFFFFF : m != app.month ? 0x969696 : 0x000000);
        ax_cv_text_rect(cv, x0 + 2, y0 + 2, x0 + 24, y0 + 18, num,
                        (today ? AX_TFCENTER : AX_TFLEFT) | AX_TFVCENTER | AX_TFSINGLELINE | AX_TFNOCLIP);
        /* the day's events, as many as fit, the last line "+N more" when they do not all */
        time_t d0 = midnight(y, m, dd);
        int y2 = y, m2 = m, dd2 = dd, shown = 0, total = 0, limit, more;
        size_t mine[48];
        add_days(&y2, &m2, &dd2, 1);
        time_t d1 = midnight(y2, m2, dd2);
        int fit = (int)((ch - 20) / 15);
        for (size_t o = 0; o < app.nocc && total < 48; o++)
            if (meets(&app.occ[o], d0, d1))
                mine[total++] = o;
        limit = total > fit ? (fit > 1 ? fit - 1 : 0) : total;
        more = total - limit;
        for (int i = 0; i < limit; i++) {
            const PimOccurrence *oc = &app.occ[mine[i]];
            char text[300];
            int ly = y0 + 20 + 15 * shown;
            if (oc->ev->allday) {
                ax_cv_brush(cv, 0x80A0FF, AX_BSSOLID);
                ax_cv_fill_rect(cv, x0 + 2, ly, x1 - 2, ly + 14);
                ax_cv_brush(cv, 0, AX_BSCLEAR);
                ax_cv_font(cv, "", 8, 0, 0xFFFFFF);
                snprintf(text, sizeof(text), "%s", oc->ev->summary);
            } else {
                char a[8];
                hm(oc->start, a, sizeof(a));
                ax_cv_font(cv, "", 8, 0, 0x0000A0);
                snprintf(text, sizeof(text), "%s %s", a, oc->ev->summary);
            }
            ax_cv_text_rect(cv, x0 + 3, ly, x1 - 3, ly + 14, text, AX_TFVCENTER | AX_TFSINGLELINE | AX_TFENDELLIPSIS);
            shown++;
        }
        if (more) {
            char text[32];
            int ly = y0 + 20 + 15 * shown;
            snprintf(text, sizeof(text), T("TXT_MORE"), more);
            ax_cv_font(cv, "", 8, 0, 0x606060);
            ax_cv_text_rect(cv, x0 + 3, ly, x1 - 3, ly + 14, text, AX_TFVCENTER | AX_TFSINGLELINE | AX_TFENDELLIPSIS);
        }
    }
}

static void on_grid_down(AxControl *s, int button, unsigned shift, int x, int y, void *d)
{
    int w = ax_width(s), h = ax_height(s), yy, m, dd;
    if (y < HEAD || w <= 0 || h <= HEAD)
        return;
    int c = x * 7 / w, r = (y - HEAD) * 6 / (h - HEAD);
    if (c < 0 || c > 6 || r < 0 || r > 5)
        return;
    cell_date(r * 7 + c, &yy, &m, &dd);
    select_day(yy, m, dd);
}

static void on_grid_dbl(AxControl *s, void *d)
{
    app.due = DUE_NEW;
}

/* the grid's keys (the form's first, KeyPreview): the arrows a day, Page Up and Down a month (not while the list
 * has the focus: its own arrows), Return the selected event (or a new one), Delete the selected event */
static void on_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int scan = *key >> 8, y = app.sy, m = app.sm, dd = app.sd, n = 0;
    int in_list = ax_active_control(app.form) == app.list;
    if (shift & (AX_SSCTRL | AX_SSALT))
        return;
    switch (scan) {
    case 0x4B: n = -1; break;           /* left */
    case 0x4D: n = 1; break;            /* right */
    case 0x48: n = -7; break;           /* up */
    case 0x50: n = 7; break;            /* down */
    case 0x49:                          /* Page Up */
        if (in_list)
            return;
        *key = 0;
        show_month(app.year, app.month - 1);
        return;
    case 0x51:                          /* Page Down */
        if (in_list)
            return;
        *key = 0;
        show_month(app.year, app.month + 1);
        return;
    case 0x1C:                          /* Return */
    case 0x72:
        *key = 0;
        app.due = app.nday ? DUE_EDIT : DUE_NEW;
        return;
    case 0x53:                          /* Delete: the list's event, asked first */
        *key = 0;
        app.due = DUE_DELETE;
        return;
    default:
        return;
    }
    if (in_list)
        return;
    *key = 0;
    add_days(&y, &m, &dd, n);
    select_day(y, m, dd);
}

/* ---- the round ----------------------------------------------------------------------------------------------- */

static void on_tick(AxControl *s, void *d)
{
    double now = pimui_now();
    if (app.in_tick || app.busy || pimui_busy())
        return;                         /* (a dialog is up: its work waits for it) */
    app.in_tick = 1;
    if (app.due) {
        int due = app.due;
        app.due = DUE_NONE;
        if (due == DUE_NEW)
            new_event();
        else if (due == DUE_EDIT)
            edit_event();
        else
            delete_event();
    }
    if (app.args_due) {
        /* the .ics files named on the command line, imported once the window runs (their message a modal form) */
        app.args_due = 0;
        for (int k = 1; k < app.argc; k++)
            if (!strcmp(app.argv[k], "--show"))
                k++;                    /* (its UID: shown below) */
            else if (app.argv[k][0])
                import(app.argv[k]);
        if (app.show_due)
            show_uid(app.show_due);
        app.show_due = NULL;
    }
    if (pimui_update(app.sync, now))
        reload();                       /* (a sync ended: the items read again) */
    if (strcmp(pimui_status(app.sync), app.sync_shown) != 0)
        zone_line();
    if (now - app.checked > 2) {        /* pim.db changed (a sync, another program): read again */
        app.checked = now;
        if (pim_version() != app.version) {
            trace("the calendar changed: read again");
            reload();
        }
    }
    app.in_tick = 0;
}

/* ---- the form ------------------------------------------------------------------------------------------------ */

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_CALENDAR"));
    ax_set_caption(app.b_today, T("TXT_TODAY"));
    ax_set_caption(app.b_new, T("TXT_NEW"));
    ax_set_caption(app.b_edit, T("TXT_EDIT_BUTTON"));
    ax_set_caption(app.b_delete, T("TXT_DELETE"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_new, T("TXT_NEW_EVENT_DOTS"));
    ax_set_caption(app.m_import, T("TXT_IMPORT_DOTS"));
    ax_set_caption(app.m_export, T("TXT_EXPORT_DOTS"));
    ax_set_caption(app.m_sync, T("TXT_PIM_SYNC_NOW"));
    ax_set_caption(app.m_account, T("TXT_PIM_ACCOUNT_DOTS"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_edit, T("TXT_EDIT"));
    ax_set_caption(app.m_edit_event, T("TXT_EDIT_EVENT_DOTS"));
    ax_set_caption(app.m_delete_event, T("TXT_DELETE_EVENT"));
    ax_set_caption(app.m_everywhere, T("TXT_PIM_FIND_DOTS"));
    ax_set_caption(app.m_links, T("TXT_PIM_LINKS_DOTS"));
    ax_set_caption(app.m_view, T("TXT_VIEW"));
    ax_set_caption(app.m_today, T("TXT_TODAY"));
    ax_set_caption(app.m_prev, T("TXT_PREV_MONTH"));
    ax_set_caption(app.m_next, T("TXT_NEXT_MONTH"));
    if (s)                              /* (a language changed: the month's and the day's words too) */
        reload();
}

static AxControl *button(const char *name, int x, int y, int w, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, app.form, name);
    ax_set_bounds(b, x, y, w, 28);
    ax_on_click(b, fn, NULL);
    return b;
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
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "CalendarForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, 830, 482);
    ax_set_left(f, 30);
    ax_set_top(f, 44);
    ax_set_key_preview(f, 1);
    ax_on_key_down(f, on_key, NULL);

    app.grid = ax_create(AX_PAINTBOX, f, "Grid");
    ax_set_bounds(app.grid, 8, 44, 560, 430);
    ax_set_anchors(app.grid, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_tab_stop(app.grid, 1);
    ax_set_tab_order(app.grid, 0);
    ax_on_paint(app.grid, on_paint, NULL);
    ax_on_mouse_down(app.grid, on_grid_down, NULL);
    ax_on_dbl_click(app.grid, on_grid_dbl, NULL);

    app.b_prev = button("Prev", 8, 8, 34, on_prev);
    ax_set_caption(app.b_prev, "<");
    app.b_next = button("Next", 46, 8, 34, on_next);
    ax_set_caption(app.b_next, ">");
    app.b_today = button("Today", 88, 8, 90, on_today);
    app.title = ax_create(AX_LABEL, f, "Title");
    ax_set_bounds(app.title, 194, 12, 360, 24);
    ax_set_font(app.title, NULL, 14, AX_FSBOLD);

    app.day = ax_create(AX_LABEL, f, "Day");
    ax_set_bounds(app.day, 578, 44, 244, 20);
    ax_set_anchors(app.day, AX_AKTOP | AX_AKRIGHT);
    ax_set_font(app.day, NULL, 0, AX_FSBOLD);
    app.list = ax_create(AX_LISTBOX, f, "Events");
    ax_set_bounds(app.list, 578, 68, 244, 330);
    ax_set_anchors(app.list, AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    ax_on_dbl_click(app.list, on_edit, NULL);
    app.b_new = button("New", 578, 406, 76, on_new);
    app.b_edit = button("Edit", 660, 406, 76, on_edit);
    app.b_delete = button("Delete", 742, 406, 80, on_delete);
    ax_set_anchors(app.b_new, AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_anchors(app.b_edit, AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_anchors(app.b_delete, AX_AKRIGHT | AX_AKBOTTOM);
    app.zone = ax_create(AX_LABEL, f, "Zone");
    ax_set_bounds(app.zone, 578, 442, 244, 18);
    ax_set_anchors(app.zone, AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_font(app.zone, NULL, 8, -1);
    app.status = ax_create(AX_LABEL, f, "SyncStatus");
    ax_set_bounds(app.status, 578, 460, 244, 18);
    ax_set_anchors(app.status, AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_font(app.status, NULL, 8, -1);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_new = item(app.m_file, "NewItem", "Ctrl+N", on_new);
    app.m_import = item(app.m_file, "ImportItem", NULL, on_import);
    app.m_export = item(app.m_file, "ExportItem", NULL, on_export);
    separator(app.m_file, "Line1");
    app.m_sync = item(app.m_file, "SyncItem", "Ctrl+R", on_sync);
    app.m_account = item(app.m_file, "AccountItem", NULL, on_account);
    separator(app.m_file, "Line2");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_edit = item(menu, "EditMenu", NULL, NULL);
    app.m_edit_event = item(app.m_edit, "EditItem", "Ctrl+E", on_edit);
    app.m_delete_event = item(app.m_edit, "DeleteItem", NULL, on_delete);
    app.m_everywhere = item(app.m_edit, "EverywhereItem", "Ctrl+Shift+F", on_everywhere);
    app.m_links = item(app.m_edit, "LinksItem", "Ctrl+L", on_links);
    app.m_view = item(menu, "ViewMenu", NULL, NULL);
    app.m_today = item(app.m_view, "TodayItem", "Ctrl+T", on_today);
    app.m_prev = item(app.m_view, "PrevItem", NULL, on_prev);
    app.m_next = item(app.m_view, "NextItem", NULL, on_next);
    ax_set_menu(f, menu);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, on_tick, NULL);
    ax_set_enabled(app.timer, 1);

    relabel(NULL, NULL);
    ax_on_language_change(f, relabel, NULL);
}

int main(int argc, char **argv)
{
    app.trace = getenv("AXTRACE") != NULL;
    app.argc = argc;
    app.argv = argv;
    if (app.trace) {
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_sigaction = crash;
        sa.sa_flags = SA_SIGINFO;
        sigaction(SIGSEGV, &sa, NULL);
        sigaction(SIGBUS, &sa, NULL);
        sigaction(SIGABRT, &sa, NULL);
        sigaction(SIGILL, &sa, NULL);
    }
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "CALENDAR: no AES\n");
        return 1;
    }
    words();
    app.sync = pimui_create(PIM_CALENDAR, app.trace, "CALENDAR");
    date_of(time(NULL), &app.sy, &app.sm, &app.sd);
    app.year = app.sy;
    app.month = app.sm;
    make_form();
    reload();
    app.checked = pimui_now();
    trace("ready, zone %s, month %04d-%02d, %u events", pim_zone(), app.year, app.month, (unsigned)app.events.n);
    app.args_due = 1;                   /* (the documents named: imported at the first round) */
    app.show_due = pimui_show_arg(argc, argv);
    ax_run();
    trace("ended");
    pimui_destroy(&app.sync);
    free(app.occ);
    pim_events_free(&app.events);
    ax_done();
    return 0;
}
