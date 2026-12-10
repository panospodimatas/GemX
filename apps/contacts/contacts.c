/*
 * contacts.c - CONTACTS.PRG, GemX's address book (X11d3; D23; on AESXCL since X22): libpim's vCards in an AESXCL
 * form
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     CONTACTS [file.vcf ...] [--show UID]
 *
 * One window: on the left a search field and the people, by family name (a name, a company or an address
 * searched for narrows the list); on the right the one selected, its fields to change and Save (Revert puts
 * them back): first and last name, company, job title, two email addresses and two telephone numbers (the
 * card's others kept as they are), an address (a line each: street, city, region, postal code, country), a
 * birthday, notes.  The cards are libpim's (lib/pim: a vCard 4.0 each in ~/.local/share/gemx/pim/pim.db, what
 * the form does not show kept); .vcf files named on the command line (the Desktop's documents) and File > Import
 * are imported (vCard 2.1, 3.0 and 4.0), File > Export writes everyone as one .vcf.  The cards are read again when
 * pim.db changes (a sync, another program).  Edit > Find everywhere (X25b; Return in the search field, its words in
 * it) is libpim's one search, pimui's window: a contact chosen there is shown here, anything else opened in its
 * own program; --show UID (the others' and the Desktop's Find's way) shows that contact.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New contact ^N, Import..., Export..., Sync now ^R, Account..., Quit ^Q
 *   Edit: Save ^S, Delete contact ^D, Find ^F, Find everywhere... Shift+^F, Links... ^L
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("CONTACTS: ...").
 */
#include <aesxcl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "pim.h"
#include "pimui.h"

#define TICK_MS 50
#define SHOWN_MAX 4096
#define NFIELDS 11

static struct {
    AxControl *form, *search, *list, *count, *status, *timer;
    AxControl *given, *family, *org, *title, *email[2], *tel[2], *adr, *bday, *note;
    AxControl *labels[NFIELDS], *search_label, *b_new, *b_delete, *b_save, *b_revert;
    AxControl *m_file, *m_new, *m_import, *m_export, *m_sync, *m_account, *m_quit, *m_edit, *m_save, *m_delete, *m_find;
    AxControl *m_everywhere, *m_links;
    const char *show_due;               /* --show's UID: shown at the first round */
    PimContacts people;
    size_t shown[SHOWN_MAX];            /* the list's rows: their contacts */
    int nshown;
    char current[160];                  /* the UID shown in the form, "" none */
    PimUI *sync;                        /* the account and its sync (apps/pimui) */
    char sync_shown[300];
    int trace, args_due, list_due, fresh;   /* (fresh: a new card in the form, not saved: kept there) */
    int busy, in_tick, argc;
    char **argv;
    long long version;              /* pim.db's when last read (pim_version): another's change seen */
    double checked;
} app;

/* the fields' labels' words, in the form's order (an empty one: the line above's second) */
static const char *const field_words[NFIELDS] = { "TXT_GIVEN", "TXT_FAMILY", "TXT_ORG", "TXT_TITLE", "TXT_EMAIL", "",
                                                  "TXT_PHONE", "", "TXT_ADDRESS", "TXT_BIRTHDAY", "TXT_NOTES" };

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
    printf("CONTACTS: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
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

/* ---- dialogs ------------------------------------------------------------------------------------------------- */

static int ask(const char *text, int n, const char *const *names)
{
    return pimui_ask(T("TXT_CONTACTS"), text, n, names);
}

static void message(const char *text)
{
    const char *ok[] = { T("TXT_OK") };
    ask(text, 1, ok);
}

/* ---- the people ---------------------------------------------------------------------------------------------- */

static PimContact *find(const char *uid)
{
    for (size_t k = 0; k < app.people.n; k++)
        if (!strcmp(app.people.v[k].uid, uid))
            return &app.people.v[k];
    return NULL;
}

static void name_of(const PimContact *c, char *out, size_t n)
{
    if (c->family[0] && c->given[0])
        snprintf(out, n, "%s, %s", c->family, c->given);
    else if (c->fn[0])
        snprintf(out, n, "%s", c->fn);
    else if (c->org[0])
        snprintf(out, n, "%s", c->org);
    else
        snprintf(out, n, "%s", T("TXT_NO_NAME"));
}

static int matches(const PimContact *c, const char *q)
{
    if (!q[0])
        return 1;
    if (strcasestr(c->fn, q) || strcasestr(c->given, q) || strcasestr(c->family, q) || strcasestr(c->org, q))
        return 1;
    for (int k = 0; k < c->nemail; k++)
        if (strcasestr(c->email[k].value, q))
            return 1;
    for (int k = 0; k < c->ntel; k++)
        if (strstr(c->tel[k].value, q))
            return 1;
    return 0;
}

static void show(const PimContact *c)
{
    static const PimContact none;
    if (!c)
        c = &none;
    snprintf(app.current, sizeof(app.current), "%s", c->uid);
    ax_set_text(app.given, c->given);
    ax_set_text(app.family, c->family);
    ax_set_text(app.org, c->org);
    ax_set_text(app.title, c->title);
    for (int k = 0; k < 2; k++) {
        ax_set_text(app.email[k], k < c->nemail ? c->email[k].value : "");
        ax_set_text(app.tel[k], k < c->ntel ? c->tel[k].value : "");
    }
    ax_set_text(app.adr, c->nadr ? c->adr[0].value : "");
    ax_set_text(app.bday, c->bday);
    ax_set_text(app.note, c->note ? c->note : "");
    if (c->uid[0])
        trace("showing %s", c->fn);
}

/* the list again (the search's), the one shown kept selected when it is still there */
static void fill_list(void)
{
    char name[400], text[400];
    const char *q = ax_text(app.search);
    int sel = -1;
    ax_begin_update(app.form);
    ax_items_clear(app.list);
    app.nshown = 0;
    for (size_t k = 0; k < app.people.n && app.nshown < SHOWN_MAX; k++) {
        const PimContact *c = &app.people.v[k];
        if (!matches(c, q))
            continue;
        name_of(c, name, sizeof(name));
        ax_items_add(app.list, name);
        if (app.current[0] && !strcmp(c->uid, app.current))
            sel = app.nshown;
        app.shown[app.nshown++] = k;
    }
    snprintf(text, sizeof(text), T("TXT_COUNT"), app.nshown);
    ax_set_caption(app.count, text);
    snprintf(app.sync_shown, sizeof(app.sync_shown), "%s", app.sync ? pimui_status(app.sync) : "");
    pimui_label_text(app.status, app.sync_shown);
    if (!app.fresh) {                   /* (a new card being written: the form left as it is) */
        if (sel < 0 && app.nshown)
            sel = 0;
        if (sel >= 0) {
            ax_set_item_index(app.list, sel);
            show(&app.people.v[app.shown[sel]]);
        } else {
            show(NULL);
        }
    }
    ax_end_update(app.form);
}

static void reload(void)
{
    pim_contacts_free(&app.people);
    pim_contacts_load(&app.people);
    pim_contacts_sort(&app.people);
    app.version = pim_version();
    fill_list();
}

/* the form's fields into C: 0 when the birthday is not a date */
static int from_form(PimContact *c)
{
    const char *b = ax_text(app.bday);
    int y, m, d;
    if (b[0] && !(sscanf(b, "%4d-%2d-%2d", &y, &m, &d) == 3 || sscanf(b, "--%2d-%2d", &m, &d) == 2)) {
        message(T("TXT_BAD_BIRTHDAY"));
        return 0;
    }
    snprintf(c->given, sizeof(c->given), "%s", ax_text(app.given));
    snprintf(c->family, sizeof(c->family), "%s", ax_text(app.family));
    snprintf(c->org, sizeof(c->org), "%s", ax_text(app.org));
    snprintf(c->title, sizeof(c->title), "%s", ax_text(app.title));
    c->fn[0] = 0;                       /* (made again from the names: libpim) */
    snprintf(c->bday, sizeof(c->bday), "%s", ax_text(app.bday));
    free(c->note);
    c->note = ax_text(app.note)[0] ? strdup(ax_text(app.note)) : NULL;
    /* the first two addresses and numbers the form's, the others kept; empty ones taken out */
    for (int k = 0; k < 2; k++) {
        if (k >= c->nemail && ax_text(app.email[k])[0]) {
            memset(&c->email[c->nemail], 0, sizeof(PimField));
            k = c->nemail++;
        }
        if (k < c->nemail)
            snprintf(c->email[k].value, sizeof(c->email[k].value), "%s", ax_text(app.email[k]));
    }
    for (int k = 0; k < 2; k++) {
        if (k >= c->ntel && ax_text(app.tel[k])[0]) {
            memset(&c->tel[c->ntel], 0, sizeof(PimField));
            if (c->ntel == 0)
                snprintf(c->tel[0].type, sizeof(c->tel[0].type), "cell");
            k = c->ntel++;
        }
        if (k < c->ntel)
            snprintf(c->tel[k].value, sizeof(c->tel[k].value), "%s", ax_text(app.tel[k]));
    }
    int n = 0;
    for (int k = 0; k < c->nemail; k++)
        if (c->email[k].value[0])
            c->email[n++] = c->email[k];
    c->nemail = n;
    n = 0;
    for (int k = 0; k < c->ntel; k++)
        if (c->tel[k].value[0])
            c->tel[n++] = c->tel[k];
    c->ntel = n;
    const char *a = ax_text(app.adr);
    if (a[0]) {
        if (!c->nadr) {
            memset(&c->adr[0], 0, sizeof(PimField));
            c->nadr = 1;
        }
        snprintf(c->adr[0].value, sizeof(c->adr[0].value), "%s", a);
    } else if (c->nadr) {
        memmove(&c->adr[0], &c->adr[1], (size_t)(c->nadr - 1) * sizeof(PimField));
        c->nadr--;
    }
    return 1;
}

/* ---- actions ------------------------------------------------------------------------------------------------- */

static void save(void)
{
    PimContact *c = app.current[0] ? find(app.current) : NULL;
    PimContact fresh;
    if (!c) {
        /* a new card: not while the form is empty (Ctrl+S with nothing typed makes no nameless card) */
        AxControl *const any[] = { app.given, app.family, app.org, app.title, app.email[0], app.email[1],
                                   app.tel[0], app.tel[1], app.adr, app.bday, app.note };
        int empty = 1;
        for (size_t k = 0; k < sizeof(any) / sizeof(any[0]); k++)
            if (ax_text(any[k])[0])
                empty = 0;
        if (empty)
            return;
        memset(&fresh, 0, sizeof(fresh));
        c = &fresh;
    }
    if (!from_form(c))
        return;
    if (pim_contact_save(c) != 0) {
        message(T("TXT_NOT_SAVED"));
        return;
    }
    snprintf(app.current, sizeof(app.current), "%s", c->uid);
    app.fresh = 0;
    trace("saved %s \"%s\"", c->uid, c->fn);
    if (c == &fresh)
        pim_contact_clear(&fresh);
    reload();
}

static void new_contact(void)
{
    app.current[0] = 0;
    app.fresh = 1;
    ax_set_item_index(app.list, -1);
    show(NULL);
    ax_set_focus(app.given);
    trace("new contact");
}

static void delete_contact(void)
{
    PimContact *c = app.current[0] ? find(app.current) : NULL;
    const char *yn[] = { T("TXT_DELETE"), T("TXT_CANCEL") };
    char q[400];
    if (!c)
        return;
    snprintf(q, sizeof(q), T("TXT_DELETE_ASK"), c->fn);
    if (ask(q, 2, yn) == 0 && pim_contact_delete(c->uid) == 0) {
        trace("deleted %s", c->uid);
        app.current[0] = 0;
    }
    reload();
}

static void import(const char *path)
{
    char text[600];
    int n = pim_vcf_import(path);
    trace("imported %d from %s", n, path);
    reload();
    if (n < 0)
        snprintf(text, sizeof(text), T("TXT_NOT_READ"), path);
    else
        snprintf(text, sizeof(text), T("TXT_IMPORTED"), n, path);
    message(text);
}

static void on_new(AxControl *s, void *d) { new_contact(); }
static void on_save(AxControl *s, void *d) { save(); }
static void on_delete(AxControl *s, void *d) { delete_contact(); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }
static void on_sync(AxControl *s, void *d) { pimui_sync(app.sync); }
static void on_account(AxControl *s, void *d) { pimui_account(app.sync); }
static void on_find(AxControl *s, void *d) { ax_set_focus(app.search); }

/* the contact UID shown, the search emptied so that it is in the list */
static void show_uid(const char *uid)
{
    if (!find(uid)) {
        trace("no contact %s", uid);
        return;
    }
    ax_set_text(app.search, "");
    app.list_due = 0;
    app.fresh = 0;
    snprintf(app.current, sizeof(app.current), "%s", uid);
    fill_list();
}

/* Find everywhere: libpim's one search (pimui's window); a contact here, the rest in their programs */
static void find_everywhere(const char *text)
{
    char q[256];
    PimHit h;
    snprintf(q, sizeof(q), "%s", text);
    if (!pimui_find(app.trace ? "CONTACTS" : NULL, q, sizeof(q), &h))
        return;
    if (!strcmp(h.kind, PIM_CONTACTS))
        show_uid(h.uid);
    else
        pimui_open_hit(&h);
}

static void on_everywhere(AxControl *s, void *d) { find_everywhere(ax_text(app.search)); }

/* Links (X25c): what this contact is linked with (pimui's window); one opened, here or in its program */
static void on_links(AxControl *s, void *d)
{
    PimContact *c = app.current[0] ? find(app.current) : NULL;
    char name[256], uid[sizeof(c->uid)];
    PimHit h;
    if (!c)
        return;                         /* (a card not saved yet: nothing to link) */
    name_of(c, name, sizeof(name));
    snprintf(uid, sizeof(uid), "%s", c->uid);     /* (the cards read again under the window: C not kept) */
    if (pimui_links(app.trace ? "CONTACTS" : NULL, PIM_CONTACTS, uid, name, &h))
        pimui_go(&h, PIM_CONTACTS, show_uid);
}

/* Return in the search field: its words searched everywhere */
static void on_search_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    if ((*key >> 8) == 0x1C || (*key >> 8) == 0x72) {
        *key = 0;
        app.list_due = 0;
        find_everywhere(ax_text(app.search));
    }
}

static void on_import(AxControl *s, void *d)
{
    AxControl *dl = ax_create(AX_OPENDIALOG, app.form, "ImportDialog");
    char path[PATH_MAX];
    ax_set_title(dl, T("TXT_IMPORT"));
    ax_set_filter(dl, "*.vcf, *.vcard|*.vcf;*.vcard");
    ax_set_initial_dir(dl, home());
    ax_set_options(dl, AX_OFFILEMUSTEXIST);
    app.busy++;
    int ok = ax_execute(dl);
    app.busy--;
    snprintf(path, sizeof(path), "%s", ok ? ax_file_name(dl) : "");
    ax_free(dl);
    if (path[0])
        import(path);
}

static void on_export(AxControl *s, void *d)
{
    AxControl *dl = ax_create(AX_SAVEDIALOG, app.form, "ExportDialog");
    char path[PATH_MAX], text[PATH_MAX + 100];
    ax_set_title(dl, T("TXT_EXPORT"));
    ax_set_filter(dl, "*.vcf|*.vcf");
    ax_set_initial_dir(dl, home());
    ax_set_file_name(dl, "contacts.vcf");
    ax_set_default_ext(dl, "vcf");
    ax_set_options(dl, AX_OFOVERWRITEPROMPT);
    app.busy++;
    int ok = ax_execute(dl);
    app.busy--;
    snprintf(path, sizeof(path), "%s", ok ? ax_file_name(dl) : "");
    ax_free(dl);
    if (!path[0])
        return;
    int n = pim_vcf_export(path);
    trace("exported %d to %s", n, path);
    if (n < 0)
        snprintf(text, sizeof(text), "%s", T("TXT_NOT_SAVED"));
    else
        snprintf(text, sizeof(text), T("TXT_EXPORTED"), n, path);
    message(text);
}

static void on_select(AxControl *s, void *d)
{
    int k = ax_item_index(app.list);
    if (k >= 0 && k < app.nshown) {
        app.fresh = 0;
        show(&app.people.v[app.shown[k]]);
    }
}

static void on_search(AxControl *s, void *d)
{
    app.list_due = 1;                   /* (the list made again at the next round, not in the field's event) */
}

static void on_revert(AxControl *s, void *d)
{
    show(app.current[0] ? find(app.current) : NULL);
}

/* ---- the round ----------------------------------------------------------------------------------------------- */

static void on_tick(AxControl *s, void *d)
{
    double now = pimui_now();
    if (app.in_tick || app.busy || pimui_busy())
        return;                         /* (a dialog is up: its work waits for it) */
    app.in_tick = 1;
    if (app.args_due) {                 /* the documents named: imported once the window runs (a modal message) */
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
    if (app.list_due) {
        app.list_due = 0;
        app.current[0] = 0;
        app.fresh = 0;                  /* (a search: the new card left unsaved) */
        fill_list();
        trace("search \"%s\": %u shown", ax_text(app.search), (unsigned)app.nshown);
    }
    if (pimui_update(app.sync, now))
        reload();                       /* (a sync ended: the items read again) */
    else if (strcmp(pimui_status(app.sync), app.sync_shown) != 0)
        fill_list();
    if (now - app.checked > 2) {        /* pim.db changed (a sync, another program): read again */
        app.checked = now;
        if (pim_version() != app.version) {
            trace("the contacts changed: read again");
            reload();
        }
    }
    app.in_tick = 0;
}

/* ---- the form ------------------------------------------------------------------------------------------------ */

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_CONTACTS"));
    ax_set_caption(app.search_label, T("TXT_SEARCH"));
    for (int k = 0; k < NFIELDS; k++)
        if (field_words[k][0])
            ax_set_caption(app.labels[k], T(field_words[k]));
    ax_set_hint(app.adr, T("TXT_ADDRESS_HINT"));
    ax_set_hint(app.bday, T("TXT_BIRTHDAY_HINT"));
    ax_set_caption(app.b_new, T("TXT_NEW"));
    ax_set_caption(app.b_delete, T("TXT_DELETE"));
    ax_set_caption(app.b_save, T("TXT_SAVE"));
    ax_set_caption(app.b_revert, T("TXT_REVERT"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_new, T("TXT_NEW_CONTACT"));
    ax_set_caption(app.m_import, T("TXT_IMPORT_DOTS"));
    ax_set_caption(app.m_export, T("TXT_EXPORT_DOTS"));
    ax_set_caption(app.m_sync, T("TXT_PIM_SYNC_NOW"));
    ax_set_caption(app.m_account, T("TXT_PIM_ACCOUNT_DOTS"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_edit, T("TXT_EDIT"));
    ax_set_caption(app.m_save, T("TXT_SAVE"));
    ax_set_caption(app.m_delete, T("TXT_DELETE_CONTACT"));
    ax_set_caption(app.m_find, T("TXT_FIND"));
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

/* the field K: its label and its edit (a memo when H is more than a line) */
static AxControl *field(int k, const char *name, int y, int h)
{
    char lname[32];
    snprintf(lname, sizeof(lname), "%sLabel", name);
    AxControl *l = app.labels[k] = ax_create(AX_LABEL, app.form, lname);
    AxControl *e = ax_create(h > 24 ? AX_MEMO : AX_EDIT, app.form, name);
    ax_set_bounds(l, 244, y + 3, 110, 20);
    ax_set_bounds(e, 360, y, 340, h);
    ax_set_anchors(e, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    if (h > 24)
        ax_set_scroll_bars(e, AX_SSVERTICAL);
    ax_set_focus_control(l, e);
    return e;
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "ContactsForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, 714, 508);
    ax_set_left(f, 60);
    ax_set_top(f, 50);

    app.search_label = ax_create(AX_LABEL, f, "SearchLabel");
    ax_set_bounds(app.search_label, 10, 13, 60, 20);
    app.search = ax_create(AX_EDIT, f, "Search");
    ax_set_bounds(app.search, 76, 10, 154, 24);
    ax_set_focus_control(app.search_label, app.search);
    ax_on_change(app.search, on_search, NULL);  /* (each key: the list narrowed at the next round) */
    ax_on_key_down(app.search, on_search_key, NULL);
    app.list = ax_create(AX_LISTBOX, f, "People");
    ax_set_bounds(app.list, 10, 40, 220, 380);
    ax_set_anchors(app.list, AX_AKLEFT | AX_AKTOP | AX_AKBOTTOM);
    ax_on_click(app.list, on_select, NULL);
    app.count = ax_create(AX_LABEL, f, "Count");
    ax_set_bounds(app.count, 10, 426, 220, 18);
    ax_set_anchors(app.count, AX_AKLEFT | AX_AKBOTTOM);
    app.status = ax_create(AX_LABEL, f, "SyncStatus");
    ax_set_bounds(app.status, 10, 446, 220, 18);
    ax_set_anchors(app.status, AX_AKLEFT | AX_AKBOTTOM);
    ax_set_font(app.status, NULL, 8, -1);
    app.b_new = button("New", 10, 470, on_new);
    app.b_delete = button("Delete", 106, 470, on_delete);
    ax_set_anchors(app.b_new, AX_AKLEFT | AX_AKBOTTOM);
    ax_set_anchors(app.b_delete, AX_AKLEFT | AX_AKBOTTOM);

    app.given = field(0, "Given", 10, 24);
    app.family = field(1, "Family", 38, 24);
    app.org = field(2, "Company", 66, 24);
    app.title = field(3, "Title", 94, 24);
    app.email[0] = field(4, "Email1", 132, 24);
    app.email[1] = field(5, "Email2", 160, 24);
    app.tel[0] = field(6, "Phone1", 198, 24);
    app.tel[1] = field(7, "Phone2", 226, 24);
    app.adr = field(8, "Address", 264, 84);
    app.bday = field(9, "Birthday", 356, 24);
    app.note = field(10, "Notes", 388, 70);
    app.b_save = button("Save", 514, 470, on_save);
    app.b_revert = button("Revert", 610, 470, on_revert);
    ax_set_anchors(app.b_save, AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_anchors(app.b_revert, AX_AKRIGHT | AX_AKBOTTOM);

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
    app.m_save = item(app.m_edit, "SaveItem", "Ctrl+S", on_save);
    app.m_delete = item(app.m_edit, "DeleteItem", "Ctrl+D", on_delete);
    app.m_find = item(app.m_edit, "FindItem", "Ctrl+F", on_find);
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
    app.argc = argc;
    app.argv = argv;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "CONTACTS: no AES\n");
        return 1;
    }
    words();
    app.sync = pimui_create(PIM_CONTACTS, app.trace, "CONTACTS");
    make_form();
    reload();
    app.checked = pimui_now();
    trace("ready, %u contacts", (unsigned)app.people.n);
    app.args_due = 1;                   /* (the documents named: imported at the first round) */
    app.show_due = pimui_show_arg(argc, argv);
    ax_run();
    trace("ended");
    pimui_destroy(&app.sync);
    pim_contacts_free(&app.people);
    ax_done();
    return 0;
}
