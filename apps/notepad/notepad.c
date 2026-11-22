/*
 * notepad.c - NOTEPAD.PRG, GemX's text editor: Scintilla in a NAppGUI window; the NetBSD edition's (N8b):
 * /Applications/Notepad.gbx, that edition's paths; NAppGUI over the AES again, as on the bare-metal edition (GemX, 2026-11-17:
 * gem/nappgui, NAppGUI over GTK dropped)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 *     NOTEPAD [file ...]
 *
 * One window: a tab for each document above Scintilla's editor (one
 * view, each document Scintilla's own, SCI_SETDOCPOINTER), a status line
 * under it (line, column, encoding, line ends, language).  The Desktop
 * hands it a document's path; each one named is opened in a tab.  Text is
 * UTF-8 (D20); a file that is not is read in its default eight-bit set --
 * in ~/Atari the Atari programs' (ATARICP), elsewhere GemX's PC code page
 * (CODEPAGE; D75) -- and written back in it.  As Notepad++ (the user,
 * 2026-11-22): Encoding > Show as reads the file again in another set,
 * Encoding > Convert to keeps the text and writes it in another set from
 * the next save (characters the set has not said first); the set is on the
 * status line and remembered for the file (~/.config/gemx/NOTEPAD.ENC,
 * charset.c's sets).  A byte order mark is kept; the
 * line ends are the file's (LF for a new one; the bare-metal edition's were TOS's CR LF).  The language
 * -- the colours -- is the name's: C and C++, Markdown, Python, makefiles,
 * INI files, shell and batch scripts, patches, assembler (Lexilla's
 * lexers, otlex.cxx).
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New ^N, Open... ^O, Save ^S, Save as..., Close ^W, Quit ^Q
 *   Edit: Undo ^Z, Redo ^Y, Cut ^X, Copy ^C, Paste ^V, Select all ^A,
 *         Find... ^F, Find next F3, Replace... ^H, Go to line... ^G
 *   View: Line numbers, Word wrap; Next document ^Tab... (the tabs)
 *   Encoding: Show as (UTF-8, the PC code pages, the Atari sets; the document's checked), Convert to (the
 *         same, and UTF-8 with BOM)
 * The editor's own keys are Scintilla's (arrows, Home, End, Page Up and
 * Down, with Shift to select and Ctrl for words; Backspace, Delete, Tab,
 * Shift+Tab ...).
 *
 * Its words are NAppGUI's resources (res/res_notepad: English, the
 * default, and el_gr), in the person's language; chosen again in Settings
 * (AP_LANG), the menus and the dialogs change at once, the title, the
 * tabs and the status line with the next round (i_update).
 *
 * With NAPPGUI_TRACE in the environment (the gates', tests/qemu) it says
 * on its standard output what it opened and saved ("NOTEPAD: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "otplat.h"
#include "otlex.h"
#include "charset.h"
#include "SciLexer.h"
#include "res_notepad.h"

/* the person's folder, $HOME (/home/<name>) */
static const char *i_home(void)
{
    const char *h = getenv("HOME");
    return h && h[0] == '/' ? h : "/";
}

/* NAppGUI's language from LANG, the settings' (D19) -- "el_GR.UTF-8" is its "el", the packs' language
 * alone, English the default; upstream's NAppGUI reads the resource packs only in gui_language, so it is called
 * whatever the language (AP_LANG: NAppGUI's AES backend calls it again, gem/nappgui/osapp) */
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

#define DOCS_MAX    32
#define PATH_MAX_   512
#define TAG0        1000

typedef struct _doc_t {
    sptr_t doc;                         /* Scintilla's document */
    char path[PATH_MAX_];               /* "" untitled */
    char name[64];                      /* the tab's */
    uint32_t number;                    /* untitled: its number */
    const char *lang;                   /* Lexilla's lexer, "null" none */
    int bom;                            /* the file had a byte order mark */
    int enc;                            /* its encoding: charset.c's, CS_UTF8 or an eight-bit set */
    sptr_t pos, anchor, top;            /* where the editor was, while another is shown */
} Doc;

typedef struct _app_t {
    Window *window;
    Menu *menu;
    SciView *sci;
    Tabs *tabs;
    Label *status;
    MenuItem *m_lines, *m_wrap;
    MenuItem *m_show[24], *m_conv[24], *m_conv_bom;     /* Encoding's: Show as, Convert to (charset.c's sets) */
    Doc docs[DOCS_MAX];
    uint32_t ndocs, cur, untitled;
    bool_t lines, wrap, trace, status_due;
    char find[256], repl[256];
    bool_t match_case, whole_word;
    const char_t *lang_mark;            /* a text of the language's pack: another, the language chosen again */
} App;

static App *i_APP;

static sptr_t i_sci(App *app, unsigned int msg, uptr_t w, sptr_t l)
{
    return sciview_send(app->sci, msg, w, l);
}

#define SCI(m, w, l) i_sci(app, (m), (uptr_t)(w), (sptr_t)(l))

static void i_trace(App *app, const char *fmt, const char *a, long n)
{
    if (app->trace) {
        printf("NOTEPAD: ");
        printf(fmt, a, n);
        printf("\n");
        fflush(stdout);
    }
}

/* ---- dialogs: modal windows (window_modal), their buttons' tags from TAG0 ----------------------------------- */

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

static int i_run(Window *window, Window *parent)
{
    V2Df o = window_get_origin(parent);
    S2Df ps = window_get_size(parent);
    uint32_t r;
    window_origin(window, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    r = window_modal(window, parent);
    window_hide(window);
    window_destroy(&window);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static Label *i_label(const char *text)
{
    Label *l = label_create();
    label_text(l, text);
    return l;
}

/* a question: the index of the button pressed, -1 none */
static int i_ask(App *app, const char *title, const char *text, int n, const char *const *names)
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
    window_title(w, title);
    return i_run(w, app->window);
}

static void i_message(App *app, const char *title, const char *text)
{
    const char *const ok[] = {TXT_OK};
    i_ask(app, title, text, 1, ok);
}

/* Find (repl NULL), Replace (two lines): 0 find next, 1 replace, 2 replace all, -1 cancelled */
static int i_find_dialog(App *app, bool_t replace)
{
    const char *const fnames[] = {TXT_FIND_NEXT, TXT_CANCEL};
    const char *const rnames[] = {TXT_FIND_NEXT, TXT_REPLACE, TXT_REPLACE_ALL, TXT_CANCEL};
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 4), *fields = layout_create(2, replace ? 2 : 1), *opts = layout_create(2, 1);
    Edit *find = edit_create(), *repl = NULL;
    Button *mcase = button_check(), *word = button_check();
    int r, n = replace ? 4 : 2;
    edit_text(find, app->find);
    layout_label(fields, i_label(TXT_FIND_LABEL), 0, 0);
    layout_edit(fields, find, 1, 0);
    if (replace) {
        repl = edit_create();
        edit_text(repl, app->repl);
        layout_label(fields, i_label(TXT_REPLACE_WITH), 0, 1);
        layout_edit(fields, repl, 1, 1);
        layout_vmargin(fields, 0, 6);
    }
    layout_hmargin(fields, 0, 8);
    layout_hsize(fields, 1, 260);
    button_text(mcase, TXT_MATCH_CASE);
    button_state(mcase, app->match_case ? ekGUI_ON : ekGUI_OFF);
    button_text(word, TXT_WHOLE_WORDS);
    button_state(word, app->whole_word ? ekGUI_ON : ekGUI_OFF);
    layout_button(opts, mcase, 0, 0);
    layout_button(opts, word, 1, 0);
    layout_hmargin(opts, 0, 14);
    layout_layout(main, fields, 0, 0);
    layout_layout(main, opts, 0, 1);
    layout_layout(main, i_buttons(w, n, replace ? rnames : fnames), 0, 3);
    layout_vmargin(main, 0, 10);
    layout_vmargin(main, 1, 6);
    layout_vmargin(main, 2, 8);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, i_first);
    window_title(w, replace ? TXT_REPLACE : TXT_FIND);
    window_focus(w, guicontrol(find));
    {
        V2Df o = window_get_origin(app->window);
        S2Df ps = window_get_size(app->window);
        uint32_t t;
        window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
        t = window_modal(w, app->window);
        r = t >= TAG0 ? (int)(t - TAG0) : -1;
        if (r == n - 1)
            r = -1;                     /* Cancel */
        if (r >= 0) {
            snprintf(app->find, sizeof(app->find), "%s", edit_get_text(find));
            if (repl)
                snprintf(app->repl, sizeof(app->repl), "%s", edit_get_text(repl));
            app->match_case = button_get_state(mcase) == ekGUI_ON;
            app->whole_word = button_get_state(word) == ekGUI_ON;
        }
        window_hide(w);
        window_destroy(&w);
    }
    return r;
}

/* Go to line: the line (1 ...), 0 cancelled */
static long i_line_dialog(App *app)
{
    const char *const names[] = {TXT_GO, TXT_CANCEL};
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *row = layout_create(2, 1);
    Edit *edit = edit_create();
    char text[32], prompt[64];
    long line = 0;
    int r;
    snprintf(text, sizeof(text), "%ld", (long)SCI(SCI_LINEFROMPOSITION, SCI(SCI_GETCURRENTPOS, 0, 0), 0) + 1);
    snprintf(prompt, sizeof(prompt), gui_text(TXT_LINE_PROMPT), (long)SCI(SCI_GETLINECOUNT, 0, 0));
    edit_text(edit, text);
    layout_label(row, i_label(prompt), 0, 0);
    layout_edit(row, edit, 1, 0);
    layout_hmargin(row, 0, 8);
    layout_hsize(row, 1, 90);
    layout_layout(main, row, 0, 0);
    layout_layout(main, i_buttons(w, 2, names), 0, 1);
    layout_vmargin(main, 0, 12);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, i_first);
    window_title(w, TXT_GOTO);
    window_focus(w, guicontrol(edit));
    {
        V2Df o = window_get_origin(app->window);
        S2Df ps = window_get_size(app->window);
        uint32_t t;
        window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
        t = window_modal(w, app->window);
        r = t >= TAG0 ? (int)(t - TAG0) : -1;
        if (r == 0)
            line = strtol(edit_get_text(edit), NULL, 10);
        window_hide(w);
        window_destroy(&w);
    }
    return line > 0 ? line : 0;
}

/* ---- the languages: a name's lexer, its keywords, its colours ---------------------------------------------- */

static const char *const i_C_WORDS =
    "alignas alignof and asm auto bool break case catch char char8_t char16_t char32_t class const "
    "consteval constexpr constinit const_cast continue co_await co_return co_yield decltype default delete do "
    "double dynamic_cast else enum explicit export extern false float for friend goto if inline int long "
    "mutable namespace new noexcept not nullptr operator or private protected public register "
    "reinterpret_cast requires restrict return short signed sizeof static static_assert static_cast struct "
    "switch template this thread_local throw true try typedef typeid typename union unsigned using virtual "
    "void volatile wchar_t while _Bool _Complex _Generic _Noreturn _Static_assert _Thread_local";

static const char *const i_PY_WORDS =
    "False None True and as assert async await break class continue def del elif else except finally for "
    "from global if import in is lambda nonlocal not or pass raise return try while with yield match case";

/* a Unix kind of file -- a shell, Python, Perl or awk script, a makefile -- whose line ends are LF: a new one
 * is given LF, not CR LF (BBCON.PRG, as any Unix shell, takes a CR for part of its line) */
static int i_unix_kind(const char *path)
{
    static const char *const ext[] = { "sh", "py", "pl", "awk", "mk", "mak" };
    const char *base = strrchr(path, '/'), *dot;
    base = base ? base + 1 : path;
    if (!strcasecmp(base, "Makefile") || !strcasecmp(base, "GNUmakefile"))
        return 1;
    dot = strrchr(base, '.');
    for (size_t k = 0; dot && k < sizeof(ext) / sizeof(ext[0]); k++)
        if (!strcasecmp(dot + 1, ext[k]))
            return 1;
    return 0;
}

static const char *i_lang_of(const char *path)
{
    const char *base = strrchr(path, '/'), *dot;
    base = base ? base + 1 : path;
    if (!strcasecmp(base, "Makefile") || !strcasecmp(base, "GNUmakefile"))
        return "makefile";
    dot = strrchr(base, '.');
    if (!dot)
        return "null";
    dot++;
    {
        static const struct { const char *ext, *lang; } map[] = {
            {"c", "cpp"}, {"h", "cpp"}, {"cpp", "cpp"}, {"cxx", "cpp"}, {"cc", "cpp"}, {"hpp", "cpp"},
            {"hxx", "cpp"}, {"inl", "cpp"}, {"java", "cpp"}, {"js", "cpp"}, {"cs", "cpp"},
            {"md", "markdown"}, {"markdown", "markdown"}, {"py", "python"}, {"mk", "makefile"},
            {"mak", "makefile"}, {"ini", "props"}, {"inf", "props"}, {"cfg", "props"}, {"properties", "props"},
            {"conf", "props"}, {"sh", "bash"}, {"bat", "batch"}, {"cmd", "batch"}, {"diff", "diff"},
            {"patch", "diff"}, {"s", "as"}, {"S", "as"}, {"asm", "as"},
        };
        for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
            if (!strcasecmp(dot, map[i].ext))
                return map[i].lang;
    }
    return "null";
}

static const char *i_lang_name(const char *lang)
{
    static const struct { const char *lang, *name; } names[] = {
        {"cpp", "C/C++"}, {"markdown", "Markdown"}, {"python", "Python"}, {"makefile", "Makefile"},
        {"props", "INI"}, {"bash", "Shell"}, {"batch", "Batch"}, {"diff", "Diff"}, {"as", "Assembler"},
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        if (!strcmp(lang, names[i].lang))
            return names[i].name;
    return gui_text(TXT_TEXT);
}

#define RGB(r, g, b) ((r) | ((g) << 8) | ((b) << 16))

static void i_style(App *app, int style, int fore, bool_t bold, bool_t italic)
{
    SCI(SCI_STYLESETFORE, style, fore);
    SCI(SCI_STYLESETBOLD, style, bold);
    SCI(SCI_STYLESETITALIC, style, italic);
}

/* the view's styles: the default (Fira Code, 10 points, black on white), the line numbers', the language's */
static void i_language(App *app, const char *lang)
{
    const int comment = RGB(0x00, 0x80, 0x00), keyword = RGB(0x00, 0x00, 0xC0), string = RGB(0xA0, 0x20, 0x00);
    const int number = RGB(0x80, 0x00, 0x80), preproc = RGB(0x80, 0x60, 0x00), op = RGB(0x40, 0x40, 0x40);
    void *lexer = otlex_create(lang);
    SCI(SCI_SETILEXER, 0, lexer);
    SCI(SCI_STYLESETFONT, STYLE_DEFAULT, "Fira Code");
    SCI(SCI_STYLESETSIZE, STYLE_DEFAULT, 10);
    SCI(SCI_STYLESETFORE, STYLE_DEFAULT, RGB(0, 0, 0));
    SCI(SCI_STYLESETBACK, STYLE_DEFAULT, RGB(0xFF, 0xFF, 0xFF));
    SCI(SCI_STYLECLEARALL, 0, 0);
    SCI(SCI_STYLESETFORE, STYLE_LINENUMBER, RGB(0x60, 0x60, 0x60));
    SCI(SCI_STYLESETBACK, STYLE_LINENUMBER, RGB(0xE8, 0xE8, 0xE8));
    if (!strcmp(lang, "cpp")) {
        SCI(SCI_SETKEYWORDS, 0, i_C_WORDS);
        i_style(app, SCE_C_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_C_COMMENTLINE, comment, FALSE, FALSE);
        i_style(app, SCE_C_COMMENTDOC, comment, FALSE, FALSE);
        i_style(app, SCE_C_COMMENTLINEDOC, comment, FALSE, FALSE);
        i_style(app, SCE_C_NUMBER, number, FALSE, FALSE);
        i_style(app, SCE_C_WORD, keyword, TRUE, FALSE);
        i_style(app, SCE_C_STRING, string, FALSE, FALSE);
        i_style(app, SCE_C_CHARACTER, string, FALSE, FALSE);
        i_style(app, SCE_C_PREPROCESSOR, preproc, FALSE, FALSE);
        i_style(app, SCE_C_OPERATOR, op, FALSE, FALSE);
        i_style(app, SCE_C_STRINGEOL, string, FALSE, TRUE);
    } else if (!strcmp(lang, "markdown")) {
        for (int s = SCE_MARKDOWN_HEADER1; s <= SCE_MARKDOWN_HEADER6; s++)
            i_style(app, s, keyword, TRUE, FALSE);
        i_style(app, SCE_MARKDOWN_STRONG1, RGB(0, 0, 0), TRUE, FALSE);
        i_style(app, SCE_MARKDOWN_STRONG2, RGB(0, 0, 0), TRUE, FALSE);
        i_style(app, SCE_MARKDOWN_EM1, RGB(0, 0, 0), FALSE, TRUE);
        i_style(app, SCE_MARKDOWN_EM2, RGB(0, 0, 0), FALSE, TRUE);
        i_style(app, SCE_MARKDOWN_ULIST_ITEM, preproc, TRUE, FALSE);
        i_style(app, SCE_MARKDOWN_OLIST_ITEM, preproc, TRUE, FALSE);
        i_style(app, SCE_MARKDOWN_BLOCKQUOTE, comment, FALSE, TRUE);
        i_style(app, SCE_MARKDOWN_CODE, string, FALSE, FALSE);
        i_style(app, SCE_MARKDOWN_CODE2, string, FALSE, FALSE);
        i_style(app, SCE_MARKDOWN_CODEBK, string, FALSE, FALSE);
        i_style(app, SCE_MARKDOWN_LINK, RGB(0x00, 0x60, 0xA0), FALSE, FALSE);
        i_style(app, SCE_MARKDOWN_HRULE, op, TRUE, FALSE);
    } else if (!strcmp(lang, "python")) {
        SCI(SCI_SETKEYWORDS, 0, i_PY_WORDS);
        i_style(app, SCE_P_COMMENTLINE, comment, FALSE, FALSE);
        i_style(app, SCE_P_COMMENTBLOCK, comment, FALSE, FALSE);
        i_style(app, SCE_P_NUMBER, number, FALSE, FALSE);
        i_style(app, SCE_P_STRING, string, FALSE, FALSE);
        i_style(app, SCE_P_CHARACTER, string, FALSE, FALSE);
        i_style(app, SCE_P_TRIPLE, string, FALSE, FALSE);
        i_style(app, SCE_P_TRIPLEDOUBLE, string, FALSE, FALSE);
        i_style(app, SCE_P_FSTRING, string, FALSE, FALSE);
        i_style(app, SCE_P_WORD, keyword, TRUE, FALSE);
        i_style(app, SCE_P_CLASSNAME, preproc, TRUE, FALSE);
        i_style(app, SCE_P_DEFNAME, preproc, TRUE, FALSE);
        i_style(app, SCE_P_OPERATOR, op, FALSE, FALSE);
        i_style(app, SCE_P_DECORATOR, preproc, FALSE, FALSE);
    } else if (!strcmp(lang, "makefile")) {
        i_style(app, SCE_MAKE_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_MAKE_PREPROCESSOR, preproc, FALSE, FALSE);
        i_style(app, SCE_MAKE_IDENTIFIER, number, FALSE, FALSE);
        i_style(app, SCE_MAKE_OPERATOR, op, FALSE, FALSE);
        i_style(app, SCE_MAKE_TARGET, keyword, TRUE, FALSE);
    } else if (!strcmp(lang, "props")) {
        i_style(app, SCE_PROPS_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_PROPS_SECTION, keyword, TRUE, FALSE);
        i_style(app, SCE_PROPS_ASSIGNMENT, op, FALSE, FALSE);
        i_style(app, SCE_PROPS_DEFVAL, number, FALSE, FALSE);
        i_style(app, SCE_PROPS_KEY, preproc, FALSE, FALSE);
    } else if (!strcmp(lang, "bash")) {
        SCI(SCI_SETKEYWORDS, 0, "if then else elif fi case esac for while until do done in function return "
                                "break continue local export readonly shift exit echo set unset");
        i_style(app, SCE_SH_COMMENTLINE, comment, FALSE, FALSE);
        i_style(app, SCE_SH_NUMBER, number, FALSE, FALSE);
        i_style(app, SCE_SH_WORD, keyword, TRUE, FALSE);
        i_style(app, SCE_SH_STRING, string, FALSE, FALSE);
        i_style(app, SCE_SH_CHARACTER, string, FALSE, FALSE);
        i_style(app, SCE_SH_OPERATOR, op, FALSE, FALSE);
        i_style(app, SCE_SH_SCALAR, preproc, FALSE, FALSE);
        i_style(app, SCE_SH_PARAM, preproc, FALSE, FALSE);
    } else if (!strcmp(lang, "batch")) {
        SCI(SCI_SETKEYWORDS, 0, "rem set if else exist errorlevel for in do goto call echo off on not "
                                "setlocal endlocal shift pause cd md rd del copy move type exit");
        i_style(app, SCE_BAT_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_BAT_WORD, keyword, TRUE, FALSE);
        i_style(app, SCE_BAT_LABEL, preproc, TRUE, FALSE);
        i_style(app, SCE_BAT_HIDE, op, FALSE, FALSE);
        i_style(app, SCE_BAT_IDENTIFIER, number, FALSE, FALSE);
        i_style(app, SCE_BAT_OPERATOR, op, FALSE, FALSE);
    } else if (!strcmp(lang, "diff")) {
        i_style(app, SCE_DIFF_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_DIFF_COMMAND, keyword, TRUE, FALSE);
        i_style(app, SCE_DIFF_HEADER, preproc, TRUE, FALSE);
        i_style(app, SCE_DIFF_POSITION, number, FALSE, FALSE);
        i_style(app, SCE_DIFF_DELETED, RGB(0xC0, 0x00, 0x00), FALSE, FALSE);
        i_style(app, SCE_DIFF_ADDED, RGB(0x00, 0x80, 0x00), FALSE, FALSE);
    } else if (!strcmp(lang, "as")) {
        i_style(app, SCE_ASM_COMMENT, comment, FALSE, FALSE);
        i_style(app, SCE_ASM_COMMENTBLOCK, comment, FALSE, FALSE);
        i_style(app, SCE_ASM_NUMBER, number, FALSE, FALSE);
        i_style(app, SCE_ASM_STRING, string, FALSE, FALSE);
        i_style(app, SCE_ASM_CHARACTER, string, FALSE, FALSE);
        i_style(app, SCE_ASM_DIRECTIVE, preproc, FALSE, FALSE);
        i_style(app, SCE_ASM_OPERATOR, op, FALSE, FALSE);
    }
    SCI(SCI_COLOURISE, 0, -1);
}

/* ---- the documents ------------------------------------------------------------------------------------------- */

static Doc *i_doc(App *app)
{
    return &app->docs[app->cur];
}

static bool_t i_modified(App *app, uint32_t k)
{
    if (k == app->cur)
        return SCI(SCI_GETMODIFY, 0, 0) != 0;
    /* another document: Scintilla's answer is the shown one's; ask it by showing it is too much -- each
     * document's own save point is kept in its tab's name */
    return strchr(app->docs[k].name, '*') != NULL && app->docs[k].name[0] == '*';
}

static void i_tab_name(App *app, uint32_t k, bool_t modified)
{
    Doc *d = &app->docs[k];
    const char *base = d->path[0] ? strrchr(d->path, '/') : NULL;
    char name[64];
    char untitled[64];
    if (d->path[0]) {
        base = base ? base + 1 : d->path;
    } else {
        snprintf(untitled, sizeof(untitled), gui_text(TXT_UNTITLED), (unsigned)d->number);
        base = untitled;
    }
    snprintf(name, sizeof(name), "%s%s", modified ? "*" : "", base);
    if (strcmp(name, d->name)) {
        snprintf(d->name, sizeof(d->name), "%s", name);
        tabs_set_elem(app->tabs, k, d->name, NULL);
    }
}

static void i_title(App *app)
{
    Doc *d = i_doc(app);
    char title[PATH_MAX_ + 32];
    snprintf(title, sizeof(title), gui_text(TXT_TITLE), d->path[0] ? d->path : (d->name[0] == '*' ? d->name + 1 : d->name));
    window_title(app->window, title);
}

/* an encoding's name in the person's language: "UTF-8", "PC 737, Greek", "Atari GR, Greek", "Atari ST" */
static const char *i_cs_label(int k, int bom, char *out, size_t n)
{
    const char *const region[] = { NULL, TXT_CS_WESTERN, TXT_CS_US, TXT_CS_GREEK, TXT_CS_RUSSIAN,
                                   TXT_CS_CENTRAL, TXT_CS_TURKISH, TXT_CS_ARABIC, TXT_CS_LATIN2, TXT_CS_BALTIC,
                                   TXT_CS_SOUTH, TXT_CS_CYRILLIC, TXT_CS_ICELANDIC, TXT_CS_HEBREW, TXT_CS_UKRAINIAN,
                                   TXT_CS_BELARUSIAN };   /* (ResIds) */
    int r = charset_region(k);
    if (k == CS_UTF8)
        snprintf(out, n, "%s", gui_text(bom ? TXT_UTF8_BOM : TXT_UTF8));
    else if (charset_pc(k))
        snprintf(out, n, gui_text(TXT_CS_PC), charset_pc(k), gui_text(region[r]));
    else if (r)
        snprintf(out, n, gui_text(TXT_CS_ATARI), charset_atari(k), gui_text(region[r]));
    else
        snprintf(out, n, "Atari %s", charset_atari(k));
    return out;
}

static void i_status(App *app)
{
    Doc *d = i_doc(app);
    char cs[64];
    sptr_t pos = SCI(SCI_GETCURRENTPOS, 0, 0);
    sptr_t line = SCI(SCI_LINEFROMPOSITION, pos, 0);
    sptr_t col = SCI(SCI_GETCOLUMN, pos, 0);
    int eol = (int)SCI(SCI_GETEOLMODE, 0, 0);
    char text[160];
    snprintf(text, sizeof(text), gui_text(TXT_STATUS), (long)line + 1, (long)col + 1,
             i_cs_label(d->enc, d->bom, cs, sizeof(cs)),
             eol == SC_EOL_CRLF ? "CR LF" : eol == SC_EOL_CR ? "CR" : "LF", i_lang_name(d->lang));
    label_text(app->status, text);
    app->status_due = FALSE;
}

static void i_enc_marks(App *app);

/* the editor shows document k */
static void i_show(App *app, uint32_t k)
{
    Doc *d;
    if (k >= app->ndocs)
        return;
    if (k != app->cur && app->cur < app->ndocs) {
        Doc *o = i_doc(app);
        o->pos = SCI(SCI_GETCURRENTPOS, 0, 0);
        o->anchor = SCI(SCI_GETANCHOR, 0, 0);
        o->top = SCI(SCI_GETFIRSTVISIBLELINE, 0, 0);
        i_tab_name(app, app->cur, SCI(SCI_GETMODIFY, 0, 0) != 0);
    }
    app->cur = k;
    d = i_doc(app);
    SCI(SCI_SETDOCPOINTER, 0, d->doc);
    i_language(app, d->lang);
    SCI(SCI_SETSEL, d->anchor, d->pos);
    SCI(SCI_SETFIRSTVISIBLELINE, d->top, 0);
    tabs_selected(app->tabs, k);
    i_title(app);
    i_status(app);
    i_enc_marks(app);
}

/* a new document, its text (UTF-8) len bytes, shown; its file's encoding enc */
static Doc *i_add(App *app, const char *path, const char *text, size_t len, int bom, int enc)
{
    Doc *d;
    int eol = SC_EOL_LF;                /* a file without one line end yet: LF, the NetBSD edition's (i_unix_kind the bare-metal edition's) */
    (void)i_unix_kind;
    if (app->ndocs >= DOCS_MAX)
        return NULL;
    d = &app->docs[app->ndocs];
    memset(d, 0, sizeof(*d));
    d->doc = SCI(SCI_CREATEDOCUMENT, len + 1024, SC_DOCUMENTOPTION_DEFAULT);
    snprintf(d->path, sizeof(d->path), "%s", path ? path : "");
    if (!path)
        d->number = ++app->untitled;    /* its name i_tab_name's */
    d->lang = path ? i_lang_of(path) : "null";
    d->bom = bom;
    d->enc = enc;
    tabs_add_elem(app->tabs, "", NULL);
    app->ndocs++;
    i_show(app, app->ndocs - 1);
    SCI(SCI_SETCODEPAGE, SC_CP_UTF8, 0);
    /* the file's line ends: its first */
    for (size_t i = 0; i < len; i++)
        if (text[i] == '\n' || text[i] == '\r') {
            eol = text[i] == '\n' ? SC_EOL_LF : (i + 1 < len && text[i + 1] == '\n') ? SC_EOL_CRLF : SC_EOL_CR;
            break;
        }
    SCI(SCI_SETEOLMODE, eol, 0);
    if (len)
        SCI(SCI_APPENDTEXT, len, text);
    SCI(SCI_EMPTYUNDOBUFFER, 0, 0);
    SCI(SCI_SETSAVEPOINT, 0, 0);
    SCI(SCI_GOTOPOS, 0, 0);
    i_tab_name(app, app->cur, FALSE);
    i_title(app);
    i_status(app);
    return d;
}

static void i_new(App *app)
{
    i_add(app, NULL, "", 0, 0, CS_UTF8);
}

/* the full path of a name given on the command line: as it is, or the current folder's */
static void i_full_path(const char *name, char *path, size_t size)
{
    if (name[0] == '/') {
        snprintf(path, size, "%s", name);
        return;
    }
    {
        char dir[PATH_MAX_];
        size_t n;
        if (getcwd(dir, sizeof(dir)) == NULL)
            dir[0] = '\0';
        n = strlen(dir);
        snprintf(path, size, "%s%s%s", dir, n && dir[n - 1] != '/' ? "/" : "", name);
    }
}

/* ---- each file's encoding, remembered: ~/.config/gemx/NOTEPAD.ENC, "ID<tab>path" lines, the newest first ---- */

#define ENC_KEPT        200

static void i_enc_file(char *out, size_t n)
{
    snprintf(out, n, "%s/.config/gemx/NOTEPAD.ENC", i_home());
}

/* the encoding remembered for path, -1 none */
static int i_enc_remembered(const char *path)
{
    char f[PATH_MAX_], line[PATH_MAX_ + 32];
    int k = -1;
    FILE *in;
    i_enc_file(f, sizeof(f));
    in = fopen(f, "r");
    while (in && k < 0 && fgets(line, sizeof(line), in)) {
        char *tab = strchr(line, '\t'), *nl = strchr(line, '\n');
        if (!tab)
            continue;
        if (nl)
            *nl = '\0';
        *tab = '\0';
        if (!strcmp(tab + 1, path))
            k = charset_of_id(line);
    }
    if (in)
        fclose(in);
    return k;
}

/* path's encoding k remembered, the newest first, ENC_KEPT at most */
static void i_enc_remember(const char *path, int k)
{
    char f[PATH_MAX_], tmp[PATH_MAX_ + 8], line[PATH_MAX_ + 32];
    FILE *in, *out;
    int kept = 1;
    i_enc_file(f, sizeof(f));
    snprintf(tmp, sizeof(tmp), "%s.new", f);
    out = fopen(tmp, "w");
    if (!out)
        return;
    fprintf(out, "%s\t%s\n", charset_id(k), path);
    in = fopen(f, "r");
    while (in && kept < ENC_KEPT && fgets(line, sizeof(line), in)) {
        char *tab = strchr(line, '\t');
        size_t pl = strlen(path);
        if (!tab || (!strncmp(tab + 1, path, pl) && (tab[1 + pl] == '\n' || tab[1 + pl] == '\0')))
            continue;
        fputs(line, out);
        kept++;
    }
    if (in)
        fclose(in);
    if (fclose(out) == 0)
        rename(tmp, f);
}

static void i_open(App *app, const char *name)
{
    char path[PATH_MAX_], msg[PATH_MAX_ + 64];
    FILE *f;
    char *text = NULL;
    long n = 0;
    size_t len = 0;
    int bom = 0, enc;
    i_full_path(name, path, sizeof(path));
    for (uint32_t k = 0; k < app->ndocs; k++)
        if (!strcasecmp(app->docs[k].path, path)) {
            i_show(app, k);
            return;
        }
    f = fopen(path, "rb");
    if (!f) {
        /* a name that is not there yet: a new document of that name, made when it is saved */
        Doc *d = i_add(app, path, "", 0, 0, CS_UTF8);
        i_trace(app, "new %s%ld", path, 0);
        (void)d;
        return;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0) {
        text = malloc((size_t)n + 1);
        if (text)
            len = fread(text, 1, (size_t)n, f);
    }
    fclose(f);
    if (!text) {
        snprintf(msg, sizeof(msg), gui_text(TXT_NOT_READ), path);
        i_message(app, TXT_OPEN, msg);
        return;
    }
    text[len] = '\0';
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        bom = 1;
    /* its encoding: the one remembered for it, else UTF-8 if it is, else its default eight-bit set (D75) */
    enc = i_enc_remembered(path);
    if (enc < 0)
        enc = charset_is_utf8(text + bom * 3, len - (size_t)bom * 3) ? CS_UTF8 : charset_default(path);
    if (enc != CS_UTF8) {
        size_t ulen = 0;
        char *u = charset_decode(enc, text, len, &ulen);
        if (u) {
            free(text);
            text = u;
            len = ulen;
            bom = 0;
        } else {
            enc = CS_UTF8;
        }
    }
    if (i_add(app, path, text + bom * 3, len - (size_t)bom * 3, bom, enc)) {
        i_trace(app, "opened %s, %ld bytes", path, (long)len);
        i_trace(app, "encoding %s", charset_id(enc), 0);
    }
    free(text);
}

static bool_t i_write(App *app, const char *path)
{
    Doc *d = i_doc(app);
    sptr_t len = SCI(SCI_GETLENGTH, 0, 0);
    char *text = malloc((size_t)len + 1);
    FILE *f;
    size_t put = 0;
    bool_t ok;
    char msg[PATH_MAX_ + 64];
    if (!text)
        return FALSE;
    if (!d->path[0] && i_unix_kind(path)) {         /* a new document saved as a script: LF, not CR LF */
        SCI(SCI_CONVERTEOLS, SC_EOL_LF, 0);
        SCI(SCI_SETEOLMODE, SC_EOL_LF, 0);
        len = SCI(SCI_GETLENGTH, 0, 0);
    }
    SCI(SCI_GETTEXT, len + 1, text);
    if (d->enc != CS_UTF8) {                        /* the document's eight-bit set (D75) */
        size_t blen = 0;
        long lost = 0;
        char *bytes = charset_encode(d->enc, text, (size_t)len, &blen, &lost);
        free(text);
        if (!bytes)
            return FALSE;
        if (lost) {                                 /* characters it has not: asked first */
            const char *const names[] = {TXT_SAVE_ANYWAY, TXT_CANCEL};
            char cs[64];
            snprintf(msg, sizeof(msg), gui_text(TXT_CANT_HOLD), lost, i_cs_label(d->enc, 0, cs, sizeof(cs)));
            if (i_ask(app, TXT_SAVE, msg, 2, names) != 0) {
                free(bytes);
                return FALSE;
            }
        }
        text = bytes;
        len = (sptr_t)blen;
    }
    f = fopen(path, "wb");
    if (f) {
        if (d->bom && d->enc == CS_UTF8)
            fwrite("\xEF\xBB\xBF", 1, 3, f);
        put = fwrite(text, 1, (size_t)len, f);
        ok = (fclose(f) == 0 && put == (size_t)len);
    } else {
        ok = FALSE;
    }
    free(text);
    if (!ok) {
        snprintf(msg, sizeof(msg), gui_text(TXT_NOT_WRITTEN), path);
        i_message(app, TXT_SAVE, msg);
        return FALSE;
    }
    if (strcmp(d->path, path)) {
        snprintf(d->path, sizeof(d->path), "%s", path);
        d->lang = i_lang_of(path);
        i_language(app, d->lang);
    }
    i_enc_remember(path, d->enc);
    SCI(SCI_SETSAVEPOINT, 0, 0);
    i_tab_name(app, app->cur, FALSE);
    i_title(app);
    i_status(app);
    i_trace(app, "saved %s, %ld bytes", path, (long)len + (d->bom && d->enc == CS_UTF8 ? 3 : 0));
    i_trace(app, "saved in %s", charset_id(d->enc), 0);
    return TRUE;
}

static bool_t i_save_as(App *app)
{
    Doc *d = i_doc(app);
    const char *dir = NULL, *file = NULL;
    char start[PATH_MAX_];
    if (d->path[0]) {
        char *s;
        snprintf(start, sizeof(start), "%s", d->path);
        s = strrchr(start, '/');
        if (s) {
            *s = '\0';
            dir = start;
            file = s + 1;
        }
    }
    {
        const char_t *path = comwin_save_file(app->window, gui_text(TXT_SAVE_AS), NULL, 0, dir ? dir : i_home(), file);
        if (!path)
            return FALSE;
        return i_write(app, path);
    }
}

static bool_t i_save(App *app)
{
    Doc *d = i_doc(app);
    if (!d->path[0])
        return i_save_as(app);
    return i_write(app, d->path);
}

/* whether document k may go: saved, not changed, or its changes let go */
static bool_t i_may_close(App *app, uint32_t k)
{
    const char *const names[] = {TXT_SAVE, TXT_DONT_SAVE, TXT_CANCEL};
    char text[PATH_MAX_ + 64];
    int r;
    if (!i_modified(app, k))
        return TRUE;
    i_show(app, k);
    snprintf(text, sizeof(text), gui_text(TXT_SAVE_CHANGES), app->docs[k].path[0] ? app->docs[k].path : app->docs[k].name + 1);
    r = i_ask(app, TXT_NOTEPAD, text, 3, names);
    if (r == 0)
        return i_save(app);
    return r == 1;
}

static void i_close(App *app, uint32_t k)
{
    Doc d = app->docs[k];
    if (!i_may_close(app, k))
        return;
    if (app->ndocs == 1) {
        /* the last: a new empty one in its place */
        i_new(app);
        k = 0;
        d = app->docs[0];
    }
    if (k == app->cur)
        i_show(app, k + 1 < app->ndocs ? k + 1 : k - 1);
    SCI(SCI_RELEASEDOCUMENT, 0, d.doc);
    memmove(&app->docs[k], &app->docs[k + 1], (app->ndocs - k - 1) * sizeof(Doc));
    app->ndocs--;
    tabs_del_elem(app->tabs, k);
    if (app->cur > k)
        app->cur--;
    tabs_selected(app->tabs, app->cur);
}

static bool_t i_quit_ok(App *app)
{
    for (uint32_t k = 0; k < app->ndocs; k++)
        if (!i_may_close(app, k))
            return FALSE;
    return TRUE;
}

/* ---- find and replace ------------------------------------------------------------------------------------------ */

static int i_flags(App *app)
{
    return (app->match_case ? SCFIND_MATCHCASE : 0) | (app->whole_word ? SCFIND_WHOLEWORD : 0);
}

/* the next match after the selection, round to the start: selected; FALSE none */
static bool_t i_find_next(App *app)
{
    sptr_t len = SCI(SCI_GETLENGTH, 0, 0), start = SCI(SCI_GETSELECTIONEND, 0, 0), at;
    size_t n = strlen(app->find);
    if (!n)
        return FALSE;
    SCI(SCI_SETSEARCHFLAGS, i_flags(app), 0);
    SCI(SCI_SETTARGETRANGE, start, len);
    at = SCI(SCI_SEARCHINTARGET, n, app->find);
    if (at < 0) {
        SCI(SCI_SETTARGETRANGE, 0, start);
        at = SCI(SCI_SEARCHINTARGET, n, app->find);
    }
    if (at < 0) {
        char text[300];
        snprintf(text, sizeof(text), gui_text(TXT_NOT_THERE), app->find);
        i_message(app, TXT_FIND, text);
        return FALSE;
    }
    SCI(SCI_SETSEL, SCI(SCI_GETTARGETSTART, 0, 0), SCI(SCI_GETTARGETEND, 0, 0));
    SCI(SCI_SCROLLCARET, 0, 0);
    return TRUE;
}

/* the selection, if it is the text looked for, replaced */
static void i_replace_one(App *app)
{
    sptr_t a = SCI(SCI_GETSELECTIONSTART, 0, 0), b = SCI(SCI_GETSELECTIONEND, 0, 0);
    size_t n = strlen(app->find);
    if (b - a == (sptr_t)n && n) {
        SCI(SCI_SETSEARCHFLAGS, i_flags(app), 0);
        SCI(SCI_SETTARGETRANGE, a, b);
        if (SCI(SCI_SEARCHINTARGET, n, app->find) == a) {
            SCI(SCI_REPLACETARGET, strlen(app->repl), app->repl);
            SCI(SCI_SETSEL, a, a + (sptr_t)strlen(app->repl));
        }
    }
}

static long i_replace_all(App *app)
{
    size_t n = strlen(app->find), rn = strlen(app->repl);
    sptr_t pos = 0;
    long count = 0;
    if (!n)
        return 0;
    SCI(SCI_SETSEARCHFLAGS, i_flags(app), 0);
    SCI(SCI_BEGINUNDOACTION, 0, 0);
    for (;;) {
        sptr_t len = SCI(SCI_GETLENGTH, 0, 0);
        SCI(SCI_SETTARGETRANGE, pos, len);
        if (SCI(SCI_SEARCHINTARGET, n, app->find) < 0)
            break;
        SCI(SCI_REPLACETARGET, rn, app->repl);
        pos = SCI(SCI_GETTARGETEND, 0, 0);
        count++;
    }
    SCI(SCI_ENDUNDOACTION, 0, 0);
    return count;
}

/* ---- the menus ------------------------------------------------------------------------------------------------- */

static void i_set_lines(App *app)
{
    int w = 0;
    if (app->lines) {
        char digits[16];
        snprintf(digits, sizeof(digits), "_%ld", (long)SCI(SCI_GETLINECOUNT, 0, 0) * 10);
        w = (int)SCI(SCI_TEXTWIDTH, STYLE_LINENUMBER, digits);
    }
    SCI(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    SCI(SCI_SETMARGINWIDTHN, 0, w);
    menuitem_state(app->m_lines, app->lines ? ekGUI_ON : ekGUI_OFF);
}

#define ACTION(name, body) \
    static void name(App *app, Event *e) \
    { \
        unref(e); \
        body; \
    }

ACTION(i_mNew, i_new(app))
ACTION(i_mSave, i_save(app))
ACTION(i_mSaveAs, i_save_as(app))
ACTION(i_mClose, i_close(app, app->cur))
ACTION(i_mUndo, SCI(SCI_UNDO, 0, 0))
ACTION(i_mRedo, SCI(SCI_REDO, 0, 0))
ACTION(i_mCut, SCI(SCI_CUT, 0, 0))
ACTION(i_mCopy, SCI(SCI_COPY, 0, 0))
ACTION(i_mPaste, SCI(SCI_PASTE, 0, 0))
ACTION(i_mAll, SCI(SCI_SELECTALL, 0, 0))

static void i_mOpen(App *app, Event *e)
{
    const char_t *path;
    Doc *d = i_doc(app);
    char dir[PATH_MAX_] = "";
    snprintf(dir, sizeof(dir), "%s", i_home());
    unref(e);
    if (d->path[0]) {
        char *s;
        snprintf(dir, sizeof(dir), "%s", d->path);
        s = strrchr(dir, '/');
        if (s)
            *s = '\0';
    }
    path = comwin_open_file(app->window, gui_text(TXT_OPEN), NULL, 0, dir, NULL);
    if (path)
        i_open(app, path);
}

static void i_mQuit(App *app, Event *e)
{
    unref(e);
    if (i_quit_ok(app))
        osapp_finish();
}

static void i_mFind(App *app, Event *e)
{
    unref(e);
    if (i_find_dialog(app, FALSE) == 0)
        i_find_next(app);
}

static void i_mFindNext(App *app, Event *e)
{
    unref(e);
    if (app->find[0] || i_find_dialog(app, FALSE) == 0)
        i_find_next(app);
}

static void i_mReplace(App *app, Event *e)
{
    int r;
    unref(e);
    r = i_find_dialog(app, TRUE);
    if (r == 0) {
        i_find_next(app);
    } else if (r == 1) {
        i_replace_one(app);
        i_find_next(app);
    } else if (r == 2) {
        char text[64];
        snprintf(text, sizeof(text), gui_text(TXT_REPLACED), i_replace_all(app));
        i_message(app, TXT_REPLACE, text);
    }
}

static void i_mGoto(App *app, Event *e)
{
    long line;
    unref(e);
    line = i_line_dialog(app);
    if (line > 0) {
        SCI(SCI_ENSUREVISIBLEENFORCEPOLICY, line - 1, 0);
        SCI(SCI_GOTOLINE, line - 1, 0);
    }
}

static void i_mLines(App *app, Event *e)
{
    unref(e);
    app->lines = !app->lines;
    i_set_lines(app);
}

static void i_mWrap(App *app, Event *e)
{
    unref(e);
    app->wrap = !app->wrap;
    SCI(SCI_SETWRAPMODE, app->wrap ? SC_WRAP_WORD : SC_WRAP_NONE, 0);
    menuitem_state(app->m_wrap, app->wrap ? ekGUI_ON : ekGUI_OFF);
}

static void i_mNextDoc(App *app, Event *e)
{
    unref(e);
    i_show(app, (app->cur + 1) % app->ndocs);
}

/* ---- Encoding: Show as, Convert to (as Notepad++'s; the user, 2026-11-22) ---------------------------------- */

static void i_mConvert(App *app, Event *e);

/* the shown document's encoding checked in both lists */
static void i_enc_marks(App *app)
{
    Doc *d = i_doc(app);
    for (int k = 0; k < charset_count() && k < 24; k++) {
        if (app->m_show[k])
            menuitem_state(app->m_show[k], k == d->enc && !(k == CS_UTF8 && d->bom) ? ekGUI_ON : ekGUI_OFF);
        if (app->m_conv[k])
            menuitem_state(app->m_conv[k], k == d->enc && !(k == CS_UTF8 && d->bom) ? ekGUI_ON : ekGUI_OFF);
    }
    if (app->m_conv_bom)
        menuitem_state(app->m_conv_bom, d->enc == CS_UTF8 && d->bom ? ekGUI_ON : ekGUI_OFF);
}

/* the lists' names in the person's language (again when it is chosen again) */
static void i_enc_labels(App *app)
{
    char cs[64];
    for (int k = 0; k < charset_count() && k < 24; k++) {
        i_cs_label(k, 0, cs, sizeof(cs));
        if (app->m_show[k])
            menuitem_text(app->m_show[k], cs);
        if (app->m_conv[k])
            menuitem_text(app->m_conv[k], cs);
    }
    if (app->m_conv_bom)
        menuitem_text(app->m_conv_bom, gui_text(TXT_UTF8_BOM));
}

/* Show as: the file read again, its bytes in another set; the changes not saved lost, asked first */
static void i_mShowAs(App *app, Event *e)
{
    MenuItem *it = event_sender(e, MenuItem);
    Doc *d = i_doc(app);
    int k = -1;
    char cs[64], msg[PATH_MAX_ + 160];
    for (int i = 0; i < charset_count() && i < 24; i++)
        if (app->m_show[i] == it)
            k = i;
    if (k < 0)
        return;
    if (!d->path[0] || access(d->path, R_OK) != 0) {     /* no file yet: the set it will be written in */
        i_mConvert(app, e);
        return;
    }
    if (SCI(SCI_GETMODIFY, 0, 0)) {
        const char *const names[] = {TXT_READ_AGAIN, TXT_CANCEL};
        snprintf(msg, sizeof(msg), gui_text(TXT_SHOW_AS_LOSE), d->path, i_cs_label(k, 0, cs, sizeof(cs)));
        if (i_ask(app, TXT_SHOW_AS, msg, 2, names) != 0) {
            i_enc_marks(app);
            return;
        }
    }
    {
        FILE *f = fopen(d->path, "rb");
        char *raw = NULL, *u;
        long n = -1;
        size_t len = 0, ulen = 0;
        int bom = 0;
        if (f && fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 &&
            (raw = malloc((size_t)n + 1)) != NULL)
            len = fread(raw, 1, (size_t)n, f);
        if (f)
            fclose(f);
        if (!raw) {
            snprintf(msg, sizeof(msg), gui_text(TXT_NOT_READ), d->path);
            i_message(app, TXT_OPEN, msg);
            return;
        }
        if (k == CS_UTF8 && len >= 3 && !memcmp(raw, "\xEF\xBB\xBF", 3))
            bom = 1;
        u = charset_decode(k, raw + bom * 3, len - (size_t)bom * 3, &ulen);
        free(raw);
        if (!u)
            return;
        SCI(SCI_CLEARALL, 0, 0);
        if (ulen)
            SCI(SCI_APPENDTEXT, ulen, u);
        free(u);
        SCI(SCI_EMPTYUNDOBUFFER, 0, 0);
        SCI(SCI_SETSAVEPOINT, 0, 0);
        SCI(SCI_GOTOPOS, 0, 0);
        d->enc = k;
        d->bom = bom;
    }
    i_enc_remember(d->path, k);
    i_tab_name(app, app->cur, FALSE);
    i_status(app);
    i_enc_marks(app);
    i_trace(app, "shown as %s", charset_id(k), 0);
}

/* Convert to: the text kept, written in another set from the next save (characters it has not said first) */
static void i_mConvert(App *app, Event *e)
{
    MenuItem *it = event_sender(e, MenuItem);
    Doc *d = i_doc(app);
    int k = -1, bom = 0;
    for (int i = 0; i < charset_count() && i < 24; i++)
        if (app->m_conv[i] == it || app->m_show[i] == it)
            k = i;
    if (it == app->m_conv_bom)
        k = CS_UTF8, bom = 1;
    if (k < 0)
        return;
    if (k != CS_UTF8) {
        sptr_t len = SCI(SCI_GETLENGTH, 0, 0);
        char *text = malloc((size_t)len + 1), *bytes = NULL;
        size_t blen = 0;
        long lost = 0;
        if (text) {
            SCI(SCI_GETTEXT, len + 1, text);
            bytes = charset_encode(k, text, (size_t)len, &blen, &lost);
            free(text);
            free(bytes);
        }
        if (lost) {
            const char *const names[] = {TXT_CONVERT, TXT_CANCEL};
            char cs[64], msg[160];
            snprintf(msg, sizeof(msg), gui_text(TXT_CANT_HOLD), lost, i_cs_label(k, 0, cs, sizeof(cs)));
            if (i_ask(app, TXT_CONVERT_TO, msg, 2, names) != 0) {
                i_enc_marks(app);
                return;
            }
        }
        i_trace(app, "converting, %s%ld characters it has not", "", lost);
    }
    if (d->enc != k || d->bom != bom) {
        d->enc = k;
        d->bom = bom;
        SCI(SCI_BEGINUNDOACTION, 0, 0);     /* the document changed for its next save: its text the same */
        SCI(SCI_INSERTTEXT, 0, " ");
        SCI(SCI_DELETERANGE, 0, 1);
        SCI(SCI_ENDUNDOACTION, 0, 0);
    }
    i_status(app);
    i_enc_marks(app);
    i_trace(app, "converted to %s", bom ? "UTF-8-BOM" : charset_id(k), 0);
}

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

static void i_sep(Menu *menu)
{
    menu_add_item(menu, menuitem_separator());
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
    Menu *enc = menu_create(), *show = menu_create(), *conv = menu_create();
    i_item(file, TXT_NEW, L(i_mNew), ekKEY_N, CTRL);
    i_item(file, TXT_OPEN_DOTS, L(i_mOpen), ekKEY_O, CTRL);
    i_item(file, TXT_SAVE, L(i_mSave), ekKEY_S, CTRL);
    i_item(file, TXT_SAVE_AS_DOTS, L(i_mSaveAs), ekKEY_UNDEF, 0);
    i_item(file, TXT_CLOSE, L(i_mClose), ekKEY_W, CTRL);
    i_sep(file);
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);

    i_item(edit, TXT_UNDO, L(i_mUndo), ekKEY_Z, CTRL);
    i_item(edit, TXT_REDO, L(i_mRedo), ekKEY_Y, CTRL);
    i_sep(edit);
    i_item(edit, TXT_CUT, L(i_mCut), ekKEY_X, CTRL);
    i_item(edit, TXT_COPY, L(i_mCopy), ekKEY_C, CTRL);
    i_item(edit, TXT_PASTE, L(i_mPaste), ekKEY_V, CTRL);
    i_item(edit, TXT_SELECT_ALL, L(i_mAll), ekKEY_A, CTRL);
    i_sep(edit);
    i_item(edit, TXT_FIND_DOTS, L(i_mFind), ekKEY_F, CTRL);
    i_item(edit, TXT_FIND_NEXT, L(i_mFindNext), ekKEY_F3, 0);
    i_item(edit, TXT_REPLACE_DOTS, L(i_mReplace), ekKEY_H, CTRL);
    i_item(edit, TXT_GOTO_DOTS, L(i_mGoto), ekKEY_G, CTRL);

    app->m_lines = i_item(view, TXT_LINE_NUMBERS, L(i_mLines), ekKEY_UNDEF, 0);
    app->m_wrap = i_item(view, TXT_WORD_WRAP, L(i_mWrap), ekKEY_UNDEF, 0);
    i_sep(view);
    i_item(view, TXT_NEXT_DOC, L(i_mNextDoc), ekKEY_TAB, CTRL);

    /* Encoding: Show as and Convert to, UTF-8, the PC code pages, the Atari sets (charset.c's order) */
    for (int k = 0; k < charset_count() && k < 24; k++) {
        if (k == CS_UTF8 + 1 || (charset_atari(k) && !charset_atari(k - 1))) {
            i_sep(show);
            i_sep(conv);
        }
        app->m_show[k] = i_item(show, "", L(i_mShowAs), ekKEY_UNDEF, 0);
        app->m_conv[k] = i_item(conv, "", L(i_mConvert), ekKEY_UNDEF, 0);
        if (k == CS_UTF8)
            app->m_conv_bom = i_item(conv, "", L(i_mConvert), ekKEY_UNDEF, 0);
    }
    i_enc_labels(app);
    i_menu_title(enc, TXT_SHOW_AS, show);
    i_menu_title(enc, TXT_CONVERT_TO, conv);

    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_EDIT, edit);
    i_menu_title(bar, TXT_VIEW, view);
    i_menu_title(bar, TXT_ENCODING, enc);
    return bar;
}

/* ---- the window ---------------------------------------------------------------------------------------------- */

static void i_OnNotify(void *data, SciView *sci, const SCNotification *scn)
{
    App *app = (App *)data;
    unref(sci);
    switch (scn->nmhdr.code) {
    case SCN_SAVEPOINTREACHED:
        i_tab_name(app, app->cur, FALSE);
        break;
    case SCN_SAVEPOINTLEFT:
        i_tab_name(app, app->cur, TRUE);
        break;
    case SCN_UPDATEUI:
        app->status_due = TRUE;
        break;
    case SCN_MODIFIED:
        if (app->lines && (scn->linesAdded != 0))
            i_set_lines(app);
        break;
    default:
        break;
    }
}

static void i_OnTab(App *app, Event *e)
{
    const EvButton *p = event_params(e, EvButton);
    if (p->index != app->cur)
        i_show(app, p->index);
    sciview_focus(app->sci, app->window);
}

static void i_OnClose(App *app, Event *e)
{
    bool_t *r = event_result(e, bool_t);
    if (i_quit_ok(app)) {
        osapp_finish();
    } else if (r) {
        *r = FALSE;                     /* the window stays */
    }
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 3);
    uint32_t argc = osapp_argc();
    gui_respack(res_notepad_respack);
    i_ui_language();                    /* the person's: LANG's */
    i_APP = app;
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->lines = TRUE;
    app->cur = 0;
    app->tabs = tabs_create(ekGUI_POS_TOP);
    tabs_OnSelect(app->tabs, listener(app, i_OnTab, App));
    app->sci = sciview_create();
    sciview_OnNotify(app->sci, app, i_OnNotify);
    view_size(sciview_view(app->sci), s2df(600, 360));
    app->status = label_create();
    label_text(app->status, "");

    /* Scintilla's first document is the first tab's, or the documents named are -- its tab made before the
     * layout (the NetBSD edition): upstream's GTK tabs are measured when the layout is, and an empty GtkNotebook's height
     * put the first line of text under the tab */
    {
        Doc *d = &app->docs[0];
        d->doc = SCI(SCI_GETDOCPOINTER, 0, 0);
        SCI(SCI_ADDREFDOCUMENT, 0, d->doc);
        d->number = ++app->untitled;
        snprintf(d->name, sizeof(d->name), gui_text(TXT_UNTITLED), (unsigned)d->number);
        d->lang = "null";
        tabs_add_elem(app->tabs, d->name, NULL);
        app->ndocs = 1;
        SCI(SCI_SETEOLMODE, SC_EOL_LF, 0);
        i_language(app, d->lang);
    }


    layout_tabs(main, app->tabs, 0, 0);
    layout_view(main, sciview_view(app->sci), 0, 1);
    layout_label(main, app->status, 0, 2);
    layout_halign(main, 0, 2, ekJUSTIFY);       /* the window's width: it starts empty, its natural width 0 */
    layout_vmargin(main, 1, 3);
    layout_hexpand(main, 0);
    layout_vexpand(main, 1);
    layout_margin4(main, 2, 4, 3, 4);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, TXT_NOTEPAD);
    window_origin(app->window, v2df(40, 50));
    window_OnClose(app->window, listener(app, i_OnClose, App));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_enc_marks(app);

    /* the editor: Scintilla's, UTF-8, no context menu (GEM has none), the caret's line marked */
    SCI(SCI_USEPOPUP, SC_POPUP_NEVER, 0);
    SCI(SCI_SETCODEPAGE, SC_CP_UTF8, 0);
    SCI(SCI_SETBUFFEREDDRAW, 0, 0);
    SCI(SCI_SETCARETLINEVISIBLE, 1, 0);
    SCI(SCI_SETCARETLINEBACK, RGB(0xF4, 0xF4, 0xFF), 0);
    SCI(SCI_SETTABWIDTH, 4, 0);
    SCI(SCI_SETMARGINWIDTHN, 1, 0);
    SCI(SCI_SETMARGINLEFT, 0, 4);

    for (uint32_t k = 1; k < argc; k++) {
        char arg[PATH_MAX_];
        osapp_argv(k, arg, sizeof(arg));
        if (arg[0])
            i_open(app, arg);
    }
    if (app->ndocs > 1 && app->cur > 0 && !app->docs[0].path[0]) {
        /* the untitled first tab, left empty, gives way to the documents named: not shown, its last
         * reference ours */
        SCI(SCI_RELEASEDOCUMENT, 0, app->docs[0].doc);
        memmove(&app->docs[0], &app->docs[1], (app->ndocs - 1) * sizeof(Doc));
        app->ndocs--;
        tabs_del_elem(app->tabs, 0);
        app->untitled = 0;
        app->cur--;
        tabs_selected(app->tabs, app->cur);
    }
    i_set_lines(app);
    app->lang_mark = gui_text(TXT_NOTEPAD);
    window_show(app->window);
    sciview_focus(app->sci, app->window);
    i_trace(app, "ready, %s%ld documents", "", (long)app->ndocs);
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    unref(ctime);
    sciview_tick(app->sci);
    if (gui_text(TXT_NOTEPAD) != app->lang_mark) {
        /* the language chosen again: what is written here of its words */
        app->lang_mark = gui_text(TXT_NOTEPAD);
        for (uint32_t k = 0; k < app->ndocs; k++)
            i_tab_name(app, k, i_modified(app, k));
        i_title(app);
        i_enc_labels(app);
        app->status_due = TRUE;
    }
    if (app->status_due)
        i_status(app);
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended%s", "", 0);
    for (uint32_t k = 0; k < a->ndocs; k++)
        sciview_send(a->sci, SCI_RELEASEDOCUMENT, 0, a->docs[k].doc);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
