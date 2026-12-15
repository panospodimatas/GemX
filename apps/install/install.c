/*
 * install.c - INSTALL.PRG, GemX's installer (X24c; on AESXCL, D49): the live system put on a disk of the computer
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     INSTALL                     its window, on the live system (the ISO's: X24b)
 *
 * The live system's Desktop starts it with the session and keeps its icon (gem/desktop/deskinf.c).  Its window
 * lists the computer's disks (admind's SYSTEM disks, sysinstall's: every disk but the one the live system started
 * from -- its size, its maker's name, what is on it now), asks for the first person (a name and a password,
 * twice) and for a tick that the chosen disk is to be erased; Install sends admind "SYSTEM install DISK" with
 * the first person as its data, asked as the live person (an admin with no password: init/admind.c), and
 * admind runs sysinstall as root (init/sysinstall.c: the partitions, the EFI partition, both slots, Data, the
 * firmware's boot entries).  The request is a child's, so the window goes on; its bar follows
 * /run/sysinstall.progress.  Once done, Restart restarts the computer (INIT's /run/init.ctl) -- the firmware then
 * starts the installed GemX, and the login form asks for the first person's password.
 *
 * An unattended install (the gates', and anyone's who installs many machines): a removable disk with
 * INSTALL.INF at its top, mounted by mediad under /Media while the window is open, whose lines name the disk
 * and its size in bytes -- both must be the disk's, so no other disk is erased -- and the first person:
 *     disk = vda
 *     size = 17179869184
 *     name = ann
 *     password = ...
 *     restart = yes              (the computer restarted once it is done)
 *     locale = el_GR             (X28a: the installed system's language, keyboard and time zone; without them,
 *     keyboard = GR               the live session's -- the live person's LANG.INF and the machine's zone)
 *     zone = Europe/Athens
 * The window shows what it does as if it were typed.
 *
 * On an installed GemX it says so and installs nothing: GemX is installed from the live system.  With AXTRACE in
 * the environment it says on its standard output what it did ("INSTALL: ...").
 */
#include <aesxcl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include "appinst/adminreq.h"

#define PROGRESS "/run/sysinstall.progress"
#define MEDIA "/Media"
#define TICK_MS 250
#define INF_SECS 90                     /* how long an INSTALL.INF is looked for */
#define MAXDISKS 32

struct disk {
    char name[32], model[96], parts[256];
    unsigned long long bytes;
    int removable, used;
};

static struct {
    AxControl *form, *intro, *list, *on_it, *name, *pw, *pw2, *erase, *bar, *status, *install, *quit, *restart;
    AxControl *timer, *m_file, *m_install, *m_quit;
    struct disk disks[MAXDISKS];
    int ndisks, live;
    unsigned long long need;
    int state;                          /* 0 choosing, 1 installing, 2 done, 3 failed */
    pid_t child;
    int pipe;                           /* the child's answer */
    char answer[16384];
    size_t alen;
    int ticks, auto_restart, unattended;
    int trace;
    char inf_locale[16], inf_kbd[8], inf_zone[72];  /* INSTALL.INF's (X28a) */
} app;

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
    printf("INSTALL: ");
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

/* account.c's rule for a name: a small letter, then letters, digits, - and _; at most 16 */
static int good_name(const char *s)
{
    size_t n = strlen(s);
    if (n < 1 || n > 16 || !(s[0] >= 'a' && s[0] <= 'z'))
        return 0;
    for (size_t k = 1; k < n; k++)
        if (!((s[k] >= 'a' && s[k] <= 'z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '-' || s[k] == '_'))
            return 0;
    return strcmp(s, "root") && strcmp(s, "live");
}

static void size_text(unsigned long long b, char *out, size_t n)
{
    if (b >= 1000ull * 1000 * 1000 * 1000)
        snprintf(out, n, "%.1f TB", b / 1e12);
    else
        snprintf(out, n, "%.1f GB", b / 1e9);
}

/* sysinstall disks, asked of admind (root's: the live medium, a CD, is root's to read): the list; 0, or its exit
 * code (20: not the live system), -1 refused (an installed GemX: no live person) */
static int read_disks(void)
{
    static char out[16384];
    struct passwd *me = getpwuid(getuid());
    app.ndisks = 0;
    int r = me ? admin_request(me->pw_name, "", "SYSTEM disks", NULL, 0, out, sizeof(out)) : -1;
    if (r != 0)
        return r;
    for (char *line, *rest = out; (line = strsep(&rest, "\n")) != NULL;) {
        char *v[8];
        int n = 0;
        for (char *p = line, *t; n < 8 && (t = strsep(&p, "\t")) != NULL;)
            v[n++] = t;
        if (n == 2 && !strcmp(v[0], "need"))
            app.need = strtoull(v[1], NULL, 10);
        else if (n == 7 && !strcmp(v[0], "disk") && app.ndisks < MAXDISKS) {
            struct disk *d = &app.disks[app.ndisks++];
            snprintf(d->name, sizeof(d->name), "%s", v[1]);
            d->bytes = strtoull(v[2], NULL, 10);
            d->removable = atoi(v[3]);
            d->used = atoi(v[4]);
            snprintf(d->model, sizeof(d->model), "%s", v[5]);
            snprintf(d->parts, sizeof(d->parts), "%s", v[6]);
        }
    }
    return 0;
}

static void fill_list(void)
{
    char text[512], sz[32];
    ax_items_clear(app.list);
    for (int k = 0; k < app.ndisks; k++) {
        struct disk *d = &app.disks[k];
        size_text(d->bytes, sz, sizeof(sz));
        snprintf(text, sizeof(text), "%s   %s   %s%s%s", d->name, sz, d->model[0] ? d->model : T("TXT_NO_MODEL"),
                 d->removable ? T("TXT_REMOVABLE") : "", d->used ? T("TXT_IN_USE") : "");
        ax_items_add(app.list, text);
    }
}

static struct disk *chosen(void)
{
    int i = ax_item_index(app.list);
    return i >= 0 && i < app.ndisks ? &app.disks[i] : NULL;
}

/* what the disk holds, and whether it can take GemX; Install enabled when everything is there */
static void update(AxControl *s, void *d)
{
    struct disk *dk = chosen();
    char text[600] = "", sz[32];
    int ok = 0;
    if (app.state != 0)
        return;
    if (!app.live)
        text[0] = 0;
    else if (!dk)
        snprintf(text, sizeof(text), "%s", app.ndisks ? T("TXT_CHOOSE") : T("TXT_NO_DISKS"));
    else if (dk->used)
        snprintf(text, sizeof(text), T("TXT_USED"), dk->name);
    else if (dk->bytes < app.need) {
        size_text(app.need, sz, sizeof(sz));
        snprintf(text, sizeof(text), T("TXT_SMALL"), dk->name, sz);
    } else {
        ok = 1;
        snprintf(text, sizeof(text), strcmp(dk->parts, "-") ? T("TXT_ON_IT") : T("TXT_EMPTY"), dk->parts);
    }
    if (app.live)
        ax_set_caption(app.on_it, text);
    const char *pw = ax_text(app.pw), *pw2 = ax_text(app.pw2);
    int person = good_name(ax_text(app.name)) && pw[0] && !strcmp(pw, pw2);
    ax_set_enabled(app.install, ok && person && ax_checked(app.erase));
    ax_set_enabled(app.m_install, ok && person && ax_checked(app.erase));
    if (app.live)
        ax_set_caption(app.status, !ax_text(app.name)[0] || good_name(ax_text(app.name)) ?
                       (pw2[0] && strcmp(pw, pw2) ? T("TXT_PW_DIFFER") : "") : T("TXT_BAD_NAME"));
}

/* the live session's language and keyboard (the live person's LANG.INF, the Desktop's Settings) and the machine's
 * time zone (/etc/localtime's link into /System/share/zoneinfo), for the installed system (X28a): "locale = ...",
 * "keyboard = ...", "keyboards = ...", "zone = ..." lines, INSTALL.INF's first; "" when there are none */
static int choices(char *out, size_t n)
{
    char path[PATH_MAX], line[256], loc[16] = "", kbd[8] = "", kbds[80] = "", zone[72] = "";
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/LANG.INF", home && *home ? home : "/nonexistent");
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof(line), f)) {
        char *v = strchr(line, '=');
        if (!v || line[0] == ';' || line[0] == '#')
            continue;
        *v++ = 0;
        while (*v == ' ')
            v++;
        v[strcspn(v, " \r\n")] = 0;
        line[strcspn(line, " \t")] = 0;
        if (!strcmp(line, "locale"))
            snprintf(loc, sizeof(loc), "%s", v);
        else if (!strcmp(line, "keyboard"))
            snprintf(kbd, sizeof(kbd), "%s", v);
        else if (!strcmp(line, "keyboards"))
            snprintf(kbds, sizeof(kbds), "%s", v);
    }
    if (f)
        fclose(f);
    const char *zi = "/System/share/zoneinfo/";
    if (realpath("/etc/localtime", path) && !strncmp(path, zi, strlen(zi)))
        snprintf(zone, sizeof(zone), "%s", path + strlen(zi));
    if (app.inf_locale[0])
        snprintf(loc, sizeof(loc), "%s", app.inf_locale);
    if (app.inf_kbd[0]) {
        snprintf(kbd, sizeof(kbd), "%s", app.inf_kbd);
        snprintf(kbds, sizeof(kbds), "%s%s", kbd, strcmp(kbd, "US") ? ",US" : "");
    }
    if (app.inf_zone[0])
        snprintf(zone, sizeof(zone), "%s", app.inf_zone);
    int k = 0;
    out[0] = 0;
    if (loc[0])
        k += snprintf(out + k, n - (size_t)k, "locale = %s\n", loc);
    if (kbd[0] && (size_t)k < n)
        k += snprintf(out + k, n - (size_t)k, "keyboard = %s\n", kbd);
    if (kbds[0] && (size_t)k < n)
        k += snprintf(out + k, n - (size_t)k, "keyboards = %s\n", kbds);
    if (zone[0] && (size_t)k < n)
        k += snprintf(out + k, n - (size_t)k, "zone = %s\n", zone);
    trace("the live session's choices: %s%s%s%s", loc[0] ? loc : "-", kbd[0] ? ", " : "", kbd, zone[0] ? ", " : "");
    return k < (int)n ? k : (int)n - 1;
}

/* the request, in a child: admind's answer on the pipe ("CODE\n" and its output) */
static void start(void)
{
    struct disk *dk = chosen();
    int p[2];
    char action[128], data[512];
    struct passwd *me = getpwuid(getuid());
    if (app.state != 0 || !dk || !ax_enabled(app.install) || !me || pipe2(p, O_CLOEXEC) != 0)
        return;
    snprintf(action, sizeof(action), "SYSTEM install %s", dk->name);
    int len = snprintf(data, sizeof(data), "name = %s\npassword = %s\n", ax_text(app.name), ax_text(app.pw));
    if (len > 0 && (size_t)len < sizeof(data))
        len += choices(data + len, sizeof(data) - (size_t)len);
    unlink(PROGRESS);
    trace("installing on %s (%llu bytes) for %s", dk->name, dk->bytes, ax_text(app.name));
    app.child = fork();
    if (app.child == 0) {
        static char out[16384];
        close(p[0]);
        int code = admin_request(me->pw_name, "", action, data, (size_t)len, out, sizeof(out));
        dprintf(p[1], "%d\n%s", code, out);
        _exit(0);
    }
    explicit_bzero(data, sizeof(data));
    close(p[1]);
    if (app.child < 0) {
        close(p[0]);
        return;
    }
    app.pipe = p[0];
    fcntl(app.pipe, F_SETFL, O_NONBLOCK);
    app.alen = 0;
    app.state = 1;
    for (AxControl *c, **cs = (AxControl *[]){ app.list, app.name, app.pw, app.pw2, app.erase, app.install,
                                               app.m_install, app.quit, app.m_quit, NULL }; (c = *cs); cs++)
        ax_set_enabled(c, 0);
    ax_set_position(app.bar, 0);
    ax_set_caption(app.status, T("TXT_STARTING"));
}

static void restart(void)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    snprintf(a.sun_path, sizeof(a.sun_path), "/run/init.ctl");
    trace("restarting the computer");
    if (s >= 0 && connect(s, (struct sockaddr *)&a, sizeof(a)) == 0 && write(s, "reboot\n", 7) == 7) {
        char r[64];
        (void)!read(s, r, sizeof(r));
    } else
        ax_set_caption(app.status, T("TXT_NO_RESTART"));
    if (s >= 0)
        close(s);
}

/* the child's answer read; once it ended: done or failed */
static void poll_child(void)
{
    char buf[4096], line[256];
    ssize_t n;
    while ((n = read(app.pipe, buf, sizeof(buf))) > 0)
        if (app.alen + (size_t)n < sizeof(app.answer) - 1) {
            memcpy(app.answer + app.alen, buf, (size_t)n);
            app.alen += (size_t)n;
        }
    FILE *f = fopen(PROGRESS, "r");
    if (f) {
        if (fgets(line, sizeof(line), f)) {
            int pct = atoi(line);
            char *t = strchr(line, ' ');
            if (pct >= 0) {
                ax_set_position(app.bar, pct);
                if (t) {
                    t[strcspn(t, "\r\n")] = 0;
                    ax_set_caption(app.status, t + 1);
                }
            }
        }
        fclose(f);
    }
    if (n != 0 || waitpid(app.child, NULL, WNOHANG) != app.child)
        return;
    close(app.pipe);
    app.answer[app.alen] = 0;
    int code = atoi(app.answer);
    char *out = strchr(app.answer, '\n');
    out = out ? out + 1 : "";
    /* the last line said: sysinstall's own words on how it went */
    char *end = out + strlen(out);
    while (end > out && (end[-1] == '\n' || end[-1] == ' '))
        *--end = 0;
    char *last = strrchr(out, '\n');
    last = last ? last + 1 : out;
    char text[600];
    if (code == 0) {
        app.state = 2;
        ax_set_position(app.bar, 100);
        snprintf(text, sizeof(text), T("TXT_DONE"), chosen() ? chosen()->name : "");
        ax_set_caption(app.on_it, text);
        ax_set_caption(app.status, T("TXT_RESTART_NOW"));
        ax_set_visible(app.restart, 1);
        ax_set_default(app.restart, 1);
        ax_set_enabled(app.quit, 1);
        ax_set_enabled(app.m_quit, 1);
        trace("done: %s", last);
        if (app.auto_restart)
            restart();
    } else {
        app.state = 3;
        snprintf(text, sizeof(text), T("TXT_FAILED"), last[0] ? last : T("TXT_NO_HELPER"));
        ax_set_caption(app.on_it, text);
        ax_set_caption(app.status, "");
        ax_set_enabled(app.quit, 1);
        ax_set_enabled(app.m_quit, 1);
        trace("failed (%d): %s", code, last);
    }
}

/* an unattended install: INSTALL.INF on a mounted disk, its disk and size the disk's */
static void look_for_inf(void)
{
    DIR *d = opendir(MEDIA);
    struct dirent *e;
    char path[PATH_MAX], line[512], disk[32] = "", name[32] = "", pw[256] = "";
    unsigned long long size = 0;
    int found = 0;
    while (d && !found && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.')
            continue;
        snprintf(path, sizeof(path), MEDIA "/%s/INSTALL.INF", e->d_name);
        FILE *f = fopen(path, "r");
        if (!f)
            continue;
        found = 1;
        app.auto_restart = 0;
        while (fgets(line, sizeof(line), f)) {
            char *v = strchr(line, '=');
            if (!v || line[0] == ';' || line[0] == '#')
                continue;
            *v++ = 0;
            while (*v == ' ')
                v++;
            v[strcspn(v, "\r\n")] = 0;
            line[strcspn(line, " \t")] = 0;
            if (!strcmp(line, "disk"))
                snprintf(disk, sizeof(disk), "%s", v);
            else if (!strcmp(line, "size"))
                size = strtoull(v, NULL, 10);
            else if (!strcmp(line, "name"))
                snprintf(name, sizeof(name), "%s", v);
            else if (!strcmp(line, "password"))
                snprintf(pw, sizeof(pw), "%s", v);
            else if (!strcmp(line, "restart"))
                app.auto_restart = !strcmp(v, "yes");
            else if (!strcmp(line, "locale"))
                snprintf(app.inf_locale, sizeof(app.inf_locale), "%s", v);
            else if (!strcmp(line, "keyboard"))
                snprintf(app.inf_kbd, sizeof(app.inf_kbd), "%s", v);
            else if (!strcmp(line, "zone"))
                snprintf(app.inf_zone, sizeof(app.inf_zone), "%s", v);
        }
        fclose(f);
    }
    if (d)
        closedir(d);
    if (!found)
        return;
    app.unattended = 1;
    trace("unattended: %s", path);
    int i = -1;
    for (int k = 0; k < app.ndisks; k++)
        if (!strcmp(app.disks[k].name, disk) && app.disks[k].bytes == size)
            i = k;
    if (i < 0) {
        char text[300];
        snprintf(text, sizeof(text), T("TXT_INF_NO_DISK"), disk, size);
        ax_set_caption(app.status, text);
        trace("unattended: no disk %s of %llu bytes", disk, size);
        return;
    }
    ax_set_item_index(app.list, i);
    ax_set_text(app.name, name);
    ax_set_text(app.pw, pw);
    ax_set_text(app.pw2, pw);
    ax_set_checked(app.erase, 1);
    explicit_bzero(pw, sizeof(pw));
    update(NULL, NULL);
    if (ax_enabled(app.install))
        start();
    else
        trace("unattended: %s cannot be used", disk);
}

static void on_tick(AxControl *s, void *d)
{
    app.ticks++;
    if (app.state == 1)
        poll_child();
    else if (app.state == 0 && app.live && !app.unattended && app.ticks % 4 == 0 && app.ticks < INF_SECS * 4)
        look_for_inf();
}

static void on_install(AxControl *s, void *d) { start(); }
static void on_restart(AxControl *s, void *d) { restart(); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

static void on_close_query(AxControl *s, int *can, void *d)
{
    *can = app.state != 1;              /* (not while it writes) */
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_INSTALL_GEMX"));
    ax_set_caption(app.intro, app.live ? T("TXT_INTRO") : T("TXT_INSTALLED"));
    ax_set_caption(ax_find(app.form, "DiskLabel"), T("TXT_DISK"));
    ax_set_caption(ax_find(app.form, "NameLabel"), T("TXT_NAME"));
    ax_set_caption(ax_find(app.form, "PwLabel"), T("TXT_PASSWORD"));
    ax_set_caption(ax_find(app.form, "Pw2Label"), T("TXT_AGAIN"));
    ax_set_caption(app.erase, T("TXT_ERASE"));
    ax_set_caption(app.install, T("TXT_INSTALL"));
    ax_set_caption(app.quit, T("TXT_QUIT"));
    ax_set_caption(app.restart, T("TXT_RESTART"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_install, T("TXT_INSTALL"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    if (app.state == 0) {
        int i = ax_item_index(app.list);
        fill_list();
        ax_set_item_index(app.list, i);
        update(NULL, NULL);
    }
}

static AxControl *label(AxControl *f, const char *id, int x, int y, int w)
{
    AxControl *l = ax_create(AX_LABEL, f, id);
    ax_set_bounds(l, x, y, w, 20);
    return l;
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "InstallForm");
    ax_set_border_style(f, AX_BSSINGLE);
    ax_set_client_size(f, 600, 428);
    ax_set_form_position(f, AX_POSCREENCENTER);
    app.intro = ax_create(AX_LABEL, f, "Intro");
    ax_set_word_wrap(app.intro, 1);     /* (first: AutoSize then keeps the width, its height the lines') */
    ax_set_bounds(app.intro, 14, 12, 572, 44);
    label(f, "DiskLabel", 14, 62, 572);
    app.list = ax_create(AX_LISTBOX, f, "Disks");
    ax_set_bounds(app.list, 14, 84, 572, 100);
    ax_on_click(app.list, update, NULL);
    app.on_it = ax_create(AX_LABEL, f, "OnIt");
    ax_set_word_wrap(app.on_it, 1);
    ax_set_bounds(app.on_it, 14, 190, 572, 40);
    AxControl *l = label(f, "NameLabel", 14, 241, 150);
    app.name = ax_create(AX_EDIT, f, "Name");
    ax_set_bounds(app.name, 170, 238, 200, 24);
    ax_set_max_length(app.name, 16);
    ax_set_focus_control(l, app.name);
    l = label(f, "PwLabel", 14, 271, 150);
    app.pw = ax_create(AX_EDIT, f, "Password");
    ax_set_bounds(app.pw, 170, 268, 200, 24);
    ax_set_password_char(app.pw, '*');
    ax_set_focus_control(l, app.pw);
    l = label(f, "Pw2Label", 14, 301, 150);
    app.pw2 = ax_create(AX_EDIT, f, "Again");
    ax_set_bounds(app.pw2, 170, 298, 200, 24);
    ax_set_password_char(app.pw2, '*');
    ax_set_focus_control(l, app.pw2);
    for (AxControl *c, **cs = (AxControl *[]){ app.name, app.pw, app.pw2, NULL }; (c = *cs); cs++)
        ax_on_change(c, update, NULL);
    app.erase = ax_create(AX_CHECKBOX, f, "Erase");
    ax_set_bounds(app.erase, 14, 330, 572, 22);
    ax_on_click(app.erase, update, NULL);
    app.bar = ax_create(AX_PROGRESSBAR, f, "Bar");
    ax_set_bounds(app.bar, 14, 358, 572, 16);
    ax_set_min(app.bar, 0);
    ax_set_max(app.bar, 100);
    app.status = label(f, "Status", 14, 378, 572);
    app.restart = ax_create(AX_BUTTON, f, "Restart");
    ax_set_bounds(app.restart, 276, 400 - 4, 150, 30);
    ax_set_visible(app.restart, 0);
    ax_on_click(app.restart, on_restart, NULL);
    app.quit = ax_create(AX_BUTTON, f, "Quit");
    ax_set_bounds(app.quit, 436, 396, 70, 30);
    ax_on_click(app.quit, on_quit, NULL);
    app.install = ax_create(AX_BUTTON, f, "Install");
    ax_set_bounds(app.install, 516, 396, 70, 30);
    ax_set_default(app.install, 1);
    ax_on_click(app.install, on_install, NULL);
    ax_on_close_query(f, on_close_query, NULL);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = ax_create(AX_MENUITEM, menu, "FileMenu");
    app.m_install = ax_create(AX_MENUITEM, app.m_file, "InstallItem");
    ax_on_click(app.m_install, on_install, NULL);
    app.m_quit = ax_create(AX_MENUITEM, app.m_file, "QuitItem");
    ax_set_short_cut(app.m_quit, "Ctrl+Q");
    ax_on_click(app.m_quit, on_quit, NULL);
    ax_set_menu(f, menu);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, on_tick, NULL);
    ax_set_enabled(app.timer, 1);

    if (!app.live)                      /* an installed GemX: nothing to choose */
        for (AxControl *c, **cs = (AxControl *[]){ app.list, app.name, app.pw, app.pw2, app.erase, app.install,
                                                   app.m_install, NULL }; (c = *cs); cs++)
            ax_set_enabled(c, 0);
    relabel(NULL, NULL);
    ax_on_language_change(f, relabel, NULL);
}

int main(int argc, char **argv)
{
    app.trace = getenv("AXTRACE") != NULL;
    signal(SIGPIPE, SIG_IGN);
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "INSTALL: no AES\n");
        return 1;
    }
    words();
    int r = read_disks();
    app.live = r == 0;
    trace(app.live ? "the live system: %d disks, GemX needs %llu bytes" : "not the live system (%d)",
          app.live ? app.ndisks : r, app.need);
    for (int k = 0; k < app.ndisks; k++)
        trace("disk %s %llu bytes%s: %s", app.disks[k].name, app.disks[k].bytes, app.disks[k].used ? " (in use)" : "",
              app.disks[k].parts);
    make_form();
    ax_run();
    trace("ended");
    ax_done();
    return 0;
}
