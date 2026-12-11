# Contributing

This chapter is the house rules: how GemX's code is written, what licences are allowed, how work is committed and
tested, how the documentation is kept, and the worked example every TOS-layer change follows -- adding a call. The
design itself, with the reasons behind it, is `doc/plan.html`: sections 1 to 14 and the decisions D1 onwards in
section 14. Read the part of the plan your change touches before you start, and quote its step or decision id in
comments and commits when it helps the next reader find the reasoning.

Two habits run through the whole tree. Upstream code is used as it is, and every change to it -- a kernel patch, a
recipe's patch, an edit in `third_party/` -- starts with a comment saying why it exists. And every change comes
with the gates that prove it, run before it is committed.

## Code style

### C

| Rule | Detail |
|---|---|
| Standard | `-std=gnu11` for GemX's C; C++ (Scintilla, Turbo Vision, AESXCL's C++ layer) with clang and libc++ |
| Warnings | libtos, EmuCon, INIT and the services and the boot program build with `-Wall -Wextra -Werror` (`-Wno-unused-parameter`); new code anywhere must build without warnings |
| Indentation | follow the file. `init/`, `lib/tos/` and `boot/` use tabs; `gem/` and `apps/` use four spaces |
| Line length | lines mostly stay within about 120 columns |
| Names | lower case with underscores; a part's functions share a prefix (`tos_`, `ax_` ...); TOS calls keep their Atari names (`Fopen`, `Tgetdate`) |
| Headers | system headers first, then the project's (`"tos.h"`) |

Every file starts with a comment block: the file's name and what it is, the plan step and where it came from in
parentheses, the SPDX line, then a description of how it works and why:

```c
/* gemdos.c - GEMDOS: each function to the part that answers it (X3; the NetBSD edition's
 * sys/tos/tos_gemdos.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The parts: console.c (characters), file.c (files and folders), mem.c (memory), proc.c
 * (processes), time.c (the clock).  Each answers EINVFN for a function that is not its own.
 */
```

Comments say *why*, in plain sentences, and name the decision or step that settled it: `/* D8: the PC's modules
are zstd-compressed (name.ko.zst), the kernel unpacks them */`. A short comment at the end of a `case` line names
the call it handles: `case 0x2a: /* Tgetdate */`.

### Python

The build tools and gates are Python 3.14 using only the standard library (meson's venv is for meson alone).

- Start with the header: `# name.py - what it does (Xn)`, the SPDX line, then usage lines in the form
  `#   py -I tools\name.py ARGS     what that does`. The Reference, *Build tools*, is generated from these headers,
  so keep them exact.
- Put the tools' folder on the path and import the others by name: `sys.path.insert(0, HERE)`, then
  `import arch, hostw`.
- Fail with a message that names the tool and says what to do: `die('NAME is not built (py -I tools\pkg.py NAME)')`.
- Never hard-code another architecture's folders: take them from `tools/arch.py`.
- Write files with `newline='\n'` when they go into a GemX image.

### Line endings

`.gitattributes` decides them: files are normalised (`text=auto`); kernel fragments, patches, `recipes/`,
`patches/`, `init/settings/` and `init/share/` are LF always (they go into the system as they are; a CRLF
`/etc/profile` is a syntax error to bash); `.cmd`, `.bat` and `.ps1` are CRLF.

## Licences

GemX's own code is **GPL-2.0-or-later**; every new file says so in its SPDX line. The parts GemX builds on keep
their own licences: the Linux kernel GPL-2.0-only, musl MIT, LLVM Apache-2.0 with LLVM exceptions, and each
package its own.

| You want to use | Do this |
|---|---|
| An idea or a technique from another project | Read its code, then write your own. Say where it came from: the tools that stand in for GLib's do so with "(read, not copied)" |
| A whole library or component, unchanged or nearly | Put it in `third_party/NAME` with its licence and a `README.GemX` (see [Third-party code in the tree](#third-party-code-in-the-tree)), if its licence is compatible with GPL-2.0-or-later |
| A package for the system | A recipe in `tools/pkg.py` (see [Porting software](#porting-software)); the package keeps its licence |
| Words for a translation | Only from free projects' translators, as `tools/podonor.py` and `tools/l10nfill.py` take them; never a machine translation |
| Documentation text | Your own words; short quotes of identifiers and messages only |

Firmware is closed but redistributable under its own terms; its `WHENCE` and licence files go into every slot
beside it.

## Branches and commits

Work on a branch, not on `main`. When the work is done and its gates pass, it is merged into `main` with a merge
commit that says what the branch brought: `Merge branch 'pdfprint': ...`.

A commit subject starts with the step or the area it belongs to, then says what it does in a short phrase:

```text
X23: tools/gates.py, the gates a change needs
kernel: link objtool only when it changed
GEM68: ...
Desktop: ...
plan v58: X22 done; X23 faster tests; X24 the x64 ISO
```

| Prefix | For |
|---|---|
| a plan step (`X22h:`, `X23:`) | work done for that step |
| an area (`kernel:`, `GEM68:`, `AES:`, `Desktop:`, `README:`) | a change that belongs to no step |
| a gate's name (`desk0:`) | a change to that gate |
| `plan vNN:` | a new version of `doc/plan.html` |

The body, wrapped at about 76 columns, says what changed and why, a list when there are several things, and the
gates that passed: `gate app3 11/11`, `61 of 62 gates passed`.

Test before every commit and push (X23):

| Before | Run |
|---|---|
| a commit | the gates the change needs: `py -I tools\gates.py --run` |
| a push | those and the quick set: `py -I tools\gates.py --push --run` |
| a release, and weekly | every gate: `py -I tools\gates.py --full --run` |

See [Testing and gates](#testing-and-gates). When you add a source folder, a tool or a gate, add its line to
`AREAS` in `tools/gates.py` in the same commit, so later changes to it find their gates.

### Changing the plan

`doc/plan.html` is the design and the record of what was decided. A change to the design -- a new step, a
decision, a step done -- is its own commit, `plan vNN: ...`, with the version number raised. A decision gets the
next free D number and says what was decided, by whom and when, and why.

## Documentation

GemX has two books, written in English, in `doc/`:

| Book | Source | Page |
|---|---|---|
| The Programmer's and Developer's Manual | `doc/developer/NN-name.md` | `doc/developer.html` |
| The Reference | `doc/reference/NN-name.md` | `doc/reference.html` |

Each chapter is one Markdown file in a small fixed subset (headings, paragraphs, one-level lists, fenced code,
tables, notes, links); `tools/mkmanual.py` renders both books:

```sh
py -I tools\mkmanual.py [developer|reference|all]
py -I tools\mkmanual.py check [NAME...]
```

A fence marked ```` ```c example NAME libs ```` is a whole program; ```` ```c fragment NAME ```` is compiled only.
`check` compiles every example for GemX with the real compilers and flags and links it when the libraries are
built, so a book's code cannot drift from the system. Run it after changing an example or a header an example
uses.

Parts of the Reference are generated from the sources. A line `<!-- mkref: WHAT ARGS -->` in a chapter is replaced
by `tools/mkref.py`'s output:

| WHAT | Made from |
|---|---|
| `calls API [GROUP]` | `tools/toshyp.csv` and GemX's headers: every call GemX has, its binding and header |
| `dropped API` | the calls GemX leaves out on purpose |
| `extensions HEADER` | what a header declares beyond tos.hyp's lists, with the header's own comments |
| `tools` | every `tools/*.py` header |
| `gates` | every gate's header and its line in `tools/gates.py` |
| `summary` | the totals of the call tables |

So when you add a call, a tool or a gate, its documentation is its header comment and its declaration: write
those carefully and the Reference follows. Write hand-written chapters by hand, and update the chapter that
describes something when you change it.

## Adding a call

The TOS layer is where most new calls go. This is the whole path for a GEMDOS call; BIOS, XBIOS and MiNT calls go
the same way through their own files.

### Answer it in libtos

libtos answers GEMDOS in user space (`lib/tos/`). `tos_gemdos()` in `lib/tos/gemdos.c` handles a few calls itself
and offers every other to its parts in turn: `tos_con`, `tos_file`, `tos_mem`, `tos_procs`, `tos_clock`,
`tos_mint`. Each part is a `switch` on the function number that returns `EINVFN` for a number it does not own, so
the first part that answers wins.

Add a `case` to the part the call belongs to, with the call's name in a comment, as `tos_clock()` in
`lib/tos/time.c` does:

```c
	case 0x2a:			/* Tgetdate */
		return date;
```

Arguments arrive as an array of `long`, the function number first (`a[0]`), each argument after it. Return TOS's
error codes (`lib/tos/include/gemerror.h`), not `errno`. A program's pointers are read and written through the
helpers the part already uses, never directly, so a bad pointer gives an error instead of a crash. A call GemX
deliberately does not offer (supervisor mode, for example) returns `EINVFN`.

### Declare it

Give programs the binding in the header tos.hyp's programs expect: GEMDOS, BIOS and XBIOS in
`lib/tos/include/osbind.h`, MiNT's in `mintbind.h`. Bindings are macros over the trap functions, with the
arguments cast to the call's types:

```c
#define Tgetdate()              gemdos(0x2A, 0, 0, 0, 0)
#define Tsetdate(d)             gemdos(0x2B, (unsigned short)(d), 0, 0, 0)
```

A call that is GemX's own, not TOS's, goes into `gemxsys.h` with a comment saying what it does; the Reference's
*extensions* tables pick that comment up.

### Give it to Atari programs

Atari programs run in GEM68 and reach GEMDOS through `TRAP #1` (`gem/gem68/gemdos.c`), the BIOS and XBIOS through
`gem/gem68/bios.c`, MiNT's calls through `gem/gem68/mint68.c`. Add a `case` there that takes the arguments from the
68000's stack (big-endian), converts names from the Atari's character set and pointers into the program's memory,
calls the native call, and returns its answer in D0. See [Atari programs](#atari-programs).

### Test the call

Add checks to the program the TOS gates run: `tests/tos/calls.c` (gate tos0) for the classic GEMDOS calls,
`tests/tos/hypcalls.c` (gate tos1) for the rest of tos.hyp's GEMDOS, BIOS and XBIOS calls. Each check prints one
"ok" or "FAILED" line; the program ends with 42 when all passed. Then:

```sh
py -I tools\gates.py tos0 tos1 gem68 --run
```

### Check the coverage

```sh
py -I tools\hypcover.py
```

compares `tools/toshyp.csv` (tos.hyp's function lists, kept in the repository) with GemX's headers and GEM68's
trap handlers, writes `doc/tos-hyp-coverage.html` and prints a summary. It exits with status 1 while a function
GemX should have is missing natively or for GEM68. Calls of hardware and third-party extensions no Atari had are
dropped on purpose (`DROP` in `tools/hypcover.py`). Then rebuild the Reference
(`py -I tools\mkmanual.py reference`): the call appears in its table by itself.

## Translations

GemX's own words are in `gem/lang/LL/aes.po` and `desktop.po` and in each application's `apps/NAME/po/LL.po`. A
translation comes only from free projects' translators: `tools/podonor.py` takes the words a donor catalogue (GTK 3,
GLib, Geany, Gnumeric, AbiWord, or one named with `--po`) has for exactly the same English, and marks each
`# from: DONOR`. A word no donor has stays English. Do not write translations yourself and never use a machine
translation. The details are in [Languages and keyboards](#languages-and-keyboards).

## Naming applications

A ported program keeps its own name: Gnumeric, AbiWord, Claws Mail, Midnight Commander. GemX's own applications
are named for what they do: Notepad, Calendar, Contacts, Music, Preview. A bundle's name is the application's name,
`Name.axf`, and its program `Name.prg`.
