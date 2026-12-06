/*
 * activity.c - ACTIVITY.PRG, GemX's activity monitor (X11f2; D23; on AESXCL since X22): the person's processes,
 * what they take, Quit
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     ACTIVITY
 *
 * One window: the processes the person can see (GemX's /proc is hidepid: their own), each with its share of
 * the processor since the last look, its memory (resident), its threads; by any column (a header clicked: by it,
 * again: the other way), the busiest first; a filter by name.  Under them the machine's: the processor's use, the
 * memory used of all there is, how long it has been up.  Every two seconds read again.  Quit asks the one
 * selected to end (SIGTERM: it may save first); Force quit ends it at once (SIGKILL); each asked before.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Quit ^Q
 *   Process: Find ^F, Quit process... ^D, Force quit process... ^K
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), the processes a list view in report style; its
 * words its pack in the bundle (lang/strings.msg, the English, and lang/po/LL.po), in the person's language and
 * again when it changes.  With AXTRACE (or NAPPGUI_TRACE) in the environment (the gates') it says on its standard
 * output what it did ("ACTIVITY: ...").
 */
#include <aesxcl.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define EVERY 2.0                       /* seconds between looks */
#define TICK_MS 50
#define PROCS_MAX 4096
#define NCOLS 5

typedef struct {
    int pid;
    char name[96];
    unsigned long long ticks;           /* its utime + stime */
    double cpu;                         /* % of one processor since the last look */
    unsigned long long rss;             /* bytes */
    int threads;
} PRow;

static struct {
    AxControl *form, *filter, *filter_label, *quit_b, *force_b, *list, *summary, *timer;
    AxControl *m_file, *m_quit, *m_proc, *m_find, *m_quit_proc, *m_force;
    PRow procs[PROCS_MAX], shown[PROCS_MAX], old[PROCS_MAX];   /* (old: the last look's, for the shares) */
    int nprocs, nshown;
    int sort_col, sort_desc;
    int selected_pid;
    unsigned long long cpu_total, cpu_idle;     /* /proc/stat's, at the last look */
    double last, hz, t0;
    int cpu;                            /* the summary's, kept for a new language */
    double up_secs;
    unsigned long long mem_used, mem_total;
    int trace, filter_due, asking;
} app;

static const char *const COL_IDS[NCOLS] = { "TXT_COL_NAME", "TXT_COL_PID", "TXT_COL_CPU", "TXT_COL_MEM", "TXT_COL_THREADS" };
static const int COL_W[NCOLS] = { 230, 70, 70, 90, 70 };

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
    printf("ACTIVITY: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9 - app.t0;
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

/* ---- /proc ---- */

static int read_file(const char *path, char *buf, size_t n)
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
static void proc_name(int pid, const char *comm, char *out, size_t n)
{
    char path[64], cmd[1024];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    int r = read_file(path, cmd, sizeof(cmd));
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

static int cmp(const void *a, const void *b)
{
    const PRow *x = a, *y = b;
    int r = 0;
    switch (app.sort_col) {
    case 0: r = strcasecmp(x->name, y->name); break;
    case 1: r = x->pid < y->pid ? -1 : x->pid > y->pid; break;
    case 2: r = x->cpu < y->cpu ? -1 : x->cpu > y->cpu; break;
    case 3: r = x->rss < y->rss ? -1 : x->rss > y->rss; break;
    default: r = x->threads - y->threads; break;
    }
    if (!r)
        r = x->pid < y->pid ? -1 : 1;
    return app.sort_desc ? -r : r;
}

static void human(unsigned long long bytes, char *out, size_t n)
{
    if (bytes >= (1ULL << 30))
        snprintf(out, n, "%.1f GB", bytes / (double)(1ULL << 30));
    else if (bytes >= (1ULL << 20))
        snprintf(out, n, "%.1f MB", bytes / (double)(1ULL << 20));
    else
        snprintf(out, n, "%llu KB", bytes >> 10);
}

/* ---- the list ---- */

static void set_sub(int row, int sub, const char *s)
{
    if (strcmp(ax_sub_item(app.list, row, sub), s))
        ax_set_sub_item(app.list, row, sub, s);
}

/* the rows shown as the list's items: those there rewritten, the rest added or taken away (its scroll kept) */
static void fill(void)
{
    char cell[64];
    int n = ax_items_count(app.list);
    ax_begin_update(app.form);
    for (int k = 0; k < app.nshown; k++) {
        const PRow *p = &app.shown[k];
        if (k < n) {
            if (strcmp(ax_item(app.list, k), p->name))
                ax_set_item(app.list, k, p->name);
        } else {
            ax_items_add(app.list, p->name);
        }
        snprintf(cell, sizeof(cell), "%d", p->pid);
        set_sub(k, 0, cell);
        snprintf(cell, sizeof(cell), "%.1f", p->cpu);
        set_sub(k, 1, cell);
        human(p->rss, cell, sizeof(cell));
        set_sub(k, 2, cell);
        snprintf(cell, sizeof(cell), "%d", p->threads);
        set_sub(k, 3, cell);
    }
    for (int k = n - 1; k >= app.nshown; k--)
        ax_items_delete(app.list, k);
    ax_end_update(app.form);
}

static void filter(void)
{
    const char *q = ax_text(app.filter);
    app.nshown = 0;
    for (int k = 0; k < app.nprocs; k++)
        if (!q[0] || strcasestr(app.procs[k].name, q))
            app.shown[app.nshown++] = app.procs[k];
    qsort(app.shown, (size_t)app.nshown, sizeof(PRow), cmp);
    fill();
    /* the selected process kept selected (its row moves) */
    int sel = -1;
    for (int k = 0; k < app.nshown && sel < 0; k++)
        if (app.shown[k].pid == app.selected_pid)
            sel = k;
    if (sel < 0 && app.nshown)
        sel = 0;
    app.selected_pid = sel >= 0 ? app.shown[sel].pid : 0;
    if (ax_item_index(app.list) != sel)
        ax_set_item_index(app.list, sel);
}

static void show_summary(void)
{
    char text[400], used[32], total[32], up[32];
    double secs = app.up_secs;
    human(app.mem_used, used, sizeof(used));
    human(app.mem_total, total, sizeof(total));
    int ud = (int)(secs / 86400), uh = (int)(secs / 3600) % 24, um = (int)(secs / 60) % 60;
    if (ud)
        snprintf(up, sizeof(up), "%dd %d:%02d", ud, uh, um);
    else
        snprintf(up, sizeof(up), "%d:%02d", uh, um);
    snprintf(text, sizeof(text), T("TXT_SUMMARY"), app.cpu, used, total, app.nprocs, up);
    ax_set_caption(app.summary, text);
}

static void look(double t)
{
    DIR *d = opendir("/proc");
    struct dirent *e;
    PRow *old = app.old;
    int nold = app.nprocs;
    double dt = app.last > 0 ? t - app.last : 0;
    memcpy(old, app.procs, (size_t)nold * sizeof(PRow));
    app.nprocs = 0;
    while (d && (e = readdir(d)) && app.nprocs < PROCS_MAX) {
        char path[64], buf[1024], comm[64];
        int pid = atoi(e->d_name);
        if (pid <= 0)
            continue;
        snprintf(path, sizeof(path), "/proc/%d/stat", pid);
        if (read_file(path, buf, sizeof(buf)) <= 0)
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
        PRow *p = &app.procs[app.nprocs++];
        p->pid = pid;
        proc_name(pid, comm, p->name, sizeof(p->name));
        p->ticks = ut + st;
        p->rss = rss * (unsigned long long)sysconf(_SC_PAGESIZE);
        p->threads = (int)threads;
        p->cpu = 0;
        for (int k = 0; k < nold && dt > 0; k++)
            if (old[k].pid == pid) {
                p->cpu = (double)(p->ticks - old[k].ticks) / app.hz / dt * 100.0;
                break;
            }
    }
    if (d)
        closedir(d);
    app.last = t;

    /* the machine's: processor, memory, uptime */
    char buf[4096];
    unsigned long long u = 0, ni = 0, sy = 0, id = 0, io = 0, irq = 0, sirq = 0, steal = 0, mt = 0, ma = 0;
    app.cpu = 0;
    if (read_file("/proc/stat", buf, sizeof(buf)) > 0 &&
        sscanf(buf, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &u, &ni, &sy, &id, &io, &irq, &sirq, &steal) >= 4) {
        unsigned long long all = u + ni + sy + id + io + irq + sirq + steal, idle = id + io;
        if (app.cpu_total && all > app.cpu_total)
            app.cpu = (int)(100.0 * (double)((all - app.cpu_total) - (idle - app.cpu_idle)) / (double)(all - app.cpu_total) + 0.5);
        app.cpu_total = all;
        app.cpu_idle = idle;
    }
    if (read_file("/proc/meminfo", buf, sizeof(buf)) > 0) {
        char *p = strstr(buf, "MemTotal:"), *q = strstr(buf, "MemAvailable:");
        if (p)
            mt = strtoull(p + 9, NULL, 10) * 1024;
        if (q)
            ma = strtoull(q + 13, NULL, 10) * 1024;
    }
    app.up_secs = 0;
    if (read_file("/proc/uptime", buf, sizeof(buf)) > 0)
        app.up_secs = atof(buf);
    app.mem_used = mt > ma ? mt - ma : 0;
    app.mem_total = mt;
    show_summary();
    filter();
    if (app.nprocs) {
        const PRow *b = &app.procs[0];
        for (int k = 1; k < app.nprocs; k++)
            if (app.procs[k].cpu > b->cpu)
                b = &app.procs[k];
        if (dt > 0)
            trace("busiest %s %d %.0f%%", b->name, b->pid, b->cpu);
    }
}

/* the columns' captions, the sorted one with its arrow */
static void columns(void)
{
    char text[512] = "";
    size_t at = 0;
    for (int k = 0; k < NCOLS; k++)
        at += (size_t)snprintf(text + at, sizeof(text) - at, "%s%s%s", k ? "\n" : "", T(COL_IDS[k]),
                               k == app.sort_col ? (app.sort_desc ? " \xE2\x96\xBC" : " \xE2\x96\xB2") : "");
    int w[NCOLS];
    for (int k = 0; k < NCOLS; k++)
        w[k] = ax_sections_count(app.list) > k ? ax_section_width(app.list, k) : COL_W[k];
    AxValue v = { AXV_STR, 0, 0, text };
    ax_member_set(app.list, "Columns", NULL, 0, &v);
    for (int k = 0; k < NCOLS; k++)
        ax_set_section_width(app.list, k, w[k]);
}

static void on_select(AxControl *s, void *d)
{
    int r = ax_item_index(app.list);
    if (r >= 0 && r < app.nshown && app.shown[r].pid != app.selected_pid) {
        app.selected_pid = app.shown[r].pid;
        trace("selected %d %s", app.shown[r].pid, app.shown[r].name);
    }
}

static void on_column(AxControl *s, void *d)
{
    int col = ax_clicked_section(app.list);
    if (col < 0 || col >= NCOLS)
        return;
    if (col == app.sort_col)
        app.sort_desc = !app.sort_desc;
    else {
        app.sort_col = col;
        app.sort_desc = col >= 2;       /* (numbers the biggest first, names from A) */
    }
    columns();
    filter();
}

/* ---- ending one ---- */

/* a question in a modal form of its own: the button chosen (0 the first, the default), -1 none */
static int ask(const char *text, int n, const char *const *ids)
{
    AxControl *w = ax_create(AX_FORM, NULL, "AskForm");
    ax_set_border_style(w, AX_BSDIALOG);
    ax_set_caption(w, T("TXT_ACTIVITY"));
    ax_set_client_size(w, 368, 128);
    ax_set_form_position(w, AX_POMAINFORMCENTER);
    AxControl *l = ax_create(AX_LABEL, w, "Question");
    ax_set_word_wrap(l, 1);
    ax_set_bounds(l, 14, 14, 340, 60);
    ax_set_caption(l, text);
    /* (the buttons made left to right: the first, the default, takes the focus, so Return is it) */
    AxControl *first = NULL;
    int x = 354 - n * 110 - (n - 1) * 8;
    for (int i = 0; i < n; i++) {
        char name[16];
        snprintf(name, sizeof(name), "Button%d", i + 1);
        AxControl *b = ax_create(AX_BUTTON, w, name);
        ax_set_caption(b, T(ids[i]));
        ax_set_bounds(b, x, 84, 110, 30);
        x += 118;
        ax_set_modal_result(b, 100 + i);
        if (i == 0) {
            ax_set_default(b, 1);
            first = b;
        }
        if (i == n - 1)
            ax_set_cancel(b, 1);
    }
    ax_set_focus(first);
    app.asking = 1;
    int r = ax_show_modal(w);
    app.asking = 0;
    ax_free(w);
    return r >= 100 && r < 100 + n ? r - 100 : -1;
}

static void end_one(int force)
{
    const PRow *p = NULL;
    char q[400];
    if (app.asking)
        return;
    for (int k = 0; k < app.nshown; k++)
        if (app.shown[k].pid == app.selected_pid)
            p = &app.shown[k];
    if (!p)
        return;
    PRow pr = *p;
    const char *const ids[] = { force ? "TXT_FORCE_BUTTON" : "TXT_QUIT_BUTTON", "TXT_CANCEL" };
    snprintf(q, sizeof(q), T(force ? "TXT_FORCE_ASK" : "TXT_QUIT_ASK"), pr.name, pr.pid);
    if (ask(q, 2, ids) != 0)
        return;
    if (kill(pr.pid, force ? SIGKILL : SIGTERM) != 0) {
        const char *const ok[] = { "TXT_OK" };
        snprintf(q, sizeof(q), T("TXT_NOT_ENDED"), pr.name, pr.pid, strerror(errno));
        ask(q, 1, ok);
        return;
    }
    trace("%s %d %s", force ? "force quit" : "quit", pr.pid, pr.name);
    app.last = 0;                       /* (looked at again at once) */
}

static void on_quit_proc(AxControl *s, void *d) { end_one(0); }
static void on_force(AxControl *s, void *d) { end_one(1); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }
static void on_find(AxControl *s, void *d) { ax_set_focus(app.filter); }
static void on_filter(AxControl *s, void *d) { app.filter_due = 1; }

static void on_tick(AxControl *s, void *d)
{
    if (app.filter_due) {
        app.filter_due = 0;
        filter();
        trace("filter \"%s\": %d shown%s%s", ax_text(app.filter), app.nshown,
              app.nshown ? ", the first " : "", app.nshown ? app.shown[0].name : "");
    }
    double t = now();
    if (app.last == 0 || t - app.last >= EVERY)
        look(t > 0 ? t : 0.001);
}

/* ---- the form ---- */

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_ACTIVITY"));
    ax_set_caption(app.filter_label, T("TXT_FILTER"));
    ax_set_caption(app.quit_b, T("TXT_QUIT_BUTTON"));
    ax_set_caption(app.force_b, T("TXT_FORCE_BUTTON"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_proc, T("TXT_PROCESS"));
    ax_set_caption(app.m_find, T("TXT_FIND"));
    ax_set_caption(app.m_quit_proc, T("TXT_QUIT_PROC"));
    ax_set_caption(app.m_force, T("TXT_FORCE_PROC"));
    columns();
    show_summary();
}

static AxControl *item(AxControl *parent, const char *name, const char *keys, AxNotifyEvent fn)
{
    AxControl *it = ax_create(AX_MENUITEM, parent, name);
    if (keys)
        ax_set_short_cut(it, keys);
    if (fn)
        ax_on_click(it, fn, NULL);
    return it;
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "ActivityForm");
    ax_set_client_size(f, 576, 454);
    ax_set_left(f, 120);
    ax_set_top(f, 70);

    app.filter_label = ax_create(AX_LABEL, f, "FilterLabel");
    ax_set_bounds(app.filter_label, 8, 12, 56, 20);
    app.filter = ax_create(AX_EDIT, f, "Filter");
    ax_set_bounds(app.filter, 66, 8, 200, 24);
    ax_set_focus_control(app.filter_label, app.filter);
    ax_on_change(app.filter, on_filter, NULL);
    app.force_b = ax_create(AX_BUTTON, f, "ForceButton");
    ax_set_bounds(app.force_b, 458, 6, 110, 28);
    ax_set_anchors(app.force_b, AX_AKTOP | AX_AKRIGHT);
    ax_on_click(app.force_b, on_force, NULL);
    app.quit_b = ax_create(AX_BUTTON, f, "QuitButton");
    ax_set_bounds(app.quit_b, 362, 6, 90, 28);
    ax_set_anchors(app.quit_b, AX_AKTOP | AX_AKRIGHT);
    ax_on_click(app.quit_b, on_quit_proc, NULL);

    app.list = ax_create(AX_LISTVIEW, f, "Processes");
    ax_set_view_style(app.list, AX_VSREPORT);
    ax_set_bounds(app.list, 8, 40, 560, 380);
    ax_set_anchors(app.list, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_row_select(app.list, 1);
    ax_set_grid_lines(app.list, 1);
    for (int k = 0; k < NCOLS; k++)
        ax_columns_add(app.list, T(COL_IDS[k]), COL_W[k]);
    ax_on_select(app.list, on_select, NULL);
    ax_on_column_click(app.list, on_column, NULL);

    app.summary = ax_create(AX_LABEL, f, "Summary");
    ax_set_bounds(app.summary, 8, 426, 560, 20);
    ax_set_anchors(app.summary, AX_AKLEFT | AX_AKRIGHT | AX_AKBOTTOM);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_proc = item(menu, "ProcessMenu", NULL, NULL);
    app.m_find = item(app.m_proc, "FindItem", "Ctrl+F", on_find);
    app.m_quit_proc = item(app.m_proc, "QuitProcessItem", "Ctrl+D", on_quit_proc);
    app.m_force = item(app.m_proc, "ForceQuitItem", "Ctrl+K", on_force);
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
    app.trace = getenv("AXTRACE") != NULL || getenv("NAPPGUI_TRACE") != NULL;
    app.sort_col = 2;
    app.sort_desc = 1;
    app.hz = (double)sysconf(_SC_CLK_TCK);
    app.t0 = 0;
    app.t0 = now() - 1.0;               /* (a look's time is never 0: 0 is "look now") */
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "ACTIVITY: no AES\n");
        return 1;
    }
    words();
    make_form();
    look(now());
    ax_set_focus(app.list);
    trace("ready, %d processes", app.nprocs);
    ax_run();
    trace("ended");
    ax_done();
    return 0;
}
