# Languages and keyboards

GemX speaks one language at a time, the one the person chose in the Desktop's Settings, and every program
follows it: the menus, the dialogs, the AES's alerts and the Desktop's words change at once when the person
chooses another. This chapter tells you how to give your program its words in every language, how it notices a
change, and what you need to know about keyboards, character sets, fonts and themes.

GemX speaks English and 46 other languages, the folders of `gem/lang`: ar, be, bg, bs, ca, cnr, cs, csb, cy,
da, de, dsb, el, es, et, eu, fi, fr, ga, gl, he, hr, hsb, hu, is, it, lb, lt, lv, mk, mt, nl, no, pl, pt, ro,
ru, rue, sk, sl, sq, sr, sv, szl, tr and uk. A language is named by its code alone ("el", "hsb"); the locale
adds the region ("el_GR"), and `LANG` is always UTF-8 ("el_GR.UTF-8").

## How a program gets its words

There are two ways, one for each kind of program.

| Your program is written with | Its words are | Read by | Kept in the bundle as |
|---|---|---|---|
| AESXCL (recommended) | ids (`TXT_OPEN`), English in `strings.msg`, a `.po` per language | `ax_lang_load` | `lang/strings.msg`, `lang/po/LL.po` |
| the AES and the VDI, gettext | English sentences, a `.mo` per language | musl's `gettext` | `LOCALE/LL/LC_MESSAGES/DOMAIN.mo` |

GemX's own applications (`apps/*`) all use the first way; the Desktop and the AES itself use the second. Both
read the language from `LANG` (AESXCL also looks at `LC_ALL` and `LC_MESSAGES` first), and both follow a change
while the program runs.

### Words with AESXCL

**Recommended for new programs.** AESXCL keeps a program's words by id. You ship two kinds of file:

- `strings.msg`, the English: lines of an id, spaces, and the text. C comments are allowed. A `\n` in a text is
  a line's end.
- `po/LL.po`, one per language: a gettext `.po` whose `msgid` is the id and whose `msgstr` is the translation.
  GemX's own files put the English in a `#.` comment above each entry, so a translator's tool shows it.

This is the start of Screenshot's `apps/screenshot/res/res_screenshot/strings.msg`:

```text
TXT_SCREENSHOT      Screenshot

/* the menus */
TXT_FILE            File
TXT_TAKE_MENU       Take screenshot
TXT_QUIT            Quit
```

and an entry of Notepad's `apps/notepad/po/el.po`:

```text
# from: GTK 3
#. File
msgid "TXT_FILE"
msgstr "Αρχείο"
```

At its start the program calls `ax_lang_load(dir)` with the folder that holds `strings.msg` and `po/`, then asks
for each word with `ax_tr(id)`: the word in the language in force, else its English, else the id. The `.po` is
picked by the language, "pt_BR" first, then "pt"; an `.xfm` form's words are in the same `.po` under ids such as
`Form1.Button1.Caption`; a translation whose printf conversions differ from the English's is not used. When the
language changes, AESXCL translates the forms again and calls each form's `OnLanguageChange`
(`ax_on_language_change`): put every caption you set in code into one function, call it once when you build the
form, and register it there, as GemX's own applications do (`relabel` in `apps/screenshot/screenshot.c`).
[Applications with AESXCL](#applications-with-aesxcl) describes these calls in full.

GemX's build copies `apps/NAME/res/res_NAME/strings.msg` and `apps/NAME/po/*.po` into the bundle as
`Name.axf/lang/strings.msg` and `Name.axf/lang/po/` (`tools/axapps.py`). No compiled catalogue is needed: AESXCL
reads the `.po` text itself.

```c example c10_axwords aesxcl aes vdi tos
/* hello.c - a window whose words follow the person's language (AESXCL) */
#include <aesxcl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static AxControl *form, *label, *button;

/* the bundle's word pack: lang/ beside the program (Hello.axf/lang) */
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

/* every caption set in code, here: at the start and again when the language changes */
static void relabel(AxControl *sender, void *data)
{
    ax_set_caption(form, ax_tr("TXT_TITLE"));
    ax_set_caption(label, ax_tr("TXT_HELLO"));
    ax_set_caption(button, ax_tr("TXT_CLOSE"));
}

static void on_close(AxControl *sender, void *data)
{
    ax_close(form);
}

int main(int argc, char **argv)
{
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "hello: no AES\n");
        return 1;
    }
    words();
    form = ax_create(AX_FORM, NULL, "HelloForm");
    ax_set_client_size(form, 320, 110);
    label = ax_create(AX_LABEL, form, "Hello");
    ax_set_bounds(label, 16, 16, 288, 20);
    button = ax_create(AX_BUTTON, form, "Close");
    ax_set_bounds(button, 214, 64, 90, 30);
    ax_on_click(button, on_close, NULL);
    relabel(NULL, NULL);
    ax_on_language_change(form, relabel, NULL);
    ax_run();
    ax_done();
    return 0;
}
```

Its `lang/strings.msg` and one translation:

```text
/* Hello's words, English */
TXT_TITLE   Hello
TXT_HELLO   This window speaks your language.
TXT_CLOSE   Close
```

```text
msgid ""
msgstr ""
"Content-Type: text/plain; charset=UTF-8\n"
"Language: de\n"

#. Close
msgid "TXT_CLOSE"
msgstr "Schließen"
```

On GemX, build it with the SDK's wrapper, which adds AESXCL's headers and libraries, and put the program and
its words into a bundle (bundles are [Applications and bundles](#applications-and-bundles)):

```sh
aesxcl-cc -o Hello.axf/Hello.prg hello.c
mkdir -p Hello.axf/lang/po
cp strings.msg Hello.axf/lang/ && cp de.po Hello.axf/lang/po/
```

### Words with gettext

A program on the AES and the VDI directly, or a ported one, uses gettext, which musl has in its C library. Your
words are the English sentences themselves, wrapped in `_()`; each language is a compiled catalogue, `.mo`, in
the bundle's `LOCALE` folder:

```text
Hello.axf/LOCALE/de/LC_MESSAGES/hello.mo
Hello.axf/LOCALE/el/LC_MESSAGES/hello.mo
```

The language folder is the language code alone ("el"), as GemX's own catalogues are made (`tools/gemx.py`). At
its start the program binds its domain to that folder, asks for UTF-8 whatever `LC_CTYPE` says, and makes the
domain its own -- the Desktop's three lines in `gem/desktop/desktop.c`:

```c
bindtextdomain("desktop", "/System/GEM/libexec/Desktop.axf/LOCALE");
bind_textdomain_codeset("desktop", "UTF-8");
textdomain("desktop");
```

You need not call `setlocale` for the messages: `appl_init` sets `LC_MESSAGES` from the environment when the
program has left it at "C" (`gem/lib/aes/aes.c`). The AES's own words are the domain `aes`, in
`/System/share/locale/LL/LC_MESSAGES/aes.mo`; `dgettext("aes", "Cancel")` gives you the AES's word for a
button if you want it.

Make the `.mo` files on the build host with `tools/mkmo.py`, GemX's small msgfmt (plural forms included; it does
not make the folder):

```sh
py -I tools\mkmo.py po\de.po Hello.axf\LOCALE\de\LC_MESSAGES\hello.mo
```

`tools/msgfmt.py` puts the same tool behind msgfmt's command line, for ported builds that call msgfmt. For a
port, the catalogues a package installs in `/System/share/locale` are kept only for the languages GemX speaks
(`tools/userland.py`, `foreign_locale`).

```c example c10_gettext aes vdi tos
/* hellotext.c - a GEM window in the person's language, through gettext */
#include <libintl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <aes.h>
#include <vdi.h>

#define _(s) gettext(s)

static short vh, win;
static char title[128];

/* the domain "hello" in the bundle's LOCALE folder (Hello.axf/LOCALE/LL/LC_MESSAGES/hello.mo) */
static void bind_words(void)
{
    char exe[PATH_MAX], dir[PATH_MAX + 8];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0)
        return;
    exe[n] = 0;
    char *sl = strrchr(exe, '/');
    if (sl)
        *sl = 0;
    snprintf(dir, sizeof(dir), "%s/LOCALE", exe);
    bindtextdomain("hello", dir);
    bind_textdomain_codeset("hello", "UTF-8");
    textdomain("hello");
}

static void draw(void)
{
    short x, y, w, h;
    wind_get(win, WF_WORKXYWH, &x, &y, &w, &h);
    short a[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    vs_clip(vh, 1, a);
    vsf_color(vh, 0);
    vsf_interior(vh, 1);
    v_bar(vh, a);
    vst_color(vh, 1);
    v_gtext(vh, (short)(x + 16), (short)(y + 40), _("This window speaks your language."));
    vs_clip(vh, 0, a);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/* the words shown: at the start, and again after AP_LANG */
static void words(void)
{
    snprintf(title, sizeof(title), "%s", _("Hello"));
    wind_set_str(win, WF_NAME, title);      /* the AES keeps the pointer: static */
}

int main(void)
{
    bind_words();
    if (appl_init() < 0)
        return 1;
    short wc, hc, wb, hb;
    vh = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    v_opnvwk(wi, &vh, wo);
    win = wind_create(NAME | MOVER | CLOSER, 0, 0, 2000, 2000);
    words();
    wind_open(win, 100, 100, 420, 120);
    for (;;) {
        short m[8];
        evnt_mesag(m);
        if (m[0] == WM_REDRAW && m[3] == win)
            draw();
        else if (m[0] == AP_LANG) {         /* libaes has set LANG and LC_MESSAGES already */
            words();
            draw();
        } else if ((m[0] == WM_CLOSED && m[3] == win) || m[0] == AP_TERM)
            break;
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
```

Build it on GemX with `cc -o Hello.axf/Hello.prg hellotext.c -laes -lvdi -ltos`: the compiler's configuration
already looks in `/System/GEM/include` and `/System/GEM/lib`.

## When the person changes the language

The Desktop's Settings (Locale) write the choice into `~/.config/gemx/LANG.INF`, give GEM.PRG the new `LANG` for
programs started from then on (`shel_write(SWM_ENVIRON, ...)`), and call `ot_lang_changed()`. GEM.PRG then sends
every running program the message `AP_LANG` (0x414C, `gem/lib/aes/aes.h`); `msg[4]` to `msg[7]` hold the locale,
"el_GR", in 8 bytes. `tests/gem/setlang.c` does the same steps in 50 lines, if you want to see them.

Your program does not have to act on the message's contents. Before `evnt_multi` or `evnt_mesag` hands it to
you, libaes has already set `LANG` to "el_GR.UTF-8" and called `setlocale(LC_MESSAGES, ...)`, so the next
`gettext` call answers in the new language. What you must do is show the words again:

- With AESXCL, nothing: it translates the forms and calls your `OnLanguageChange`.
- With gettext, rebuild the menu bar's strings and the window titles and redraw, as the Desktop does on
  `AP_LANG` in `gem/desktop/deskopt.c`.
- GTK programs in GEM follow through GemX's GDK backend (`gem/gdk/gdkeventsource-gemx.c`).

At GEM.PRG's start, `LANG` comes from `LANG.INF`'s `locale` line; `LC_ALL`, `LC_MESSAGES` and `LANGUAGE` are
removed, so that the settings are the only source (`gem/server/gem.c`, `lang_from_settings`). A program started
outside GEM, over SSH say, keeps the `LANG` of its shell.

`LANG.INF` holds, one `key = value` a line: `language` (the code), `locale` ("el_GR"), `ataricp`, `codepage`,
`keyboard` (the layout in force), `keyboards` (the person's list) and `country`.

## Where the words come from

GemX's own words are translated only by free projects' own translators (D33): never by us, never by a machine.
A word no free project has translated stays English; a language no project covers is English throughout, but
keeps its locale, keyboard and code pages. If you contribute to GemX, keep to this rule. Two tools do the work:

- `tools/podonor.py LL [LL ...]` fills `gem/lang/LL/aes.po` and `desktop.po` from donor catalogues: every
  `msgid` a donor has word for word gets the donor's `msgstr` and a `# from: DONOR` comment. The donors are GTK 3,
  GLib, Geany, Gnumeric and AbiWord, first found first taken, plus any catalogue you name with
  `--po LL=LABEL=PATH` (its licence is yours to check: it must be compatible with GPL-2.0-or-later). A match
  ignores mnemonics (`_x`, `&x`, `~x`), "..." against "…", and a trailing colon only when both have one; a
  donor's fuzzy or empty entry is never taken, and a plural only when the donor has the same number of forms.
  `--dry` shows what would change.
- `tools/l10nfill.py make PROGRAM` fills the gaps of a ported program's own translations the same way: the
  entries its catalogue lacks, has empty or fuzzy, are kept in `recipes/l10n/PROGRAM/LL.po` with their
  `# from:` marks, and the system's assembly (`tools/userland.py`) merges them in. A program is never its own
  donor. `make-mo PACKAGE` and `make-src PACKAGE DOMAIN` do the same for any package, from the catalogues it
  installs or from its source's `po/`.

`tools/msgpo.py po RESDIR LL OUT.po` turns a hand-written language pack (`RESDIR/LL_cc/strings.msg`) into its
`.po`, once.

## Keyboard layouts

GEM.PRG reads every keyboard (Linux's evdev), turns each key into the ST's scan code, and makes the character
the way EmuTOS's `ikbd.c` does, from the layout in force (`gem/server/keyb.c`). The US layout is built in; every
other layout is a file, `/System/GEM/share/keymaps/XX.KBD`, read when a program puts it in force. There are 37
of them besides US: al, be, bg, by, cf, cz, de, dk, ee, es, fi, fr, gr, hr, hu, il, is, it, la, lt, lv, mk, nl,
no, pl, pt, ro, rs, ru, sa, se, sf, sg, sk, tr, ua and uk.

| Source | What it is |
|---|---|
| `gem/kbd/keyb_XX.h` | the layouts as EmuTOS-style tables: EmuTOS's own, and GemX's 16 (AL, BE, BG, BY, CF, EE, HR, IL, IS, LA, LT, LV, MK, RS, SK, UA) |
| `tools/genkbd.py` | writes GemX's 16 from their four rows of keys, plain, Shift and AltGr, with dead keys made from Unicode's compositions |
| `tools/mkkbd.py OUTDIR` | makes each table a `.KBD` file (`--list` names them); its comment gives the file's format |

A layout with another script is dual: its US half, and its own on Control+Shift (GR, RU, UA, BY and BG are
examples). The bytes of a GemX layout are in that language's PC code page.

The layout in force is the cookie `_AKP` (its low byte), which is the session's: one program sets it for all of
GEM. The Desktop's Settings (Keyboard) set it, and so can your program, with FreeMiNT's
`Ssystem(S_SETCOOKIE, '_AKP', value)` or the helper `gemsys_keyb_set("DE")`; `gemsys_keyb_name()` tells you the
one in force (`gem/lib/sys/gemsys.h`). Reading keys needs none of this: see the next section.

## Character sets

GemX is UTF-8 everywhere: text, file names, program strings (D33). The AES and the VDI take UTF-8; libtos's
names are UTF-8 (a native `Fsfirst`'s DTA holds the name in UTF-8, 95 bytes at most, `lib/tos/include/osbind.h`)
and are compared after Unicode folding (`lib/tos/path.c`).

Where something wants one byte a character -- an old program's strings, a key's byte in the key word, a DOS or
Atari file -- GemX uses the PC code page of the person's language, never ISO 8859:

| Code page | Languages |
|---|---|
| 858 | Western Europe and the Americas (the default) |
| 437 | American English |
| 737 | Greek |
| 866 | Russian and Bulgarian |
| 852 | Central Europe |
| 857 | Turkish |
| 720 | Arabic |
| 1125 | Ukrainian and Rusyn |
| 1131 | Belarusian |
| 855 | Serbian and Macedonian |
| 775 | the Baltic languages |
| 861 | Icelandic |
| 862 | Hebrew |
| 853 | Maltese |

GEM.PRG puts the number in the environment of every program as `CODEPAGE`, and the Atari set the language's
Atari programs use as `ATARICP` (ST, GR, RU, L2 or TR; the ST's where no Atari set has the language's letters).
`gemsys_codepages(locale, &pc, &atari)` gives both for any locale. The VDI reads a byte that is not part of
valid UTF-8 in `CODEPAGE`'s page, so an old program's own strings still show.

**Keys.** `evnt_multi`'s key word carries a byte in the program's 8-bit set, `CODEPAGE`'s. A new program should
ask for the whole character instead: `ot_key_unicode()` gives the Unicode of the last key, including dead keys'
and the Compose key's results (`gem/lib/aes/aes.h`). `ot_key_set(table)` changes the set the bytes come in;
GEM68 uses it to give Atari programs the Atari's set.

**Converting.** The tables are in `<codepages.h>` (`gem/lib/vdi/codepages.h`, in the SDK): `codepage_now()`
gives `CODEPAGE`'s table (858 when none is set), `codepage_high(n)` any PC page's, `atari_set_high("GR")` an Atari
set's, and `codepage_byte(table, unicode)` a character's byte (0 if the set has none). Each table maps the bytes
80h to FFh to Unicode.

```c example c10_codepage
/* cp.c - a UTF-8 word as the person's 8-bit set (CODEPAGE) */
#include <stdint.h>
#include <stdio.h>
#include <codepages.h>

/* one UTF-8 character at *s: its code point, *s moved past it (no checks: valid UTF-8 assumed) */
static unsigned next(const unsigned char **s)
{
    unsigned c = *(*s)++;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    c &= more == 3 ? 0x07 : more == 2 ? 0x0F : more == 1 ? 0x1F : 0x7F;
    while (more-- && **s)
        c = c << 6 | (*(*s)++ & 0x3F);
    return c;
}

int main(void)
{
    const uint16_t *set = codepage_now();
    const unsigned char *s = (const unsigned char *)"Straße, Αθήνα";
    while (*s) {
        unsigned u = next(&s);
        int b = codepage_byte(set, u);
        if (b)
            printf("%02X ", b);
        else
            printf("?? ");                   /* the set has no such character */
    }
    printf("\n");
    return 0;
}
```

Run with `CODEPAGE=737` it gives the Greek letters their bytes and `??` for the ß; with the default 858, the
other way round.

Notepad shows how to treat a file that is not UTF-8 (`apps/notepad/charset.c`): it reads one in `~/Atari` (the
Atari C:) in the `ATARICP` set and any other in `CODEPAGE`'s page, offers Show as and Convert to for every set,
and remembers each file's set in `~/.config/gemx/NOTEPAD.ENC`.

## Fonts

All the system's fonts are in `/System/Fonts` (D26), under the 8.3 names GEM's VDI knows (`tools/userland.py`,
`FONTS`); their sources are in `fonts/`:

| Family | Files | Licence |
|---|---|---|
| GNU Unifont | `UNIFONT.OTF` | SIL OFL |
| Noto Sans | `NOTOSANS.TTF`, `NOTOSANB.TTF` | SIL OFL |
| Fira Code | `FIRACODE.TTF` and its weights | SIL OFL |
| Liberation Sans, Serif, Mono | `LIBSANSR.TTF` ... `LIBMONOZ.TTF` (R, B, I, Z: regular, bold, italic, bold italic) | SIL OFL |
| Liberation Sans Narrow | `LIBNARWR.TTF` ... `LIBNARWZ.TTF` | GPL-2 with the font exception |

Each person also has `~/Fonts`, for fonts they add; the VDI reads it after the system's.

- **The VDI.** Font 1, the system font, is GNU Unifont. `vst_load_fonts` adds every TrueType and OpenType
  face in `/System/Fonts` and `~/Fonts`, ids from 2 in the files' names' order (`gem/lib/vdi/vditext.c`). The
  Liberation fonts also answer to the names Arial, Helvetica, Times New Roman, Times, Courier New, Courier, Arial
  Narrow and Helvetica Narrow.
- **fontconfig** (GTK, cairo, ported programs) reads `/System/Fonts` too. GemX's
  `/System/Settings/fonts/conf.d/61-gemx.conf` gives serif, sans-serif, cursive and fantasy to Noto Sans and
  monospace to Fira Code; Unifont is the last resort; a document's Times New Roman, Arial or Courier New gets its
  Liberation twin with the same widths.
- **The theme** names the interface's fonts (`font.ui`, `font.mono`); see the next section.

## Theme files

What a theme is to a GEM program -- `AP_THEME`, the redraws, drawing your own objects in it -- is in
[The AES and the VDI](#the-aes-and-the-vdi). This section is about the files. The look of everything GEM draws
(GEM.PRG's menu bar and window frames, the AES's objects and dialogs, AESXCL's widgets, the Desktop) comes from
one theme file, read by the same code everywhere (`gem/lib/theme/theme.h`, `theme.c`), so the parts cannot
disagree.

| File | What |
|---|---|
| `/System/GEM/share/themes/NAME.theme` | the themes (from `gem/themes`): `tos4`, the default, and `platinum` |
| `/System/share/themes/NAME` | each theme's GTK 3 pair (D18): TOS-X4 for tos4, Mac-OS-9 for platinum |
| `~/.config/gemx/THEME.INF` | the person's choice: `theme`, `scheme` (light or dark), `accent`, `font` (GTK's text font), `desktop` and `desktop-text` (the desktop's colours) |
| `OT_THEME`, `OT_SCHEME`, `OT_ACCENT` | environment variables that override the choice for one program |

A theme is `key = value` lines with `#` comments. Every key has a compiled-in default, so a missing key falls
back. The keys you will meet first: `label`, `scheme`, `accent`, `icons` (the Desktop's icon set), `gtk-theme`,
`font.ui` and `font.mono` (a family, style words and points at 96 dpi), and the `color.*` keys
(`color.screen`, `color.selection`, `color.window` ...); `gem/lib/theme/theme.c` lists them all. A colour may
follow the accent (`color.selected = accent`, `mix(accent, #ffffff, 0.8)`), and a theme may name its dark self
(`variant.dark = NAME`). With no choice anywhere, the theme is `tos4`.

The Settings write `THEME.INF` and call `ot_theme_changed()`; GEM.PRG reads the theme again, tells every program
(`AP_THEME`) and redraws the screen. `tests/gem/settheme.c` does the same in a few lines. GTK programs follow
their theme's pair, and the text font `THEME.INF` names. The mouse's and keyboard's settings
(`~/.config/gemx/INPUT.INF`: `dclick`, the double-click speed 0 to 4, and `blink`, the text cursor's) are told
the same way, with `AP_INPUT`.
