# Introduction

GemX is an operating system that puts the Atari's TOS, MiNT and GEM on the Linux kernel. A program written for
GemX calls GEMDOS, the BIOS, the XBIOS, the AES and the VDI by their Atari names, and the calls are answered
natively, at the speed of the machine, by libraries that sit on Linux's own system calls. Underneath is the real
Linux kernel with musl as the C library, and everything is built with LLVM.

This chapter says what GemX is made of, where each part runs, how the system protects itself, who this book is
for and how it is organised.

## What GemX is

GemX keeps the programming model of the Atari: a GEM program opens a virtual workstation, creates windows, waits
in `evnt_multi` and draws with the VDI; a TOS program calls `Fopen`, `Malloc` and `Pexec`. The same source
builds on GemX with the names, numbers and argument orders the Atari headers had. What changes is what is under
the calls:

- every program is an ordinary Linux process, scheduled pre-emptively on every CPU (SMP);
- GEMDOS, the BIOS and the XBIOS are a shared library inside each program (`libtos`), not a kernel;
- the AES and the VDI are shared libraries inside each program (`libaes`, `libvdi`), and one display server,
  `GEM.PRG`, owns the screen, the keyboard, the mouse and the windows;
- several people can have accounts, each with a home folder and their own GEM session;
- the system itself is sealed: it sits on a read-only slot that the kernel verifies block by block.

The x86-64 PC is the main target; the other architectures in the tree are built but not the subject of this
book. A pointer is 64 bits; a GEM word is still 16 bits.

## The layers of GemX

From the bottom up:

| Layer | What it is | Source | On the disk |
|---|---|---|---|
| Linux kernel | Linux 6.18 LTS with GemX's own configuration fragments and two small patches (ST mode, and a Mac mini fix) | `kernel/*.config`, `patches/linux/` | the signed kernel image on the ESP; drivers as signed modules in `/System/Modules` |
| musl | the C library, with fortify-headers; its loader is `/System/lib/ld-musl-x86_64.so.1` | `patches/musl/` | `/System/lib` |
| The TOS layer | `libtos`: GEMDOS, BIOS, XBIOS and FreeMiNT's calls answered on Linux's calls | `lib/tos` | `/System/GEM/lib/libtos.so.0` |
| GEM | `libvdi` (the VDI on cairo), `libaes` (the AES), `libgem` (gemlib's bindings) and `GEM.PRG`, the server | `gem/lib`, `gem/server` | `/System/GEM/lib`, `/System/GEM/libexec/GEM.PRG` |
| The Desktop | the GEM Desktop, the dock and Settings | `gem/desktop` | `/System/GEM/libexec/Desktop.axf` |
| The applications | the system's own applications, written with AESXCL; the Console window | `apps/*`, `gem/console` | `/System/GEM/Applications`, seen in `/Applications` |
| GEM68 | a 68030 with its FPU (Musashi) that runs Atari ST, TT and Falcon programs with GemX's GEMDOS, AES and VDI | `gem/gem68`, `third_party/musashi` | `/System/GEM/libexec/GEM68.PRG` |

Beside the layers sit the system's servers in `init/`: INIT (process 1), `sessiond` (the login form and each
person's session), `admind` (an admin's changes to the machine), `mediad` (removable volumes) and the sandbox
helper. [System services](#system-services) describes them.

The libraries that programs link with are GemX's own (libtos, libaes, libvdi, libgem, AESXCL) and the upstream
libraries the system carries (cairo, FreeType, GLib, SDL3, GTK 3 and more), all built from pinned sources on the
Windows build host.

## What runs where

A GemX program is a Linux ELF executable. The names `.PRG`, `.TOS` and `.TTP` are kept as the Atari used them,
but the file is native code for the machine's CPU:

- **The TOS layer runs inside your program.** When you call `Fopen`, the `gemdos()` macro in `<osbind.h>` calls
  `__gemdos`, a C function in `libtos`, which turns the path into a Linux path and calls `open`. There is no trap
  and no kernel of GemX's own. A bad pointer passed to a call gives `EIMBA`, not a crash, because libtos reads
  and writes your memory through `process_vm_readv` and `process_vm_writev` on your own process.
- **Most of the AES and all of the VDI run inside your program too.** The VDI draws with cairo straight into the
  screen, a shared memory that every GEM program maps. Objects, resources, forms, alerts and the file selector
  are answered in the program. What concerns more than one program -- the list of programs, messages, events,
  windows and the menu bar -- goes to `GEM.PRG` over a socket.
- **GEM.PRG is the display server.** One runs for each session, as the person. It shows the screen on the
  display through DRM/KMS, reads the keyboard and the mouse from evdev, keeps the windows and sends the
  events. It starts the Desktop when it is given no other program.
- **The system's servers run as root or as their own users**, started by INIT. A program talks to them over
  sockets; nothing is setuid.
- **Atari programs run in GEM68.** A 68000 program from `~/Atari` (the Atari's C:) runs inside `GEM68.PRG`,
  whose emulated CPU makes the same GEMDOS, AES and VDI calls as a native program. See
  [Atari programs](#atari-programs).

Because a GemX program is a Linux process, it can also use every POSIX and Linux call that musl offers. The
Atari calls and the POSIX calls work on the same file descriptors: a GEMDOS handle is a Linux descriptor.

## Security in brief

GemX is hardened by default. What matters to a programmer is this:

- **The system is sealed.** `/System` lives on a read-only ext4 slot checked by dm-verity; the kernel refuses a
  block that does not match. A program can never change the system, and neither can an admin by hand: only a
  signed update writes the other slot.
- **Changes live on Data.** The person's files, installed applications and the machine's settings are on the
  Data partition, mounted at `/var` and shown through `/home`, `/Applications` and `/System/Settings`.
- **No setuid programs and no root login.** An admin's changes go through `admind`, which checks the caller and
  their password.
- **Applications can be sandboxed.** A bundle whose `NAME.inf` names rights runs inside
  `/System/libexec/sandbox`: Landlock limits its files and network, a seccomp list refuses the calls no
  application needs, and a folder it can write to is never one it can run code from. See
  [Applications and bundles](#applications-and-bundles).
- **Every program is built hardened**: position-independent, with stack protection, stack-clash protection,
  zeroed automatic variables, full RELRO and FORTIFY. [First programs](#first-programs) lists the flags.
- **The firewall refuses first.** Only replies, DHCP and ICMP come in; SSH is off until an admin turns it on.

Further protections -- a seccomp filter around the display server, restarting a server that ends, trusted
dialogs and files chosen through the file selector for sandboxed bundles -- are planned (plan step X20).

## Who this book is for

The book has two kinds of reader.

- **Programmers writing programs for GemX** (Part I). You know C, or C++, and you want to write a console
  program, a GEM program or an application with AESXCL, or bring an Atari program's source across. You do not
  need to know Linux well, but it helps to know that your program is a Linux process.
- **Developers working on GemX itself** (Part II). You build the system on the Windows host, change its
  libraries, the kernel configuration or a recipe, and run the gates that test it.

If you have written for TOS, MiNT or MagiC before, most of Part I will be familiar: read
[The TOS layer](#the-tos-layer) and [The AES and the VDI](#the-aes-and-the-vdi) for what is different.

## How the book is organised

**Part I, Programming for GemX.**

| Chapter | What it covers |
|---|---|
| 1 *Introduction* | This chapter. |
| 2 [The system](#the-system) | The folders, the sealed slots and Data, case-insensitive names, users, where libraries and headers live, what a program may write. |
| 3 [First programs](#first-programs) | The toolchain on GemX and the cross build on Windows, hello in TOS, GEM and AESXCL, running them, the hardening flags. |
| 4 [The TOS layer](#the-tos-layer) | `libtos`: GEMDOS, the BIOS, the XBIOS and MiNT's calls, paths, the console and conio, sound, shared libraries, `gemxsys.h`. |
| 5 [The AES and the VDI](#the-aes-and-the-vdi) | `libaes`, `libvdi`, `libgem`, `GEM.PRG` and its transport, events, windows, resources, themes, a whole GEM program. |
| 6 [Applications with AESXCL](#applications-with-aesxcl) | Components, `.xfm` forms, C and the C++Builder style, gxPascal and gxBasic, the system's applications as examples. |
| 7 [The GEM libraries](#the-gem-libraries) | CF-Lib, WinDom, FlyDials, BGI and conio, Turbo Vision, the Pure C profile. |
| 8 [Other toolkits](#other-toolkits) | GTK 3 in GEM, SDL3, the web view, OpenGL and Mesa, video and sound. |
| 9 [Applications and bundles](#applications-and-bundles) | The bundle's layout, `NAME.inf`, document types, icons, installing, sandbox rights, packages. |
| 10 [Languages and keyboards](#languages-and-keyboards) | Translations, `AP_LANG`, the LOCALE folders, keyboard layouts, character sets, themes. |
| 11 [System services](#system-services) | INIT, sessiond, admind, mediad, accounts, settings, the PIM library, printing, the network. |
| 12 [Atari programs](#atari-programs) | GEM68: running ST, TT and Falcon programs, C: as `~/Atari`, what is emulated, writing for both. |

**Part II, Working on GemX.**

| Chapter | What it covers |
|---|---|
| 13 [The build host](#the-build-host) | Windows, the `D:\claudelocal` folders, pins and downloads, the host tools, case-sensitive folders. |
| 14 [Building the system](#building-the-system) | The sysroot, the kernel, packages and recipes, the userland, GemX's own libraries, `GEMX_ARCH`. |
| 15 [Disks, boot and updates](#disks-boot-and-updates) | Slots A and B, dm-verity, the ESP and gemxboot, INIT's start, signed updates, the ISO. |
| 16 [The kernel and drivers](#the-kernel-and-drivers) | The configurations, patches, modules and their signatures, firmware. |
| 17 [Testing and gates](#testing-and-gates) | `tests/`, the QEMU gates, `tools/gates.py`, `tools/gxrun.py`. |
| 18 [Porting software](#porting-software) | Recipes, patches, `third_party` and `README.GemX`, the Windows stand-ins for build tools. |
| 19 [Contributing](#contributing) | Code style, licences, commits, documentation, adding a call. |

The chapters are numbered 1 to 19 across both parts. **The GemX Reference** is the companion book: it has the
tables -- every GEMDOS, BIOS, XBIOS, MiNT, Line-A, AES and VDI call, the libraries and headers, the file system,
configuration files, environment variables, commands, build tools and gates. This book explains and shows; the
Reference lists.

## Conventions used in this book

- `Monospace` marks code, file names, commands and identifiers. Source files are named from the top of the
  GemX tree (`gem/lib/aes/aes.c`); paths on a running GemX start with `/` (`/System/GEM/include`).
- A path like `~/Developer` is in your home folder, `/home/NAME`.
- Upper case in a name (NAME, LL) is a placeholder for your own value.
- Code you can type in comes in boxes marked **example** (a whole program) or **fragment** (a piece of one).
  Every one of them is compiled for GemX, with the hardening flags and `-Wall -Wextra`, each time the book is
  checked (`tools/mkmanual.py check`), so it builds as printed.
- Shell commands are for `bash` on GemX (in the Console window or over SSH) unless they say Windows; commands
  on the build host are run from the top of the GemX tree, for example `py -I tools\devkit.py`.
- Plan steps (X22) and decisions (D27) in parentheses point into `doc/plan.html`, where the reasoning is.
- "Planned" marks something that is designed but not built.

> GemX is under active development. Where this book and the sources disagree, the sources are right: please
> report the difference.

## The licence of GemX's code

GemX's own code is licensed under the GNU General Public License, version 2 or (at your option) any later
version, **GPL-2.0-or-later**; each file says so in its `SPDX-License-Identifier` line. The theme engine
(`gem/lib/theme`) is MIT, as its files say.

The parts that come from elsewhere keep their own licences:

| Part | Licence |
|---|---|
| The Linux kernel | GPL-2.0-only |
| musl | MIT |
| LLVM (clang, lld, compiler-rt, libunwind, libc++) | Apache-2.0 with LLVM exceptions |
| Musashi (GEM68's CPU), FlyDials, Turbo Vision | MIT |
| CF-Lib | LGPL-2.1 |
| WinDom | LGPL |
| Hatari's DSP56001 core, EmuTOS's ST fonts | GPL-2.0-or-later |

Each folder in `third_party/` has its licence file and a `README.GemX` that says where the code comes from and
what GemX changed. A program you write for GemX and link with its libraries is your own work; the licences of
the libraries you link with are the ones above. [Contributing](#contributing) has the rules for code that goes
into GemX itself.
