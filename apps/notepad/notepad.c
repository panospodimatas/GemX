/*
 * notepad.c - NOTEPAD.PRG, GemX's text editor: Scintilla in an AESXCL form (X22: AES-X's components)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 *     NOTEPAD [file ...]
 *
 * One window: a tab for each document (a TTabControl) around Scintilla's editor (one view, each document
 * Scintilla's own, SCI_SETDOCPOINTER; ScintillaOT.cxx draws it in a TPaintBox), a status line under it (line,
 * column, encoding, line ends, language).  The Desktop hands it a document's path; each one named is opened in a
 * tab.  Text is UTF-8 (D20); a file that is not is read in its default eight-bit set -- in ~/Atari the Atari
 * programs' (ATARICP), elsewhere GemX's PC code page (CODEPAGE; D33) -- and written back in it.  As Notepad++ (the
 * user, 2026-11-22): Encoding > Show as reads the file again in another set, Encoding > Convert to keeps the text
 * and writes it in another set from the next save (characters the set has not said first); the set is on the
 * status line and remembered for the file (~/.config/gemx/NOTEPAD.ENC, charset.c's sets).  A byte order mark is
 * kept; the line ends are the file's (LF for a new one).  The language -- the colours -- is the name's: C and C++,
 * Markdown, Python, makefiles, INI files, shell and batch scripts, patches, assembler (Lexilla's lexers,
 * otlex.cxx).
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New ^N, Open... ^O, Save ^S, Save as..., Close ^W, Quit ^Q
 *   Edit: Undo ^Z, Redo ^Y, Cut ^X, Copy ^C, Paste ^V, Select all ^A,
 *         Find... ^F, Find next F3, Replace... ^H, Go to line... ^G
 *   View: Line numbers, Word wrap; Next document ^Tab (the tabs)
 *   Encoding: Show as (UTF-8, the PC code pages, the Atari sets; the document's checked), Convert to (the
 *         same, and UTF-8 with BOM)
 * The editor's own keys are Scintilla's (arrows, Home, End, Page Up and Down, with Shift to select and Ctrl for
 * words; Backspace, Delete, Tab, Shift+Tab ...), given it by the form (KeyPreview) before the menus' shortcuts.
 *
 * Its words are its pack in the bundle (lang/strings.msg, the English, and lang/po/LL.po), in the person's
 * language; chosen again in Settings (AP_LANG), the menus, the title, the tabs and the status line change at once
 * (AESXCL's OnLanguageChange).  The editor's colours are the AES's theme's (look: its windows' ink on their
 * ground, a dark one's too), chosen again in Settings (AP_THEME) as the forms are drawn again in it.
 *
 * With AXTRACE in the environment (the gates', tests/qemu) it says on its standard output what it
 * opened and saved ("NOTEPAD: ...").
 */
#include <aesxcl.h>
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "look.h"
#include "otplat.h"
#include "otlex.h"
#include "charset.h"
#include "SciLexer.h"

#define DOCS_MAX    32
#define PATH_MAX_   512
#define TICK_MS     50
#define ENC_MAX     24

typedef struct _doc_t {
    sptr_t doc;                         /* Scintilla's document */
    char path[PATH_MAX_];               /* "" untitled */
    char name[64];                      /* the tab's */
    unsigned number;                    /* untitled: its number */
    const char *lang;                   /* Lexilla's lexer, "null" none */
    int bom;                            /* the file had a byte order mark */
    int enc;                            /* its encoding: charset.c's, CS_UTF8 or an eight-bit set */
    sptr_t pos, anchor, top;            /* where the editor was, while another is shown */
} Doc;

/* a menu item and its word (relabel) */
typedef struct _word_t {
    AxControl *c;
    const char *id;
} Word;

static struct {
    AxControl *form, *tabs, *status, *timer, *open_dlg, *save_dlg;
    SciView *sci;
    AxControl *m_lines, *m_wrap;
    AxControl *m_show[ENC_MAX], *m_conv[ENC_MAX], *m_conv_bom;     /* Encoding's: Show as, Convert to */
    Word words[64];
    int nwords;
    Doc docs[DOCS_MAX];
    int ndocs, cur;
    unsigned untitled;
    int lines, wrap, trace, status_due;
    unsigned shift;                     /* the last key's shift state (OnKeyDown's, for OnKeyPress) */
    char find[256], repl[256];
    int match_case, whole_word;
    struct palette {                    /* the editor's colours (Scintilla's RGB), the theme's: i_palette */
        int ground, ink, margin, margin_ink, caret_line, selection;
        int comment, keyword, string, number, preproc, op, link, deleted, added;
    } pal;
} app;

static const char *T(const char *id)
{
    return ax_tr(id);
}

static sptr_t i_sci(unsigned int msg, uptr_t w, sptr_t l)
{
    return sciview_send(app.sci, msg, w, l);
}

#define SCI(m, w, l) i_sci((m), (uptr_t)(w), (sptr_t)(l))

static void i_trace(const char *fmt, const char *a, long n)
{
    if (app.trace) {
        printf("NOTEPAD: ");
        printf(fmt, a, n);
        printf("\n");
        fflush(stdout);
    }
}

/* the person's folder, $HOME (/home/<name>) */
static const char *i_home(void)
{
    const char *h = getenv("HOME");
    return h && h[0] == '/' ? h : "/";
}

/* the bundle's word pack: lang beside the program */
static void i_words(void)
{
    char exe[PATH_MAX], dir[PATH_MAX + 8];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    char *sl;
    if (n <= 0)
        return;
    exe[n] = 0;
    sl = strrchr(exe, '/');
    if (sl)
        *sl = 0;
    snprintf(dir, sizeof(dir), "%s/lang", exe);
    ax_lang_load(dir);
}

/* ---- dialogs: modal forms, their buttons' ModalResult 100 + their index -------------------------------------- */

#define MR0 100

static AxControl *i_dialog(const char *name, const char *title)
{
    AxControl *f = ax_create(AX_FORM, NULL, name);
    ax_set_caption(f, title);
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_form_position(f, AX_POMAINFORMCENTER);
    return f;
}

static AxControl *i_label(AxControl *parent, const char *name, const char *text, int x, int y, int w)
{
    AxControl *l = ax_create(AX_LABEL, parent, name);
    ax_set_caption(l, text);
    ax_set_bounds(l, x, y, w, 20);
    return l;
}

/* a row of buttons (ids: their words), right-aligned to right at y; the first the default, Cancel's Escape's;
 * their width: the row's */
static int i_buttons(AxControl *f, int n, const char *const *ids, int right, int y)
{
    int w[8], total = 0, x;
    for (int i = 0; i < n && i < 8; i++) {
        w[i] = ax_canvas_text_width(T(ids[i])) + 28;
        if (w[i] < 84)
            w[i] = 84;
        total += w[i] + (i ? 8 : 0);
    }
    x = right - total;
    for (int i = 0; i < n && i < 8; i++) {
        char name[32];
        AxControl *b;
        snprintf(name, sizeof(name), "Button%d", i + 1);
        b = ax_create(AX_BUTTON, f, name);
        ax_set_caption(b, T(ids[i]));
        ax_set_bounds(b, x, y, w[i], 28);
        ax_set_modal_result(b, MR0 + i);
        if (i == 0)
            ax_set_default(b, 1);
        if (!strcmp(ids[i], "TXT_CANCEL") || n == 1)
            ax_set_cancel(b, 1);
        x += w[i] + 8;
    }
    return total;
}

/* the dialog shown until a button closes it: the button's index, -1 none (its closer) */
static int i_run(AxControl *f)
{
    int r = ax_show_modal(f);
    return r >= MR0 ? r - MR0 : -1;
}

/* a question: the index of the button pressed, -1 none */
static int i_ask(const char *title, const char *text, int n, const char *const *ids)
{
    AxControl *f = i_dialog("AskForm", T(title));
    AxControl *l = i_label(f, "Text", text, 14, 14, 340);
    int h, r;
    ax_set_word_wrap(l, 1);
    ax_set_auto_size(l, 1);
    h = ax_height(l);
    if (h < 20)
        h = 20;
    i_buttons(f, n, ids, 354, 14 + h + 16);
    ax_set_client_size(f, 368, 14 + h + 16 + 28 + 14);
    r = i_run(f);
    ax_free(f);
    return r;
}

static void i_message(const char *title, const char *text)
{
    const char *const ok[] = {"TXT_OK"};
    i_ask(title, text, 1, ok);
}

/* Find (one field), Replace (two): 0 find next, 1 replace, 2 replace all, -1 cancelled */
static int i_find_dialog(int replace)
{
    const char *const fnames[] = {"TXT_FIND_NEXT", "TXT_CANCEL"};
    const char *const rnames[] = {"TXT_FIND_NEXT", "TXT_REPLACE", "TXT_REPLACE_ALL", "TXT_CANCEL"};
    int n = replace ? 4 : 2, y = 14, r;
    AxControl *f = i_dialog(replace ? "ReplaceForm" : "FindForm", T(replace ? "TXT_REPLACE" : "TXT_FIND"));
    AxControl *find, *repl = NULL, *mcase, *word, *l;
    l = i_label(f, "FindLabel", T("TXT_FIND_LABEL"), 14, y + 3, 110);
    find = ax_create(AX_EDIT, f, "FindText");
    ax_set_bounds(find, 130, y, 300, 24);
    ax_set_text(find, app.find);
    ax_set_focus_control(l, find);
    y += 32;
    if (replace) {
        l = i_label(f, "ReplaceLabel", T("TXT_REPLACE_WITH"), 14, y + 3, 110);
        repl = ax_create(AX_EDIT, f, "ReplaceText");
        ax_set_bounds(repl, 130, y, 300, 24);
        ax_set_text(repl, app.repl);
        ax_set_focus_control(l, repl);
        y += 32;
    }
    mcase = ax_create(AX_CHECKBOX, f, "MatchCase");
    ax_set_caption(mcase, T("TXT_MATCH_CASE"));
    ax_set_bounds(mcase, 14, y, 200, 22);
    ax_set_checked(mcase, app.match_case);
    word = ax_create(AX_CHECKBOX, f, "WholeWords");
    ax_set_caption(word, T("TXT_WHOLE_WORDS"));
    ax_set_bounds(word, 224, y, 200, 22);
    ax_set_checked(word, app.whole_word);
    y += 36;
    i_buttons(f, n, replace ? rnames : fnames, 430, y);
    ax_set_client_size(f, 444, y + 28 + 14);
    ax_set_focus(find);
    r = i_run(f);
    if (r == n - 1)
        r = -1;                         /* Cancel */
    if (r >= 0) {
        snprintf(app.find, sizeof(app.find), "%s", ax_text(find));
        if (repl)
            snprintf(app.repl, sizeof(app.repl), "%s", ax_text(repl));
        app.match_case = ax_checked(mcase);
        app.whole_word = ax_checked(word);
    }
    ax_free(f);
    return r;
}

/* Go to line: the line (1 ...), 0 cancelled */
static long i_line_dialog(void)
{
    const char *const names[] = {"TXT_GO", "TXT_CANCEL"};
    char text[32], prompt[64];
    long line = 0;
    AxControl *f = i_dialog("GotoForm", T("TXT_GOTO")), *edit, *l;
    snprintf(text, sizeof(text), "%ld", (long)SCI(SCI_LINEFROMPOSITION, SCI(SCI_GETCURRENTPOS, 0, 0), 0) + 1);
    snprintf(prompt, sizeof(prompt), T("TXT_LINE_PROMPT"), (long)SCI(SCI_GETLINECOUNT, 0, 0));
    l = i_label(f, "LineLabel", prompt, 14, 17, 170);
    edit = ax_create(AX_EDIT, f, "Line");
    ax_set_bounds(edit, 190, 14, 90, 24);
    ax_set_text(edit, text);
    ax_set_focus_control(l, edit);
    i_buttons(f, 2, names, 280, 54);
    ax_set_client_size(f, 294, 54 + 28 + 14);
    ax_set_focus(edit);
    if (i_run(f) == 0)
        line = strtol(ax_text(edit), NULL, 10);
    ax_free(f);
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
 * saved as one is given LF */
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
    return T("TXT_TEXT");
}

#define RGB(r, g, b) ((r) | ((g) << 8) | ((b) << 16))

static void i_style(int style, int fore, int bold, int italic)
{
    SCI(SCI_STYLESETFORE, style, fore);
    SCI(SCI_STYLESETBOLD, style, bold);
    SCI(SCI_STYLESETITALIC, style, italic);
}

static struct theme_rgba i_mix(struct theme_rgba a, struct theme_rgba b, int per_mille)
{
    struct theme_rgba c = a;
    c.r = (unsigned char)((a.r * (1000 - per_mille) + b.r * per_mille + 500) / 1000);
    c.g = (unsigned char)((a.g * (1000 - per_mille) + b.g * per_mille + 500) / 1000);
    c.b = (unsigned char)((a.b * (1000 - per_mille) + b.b * per_mille + 500) / 1000);
    return c;
}

static int i_lum(struct theme_rgba c)              /* its lightness, 0-255 (Rec. 709's weights) */
{
    return (2126 * c.r + 7152 * c.g + 722 * c.b) / 10000;
}

/* a moved toward b until its lightness is d from a's, but no further than most (per mille) of the way: a band on
 * a ground, as plain on a light ground as on a dark one, and still a tint of b where b is as light as a */
static struct theme_rgba i_toward(struct theme_rgba a, struct theme_rgba b, int d, int most)
{
    const int gap = abs(i_lum(a) - i_lum(b));
    const int f = gap > d ? d * 1000 / gap : 1000;
    return i_mix(a, b, f < most ? f : most);
}

static int i_rgb(struct theme_rgba c)
{
    return RGB(c.r, c.g, c.b);
}

/* the editor's colours, the AES's theme's (look): its windows' ground and ink; the line numbers a band of the
 * ground toward the ink; the caret's line a faint band toward the accent (the ink's, where the accent is the
 * ground's own), the selection a plainer one toward the theme's selection; the languages' colours a set for a
 * light ground and one for a dark.  In the light themes (tos4, platinum) these are what Notepad always drew:
 * black on white, the numbers #606060 on #E8E8E8, the selection #C0C0C0 */
static void i_palette(struct palette *p)
{
    const struct theme *t = look();
    const struct theme_rgba ground = t->color[TC_WINDOW], ink = t->color[TC_INK];
    struct theme_rgba accent = t->color[TC_ACCENT];
    const int dark = i_lum(ground) < 128;
    if (abs(i_lum(accent) - i_lum(ground)) < 24)
        accent = ink;
    memset(p, 0, sizeof(*p));
    p->ground = i_rgb(ground);
    p->ink = i_rgb(ink);
    p->margin = i_rgb(i_mix(ground, ink, dark ? 120 : 90));
    p->margin_ink = i_rgb(i_mix(ground, ink, 625));
    p->caret_line = i_rgb(i_toward(ground, accent, dark ? 18 : 11, dark ? 100 : 120));
    p->selection = i_rgb(i_toward(ground, t->color[TC_SELECTION], dark ? 56 : 63, dark ? 450 : 1000));
    p->op = i_rgb(i_mix(ink, ground, 250));
    if (!dark) {
        p->comment = RGB(0x00, 0x80, 0x00), p->keyword = RGB(0x00, 0x00, 0xC0), p->string = RGB(0xA0, 0x20, 0x00);
        p->number = RGB(0x80, 0x00, 0x80), p->preproc = RGB(0x80, 0x60, 0x00), p->link = RGB(0x00, 0x60, 0xA0);
        p->deleted = RGB(0xC0, 0x00, 0x00), p->added = RGB(0x00, 0x80, 0x00);
    } else {                            /* lighter, softer: as readable on a dark ground */
        p->comment = RGB(0x6A, 0x99, 0x55), p->keyword = RGB(0x56, 0x9C, 0xD6), p->string = RGB(0xCE, 0x91, 0x78);
        p->number = RGB(0xC5, 0x86, 0xC0), p->preproc = RGB(0xD7, 0xBA, 0x7D), p->link = RGB(0x4F, 0xC1, 0xFF);
        p->deleted = RGB(0xF4, 0x6C, 0x6C), p->added = RGB(0x89, 0xD1, 0x85);
    }
}

/* the view's styles: the default (Fira Code, 10 points, the theme's ink on its ground), the line numbers', the
 * caret's and the selection's, the language's (app.pal: i_palette) */
static void i_language(const char *lang)
{
    const struct palette *p = &app.pal;
    const int comment = p->comment, keyword = p->keyword, string = p->string;
    const int number = p->number, preproc = p->preproc, op = p->op;
    void *lexer = otlex_create(lang);
    SCI(SCI_SETILEXER, 0, lexer);
    SCI(SCI_STYLESETFONT, STYLE_DEFAULT, "Fira Code");
    SCI(SCI_STYLESETSIZE, STYLE_DEFAULT, 10);
    SCI(SCI_STYLESETFORE, STYLE_DEFAULT, p->ink);
    SCI(SCI_STYLESETBACK, STYLE_DEFAULT, p->ground);
    SCI(SCI_STYLECLEARALL, 0, 0);
    SCI(SCI_STYLESETFORE, STYLE_LINENUMBER, p->margin_ink);
    SCI(SCI_STYLESETBACK, STYLE_LINENUMBER, p->margin);
    SCI(SCI_SETCARETFORE, p->ink, 0);
    SCI(SCI_SETCARETLINEBACK, p->caret_line, 0);
    SCI(SCI_SETELEMENTCOLOUR, SC_ELEMENT_SELECTION_BACK, p->selection | 0xFF000000u);
    if (!strcmp(lang, "cpp")) {
        SCI(SCI_SETKEYWORDS, 0, i_C_WORDS);
        i_style(SCE_C_COMMENT, comment, 0, 0);
        i_style(SCE_C_COMMENTLINE, comment, 0, 0);
        i_style(SCE_C_COMMENTDOC, comment, 0, 0);
        i_style(SCE_C_COMMENTLINEDOC, comment, 0, 0);
        i_style(SCE_C_NUMBER, number, 0, 0);
        i_style(SCE_C_WORD, keyword, 1, 0);
        i_style(SCE_C_STRING, string, 0, 0);
        i_style(SCE_C_CHARACTER, string, 0, 0);
        i_style(SCE_C_PREPROCESSOR, preproc, 0, 0);
        i_style(SCE_C_OPERATOR, op, 0, 0);
        i_style(SCE_C_STRINGEOL, string, 0, 1);
    } else if (!strcmp(lang, "markdown")) {
        for (int s = SCE_MARKDOWN_HEADER1; s <= SCE_MARKDOWN_HEADER6; s++)
            i_style(s, keyword, 1, 0);
        i_style(SCE_MARKDOWN_STRONG1, p->ink, 1, 0);
        i_style(SCE_MARKDOWN_STRONG2, p->ink, 1, 0);
        i_style(SCE_MARKDOWN_EM1, p->ink, 0, 1);
        i_style(SCE_MARKDOWN_EM2, p->ink, 0, 1);
        i_style(SCE_MARKDOWN_ULIST_ITEM, preproc, 1, 0);
        i_style(SCE_MARKDOWN_OLIST_ITEM, preproc, 1, 0);
        i_style(SCE_MARKDOWN_BLOCKQUOTE, comment, 0, 1);
        i_style(SCE_MARKDOWN_CODE, string, 0, 0);
        i_style(SCE_MARKDOWN_CODE2, string, 0, 0);
        i_style(SCE_MARKDOWN_CODEBK, string, 0, 0);
        i_style(SCE_MARKDOWN_LINK, p->link, 0, 0);
        i_style(SCE_MARKDOWN_HRULE, op, 1, 0);
    } else if (!strcmp(lang, "python")) {
        SCI(SCI_SETKEYWORDS, 0, i_PY_WORDS);
        i_style(SCE_P_COMMENTLINE, comment, 0, 0);
        i_style(SCE_P_COMMENTBLOCK, comment, 0, 0);
        i_style(SCE_P_NUMBER, number, 0, 0);
        i_style(SCE_P_STRING, string, 0, 0);
        i_style(SCE_P_CHARACTER, string, 0, 0);
        i_style(SCE_P_TRIPLE, string, 0, 0);
        i_style(SCE_P_TRIPLEDOUBLE, string, 0, 0);
        i_style(SCE_P_FSTRING, string, 0, 0);
        i_style(SCE_P_WORD, keyword, 1, 0);
        i_style(SCE_P_CLASSNAME, preproc, 1, 0);
        i_style(SCE_P_DEFNAME, preproc, 1, 0);
        i_style(SCE_P_OPERATOR, op, 0, 0);
        i_style(SCE_P_DECORATOR, preproc, 0, 0);
    } else if (!strcmp(lang, "makefile")) {
        i_style(SCE_MAKE_COMMENT, comment, 0, 0);
        i_style(SCE_MAKE_PREPROCESSOR, preproc, 0, 0);
        i_style(SCE_MAKE_IDENTIFIER, number, 0, 0);
        i_style(SCE_MAKE_OPERATOR, op, 0, 0);
        i_style(SCE_MAKE_TARGET, keyword, 1, 0);
    } else if (!strcmp(lang, "props")) {
        i_style(SCE_PROPS_COMMENT, comment, 0, 0);
        i_style(SCE_PROPS_SECTION, keyword, 1, 0);
        i_style(SCE_PROPS_ASSIGNMENT, op, 0, 0);
        i_style(SCE_PROPS_DEFVAL, number, 0, 0);
        i_style(SCE_PROPS_KEY, preproc, 0, 0);
    } else if (!strcmp(lang, "bash")) {
        SCI(SCI_SETKEYWORDS, 0, "if then else elif fi case esac for while until do done in function return "
                                "break continue local export readonly shift exit echo set unset");
        i_style(SCE_SH_COMMENTLINE, comment, 0, 0);
        i_style(SCE_SH_NUMBER, number, 0, 0);
        i_style(SCE_SH_WORD, keyword, 1, 0);
        i_style(SCE_SH_STRING, string, 0, 0);
        i_style(SCE_SH_CHARACTER, string, 0, 0);
        i_style(SCE_SH_OPERATOR, op, 0, 0);
        i_style(SCE_SH_SCALAR, preproc, 0, 0);
        i_style(SCE_SH_PARAM, preproc, 0, 0);
    } else if (!strcmp(lang, "batch")) {
        SCI(SCI_SETKEYWORDS, 0, "rem set if else exist errorlevel for in do goto call echo off on not "
                                "setlocal endlocal shift pause cd md rd del copy move type exit");
        i_style(SCE_BAT_COMMENT, comment, 0, 0);
        i_style(SCE_BAT_WORD, keyword, 1, 0);
        i_style(SCE_BAT_LABEL, preproc, 1, 0);
        i_style(SCE_BAT_HIDE, op, 0, 0);
        i_style(SCE_BAT_IDENTIFIER, number, 0, 0);
        i_style(SCE_BAT_OPERATOR, op, 0, 0);
    } else if (!strcmp(lang, "diff")) {
        i_style(SCE_DIFF_COMMENT, comment, 0, 0);
        i_style(SCE_DIFF_COMMAND, keyword, 1, 0);
        i_style(SCE_DIFF_HEADER, preproc, 1, 0);
        i_style(SCE_DIFF_POSITION, number, 0, 0);
        i_style(SCE_DIFF_DELETED, p->deleted, 0, 0);
        i_style(SCE_DIFF_ADDED, p->added, 0, 0);
    } else if (!strcmp(lang, "as")) {
        i_style(SCE_ASM_COMMENT, comment, 0, 0);
        i_style(SCE_ASM_COMMENTBLOCK, comment, 0, 0);
        i_style(SCE_ASM_NUMBER, number, 0, 0);
        i_style(SCE_ASM_STRING, string, 0, 0);
        i_style(SCE_ASM_CHARACTER, string, 0, 0);
        i_style(SCE_ASM_DIRECTIVE, preproc, 0, 0);
        i_style(SCE_ASM_OPERATOR, op, 0, 0);
    }
    SCI(SCI_COLOURISE, 0, -1);
}

/* ---- the documents ------------------------------------------------------------------------------------------- */

static Doc *i_doc(void)
{
    return &app.docs[app.cur];
}

static int i_modified(int k)
{
    if (k == app.cur)
        return SCI(SCI_GETMODIFY, 0, 0) != 0;
    /* another document: Scintilla's answer is the shown one's -- each document's own save point is kept in its
     * tab's name */
    return app.docs[k].name[0] == '*';
}

static void i_tab_name(int k, int modified)
{
    Doc *d = &app.docs[k];
    const char *base = d->path[0] ? strrchr(d->path, '/') : NULL;
    char name[64], untitled[64];
    if (d->path[0]) {
        base = base ? base + 1 : d->path;
    } else {
        snprintf(untitled, sizeof(untitled), T("TXT_UNTITLED"), d->number);
        base = untitled;
    }
    const char *shown = ax_item(app.tabs, k);
    snprintf(name, sizeof(name), "%s%s", modified ? "*" : "", base);
    if (strcmp(name, d->name) || !shown || strcmp(shown, name)) {
        snprintf(d->name, sizeof(d->name), "%s", name);
        ax_set_item(app.tabs, k, d->name);
    }
}

static void i_title(void)
{
    Doc *d = i_doc();
    char title[PATH_MAX_ + 32];
    snprintf(title, sizeof(title), T("TXT_TITLE"), d->path[0] ? d->path : (d->name[0] == '*' ? d->name + 1 : d->name));
    ax_set_caption(app.form, title);
}

/* an encoding's name in the person's language: "UTF-8", "PC 737, Greek", "Atari GR, Greek", "Atari ST" */
static const char *i_cs_label(int k, int bom, char *out, size_t n)
{
    static const char *const region[] = { NULL, "TXT_CS_WESTERN", "TXT_CS_US", "TXT_CS_GREEK", "TXT_CS_RUSSIAN",
                                          "TXT_CS_CENTRAL", "TXT_CS_TURKISH", "TXT_CS_ARABIC", "TXT_CS_LATIN2",
                                          "TXT_CS_BALTIC", "TXT_CS_SOUTH", "TXT_CS_CYRILLIC", "TXT_CS_ICELANDIC",
                                          "TXT_CS_HEBREW", "TXT_CS_UKRAINIAN", "TXT_CS_BELARUSIAN" };
    int r = charset_region(k);
    if (k == CS_UTF8)
        snprintf(out, n, "%s", T(bom ? "TXT_UTF8_BOM" : "TXT_UTF8"));
    else if (charset_pc(k))
        snprintf(out, n, T("TXT_CS_PC"), charset_pc(k), T(region[r]));
    else if (r)
        snprintf(out, n, T("TXT_CS_ATARI"), charset_atari(k), T(region[r]));
    else
        snprintf(out, n, "Atari %s", charset_atari(k));
    return out;
}

static void i_status(void)
{
    Doc *d = i_doc();
    char cs[64], text[160];
    sptr_t pos = SCI(SCI_GETCURRENTPOS, 0, 0);
    sptr_t line = SCI(SCI_LINEFROMPOSITION, pos, 0);
    sptr_t col = SCI(SCI_GETCOLUMN, pos, 0);
    int eol = (int)SCI(SCI_GETEOLMODE, 0, 0);
    snprintf(text, sizeof(text), T("TXT_STATUS"), (long)line + 1, (long)col + 1,
             i_cs_label(d->enc, d->bom, cs, sizeof(cs)),
             eol == SC_EOL_CRLF ? "CR LF" : eol == SC_EOL_CR ? "CR" : "LF", i_lang_name(d->lang));
    const char *shown = ax_panel_text(app.status, 0);
    if (!shown || strcmp(shown, text))
        ax_set_panel_text(app.status, 0, text);
    app.status_due = 0;
}

static void i_enc_marks(void);

/* the editor shows document k */
static void i_show(int k)
{
    Doc *d;
    if (k < 0 || k >= app.ndocs)
        return;
    if (k != app.cur && app.cur < app.ndocs) {
        Doc *o = i_doc();
        o->pos = SCI(SCI_GETCURRENTPOS, 0, 0);
        o->anchor = SCI(SCI_GETANCHOR, 0, 0);
        o->top = SCI(SCI_GETFIRSTVISIBLELINE, 0, 0);
        i_tab_name(app.cur, SCI(SCI_GETMODIFY, 0, 0) != 0);
    }
    app.cur = k;
    d = i_doc();
    SCI(SCI_SETDOCPOINTER, 0, d->doc);
    i_language(d->lang);
    SCI(SCI_SETSEL, d->anchor, d->pos);
    SCI(SCI_SETFIRSTVISIBLELINE, d->top, 0);
    if (ax_tab_index(app.tabs) != k)
        ax_set_tab_index(app.tabs, k);
    i_title();
    i_status();
    i_enc_marks();
}

/* a new document, its text (UTF-8) len bytes, shown; its file's encoding enc */
static Doc *i_add(const char *path, const char *text, size_t len, int bom, int enc)
{
    Doc *d;
    int eol = SC_EOL_LF;                /* a file without one line end yet: LF */
    if (app.ndocs >= DOCS_MAX)
        return NULL;
    d = &app.docs[app.ndocs];
    memset(d, 0, sizeof(*d));
    d->doc = SCI(SCI_CREATEDOCUMENT, len + 1024, SC_DOCUMENTOPTION_DEFAULT);
    snprintf(d->path, sizeof(d->path), "%s", path ? path : "");
    if (!path)
        d->number = ++app.untitled;     /* its name i_tab_name's */
    d->lang = path ? i_lang_of(path) : "null";
    d->bom = bom;
    d->enc = enc;
    ax_items_add(app.tabs, "");
    app.ndocs++;
    i_show(app.ndocs - 1);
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
    i_tab_name(app.cur, 0);
    i_title();
    i_status();
    return d;
}

static void i_new(void)
{
    i_add(NULL, "", 0, 0, CS_UTF8);
}

/* the full path of a name given on the command line: as it is, or the current folder's */
static void i_full_path(const char *name, char *path, size_t size)
{
    char dir[PATH_MAX_];
    size_t n;
    if (name[0] == '/') {
        snprintf(path, size, "%s", name);
        return;
    }
    if (getcwd(dir, sizeof(dir)) == NULL)
        dir[0] = '\0';
    n = strlen(dir);
    snprintf(path, size, "%s%s%s", dir, n && dir[n - 1] != '/' ? "/" : "", name);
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

static void i_open(const char *name)
{
    char path[PATH_MAX_], msg[PATH_MAX_ + 64];
    FILE *f;
    char *text = NULL;
    long n = 0;
    size_t len = 0;
    int bom = 0, enc;
    i_full_path(name, path, sizeof(path));
    for (int k = 0; k < app.ndocs; k++)
        if (!strcasecmp(app.docs[k].path, path)) {
            i_show(k);
            return;
        }
    f = fopen(path, "rb");
    if (!f) {
        /* a name that is not there yet: a new document of that name, made when it is saved */
        i_add(path, "", 0, 0, CS_UTF8);
        i_trace("new %s%ld", path, 0);
        return;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0) {
        text = malloc((size_t)n + 1);
        if (text)
            len = fread(text, 1, (size_t)n, f);
    }
    fclose(f);
    if (!text) {
        snprintf(msg, sizeof(msg), T("TXT_NOT_READ"), path);
        i_message("TXT_OPEN", msg);
        return;
    }
    text[len] = '\0';
    if (len >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        bom = 1;
    /* its encoding: the one remembered for it, else UTF-8 if it is, else its default eight-bit set (D33) */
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
    if (i_add(path, text + bom * 3, len - (size_t)bom * 3, bom, enc)) {
        i_trace("opened %s, %ld bytes", path, (long)len);
        i_trace("encoding %s", charset_id(enc), 0);
    }
    free(text);
}

static int i_write(const char *path)
{
    Doc *d = i_doc();
    sptr_t len = SCI(SCI_GETLENGTH, 0, 0);
    char *text = malloc((size_t)len + 1);
    FILE *f;
    size_t put = 0;
    int ok;
    char msg[PATH_MAX_ + 64];
    if (!text)
        return 0;
    if (!d->path[0] && i_unix_kind(path)) {         /* a new document saved as a script: LF, not CR LF */
        SCI(SCI_CONVERTEOLS, SC_EOL_LF, 0);
        SCI(SCI_SETEOLMODE, SC_EOL_LF, 0);
        len = SCI(SCI_GETLENGTH, 0, 0);
        free(text);
        text = malloc((size_t)len + 1);
        if (!text)
            return 0;
    }
    SCI(SCI_GETTEXT, len + 1, text);
    if (d->enc != CS_UTF8) {                        /* the document's eight-bit set (D33) */
        size_t blen = 0;
        long lost = 0;
        char *bytes = charset_encode(d->enc, text, (size_t)len, &blen, &lost);
        free(text);
        if (!bytes)
            return 0;
        if (lost) {                                 /* characters it has not: asked first */
            const char *const names[] = {"TXT_SAVE_ANYWAY", "TXT_CANCEL"};
            char cs[64];
            snprintf(msg, sizeof(msg), T("TXT_CANT_HOLD"), lost, i_cs_label(d->enc, 0, cs, sizeof(cs)));
            if (i_ask("TXT_SAVE", msg, 2, names) != 0) {
                free(bytes);
                return 0;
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
        ok = 0;
    }
    free(text);
    if (!ok) {
        snprintf(msg, sizeof(msg), T("TXT_NOT_WRITTEN"), path);
        i_message("TXT_SAVE", msg);
        return 0;
    }
    if (strcmp(d->path, path)) {
        snprintf(d->path, sizeof(d->path), "%s", path);
        d->lang = i_lang_of(path);
        i_language(d->lang);
    }
    i_enc_remember(path, d->enc);
    SCI(SCI_SETSAVEPOINT, 0, 0);
    i_tab_name(app.cur, 0);
    i_title();
    i_status();
    i_trace("saved %s, %ld bytes", path, (long)len + (d->bom && d->enc == CS_UTF8 ? 3 : 0));
    i_trace("saved in %s", charset_id(d->enc), 0);
    return 1;
}

static int i_save_as(void)
{
    Doc *d = i_doc();
    char start[PATH_MAX_];
    snprintf(start, sizeof(start), "%s", i_home());
    ax_set_file_name(app.save_dlg, "");
    if (d->path[0]) {
        char *s;
        snprintf(start, sizeof(start), "%s", d->path);
        s = strrchr(start, '/');
        if (s) {
            *s = '\0';
            ax_set_file_name(app.save_dlg, s + 1);
        }
    }
    ax_set_initial_dir(app.save_dlg, start);
    ax_set_title(app.save_dlg, T("TXT_SAVE_AS"));
    if (!ax_execute(app.save_dlg) || !ax_file_name(app.save_dlg)[0])
        return 0;
    {
        char path[PATH_MAX_];
        snprintf(path, sizeof(path), "%s", ax_file_name(app.save_dlg));
        return i_write(path);
    }
}

static int i_save(void)
{
    Doc *d = i_doc();
    if (!d->path[0])
        return i_save_as();
    return i_write(d->path);
}

/* whether document k may go: saved, not changed, or its changes let go */
static int i_may_close(int k)
{
    const char *const names[] = {"TXT_SAVE", "TXT_DONT_SAVE", "TXT_CANCEL"};
    char text[PATH_MAX_ + 64];
    int r;
    if (!i_modified(k))
        return 1;
    i_show(k);
    snprintf(text, sizeof(text), T("TXT_SAVE_CHANGES"), app.docs[k].path[0] ? app.docs[k].path : app.docs[k].name + 1);
    r = i_ask("TXT_NOTEPAD", text, 3, names);
    if (r == 0)
        return i_save();
    return r == 1;
}

static void i_close(int k)
{
    Doc d = app.docs[k];
    if (!i_may_close(k))
        return;
    if (app.ndocs == 1) {
        /* the last: a new empty one in its place */
        i_new();
        k = 0;
        d = app.docs[0];
    }
    if (k == app.cur)
        i_show(k + 1 < app.ndocs ? k + 1 : k - 1);
    SCI(SCI_RELEASEDOCUMENT, 0, d.doc);
    memmove(&app.docs[k], &app.docs[k + 1], (size_t)(app.ndocs - k - 1) * sizeof(Doc));
    app.ndocs--;
    ax_items_delete(app.tabs, k);
    if (app.cur > k)
        app.cur--;
    ax_set_tab_index(app.tabs, app.cur);
}

static int i_quit_ok(void)
{
    for (int k = 0; k < app.ndocs; k++)
        if (!i_may_close(k))
            return 0;
    return 1;
}

/* ---- find and replace ------------------------------------------------------------------------------------------ */

static int i_flags(void)
{
    return (app.match_case ? SCFIND_MATCHCASE : 0) | (app.whole_word ? SCFIND_WHOLEWORD : 0);
}

/* the next match after the selection, round to the start: selected; 0 none */
static int i_find_next(void)
{
    sptr_t len = SCI(SCI_GETLENGTH, 0, 0), start = SCI(SCI_GETSELECTIONEND, 0, 0), at;
    size_t n = strlen(app.find);
    if (!n)
        return 0;
    SCI(SCI_SETSEARCHFLAGS, i_flags(), 0);
    SCI(SCI_SETTARGETRANGE, start, len);
    at = SCI(SCI_SEARCHINTARGET, n, app.find);
    if (at < 0) {
        SCI(SCI_SETTARGETRANGE, 0, start);
        at = SCI(SCI_SEARCHINTARGET, n, app.find);
    }
    if (at < 0) {
        char text[300];
        snprintf(text, sizeof(text), T("TXT_NOT_THERE"), app.find);
        i_message("TXT_FIND", text);
        return 0;
    }
    SCI(SCI_SETSEL, SCI(SCI_GETTARGETSTART, 0, 0), SCI(SCI_GETTARGETEND, 0, 0));
    SCI(SCI_SCROLLCARET, 0, 0);
    return 1;
}

/* the selection, if it is the text looked for, replaced */
static void i_replace_one(void)
{
    sptr_t a = SCI(SCI_GETSELECTIONSTART, 0, 0), b = SCI(SCI_GETSELECTIONEND, 0, 0);
    size_t n = strlen(app.find);
    if (b - a == (sptr_t)n && n) {
        SCI(SCI_SETSEARCHFLAGS, i_flags(), 0);
        SCI(SCI_SETTARGETRANGE, a, b);
        if (SCI(SCI_SEARCHINTARGET, n, app.find) == a) {
            SCI(SCI_REPLACETARGET, strlen(app.repl), app.repl);
            SCI(SCI_SETSEL, a, a + (sptr_t)strlen(app.repl));
        }
    }
}

static long i_replace_all(void)
{
    size_t n = strlen(app.find), rn = strlen(app.repl);
    sptr_t pos = 0;
    long count = 0;
    if (!n)
        return 0;
    SCI(SCI_SETSEARCHFLAGS, i_flags(), 0);
    SCI(SCI_BEGINUNDOACTION, 0, 0);
    for (;;) {
        sptr_t len = SCI(SCI_GETLENGTH, 0, 0);
        SCI(SCI_SETTARGETRANGE, pos, len);
        if (SCI(SCI_SEARCHINTARGET, n, app.find) < 0)
            break;
        SCI(SCI_REPLACETARGET, rn, app.repl);
        pos = SCI(SCI_GETTARGETEND, 0, 0);
        count++;
    }
    SCI(SCI_ENDUNDOACTION, 0, 0);
    return count;
}

/* ---- the menus ------------------------------------------------------------------------------------------------- */

static void i_set_lines(void)
{
    int w = 0;
    if (app.lines) {
        char digits[16];
        snprintf(digits, sizeof(digits), "_%ld", (long)SCI(SCI_GETLINECOUNT, 0, 0) * 10);
        w = (int)SCI(SCI_TEXTWIDTH, STYLE_LINENUMBER, digits);
    }
    SCI(SCI_SETMARGINTYPEN, 0, SC_MARGIN_NUMBER);
    SCI(SCI_SETMARGINWIDTHN, 0, w);
    ax_set_checked(app.m_lines, app.lines);
}

#define ACTION(name, body) \
    static void name(AxControl *sender, void *data) \
    { \
        (void)sender; \
        (void)data; \
        body; \
    }

ACTION(i_mNew, i_new())
ACTION(i_mSave, i_save())
ACTION(i_mSaveAs, i_save_as())
ACTION(i_mClose, i_close(app.cur))
ACTION(i_mUndo, SCI(SCI_UNDO, 0, 0))
ACTION(i_mRedo, SCI(SCI_REDO, 0, 0))
ACTION(i_mCut, SCI(SCI_CUT, 0, 0))
ACTION(i_mCopy, SCI(SCI_COPY, 0, 0))
ACTION(i_mPaste, SCI(SCI_PASTE, 0, 0))
ACTION(i_mAll, SCI(SCI_SELECTALL, 0, 0))

static void i_mOpen(AxControl *sender, void *data)
{
    Doc *d = i_doc();
    char dir[PATH_MAX_];
    (void)sender, (void)data;
    snprintf(dir, sizeof(dir), "%s", i_home());
    if (d->path[0]) {
        char *s;
        snprintf(dir, sizeof(dir), "%s", d->path);
        s = strrchr(dir, '/');
        if (s)
            *s = '\0';
    }
    ax_set_initial_dir(app.open_dlg, dir);
    ax_set_file_name(app.open_dlg, "");
    ax_set_title(app.open_dlg, T("TXT_OPEN"));
    if (ax_execute(app.open_dlg) && ax_file_name(app.open_dlg)[0]) {
        char path[PATH_MAX_];
        snprintf(path, sizeof(path), "%s", ax_file_name(app.open_dlg));
        i_open(path);
    }
}

static void i_mQuit(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    ax_close(app.form);                 /* (OnCloseQuery asks about the changes) */
}

static void i_mFind(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    if (i_find_dialog(0) == 0)
        i_find_next();
}

static void i_mFindNext(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    if (app.find[0] || i_find_dialog(0) == 0)
        i_find_next();
}

static void i_mReplace(AxControl *sender, void *data)
{
    int r;
    (void)sender, (void)data;
    r = i_find_dialog(1);
    if (r == 0) {
        i_find_next();
    } else if (r == 1) {
        i_replace_one();
        i_find_next();
    } else if (r == 2) {
        char text[64];
        snprintf(text, sizeof(text), T("TXT_REPLACED"), i_replace_all());
        i_message("TXT_REPLACE", text);
    }
}

static void i_mGoto(AxControl *sender, void *data)
{
    long line;
    (void)sender, (void)data;
    line = i_line_dialog();
    if (line > 0) {
        SCI(SCI_ENSUREVISIBLEENFORCEPOLICY, line - 1, 0);
        SCI(SCI_GOTOLINE, line - 1, 0);
    }
}

static void i_mLines(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    app.lines = !app.lines;
    i_set_lines();
}

static void i_mWrap(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    app.wrap = !app.wrap;
    SCI(SCI_SETWRAPMODE, app.wrap ? SC_WRAP_WORD : SC_WRAP_NONE, 0);
    ax_set_checked(app.m_wrap, app.wrap);
}

static void i_mNextDoc(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    i_show((app.cur + 1) % app.ndocs);
}

/* ---- Encoding: Show as, Convert to (as Notepad++'s; the user, 2026-11-22) ---------------------------------- */

static void i_convert(int k, int bom);

/* the shown document's encoding checked in both lists */
static void i_enc_marks(void)
{
    Doc *d = i_doc();
    for (int k = 0; k < charset_count() && k < ENC_MAX; k++) {
        int on = k == d->enc && !(k == CS_UTF8 && d->bom);
        if (app.m_show[k] && ax_checked(app.m_show[k]) != on)
            ax_set_checked(app.m_show[k], on);
        if (app.m_conv[k] && ax_checked(app.m_conv[k]) != on)
            ax_set_checked(app.m_conv[k], on);
    }
    if (app.m_conv_bom && ax_checked(app.m_conv_bom) != (d->enc == CS_UTF8 && d->bom))
        ax_set_checked(app.m_conv_bom, d->enc == CS_UTF8 && d->bom);
}

/* the lists' names in the person's language (again when it is chosen again) */
static void i_enc_labels(void)
{
    char cs[64];
    for (int k = 0; k < charset_count() && k < ENC_MAX; k++) {
        i_cs_label(k, 0, cs, sizeof(cs));
        if (app.m_show[k])
            ax_set_caption(app.m_show[k], cs);
        if (app.m_conv[k])
            ax_set_caption(app.m_conv[k], cs);
    }
    if (app.m_conv_bom)
        ax_set_caption(app.m_conv_bom, T("TXT_UTF8_BOM"));
}

/* Show as: the file read again, its bytes in another set; the changes not saved lost, asked first */
static void i_mShowAs(AxControl *sender, void *data)
{
    Doc *d = i_doc();
    int k = (int)ax_tag(sender);
    char cs[64], msg[PATH_MAX_ + 160];
    (void)data;
    if (k < 0 || k >= charset_count())
        return;
    if (!d->path[0] || access(d->path, R_OK) != 0) {     /* no file yet: the set it will be written in */
        i_convert(k, 0);
        return;
    }
    if (SCI(SCI_GETMODIFY, 0, 0)) {
        const char *const names[] = {"TXT_READ_AGAIN", "TXT_CANCEL"};
        snprintf(msg, sizeof(msg), T("TXT_SHOW_AS_LOSE"), d->path, i_cs_label(k, 0, cs, sizeof(cs)));
        if (i_ask("TXT_SHOW_AS", msg, 2, names) != 0) {
            i_enc_marks();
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
            snprintf(msg, sizeof(msg), T("TXT_NOT_READ"), d->path);
            i_message("TXT_OPEN", msg);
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
    i_tab_name(app.cur, 0);
    i_status();
    i_enc_marks();
    i_trace("shown as %s", charset_id(k), 0);
}

/* Convert to: the text kept, written in another set from the next save (characters it has not said first) */
static void i_convert(int k, int bom)
{
    Doc *d = i_doc();
    if (k < 0 || k >= charset_count())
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
            const char *const names[] = {"TXT_CONVERT", "TXT_CANCEL"};
            char cs[64], msg[160];
            snprintf(msg, sizeof(msg), T("TXT_CANT_HOLD"), lost, i_cs_label(k, 0, cs, sizeof(cs)));
            if (i_ask("TXT_CONVERT_TO", msg, 2, names) != 0) {
                i_enc_marks();
                return;
            }
        }
        i_trace("converting, %s%ld characters it has not", "", lost);
    }
    if (d->enc != k || d->bom != bom) {
        d->enc = k;
        d->bom = bom;
        SCI(SCI_BEGINUNDOACTION, 0, 0);     /* the document changed for its next save: its text the same */
        SCI(SCI_INSERTTEXT, 0, " ");
        SCI(SCI_DELETERANGE, 0, 1);
        SCI(SCI_ENDUNDOACTION, 0, 0);
    }
    i_status();
    i_enc_marks();
    i_trace("converted to %s", bom ? "UTF-8-BOM" : charset_id(k), 0);
}

static void i_mConvert(AxControl *sender, void *data)
{
    (void)data;
    if (sender == app.m_conv_bom)
        i_convert(CS_UTF8, 1);
    else
        i_convert((int)ax_tag(sender), 0);
}

/* a menu item: its word (relabel's), its shortcut, its OnClick */
static AxControl *i_item(AxControl *parent, const char *name, const char *id, AxNotifyEvent fn, const char *keys)
{
    AxControl *it = ax_create(AX_MENUITEM, parent, name);
    if (id && app.nwords < (int)(sizeof(app.words) / sizeof(app.words[0]))) {
        app.words[app.nwords].c = it;
        app.words[app.nwords++].id = id;
        ax_set_caption(it, T(id));
    }
    if (fn)
        ax_on_click(it, fn, NULL);
    if (keys)
        ax_set_short_cut(it, keys);
    return it;
}

static void i_sep(AxControl *parent)
{
    static int n;
    char name[32];
    AxControl *it;
    snprintf(name, sizeof(name), "Sep%d", ++n);
    it = ax_create(AX_MENUITEM, parent, name);
    ax_set_caption(it, "-");
}

static void i_menubar(void)
{
    AxControl *bar = ax_create(AX_MAINMENU, app.form, "MainMenu");
    AxControl *file = i_item(bar, "FileMenu", "TXT_FILE", NULL, NULL);
    AxControl *edit = i_item(bar, "EditMenu", "TXT_EDIT", NULL, NULL);
    AxControl *view = i_item(bar, "ViewMenu", "TXT_VIEW", NULL, NULL);
    AxControl *enc = i_item(bar, "EncodingMenu", "TXT_ENCODING", NULL, NULL);
    AxControl *show, *conv;
    i_item(file, "NewItem", "TXT_NEW", i_mNew, "Ctrl+N");
    i_item(file, "OpenItem", "TXT_OPEN_DOTS", i_mOpen, "Ctrl+O");
    i_item(file, "SaveItem", "TXT_SAVE", i_mSave, "Ctrl+S");
    i_item(file, "SaveAsItem", "TXT_SAVE_AS_DOTS", i_mSaveAs, NULL);
    i_item(file, "CloseItem", "TXT_CLOSE", i_mClose, "Ctrl+W");
    i_sep(file);
    i_item(file, "QuitItem", "TXT_QUIT", i_mQuit, "Ctrl+Q");

    i_item(edit, "UndoItem", "TXT_UNDO", i_mUndo, "Ctrl+Z");
    i_item(edit, "RedoItem", "TXT_REDO", i_mRedo, "Ctrl+Y");
    i_sep(edit);
    i_item(edit, "CutItem", "TXT_CUT", i_mCut, "Ctrl+X");
    i_item(edit, "CopyItem", "TXT_COPY", i_mCopy, "Ctrl+C");
    i_item(edit, "PasteItem", "TXT_PASTE", i_mPaste, "Ctrl+V");
    i_item(edit, "SelectAllItem", "TXT_SELECT_ALL", i_mAll, "Ctrl+A");
    i_sep(edit);
    i_item(edit, "FindItem", "TXT_FIND_DOTS", i_mFind, "Ctrl+F");
    i_item(edit, "FindNextItem", "TXT_FIND_NEXT", i_mFindNext, "F3");
    i_item(edit, "ReplaceItem", "TXT_REPLACE_DOTS", i_mReplace, "Ctrl+H");
    i_item(edit, "GotoItem", "TXT_GOTO_DOTS", i_mGoto, "Ctrl+G");

    app.m_lines = i_item(view, "LinesItem", "TXT_LINE_NUMBERS", i_mLines, NULL);
    app.m_wrap = i_item(view, "WrapItem", "TXT_WORD_WRAP", i_mWrap, NULL);
    i_sep(view);
    i_item(view, "NextDocItem", "TXT_NEXT_DOC", i_mNextDoc, "Ctrl+Tab");

    /* Encoding: Show as and Convert to, UTF-8, the PC code pages, the Atari sets (charset.c's order) */
    show = i_item(enc, "ShowAsMenu", "TXT_SHOW_AS", NULL, NULL);
    conv = i_item(enc, "ConvertToMenu", "TXT_CONVERT_TO", NULL, NULL);
    for (int k = 0; k < charset_count() && k < ENC_MAX; k++) {
        char name[32];
        if (k == CS_UTF8 + 1 || (charset_atari(k) && !charset_atari(k - 1))) {
            i_sep(show);
            i_sep(conv);
        }
        snprintf(name, sizeof(name), "Show%d", k);
        app.m_show[k] = i_item(show, name, NULL, i_mShowAs, NULL);
        ax_set_tag(app.m_show[k], k);
        snprintf(name, sizeof(name), "Convert%d", k);
        app.m_conv[k] = i_item(conv, name, NULL, i_mConvert, NULL);
        ax_set_tag(app.m_conv[k], k);
        if (k == CS_UTF8)
            app.m_conv_bom = i_item(conv, "ConvertBom", NULL, i_mConvert, NULL);
    }
    i_enc_labels();
    ax_set_menu(app.form, bar);
}

/* ---- the window ---------------------------------------------------------------------------------------------- */

/* the words of everything made here, in the language now (again when it changes) */
static void i_relabel(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    for (int i = 0; i < app.nwords; i++)
        ax_set_caption(app.words[i].c, T(app.words[i].id));
    i_enc_labels();
    for (int k = 0; k < app.ndocs; k++)
        i_tab_name(k, i_modified(k));
    i_title();
    i_status();
}

static void i_OnNotify(void *data, SciView *sci, const SCNotification *scn)
{
    (void)data, (void)sci;
    switch (scn->nmhdr.code) {
    case SCN_SAVEPOINTREACHED:
        i_tab_name(app.cur, 0);
        break;
    case SCN_SAVEPOINTLEFT:
        i_tab_name(app.cur, 1);
        break;
    case SCN_UPDATEUI:
        app.status_due = 1;
        if (scn->updated & SC_UPDATE_V_SCROLL)  /* (the gates': the window's slider moved it, or the keys) */
            i_trace("top line %s%ld", "", (long)SCI(SCI_GETFIRSTVISIBLELINE, 0, 0));
        if (scn->updated & SC_UPDATE_H_SCROLL)
            i_trace("x offset %s%ld", "", (long)SCI(SCI_GETXOFFSET, 0, 0));
        break;
    case SCN_MODIFIED:
        if (app.lines && scn->linesAdded != 0)
            i_set_lines();
        break;
    default:
        break;
    }
}

static void i_OnTab(AxControl *sender, void *data)
{
    int k = ax_tab_index(sender);
    (void)data;
    if (k >= 0 && k != app.cur)
        i_show(k);
}

/* the form's keys first (KeyPreview): the editor's own, then (not eaten) the menus' shortcuts, then a
 * character typed */
static void i_OnKeyDown(AxControl *sender, uint16_t *key, unsigned shift, void *data)
{
    (void)sender, (void)data;
    app.shift = shift;
    if (sciview_key(app.sci, *key, shift))
        *key = 0;
}

static void i_OnKeyPress(AxControl *sender, uint32_t *ch, void *data)
{
    (void)sender, (void)data;
    if (app.shift & (AX_SSCTRL | AX_SSALT))
        return;
    if (sciview_char(app.sci, *ch))
        *ch = 0;
}

static void i_OnCloseQuery(AxControl *sender, int *can_close, void *data)
{
    (void)sender, (void)data;
    *can_close = i_quit_ok();
}

/* the editor about to be drawn: the theme chosen again (AP_THEME -- the AES has read it, AESXCL draws every form
 * again), its colours the editor's before it is */
static void i_OnPaint(void *data, SciView *sci)
{
    struct palette p;
    i_palette(&p);
    if (memcmp(&p, &app.pal, sizeof(p))) {
        app.pal = p;
        i_language(i_doc()->lang);
        i_trace("theme %s", look()->name, 0);
    }
}

static void i_OnTick(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    sciview_tick(app.sci);
    if (app.status_due)
        i_status();
}

static void i_make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "NotepadForm");
    ax_set_caption(f, T("TXT_NOTEPAD"));
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_left(f, 40);
    ax_set_top(f, 50);
    ax_set_client_size(f, 640, 440);
    ax_set_key_preview(f, 1);
    ax_on_key_down(f, i_OnKeyDown, NULL);
    ax_on_key_press(f, i_OnKeyPress, NULL);
    ax_on_close_query(f, i_OnCloseQuery, NULL);

    app.status = ax_create(AX_STATUSBAR, f, "StatusBar");
    ax_set_align(app.status, AX_ALBOTTOM);
    ax_panels_add(app.status, 0);
    app.tabs = ax_create(AX_TABCONTROL, f, "Tabs");
    ax_set_align(app.tabs, AX_ALCLIENT);
    ax_set_tab_stop(app.tabs, 0);
    ax_on_change(app.tabs, i_OnTab, NULL);
    app.sci = sciview_create(app.tabs, "Editor");
    sciview_OnNotify(app.sci, NULL, i_OnNotify);
    sciview_OnPaint(app.sci, NULL, i_OnPaint);

    app.open_dlg = ax_create(AX_OPENDIALOG, f, "OpenDialog");
    ax_set_options(app.open_dlg, AX_OFPATHMUSTEXIST);
    app.save_dlg = ax_create(AX_SAVEDIALOG, f, "SaveDialog");
    ax_set_options(app.save_dlg, AX_OFOVERWRITEPROMPT);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, i_OnTick, NULL);
    ax_set_enabled(app.timer, 1);

    i_menubar();
    ax_on_language_change(f, i_relabel, NULL);
}

int main(int argc, char **argv)
{
    app.trace = getenv("AXTRACE") != NULL;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "NOTEPAD: no AES\n");
        return 1;
    }
    i_words();
    app.lines = 1;
    i_palette(&app.pal);
    i_make_form();

    /* Scintilla's first document is the first tab's, untitled, until the documents named take its place */
    {
        Doc *d = &app.docs[0];
        d->doc = SCI(SCI_GETDOCPOINTER, 0, 0);
        SCI(SCI_ADDREFDOCUMENT, 0, d->doc);
        d->number = ++app.untitled;
        snprintf(d->name, sizeof(d->name), T("TXT_UNTITLED"), d->number);
        d->lang = "null";
        ax_items_add(app.tabs, d->name);
        ax_set_tab_index(app.tabs, 0);
        app.ndocs = 1;
        SCI(SCI_SETEOLMODE, SC_EOL_LF, 0);
        i_language(d->lang);
    }

    /* the editor: Scintilla's, UTF-8, no context menu (GEM has none), the caret's line marked */
    SCI(SCI_USEPOPUP, SC_POPUP_NEVER, 0);
    SCI(SCI_SETCODEPAGE, SC_CP_UTF8, 0);
    SCI(SCI_SETBUFFEREDDRAW, 0, 0);
    SCI(SCI_SETCARETLINEVISIBLE, 1, 0);
    SCI(SCI_SETTABWIDTH, 4, 0);
    SCI(SCI_SETMARGINWIDTHN, 1, 0);
    SCI(SCI_SETMARGINLEFT, 0, 4);
    i_title();
    i_status();
    i_enc_marks();

    for (int k = 1; k < argc; k++)
        if (argv[k][0])
            i_open(argv[k]);
    if (app.ndocs > 1 && app.cur > 0 && !app.docs[0].path[0]) {
        /* the untitled first tab, left empty, gives way to the documents named: not shown, its last reference
         * ours */
        SCI(SCI_RELEASEDOCUMENT, 0, app.docs[0].doc);
        memmove(&app.docs[0], &app.docs[1], (size_t)(app.ndocs - 1) * sizeof(Doc));
        app.ndocs--;
        ax_items_delete(app.tabs, 0);
        app.untitled = 0;
        app.cur--;
        ax_set_tab_index(app.tabs, app.cur);
    }
    i_set_lines();
    sciview_focus(app.sci, 1);
    ax_set_focus(sciview_control(app.sci));
    i_trace("ready, %s%ld documents", "", (long)app.ndocs);
    ax_run();
    i_trace("ended%s", "", 0);
    for (int k = 0; k < app.ndocs; k++)
        sciview_send(app.sci, SCI_RELEASEDOCUMENT, 0, app.docs[k].doc);
    ax_done();
    sciview_destroy(app.sci);
    return 0;
}
