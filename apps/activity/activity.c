/*
 * activity.c - ACTIVITY.PRG, Gem-X's activity monitor (X11f2; D23): the person's processes, what they take, Quit
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     ACTIVITY
 *
 * One window: the processes the person can see (Gem-X's /proc is hidepid: their own), each with its share of
 * the processor since the last look, its memory (resident), its threads; by any column (a header clicked: by it,
 * again: the other way), the busiest first; a filter by name.  Under them the machine's: the processor's use, the
 * memory used of all there is, how long it has been up.  Every two seconds read again.  Quit asks the one
 * selected to end (SIGTERM: it may save first); Force quit ends it at once (SIGKILL); each asked before.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Quit ^Q
 *   Process: Find ^F, Quit process... ^D, Force quit process... ^K
 *
 * Its words are NAppGUI's resources (res/res_activity: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("ACTIVITY: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "res_activity.h"

#define TAG0 1000
#define EVERY 2.0
#define PROCS_MAX 4096

typedef struct {
    int pid;
    char name[96];
    unsigned long long ticks;           /* its utime + stime */
    double cpu;                         /* % of one processor since the last look */
    unsigned long long rss;             /* bytes */
    int threads;
} PRow;

typedef struct _app_t {
    Window *window;
    Menu *menu;
    TableView *table;
    Edit *filter;
    Label *summary;
    PRow procs[PROCS_MAX], shown_[PROCS_MAX], old[PROCS_MAX];   /* (old: the last look's, for the shares) */
    uint32_t nprocs, nshown;
    PRow *shown;
    int sort_col, sort_desc;
    int selected_pid;
    unsigned long long cpu_total, cpu_idle;     /* /proc/stat's, at the last look */
    real64_t last;
    double hz;
    char cell[128];
    bool_t trace, filter_due;
    const char_t *lang_mark;
} App;

static App *i_APP;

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
    printf("ACTIVITY: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* ---- /proc ---- */

static int i_read(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "re");
    size_t r;
    if (!f)
        return -1;
    r = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[r] = 0;
    return (int)r;
}

/* a process's name: its program's file name (a bundle's NAME.prg: NAME), its comm when it has no command line */
static void i_name(int pid, const char *comm, char *out, size_t n)
{
    char path[64], cmd[1024];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    int r = i_read(path, cmd, sizeof(cmd));
    if (r > 0 && cmd[0]) {
        const char *b = strrchr(cmd, '/');
        b = b ? b + 1 : cmd;
        size_t l = strlen(b);
        if (l > 4 && !strcasecmp(b + l - 4, ".prg"))
            l -= 4;
        snprintf(out, n, "%.*s", (int)l, b);
        /* (a shell running a script: its script's name too) */
        if ((!strcmp(out, "sh") || !strcmp(out, "bash")) && r > (int)strlen(cmd) + 1) {
            const char *arg = cmd + strlen(cmd) + 1;
            if (arg[0] && arg[0] != '-') {
                const char *ab = strrchr(arg, '/');
                snprintf(out + strlen(out), n - strlen(out), " %s", ab ? ab + 1 : arg);
            }
        }
        return;
    }
    snprintf(out, n, "%s", comm);
}

static int i_cmp(const void *a, const void *b)
{
    const PRow *x = a, *y = b;
    App *app = i_APP;
    int r = 0;
    switch (app->sort_col) {
    case 0: r = strcasecmp(x->name, y->name); break;
    case 1: r = x->pid < y->pid ? -1 : x->pid > y->pid; break;
    case 2: r = x->cpu < y->cpu ? -1 : x->cpu > y->cpu; break;
    case 3: r = x->rss < y->rss ? -1 : x->rss > y->rss; break;
    default: r = x->threads - y->threads; break;
    }
    if (!r)
        r = x->pid < y->pid ? -1 : 1;
    return app->sort_desc ? -r : r;
}

static void i_human(unsigned long long bytes, char *out, size_t n)
{
    if (bytes >= (1ULL << 30))
        snprintf(out, n, "%.1f GB", bytes / (double)(1ULL << 30));
    else if (bytes >= (1ULL << 20))
        snprintf(out, n, "%.1f MB", bytes / (double)(1ULL << 20));
    else
        snprintf(out, n, "%llu KB", bytes >> 10);
}

static void i_filter(App *app)
{
    const char *q = edit_get_text(app->filter);
    app->nshown = 0;
    for (uint32_t k = 0; k < app->nprocs; k++)
        if (!q[0] || strcasestr(app->procs[k].name, q))
            app->shown[app->nshown++] = app->procs[k];
    qsort(app->shown, app->nshown, sizeof(PRow), i_cmp);
    tableview_update(app->table);
    /* the selected process kept selected (its row moves) */
    for (uint32_t k = 0; k < app->nshown; k++)
        if (app->shown[k].pid == app->selected_pid) {
            tableview_select(app->table, &k, 1);
            return;
        }
    if (app->nshown) {
        uint32_t z = 0;
        tableview_select(app->table, &z, 1);
        app->selected_pid = app->shown[0].pid;
    } else {
        tableview_deselect_all(app->table);
        app->selected_pid = 0;
    }
}

static void i_look(App *app, real64_t now)
{
    DIR *d = opendir("/proc");
    struct dirent *e;
    PRow *old = app->old;
    uint32_t nold = app->nprocs;
    double dt = app->last > 0 ? now - app->last : 0;
    memcpy(old, app->procs, nold * sizeof(PRow));
    app->nprocs = 0;
    while (d && (e = readdir(d)) && app->nprocs < PROCS_MAX) {
        char path[64], buf[1024], comm[64];
        int pid = atoi(e->d_name);
        if (pid <= 0)
            continue;
        snprintf(path, sizeof(path), "/proc/%d/stat", pid);
        if (i_read(path, buf, sizeof(buf)) <= 0)
            continue;
        char *lp = strchr(buf, '('), *rp = strrchr(buf, ')');
        if (!lp || !rp)
            continue;
        snprintf(comm, sizeof(comm), "%.*s", (int)(rp - lp - 1), lp + 1);
        /* after the comm: state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime stime
         * cutime cstime priority nice num_threads ... rss (the 24th field, in pages) */
        unsigned long long ut = 0, st = 0, rss = 0;
        long threads = 0;
        char state;
        if (sscanf(rp + 2, "%c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %ld %*d %*u %*u %llu",
                   &state, &ut, &st, &threads, &rss) != 5)
            continue;
        PRow *p = &app->procs[app->nprocs++];
        p->pid = pid;
        i_name(pid, comm, p->name, sizeof(p->name));
        p->ticks = ut + st;
        p->rss = rss * (unsigned long long)sysconf(_SC_PAGESIZE);
        p->threads = (int)threads;
        p->cpu = 0;
        for (uint32_t k = 0; k < nold && dt > 0; k++)
            if (old[k].pid == pid) {
                p->cpu = (double)(p->ticks - old[k].ticks) / app->hz / dt * 100.0;
                break;
            }
    }
    if (d)
        closedir(d);
    app->last = now;

    /* the machine's: processor, memory, uptime */
    char buf[4096], used[32], total[32], up[32];
    unsigned long long u = 0, ni = 0, sy = 0, id = 0, io = 0, irq = 0, sirq = 0, steal = 0, mt = 0, ma = 0;
    int cpu = 0;
    if (i_read("/proc/stat", buf, sizeof(buf)) > 0 &&
        sscanf(buf, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &u, &ni, &sy, &id, &io, &irq, &sirq, &steal) >= 4) {
        unsigned long long all = u + ni + sy + id + io + irq + sirq + steal, idle = id + io;
        if (app->cpu_total && all > app->cpu_total)
            cpu = (int)(100.0 * (double)((all - app->cpu_total) - (idle - app->cpu_idle)) / (double)(all - app->cpu_total) + 0.5);
        app->cpu_total = all;
        app->cpu_idle = idle;
    }
    if (i_read("/proc/meminfo", buf, sizeof(buf)) > 0) {
        char *p = strstr(buf, "MemTotal:"), *q = strstr(buf, "MemAvailable:");
        if (p)
            mt = strtoull(p + 9, NULL, 10) * 1024;
        if (q)
            ma = strtoull(q + 13, NULL, 10) * 1024;
    }
    double secs = 0;
    if (i_read("/proc/uptime", buf, sizeof(buf)) > 0)
        secs = atof(buf);
    i_human(mt > ma ? mt - ma : 0, used, sizeof(used));
    i_human(mt, total, sizeof(total));
    int ud = (int)(secs / 86400), uh = (int)(secs / 3600) % 24, um = (int)(secs / 60) % 60;
    if (ud)
        snprintf(up, sizeof(up), "%dd %d:%02d", ud, uh, um);
    else
        snprintf(up, sizeof(up), "%d:%02d", uh, um);
    snprintf(buf, sizeof(buf), gui_text(TXT_SUMMARY), cpu, used, total, (int)app->nprocs, up);
    label_text(app->summary, buf);
    i_filter(app);
    if (app->nprocs) {
        const PRow *b = &app->procs[0];
        for (uint32_t k = 1; k < app->nprocs; k++)
            if (app->procs[k].cpu > b->cpu)
                b = &app->procs[k];
        if (dt > 0)
            i_trace(app, "busiest %s %d %.0f%%", b->name, b->pid, b->cpu);
    }
}

/* ---- the table ---- */

static void i_OnData(App *app, Event *e)
{
    switch (event_type(e)) {
    case ekGUI_EVENT_TBL_NROWS: {
        uint32_t *n = event_result(e, uint32_t);
        *n = app->nshown;
        break;
    }
    case ekGUI_EVENT_TBL_CELL: {
        const EvTbPos *pos = event_params(e, EvTbPos);
        EvTbCell *cell = event_result(e, EvTbCell);
        const PRow *p = pos->row < app->nshown ? &app->shown[pos->row] : NULL;
        app->cell[0] = 0;
        cell->align = pos->col == 0 ? ekLEFT : ekRIGHT;
        if (p) {
            switch (pos->col) {
            case 0: snprintf(app->cell, sizeof(app->cell), "%s", p->name); break;
            case 1: snprintf(app->cell, sizeof(app->cell), "%d", p->pid); break;
            case 2: snprintf(app->cell, sizeof(app->cell), "%.1f", p->cpu); break;
            case 3: i_human(p->rss, app->cell, sizeof(app->cell)); break;
            default: snprintf(app->cell, sizeof(app->cell), "%d", p->threads); break;
            }
        }
        cell->text = app->cell;
        break;
    }
    default:
        break;
    }
}

static void i_OnSelect(App *app, Event *e)
{
    const ArrSt(uint32_t) *sel = tableview_selected(app->table);
    unref(e);
    if (sel && arrst_size(sel, uint32_t)) {
        uint32_t r = *arrst_get_const(sel, 0, uint32_t);
        if (r < app->nshown && app->shown[r].pid != app->selected_pid) {
            app->selected_pid = app->shown[r].pid;
            i_trace(app, "selected %d %s", app->shown[r].pid, app->shown[r].name);
        }
    }
}

static void i_OnHeader(App *app, Event *e)
{
    const EvButton *p = event_params(e, EvButton);
    int col = (int)p->index;
    if (col == app->sort_col)
        app->sort_desc = !app->sort_desc;
    else {
        app->sort_col = col;
        app->sort_desc = col >= 2;      /* (numbers the biggest first, names from A) */
    }
    for (uint32_t k = 0; k < 5; k++)
        tableview_header_indicator(app->table, k, k == (uint32_t)col ? (app->sort_desc ? ekINDDOWN_ARROW : ekINDUP_ARROW) : 0);
    i_filter(app);
}

/* ---- ending one ---- */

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
    layout_hsize(main, 0, 340);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, first);
    window_title(w, gui_text(TXT_ACTIVITY));
    window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    r = window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static void i_end(App *app, bool_t force)
{
    const PRow *p = NULL;
    char q[400];
    for (uint32_t k = 0; k < app->nshown; k++)
        if (app->shown[k].pid == app->selected_pid)
            p = &app->shown[k];
    if (!p)
        return;
    PRow pr = *p;
    const char *const names[] = { force ? TXT_FORCE_BUTTON : TXT_QUIT_BUTTON, TXT_CANCEL };
    snprintf(q, sizeof(q), gui_text(force ? TXT_FORCE_ASK : TXT_QUIT_ASK), pr.name, pr.pid);
    if (i_ask(app, q, 2, names) != 0)
        return;
    if (kill(pr.pid, force ? SIGKILL : SIGTERM) != 0) {
        const char *const ok[] = { TXT_OK };
        snprintf(q, sizeof(q), gui_text(TXT_NOT_ENDED), pr.name, pr.pid, strerror(errno));
        i_ask(app, q, 1, ok);
        return;
    }
    i_trace(app, "%s %d %s", force ? "force quit" : "quit", pr.pid, pr.name);
    app->last = 0;                      /* (looked at again at once) */
}

static void i_mQuitProc(App *app, Event *e) { unref(e); i_end(app, FALSE); }
static void i_mForce(App *app, Event *e) { unref(e); i_end(app, TRUE); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }

static void i_mFind(App *app, Event *e)
{
    unref(e);
    window_focus(app->window, guicontrol(app->filter));
}

static void i_OnFilter(App *app, Event *e)
{
    unref(e);
    app->filter_due = TRUE;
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
    Menu *bar = menu_create(), *file = menu_create(), *proc = menu_create();
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(proc, TXT_FIND, L(i_mFind), ekKEY_F, CTRL);
    i_item(proc, TXT_QUIT_PROC, L(i_mQuitProc), ekKEY_D, CTRL);
    i_item(proc, TXT_FORCE_PROC, L(i_mForce), ekKEY_K, CTRL);
    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_PROCESS, proc);
    return bar;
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
    Layout *main = layout_create(1, 3), *top = layout_create(5, 1);
    Label *fl = label_create();
    const char *const heads[] = { TXT_COL_NAME, TXT_COL_PID, TXT_COL_CPU, TXT_COL_MEM, TXT_COL_THREADS };
    static const real32_t widths[] = { 230, 70, 70, 90, 70 };
    gui_respack(res_activity_respack);
    i_ui_language();
    i_APP = app;
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->shown = app->shown_;
    app->sort_col = 2;
    app->sort_desc = 1;
    app->hz = (double)sysconf(_SC_CLK_TCK);

    app->filter = edit_create();
    edit_OnFilter(app->filter, L(i_OnFilter));
    label_text(fl, TXT_FILTER);
    layout_label(top, fl, 0, 0);
    layout_edit(top, app->filter, 1, 0);
    layout_button(top, i_push(TXT_QUIT_BUTTON, L(i_mQuitProc)), 3, 0);
    layout_button(top, i_push(TXT_FORCE_BUTTON, L(i_mForce)), 4, 0);
    layout_hsize(top, 1, 200);
    layout_hmargin(top, 0, 6);
    layout_hmargin(top, 3, 6);
    layout_hexpand(top, 2);

    app->table = tableview_create();
    tableview_OnData(app->table, L(i_OnData));
    tableview_OnSelect(app->table, L(i_OnSelect));
    tableview_OnHeaderClick(app->table, L(i_OnHeader));
    for (uint32_t k = 0; k < 5; k++) {
        uint32_t c = tableview_add_column_text(app->table);
        tableview_header_title(app->table, c, heads[k]);
        tableview_column_width(app->table, c, widths[k]);
        tableview_header_align(app->table, c, k ? ekRIGHT : ekLEFT);
    }
    tableview_header_clickable(app->table, TRUE);
    tableview_header_indicator(app->table, 2, ekINDDOWN_ARROW);
    tableview_size(app->table, s2df(560, 380));
    tableview_grid(app->table, FALSE, TRUE);

    app->summary = label_create();
    label_text(app->summary, "CPU 100% - memory 999.9 MB of 999.9 MB - 9999 processes - up 99d 23:59");
    layout_layout(main, top, 0, 0);
    layout_tableview(main, app->table, 0, 1);
    layout_label(main, app->summary, 0, 2);
    layout_halign(main, 0, 2, ekJUSTIFY);
    layout_vmargin(main, 0, 6);
    layout_vmargin(main, 1, 6);
    layout_vexpand(main, 1);
    layout_margin(main, 8);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_ACTIVITY));
    window_origin(app->window, v2df(120, 70));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_look(app, 0);
    app->lang_mark = gui_text(TXT_ACTIVITY);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->table));
    i_trace(app, "ready, %u processes", (unsigned)app->nprocs);
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    if (app->filter_due) {
        app->filter_due = FALSE;
        i_filter(app);
        i_trace(app, "filter \"%s\": %u shown%s%s", edit_get_text(app->filter), (unsigned)app->nshown,
                app->nshown ? ", the first " : "", app->nshown ? app->shown[0].name : "");
    }
    if (app->last == 0 || ctime - app->last >= EVERY)
        i_look(app, ctime > 0 ? ctime : 0.001);
    if (gui_text(TXT_ACTIVITY) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_ACTIVITY);
        window_title(app->window, gui_text(TXT_ACTIVITY));
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
