# Porting software

Almost everything in a GemX slot that GemX did not write is a *package*: a pinned source archive, cross-built on
the Windows host by a recipe in `tools/pkg.py`. This chapter takes you through porting one, start to finish: the
pin, the recipe, the patches, the build, the list, and the test. It also explains the Python programs that stand
in for Unix build tools the Windows host lacks, how configure-time checks are answered without running target
programs, and what has gone wrong before. How `pkg.py` builds is in [Building the system](#building-the-system);
this chapter is about adding to it.

## Where recipes come from

GemX does not invent build options. Each recipe follows Chimera Linux's cports at the commit pinned in
`tools/pins.txt` (folder `cports`, commit `8ffd6bc`, D4): the version, the checksum, the configure flags, the
dependencies and the musl patches come from `main/NAME/template.py` and `main/NAME/patches/` there. Alpine's aports
are the second source when cports has no package. Chimera is a musl and LLVM system like GemX, so its choices
usually hold here as they are.

Read the pinned cports archive in `D:\claudelocal\gemx\dl\cports`, not cports' current tree: a newer recipe may
need a newer library than GemX has.

## Porting a package, step by step

The example is a library called NAME built with autoconf; the other styles differ only in the recipe.

### Pin the source

Add the archive to `tools/pins.txt` in folder `pkg/NAME`, with cports' SHA-256 and a comment saying so:

```text
# X4: the libraries (cports 8ffd6bc's versions and sums)
pkg/libpng https://downloads.sourceforge.net/libpng/libpng-1.6.59.tar.xz sha256:d80dd2a3...
```

Then download and check it:

```sh
py -I tools\fetch.py pkg/NAME
```

If cports has no sum for the version you need, pin it as `sha512:PENDING` and record the sum `fetch.py` prints
(see [Downloads and pins](#downloads-and-pins)).

### Write the recipe

Add an entry to `RECIPES` in `tools/pkg.py`, near the packages of the same phase, with a comment saying what the
package is for:

```python
    'libpng': {'style': 'autoconf', 'configure': ['--disable-static'], 'deps': ['zlib-ng']},
```

Take `configure` (or `meson`, `cmake`) from cports' `configure_args`, leaving out what GemX does not have: no X11
or Wayland (GTK 3 runs on GEM), no PAM (see the openssh recipe). Every recipe key is
listed in [Recipe keys](#recipe-keys). Use `configure_ARCH` or `meson_ARCH` for an option one architecture needs.

`pkg.py` always installs with `--prefix=/usr`, `--sysconfdir=/etc` and `--localstatedir=/var`; the slot's
assembly moves `/usr` to `/System` and `/etc` to `/System/Settings` (D26). Do not set GemX's paths in the recipe
unless the package bakes a path into its code; then give the real GemX path, as fontconfig's recipe does with
`--with-default-fonts=/System/Fonts`.

### Add patches

Put patches in `recipes/NAME/`, named for what they do, ending in `.patch`. They are applied in name order with
`patch -p1` from the top of the unpacked source; number them (`01-...`, `02-...`) when the order matters, as
`recipes/wpe` does.

Start each patch with lines saying where it comes from or why it exists:

| Kind | First line |
|---|---|
| taken from cports | `From cports 8ffd6bc main/NAME/patches/FILE.patch.` (as `recipes/cairo/musl-stacksize.patch`) |
| GemX's own | `GemX: ...` and the reason (as `recipes/dhcpcd/cross-test.patch`: a test program built on Windows is never executable to busybox) |

A change to a patch changes the stamp of the unpacked source, so the next build unpacks it again and applies every
patch afresh.

Other files a recipe may keep beside its patches:

| File | Used for |
|---|---|
| `config.h`, `build.json`, `gen/` | packages built without their configure, from a hand-written configuration (`recipes/abiword`, `recipes/libetpan`, `recipes/wv`) |
| `gemx.conf` | OpenSSL's target for GemX (`recipes/openssl/gemx.conf`) |
| `icon.txt` | the desktop icon of a ported program (below) |
| `embed/`, `wpe/` | GemX's own code built into a package (`recipes/netsurf`) |

`recipes/l10n/PROGRAM/LL.po` is not a patch: it holds translations added to a ported program (see
[Translations of ported programs](#translations-of-ported-programs)).

### Build it

```sh
py -I tools\pkg.py NAME
```

builds NAME and every dependency not yet built. The whole build log is `D:\claudelocal\gemx\obj\pkg\NAME.log`; on a
failure `pkg.py` prints its last 4000 characters and the command that failed. The install is in
`D:\claudelocal\gemx\out\pkg\NAME`. Look through it: every program and library should be there, and nothing you
did not expect.

`pkg.py NAME` always rebuilds NAME from a clean object folder, but not its dependents: after changing a library,
rebuild what links against it yourself.

### List it

Add the package to `tools/userland.list` under the phase it belongs to, followed by the files that must be there:

```text
libpng
abiword         abiword /System/lib/libabiword-3.0.so
```

A library alone needs only its name; the checker finds what programs need by their `DT_NEEDED`. Name the
programs a person or a script will run, so a broken install cannot pass. Then:

```sh
py -I tools\userland.py check
```

The check refuses a program that is not position-independent, has an `RPATH`, a writable and executable segment
or an executable stack, or needs a library the slot lacks (see [The check](#the-check)).

### Test it

Build base0 and run the gates the change needs:

```sh
py -I tools\gates.py --run
```

A new `recipes/NAME/` folder falls under the general `recipes/` area (base0, lib0 and the GTK gates). If the
package matters to a particular gate, add a narrower `AREAS` line for it in `tools/gates.py`. A program people use
deserves a check of its own in a gate: run it over SSH and look at what it says, as lib0 and the application gates
do.

### If people start it from the Desktop

A ported program a person starts gets a bundle in `/System/GEM/Applications` that links to the program. Add a line
to `LINK_BUNDLES` in `tools/userland.py` (the bundle's name, the program, its id, the package, its kind, a note) and
draw its icon as `recipes/NAME/icon.txt`: 32 rows of 32 letters, one per pixel, in the VDI's pens
(`tools/mkicons.py` explains the letters). A ported program keeps its own name (Gnumeric, AbiWord, Claws Mail);
see [Contributing](#contributing).

## Answering configure's questions

A cross build cannot run the programs configure compiles to learn how the target behaves. GemX answers those
questions in the recipe instead.

| Build system | How the answer is given |
|---|---|
| autoconf | a cache variable in the recipe's `configure` list, e.g. `'ac_cv_va_copy=C99'` (fontconfig), `'ac_cv_lib_error_at_line=no'` (bash) |
| autoconf, every package | `tool_env()` in `tools/pkg.py`: `ac_cv_func_malloc_0_nonnull=yes`, `ac_cv_func_realloc_0_nonnull=yes`, the tools' paths (`ac_cv_path_SED` ...) |
| autoconf with gettext | `NLS_ON`: the answers for musl's gettext, and the host's `msgfmt` |
| meson | `cross_props` in the recipe, written into the cross file's `[properties]`; the cross file says `needs_exe_wrapper = true`, so meson asks instead of running |
| CMake | a `-D` definition in the recipe's `cmake` list |

GLib's recipe is the model for meson:

```python
'cross_props': {'have_c99_vsnprintf': 'true', 'have_c99_snprintf': 'true',
                'have_unix98_printf': 'true', 'growing_stack': 'false', 'have_strlcpy': 'true'},
```

Answer for musl, not for glibc: cports' template often has the right answer already. When you are not sure, find
out on a real GemX system rather than guessing. Build the check's test program with the target compiler and run it
with `tools/gxrun.py` (see [gxrun: running one program on GemX](#gxrun-running-one-program-on-gemx)):

```sh
py -I tools\gxrun.py start
py -I tools\gxrun.py D:\path\to\conftest
py -I tools\gxrun.py stop
```

Its output and exit status are the program's on GemX. Write the answer into the recipe with a comment.

## The Windows stand-ins

Many builds run small tools on the build machine. Where those tools are Unix programs or C programs built during
the build, GemX has a Python stand-in in `tools/`, written from the original's behaviour, not copied. `pkg.py`
points the builds at them: through the meson cross file's `[binaries]` (`glib_binaries()`), and for autoconf builds
through small shell scripts it writes into `host\bin`.

| Stand-in | Stands in for | Notes |
|---|---|---|
| `tools/mesonw.py` | `meson` | meson itself with one fix: since Python 3.13, `/usr/share` is not an absolute path on Windows |
| `tools/pkgconf.py` | `pkg-config` | run as `host\bin\pkg-config.exe`; reads only the sysroot's `.pc` files and adds the sysroot to `-I` and `-L` |
| `tools/gresources.py` | `glib-compile-resources` | GResource bundles, with `tools/gvdb.py` |
| `tools/gschemas.py` | `glib-compile-schemas` | `gschemas.compiled`, with `tools/gvdb.py` |
| `tools/gvdb.py` | GLib's GVDB writer | shared by the two above |
| `tools/msgfmt.py` | GNU `msgfmt` | `.po` to `.mo` through `tools/mkmo.py`; `--desktop` and `--xml` give the template untranslated |
| `tools/intltool.py` | `intltool-update`, `-merge`, `-extract`, `xgettext`, `msgmerge` | merges write English only |
| `tools/xgettext.py` | `xgettext` | found, so builds that check for it build their translations |
| `tools/gioquery.py` | `gio-querymodules` | does nothing: GIO reads its modules folder without a cache |
| `tools/m68kmake.py` | Musashi's `m68kmake` | generates the 68000 emulator's opcode tables for GEM68 |
| `tools/nsgen.py` | NetSurf's Perl, C and gperf generators | NetSurf's generated sources |
| `tools/gen-purec.py` | -- | writes the Pure C profile's `<aes.h>` and `<vdi.h>` |
| `tools/winhost/launch.c` | a script as a program | `NAME.exe` runs the command in `NAME.cmdline`, for CMake and meson custom commands |

GLib's own `glib-mkenums`, `glib-genmarshal` and `gdbus-codegen` are Python scripts: GLib's recipe keeps the ones
its build made in `host\glib` (its `glib_tools` hook) and later builds run them with the host's Python. Bison for
meson builds is win_flex_bison's `win_bison.exe`. Perl is Git for Windows' with GemX's extra modules
(`tools/winhost/perl5`); Ruby comes from the pinned RubyInstaller, for WebKit.

When a build needs a tool none of these covers, prefer, in this order: an option that turns the step off; a
Python stand-in in `tools/` (with its own header comment and an `AREAS` line); building the tool for Windows with
llvm-mingw in `tools/hostw.py`.

## Packages without a usable build system

Some sources are a version-control tag without a generated `configure`, and the Windows host has no autoconf or
automake. For those GemX writes the configuration by hand and compiles the sources directly with `tools/cc.py`:

| Package | Tool | Configuration |
|---|---|---|
| AbiWord, wv | `tools/abiword.py` | `recipes/abiword/config.h`; the sources and flags from the `Makefile.am` files |
| libetpan | `tools/mail.py` | `recipes/libetpan/config.h` |

`tools/cc.py` compiles a list of sources eight at a time with the target compilers and keeps objects newer than
their sources. Such recipes are `custom` style, calling the tool's function. Use this only when nothing else works:
every later version of the package then needs the configuration redone by hand.

## Third-party code in the tree

Code that GemX builds as part of itself, not as a package, lives in `third_party/NAME`: CF-Lib, WinDom, FlyDials,
Turbo Vision, Musashi, Hatari's DSP core and EmuTOS's fonts. Each folder keeps:

- the upstream sources GemX uses, unchanged where possible;
- the upstream licence: its licence file (`COPYING.LIB`, `COPYRIGHT`, `LICENSE` ...), or the licence text in the
  upstream's readme or file headers where it has no separate file;
- `README.GemX`: what the code is, its licence, exactly where it came from (a commit or an archive), what was kept,
  what GemX added, and every change made to it.

Changes to third-party code are guarded by `__GEMX__` where practical, so the original stays readable, and each is
listed in `README.GemX`. Code under a licence that is not compatible with GPL-2.0-or-later does not go in (see
[Contributing](#contributing)).

## Translations of ported programs

A ported program's own catalogue often lacks languages GemX speaks. `tools/l10nfill.py` fills the gaps only with
words other free projects' translators wrote, never with machine translation:

```sh
py -I tools\l10nfill.py make PROGRAM
```

writes `recipes/l10n/PROGRAM/LL.po` with each entry the program lacks that a donor (GTK 3, GLib, Geany, Gnumeric,
AbiWord ...) has word for word, marked `# from: DONOR`. The slot's assembly merges them in. PROGRAM is one of
gnumeric, abiword, claws, geany, mc, gtk3, glib, netsurf; `make-mo` and `make-src` do the same for any package.
See [Languages and keyboards](#languages-and-keyboards) for how GemX's own translations work.

## Pitfalls met before

These have all happened. Check for them first when a port misbehaves.

| Symptom | Cause | What GemX does |
|---|---|---|
| A hunk of a patch is silently missing | busybox's `patch` skips a malformed hunk, or one with wrong line counts, without failing | check the unpacked tree after changing a patch; `tools/wpepatch.py` applies new WebKit and Mesa patches with Git's `patch` instead |
| "Unhandled python exception" in a meson setup | Python 3.13+ on Windows does not treat `/usr/...` as absolute | `tools/mesonw.py`; fontconfig's install hook patched the same way |
| A link step fails with a command line too long | Windows' 32767-character limit (cmd.exe's is 8191) | response files; split lists; `make`'s `$(file)` |
| libtool builds no shared library | libtool asked clang for `ld` and got the Windows linker | `LD=ld.lld` in `tool_env()` |
| A C++ library misses compiler-rt's helpers on 32-bit ARM | libtool links C++ libraries with `-nostdlib` | compiler-rt's archive given to the linker in `LDFLAGS` on arm |
| configure cannot find `sed` or `grep` | busybox's applets have no `.exe` on their names | `SED=sed`, `ac_cv_path_SED=sed` ... in `tool_env()` |
| A program has an `RPATH` or `RUNPATH` | meson keeps the sysroot's folder for libraries it found by full path | `drop_runpath()` removes it after the install |
| A file in the archive cannot be unpacked | a name with `:`, `*`, `?` ... | skipped when unpacking |
| Links point to `/etc/...` that is now `/System/Settings` | a package installs relative links into `etc` | links are re-aimed when the tree is assembled |
| Two builds overwrite each other's temporary files | two architectures sharing one `tmp` | each architecture has its own `TMPDIR` |
| A test program built by configure "is not executable" | Windows has no executable bit | patch the test (`[ -f _test ]`), as `recipes/dhcpcd/cross-test.patch` |
| mke2fs stops on names that fold together | two files differing only in case in a case-folded folder | rename, or install into an exact folder (D27); ncurses is built with `--disable-mixed-case` |
