/*
 * contacts.c - CONTACTS.PRG, Gem-X's address book (X11d3; D23): libpim's vCards in a NAppGUI window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     CONTACTS [file.vcf ...]
 *
 * One window: on the left a search field and the people, by family name (a name, a company or an address
 * searched for narrows the list); on the right the one selected, its fields to change and Save (Revert puts
 * them back): first and last name, company, job title, two email addresses and two telephone numbers (the
 * card's others kept as they are), an address (a line each: street, city, region, postal code, country), a
 * birthday, notes.  The cards are libpim's (lib/pim: a vCard 4.0 each under ~/.local/share/gemx/pim/contacts,
 * what the form does not show kept); .vcf files named on the command line (the Desktop's documents) and
 * File > Import are imported (vCard 2.1, 3.0 and 4.0), File > Export writes everyone as one .vcf.  The folder is
 * read again when it changes (a sync, another program).
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New contact ^N, Import..., Export..., Sync now ^R, Account..., Quit ^Q
 *   Edit: Save ^S, Delete contact ^D, Find ^F
 *
 * Its words are NAppGUI's resources (res/res_contacts: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("CONTACTS: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "pim.h"
#include "pimui.h"
#include "res_pimui.h"
#include "res_contacts.h"

#define TAG0 1000
#define SHOWN_MAX 4096

typedef struct _app_t {
    Window *window;
    Menu *menu;
    Edit *search;
    ListBox *list;
    Label *count;
    Edit *given, *family, *org, *title, *email[2], *tel[2], *adr, *bday, *note;
    PimContacts people;
    size_t shown[SHOWN_MAX];            /* the list's rows: their contacts */
    uint32_t nshown;
    char current[160];                  /* the UID shown in the form, "" none */
    PimUI *sync;                        /* the account and its sync (apps/pimui) */
    char sync_shown[300];
    bool_t trace, args_due, list_due, fresh;    /* (fresh: a new card in the form, not saved: kept there) */
    time_t dir_mtime;
    real64_t checked;
    const char_t *lang_mark;
} App;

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
    printf("CONTACTS: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static const char *i_home(void)
{
    const char *h = getenv("HOME");
    return h && h[0] == '/' ? h : "/";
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

static int i_ask(App *app, const char *text, int n, const char *const *names)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2);
    Label *l = i_label(text);
    V2Df o = window_get_origin(app->window);
    S2Df ps = window_get_size(app->window);
    uint32_t r;
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, i_buttons(w, n, names), 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 320);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, i_first);
    window_title(w, gui_text(TXT_CONTACTS));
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

/* ---- the people ---------------------------------------------------------------------------------------------- */

static time_t i_dir_mtime(void)
{
    struct stat st;
    return stat(pim_dir(PIM_CONTACTS), &st) == 0 ? st.st_mtime : 0;
}

static PimContact *i_find(App *app, const char *uid)
{
    for (size_t k = 0; k < app->people.n; k++)
        if (!strcmp(app->people.v[k].uid, uid))
            return &app->people.v[k];
    return NULL;
}

static void i_name_of(const PimContact *c, char *out, size_t n)
{
    if (c->family[0] && c->given[0])
        snprintf(out, n, "%s, %s", c->family, c->given);
    else if (c->fn[0])
        snprintf(out, n, "%s", c->fn);
    else if (c->org[0])
        snprintf(out, n, "%s", c->org);
    else
        snprintf(out, n, "%s", gui_text(TXT_NO_NAME));
}

static bool_t i_matches(const PimContact *c, const char *q)
{
    if (!q[0])
        return TRUE;
    if (strcasestr(c->fn, q) || strcasestr(c->given, q) || strcasestr(c->family, q) || strcasestr(c->org, q))
        return TRUE;
    for (int k = 0; k < c->nemail; k++)
        if (strcasestr(c->email[k].value, q))
            return TRUE;
    for (int k = 0; k < c->ntel; k++)
        if (strstr(c->tel[k].value, q))
            return TRUE;
    return FALSE;
}

static void i_form(App *app, const PimContact *c)
{
    static const PimContact none;
    if (!c)
        c = &none;
    snprintf(app->current, sizeof(app->current), "%s", c->uid);
    edit_text(app->given, c->given);
    edit_text(app->family, c->family);
    edit_text(app->org, c->org);
    edit_text(app->title, c->title);
    for (int k = 0; k < 2; k++) {
        edit_text(app->email[k], k < c->nemail ? c->email[k].value : "");
        edit_text(app->tel[k], k < c->ntel ? c->tel[k].value : "");
    }
    edit_text(app->adr, c->nadr ? c->adr[0].value : "");
    edit_text(app->bday, c->bday);
    edit_text(app->note, c->note ? c->note : "");
    if (c->uid[0])
        i_trace(app, "showing %s", c->fn);
}

/* the list again (the search's), the one shown kept selected when it is still there */
static void i_fill_list(App *app)
{
    char name[400], text[400];
    const char *q = edit_get_text(app->search);
    uint32_t sel = UINT32_MAX;
    listbox_clear(app->list);
    app->nshown = 0;
    for (size_t k = 0; k < app->people.n && app->nshown < SHOWN_MAX; k++) {
        const PimContact *c = &app->people.v[k];
        if (!i_matches(c, q))
            continue;
        i_name_of(c, name, sizeof(name));
        listbox_add_elem(app->list, name, NULL);
        if (app->current[0] && !strcmp(c->uid, app->current))
            sel = app->nshown;
        app->shown[app->nshown++] = k;
    }
    snprintf(text, sizeof(text), gui_text(TXT_COUNT), (int)app->nshown);
    if (app->sync && pimui_status(app->sync)[0])
        snprintf(text + strlen(text), sizeof(text) - strlen(text), "\n%s", pimui_status(app->sync));
    snprintf(app->sync_shown, sizeof(app->sync_shown), "%s", app->sync ? pimui_status(app->sync) : "");
    label_text(app->count, text);
    if (app->fresh)
        return;                         /* (a new card being written: the form left as it is) */
    if (sel == UINT32_MAX && app->nshown)
        sel = 0;
    if (sel != UINT32_MAX) {
        listbox_select(app->list, sel, TRUE);
        i_form(app, &app->people.v[app->shown[sel]]);
    } else {
        i_form(app, NULL);
    }
}

static void i_reload(App *app)
{
    pim_contacts_free(&app->people);
    pim_contacts_load(&app->people);
    pim_contacts_sort(&app->people);
    app->dir_mtime = i_dir_mtime();
    i_fill_list(app);
}

/* the form's fields into C: FALSE when the birthday is not a date */
static bool_t i_from_form(App *app, PimContact *c)
{
    const char *b = edit_get_text(app->bday);
    int y, m, d;
    if (b[0] && !(sscanf(b, "%4d-%2d-%2d", &y, &m, &d) == 3 || sscanf(b, "--%2d-%2d", &m, &d) == 2)) {
        i_message(app, gui_text(TXT_BAD_BIRTHDAY));
        return FALSE;
    }
    snprintf(c->given, sizeof(c->given), "%s", edit_get_text(app->given));
    snprintf(c->family, sizeof(c->family), "%s", edit_get_text(app->family));
    snprintf(c->org, sizeof(c->org), "%s", edit_get_text(app->org));
    snprintf(c->title, sizeof(c->title), "%s", edit_get_text(app->title));
    c->fn[0] = 0;                       /* (made again from the names: libpim) */
    snprintf(c->bday, sizeof(c->bday), "%s", b);
    free(c->note);
    c->note = edit_get_text(app->note)[0] ? strdup(edit_get_text(app->note)) : NULL;
    /* the first two addresses and numbers the form's, the others kept; empty ones taken out */
    for (int k = 0; k < 2; k++) {
        if (k >= c->nemail && edit_get_text(app->email[k])[0]) {
            memset(&c->email[c->nemail], 0, sizeof(PimField));
            k = c->nemail++;
        }
        if (k < c->nemail)
            snprintf(c->email[k].value, sizeof(c->email[k].value), "%s", edit_get_text(app->email[k]));
    }
    for (int k = 0; k < 2; k++) {
        if (k >= c->ntel && edit_get_text(app->tel[k])[0]) {
            memset(&c->tel[c->ntel], 0, sizeof(PimField));
            if (c->ntel == 0)
                snprintf(c->tel[0].type, sizeof(c->tel[0].type), "cell");
            k = c->ntel++;
        }
        if (k < c->ntel)
            snprintf(c->tel[k].value, sizeof(c->tel[k].value), "%s", edit_get_text(app->tel[k]));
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
    const char *a = edit_get_text(app->adr);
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
    return TRUE;
}

/* ---- actions ------------------------------------------------------------------------------------------------- */

static void i_save(App *app)
{
    PimContact *c = app->current[0] ? i_find(app, app->current) : NULL;
    PimContact fresh;
    if (!c) {
        /* a new card: not while the form is empty (Ctrl+S with nothing typed makes no nameless card) */
        Edit *const any[] = { app->given, app->family, app->org, app->title, app->email[0], app->email[1],
                              app->tel[0], app->tel[1], app->adr, app->bday, app->note };
        bool_t empty = TRUE;
        for (size_t k = 0; k < sizeof(any) / sizeof(any[0]); k++)
            if (edit_get_text(any[k])[0])
                empty = FALSE;
        if (empty)
            return;
        memset(&fresh, 0, sizeof(fresh));
        c = &fresh;
    }
    if (!i_from_form(app, c))
        return;
    if (pim_contact_save(c) != 0) {
        i_message(app, gui_text(TXT_NOT_SAVED));
        return;
    }
    snprintf(app->current, sizeof(app->current), "%s", c->uid);
    app->fresh = FALSE;
    i_trace(app, "saved %s \"%s\"", c->uid, c->fn);
    if (c == &fresh)
        pim_contact_clear(&fresh);
    i_reload(app);
}

static void i_new(App *app)
{
    app->current[0] = 0;
    app->fresh = TRUE;
    listbox_select(app->list, listbox_get_selected(app->list), FALSE);
    i_form(app, NULL);
    window_focus(app->window, guicontrol(app->given));
    i_trace(app, "new contact");
}

static void i_delete(App *app)
{
    PimContact *c = app->current[0] ? i_find(app, app->current) : NULL;
    const char *const yn[] = { TXT_DELETE, TXT_CANCEL };
    char q[400];
    if (!c)
        return;
    snprintf(q, sizeof(q), gui_text(TXT_DELETE_ASK), c->fn);
    if (i_ask(app, q, 2, yn) == 0 && pim_contact_delete(c->uid) == 0) {
        i_trace(app, "deleted %s", c->uid);
        app->current[0] = 0;
    }
    i_reload(app);
}

static void i_import(App *app, const char *path)
{
    char text[600];
    int n = pim_vcf_import(path);
    i_trace(app, "imported %d from %s", n, path);
    i_reload(app);
    if (n < 0)
        snprintf(text, sizeof(text), gui_text(TXT_NOT_READ), path);
    else
        snprintf(text, sizeof(text), gui_text(TXT_IMPORTED), n, path);
    i_message(app, text);
}

static void i_mNew(App *app, Event *e) { unref(e); i_new(app); }
static void i_mSave(App *app, Event *e) { unref(e); i_save(app); }
static void i_mDelete(App *app, Event *e) { unref(e); i_delete(app); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }
static void i_mSync(App *app, Event *e) { unref(e); pimui_sync(app->sync, app->window); }
static void i_mAccount(App *app, Event *e) { unref(e); pimui_account(app->sync, app->window); }

static void i_mFind(App *app, Event *e)
{
    unref(e);
    window_focus(app->window, guicontrol(app->search));
}

static void i_mImport(App *app, Event *e)
{
    const char_t *types[] = { "vcf", "vcard" };
    const char_t *path;
    unref(e);
    path = comwin_open_file(app->window, gui_text(TXT_IMPORT), types, 2, i_home(), NULL);
    if (path)
        i_import(app, path);
}

static void i_mExport(App *app, Event *e)
{
    const char_t *types[] = { "vcf" };
    const char_t *path;
    char text[600];
    unref(e);
    path = comwin_save_file(app->window, gui_text(TXT_EXPORT), types, 1, i_home(), "contacts.vcf");
    if (!path)
        return;
    int n = pim_vcf_export(path);
    i_trace(app, "exported %d to %s", n, path);
    if (n < 0)
        snprintf(text, sizeof(text), "%s", gui_text(TXT_NOT_SAVED));
    else
        snprintf(text, sizeof(text), gui_text(TXT_EXPORTED), n, path);
    i_message(app, text);
}

static void i_OnSelect(App *app, Event *e)
{
    uint32_t k = listbox_get_selected(app->list);
    unref(e);
    if (k < app->nshown) {
        app->fresh = FALSE;
        i_form(app, &app->people.v[app->shown[k]]);
    }
}

static void i_OnSearch(App *app, Event *e)
{
    unref(e);
    app->list_due = TRUE;               /* (the list made again at the next round, not in the entry's event) */
}

static void i_OnRevert(App *app, Event *e)
{
    unref(e);
    i_form(app, app->current[0] ? i_find(app, app->current) : NULL);
}

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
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
    Menu *bar = menu_create(), *file = menu_create(), *edit = menu_create();
    i_item(file, TXT_NEW_CONTACT, L(i_mNew), ekKEY_N, CTRL);
    i_item(file, TXT_IMPORT_DOTS, L(i_mImport), ekKEY_UNDEF, 0);
    i_item(file, TXT_EXPORT_DOTS, L(i_mExport), ekKEY_UNDEF, 0);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_PIM_SYNC_NOW, L(i_mSync), ekKEY_R, CTRL);
    i_item(file, TXT_PIM_ACCOUNT_DOTS, L(i_mAccount), ekKEY_UNDEF, 0);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(edit, TXT_SAVE, L(i_mSave), ekKEY_S, CTRL);
    i_item(edit, TXT_DELETE_CONTACT, L(i_mDelete), ekKEY_D, CTRL);
    i_item(edit, TXT_FIND, L(i_mFind), ekKEY_F, CTRL);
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

static Edit *i_field(Layout *f, uint32_t row, const char *label, Edit *e)
{
    layout_label(f, i_label(label), 0, row);
    layout_edit(f, e, 1, row);
    return e;
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(2, 1), *left = layout_create(1, 4), *srow = layout_create(2, 1),
           *lbtn = layout_create(2, 1), *right = layout_create(1, 2), *f = layout_create(2, 11),
           *rbtn = layout_create(3, 1);
    gui_respack(res_contacts_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->sync = pimui_create(PIM_CONTACTS, app->trace, "CONTACTS");

    app->search = edit_create();
    edit_OnFilter(app->search, L(i_OnSearch));      /* (each key: the list narrowed at the next round) */
    layout_label(srow, i_label(TXT_SEARCH), 0, 0);
    layout_edit(srow, app->search, 1, 0);
    layout_hmargin(srow, 0, 6);
    layout_hexpand(srow, 1);
    app->list = listbox_create();
    listbox_size(app->list, s2df(220, 380));
    listbox_OnSelect(app->list, L(i_OnSelect));
    app->count = label_create();
    label_text(app->count, "");
    layout_button(lbtn, i_push(TXT_NEW, L(i_mNew)), 0, 0);
    layout_button(lbtn, i_push(TXT_DELETE, L(i_mDelete)), 1, 0);
    layout_hmargin(lbtn, 0, 6);
    layout_layout(left, srow, 0, 0);
    layout_listbox(left, app->list, 0, 1);
    layout_label(left, app->count, 0, 2);
    layout_layout(left, lbtn, 0, 3);
    layout_halign(left, 0, 2, ekJUSTIFY);
    layout_halign(left, 0, 3, ekLEFT);
    layout_vmargin(left, 0, 6);
    layout_vmargin(left, 1, 4);
    layout_vmargin(left, 2, 6);
    layout_vexpand(left, 1);

    app->given = i_field(f, 0, TXT_GIVEN, edit_create());
    app->family = i_field(f, 1, TXT_FAMILY, edit_create());
    app->org = i_field(f, 2, TXT_ORG, edit_create());
    app->title = i_field(f, 3, TXT_TITLE, edit_create());
    app->email[0] = i_field(f, 4, TXT_EMAIL, edit_create());
    app->email[1] = i_field(f, 5, "", edit_create());
    app->tel[0] = i_field(f, 6, TXT_PHONE, edit_create());
    app->tel[1] = i_field(f, 7, "", edit_create());
    app->adr = i_field(f, 8, TXT_ADDRESS, edit_multiline());
    app->bday = i_field(f, 9, TXT_BIRTHDAY, edit_create());
    app->note = i_field(f, 10, TXT_NOTES, edit_multiline());
    edit_tooltip(app->adr, TXT_ADDRESS_HINT);
    edit_tooltip(app->bday, TXT_BIRTHDAY_HINT);
    layout_hsize(f, 1, 340);
    layout_vsize(f, 8, 84);
    layout_vsize(f, 10, 70);
    layout_valign(f, 0, 8, ekTOP);
    layout_valign(f, 0, 10, ekTOP);
    layout_hmargin(f, 0, 10);
    for (uint32_t k = 0; k < 10; k++)
        layout_vmargin(f, k, k == 3 || k == 5 || k == 7 ? 10 : 4);
    layout_button(rbtn, i_push(TXT_SAVE, L(i_mSave)), 1, 0);
    layout_button(rbtn, i_push(TXT_REVERT, L(i_OnRevert)), 2, 0);
    layout_hmargin(rbtn, 1, 6);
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
    window_title(app->window, gui_text(TXT_CONTACTS));
    window_origin(app->window, v2df(60, 50));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_reload(app);
    app->lang_mark = gui_text(TXT_CONTACTS);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->list));
    i_trace(app, "ready, %u contacts", (unsigned)app->people.n);
    app->args_due = TRUE;
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    if (app->args_due) {                /* the documents named: imported once the window runs (a modal message) */
        uint32_t argc = osapp_argc();
        app->args_due = FALSE;
        for (uint32_t k = 1; k < argc; k++) {
            char arg[1024];
            osapp_argv(k, arg, sizeof(arg));
            if (arg[0])
                i_import(app, arg);
        }
    }
    if (app->list_due) {
        app->list_due = FALSE;
        app->current[0] = 0;
        app->fresh = FALSE;             /* (a search: the new card left unsaved) */
        i_fill_list(app);
        i_trace(app, "search \"%s\": %u shown", edit_get_text(app->search), (unsigned)app->nshown);
    }
    if (pimui_update(app->sync, app->window, ctime))
        i_reload(app);                  /* (a sync ended: the folder read again) */
    else if (strcmp(pimui_status(app->sync), app->sync_shown) != 0)
        i_fill_list(app);
    if (ctime - app->checked > 2) {     /* the folder changed (a sync, another program): read again */
        app->checked = ctime;
        if (i_dir_mtime() != app->dir_mtime) {
            i_trace(app, "the contacts changed: read again");
            i_reload(app);
        }
    }
    if (gui_text(TXT_CONTACTS) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_CONTACTS);
        window_title(app->window, gui_text(TXT_CONTACTS));
        i_fill_list(app);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    pimui_destroy(&a->sync);
    pim_contacts_free(&a->people);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
