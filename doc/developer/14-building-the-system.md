# Building the system

This chapter takes you from a prepared build host (see [The build host](#the-build-host)) to a bootable GemX disk.
It explains what each build tool makes, where it puts it, and in which order to run them. The kernel has its own
chapter, [The kernel and drivers](#the-kernel-and-drivers); disks and the boot are in
[Disks, boot and updates](#disks-boot-and-updates).

## The parts of a GemX build

A GemX system is made of these parts, each built by one tool:

| Part | Tool | Result |
|---|---|---|
| The sysroot: kernel headers, musl, compiler-rt, libunwind, libc++abi, libc++ | `tools/sysroot.py` | `D:\claudelocal\gemx\sysroot\ARCH` |
| Packages: every third-party library and program (zlib-ng, OpenSSL, GLib, GTK 3, Mesa, WPE WebKit ...) | `tools/pkg.py` | `out\pkg\NAME`, merged into the sysroot and `out\root` |
| libtos, EmuCon, GEM, the Desktop, the system's bundles | `tools/gemx.py` | `out\gemx\tos`, `out\gemx\emucon`, `out\gemx\gem`, `out\gemx\desktop`, `out\gemx\apps` |
| CF-Lib, WinDom, FlyDials, BGI | `tools/gemlibs.py` | `out\gemx\gem` (beside libaes) |
| AESXCL, the SDK's component library | `tools/aesxcl.py` | `out\gemx\aesxcl` |
| GemX's own applications on AESXCL | `tools/axapps.py` | `out\gemx\axapps\Name.axf` |
| libpim and pimsync | `tools/pim.py` | `out\gemx\pim\lib` |
| Turbo Vision | `tools/tvision.py` | `out\gemx\tvision` |
| NetSurf's engine (`libnetsurf.so.0`, `libnsembed.so.0`) | `tools/netsurf.py` | `out\gemx\netsurf` |
| WPE WebKit's GEM platform module and NetsurfWPE | `tools/wpegem.py` | `out\gemx\wpe` |
| INIT and the system services (`init/*.c`) | `tools/userland.py` (`gemx_programs()`) | `obj\gemx-init` |
| The kernel and its signed modules | `tools/kernel.py` | `out\kernel\MACHINE` |
| Firmware | `tools/firmware.py` | `obj\firmware\VERSION` |
| The Developer component (clang, lld, make, the SDK) | `tools/devkit.py` | `out\devkit` |
| The slot, the ESP and the disk | `tools/mkdisk.py` | `out\DISK\disk.img` |

All `out` and `obj` paths are under `D:\claudelocal\gemx` and become `out-ARCH` and `obj-ARCH` for another
`GEMX_ARCH` (see [GEMX_ARCH: the target architecture](#gemx-arch-the-target-architecture)).

## A full build, in order

The recommended way to a disk: build the sysroot, build the packages the system lists, then let `mkdisk.py` do the
rest. `mkdisk.py` builds the kernel, its modules, the firmware folder, GemX's own code and the boot program itself;
it does not build packages.

1. The sysroot (once per architecture, and again when musl, LLVM or the kernel headers change).
1. Every package `tools/userland.list` names, with `tools/pkg.py`.
1. Optionally, the slot's contents alone, assembled and checked by `tools/userland.py check`.
1. A disk with `tools/mkdisk.py`; `base0` is the one most gates use.

```sh
py -I tools\sysroot.py all
py -I tools\pkg.py zlib-ng xz bzip2 ncurses readline openssl chimerautils openssh dhcpcd
py -I tools\userland.py check
py -I tools\mkdisk.py base0
```

The second line shows only the first few names; pass every package the list names (see
[Packages and recipes](#packages-and-recipes)). `py -I tools\pkg.py list` shows every recipe and whether it is built.

`mkdisk.py base0` then:

- builds the kernel's modules for the machine (`kernel.modules()`);
- assembles the slot from the list and checks it (`userland.assemble()` and `userland.check()`); this compiles
  libtos, GEM, the Desktop, the GEM libraries, INIT and the services, and builds AESXCL, the applications,
  NetSurf's engine, Turbo Vision and the WPE module when their output is missing;
- copies the modules and the firmware into the slot;
- writes the ext4 slot image and its dm-verity hash tree;
- writes each slot's kernel: the kernel built once, with that slot's command line and IPE policy written over its placeholders;
- builds the boot program and writes the ESP and the GPT disk.

### How long it takes

| Step | Time on the 4-core build host | Source |
|---|---|---|
| A kernel with every driver, from nothing | 4 to 7 hours; a change to one driver rebuilds only it | `doc/plan.html`, section 4 |
| A slot's kernel, from the kernel built once | 15 to 36 seconds | X23 |
| A full regression: the disks, then every gate in two lanes | 2 hours 24 minutes (the disks 46 minutes) | X23 |
| The gates before a push | 20 to 40 minutes | X23 |

On the PC the kernel is built once (`tools/kernel.py`, X23). It holds placeholders of a fixed size for the
built-in command line and IPE's boot policy; a slot's kernel is that build with its own dm-verity table and root
hash written over them, and its bzImage made again with Kbuild's saved commands, in seconds. A kernel build whose
inputs did not change is not run at all. The other architectures still link a kernel for each command line.

## The sysroot

`tools/sysroot.py` builds everything a GemX program links against before any package exists. It installs into
`D:\claudelocal\gemx\sysroot\ARCH`, a case-sensitive folder.

```sh
py -I tools\sysroot.py [headers|musl-static|builtins|musl|cxx|all]
```

| Step | What it builds |
|---|---|
| `headers` | Linux's user headers (Kbuild's `headers` target in `obj\kernel\headers`), copied to `usr\include` |
| `musl-static` | a first, static-only musl, whose headers compiler-rt needs |
| `builtins` | compiler-rt's builtins, `crtbegin.o` and `crtend.o`, and clang's own headers, in a resource folder inside the sysroot (`usr\lib\clang\23`) |
| `musl` | musl 1.2.5 in full: `libc.so` and the loader `/System/lib/ld-musl-ARCH.so.1` |
| `cxx` | libunwind, libc++abi and libc++ from llvm-project 23.1.4 |
| `all` | the five in this order |

The order matters: compiler-rt needs musl's headers, and musl's `libc.so` needs compiler-rt. musl is patched twice:
`patches/musl/gemx-paths.patch` makes the loader search `/System/lib` and `/System/GEM/lib`, and
`patches/musl-win/windows-host.patch` makes musl's Makefile use response files for Windows' command-line limit.

`sysroot.py` also holds the generic CMake cross build, `cmake_cross()`, that `pkg.py` and `devkit.py` use: Ninja,
the `gxwrap` LLVM tools, and a toolchain that never runs a target program.

## The compiler and its flags

Every program for GemX is compiled by llvm-mingw's clang as a cross compiler. `tool_env()` in `tools/pkg.py` is the
one place that sets the flags; every other tool takes them from there.

| Variable | Value (x86-64) |
|---|---|
| `CC` | `clang --target=x86_64-linux-musl --sysroot=SYSROOT -resource-dir=... --rtlib=compiler-rt --unwindlib=libunwind -fuse-ld=lld -Qunused-arguments -Wl,--dynamic-linker=/System/lib/ld-musl-x86_64.so.1` |
| `CXX` | the same, plus `-stdlib=libc++ -nostdinc++` and libc++'s headers |
| `CFLAGS`, `CXXFLAGS` | `-O2 -fstack-protector-strong -fstack-clash-protection -ftrivial-auto-var-init=zero -fPIC`, plus `-D_FORTIFY_SOURCE=3` with fortify-headers once that package is built |
| `LDFLAGS` | `-fuse-ld=lld -Wl,-z,relro,-z,now -Wl,--dynamic-linker=/System/lib/ld-musl-x86_64.so.1` |
| `LD`, `AR`, `NM` ... | `ld.lld`, `llvm-ar`, `llvm-nm`, `llvm-ranlib`, `llvm-strip`, `llvm-objcopy`, `llvm-objdump`, `llvm-readelf` |
| `PKG_CONFIG` | `host\bin\pkg-config.exe`, reading only the sysroot's `.pc` files |
| `TMPDIR` | `D:\claudelocal\gemx\tmp` (`tmp-ARCH` for another architecture) |

On 32-bit ARM `-fstack-clash-protection` is left out (clang has none there); on arm64 `-mno-outline-atomics` is
added. The hardening these flags give is described in [First programs](#first-programs).

The tools that build GemX's own code add warnings on top:

| Code | Warnings |
|---|---|
| libtos, EmuCon (`tools/gemx.py`), INIT and the services (`init/`), the boot program | `-Wall -Wextra -Werror -Wno-unused-parameter` |
| GEM (`gem/`), its libraries and the system's bundles | `-std=gnu11 -D_GNU_SOURCE -D__GEMX__` and `-Wall` with a list of `-Wno-` (`GEM_CFLAGS` in `tools/gemx.py`) |
| The applications (`tools/axapps.py`) | `-Wall` with a list of `-Wno-` |
| Third-party code in `third_party/` | as its own build expects; the GEM libraries with `-w` |

## Packages and recipes

A package is a piece of third-party software built from a pinned archive. `tools/pkg.py` holds every recipe in one
table, `RECIPES`:

```sh
py -I tools\pkg.py NAME...      build NAME, and first every dependency that is not built yet
py -I tools\pkg.py list         every recipe, "built" or "-"
```

`pkg.py NAME` always builds NAME again, from a clean object folder. Its dependencies are built only when they
have never been built. If you change a library, rebuild the packages that depend on it yourself.

For each package `pkg.py`:

1. Unpacks the pinned archive (folder `pkg/NAME` in `tools/pins.txt`) into `D:\claudelocal\gemx\src\pkg\NAME` and applies `recipes/NAME/*.patch` in name order with busybox's `patch -p1`. A stamp file named after a hash of the archive and the patches means this happens only when one of them changes.
1. Builds in `obj\pkg\NAME`, logging to `obj\pkg\NAME.log`; on a failure it prints the log's end.
1. Installs with `DESTDIR` into `out\pkg\NAME`, removes libtool's `.la` files, and removes any `RUNPATH`.
1. Merges the install into the sysroot, so later packages build against it, and into `out\root`, the system tree the slot is made from. Symbolic links become spec lines in `out\root.spec`.
1. Writes `out\pkg\NAME.json`, which marks the package built.

### Recipe styles

Each recipe has a `style`:

| Style | How it builds | Recipes |
|---|---|---|
| `autoconf` | the package's `configure` run by busybox's `sh` with `--host=TRIPLE --build=x86_64-w64-mingw32 --prefix=/usr --sysconfdir=/etc --localstatedir=/var --libdir=/usr/lib`, then `make -j4` and `make install` | 46 |
| `meson` | `meson setup` with a generated cross file and native file, `meson compile`, `meson install` | 31 |
| `custom` | a function of its own in `pkg.py` or a helper tool (bzip2, OpenSSL's `Configure`, librsvg with Rust, AbiWord, libetpan, WebKit ...) | 18 |
| `cmake` | `sysroot.cmake_cross()` | 11 |
| `make` | the package's own Makefile with the variables given | 2 |
| `cports-files` | files taken straight from cports' recipe folder | 1 |

### Recipe keys

| Key | Meaning |
|---|---|
| `style` | one of the styles above |
| `deps` | packages that must be built first |
| `configure`, `configure_ARCH` | extra `configure` arguments, for all architectures or one |
| `meson`, `meson_ARCH` | extra `meson setup` options |
| `cmake` | extra CMake definitions |
| `make`, `make_args`, `install` | Makefile variables, extra `make` arguments, extra install targets |
| `cross_props` | answers written into the meson cross file's `[properties]` (see [Porting software](#porting-software)) |
| `pin` | `(folder, URL part)` when the archive is pinned elsewhere, such as OpenSSL's in folder `host` |
| `in_tree` | `configure` writes into the source tree (dhcpcd) |
| `pre` | a function run before the build that adds sources or flags |
| `hook` | a function run after the install |
| `move`, `remove` | files renamed or deleted after the install, as cports' recipe does |
| `ldflags` | extra link flags |

Two real recipes:

```python
'libpng': {'style': 'autoconf', 'configure': ['--disable-static'], 'deps': ['zlib-ng']},
'dhcpcd': {'style': 'autoconf', 'configure': [
    '--sbindir=/usr/bin', '--libexecdir=/usr/libexec', '--rundir=/run/dhcpcd', '--dbdir=/var/lib/dhcpcd',
    '--privsepuser=_dhcpcd', '--enable-privsep', '--without-libpcap'], 'in_tree': True,
    'deps': ['fortify-headers']},
```

The configure flags, patches and dependencies come from Chimera Linux's cports at the pinned commit (D4); Alpine's
aports are the second source. How to write a new recipe is in [Porting software](#porting-software).

## The userland list

`tools/userland.list` decides what reaches a slot: nothing that is not listed goes in. Each line names a package,
then the files the checker must find for it; a bare name means `/System/bin/NAME`.

```text
openssh         ssh ssh-keygen scp sftp sshd /System/libexec/sshd-session /System/libexec/sshd-auth /System/libexec/sftp-server
dhcpcd          dhcpcd
```

Besides the recipes of `pkg.py`, the list has GemX's own parts:

| Name | What it adds |
|---|---|
| `musl` | `libc.so` and the loader, from the sysroot |
| `llvm-runtime` | libunwind, libc++abi, libc++ from the sysroot, only what a program needs |
| `gemx-init` | INIT, the account tool, the services, `init/settings` (into `/System/Settings`) and `init/share` (into `/System/share`) |
| `gemx-tos` | libtos, the DSP library, EmuCon |
| `gemx-fonts` | the fonts in `/System/Fonts`, GEM's themes |
| `gemx-gem` | GEM's libraries, GEM.PRG and its helpers, the GEM libraries, the Desktop, keyboard layouts |
| `gemx-tvision` | Turbo Vision and its demos |
| `gemx-aesxcl` | AESXCL, GemX's applications, libpim and pimsync |
| `gemx-netsurf`, `gemx-wpe` | NetSurf's engine; WPE WebKit's GEM module and NetsurfWPE |

Comment lines `# Xn: ...` start a phase. A line that starts with `x86_64:` or `aarch64:` is for that architecture
only.

### From a package to the slot

`userland.assemble()` copies each listed package's install tree into the slot the D26 way:

| In the package | In the slot |
|---|---|
| `usr/bin`, `usr/sbin`, `bin`, `sbin` | `/System/bin` |
| `usr/lib`, `lib` | `/System/lib` |
| `usr/libexec` | `/System/libexec` |
| `usr/share` | `/System/share` |
| `etc` | `/System/Settings` |

Headers, static and libtool archives, pkg-config and CMake files, manuals, info and other documentation, `var`,
and the unversioned `lib*.so` links are left out; the Developer component carries what a compiler needs. Files get
mode 0755 (programs and libraries) or 0644, and `shadow` 0600, from spec lines.

### The check

`py -I tools\userland.py check` assembles the slot into `out\disk\userland` and fails on:

- a listed file that is missing;
- a link whose target is not in the slot;
- an ELF program whose loader is not `/System/lib/ld-musl-ARCH.so.1`;
- a program that is not position-independent, or has an `RPATH` or `RUNPATH`;
- a segment that is both writable and executable, or an executable stack;
- a library a program needs (`DT_NEEDED`) that is in neither `/System/lib` nor `/System/GEM/lib`;
- a set-user-ID or set-group-ID mode.

It ends with "userland: N files, N links, N ELF files; checked" or "FAILED". `mkdisk.py` runs the same check and
stops if it fails. A package listed but not built stops it with "NAME is not built (py -I tools\pkg.py NAME)".

### Building part of the list

Two variables let a slot take less than the whole list. Both are for gates and bring-up, never for a system you
ship.

| Variable | Effect |
|---|---|
| `GEMX_PHASES` | only these phases, e.g. `X3,X8` (the lines before the first `# Xn:` header count as X3) |
| `GEMX_SKIP` | leave out these packages within the phases taken, e.g. `wpe,gemx-wpe` |

## GemX's own code

GemX's own libraries and programs are not packages. Their tools compile them with the same compiler and flags:

```sh
py -I tools\gemx.py libtos|emucon|gem|desktop|apps
py -I tools\gemlibs.py [libs|demos|all]
py -I tools\aesxcl.py [lib|sdk|demos|all]
py -I tools\axapps.py [NAME...]
py -I tools\pim.py
py -I tools\tvision.py [lib|demos|all]
py -I tools\netsurf.py
py -I tools\wpegem.py
```

| Command | Sources | Builds |
|---|---|---|
| `gemx.py libtos` | `lib/tos`, `third_party/hatari-dsp`, `third_party/emutos-fonts` | `libtos.so.0`, the headers (`osbind.h` ...), `libdsp56k.so.0` |
| `gemx.py emucon` | `cli/` | `EmuCon` |
| `gemx.py gem` | `gem/` | `libvdi.so.0`, `libaes.so.0`, `libgem.so.0`, GEM.PRG, GEMVDI.PRG, LOGIN.PRG, VNCSRV.PRG, GEM68.PRG, ATARIRUN.PRG, `openurl`, CALC.PRG, `libmeta.so`, `ASSIGN.SYS` |
| `gemx.py desktop` | `gem/desktop` | `Desktop.axf`, `appinst`, PRINTD.PRG, the AES's `.mo` files |
| `gemx.py apps` | `gem/console` | `Console.axf` |
| `gemlibs.py libs` | `third_party/cflib`, `third_party/windom`, `third_party/flydials`, `gem/lib/bgi` | `libcflib.so.0`, `libwindom.so.0`, `libflydial.so.0`, `libgraphics.so.0` and their headers |
| `gemlibs.py demos` | the libraries' own demos | `out\gemx\gemtests`, for the gate gemlib0 |
| `aesxcl.py lib` | AES-X's `aesxcl/` at a pinned commit | `libaesxcl.so.0` |
| `aesxcl.py sdk` | the same | the SDK headers (`aesxcl.h`, `aesxcl.hpp`, `vcl.h`, `xfm.h` ...) and `aesxcl-cc`, `aesxcl-c++` |
| `aesxcl.py demos` | AES-X's demos | FORM1.PRG ... CPPDEMO.PRG, for the gate ax0 |
| `axapps.py` | `apps/NAME` | `Name.axf` for each application |
| `pim.py` | `lib/pim` | `libpim.so.0`, `pimsync` |
| `tvision.py` | `third_party/tvision` | `libtvision.so.0`, tvdemo, tvedit, tvhello |
| `netsurf.py` | the NetSurf package and `recipes/netsurf` | `libnetsurf.so.0`, `libnsembed.so.0` |
| `wpegem.py` | `gem/wpe` | `libwpe-platform-gemx.so`, `netsurf-wpe` |

Programs that run in ST mode are linked with `lib/st/stnote.S`, the ELF note the kernel's ST-mode patch reads
(see [The kernel and drivers](#the-kernel-and-drivers)).

### AESXCL comes from AES-X

AESXCL is developed in its own repository, AES-X. `tools/aesxcl.py` takes it from a local clone at the commit in
`COMMIT` with `git archive`, so the clone's working state does not matter.

| Variable | Effect |
|---|---|
| `AESXCL_REPO` | the clone to read; default `%USERPROFILE%\ClaudeSpace\AES-X` |
| `AESXCL_TREE` | build this working folder as it is instead (unpinned; for work on AES-X itself) |
| `AESXCL_BUILD` | build into this folder's `out` and `obj`, writing nothing of GemX's |

To move GemX to a newer AESXCL, change `COMMIT` in `tools/aesxcl.py` and run the gate ax0 and the application
gates.

## The kernel, firmware and the Developer component

These three are described in full elsewhere; here is what to run.

```sh
py -I tools\kernel.py pc
py -I tools\firmware.py
py -I tools\devkit.py
```

| Command | What it does |
|---|---|
| `kernel.py pc` | configures, checks and builds the PC's kernel with its modules, into `out\kernel\pc`. `mkdisk.py` does this itself; run it alone when you work on the kernel. See [The kernel and drivers](#the-kernel-and-drivers). |
| `firmware.py` | unpacks the pinned linux-firmware and writes every file zstd-compressed into `obj\firmware\VERSION`, once; prints "firmware: VERSION: N files, N links, N MB". `mkdisk.py` copies the folder into each slot. |
| `devkit.py tblgen` | LLVM's and clang's tablegen as Windows programs |
| `devkit.py llvm` | clang, lld and the LLVM tools cross-built for GemX |
| `devkit.py` | both, then GNU make for GemX; `mkdisk.py dev0` adds the result to the slot |

The Developer component is what makes a GemX machine able to compile: `/System/bin/clang` and friends, `make`,
the headers in `/System/include` and `/System/GEM/include`, and the libraries' link names. How a programmer uses it
is in [First programs](#first-programs).

## Tools that stand in for Unix ones

Package builds call tools the Windows host does not have: `glib-compile-resources`, `glib-compile-schemas`,
`msgfmt`, `intltool`, `pkg-config` and others. GemX reimplements each in Python and points the builds at them
through the meson cross file and shell wrappers in `host\bin`. They are listed and explained in
[Porting software](#porting-software).

## Building for another architecture

Set `GEMX_ARCH` and run the same commands. The host tools are shared; everything else goes to the architecture's
own folders.

```sh
$env:GEMX_ARCH = 'aarch64'
py -I tools\sysroot.py all
py -I tools\pkg.py zlib-ng xz bzip2
py -I tools\mkdisk.py base0
```

The machine's kernel fragment follows from the architecture (`arm64` for aarch64, `rpi` for arm), and `mkdisk.py`
writes the disk to `out-ARCH\base0\disk.img`. 32-bit ARM has no UEFI: its ESP holds the Raspberry Pi's firmware
files and the kernels as `KERNELA.IMG` and `KERNELB.IMG`.
