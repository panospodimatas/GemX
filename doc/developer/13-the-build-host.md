# The build host

GemX is built entirely on one Windows machine, the *build host*. Every program, library, kernel and disk image is
compiled and written there with llvm-mingw's clang and a set of Python tools; there is no Linux build machine and
no build VM. QEMU runs on the same host, but only to test what was built (the gates, see
[Testing and gates](#testing-and-gates)). This decision is D5 in `doc/plan.html`, and section 10 of the plan,
"Building on Windows", gives the reasons and the problems that had to be solved.

This chapter tells you what the host needs, where everything lives, how downloads are pinned, which host tools
GemX builds for itself and why, and how to set up a host from nothing. [Building the system](#building-the-system)
then takes you through the build itself.

## What the build host needs

Install these programs yourself. They are not pinned in `tools/pins.txt`; the tools find them at fixed paths or
on `PATH`.

| Program | Where the tools look | What uses it |
|---|---|---|
| Windows 11 (x86-64) with per-folder case sensitivity and Developer Mode | -- | everything; see [Case-sensitive folders and links](#case-sensitive-folders-and-links) |
| Python 3.14 | `py` on `PATH` | every tool; `compression.zstd` (new in 3.14) compresses modules and firmware |
| llvm-mingw (UCRT, x86-64), release 20261020 | `D:\claudelocal\llvm-mingw\llvm-mingw-20261020-ucrt-x86_64` (`LLVM_MINGW` in `tools/hostw.py`) | every compile, host and target |
| A Python venv with meson, ninja, Mako and PyYAML | `D:\claudelocal\tools-venv\mesa` (`MESON` in `tools/pkg.py`, `NINJA` in `tools/sysroot.py`) | meson and CMake builds |
| CMake | `cmake` on `PATH` (`tools/sysroot.py`) | compiler-rt, libc++ and the CMake packages |
| Git for Windows | `C:\Program Files\Git` | its `perl.exe` (OpenSSL's and WebKit's build scripts), `patch.exe` (`tools/wpepatch.py`), `ssh` and `ssh-keygen` (the gates) |
| QEMU for Windows | `C:\Program Files\qemu` (`QEMU_DIR` in `tests/qemu/base0.py` and `tools/gxrun.py`) | the gates and `tools/gxrun.py` only |

Everything else -- GNU make, the shell and its utilities, flex and bison, OpenSSL, mke2fs, Rust, Ruby, the kernel
and every package -- is a pinned download built or unpacked by the tools.

The venv is an ordinary Python virtual environment. Create it once with the same Python:

```sh
py -m venv D:\claudelocal\tools-venv\mesa
D:\claudelocal\tools-venv\mesa\Scripts\python.exe -m pip install meson==1.12.1 ninja==1.13.2 mako==1.4.3 pyyaml==6.0.3
```

meson runs through `tools/mesonw.py` with this venv's Python, and Mesa's build scripts need Mako and PyYAML from
the same interpreter (the comment above `glib_binaries()` in `tools/pkg.py`).

> The paths above are written into the tools as constants. If you install somewhere else, change the constant in
> the tool rather than adding a second way to find the program.

## How to run a tool

Every tool is a Python script in `tools/`, run from the repository's root:

```sh
py -I tools\fetch.py
```

Always pass `-I` (isolated mode): Python then imports nothing from the current folder or from `PYTHON*`
environment variables. Each tool puts its own folder at the front of `sys.path` itself, so the tools still find
each other (`import arch, fetch, hostw`). Each tool's first lines are a comment saying what it does and how to
run it; the Reference, *Build tools*, collects those headers in one place.

The gates follow the same rule: `py -I tests\qemu\NAME.py`.

## The folders under D:\claudelocal

The repository holds sources only. Everything the build downloads, unpacks or produces lives under
`D:\claudelocal`, outside the repository, so a checkout stays small and `git status` stays clean.

| Folder | What is in it | Made by |
|---|---|---|
| `llvm-mingw\llvm-mingw-20261020-ucrt-x86_64` | the compiler (installed by you) | you |
| `tools-venv\mesa` | meson, ninja, Mako, PyYAML | you |
| `gemx\dl\FOLDER` | every pinned download, in the folder `tools/pins.txt` names | `tools/fetch.py` |
| `gemx\src` | unpacked sources: `linux-6.18.63-HASH` (one tree per set of patches), `musl-1.2.5`, `llvm-project-23.1.4.src`, `pkg` (packages) | `tools/kernel.py`, `tools/sysroot.py`, `tools/pkg.py` |
| `gemx\host` | host tools: `bin`, `lib`, `include`, `llvmw`, `openssl`, `perl5`, `glib`, `rust`, `cargo-home`, `mke2fs.conf` | `tools/hostw.py`, `tools/pkg.py`, `tools/rust.py` |
| `gemx\sysroot\ARCH` | the target's headers and libraries: kernel headers, musl, compiler-rt, libc++, every built package | `tools/sysroot.py`, `tools/pkg.py` |
| `gemx\obj` | object trees: `kernel\MACHINE`, `pkg\NAME`, `gemx`, `firmware`, `efiboot`, `llvm-host`, `llvm-gemx` ... | every build tool |
| `gemx\out` | results: `kernel\MACHINE`, `pkg\NAME`, `root`, `gemx\...`, `disk\userland`, one folder per disk (`base0`, `dev0` ...), gate logs | every build tool and gate |
| `gemx\tmp` | `TMPDIR` for the builds | `tools/pkg.py`, `tools/hostw.py` |
| `gemx\keys` | the gates' signing keys (`system-gate.pem`, `axf-gate.pem`), made at first use, never in the repository | `tools/mkupdate.py`, `tools/mkaxf.py` |

The x86-64 build uses `obj`, `out` and `tmp`. Another architecture uses `obj-ARCH`, `out-ARCH` and `tmp-ARCH` beside
them, and `src\pkg-ARCH` for its package trees, so two architectures can be built side by side (see
[GEMX_ARCH: the target architecture](#gemx-arch-the-target-architecture)). The host tools in `gemx\host` are shared
by all architectures.

> Two builds of the same architecture share `obj`, `out` and `tmp`. Never run two of them at once, and never run
> a build while a gate is reading the disk it is rewriting.

## Downloads and pins

Every file the build downloads is listed in `tools/pins.txt`, one per line:

```text
folder URL algorithm:checksum
```

For example:

```text
linux https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.63.tar.xz sha256:81764a54...
```

| Field | Meaning |
|---|---|
| folder | where the file goes under `D:\claudelocal\gemx\dl` (`linux`, `firmware`, `cports`, `host`, `musl`, `llvm`, `pkg/NAME`, `crates` ...) |
| URL | where it comes from; the file name is the URL's last part |
| checksum | `sha256:HEX` when the project publishes a SHA-256, `sha512:HEX` when GemX recorded the sum itself |

A comment above each group says where the checksum came from (the project's signed sums file, a GPG check, cports'
recipe at its pinned commit, or our own record).

`tools/fetch.py` downloads what is missing and checks everything:

```sh
py -I tools\fetch.py            every pin
py -I tools\fetch.py host       the pins in folder host
py -I tools\fetch.py musl-1.2   the pins whose URL contains musl-1.2
```

Each run checks the checksum of every matching file, old or new. A file whose checksum differs is deleted and the
run ends with exit status 1. Downloads are written as `NAME.part` and renamed when complete, so an interrupted
download never looks finished.

The build tools never download anything themselves. If a tool stops because a file in `dl` is missing, run
`fetch.py` with a pattern that matches it.

### Adding a pin

1. Add the line with the checksum `sha512:PENDING`.
1. Run `py -I tools\fetch.py PATTERN`. It downloads the file and prints its SHA-512 with "record this in
  pins.txt".
1. Check the file against what the upstream publishes (a signature, a sums file), then replace `PENDING` with the
  printed sum and write a comment saying where the sum came from.

If the upstream publishes a SHA-256, pin that instead; it is checked against the upstream's own word rather than
against our first download.

## Host tools

Linux's Kbuild and many packages' build systems expect a Unix host: `make`, `sh`, `sed`, `perl`, `python3`,
`pkg-config`, host C programs that use POSIX calls. `tools/hostw.py` builds or wraps all of them for Windows and
puts them in `D:\claudelocal\gemx\host\bin`, which the build tools put first on `PATH`.

```sh
py -I tools\hostw.py TARGET
```

| Target | What it makes | Notes |
|---|---|---|
| `make` | `make.exe`, GNU make 4.4.1 | built from make's own Windows sources with llvm-mingw's clang |
| `busybox` | `busybox.exe` (busybox-w32) and one hard link per applet: `sh.exe`, `sed.exe`, `awk.exe` ... | the shell and utilities for every Makefile and configure script |
| `bison` | `flex.exe`, `bison.exe` (win_flex_bison 2.5.25) | Kconfig's lexer and parser |
| `winhost` | `host\lib\libwinhost.a`, `host\lib\binmode.o` | the POSIX pieces host programs need (below) |
| `wrap` | `gxwrap.exe` as `clang`, `clang++`, `ld.lld`, `llvm-ar`, `llvm-nm`, `llvm-objcopy`, `llvm-objdump`, `llvm-readelf`, `llvm-strip`, `llvm-ranlib` in `host\llvmw` | stand-ins for the LLVM tools (below) |
| `perl` | `perl.exe` | Git for Windows' perl with `-I host\perl5`, the modules Git's perl lacks |
| `python3` | `python3.exe` | the Python running `hostw.py`, under the name Kbuild calls |
| `pkgconfig` | `pkg-config.exe` | Python running `tools/pkgconf.py` |
| `libelf` | elfutils 0.193's libelf, without zlib | for objtool |
| `openssl` | OpenSSL 3.6.5's static libcrypto and `openssl` program in `host\openssl` | the kernel's module signing; built with OpenSSL's own Configure (`mingw64`) and Makefile |
| `mke2fs` | `mke2fs.exe` and `host\mke2fs.conf` (e2fsprogs 1.47.4) | ext4 images with case folding; patched by `patches/e2fsprogs-win/windows-host.patch` |
| `gperf` | `gperf.exe` 3.3 | packages that generate hash tables |
| `all` | all of the above | see the order in [Setting up a host from nothing](#setting-up-a-host-from-nothing) |
| `diff-e2fs` | rewrites `patches/e2fsprogs-win/windows-host.patch` from the unpacked tree | after you change e2fsprogs' sources |

`hostw.py` also defines the environment the other tools use (`hostw.env()`): `PATH` with `host\llvmw`, `host\bin`,
`host\openssl\bin`, llvm-mingw and `System32`; `BB_OVERRIDE_APPLETS=make`, so busybox's shell runs GNU make rather
than its own applet; and `BB_GLOBBING=0`, so busybox-w32 does not expand `*` in command lines a second time.

### tools/winhost: POSIX for host programs

Kbuild's host programs (fixdep, conf, modpost, kallsyms, objtool and others) and mke2fs are Linux programs. They
are compiled for Windows against a small compatibility layer in `tools/winhost/`:

| File | What it gives |
|---|---|
| `winhost.c` | `mmap` on Windows file mappings, `popen` and `system` through busybox's `sh`, `pread`, `pwrite`, `err` and `warn`, `sendfile`, musl's regex and fnmatch ... linked into every host program |
| `include/` | headers Windows lacks: `endian.h`, `byteswap.h`, `err.h`, `sysexits.h`, `termios.h`, `alloca.h`, `features.h`, `libintl.h`, parts of `sys/`, `arpa/`, `netinet/`, `asm/`, `linux/`, and `winhost.h`, forced into every file |
| `binmode.c` | makes files open in binary mode, as on Unix |
| `wrap/gxwrap.c` | the wrapper behind `host\llvmw\*.exe`, `perl.exe`, `python3.exe` and `pkg-config.exe`: it runs the real program with extra arguments and turns `/dev/null` into `NUL` |
| `launch.c` | `NAME.exe` beside `NAME.cmdline` runs the command line in that file with its own arguments (GLib's Python tools as programs, for CMake's and meson's custom commands, where a `.bat` breaks) |
| `libelf/`, `gperf/`, `perl5/` | the configuration headers and stand-in modules these three need on Windows |

The flags that bring the layer in are in `hostw.kbuild_flags()`: `-mno-ms-bitfields` (so bit-field structures have
Linux's layout; objtool's `orc_entry` is otherwise 8 bytes instead of 6), `-isystem host\include`,
`-include winhost.h`, and `binmode.o` and `libwinhost.a` at link time.

### tools/lp64.py: long is 64 bits

Windows is LLP64: `long` is 32 bits. Linux's host tools are written for LP64, where `long` holds an address.
`tools/lp64.py` rewrites a copy of such a source before it is compiled: `long` becomes `long long`, `1UL` becomes
`1ULL`, `strtoul` becomes `strtoull`, `ULONG_MAX` becomes `ULLONG_MAX`, the `l` builtins get their `ll` forms,
and `%lx`-style conversions in strings get a second `l`. System headers are not touched.

```sh
py -I tools\lp64.py FILE...     print the rewritten files, to check by eye
py -I tools\lp64.py             run the self-test
```

`tools/kernel.py` applies it to objtool and to the host programs whose output reaches the kernel image (`LP64_HOST`
in `kernel.py`: modpost, kallsyms, sorttable, relocs, vdso2c, mkpiggy, gen_init_cpio and their headers). A change
to `lp64.py` changes the hash of the kernel tree, so the tree is unpacked again.

## Case-sensitive folders and links

The kernel tree, the sysroot and the system's own tree contain names that differ only in case (the kernel headers'
`xt_MARK.h` and `xt_mark.h`, for example). NTFS can be case-sensitive per folder, and the tools turn that on for
every folder that needs it:

```sh
fsutil file setCaseSensitiveInfo PATH enable
```

`kernel.case_sensitive()` runs this command and stops the build with "could not make PATH case-sensitive" if it
fails. It is used for the unpacked kernel tree, the kernel's object folders, the sysroot, the firmware tree and the
staging folders `tools/mkdisk.py` writes disks from. You do not run it yourself, but the host must allow it.

Turn Windows' **Developer Mode** on. The plan (section 10) keeps it on so symbolic links can be made without
administrator rights; `tools/pkg.py` makes them when it installs a package's links. Kbuild's own symlinks are a
different story: the kernel tarball's links have forward-slash targets that native Windows programs cannot follow,
so `tools/kernel.py` replaces each with a copy of what it points to.

Other Windows limits the tools work around, so you know what you are looking at when you meet them:

| Limit | Where it is handled |
|---|---|
| A command line is at most 32767 characters | response files (musl, `patches/musl-win/windows-host.patch`); `short_includes()` and `short_lists()` in `tools/kernel.py` for long include and device-tree lists |
| `:`, `*`, `?`, `"`, `<`, `>` and `|` cannot appear in a file name | archive members with them are skipped when a package is unpacked (`unpack()` in `tools/pkg.py`) |
| `/dev/null` does not exist | `gxwrap` turns it into `NUL` |
| Windows file modes are 0777 | images get 0755 and 0644 modes from spec lines, never from the host file system |
| Hard links share no inode number through mke2fs | firmware and staged files are copied, never hard-linked |
| CRLF and `D:/` paths in dependency files | fixdep reads both (`patches/kbuild-win/windows-host.patch`) |

## GEMX_ARCH: the target architecture

The environment variable `GEMX_ARCH` chooses the architecture every tool builds for. `tools/arch.py` reads it and
gives the other tools their constants.

| `GEMX_ARCH` | Machine | Kernel fragment | Image | clang target | Folders |
|---|---|---|---|---|---|
| `x86_64` (default) | the PC | `pc` | `bzImage` | `x86_64-linux-musl` | `obj`, `out`, `sysroot\x86_64` |
| `aarch64` | QEMU's virt machine, the Raspberry Pi 4 | `arm64` | `Image` | `aarch64-linux-musl` | `obj-aarch64`, `out-aarch64`, `sysroot\aarch64` |
| `arm` | the Raspberry Pi 1 B+, 2, 3 A+ and 3 B+ | `rpi` | `zImage` | `armv6kz-linux-musleabihf` | `obj-arm`, `out-arm`, `sysroot\arm` |

Set it for one command in PowerShell:

```sh
$env:GEMX_ARCH = 'aarch64'; py -I tools\sysroot.py all
```

Any other value stops the tool with "GEMX_ARCH=VALUE: x86_64, aarch64 or arm".

> x86-64 comes first: it has the ISO and the installer (X24, [Disks, boot and updates](#disks-boot-and-updates)),
> and the gates run on it alone. The other architectures are built but not gated. When you change something
> shared, build and gate x86-64.

## Setting up a host from nothing

Do these steps in order. Each is safe to run again; a tool that finds its result up to date does little.

1. Install Python 3.14, Git for Windows, CMake and QEMU, and unpack llvm-mingw 20261020 (UCRT, x86-64) into
  `D:\claudelocal\llvm-mingw`.
1. Turn on Developer Mode in Windows' settings.
1. Create the venv in `D:\claudelocal\tools-venv\mesa` (see [What the build host needs](#what-the-build-host-needs)).
1. Clone the repository and open a terminal at its root.
1. Download and check every pin with `fetch.py`.
1. Build GNU make and busybox, then all the host tools.
1. Run the LP64 rewriter's self-test; it prints "lp64: self-test passed".
1. Build the sysroot: kernel headers, musl, compiler-rt, libc++.
1. Go on with [Building the system](#building-the-system).

Steps 5 to 8 as commands:

```sh
py -I tools\fetch.py
py -I tools\hostw.py make
py -I tools\hostw.py busybox
py -I tools\hostw.py all
py -I tools\lp64.py
py -I tools\sysroot.py all
```

Build `make` and `busybox` on their own first. `all` builds them last, but OpenSSL and mke2fs are built with
`make.exe` and busybox's `sh`, and the `perl` and `python3` wrappers are written into `host\bin`, a folder only
the `make` and `busybox` steps create.

Rust is needed only for librsvg; `tools/pkg.py` installs it with `tools/rust.py` the first time a recipe needs it.
You can do it beforehand with `py -I tools\rust.py install` (Rust 1.96.1 from pinned files into
`D:\claudelocal\gemx\host\rust`; no rustup).

For another architecture, repeat the sysroot step and everything after it with `GEMX_ARCH` set. The host tools are
built once.
