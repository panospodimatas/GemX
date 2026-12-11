# First programs

This chapter gets three small programs built and running: one for the console, one for GEM and one with AESXCL.
On the way it shows the compilers, where the SDK's headers and libraries are, and the flags that harden every
GemX program.

## The toolchain

GemX is built with LLVM alone (D3): clang for C and C++, lld as the linker, compiler-rt for the compiler's run-time
functions, libunwind for exceptions and libc++ as the C++ library. The C library is musl. The target is
`x86_64-linux-musl`, and a program's interpreter is GemX's own loader, `/System/lib/ld-musl-x86_64.so.1`.

There are two places to build a GemX program:

- **On GemX itself**, with the Developer component: clang, lld, the LLVM tools, GNU make and the SDK, in the
  system slot. This is the recommended way to write programs for GemX.
- **On the Windows build host**, with the same compilers the system itself is built with. This is how GemX's own
  programs are made, and it is what you use when you work on GemX.

Both use the same LLVM release (clang 23) and the same headers, so a source that builds in one place builds in
the other.

## Building on GemX

The Developer component (`tools/devkit.py`, plan step X9e) puts the toolchain into the system slot when the slot
image is built with it; the `dev0` disk (`py -I tools\mkdisk.py dev0`) is one such. It gives you:

| Command | What it is |
|---|---|
| `cc`, `clang` | the C compiler (`c++`, `clang++` for C++; `cpp`, `clang-cpp` the preprocessor) |
| `ld`, `ld.lld` | the linker |
| `ar`, `nm`, `ranlib`, `strip`, `objcopy`, `objdump`, `readelf`, `size`, `strings`, `addr2line` | the LLVM tools under their usual names (and as `llvm-ar` ...) |
| `make` | GNU make |
| `aesxcl-cc`, `aesxcl-c++` | `cc` and `c++` with AESXCL's headers and libraries added |

clang reads its defaults from `/System/bin/x86_64-unknown-linux-musl.cfg`, which adds three things to every
command: GemX's loader as the program's interpreter, `-isystem /System/GEM/include` and `-L/System/GEM/lib`. So
GEM's headers and libraries need no `-I` or `-L` of your own: name the libraries and build.

```sh
cd ~/Developer
cc -O2 -Wall -o hello hello.c -ltos
./hello
```

Build in `~/Developer` (or in `~/Developer/Exact` for a source tree that needs case-sensitive names). The
system's folders are read-only, and `/usr/local` does not exist.

The libraries you are most likely to link:

| Library | Link with | What for |
|---|---|---|
| libtos | `-ltos` | GEMDOS, the BIOS, the XBIOS, MiNT's calls, `<conio.h>`, `<sound.h>`, `<gemxsys.h>` |
| libvdi | `-lvdi` | the VDI |
| libaes | `-laes` | the AES |
| libgem | `-lgem` | gemlib's `<gem.h>` and its `mt_` calls (for programs written for gemlib) |
| libaesxcl | `-laesxcl` | AESXCL's components |

A GEM program links `-laes -lvdi -ltos`, in that order, as GemX's own Console window does.

## Cross-building on the Windows host

On the build host, GemX's compilers and flags are the environment `tools/pkg.py` makes (`tool_env()`): llvm-mingw's
clang with `--target=x86_64-linux-musl`, the sysroot in `D:\claudelocal\gemx\sysroot\x86_64`, compiler-rt,
libunwind and lld, GemX's loader, and the hardening flags. Every tool that builds a GemX program uses it, and the
simplest way for you to do the same is `tools/gemx.py`'s `program()` function, which compiles and links a program
with that environment, the TOS layer's headers and `-fPIE -pie`:

```python
# mybuild.py -- run from the top of the GemX tree: py -I mybuild.py
import os, sys
sys.path.insert(0, 'tools')
import gemx

gem = os.path.join(gemx.OUT, 'gem')        # out\gemx\gem: libaes, libvdi, libgem (tools/gemx.py gem)
# a TOS program
gemx.program([r'D:\work\hello.c'], r'D:\work\hello', ['-ltos'])
# a GEM program: GEM's headers too (gem_flags), and its libraries
gemx.program([r'D:\work\gemhello.c'], r'D:\work\gemhello.prg',
             ['-L' + gem, '-Wl,-rpath-link,' + gem, '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
```

The libraries must have been built first (`py -I tools\gemx.py libtos` and `py -I tools\gemx.py gem`; for AESXCL
`py -I tools\aesxcl.py`). [Building the system](#building-the-system) explains these tools.

To run a console program built this way, `tools/gxrun.py` boots a GemX test machine in QEMU and runs the program
there over SSH, with its output and exit code passed back:

```sh
py -I tools\gxrun.py start
py -I tools\gxrun.py D:\work\hello some arguments
py -I tools\gxrun.py stop
```

The machine is a copy of the `base0` gate's disk, so that must exist (`py -I tools\mkdisk.py base0`). It has no
display: use it for console programs, and test GEM programs on a machine with GEM, as
[Testing and gates](#testing-and-gates) describes.

## The SDK's headers

With the Developer component, `/System/include` has musl's, Linux's and libc++'s headers and those of every
library on the system. GEM's and GemX's own are in `/System/GEM/include`:

| Header | What it declares | Library |
|---|---|---|
| `<osbind.h>` | GEMDOS, the BIOS and the XBIOS by their Atari names | `-ltos` |
| `<mintbind.h>` | FreeMiNT's GEMDOS calls, `Slbopen` | `-ltos` |
| `<gemerror.h>` | GEMDOS's error codes | -- |
| `<basepage.h>` | the program's basepage, `_base` | `-ltos` |
| `<gemxsys.h>` | GemX's own calls: version, the program's path and name, its data folder, the `.INF` reader | `-ltos` |
| `<conio.h>` | Turbo C's console | `-ltos` |
| `<sound.h>`, `<falcon.h>` | sound streams; the Falcon's sound calls in lower case | `-ltos` |
| `<linea.h>` | Line-A | `-ltos` |
| `<mint/cookie.h>` | `Getcookie` | `-ltos` |
| `<aes.h>` | the AES | `-laes` |
| `<vdi.h>` | the VDI | `-lvdi` |
| `<gem.h>`, `<gemx.h>`, `<mt_gem.h>` | gemlib's interface | `-lgem` |
| `<aesxcl/aesxcl.h>` | AESXCL (with `aesxcl-cc`, simply `<aesxcl.h>`) | `-laesxcl` |

The Reference's *Libraries and headers* lists every header and what is in it.

## Hello from the TOS layer

The first program uses GEMDOS to write to the console, reads the date the TOS way, and asks GemX who it is. It
needs only libtos.

```c example c03_hello_tos tos
#include <stdio.h>
#include <osbind.h>
#include <gemxsys.h>

int main(void)
{
    char name[64] = "";
    long date = Tgetdate();                     /* TOS's packed date */

    Cconws("Hello from the TOS layer\r\n");     /* GEMDOS: a string to the console */
    ot_appname(name, sizeof name);              /* this program's name */
    printf("I am %s, on GemX %s\n", name, ot_version());
    printf("Today is %02ld.%02ld.%ld\n", date & 31, (date >> 5) & 15, 1980 + ((date >> 9) & 127));
    return 0;
}
```

Build it and run it in the Console window:

```sh
cc -O2 -Wall -o hello hello.c -ltos
./hello
```

The program is an ordinary Linux program that also calls GEMDOS: `Cconws` and `printf` both write to the
terminal. Give it the extension `.tos` (or `.ttp`) and the Desktop runs it too, in a console window that stays
open for a key when the program ends.

## Hello from GEM

A GEM program needs a display server, so it runs inside a session: start it from the Console window, which is
itself a GEM program, or from the Desktop. This one opens a window, draws a line of text in it whenever the AES
asks, and ends when you close the window. [The AES and the VDI](#the-aes-and-the-vdi) explains every call.

```c example c03_hello_gem aes vdi tos
#include <stddef.h>
#include <aes.h>
#include <vdi.h>

static short vh, win;

static void redraw(const GRECT *dirty)
{
    short x, y, w, h;
    wind_get(win, WF_WORKXYWH, &x, &y, &w, &h);
    short clip[4] = { dirty->g_x, dirty->g_y, (short)(dirty->g_x + dirty->g_w - 1),
                      (short)(dirty->g_y + dirty->g_h - 1) };
    short area[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };

    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    vs_clip(vh, 1, clip);
    vsf_color(vh, WHITE);
    vsf_interior(vh, FIS_SOLID);
    v_bar(vh, area);
    vst_color(vh, BLACK);
    v_gtext(vh, (short)(x + 16), (short)(y + 32), "Hello from GEM on GemX");
    vs_clip(vh, 0, clip);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

int main(void)
{
    if (appl_init() < 0)
        return 1;                               /* no GEM: not inside a session */
    short wc, hc, wb, hb;
    vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57];
    v_opnvwk(in, &vh, out);

    win = wind_create(NAME | CLOSER | MOVER, 0, 0, 2000, 2000);
    wind_set_str(win, WF_NAME, "Hello");
    wind_open(win, 100, 100, 360, 120);

    for (;;) {
        short msg[8];
        evnt_mesag(msg);
        if (msg[3] != win)
            continue;
        if (msg[0] == WM_REDRAW)
            redraw(&(GRECT){ msg[4], msg[5], msg[6], msg[7] });
        else if (msg[0] == WM_TOPPED)
            wind_set(win, WF_TOP, 0, 0, 0, 0);
        else if (msg[0] == WM_MOVED)
            wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        else if (msg[0] == WM_CLOSED)
            break;
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
```

```sh
cc -O2 -Wall -o hello.prg gemhello.c -laes -lvdi -ltos
./hello.prg
```

Run from the Console window, the program connects to your session's `GEM.PRG` and its window opens beside the
others. Double-click `hello.prg` on the Desktop and it runs the same way: the Desktop sees from the program's file
that it uses the AES and starts it under GEM rather than in a console window.

## Hello from AESXCL

AESXCL is the SDK's component library: forms, buttons, labels, edit fields, menus, grids and the rest of the VCL's
controls, built as AES objects. It is what the system's own applications use, and
[Applications with AESXCL](#applications-with-aesxcl) covers it in depth. The smallest AESXCL program is a form
with a label and a button:

```c example c03_hello_aesxcl aesxcl aes vdi tos
#include <stddef.h>
#include <aesxcl.h>

static AxControl *form, *label;

static void hello_click(AxControl *sender, void *data)
{
    (void)sender, (void)data;
    ax_set_caption(label, "Hello again!");
}

int main(int argc, char **argv)
{
    if (ax_init(argc, argv))
        return 1;                               /* no AES */
    form = ax_create(AX_FORM, NULL, "Form1");   /* the first form is the main form */
    ax_set_caption(form, "Hello");
    ax_set_position(form, AX_POSCREENCENTER);
    ax_set_client_size(form, 300, 100);

    label = ax_create(AX_LABEL, form, "Label1");
    ax_set_caption(label, "Hello from AESXCL");
    ax_set_bounds(label, 16, 16, 260, 20);

    AxControl *button = ax_create(AX_BUTTON, form, "Button1");
    ax_set_caption(button, "&Again");
    ax_set_bounds(button, 16, 56, 90, 28);
    ax_on_click(button, hello_click, NULL);

    ax_run();                                   /* until the main form is closed */
    ax_done();
    return 0;
}
```

`aesxcl-cc` is `cc` with AESXCL's headers (`-I/System/GEM/include/aesxcl`) and libraries
(`-laesxcl -laes -lvdi -ltos`) added; `aesxcl-c++` is the same for C++ (`-std=c++17` too):

```sh
aesxcl-cc -O2 -Wall -o hellox.prg hellox.c
./hellox.prg
```

The form wears the system's theme, follows the language the person chooses, and has its keyboard shortcut
(Alt+A) because of the `&` in the button's caption.

## Running programs

| Kind of program | From the Console or SSH | From the Desktop |
|---|---|---|
| TOS or POSIX console program | `./hello` | name it `.tos` or `.ttp`: it runs in a console window |
| GEM or AESXCL program | `./hello.prg`, inside a session (the Console window) | double-click it: it runs under GEM |
| An application bundle | -- | double-click `NAME.axf`; install it into `/Applications` |

Over SSH you are not inside a GEM session, so a GEM program finds no server unless one runs for you. The gates
show how: on a test machine whose `/var/db/gem/GEM.OFF` file turns the login form off, the display belongs to the
first person, who starts `GEM.PRG` themselves and names the program to run:

```sh
/System/GEM/libexec/GEM.PRG /X ~/Developer/hello.prg
```

`/X` makes GEM.PRG end when the programs it started have ended. A program you want people to install goes into a
bundle, `NAME.axf`; [Applications and bundles](#applications-and-bundles) shows how.

## The hardening flags

Every program in the GemX system is compiled with the same flags (plan section 9). On the build host they come
from `tools/pkg.py` (`HARDEN` and `tool_env()`):

| Flag | What it does |
|---|---|
| `-O2` | optimises (FORTIFY needs optimisation to work) |
| `-fstack-protector-strong` | a canary on the stack of every function with arrays or address-taken locals |
| `-fstack-clash-protection` | probes each page of a large stack allocation, so a stack cannot jump the guard page |
| `-ftrivial-auto-var-init=zero` | local variables start at zero, never with a previous call's data |
| `-fPIC`; programs `-fPIE -pie` | position-independent code: the address space is randomised |
| `-D_FORTIFY_SOURCE=3` with fortify-headers | `memcpy`, `strcpy`, `sprintf` and friends checked against the buffer's size |
| `-Wl,-z,relro,-z,now` | full RELRO: the relocated data and the GOT made read-only after loading |

GemX's own sources are also built with `-Wall -Wextra -Werror` (`tools/gemx.py`). The plan also names control-flow
integrity where it builds; that is not one of the common flags.

On GemX itself, clang makes position-independent programs by default, but the other flags are yours to give. Use
the same set:

```sh
HARDEN="-O2 -fstack-protector-strong -fstack-clash-protection -ftrivial-auto-var-init=zero"
FORTIFY="-isystem /System/include/fortify -D_FORTIFY_SOURCE=3"
cc $HARDEN $FORTIFY -Wall -Wextra -o hello hello.c -ltos -Wl,-z,relro,-z,now
```

A Makefile can keep them in `CFLAGS` and `LDFLAGS`. Two more rules hold for the system and are good practice for
you: no program or library may have a segment that is both writable and executable, or an executable stack
(`tools/userland.py check` refuses such a file in a slot), and no program is setuid.

## Debugging basics

GemX's tools for finding out what a program does are simple and always there.

- **Standard output.** A program run from the Console window or over SSH prints to that terminal. A program
  started from the Desktop shares the session's log: `sessiond` sends `GEM.PRG`'s output to `/var/log/gem.log`,
  and the programs it starts inherit it.
- **The AES's traces.** Set these in a program's environment and libaes reports on its standard output:

| Variable | What is reported |
|---|---|
| `GEMTRACE` | each window the program opens (`AES: NAME window H at X,Y WxH`), its menu bar shown, its end |
| `AESTRACE` | each key, button and mouse-rectangle event `evnt_multi` gives the program |
| `GEMTRACE_INPUT` | (for `GEM.PRG`) each change of the mouse buttons, where, and who has the mouse |
| `AXTRACE` | an AESXCL program's forms and controls, clicks, menu bars, language and theme changes (`AESXCL: ...`) |

- **The system's messages.** INIT writes each step of the start (`GemX INIT: ...`); the media server logs to
  `/var/log/mediad.log`.
- **Error codes, not crashes.** A GEMDOS call with a bad pointer returns `EIMBA` (-40) instead of ending the
  program; check the return values of the calls you make. [The TOS layer](#the-tos-layer) lists the codes.

```sh
GEMTRACE=1 AESTRACE=1 ./hello.prg
AXTRACE=1 ./hellox.prg
```

The gates in `tests/qemu` drive programs this way, reading these lines to know where a window is and when a click
was taken; [Testing and gates](#testing-and-gates) shows more.
