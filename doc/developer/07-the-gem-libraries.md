# The GEM libraries

Besides AESXCL, GemX carries the libraries Atari programmers wrote GEM programs with, and the ones Borland's
programmers knew from the PC: CF-Lib, WinDom and FlyDials for GEM dialogs and windows, the BGI and `<conio.h>` from
Turbo C, Turbo Vision for text-mode applications, and a Pure C profile that compiles old Pure C and Turbo C sources
unchanged. They exist so that existing programs and existing habits carry over. For a new GEM application, use
AESXCL ([Applications with AESXCL](#applications-with-aesxcl)); for plain AES and VDI calls, see
[The AES and the VDI](#the-aes-and-the-vdi).

## Which one to choose

| You have or want | Use | Link with |
|---|---|---|
| a new GEM application | AESXCL | `-laesxcl -laes -lvdi -ltos` (`aesxcl-cc`) |
| plain AES and VDI calls, gemlib's names (`<gem.h>`, `mt_` calls) | gemlib | `-lgem -laes -lvdi` |
| a program written for CF-Lib (window dialogs, pop-ups, alerts) | CF-Lib | `-lcflib -lgem -laes -lvdi` |
| a program written for WinDom (windows with handlers, forms in windows) | WinDom | `-lwindom -lgem -laes -lvdi` |
| a Pure C program using FlyDials (flying dialogs, list boxes) | FlyDials and the Pure C profile | `-lflydial -laes -lvdi` |
| Turbo C graphics (`<graphics.h>`) | the BGI | `-lgraphics -laes -lvdi -ltos` |
| Turbo C's text console (`<conio.h>`) | libtos | `-ltos` |
| a text-mode application with menus and dialogs, for the Console or SSH | Turbo Vision | `-ltvision` |
| an old Pure C or Turbo C source with `int` bindings | the Pure C or Turbo C profile | as the source needs |

All of them are built for GemX from their own sources, with patches kept small and marked `__GEMX__`. The four GEM
libraries are built by `tools/gemlibs.py` into `/System/GEM/lib` (`libcflib.so.0`, `libwindom.so.0`,
`libflydial.so.0`, `libgraphics.so.0`), their headers into `/System/GEM/include`; Turbo Vision is built by
`tools/tvision.py` into `/System/lib/libtvision.so.0`, its headers into `/System/include/tvision`. The headers reach
the disk with the Developer component (`tools/devkit.py`), and the libraries with the system.

Each third-party library has a `README.GemX` in its folder under `third_party/` saying where its source came from,
what was kept and every change made. Read it before you rely on a detail of the library's behaviour.

> Some `README.GemX` files and headers still use the names of the edition the libraries were first ported for:
> `CFLIB.SLB`, `WINDOM.SLB`, `BGI.SLB`, `otcc -mcompat=purec`, `tools/build.py`. On GemX these are the shared
> libraries named above and the compiler flags given in this chapter.

## CF-Lib

CF-Lib is Christian Felsch's GEM library as FreeMiNT keeps it (LGPL-2.1; `third_party/cflib`): dialogs in windows
(`MDIAL`, `simple_mdial`), alerts in windows (`do_walert`), pop-ups, keyboard shortcuts in menus and dialogs, file
and path helpers, and the font and colour selectors. On GemX its colour pop-up and font selector are the AES's own,
so they look like the rest of the system. `init_app` does the usual start for you: `appl_init`, a VDI workstation,
the system fonts, and the resource file if you name one.

```c example c07_cflib cflib gem aes vdi tos
#include <cflib.h>

int main(void)
{
    init_app(NULL);                     /* no resource file */
    short b = do_walert(1, 2, "[1][CF-Lib on GemX:|an alert in a window.][ OK |Cancel]", " Hello ");
    exit_app(b == 1 ? 0 : 1);           /* leaves the AES, ends the program */
    return 0;
}
```

Build it with `cc -o cfhello cfhello.c -lcflib -lgem -laes -lvdi -ltos`. CF-Lib's own demo (`third_party/cflib/demo`)
is built by `tools/gemlibs.py demos` as `CFDEMO.PRG` and run by the gate gemlib0; it shows most of the library.

## WinDom

WinDom 2.0.1 (LGPL; `third_party/windom`) manages windows for you: each window has handlers for its messages,
forms and toolbars live inside windows, and its own object types (3D buttons, tabs, titled boxes) are drawn by the
AES in the theme. A program starts with `ApplInit`, which fills the global `app` with the desktop's size, and runs
`EvntWindom` until its last window is gone:

```c example c07_windom windom gem aes vdi tos
#include <stdlib.h>
#include <windom.h>

int main(void)
{
    ApplInit();
    WINDOW *win = WindCreate(NAME | MOVER | CLOSER, app.x, app.y, app.w, app.h);
    WindOpen(win, app.x + 40, app.y + 40, app.w / 2, app.h / 2);
    WindSetStr(win, WF_NAME, "WinDom on GemX");
    while (wglb.first)                  /* until the last window is closed */
        EvntWindom(MU_MESAG);
    ApplExit();
    return EXIT_SUCCESS;
}
```

Build it with `cc -o wdhello wdhello.c -lwindom -lgem -laes -lvdi -ltos`. WinDom's first tutorial
(`third_party/windom/examples/tut-1-1.c`) and its demo (`third_party/windom/demo`) are built as `TUT11.PRG` and
`WDDEMO.PRG` for the gate gemlib0. WinDom loads resources through the AES, whose objects on GemX are 32 bytes
rather than the Atari's 24; the patches for this are listed in its `README.GemX`.

## FlyDials and the Pure C profile

FlyDials is Julian F. Reschke's dialog library (MIT; `third_party/flydials`): flying dialogs, keyboard
shortcuts, pop-ups, list boxes, and alerts with images. Its sources, and most programs that use it,
are Pure C programs of the 1990s, so FlyDials is built and used with the **Pure C profile**.

The profile is a set of headers in `gem/lib/compat` that give an old source what Pure C gave it:

- `<compat/purec.h>`, included ahead of every source: `__PUREC__` and `__TOS__` defined, `cdecl` and `pascal`
  defined away;
- `compat/purec/<aes.h>` and `<vdi.h>`: GemX's AES and VDI bindings with Pure C's `int` parameters. On a 68000,
  `int` was 16 bits; GemX's native bindings take `short`. `tools/gen-purec.py` makes these two headers from the
  native ones: each function that has a `short` becomes a macro for an inline wrapper that converts values and
  copies arrays in and out. The program's `OBJECT`, `MFDB` and the other structures stay the native ones, so a
  source that uses their fields compiles unchanged;
- `compat/purec/<tos.h>`, `<ext.h>`, `<linea.h>` and `<string.h>`: GemX's versions of those Pure C headers.

On GemX they are in `/System/GEM/include/compat`. Compile a Pure C source with the profile's headers first and
`compat/purec.h` forced in. `tools/gemlibs.py` builds FlyDials' two test programs this way, with these flags (its
`PUREC_FLAGS`, which quieten what was normal C in 1990):

```sh
cc -std=gnu89 -Wno-implicit-int -Wno-implicit-function-declaration -Wno-int-conversion \
   -Wno-incompatible-pointer-types -Wno-return-type -Wno-pointer-sign -fno-strict-aliasing \
   -I/System/GEM/include/compat/purec -include compat/purec.h \
   -o flytest flytest.c -lflydial -laes -lvdi
```

A FlyDials program then looks as it did on the Atari (from `third_party/flydials/test/flytest.c`):

```c
#include <aes.h>
#include <vdi.h>
#include <stdlib.h>
#include <flydial/flydial.h>

int main(void)
{
    int choice;

    appl_init();
    graf_mouse(ARROW, NULL);
    DialInit(malloc, free);
    choice = DialAlert(ImInfo(), "FlyDials on GemX|an alert with its image|and two buttons", 1, "[Cancel|[OK");
    DialExit();
    appl_exit();
    return choice == 1 ? 0 : 1;
}
```

This example is not compiled by the book's check: `<flydial/flydial.h>` includes Pure C's `<tos.h>`, which only the
profile's folder has. FlyDials' `FLYTEST.PRG` and `FLYSHOW.PRG` (`third_party/flydials/test`) are the programs the
gate gemlib0 runs.

The **Turbo C profile** is one header, `<compat/turboc.h>`, forced in with `-include compat/turboc.h`. It gives
Turbo C 2.01's keywords (`far`, `near`, `huge`, `interrupt`, all empty), `__TURBOC__`, and the `<stdlib.h>` and
`<string.h>` names Turbo C had and musl has not (`random(n)`, `randomize()`, `max`, `min`, `stricmp`, `ltoa`,
`strrev` and more). `__MSDOS__` is not defined: GemX has no DOS, and a source's DOS parts (`int86`, `<dos.h>`) do
not build. Its console is `<conio.h>` and its graphics `<graphics.h>`, below.

## The BGI

`<graphics.h>` is Turbo C's Borland Graphics Interface drawn in a GEM window (`gem/lib/bgi`, `libgraphics.so.0`).
`initgraph` opens the window: VGA's 640 by 480 in sixteen colours, or what the screen has room for (`getmaxx` and
`getmaxy` say which). The picture is kept by the library, one byte a pixel, and the rows that changed are copied to
the window at most fifty times a second and whenever the program waits in `getch`, `kbhit` or `delay`. Text comes
from the system's fonts through FreeType; no `.BGI` driver or `.CHR` font file is needed, so the path given to
`initgraph` is ignored. While the window is open, `getch` and `kbhit` take the window's keys.

```c example c07_bgi graphics aes vdi tos
#include <conio.h>
#include <graphics.h>
#include <stdio.h>

int main(void)
{
    int driver = DETECT, mode, err;

    initgraph(&driver, &mode, "");
    err = graphresult();
    if (err != grOk) {
        printf("bgi: %s\n", grapherrormsg(err));
        return 1;
    }
    setcolor(YELLOW);
    rectangle(10, 10, getmaxx() - 10, getmaxy() - 10);
    setfillstyle(SOLID_FILL, BLUE);
    fillellipse(getmaxx() / 2, getmaxy() / 2, 120, 80);
    setcolor(WHITE);
    outtextxy(20, 20, "BGI on GemX: press a key");
    getch();
    closegraph();
    return 0;
}
```

Build it with `cc -o bgihello bgihello.c -lgraphics -laes -lvdi -ltos`. An old Turbo C source (one with `main()`
and no return type) builds with the Turbo C profile, as `tools/gemlibs.py` builds `gem/lib/bgi/bgitest.c`:

```sh
cc -std=gnu89 -Wno-implicit-int -Wno-implicit-function-declaration -Wno-int-conversion \
   -Wno-incompatible-pointer-types -Wno-return-type -Wno-pointer-sign -fno-strict-aliasing \
   -funsigned-bitfields -include compat/turboc.h -o bgitest bgitest.c -lgraphics -laes -lvdi -ltos
```

## conio

`<conio.h>` is Turbo C's text console (`lib/tos/conio.c`, part of `libtos`): `clrscr`, `gotoxy`, `textcolor`,
`textbackground`, `cputs`, `cprintf`, `getch`, `kbhit`, `window` and the rest. It writes VT52 through GEMDOS's
console and reads keys the same way, so a conio program is a console program: it runs in a Console window (80 by
25) or an SSH session. The colours are the PC's sixteen. `getch` gives a key's character, and for a key without one,
0 and then its scan code, as Turbo C did.

```c example c07_conio tos
#include <conio.h>

int main(void)
{
    clrscr();
    textcolor(YELLOW);
    gotoxy(10, 5);
    cputs("conio on GemX");
    textcolor(LIGHTGRAY);
    gotoxy(10, 7);
    cputs("Press a key...");
    int k = getch();
    gotoxy(10, 9);
    cprintf("Key %d. Bye.\r\n", k);
    return 0;
}
```

Build it with `cc -o conhello conhello.c -ltos`. [The TOS layer](#the-tos-layer) describes the console underneath.

## Turbo Vision

Turbo Vision is magiblot's port of Borland's text-mode application framework (MIT; `third_party/tvision`): menus,
windows, dialogs, list boxes and an editor, drawn in a terminal. On GemX it runs in a Console window or an SSH
session, not in a GEM window. GemX has its own platform layer for it (`third_party/tvision/gemx/gemx.cpp`): ANSI
output in 256 colours (24-bit with `COLORTERM=truecolor`, 16 with `TERM=linux`, `vt100`, `ansi` or `dumb`), xterm's
keys and mouse, the terminal set raw while the program runs and given back at its end. It needs no terminfo
database, which GemX does not have.

A program includes `<tvision/tv.h>` after the `Uses_` defines of the classes it needs, and links `-ltvision`.
Upstream's `hello.cpp` is the smallest whole program; GemX builds it as `tvhello` and carries `tvdemo` and `tvedit`
too:

```sh
c++ -o hello hello.cpp -ltvision
```

A program written for Borland's Turbo Vision that includes Borland's own headers (`<dir.h>`, `<dos.h>` ...) adds
`-I/System/include/tvision/compat/borland`. The gate tvision0 runs the examples (`tests/qemu/tvision0.py`).

## gemlib

All the libraries above sit on GemX's AES and VDI bindings (`libaes`, `libvdi`) and, for CF-Lib and WinDom, on
gemlib (`gem/lib/gemlib`, `libgem.so.0`): `<gem.h>`, the `mt_` calls that take the program's own `global[]`, the
`GRECT` helpers (`rc_intersect`, `grect_to_array`), and gemlib's names for the AES's constants. A program written
for gemlib on the Atari includes `<gem.h>` and links `-lgem -laes -lvdi`; `tests/gem/gemlibt.c` is one.
[The AES and the VDI](#the-aes-and-the-vdi) covers these bindings.
