/* pimui.c - the account dialog and the sync of Calendar, Contacts and Reminders (X11d4; on AESXCL since X22);
 * pimui.h says what it does
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "pimui.h"
#include <limits.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "pim.h"

#define MR0 100                         /* the buttons' ModalResults: MR0 + their index */
#define EVERY (15 * 60)                 /* seconds between two syncs of their own */

struct _pimui_t {
    char kind[16], tag[16];
    int trace;
    pthread_t thread;
    volatile int running, done;         /* the thread's: started, ended (its result in res) */
    int asked;                          /* the person asked for this one: a message when it fails */
    PimSyncResult res;
    double last;                        /* when the last one started (ctime), -1 never */
    char status[300];
};

/* the English of pimui's words (res/res_pimui/strings.msg's): the bundle's lang/pimui pack, when it has one,
 * gives them in the person's language */
static const char *const i_words[][2] = {
    { "TXT_PIM_SYNC_NOW", "Sync now" },
    { "TXT_PIM_ACCOUNT_DOTS", "Account..." },
    { "TXT_PIM_ACCOUNT", "Account" },
    { "TXT_PIM_SERVER", "Server:" },
    { "TXT_PIM_USER", "User name:" },
    { "TXT_PIM_PASSWORD", "Password:" },
    { "TXT_PIM_HINT", "The server's address (https://caldav.example.com, or the calendar's own); with iCloud, Google "
                      "and the like an app-specific password." },
    { "TXT_PIM_SAVE", "Save" },
    { "TXT_PIM_REMOVE", "Remove" },
    { "TXT_PIM_CANCEL", "Cancel" },
    { "TXT_PIM_OK", "OK" },
    { "TXT_PIM_NO_ACCOUNT", "There is no account to sync with: File > Account... first." },
    { "TXT_PIM_FAILED", "The sync did not go through: %s" },
    { "TXT_PIM_SYNCING", "Syncing..." },
    { "TXT_PIM_SYNCED", "Synced %s: %d got, %d sent" },
    { "TXT_PIM_SYNCED_CONFLICT", "Synced %s: %d got, %d sent, %d changed on both sides (yours kept as .conflict)" },
    { "TXT_PIM_NOT_SYNCED", "Not synced: %s" },
};

static int i_words_in, i_modals;

static const char *T(const char *id)
{
    return ax_tr(id);
}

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

/* pimui's words: its English, then its pack beside the program's (lang/pimui) when the bundle has one */
static void i_load_words(void)
{
    char exe[PATH_MAX], dir[PATH_MAX + 16];
    ssize_t n;
    if (i_words_in)
        return;
    i_words_in = 1;
    for (size_t k = 0; k < sizeof(i_words) / sizeof(i_words[0]); k++)
        ax_lang_add(i_words[k][0], i_words[k][1]);
    n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0)
        return;
    exe[n] = 0;
    char *sl = strrchr(exe, '/');
    if (sl)
        *sl = 0;
    snprintf(dir, sizeof(dir), "%s/lang/pimui", exe);
    if (access(dir, F_OK) == 0)
        ax_lang_load(dir);
}

double pimui_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

PimUI *pimui_create(const char *kind, int trace, const char *tag)
{
    PimUI *ui = calloc(1, sizeof(PimUI));
    i_load_words();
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

int pimui_modal(AxControl *form)
{
    int r;
    i_modals++;
    r = ax_show_modal(form);
    i_modals--;
    return r;
}

int pimui_busy(void)
{
    return i_modals > 0;
}

void pimui_label_text(AxControl *label, const char *text)
{
    size_t n = strlen(text), k = 0;
    char *s = malloc(2 * n + 1);
    if (!s)
        return;
    for (const char *p = text; *p; p++) {
        if (*p == '&')
            s[k++] = '&';
        s[k++] = *p;
    }
    s[k] = 0;
    ax_set_caption(label, s);
    free(s);
}

int pimui_text_label(AxControl *parent, const char *name, int x, int y, int width, const char *text)
{
    AxControl *l = ax_create(AX_LABEL, parent, name);
    int h;
    ax_set_word_wrap(l, 1);                 /* (first: AutoSize then keeps its width, its height its lines') */
    ax_set_auto_size(l, 1);
    ax_set_bounds(l, x, y, width, 20);
    pimui_label_text(l, text);
    h = ax_height(l);
    if (h < 20) {
        h = 20;
        ax_set_height(l, h);
    }
    return h;
}

/* buttons NAMES in a row ending at RIGHT, at Y: their ModalResults MR0 + i; the first the default, the last
 * Escape's */
static void i_buttons(AxControl *f, int n, const char *const *names, int right, int y)
{
    int w[8], x = right + 8;
    if (n > 8)
        n = 8;
    for (int i = 0; i < n; i++) {           /* (their widths first: made left to right, the Tab's order) */
        w[i] = ax_canvas_text_width(names[i]) + 28;
        if (w[i] < 90)
            w[i] = 90;
        x -= w[i] + 8;
    }
    for (int i = 0; i < n; i++) {
        char name[16];
        AxControl *b;
        snprintf(name, sizeof(name), "Button%d", i + 1);
        b = ax_create(AX_BUTTON, f, name);
        ax_set_bounds(b, x, y, w[i], 28);
        ax_set_caption(b, names[i]);
        ax_set_modal_result(b, MR0 + i);
        if (i == 0)
            ax_set_default(b, 1);
        if (i == n - 1)
            ax_set_cancel(b, 1);
        x += w[i] + 8;
    }
}

int pimui_ask(const char *title, const char *text, int n, const char *const *names)
{
    AxControl *f = ax_create(AX_FORM, NULL, "AskForm");
    int h, r;
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, title);
    h = pimui_text_label(f, "Text", 14, 14, 330, text);
    i_buttons(f, n, names, 344, 14 + h + 16);
    ax_set_client_size(f, 358, 14 + h + 16 + 28 + 14);
    r = pimui_modal(f);
    ax_free(f);
    return r >= MR0 && r < MR0 + n ? r - MR0 : -1;
}

static void i_message(const char *text)
{
    const char *ok[] = { T("TXT_PIM_OK") };
    pimui_ask(T("TXT_PIM_ACCOUNT"), text, 1, ok);
}

static AxControl *i_field(AxControl *f, const char *name, const char *label, int y, const char *text)
{
    char lname[32];
    snprintf(lname, sizeof(lname), "%sLabel", name);
    AxControl *l = ax_create(AX_LABEL, f, lname), *e = ax_create(AX_EDIT, f, name);
    ax_set_bounds(l, 14, y + 3, 110, 20);
    ax_set_caption(l, label);
    ax_set_bounds(e, 130, y, 304, 24);
    ax_set_text(e, text);
    ax_set_focus_control(l, e);
    return e;
}

void pimui_account(PimUI *ui)
{
    const char *names[] = { T("TXT_PIM_SAVE"), T("TXT_PIM_REMOVE"), T("TXT_PIM_CANCEL") };
    AxControl *f = ax_create(AX_FORM, NULL, "AccountForm"), *url, *user, *pass;
    PimAccount a;
    int h, r;
    if (pim_account_load(ui->kind, &a) != 0)
        memset(&a, 0, sizeof(a));
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T("TXT_PIM_ACCOUNT"));
    url = i_field(f, "Server", T("TXT_PIM_SERVER"), 14, a.url);
    user = i_field(f, "User", T("TXT_PIM_USER"), 46, a.user);
    pass = i_field(f, "Password", T("TXT_PIM_PASSWORD"), 78, a.password);
    ax_set_password_char(pass, '*');
    h = pimui_text_label(f, "Hint", 14, 116, 420, T("TXT_PIM_HINT"));
    i_buttons(f, 3, names, 434, 116 + h + 16);
    ax_set_client_size(f, 448, 116 + h + 16 + 28 + 14);
    r = pimui_modal(f) - MR0;               /* (the server's field the focus: the first) */
    if (r == 0 && ax_text(url)[0]) {
        snprintf(a.url, sizeof(a.url), "%s", ax_text(url));
        snprintf(a.user, sizeof(a.user), "%s", ax_text(user));
        snprintf(a.password, sizeof(a.password), "%s", ax_text(pass));
        if (pim_account_save(ui->kind, &a) == 0)
            i_trace(ui, "account %s as %s", a.url, a.user);
        ui->last = -1;                  /* (synced at the next round) */
    } else if (r == 1) {
        pim_account_delete(ui->kind);
        ui->status[0] = 0;
        i_trace(ui, "account removed");
    }
    memset(&a, 0, sizeof(a));
    ax_free(f);
}

/* ---- the sync ---- */

static void *i_run(void *data)
{
    PimUI *ui = data;
    pim_sync(ui->kind, &ui->res);
    __atomic_store_n(&ui->done, 1, __ATOMIC_RELEASE);
    return NULL;
}

static void i_start(PimUI *ui, double ctime, int asked)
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
    snprintf(ui->status, sizeof(ui->status), "%s", T("TXT_PIM_SYNCING"));
    i_trace(ui, "sync started");
}

void pimui_sync(PimUI *ui)
{
    PimAccount a;
    if (pim_account_load(ui->kind, &a) != 0) {
        i_message(T("TXT_PIM_NO_ACCOUNT"));
        return;
    }
    memset(&a, 0, sizeof(a));
    i_start(ui, ui->last < 0 ? 0 : ui->last, 1);
    ui->last = -2;                      /* (pimui_update puts the round's time) */
}

int pimui_update(PimUI *ui, double ctime)
{
    if (ui->running) {
        if (!__atomic_load_n(&ui->done, __ATOMIC_ACQUIRE))
            return 0;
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
            snprintf(ui->status, sizeof(ui->status), T("TXT_PIM_NOT_SYNCED"), ui->res.error);
            i_trace(ui, "sync failed: %s", ui->res.error);
            if (ui->asked) {
                char text[400];
                snprintf(text, sizeof(text), T("TXT_PIM_FAILED"), ui->res.error);
                i_message(text);
            }
        } else {
            if (ui->res.conflicts)
                snprintf(ui->status, sizeof(ui->status), T("TXT_PIM_SYNCED_CONFLICT"), when,
                         ui->res.got + ui->res.deleted_here, ui->res.sent + ui->res.deleted_there, ui->res.conflicts);
            else
                snprintf(ui->status, sizeof(ui->status), T("TXT_PIM_SYNCED"), when,
                         ui->res.got + ui->res.deleted_here, ui->res.sent + ui->res.deleted_there);
            i_trace(ui, "synced: got %d, sent %d, deleted here %d, there %d, conflicts %d", ui->res.got, ui->res.sent,
                    ui->res.deleted_here, ui->res.deleted_there, ui->res.conflicts);
        }
        return 1;
    }
    if (ui->last == -2)
        ui->last = ctime;
    if (ui->last < 0 || ctime - ui->last >= EVERY) {
        PimAccount a;
        if (pim_account_load(ui->kind, &a) == 0)
            i_start(ui, ctime, 0);
        else
            ui->last = ctime;           /* (no account: looked for again a quarter of an hour on) */
        memset(&a, 0, sizeof(a));
    }
    return 0;
}
