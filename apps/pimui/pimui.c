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
    { "TXT_PIM_FIND_DOTS", "Find everywhere..." },
    { "TXT_PIM_FIND_TITLE", "Find everywhere" },
    { "TXT_PIM_FIND_LABEL", "Find:" },
    { "TXT_PIM_FIND_HINT", "Contacts, events, reminders and notes: the start of each word is enough" },
    { "TXT_PIM_FOUND", "%d found" },
    { "TXT_PIM_OPEN", "Open" },
    { "TXT_PIM_CLOSE", "Close" },
    { "TXT_PIM_EVENT", "Event" },
    { "TXT_PIM_CONTACT", "Contact" },
    { "TXT_PIM_REMINDER", "Reminder" },
    { "TXT_PIM_NOTE", "Note" },
    { "TXT_PIM_NOT_STARTED", "%s could not be started." },
    { "TXT_PIM_LINKS_DOTS", "Links..." },
    { "TXT_PIM_LINKS_TITLE", "Links" },
    { "TXT_PIM_LINKS_OF", "Linked with %s:" },
    { "TXT_PIM_LINK_DOTS", "Link..." },
    { "TXT_PIM_LINK", "Link" },
    { "TXT_PIM_LINK_TITLE", "Link with" },
    { "TXT_PIM_UNLINK", "Unlink" },
    { "TXT_PIM_NO_LINKS", "Nothing linked yet: Link... finds what to link." },
    { "TXT_PIM_REPAIR_TITLE", "Repaired" },
    { "TXT_PIM_REPAIRED", "pim.db, where your contacts, events and reminders are kept, was damaged. It is kept aside as %s, and the backup of %s is in its place. A sync brings back what the server has." },
    { "TXT_PIM_REPAIRED_NEW", "pim.db, where your contacts, events and reminders are kept, was damaged. It is kept aside as %s; there was no backup, so a new one was made. A sync brings back what the server has." },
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

void pimui_words(void)
{
    i_load_words();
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

/* pim.db found damaged by this program (X25d): told once, what was set aside and what is in its place */
static void i_repaired(PimUI *ui)
{
    static int told;
    const char *aside, *from;
    char msg[PATH_MAX * 2 + 400], date[16] = "";
    if (told || !pim_repaired(&aside, &from))
        return;
    told = 1;
    i_load_words();
    const char *ok[] = { T("TXT_PIM_OK") }, *b = strrchr(from, '/');     /* ("pim-2026-12-10.db": its date) */
    if (b && sscanf(b, "/pim-%10[0-9-].db", date) != 1)
        date[0] = 0;
    b = strrchr(aside, '/');
    snprintf(msg, sizeof(msg), T(from[0] ? "TXT_PIM_REPAIRED" : "TXT_PIM_REPAIRED_NEW"), b ? b + 1 : aside,
             date[0] ? date : from);
    i_trace(ui, "repaired: %s, %s", aside, from[0] ? from : "a new one");
    pimui_ask(T("TXT_PIM_REPAIR_TITLE"), msg, 1, ok);
}

int pimui_update(PimUI *ui, double ctime)
{
    i_repaired(ui);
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

/* ---- one search over everything: the Find window (X25b) ---- */

#define FIND_MAX 200

short shel_write(short doex, short isgr, short iscr, const void *cmd, const char *tail);   /* (libaes's: <aes.h> kept apart) */

static struct {
    AxControl *form, *text, *list, *count;
    PimHit *hits;
    int n, due;
    const char *tag;
} fnd;

static void f_trace(const char *fmt, ...)
{
    va_list ap;
    if (!fnd.tag)
        return;
    va_start(ap, fmt);
    printf("%s: ", fnd.tag);
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

const char *pimui_kind_word(const char *kind)
{
    return T(!strcmp(kind, PIM_CALENDAR) ? "TXT_PIM_EVENT" : !strcmp(kind, PIM_CONTACTS) ? "TXT_PIM_CONTACT" :
             !strcmp(kind, PIM_REMINDERS) ? "TXT_PIM_REMINDER" : "TXT_PIM_NOTE");
}

/* a hit as its row: "Event: Dentist - Room 4, 2026-11-19 10:30" */
static void f_row(const PimHit *h, char *out, size_t n)
{
    char when[40] = "";
    if (h->at) {
        struct tm tm;
        localtime_r(&h->at, &tm);
        strftime(when, sizeof(when), h->allday ? "%Y-%m-%d" : "%Y-%m-%d %H:%M", &tm);
    }
    snprintf(out, n, "%s: %s%s%s%s%s", pimui_kind_word(h->kind), h->title[0] ? h->title : "...",
             h->detail[0] || when[0] ? " - " : "", h->detail, h->detail[0] && when[0] ? ", " : "", when);
}

static void f_fill(void)
{
    char row[700], text[120];
    const char *q = ax_text(fnd.text);
    free(fnd.hits);
    fnd.hits = NULL;
    fnd.n = pim_search(q, FIND_MAX, &fnd.hits);
    if (fnd.n < 0)
        fnd.n = 0;
    ax_begin_update(fnd.form);
    ax_items_clear(fnd.list);
    for (int k = 0; k < fnd.n; k++) {
        f_row(&fnd.hits[k], row, sizeof(row));
        ax_items_add(fnd.list, row);
    }
    if (fnd.n)
        ax_set_item_index(fnd.list, 0);
    text[0] = 0;
    if (q[0])
        snprintf(text, sizeof(text), T("TXT_PIM_FOUND"), fnd.n);
    pimui_label_text(fnd.count, text);
    ax_end_update(fnd.form);
    f_trace("find \"%s\": %d found", q, fnd.n);
    for (int k = 0; k < fnd.n && k < 20; k++)
        f_trace("hit %d %s %s|%s|%s", k + 1, fnd.hits[k].kind, fnd.hits[k].title, fnd.hits[k].detail, fnd.hits[k].uid);
}

static void f_change(AxControl *s, void *d)
{
    fnd.due = 1;                            /* (searched at the next round, not in the field's event) */
}

static void f_tick(AxControl *s, void *d)
{
    if (fnd.due) {
        fnd.due = 0;
        f_fill();
    }
}

static void f_choose(AxControl *s, void *d)
{
    if (ax_item_index(fnd.list) >= 0)
        ax_set_modal_result(fnd.form, MR0);
}

/* Down and Up in the field: the hit chosen moves (the field keeps the focus) */
static void f_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int k = ax_item_index(fnd.list), scan = *key >> 8;
    if ((scan == 0x50 || scan == 0x48) && fnd.n) {
        k = scan == 0x50 ? (k + 1 < fnd.n ? k + 1 : k) : (k > 0 ? k - 1 : 0);
        ax_set_item_index(fnd.list, k);
        *key = 0;
    }
}

/* the Find window; LINKING: to choose what to link (its title and first button say so) */
static int find_modal(const char *tag, char *text, size_t n, PimHit *out, int linking)
{
    const char *names[] = { T(linking ? "TXT_PIM_LINK" : "TXT_PIM_OPEN"), T("TXT_PIM_CLOSE") };
    AxControl *f, *l, *timer;
    int r, k;

    i_load_words();
    memset(&fnd, 0, sizeof(fnd));
    fnd.tag = tag;
    f = fnd.form = ax_create(AX_FORM, NULL, "FindForm");
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T(linking ? "TXT_PIM_LINK_TITLE" : "TXT_PIM_FIND_TITLE"));
    l = ax_create(AX_LABEL, f, "FindLabel");
    ax_set_bounds(l, 14, 17, 60, 20);
    ax_set_caption(l, T("TXT_PIM_FIND_LABEL"));
    fnd.text = ax_create(AX_EDIT, f, "FindText");
    ax_set_bounds(fnd.text, 80, 14, 426, 24);
    ax_set_focus_control(l, fnd.text);
    ax_set_hint(fnd.text, T("TXT_PIM_FIND_HINT"));
    ax_set_text(fnd.text, text);
    ax_on_change(fnd.text, f_change, NULL);
    ax_on_key_down(fnd.text, f_key, NULL);
    fnd.list = ax_create(AX_LISTBOX, f, "Hits");
    ax_set_bounds(fnd.list, 14, 46, 492, 260);
    ax_on_dbl_click(fnd.list, f_choose, NULL);
    fnd.count = ax_create(AX_LABEL, f, "FindCount");
    ax_set_bounds(fnd.count, 14, 312, 300, 18);
    i_buttons(f, 2, names, 506, 338);
    ax_set_client_size(f, 520, 338 + 28 + 14);
    timer = ax_create(AX_TIMER, f, "FindTick");
    ax_set_interval(timer, 50);
    ax_on_timer(timer, f_tick, NULL);
    ax_set_enabled(timer, 1);
    f_fill();
    ax_set_focus(fnd.text);
    f_trace("find window");
    r = pimui_modal(f);
    k = ax_item_index(fnd.list);
    snprintf(text, n, "%s", ax_text(fnd.text));
    r = r == MR0 && k >= 0 && k < fnd.n;
    if (r && out)
        *out = fnd.hits[k];
    ax_free(f);
    free(fnd.hits);
    fnd.hits = NULL;
    if (r)
        f_trace("chosen %s %s", out ? out->kind : "", out ? out->uid : "");
    else
        f_trace("find closed");
    fnd.tag = NULL;
    return r;
}

int pimui_find(const char *tag, char *text, size_t n, PimHit *out)
{
    return find_modal(tag, text, n, out, 0);
}

/* ---- the links: the Links window (X25c) ---- */

static struct {
    AxControl *form, *list, *none, *unlink;
    PimHit *hits;
    int n;
    const char *tag, *kind, *uid;
} lnk;

static void l_trace(const char *fmt, ...)
{
    va_list ap;
    if (!lnk.tag)
        return;
    va_start(ap, fmt);
    printf("%s: ", lnk.tag);
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void l_fill(int keep)
{
    char row[700];
    free(lnk.hits);
    lnk.hits = NULL;
    lnk.n = pim_links(lnk.kind, lnk.uid, &lnk.hits);
    if (lnk.n < 0)
        lnk.n = 0;
    ax_begin_update(lnk.form);
    ax_items_clear(lnk.list);
    for (int k = 0; k < lnk.n; k++) {
        f_row(&lnk.hits[k], row, sizeof(row));
        ax_items_add(lnk.list, row);
    }
    if (lnk.n)
        ax_set_item_index(lnk.list, keep >= 0 && keep < lnk.n ? keep : keep >= lnk.n ? lnk.n - 1 : 0);
    pimui_label_text(lnk.none, lnk.n ? "" : T("TXT_PIM_NO_LINKS"));
    ax_set_enabled(lnk.unlink, lnk.n > 0);
    ax_end_update(lnk.form);
    l_trace("links of %s %s: %d", lnk.kind, lnk.uid, lnk.n);
    for (int k = 0; k < lnk.n && k < 20; k++)
        l_trace("link %d %s %s|%s|%s", k + 1, lnk.hits[k].kind, lnk.hits[k].title, lnk.hits[k].detail, lnk.hits[k].uid);
}

static void l_link(AxControl *s, void *d)
{
    char q[200] = "";
    PimHit h;
    if (!find_modal(lnk.tag, q, sizeof(q), &h, 1))
        return;
    if (pim_link(lnk.kind, lnk.uid, h.kind, h.uid) == 0)
        l_trace("linked %s %s", h.kind, h.uid);
    else
        l_trace("not linked %s %s", h.kind, h.uid);     /* (the item itself) */
    l_fill(lnk.n);                          /* (the new one chosen: the last) */
    ax_set_focus(lnk.list);
}

static void l_unlink(AxControl *s, void *d)
{
    int k = ax_item_index(lnk.list);
    if (k < 0 || k >= lnk.n)
        return;
    if (pim_unlink(lnk.kind, lnk.uid, lnk.hits[k].kind, lnk.hits[k].uid) == 0)
        l_trace("unlinked %s %s", lnk.hits[k].kind, lnk.hits[k].uid);
    l_fill(k);
    ax_set_focus(lnk.list);
}

static void l_choose(AxControl *s, void *d)
{
    if (ax_item_index(lnk.list) >= 0)
        ax_set_modal_result(lnk.form, MR0);
}

/* in the list: Insert links, Delete unlinks (the buttons' keys) */
static void l_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int scan = *key >> 8;
    if (scan == 0x52) {
        *key = 0;
        l_link(s, d);
    } else if (scan == 0x53) {
        *key = 0;
        l_unlink(s, d);
    }
}

static AxControl *l_button(AxControl *f, const char *name, const char *text, int x, int y, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, f, name);
    int w = ax_canvas_text_width(text) + 28;
    ax_set_bounds(b, x, y, w < 90 ? 90 : w, 28);
    ax_set_caption(b, text);
    ax_on_click(b, fn, NULL);
    return b;
}

int pimui_links(const char *tag, const char *kind, const char *uid, const char *title, PimHit *out)
{
    const char *names[] = { T("TXT_PIM_OPEN"), T("TXT_PIM_CLOSE") };
    char text[400];
    AxControl *f, *l, *b;
    int r, k;

    i_load_words();
    memset(&lnk, 0, sizeof(lnk));
    lnk.tag = tag;
    lnk.kind = kind;
    lnk.uid = uid;
    f = lnk.form = ax_create(AX_FORM, NULL, "LinksForm");
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T("TXT_PIM_LINKS_TITLE"));
    l = ax_create(AX_LABEL, f, "LinksLabel");
    ax_set_bounds(l, 14, 14, 492, 18);
    snprintf(text, sizeof(text), T("TXT_PIM_LINKS_OF"), title && title[0] ? title : "...");
    ax_set_caption(l, text);
    lnk.list = ax_create(AX_LISTBOX, f, "Links");
    ax_set_bounds(lnk.list, 14, 38, 492, 240);
    ax_on_dbl_click(lnk.list, l_choose, NULL);
    ax_on_key_down(lnk.list, l_key, NULL);
    lnk.none = ax_create(AX_LABEL, f, "LinksNone");
    ax_set_bounds(lnk.none, 14, 284, 492, 18);
    b = l_button(f, "LinkButton", T("TXT_PIM_LINK_DOTS"), 14, 310, l_link);
    lnk.unlink = l_button(f, "UnlinkButton", T("TXT_PIM_UNLINK"), 14 + ax_width(b) + 8, 310, l_unlink);
    i_buttons(f, 2, names, 506, 310);
    ax_set_client_size(f, 520, 310 + 28 + 14);
    l_fill(0);
    ax_set_focus(lnk.list);
    l_trace("links window");
    r = pimui_modal(f);
    k = ax_item_index(lnk.list);
    r = r == MR0 && k >= 0 && k < lnk.n;
    if (r && out)
        *out = lnk.hits[k];
    ax_free(f);
    free(lnk.hits);
    lnk.hits = NULL;
    if (r)
        l_trace("chosen %s %s", out ? out->kind : "", out ? out->uid : "");
    else
        l_trace("links closed");
    lnk.tag = NULL;
    return r;
}

/* a hit: KIND's own shown by SHOW, another opened in its program */
void pimui_go(const PimHit *h, const char *kind, void (*show)(const char *uid))
{
    if (!strcmp(h->kind, kind))
        show(h->uid);
    else
        pimui_open_hit(h);
}

/* the bundle of KIND's program: beside this program's own (a gate's copies in /tmp/axapps), else /Applications */
static void f_program(const char *kind, char *out, size_t n)
{
    const char *name = !strcmp(kind, PIM_CALENDAR) ? "Calendar" : !strcmp(kind, PIM_CONTACTS) ? "Contacts" :
                       !strcmp(kind, PIM_REMINDERS) ? "Reminders" : "Notes";
    char exe[PATH_MAX];
    ssize_t k = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (k > 0) {
        exe[k] = 0;
        char *sl = strrchr(exe, '/');
        if (sl) {
            *sl = 0;                        /* (the bundle) */
            if ((sl = strrchr(exe, '/'))) {
                *sl = 0;                    /* (the folder of bundles) */
                snprintf(out, n, "%s/%s.gbx/%s.prg", exe, name, name);
                if (access(out, X_OK) == 0)
                    return;
            }
        }
    }
    snprintf(out, n, "/Applications/%s.gbx/%s.prg", name, name);
}

int pimui_open_hit(const PimHit *h)
{
    char prog[PATH_MAX], line[400], tail[420];
    size_t l;
    f_program(h->kind, prog, sizeof(prog));
    snprintf(line, sizeof(line), strchr(h->uid, ' ') ? " --show \"%s\"" : " --show %s", h->uid);  /* (a blank first, as the Desktop's) */
    l = strlen(line);                       /* (an MS-DOS tail: its length first, CR; else MagiC's long one) */
    if (l <= 124) {
        tail[0] = (char)l;
        memcpy(tail + 1, line, l);
        tail[1 + l] = '\r';
        tail[2 + l] = 0;
    } else {
        tail[0] = (char)0xFF;
        snprintf(tail + 1, sizeof(tail) - 1, "%s", line);
    }
    if (!shel_write(1, 1, 1, prog, tail)) {
        char msg[PATH_MAX + 100];
        const char *ok[] = { T("TXT_PIM_OK") };
        snprintf(msg, sizeof(msg), T("TXT_PIM_NOT_STARTED"), prog);
        pimui_ask(T("TXT_PIM_FIND_TITLE"), msg, 1, ok);
        return -1;
    }
    return 0;
}

/* "--show UID" among a program's arguments: the UID (the arguments' own), NULL none */
const char *pimui_show_arg(int argc, char **argv)
{
    for (int k = 1; k + 1 < argc; k++)
        if (!strcmp(argv[k], "--show"))
            return argv[k + 1];
    return NULL;
}
