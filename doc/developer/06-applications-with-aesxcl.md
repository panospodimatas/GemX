# Applications with AESXCL

AESXCL is the recommended way to write a GEM application for GemX. Every application that comes with the system
(Notepad, NetSurf, Preview, Movies, Music, Calendar, Contacts, Reminders, Notes, Archives, Activity and Screenshot)
is written with it. This chapter says what AESXCL is, how a program made with it is built and run, how it gets its
words and its look from the system, and then walks through one of the system's own applications.

## What AESXCL is

AESXCL is a library of components in the style of Delphi's and C++Builder's VCL: forms, buttons, edit fields, lists,
grids, tree views, menus, timers, dialogs. Each component is made of AES objects. A form is an AES window, and its
controls are one AES object tree: a button is a `G_BUTTON`, a label a `G_STRING` or `G_TEXT`, an edit field the
AES's editor object; the components the AES has no object for (lists, grids, calendars) are drawn by AESXCL itself
as `G_USERDEF` objects. Everything is drawn in the system's current theme, so an AESXCL program looks like the rest
of GemX without doing anything for it.

AESXCL is not part of the GemX tree. It lives in the AES-X project (`github.com/panospodimatas/AES-X`, its
`aesxcl/` folder), which builds the same library for other systems too. GemX builds it with `tools/aesxcl.py`,
always from one pinned AES-X commit (the `COMMIT` line in that file), and puts it on the disk as the `gemx-aesxcl`
component (`tools/userland.list`). The design decision is D49 in `doc/plan.html`.

What a programmer gets on GemX:

| Part | Where on GemX | What it is |
|---|---|---|
| `libaesxcl.so.0` | `/System/GEM/lib` | the library, over `libaes`, `libvdi` and `libtos` |
| `aesxcl.h` | `/System/GEM/include/aesxcl` | the C API: every component, property and event |
| `aesxcl.hpp`, `aesxcl_comp.hpp` | the same | the C++ classes, C++Builder's (`TForm`, `TButton` ...) |
| `vcl.h`, `tchar.h` | the same | what a C++Builder project's files include |
| `xfm.h` | the same | the form file reader and writer (`xfm_read`, `xfm_load` ...) |
| `aesxcl-cc`, `aesxcl-c++` | `/System/bin` | `cc` and `c++` with AESXCL's headers and libraries |

The SDK reaches the disk with the Developer component (`tools/devkit.py`); see [First programs](#first-programs)
for the toolchain itself.

> AESXCL's own reference is its header. `aesxcl.h` has a comment on every call; when this chapter and the header
> disagree, the header is right.

## Building and running

The recommended command is `aesxcl-cc`. It is a small shell script that runs `cc` with
`-I/System/GEM/include/aesxcl` and links `-laesxcl -laes -lvdi -ltos` after your own arguments (and `-laxcode`,
TCodeEdit's library, when the program uses it):

```sh
aesxcl-cc -o hello hello.c
aesxcl-c++ -o hello Project1.cpp Unit1.cpp
```

`aesxcl-c++` adds `-std=c++17 -fdeclspec`: the C++ classes use `__declspec(property)` for the VCL's properties,
which clang accepts with `-fdeclspec`. If you call the compiler yourself, give it the same flags and libraries.
A program that also uses Cairo, mpv or another library adds that library's `-l` flag as usual.

The result is an ordinary Linux program that is also a GEM program: it needs `libaes.so.0`, and that is how the
Desktop knows to start it under GEM (`gem/desktop/appinfo.h`, `appinfo_gem`, counts `libaesxcl.so` among the
libraries that make a program a GEM one). Run it as [First programs](#first-programs) describes, or make it an
application bundle as [Applications and bundles](#applications-and-bundles) describes.

## A first program in C

The C API is `aesxcl.h`. Its names follow the VCL's: `ax_set_caption` is `Caption`, `AX_ALCLIENT` is `alClient`,
`ax_on_click` is `OnClick`. A program calls `ax_init`, makes its forms (the first form made is the main form),
then calls `ax_run`, which shows the main form and returns when it is closed. `ax_done` frees everything and leaves
the AES.

```c example c06_hello aesxcl aes vdi tos
#include <aesxcl.h>
#include <stdio.h>

static AxControl *name, *greeting;

/* OnClick of the Greet button and of Return (the default button) */
static void greet_click(AxControl *sender, void *data)
{
    char text[160];
    snprintf(text, sizeof(text), "Hello, %s!", ax_text(name));
    ax_set_caption(greeting, text);
}

static void quit_click(AxControl *sender, void *data)
{
    ax_close(ax_main_form());
}

int main(int argc, char **argv)
{
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "hello: no AES\n");
        return 1;
    }
    AxControl *form = ax_create(AX_FORM, NULL, "HelloForm");
    ax_set_caption(form, "Hello");
    ax_set_border_style(form, AX_BSSINGLE);
    ax_set_client_size(form, 320, 96);
    ax_set_form_position(form, AX_POSCREENCENTER);

    AxControl *label = ax_create(AX_LABEL, form, "NameLabel");
    ax_set_caption(label, "&Name:");
    ax_set_bounds(label, 12, 16, 60, 20);
    name = ax_create(AX_EDIT, form, "NameEdit");
    ax_set_bounds(name, 80, 12, 140, 24);
    ax_set_text(name, "World");
    ax_set_focus_control(label, name);          /* Alt+N puts the cursor in the field */

    AxControl *greet = ax_create(AX_BUTTON, form, "Greet");
    ax_set_caption(greet, "&Greet");
    ax_set_bounds(greet, 232, 11, 76, 26);
    ax_set_default(greet, 1);
    ax_on_click(greet, greet_click, NULL);

    greeting = ax_create(AX_LABEL, form, "Greeting");
    ax_set_bounds(greeting, 12, 56, 296, 20);

    AxControl *menu = ax_create(AX_MAINMENU, form, "MainMenu");
    AxControl *file = ax_create(AX_MENUITEM, menu, "FileMenu");
    ax_set_caption(file, "File");
    AxControl *quit = ax_create(AX_MENUITEM, file, "QuitItem");
    ax_set_caption(quit, "Quit");
    ax_set_short_cut(quit, "Ctrl+Q");
    ax_on_click(quit, quit_click, NULL);
    ax_set_menu(form, menu);                    /* the main form's menu: GEM's menu bar */

    ax_run();
    ax_done();
    return 0;
}
```

Build it with `aesxcl-cc -o hello hello.c`. Some things to notice:

- Strings are UTF-8 everywhere. An `&` in a caption marks the shortcut letter (Alt with that letter); `&&` is a
  plain `&`.
- Every control has a parent (the form, a panel, a group box) and a name. Places are in the parent's client area,
  in pixels. `ax_find(form, "Greeting")` finds a control by its name.
- The main form's main menu is GEM's menu bar at the top of the screen, as every GEM program's is. A shortcut such
  as `"Ctrl+Q"` chooses the item from the keyboard.
- The `data` pointer given with a handler comes back to it unchanged; use it instead of globals if you prefer.

## The components

`AxKind` in `aesxcl.h` lists every component. Each has the VCL class it copies:

| Group | Components (`AX_...`) | VCL classes |
|---|---|---|
| Forms and containers | `FORM`, `PANEL`, `GROUPBOX`, `TABCONTROL`, `PAGECONTROL`, `TABSHEET` | `TForm`, `TPanel`, `TGroupBox`, `TTabControl`, `TPageControl`, `TTabSheet` |
| Simple controls | `LABEL`, `BUTTON`, `EDIT`, `CHECKBOX`, `RADIOBUTTON`, `BITBTN`, `SPEEDBUTTON` | `TLabel`, `TButton`, `TEdit`, `TCheckBox`, `TRadioButton`, `TBitBtn`, `TSpeedButton` |
| Lists and text | `LISTBOX`, `CHECKLISTBOX`, `COMBOBOX`, `MEMO` | `TListBox`, `TCheckListBox`, `TComboBox`, `TMemo` |
| Ranges | `SCROLLBAR`, `TRACKBAR`, `PROGRESSBAR`, `UPDOWN` | `TScrollBar`, `TTrackBar`, `TProgressBar`, `TUpDown` |
| Views and grids | `LISTVIEW`, `TREEVIEW`, `STRINGGRID`, `DRAWGRID`, `HEADERCONTROL` | `TListView`, `TTreeView`, `TStringGrid`, `TDrawGrid`, `THeaderControl` |
| Dates and colours | `MONTHCALENDAR`, `DATETIMEPICKER`, `COLORBOX` | `TMonthCalendar`, `TDateTimePicker`, `TColorBox` |
| Bars and decoration | `TOOLBAR`, `TOOLBUTTON`, `STATUSBAR`, `SPLITTER`, `BEVEL`, `SHAPE`, `IMAGE` | `TToolBar`, `TToolButton`, `TStatusBar`, `TSplitter`, `TBevel`, `TShape`, `TImage` |
| Drawing | `PAINTBOX` | `TPaintBox`: the program draws it (`ax_on_paint`) on a canvas |
| Not visible | `TIMER`, `MAINMENU`, `POPUPMENU`, `MENUITEM`, `IMAGELIST`, `ACTIONLIST`, `ACTION` | `TTimer`, `TMainMenu`, `TPopupMenu`, `TMenuItem`, `TImageList`, `TActionList`, `TAction` |
| Dialogs | `OPENDIALOG`, `SAVEDIALOG`, `COLORDIALOG`, `FONTDIALOG`, `FINDDIALOG`, `REPLACEDIALOG` | `TOpenDialog` ... `TReplaceDialog` |

`AX_CODEEDIT` (`TCodeEdit`) is a code editor: Scintilla, drawn by AESXCL in the control, with C, C++, Pascal and
Basic colouring. It lives in a library of its own, `libaxcode.so.0` (in `/System/GEM/lib`, beside
`libaesxcl.so.0`), so that only programs that use it load Scintilla. Its functions are in `<axcode.h>`; link
`-laxcode` before `-laesxcl` (`aesxcl-cc` and `aesxcl-c++` already do, and the link only keeps it when the program
uses it). Notepad, which came first, puts Scintilla into a paint box itself (`apps/notepad/ScintillaOT.cxx`).

Components can also be made by their VCL class name, the way the language layers do:
`ax_create_component("TRadioGroup", form, "Choice")`. This also makes the classes that are built from several
controls (a radio group, a labelled edit, a value list editor, the drive, folder and file lists). Their properties
are then reached by name with `ax_member_get`, `ax_member_set` and `ax_member_call`.

Three more ways to get controls on a form exist besides making them in code:

- **Form files**, `.xfm` (next section): the form's look in a file of its own, apart from the code.
- **Grid layouts**, `ax_create_layout`: cells in columns and rows that size themselves to their contents, for
  forms whose words change length with the language.
- **GEM resources**: `ax_form_load_rsc(path, tree)` turns a dialog of a `.RSC` file made in a GEM resource editor
  into a form, its objects into components named after the editor's names; `ax_menu_from_rsc` does the same for a
  menu tree.

## Form files (.xfm)

A form file is Delphi's text form format: the same text a Delphi or C++Builder `.dfm` file has, so a form drawn in
one of those designers loads too (what AESXCL cannot set is skipped and listed). Each `object` line is a component, its class the VCL's; its properties follow as
`Name = value`; its children are nested inside it; an event names its handler.

```text
object HelloForm: TForm
  Caption = 'Hello'
  ClientWidth = 320
  ClientHeight = 96
  Position = poScreenCenter
  object NameLabel: TLabel
    Left = 12
    Top = 16
    Caption = '&Name:'
    FocusControl = NameEdit
  end
  object NameEdit: TEdit
    Left = 80
    Top = 12
    Width = 140
    Height = 24
    Text = 'World'
  end
  object Greet: TButton
    Left = 232
    Top = 11
    Width = 76
    Height = 26
    Caption = '&Greet'
    Default = True
    OnClick = GreetClick
  end
  object Greeting: TLabel
    Left = 12
    Top = 56
    Caption = ''
  end
end
```

In C, give `ax_form_load_xfm_table` the file and a table of handlers by name; or give `ax_form_load_xfm` a binder,
a function that is called for each event of the file with the handler's name and hooks it up. The binder needs no
casts, so it is the one shown here:

```c example c06_xfm aesxcl aes vdi tos
#include <aesxcl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void greet_click(AxControl *sender, void *data)
{
    AxControl *form = ax_form_of(sender);
    char text[160];
    snprintf(text, sizeof(text), "Hello, %s!", ax_text(ax_find(form, "NameEdit")));
    ax_set_caption(ax_find(form, "Greeting"), text);
}

/* each "OnX = Handler" of the form file */
static void bind(AxControl *c, const char *event, const char *handler, void *data)
{
    if (!strcmp(event, "OnClick") && !strcmp(handler, "GreetClick"))
        ax_on_click(c, greet_click, NULL);
}

/* a file beside the program: the folder of /proc/self/exe */
static void beside(char *out, size_t n, const char *file)
{
    char exe[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    exe[len > 0 ? len : 0] = 0;
    char *slash = strrchr(exe, '/');
    if (slash)
        *slash = 0;
    snprintf(out, n, "%s/%s", slash ? exe : ".", file);
}

int main(int argc, char **argv)
{
    char path[PATH_MAX + 32];
    if (ax_init(argc, argv) != 0)
        return 1;
    beside(path, sizeof(path), "Hello.xfm");
    AxControl *form = ax_form_load_xfm(NULL, path, bind, NULL);
    if (!form) {
        fprintf(stderr, "hello: %s: %s\n", path, ax_xfm_error());
        ax_done();
        return 1;
    }
    ax_run();
    ax_done();
    return 0;
}
```

The form file is read when the program runs, so keep it beside the program (a bundle holds it; `tools/axapps.py`
copies an application's `*.xfm` files into its bundle). A property AESXCL could not set is listed by
`ax_xfm_skipped()`; `ax_xfm_error()` says why a file was not read at all. `ax_form_save_xfm` writes a form back out
as `.xfm` text, and `xfm.h` reads and writes the format without making any controls, for tools.

## The C++Builder style

`aesxcl.hpp` gives the same components as C++Builder's classes: `TForm`, `TButton`, `TListBox` and the rest (the
component classes are generated into `aesxcl_comp.hpp`), with properties, events that take a member function or a
lambda, `String` (UTF-8), `Application`, `ShowMessage`, `MessageDlg`. A C++Builder project's files compile with few
changes: `vcl.h` and `tchar.h` give what its main file expects, and `_tWinMain` becomes the program's `main`.

The three files of a one-form project, shown together:

```c++
// Unit1.h
#ifndef Unit1H
#define Unit1H
#include <vcl.h>

class TForm1 : public TForm
{
__published:
    TEdit *NameEdit;
    TButton *Greet;
    TLabel *Greeting;
    void __fastcall GreetClick(TObject *Sender);
public:
    __fastcall TForm1(TComponent *Owner);
    AX_PUBLISHED(TForm1, AX_FIELD(NameEdit) AX_FIELD(Greet) AX_FIELD(Greeting) AX_HANDLER(GreetClick))
};
extern TForm1 *Form1;
#endif

// Unit1.cpp
#include <vcl.h>
#include "Unit1.h"

TForm1 *Form1;

__fastcall TForm1::TForm1(TComponent *Owner) : TForm(Owner)
{
    LoadForm(this, "Unit1.dfm");
}

void __fastcall TForm1::GreetClick(TObject *Sender)
{
    Greeting->Caption = "Hello, " + NameEdit->Text + "!";
}

// Project1.cpp
#include <vcl.h>
#include <tchar.h>
#include "Unit1.h"

int WINAPI _tWinMain(HINSTANCE, HINSTANCE, LPTSTR, int)
{
    Application->Initialize();
    Application->CreateForm(__classid(TForm1), &Form1);
    Application->Run();
    return 0;
}
```

The form's look is its `.dfm` (or `.xfm`) file, loaded at run time by `LoadForm`. C++Builder finds a form's fields
and handlers by its own run-time type information, which standard C++ does not have, so the class says them once
in `AX_PUBLISHED`: `AX_FIELD` for each component the form file names, `AX_HANDLER` for each handler. Build with
`aesxcl-c++ -o hello Project1.cpp Unit1.cpp`, and keep `Unit1.dfm` where `LoadForm` looks for it (the path is the
one you give it).

AES-X's own C++Builder project (`aesxcl/demo/cpp`: `Project1.cpp`, `Unit1.cpp`, `Unit1.h`, `Unit1.dfm`) is the
fuller example; `tools/aesxcl.py` builds it as `CPPDEMO.PRG` for the gate ax0.

## Pascal and Basic

AES-X also has gxPascal (Object Pascal in the Delphi style) and gxBasic (Visual Basic 6 style forms and code), both
over the same components and the same `.xfm` forms. They are AES-X's (its `lang/` folder) and are **not** built for
GemX: GemX's SDK has AESXCL's C and C++ layers only. On GemX, write AESXCL programs in C or C++.

## Events and handlers

Every event is set with an `ax_on_...` call: the control, the handler, and a pointer of yours that comes back to
the handler. Most handlers are an `AxNotifyEvent`, `void fn(AxControl *sender, void *data)`. The others pass what
the event needs:

| Event | Set with | Handler gets |
|---|---|---|
| `OnClick`, `OnDblClick` | `ax_on_click`, `ax_on_dbl_click` | the control |
| `OnChange` | `ax_on_change` | an edit's text changed |
| `OnEnter`, `OnExit` | `ax_on_enter`, `ax_on_exit` | the focus came or went |
| `OnKeyPress` | `ax_on_key_press` | the character (Unicode); set it to 0 to eat it |
| `OnKeyDown` | `ax_on_key_down` | GEM's key word (scan code and ASCII) and the shift state |
| `OnClose` | `ax_on_close` | a form's close action (`AX_CA...`) to change |
| `OnCloseQuery` | `ax_on_close_query` | a flag: clear it to keep the form open |
| `OnTimer` | `ax_on_timer` | a timer's tick (`ax_set_interval`, then `ax_set_enabled` to start it) |
| `OnPaint` | `ax_on_paint` | a paint box to draw, its canvas ready |
| `OnMouseDown`, `OnMouseMove`, `OnMouseUp`, `OnMouseWheel` | `ax_on_mouse_...` | the button, shift state and place |
| `OnLanguageChange` | `ax_on_language_change` | a form, after the language changed |

All handlers run on the program's one thread, from inside `ax_run`. Keep them short: while one runs, no other
event is handled and no form is redrawn. Work that takes a while goes in steps from a timer (Screenshot, below, does
this), or in a thread of your own that only sets a flag a timer reads (Movies does this with mpv's threads). Never
call AESXCL from another thread.

A modal form is shown with `ax_show_modal`, which returns the modal result of the button that closed it (a button's
`ax_set_modal_result`). The message box is `ax_message_dlg(text, AX_MTCONFIRMATION, AX_MBYES | AX_MBNO)`, which
returns an `AX_MR...` value; `ax_show_message` is the one-button kind. The open and save dialogs are components:
make an `AX_OPENDIALOG`, set its filter and file name, and call `ax_execute`, which returns 1 when the person chose
a file. On GemX they are the AES's file selector (`fsel_exinput`).

The clipboard is the AES's scrap, shared with every GEM program: `ax_clipboard_text`, `ax_clipboard_set_text`,
`ax_clipboard_picture`, and an edit field's `ax_cut_to_clipboard`, `ax_copy_to_clipboard`,
`ax_paste_from_clipboard`.

A program that has its own `evnt_multi` loop, as classic AES programs do, can still use AESXCL's forms: it passes
each answer of `evnt_multi` to `ax_evnt`, which handles what belongs to AESXCL's windows and clears those bits.
`ax_evnt_timeout` gives the timeout to wait with. Most programs should use `ax_run` instead.

## The application's life

An AESXCL program goes through the same steps every time. The system's applications all follow this order:

1. `ax_init(argc, argv)` connects to GEM (it is `appl_init` underneath). It returns non-zero when there is no AES,
   for instance when the program was started outside a GEM session; end then, with a message on standard error.
2. Load the words: `ax_lang_load(dir)` with the folder holding `strings.msg` and `po/` (next section).
3. Make the forms: in code, from `.xfm` files, or both. The first form made is the main form.
4. Set the words of what you made in code, and register the same function with `ax_on_language_change`.
5. `ax_run()` shows the main form and handles events until the main form closes or a handler calls
   `ax_terminate()`. Hiding the main form (`ax_hide`) does not end the program.
6. `ax_done()` frees every form and leaves the AES. Then return from `main`.

A form that should ask before it closes (unsaved work) sets `ax_on_close_query` and clears the flag when the person
says no. `ax_close` closes a form as its closer does; closing the main form ends `ax_run`.

## Language and theme

GemX lets the person change the language and the theme while programs run. The AES tells every program with a
message, `AP_LANG` or `AP_THEME`, and AESXCL handles both in its loop, so an AESXCL program follows without code of
its own for the forms it loaded from files.

**Words.** A program keeps its words by id. The English ones are in `strings.msg`, one `ID  text` line each (C
comments allowed); every other language is a gettext `.po` file, `po/LL.po`, whose `msgid` is the id:

```text
/* hello's words, English */
TXT_HELLO           Hello
TXT_GREETING        Hello, %s!
```

`ax_lang_load(dir)` reads `dir/strings.msg` and the `.po` of the language in effect (`pt_BR`, then `pt`).
`ax_tr("TXT_GREETING")` gives the word in that language, else the English, else the id itself; the pointer stays
valid. A translation whose `printf` conversions differ from the English's is not used (`ax_lang_rejected` counts
them), so a word may safely be a format string. A form loaded from an `.xfm` file is translated as it loads: its
ids are the form's and control's names with the property, `"HelloForm.Caption"`, `"HelloForm.Greet.Caption"`, in
the same `.po` files.

When `AP_LANG` comes, AESXCL changes the language (the AES has already set `LANG`), translates every form loaded
from a file again, and then calls each form's `OnLanguageChange`. Whatever the program made or captioned in code
must be set again there. The usual way is one function that sets every word, called once after the form is made
and registered with `ax_on_language_change`; Screenshot's `relabel`, below, is such a function.

The system's applications take their words only from free projects' translators, never from machine translation;
[Languages and keyboards](#languages-and-keyboards) says how the `.po` files are made and where packs live.

**Theme.** AESXCL draws with the colours and fonts of the AES theme in force. On `AP_THEME` it draws every open
form again in the new theme. A program does nothing for this, as long as it uses the theme's colours: leave a
control's colour and font colour at `AX_CLNONE` (the default), which means "the theme's".

## Tracing with AXTRACE

Set `AXTRACE=1` in the environment and AESXCL writes one line on standard output for each thing its forms do:

```text
AESXCL: form Form1 "Notepad" at 120,80 640x480, work 121,100 638x459
AESXCL: control Form1.Button1 TButton "OK" at 300,400 75x25
AESXCL: menu bar "notepad" "File" "Edit" "Help"
AESXCL: click Form1.Button1
AESXCL: language "el"
AESXCL: theme TOS4
AESXCL: hint Form1.Button1 "Saves the file" at 310,440
AESXCL: form Form1 closed
AESXCL: ended
```

(These are the examples in AESXCL's `ax_trace.c`.) A name is the form's and the control's, joined by a dot; a
text is in quotes. Places are the screen's. A form's controls are listed when it opens and again when it is laid
out anew. Any value of `AXTRACE` other than empty or `0` turns it on.

The trace is how the gates drive AESXCL programs: ax0 reads where each control is and clicks it, and the
application gates read each application's lines (see [Testing and gates](#testing-and-gates)). The system's
applications follow a convention worth copying: with `AXTRACE` set they also print their own lines, prefixed with
the program's name in capitals (`SCREENSHOT: saved ...`), saying what they did. A test can then wait for a line
instead of guessing at times.

## A worked example: Screenshot

`apps/screenshot/screenshot.c` is the smallest of the system's applications, about 300 lines, and has every part
an application needs: a form made in code, a menu, a timer, its words in a pack, a command line, and trace lines.
Open it beside this section.

**The files.** The application is one folder, `apps/screenshot`:

| File | What it is |
|---|---|
| `screenshot.c` | the program |
| `icon.txt` | its icon, a 32 by 32 text map (`tools/mkicons.py`) |
| `res/res_screenshot/strings.msg` | its English words |
| `po/LL.po` | its words in each other language |

`tools/axapps.py screenshot` compiles it with `-laesxcl -laes -lvdi -ltos` (and `-lcairo`, from that file's `LIBS`
table) into `Screenshot.axf/Screenshot.prg`, copies the words to the bundle's `lang/strings.msg` and `lang/po/`,
and writes `Screenshot.inf` and the icon (`tools/gemx.py`'s `system_bundle`). The bundle goes to
`/System/GEM/Applications`.

**The state.** One static struct, `app`, holds every control the program needs again (`form`, `what`, `wait`,
`status`, `timer`, the menu items) and its own state. There is no other global.

**`main`.** It reads `AXTRACE` and the command line first, because `-now` takes a picture with no window at all.
Then `ax_init`; on failure it prints `SCREENSHOT: no AES` and returns 1. `words()` finds the bundle's `lang` folder
beside the program (`readlink("/proc/self/exe")`) and calls `ax_lang_load` on it. `make_form()` builds the form;
`ax_run()` runs it; `ax_done()` ends it.

**`make_form`.** The form is made in code: `ax_create(AX_FORM, NULL, "ScreenshotForm")`, a single border, a fixed
client size. Each control is created with its parent and a name, then placed with `ax_set_bounds`. A combo box in
drop-down-list style (`AX_CSDROPDOWNLIST`) chooses the whole screen or the front window; a check box asks for a
5-second wait; two buttons, Take (the default button) and Open in Preview, have `ax_on_click` handlers. The main
menu has File with Take screenshot (`Ctrl+T`) and Quit (`Ctrl+Q`), and `ax_set_menu` makes it GEM's menu bar.
Note that the menu item and the button share one handler, `on_take`.

No caption is set while the controls are made. `make_form` ends by calling `relabel(NULL, NULL)` once and then
`ax_on_language_change(f, relabel, NULL)`, so every word is set in one place, now and again whenever the language
changes. `relabel` remembers the combo box's choice, empties it, adds the two items in the new language and puts
the choice back, so a language change does not lose what the person picked.

**Long work.** Taking the picture must wait until Screenshot's own window is off the screen, and perhaps 5 seconds
more. A handler must not sleep, so `start()` hides the form, sets `app.state` and a count of milliseconds, and
returns. A timer (`AX_TIMER`, every 50 ms, `ax_on_timer`) counts down; when it reaches zero, `on_tick` takes the
picture, writes the PNG with Cairo, sets the status line and shows the form again. This is the pattern for any
work that must wait without blocking the program.

**Other programs.** Open in Preview starts `/Applications/Preview.axf/Preview.prg` with the file as its argument
(`posix_spawn`). An application finds another by its bundle's path in `/Applications`.

**Tracing.** `trace()` prints `SCREENSHOT: ...` lines when `AXTRACE` is set: ready, taking, saved, shown, ended.
The application gates wait for these lines.

The other applications are larger but built the same way. Read them in this order: Activity (a list view and a
timer), Archives (libarchive, a progress bar), Notes (a list box and a memo), Movies (a paint box fed by libmpv's
frames), Calendar, Contacts and Reminders (`apps/pimui`, the accounts and sync they share,
over libpim), NetSurf (a web page drawn in a paint box by NetSurf's engine), and Notepad (C and C++: Scintilla in a
paint box, built by `tools/axnotepad.py`).

## Adding an application to the system

A new application of the system's own follows Screenshot's shape:

1. Make `apps/NAME` with `NAME.c` (or several `.c` files), `icon.txt`, `res/res_NAME/strings.msg` and `po/`.
2. Add `NAME` to `APPS` in `tools/axapps.py`; its extra libraries to `LIBS`; the documents it opens to `TYPES`
   (they become the `types` line of its `.inf`).
3. Its bundle is named after it with a capital (`Name.axf/Name.prg`); `NATURAL` gives a name of its own capitals.
4. Add its program to the `gemx-aesxcl` line of `tools/userland.list` if the slot check should look for it.
5. Give it trace lines, and a gate that reads them ([Testing and gates](#testing-and-gates)).
