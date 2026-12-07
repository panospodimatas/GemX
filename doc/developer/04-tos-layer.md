# The TOS layer

The TOS layer is `libtos` (`lib/tos`, `/System/GEM/lib/libtos.so.0`): GEMDOS, the BIOS, the XBIOS and FreeMiNT's
GEMDOS calls, answered natively inside your program on Linux's own system calls. This chapter explains how it
works, what each family of calls does on GemX, and where GemX differs from an Atari. The Reference's call tables
list every function with its number and arguments.

## How the calls work

`<osbind.h>` declares the calls by their Atari names, as an ST compiler's header did. Each is a macro over one of
three C functions in libtos:

```c
long __gemdos(long, long, long, long, long, long, long);
long __bios(long, long, long, long, long, long);
long __xbios(long, long, long, long, long, long);
```

`Fopen(name, mode)` becomes `__gemdos(0x3D, name, mode, ...)`, and libtos sends function 0x3D to its file part,
which turns the name into a Linux path and calls `open`. There is no trap and no kernel of GemX's own (D6): libtos
runs in your process, with your rights.

What follows from that:

- **The answer is a `long`**, negative for an error: TOS's codes where TOS has one, FreeMiNT's for the rest. A
  pointer or a size is 64 bits; a word is still 16 bits.
- **Linux decides every permission.** A file you cannot open with `open` you cannot open with `Fopen`; the error
  comes back as TOS's code (`EACCDN`, `EFILNF` ...).
- **A bad pointer is an error, not a crash.** libtos reads and writes the memory you pass with
  `process_vm_readv` and `process_vm_writev` on your own process, so a pointer to nowhere gives `EIMBA` (-40).
- **`errno` is left alone.** A TOS call saves and restores it, so you can mix TOS and POSIX calls freely.
- **Each process has its own TOS state** (the DTA, the searches in progress, the blocks from `Malloc`), under a
  lock, so threads may call GEMDOS. `fork` copies it with the memory; `exec` starts a new one.
- **What a program may not do on GemX is refused with `EINVFN`**: `Super` (there is no supervisor mode),
  `Ptermres` (no resident programs), the floppy and disk calls, the modes of `Pexec` that load without running.
  `Supexec(f)` calls `f` as an ordinary function.

Link with `-ltos`. Ported software that is already POSIX should keep its POSIX calls; the TOS calls are for
programs written for TOS, MiNT or MagiC, and for what only they offer.

## The basepage

A TOS program finds its command line, its environment and its segments in its basepage. A GemX program is a
Linux program, so libtos makes a basepage for it before `main` runs (`lib/tos/basepage.c`), from what Linux gives:

| Field | What it holds |
|---|---|
| `p_tbase`, `p_tlen` / `p_dbase`, `p_dlen` / `p_bbase`, `p_blen` | the program's own segments |
| `p_cmdlin` | the arguments after `argv[0]` as TOS's command line: a length byte (127 when longer than 126), then the text |
| `p_env` | the environment as TOS's block of strings, an empty one last |
| `p_dta` | `p_cmdlin`, which is also the DTA the program starts with |
| `p_parent`, `p_images` | NULL |

`<basepage.h>` declares it as `BASEPAGE` and the program's own as `_base`:

```c fragment c04_basepage tos
#include <stdio.h>
#include <basepage.h>

void show_command_line(void)
{
    int n = (unsigned char)_base->p_cmdlin[0];
    printf("%d characters: \"%.*s\"\n", n, n > 126 ? 126 : n, _base->p_cmdlin + 1);
}
```

`main`'s `argc` and `argv` are there as well, and are what a new program should use.

## Drives and paths

A native GemX program sees the Linux file system as it is, with `/` between names. For a program written for
TOS, libtos applies these rules to every path a GEMDOS call takes (`lib/tos/path.c`):

- **`\` becomes `/`.** `Fopen("docs\\notes.txt", 0)` opens `docs/notes.txt`.
- **There is one drive, A:**, which is the root of the file system. `Dgetdrv()` answers 0, `Drvmap()` answers 1,
  `A:\home\me` is `/home/me`, and any other letter is `EDRIVE`. C: is GEM68's (it is `~/Atari` there; see
  [Atari programs](#atari-programs)), and so is the old 8.3 view of names.
- **Names keep their case and are compared without it.** The kernel does it on GemX's own volumes, so a name is
  found as it is written. Where the kernel does not fold (a disk from another machine, `~/Developer/Exact`), libtos
  looks among the folder's names with Unicode's simple case folding; if two names differ only in case, the exact
  one wins, and otherwise the answer is `EACCDN`.
- **Names are UTF-8** and up to 255 bytes long; paths up to 4096. GEMDOS never turns a name to upper case.
- **Named objects** stand for devices and shared things:

| Name | What it opens |
|---|---|
| `CON:` | the terminal, `/dev/tty` |
| `AUX:` | the first serial port, `/dev/ttyS0` |
| `NUL:` | `/dev/null` |
| `RANDOM:` | `/dev/urandom` |
| `SHM:NAME` | the shared memory `/dev/shm/NAME` |
| `PIPE:NAME` | the named pipe `/run/pipe/NAME` |

`Dpathconf(path, DP_CASE)` answers 2 (names insensitive, case kept), `DP_NAMEMAX` 255 and `DP_TRUNC` 0 (a name
that is too long is refused, never cut).

## Files and folders

A GEMDOS handle is the process's Linux file descriptor. Handles from `Fopen` and `Fcreate` are 6 or more; 0, 1 and
2 are the console in, the console out and AUX (standard input, output and error, as on FreeMiNT). So a TOS
program and the Linux programs it starts share their files, and you can pass a handle to `read` or `write`.

- `Fopen`'s mode is TOS's (0 read, 1 write, 2 both) with FreeMiNT's extra bits for appending, creating,
  truncating and not inheriting.
- `Fsfirst` and `Fsnext` fill the DTA, `_DTA` in `<osbind.h>`: GemX's is 32 bytes and then the name, UTF-8, up to
  95 bytes. Patterns match in either case.
- `Fattrib`, `Fdatime` and `Fxattr` read and set what Linux keeps: setting `FA_RDONLY` takes away every write
  permission, clearing it gives the owner write permission again.
- FreeMiNT's folder calls (`Dopendir`, `Dreaddir`, `Dxreaddir`, `Dclosedir`) and `Dgetcwd` are there too.

This program writes a file, reads it back under another spelling of its name and lists the folder:

```c example c04_files tos
#include <stdio.h>
#include <osbind.h>
#include <mintbind.h>

int main(void)
{
    static const char text[] = "Written with GEMDOS\n";
    char buf[64];

    long h = Fcreate("Notes.txt", 0);
    if (h < 0) {
        printf("Fcreate: error %ld\n", h);
        return 1;
    }
    Fwrite(h, sizeof text - 1, text);
    Fclose(h);

    h = Fopen("NOTES.TXT", 0);                  /* the same file: names compare without case */
    long n = h < 0 ? h : Fread(h, sizeof buf - 1, buf);
    if (h >= 0)
        Fclose(h);
    if (n >= 0) {
        buf[n] = 0;
        printf("read back: %s", buf);
    }

    printf("DP_CASE: %ld\n", Dpathconf(".", DP_CASE));
    _DTA dta;
    Fsetdta(&dta);
    for (long r = Fsfirst("*.TXT", FA_DIR); r == 0; r = Fsnext())
        printf("%-40s %10u%s\n", dta.dta_name, dta.dta_size, dta.dta_attribute & FA_DIR ? " (folder)" : "");
    return 0;
}
```

The listing shows `Notes.txt` as it was created, though the pattern was `*.TXT`.

## Processes

| Call | What it does on GemX |
|---|---|
| `Pexec(0, name, tail, env)` | starts the program (`posix_spawn`) and waits: the answer is its exit code, or 128 plus the signal that ended it |
| `Pexec(100, name, tail, env)` | starts it beside this one (FreeMiNT's): the answer is its process id |
| `Pexec(200, name, tail, env)` | replaces this program (`execve`) |
| `Pfork()`, `Pvfork()` | `fork`: 0 in the child, the child's id in the parent (both copy the memory on write) |
| `Pwait()`, `Pwait3()`, `Pwaitpid(pid, flag, rusage)` | `waitpid`: the id in the upper 16 bits, the code in the lower (INIT keeps every pid below 32768, so it fits) |
| `Pkill(pid, sig)`, `Psignal`, `Psigaction` ... | signals, with FreeMiNT's (BSD's) numbers |
| `Pterm(code)`, `Pterm0()` | `exit` |
| `Shutdown(mode)` | asks INIT to power off (0, 3) or restart (1, 2); only root and admins may |

The command line `tail` is TOS's: a length byte, then the text. libtos splits it into `argv` the way a shell would
at spaces, keeping quoted parts together; an `ARGV=` entry in the environment gives `argv` whole, as Atari
programs pass long command lines. With `env` NULL the child gets this program's environment.

When the program is a bundle whose `NAME.inf` names sandbox rights, `Pexec` starts it through
`/System/libexec/sandbox`, which is how the Desktop and `shel_write` start applications too.

```c example c04_processes tos
#include <stdio.h>
#include <string.h>
#include <osbind.h>
#include <mintbind.h>

/* TOS's command line: a length byte, then the text */
static void make_tail(char tail[128], const char *args)
{
    size_t n = strlen(args);
    if (n > 126)
        n = 126;
    tail[0] = (char)n;
    memcpy(tail + 1, args, n);
    tail[n + 1] = 0;
}

int main(void)
{
    char tail[128];
    make_tail(tail, "-l /System/GEM/lib");
    long code = Pexec(PE_LOADGO, "/System/bin/ls", tail, NULL);
    printf("ls ended with %ld\n", code);

    long child = Pfork();
    if (child == 0) {
        Cconws("the child runs\r\n");
        Pterm(7);
    }
    long r = Pwaitpid(child, 0, NULL);
    printf("process %ld ended with %ld\n", r >> 16, r & 0xffff);
    return 0;
}
```

## Memory

| Call | What it does on GemX |
|---|---|
| `Malloc(n)` | a block of its own (an anonymous `mmap`), zero-filled; NULL when there is none |
| `Malloc(-1)` | the memory free now, with what the kernel can reclaim |
| `Mxalloc(n, mode)` | as `Malloc`; ST-RAM and TT-RAM are one memory, so the mode is not looked at -- but for MiNT's global flag (mode 0x28), which gives a block of global memory |
| `Mfree(p)` | the block unmapped |
| `Mshrink(p, n)` | the block made smaller in place; it cannot grow past its first size (`EGSBF`) |

**Global memory** is MiNT's model (D17): one shared region for each session, mapped by libtos at the same
address in every process of the session, so a pointer into it means the same everywhere. `sessiond` makes it
(a memfd) when the person logs in. A global block belongs to the process that took it and is given back when
that process ends. GEM itself uses it: the data a message points to is copied into a global block, so that the
receiver can read it. `ot_global_linger(addr, seconds)` (`<gemxsys.h>`) keeps such a block for a few seconds
after its owner ends, for a sender that ends at once.

```c example c04_memory tos
#include <stdio.h>
#include <string.h>
#include <osbind.h>

int main(void)
{
    printf("free now: %ld MB\n", (long)Malloc(-1) >> 20);

    char *p = Malloc(100000);                   /* zero-filled */
    if (!p)
        return 1;
    strcpy(p, "a block of my own");
    Mshrink(p, 4096);                           /* keep the first 4 KB */
    printf("%s\n", p);
    Mfree(p);

    char *g = Mxalloc(4096, 0x28);              /* global: the same address in every process of the session */
    if (g) {
        snprintf(g, 4096, "shared with my session");
        printf("global block at %p: %s\n", (void *)g, g);
        Mfree(g);
    }
    return 0;
}
```

A program can also be marked as an *ST-mode* program by an ELF note: the kernel then keeps its address space
below 2 GB (`patches/linux/gemx-st-mode.patch`), and its note may ask for plain `Malloc` to give global memory.
This is for code that assumes 32-bit addresses; new programs do not need it.

## The console and conio

GEMDOS's character calls (`Cconin`, `Cconout`, `Cconws`, `Cconrs`, `Cconis`, `Crawio`, `Crawcin`, `Cnecin`) and the
BIOS's console device (`Bconin(2)`, `Bconout(2, c)`, `Bconstat(2)`) work on the process's standard input and
output: the Console window, an SSH session, the text console or a pipe.

- **Keys** come as TOS's: the scan code in bits 16-23 and the character in bits 0-7. The terminal's escape
  sequences for the arrows, Home, Insert, Delete, the page keys and F1-F10 become their ST scan codes (up 0x48,
  left 0x4B ...). Reading a key puts the terminal in raw mode for that read only.
- **Output** understands VT52: `ESC Y row col`, `ESC E` and the rest are turned into the terminal's ANSI
  sequences. `Bconout(5, c)` and `Fwrite` pass bytes unchanged.

`<conio.h>` is Turbo C's console on top of that (`lib/tos/conio.c`): `clrscr`, `gotoxy`, `textcolor`,
`textbackground`, `cprintf`, `cputs`, `getch`, `kbhit`, `window` and the rest. The colours are the PC's sixteen.
`getch` answers a key's character, or for a key without one 0 and then its scan code, as Turbo C did.

```c example c04_conio tos
#include <conio.h>

int main(void)
{
    clrscr();
    textcolor(YELLOW);
    gotoxy(10, 3);
    cprintf("GemX's console, the Turbo C way");
    textcolor(LIGHTGRAY);
    gotoxy(10, 5);
    cprintf("Press a key...");
    int c = getch();
    if (c == 0)
        c = getch() << 8;                       /* a key without a character: its scan code */
    gotoxy(10, 7);
    cprintf("Key %04X", c);
    gotoxy(1, 9);
    return 0;
}
```

While a BGI window is open (`<graphics.h>`, see [The GEM libraries](#the-gem-libraries)), `getch` and `kbhit`
take their keys from that window instead. There is no `<dos.h>`: GemX has no DOS.

## Date and time

TOS's clock is local time, in the program's time zone (`TZ`, or `/etc/localtime`).

- `Tgetdate()` answers the date packed TOS's way: day in bits 0-4, month in 5-8, years since 1980 in 9-15.
  `Tgettime()` packs seconds divided by two in bits 0-4, minutes in 5-10 and hours in 11-15. Fsfirst's and
  `Fdatime`'s stamps use the same forms.
- `Tsetdate` and `Tsettime` ask INIT to set the clock; it lets root and admins do so.
- FreeMiNT's `Tgettimeofday`, `Talarm`, `Tmalarm` and `Tsetitimer` map to Linux's.

## Cookies and Ssystem

GemX keeps a cookie jar for a machine with no ST hardware: `_CPU` and `_FPU` 0, `_MCH` and `_VDO` 0xFFFFFFFF, `_SND`
0, and two that the system acts on, `_AKP` (the country and keyboard layout) and `_IDT` (the date and time
format). Those two belong to the session: a program that sets `_AKP` with `Ssystem(S_SETCOOKIE, ...)` changes the
keyboard layout for every program, GEM.PRG included. Read a cookie with `Getcookie` from `<mint/cookie.h>`:

```c fragment c04_cookie tos
#include <stdio.h>
#include <mint/cookie.h>

void show_keyboard(void)
{
    long akp;
    if (Getcookie(C__AKP, &akp) == C_FOUND)
        printf("_AKP: language %ld, keyboard %ld\n", (akp >> 8) & 0xff, akp & 0xff);
}
```

## Sound: streams and the XBIOS

There are two ways to make sound, and both end in ALSA, where `dmix` mixes every program's streams; GemX has no
sound server.

**`<sound.h>`** is the recommended way for a new program: streams of samples.

| Function | What it does |
|---|---|
| `snd_open(rate, channels, bits)` | a stream: 8000 to 50066 Hz, 1 or 2 channels, 8 bits (unsigned) or 16 (signed, the machine's order); -1 if there is no sound |
| `snd_write(s, data, bytes)` | queues the samples, waiting for room |
| `snd_drain(s)`, `snd_close(s)` | waits until all has played; closes after it has |
| `snd_volume(s, v)` | the stream's volume, 0 (silent) to 256 (as recorded) |
| `snd_queued(s)` | bytes written and not yet played |
| `snd_output(name, n, &rate, &channels)` | the card played on and the mixer's format |

A program may have 16 streams. `libasound` is loaded the first time a program asks for sound, so a program that
never plays never loads it.

```c example c04_tone tos
#include <stdio.h>
#include <sound.h>

enum { RATE = 48000 };
static short samples[RATE];                     /* one second, mono, 16 bits */

int main(void)
{
    for (int i = 0; i < RATE; i++)              /* a square wave of about 440 Hz */
        samples[i] = (i / (RATE / 880)) & 1 ? 6000 : -6000;

    int s = snd_open(RATE, 1, 16);
    if (s < 0) {
        printf("no sound device\n");
        return 1;
    }
    snd_volume(s, 128);
    snd_write(s, samples, sizeof samples);
    snd_close(s);                               /* returns once it has played */

    char card[80];
    unsigned rate, channels;
    if (snd_output(card, sizeof card, &rate, &channels) == 0)
        printf("played on %s, %u Hz, %u channels\n", card, rate, channels);
    return 0;
}
```

**The XBIOS's sound** is for programs written for the ST and the Falcon (`lib/tos/xbsound.c`). The YM2149's calls
(`Giaccess`, `Offgibit`, `Ongibit`, `Dosound`) drive an emulated YM2149 -- three tone channels, noise, the
envelope -- and `Dosound` steps its list at 50 Hz as the ST did. The Falcon's DMA sound calls (`Locksnd` to
`Buffptr`, or their lower-case names in `<falcon.h>`) play the program's buffer at the rate it sets. There is no
recording and no end-of-frame interrupt. The list or buffer stays in your memory and is read while it plays, so
keep it alive:

```c fragment c04_dosound tos
#include <unistd.h>
#include <osbind.h>

/* channel A at about 440 Hz (2 MHz / 16 / 284), full volume, for a second, then quiet */
static const unsigned char beep[] = {
    0, 0x1C, 1, 0x01,                           /* channel A's period */
    7, 0xFE,                                    /* the mixer: tone A on */
    8, 15,                                      /* channel A's volume */
    0xFF, 50,                                   /* wait 50 steps (one second) */
    8, 0,
    0xFF, 0                                     /* the end */
};

void play_beep(void)
{
    Dosound(beep);
    sleep(2);                                   /* Dosound returns at once; the list plays meanwhile */
}
```

## Line-A

`<linea.h>` gives the ST's graphics primitives -- pixels, lines, filled rectangles, polygons, the blitter, sprites,
the text blitter, the seed fill -- by MiNTLib's names (`linea0` .. `lineaf`, `__aline`) and Pure C's (`linea_init`,
`put_pixel`, `draw_line` ...). On GemX they draw straight into GEM's screen, the shared framebuffer, as Line-A drew
into the ST's video memory: no window, the whole screen. A colour is an ST colour index, 0-15, shown in the palette
that `Setpalette` and `Setcolor` keep. The text blitter uses EmuTOS's ST system fonts.

Line-A needs GEM's screen, so a Line-A program runs inside a session. It is for porting old programs; a new
program draws with the VDI in a window ([The AES and the VDI](#the-aes-and-the-vdi)).

```c fragment c04_linea tos
#include <linea.h>

void cross(void)
{
    linea_init();
    Linea->wrt_mode = 0;                        /* replace */
    Linea->ln_mask = (short)0xFFFF;             /* a solid line */
    Linea->lstlin = 1;
    Linea->fg_bp_1 = 1;                         /* colour 1: planes 1, 0, 0, 0 */
    Linea->fg_bp_2 = Linea->fg_bp_3 = Linea->fg_bp_4 = 0;
    draw_line(100, 100, 300, 300);
    draw_line(100, 300, 300, 100);
    put_pixel(200, 200, 2);
}
```

## Shared libraries: .SLB

MagiC's shared libraries are ELF shared libraries on GemX, opened with `dlopen` (`lib/tos/slb.c`).
`Slbopen(name, path, min_ver, &sl, &fn)` looks for:

1. `path/name` as given, then `path/libSTEM.so`, where STEM is the name's stem in lower case (`META.SLB` is
  `libmeta.so`);
1. `libSTEM.so` by the loader's own search (`/System/lib`, `/System/GEM/lib`).

The library may export `slb_version` (a `long`), which must be `min_ver` or more (else `ERANGE_TOS`, -64), and must
export `slb_functions`, a table of functions that each take up to eight `long`s, with `slb_nfunctions`, their
number. `Slbexec(sl, n, nargs, ...)` -- also the `fn` that `Slbopen` gives back -- calls function `n` of the table
with the arguments after `nargs`, each passed as a `long`. The answer of `Slbopen` is the version, or `EFILNF`
when there is no such library.

A library:

```c fragment c04_slb_library
/* mylib.c -- cc -shared -fPIC -o libmylib.so mylib.c */
typedef long (*slb_fn)(long, long, long, long, long, long, long, long);

static long add(long a, long b, long c, long d, long e, long f, long g, long h)
{
    return a + b;
}

static long twice(long a, long b, long c, long d, long e, long f, long g, long h)
{
    return 2 * a;
}

const long slb_version = 1;
const long slb_nfunctions = 2;
const slb_fn slb_functions[] = { add, twice };
```

And a program that uses it:

```c fragment c04_slb_use tos
#include <stdio.h>
#include <mintbind.h>

long use_mylib(const char *folder)
{
    SHARED_LIB lib;
    SLB_EXEC exec;
    long v = Slbopen("MYLIB.SLB", folder, 1, &lib, &exec);
    if (v < 0)
        return v;                               /* EFILNF, or ERANGE_TOS: too old */
    long sum = exec(lib, 0, 2, 40L, 2L);        /* function 0, two arguments */
    printf("version %ld: 40 + 2 = %ld\n", v, sum);
    Slbclose(lib);
    return 0;
}
```

GEM's VDI uses the same mechanism for its device drivers: `ASSIGN.SYS` names `META.SLB`, which is
`/System/GEM/share/vdi/libmeta.so`.

## The Falcon's DSP

The XBIOS's DSP calls (`Dsp_DoBlock` to `Dsp_MultBlocks`, functions 96-127) talk to an emulated DSP56001: Hatari's
core, built as `/System/GEM/lib/libdsp56k.so.0` and loaded the first time a program asks for the DSP
(`lib/tos/dsp.c`). The calls go through its host port as Falcon TOS's did, and the DSP runs while the program
waits for it. `Dsp_LoadProg`, `Dsp_ExecProg` and `Dsp_ExecBoot` load programs into its memory; subroutines run
when asked. No DSP interrupt reaches the program: the streams run to their end at once. This is for Falcon
programs recompiled for GemX; new code has the machine's own CPU.

## GemX's own calls: gemxsys.h

`<gemxsys.h>` (`lib/tos/system.c`) has the few calls that are GemX's own:

| Function | What it gives |
|---|---|
| `ot_version()`, `ot_revision()` | the system's version and revision strings |
| `ot_progpath()` | the running program's path, `/Applications/Notepad.gbx/Notepad.prg` |
| `ot_appname(buf, n)` | its name: the bundle's `NAME` inside `NAME.gbx`, else the file's name without its extension |
| `ot_appdata(buf, n)` | its data folder, `~/.local/share/NAME`, made if missing |
| `ot_inf_parse(text, len, fn, ctx)` | the system's one reader of `.INF` files: sections, `key = value`, `#` and `;` comments |
| `ot_inf_load(path, fn, ctx)` | the same for a file (up to 64 KB) |
| `ot_global_linger(addr, seconds)` | a global block kept after its owner ends |

Use `ot_appdata` for your program's settings and files, and the `.INF` reader for settings files in the system's
style. The reader calls your function once at each section's start (with `key` and `value` NULL) and once for each
entry:

```c example c04_inf tos
#include <stdio.h>
#include <string.h>
#include <gemxsys.h>

static int entry(void *ctx, const char *section, const char *key, const char *value, int line)
{
    (void)ctx;
    if (key)
        printf("line %d: [%s] %s = %s\n", line, section, key, value);
    return 0;                                   /* non-zero would stop the reading */
}

int main(void)
{
    static const char inf[] = "# my settings\n[window]\nx = 100\ny = 80\n[file]\nlast = \"Notes.txt\"\n";
    char dir[512];

    if (ot_appdata(dir, sizeof dir) == 0)
        printf("my data folder: %s\n", dir);
    return ot_inf_parse(inf, strlen(inf), entry, NULL) == 0 ? 0 : 1;
}
```

## MiNT's calls

`<mintbind.h>` has FreeMiNT's GEMDOS extensions on FreeMiNT's numbers, each answered by Linux's own call
(`lib/tos/mint.c`). Permissions, errors and limits are Linux's.

| Family | Calls (examples) |
|---|---|
| Processes and ids | `Pfork`, `Pvfork`, `Pwaitpid`, `Pgetpid`, `Pgetppid`, `Pgetuid`, `Pumask`, `Pnice`, `Prusage`, `Psetlimit` |
| Signals | `Psignal`, `Psigaction`, `Psigblock`, `Psigsetmask`, `Pkill`, `Pause`, `Talarm` |
| Files | `Fpipe`, `Fcntl`, `Fselect`, `Fpoll`, `Flink`, `Fsymlink`, `Freadlink`, `Fchmod`, `Fchown`, `Fsync` |
| Folders | `Dopendir`, `Dreaddir`, `Dxreaddir`, `Dgetcwd`, `Dpathconf`, `Dcntl`, `Dreadlabel` |
| Sockets | `Fsocket`, `Fbind`, `Flisten`, `Faccept`, `Fconnect`, `Fsendto`, `Frecvfrom`, `Fsocketpair` |
| Messages and shared memory | `Pmsg`, `Psemaphore` (System V's underneath), `Pshmget`, `Psemget`, `Pmsgget` |
| Memory | `Mmap`, `Munmap`, `Mvalidate`, `Maccess` |
| The system | `Ssystem`, `Sysconf`, `Psysctl`, `Suptime`, `Shutdown`, `Salert` |

Signals keep FreeMiNT's numbers, which are BSD's: a handler is called with FreeMiNT's number and a mask is
FreeMiNT's bits. The structures are FreeMiNT's where its headers define them and Linux's for sockets, System V IPC,
`timeval`, `iovec` and `pollfd`. A call libtos does not answer gives `EINVFN`.

For threads, use POSIX threads (`<pthread.h>`): the header's `Pthread` call is not answered on GemX.

## Error codes

`<gemerror.h>` has GEMDOS's codes. The ones you will meet:

| Code | Name | Meaning on GemX |
|---|---|---|
| 0 | `E_OK` | done |
| -1 | `ERR` | a general error (a Linux error with no TOS meaning) |
| -13 | `EWRPRO` | a read-only volume (`EROFS`) |
| -15 | `EUNDEV` | no such device |
| -32 | `EINVFN` | no such function, or not allowed on GemX |
| -33 | `EFILNF` | file not found |
| -34 | `EPTHNF` | path not found (a folder in it is not a folder) |
| -35 | `ENHNDL` | no handles left |
| -36 | `EACCDN` | access denied; also: it exists already, a folder is not empty, two names differ only in case |
| -37 | `EIHNDL` | not an open handle |
| -39 | `ENSMEM` | not enough memory |
| -40 | `EIMBA` | a bad address: a pointer the call could not read or write |
| -46 | `EDRIVE` | no such drive (anything but A:) |
| -48 | `ENSAME` | a rename across volumes |
| -49 | `ENMFIL` | no more files (`Fsnext`) |
| -64 | `ERANGE_TOS` | a value out of range (FreeMiNT's `EBADARG`) |
| -66 | `EPLFMT` | not a program |
| -67 | `EGSBF` | a block cannot grow |

Other Linux errors come back as FreeMiNT's numbers (sockets from -300, for example). The Reference's *Errors,
messages and cookies* has the whole table.

`<gemerror.h>` names -64 `ERANGE_TOS` (and `EBADARG`, FreeMiNT's name), not `ERANGE`: that one is always
`<errno.h>`'s, C's, whichever header a file includes first.
