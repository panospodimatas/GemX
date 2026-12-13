# The system

This chapter is the map. It says where things are on a running GemX, which parts can change and which cannot,
how names and people work, and what your program is allowed to write. The Reference's *The file system* has the
full lists; here is what you need to write a program.

## The folders at the root

A GemX machine shows four names at the root of its file system:

| Folder | What it holds | Who writes it |
|---|---|---|
| `/Applications` | every GEM application: the system's own and the installed ones, in one folder | only the installer (`admind`) |
| `/System` | the sealed system: programs, libraries, settings, fonts, drivers, GEM | nobody (read-only); `/System/Settings` only `admind` |
| `/home` | the people's home folders, `/home/NAME` | each person their own |
| `/Media` | one folder for each removable volume (a USB stick, a card, a disc) | `mediad` mounts them; the person at the screen writes in them |

A Desktop window on the system's disk shows only these four (`gem/desktop/deskwin.c`); there is no option to
show the rest. In a shell, `ls /` shows thirteen names, because the kernel's file systems and three compatibility links are there too:

| Hidden name | What it is |
|---|---|
| `dev`, `proc`, `sys`, `run` | the kernel's file systems; `/run` holds the servers' sockets (`/run/gem/socket`, `/run/admin.sock` ...) |
| `tmp` | a case-folding tmpfs, cleared at each start |
| `var` | the Data partition: homes, installed applications, changed settings, databases, logs |
| `bin` | a link to `System/bin` |
| `usr` | a link to `System` |
| `etc` | a link to `System/Settings` |

The three links exist for programs that name `/bin/sh`, `/usr/bin/env` or `/etc/passwd` directly. There is no
`/lib`, `/sbin`, `/opt`, `/usr/local`, `/root` or `/boot`. Because `/usr` is `/System`, a package built with
`--prefix=/usr` installs into the right places without change.

## Inside /System

| Folder | What it holds |
|---|---|
| `/System/bin` | the system's programs: Chimera's BSD-derived core tools, `bash`, OpenSSH and the Linux tools (`sbin` merged in) |
| `/System/lib` | musl (its loader `/System/lib/ld-musl-x86_64.so.1`), libc++ and every shared library |
| `/System/libexec` | the system's servers and helpers: `init`, `sessiond`, `admind`, `mediad`, `account`, `sandbox`, `update` |
| `/System/share` | terminfo, time zones, translations (`/System/share/locale`) |
| `/System/include` | the SDK's headers (with the Developer component): musl's, Linux's, libc++'s, every library's |
| `/System/Settings` | what other systems keep in `/etc`: the sealed defaults with the admin's changes laid over them |
| `/System/Fonts` | every font, for the VDI, fontconfig and GTK |
| `/System/Drivers` | drivers that run in user space or are loaded as data: Mesa's, VA-API's, printer filters; `Firmware` holds linux-firmware |
| `/System/Modules` | every kernel driver for the architecture, as signed modules; INIT loads what the devices ask for |
| `/System/GEM` | GEM's own parts (below) |

GEM's parts are together in `/System/GEM`:

| Folder | What it holds |
|---|---|
| `/System/GEM/Applications` | the applications that come with the system: Console, Notepad, Preview, Calendar ... (the sealed half of `/Applications`) |
| `/System/GEM/bin` | GEM's commands, such as `EmuCon` (on the shell's `PATH`) |
| `/System/GEM/lib` | `libtos.so.0`, `libaes.so.0`, `libvdi.so.0`, `libgem.so.0`, `libaesxcl.so.0`, CF-Lib, WinDom, FlyDials, BGI, `libpim.so.0`, `libdsp56k.so.0` |
| `/System/GEM/libexec` | `GEM.PRG` (the server), `Desktop.axf`, `LOGIN.PRG`, `GEMVDI.PRG`, `GEM68.PRG`, `PRINTD.PRG`, `VNCSRV.PRG` |
| `/System/GEM/include` | GEM's SDK headers (with the Developer component): `<aes.h>`, `<vdi.h>`, `<gem.h>`, `<osbind.h>`, `<mintbind.h>`, `<aesxcl/aesxcl.h>` ... |
| `/System/GEM/share` | themes, keyboard layouts (`keymaps`), the VDI's `ASSIGN.SYS` and drivers (`vdi`), desk accessories (`accessories`), the keys the system trusts (`keys`) |

musl's loader looks for libraries in `/System/lib`, then in `/System/GEM/lib` (`patches/musl/gemx-paths.patch`),
so a program linked with `-ltos -laes -lvdi` finds them with no `RPATH` and no `LD_LIBRARY_PATH`.

## Your home folder

Each person has `/home/NAME`, readable only by them (mode 0700). `account add` makes it with these folders:

| Folder | What for |
|---|---|
| `Desktop`, `Documents`, `Downloads`, `Music`, `Pictures`, `Videos` | the person's files |
| `Atari` | the Atari's C: drive for GEM68's programs, shown on the Desktop as "Atari C:" |
| `Fonts` | fonts the person adds; the VDI reads them after `/System/Fonts` |
| `Developer` | where to build your own programs |
| `Developer/Exact` | a folder whose names are case-sensitive (see below) |
| `.config` | the person's settings, hidden; GEM's are in `~/.config/gemx` |

The files the system keeps for a person in `~/.config/gemx` include `THEME.INF` (the appearance chosen in
Settings), `DESKTOP.INF` (the Desktop's icons, dock and preferences), `GEM.CFG` and `NVRAM`. Your own program
keeps its data in `~/.local/share/NAME`, which `ot_appdata()` makes for you (see
[The TOS layer](#the-tos-layer)); a sandboxed application may also use `~/.cache/NAME`.

## Sealed slots and the Data partition

A GemX disk has five partitions:

| Partition | File system | What it is |
|---|---|---|
| ESP | FAT | the signed kernel images, one for each slot |
| `GemX-A` | ext4 with case folding, read-only, dm-verity | the system |
| `GemX-B` | the same | the other system slot, written only by updates |
| `GemX-Swap` | dm-crypt with a key made at each start | swap |
| `GemX-Data` | ext4 with case folding | everything that changes, mounted at `/var` |

The slot that is running is mounted as `/`. dm-verity checks every block it reads against a hash tree whose root
hash is built into the signed kernel image, so a changed byte is refused, not used. An update writes the other
slot and gives it one trial start; if it does not come up, the machine goes back to the slot that worked
([Disks, boot and updates](#disks-boot-and-updates) explains it).

Data holds `/var/home` (bound to `/home`), `/var/Applications`, `/var/Settings`, `/var/db`, `/var/log`,
`/var/cache` and `/var/root`. Two folders are overlays made by INIT once Data is mounted:

- `/Applications` is the sealed `/System/GEM/Applications` with `/var/Applications` over it. An installed
  application lands in the upper layer; the system's own cannot be removed.
- `/System/Settings` is the slot's defaults with `/var/Settings` over it. What an admin changed is exactly the
  contents of `/var/Settings`; emptying it is a factory reset, and an update brings new defaults without
  touching those changes.

For you as a programmer the rule is simple: **anything under `/System` is fixed for the life of a slot.** Never
plan to write there, and never ask the person to.

## Case-insensitive names

File names on GemX are case-insensitive and keep their case, as on Windows: `Notes.txt`, `notes.TXT` and
`NOTES.TXT` are one file, and its name stays `Notes.txt` as it was made (D27). The kernel does it -- ext4 and tmpfs
case folding, and overlayfs over them -- so every program agrees: GEM, GTK, bash, SSH and SFTP.

- Names are UTF-8, folded and normalised with the kernel's Unicode tables. A name that is not valid UTF-8 is
  refused. Greek works as English does: `Έγγραφα` and `ΈΓΓΡΑΦΑ` are one name.
- GEMDOS never turns a name to upper case. `Fsfirst` returns names as they are stored, and its patterns match
  in either case: `*.PRG` finds `calc.prg`. `Dpathconf(path, DP_CASE)` answers 2: insensitive, case kept.
- Two folders keep exact names: `/System/include` (the Linux headers have pairs such as `xt_MARK.h` and
  `xt_mark.h`) and `~/Developer/Exact`, for source trees with names that differ only in case.
- Volumes from elsewhere -- an ext4 disk from another machine, a network share -- keep exact names. On those,
  libtos falls back to a folding scan of its own, so a GEM program still finds `notes.TXT` as `Notes.txt`; two
  names that differ only in case are never guessed between.
- FAT and exFAT ignore case already.

Write your program to use one spelling for each name anyway: it costs nothing and keeps it portable.

The Atari's 8.3 view of names belongs to GEM68's C: alone; a native program sees long names (up to 255 bytes).

## Users, admins and the first person

GemX is a multi-user system. Each person has a Linux account, a uid from 1000, a group of their own and a home
folder; their shell is `bash`. There is no root login and no setuid program:

- **An admin** is a person in the group `wheel`. Changing the machine -- its settings, its applications, its
  accounts, an update -- goes through `admind`, which asks for the admin's name and password over
  `/run/admin.sock`. The Desktop's Settings pages and the `appinst` installer are its clients.
- **The first person** is the first account on the machine: the lowest uid from 1000. A machine installed
  without a screen (a server, a test machine) makes it at the first start from `/var/db/gem/first-person`.
- **A session** is one person at the screen. `sessiond` shows the login form, then runs `GEM.PRG` as that
  person in their home folder. When it ends (Log out, Shut down) every process of theirs is ended.

Accounts are Linux's own files, `/etc/passwd`, `/etc/shadow` and `/etc/group`, kept on Data through the
Settings overlay, so people survive an update. [System services](#system-services) covers accounts in full.

## Where things live

| What | Where |
|---|---|
| Programs of the system | `/System/bin` (on `PATH`), `/System/GEM/bin` (on `PATH`) |
| Servers and helpers | `/System/libexec`, `/System/GEM/libexec` |
| Shared libraries | `/System/lib`; GEM's and GemX's own in `/System/GEM/lib` |
| Headers (Developer component) | `/System/include`; GEM's and GemX's own in `/System/GEM/include` |
| Fonts | `/System/Fonts`; the person's in `~/Fonts` |
| Kernel drivers | `/System/Modules` |
| User-space drivers, firmware | `/System/Drivers`, `/System/Drivers/Firmware` |
| The machine's settings | `/System/Settings` (that is, `/etc`); GEM's machine settings in `/var/db/gem` |
| A person's settings | `~/.config`, GEM's in `~/.config/gemx` |
| An application's data | `~/.local/share/NAME`, `~/.cache/NAME` |
| Themes | `/System/GEM/share/themes` (GEM's), `/System/share/themes` (their GTK twins) |
| Keyboard layouts | `/System/GEM/share/keymaps` (`.KBD` files) |
| Translations | `/System/share/locale`; an application's own beside it in its bundle |
| Logs | `/var/log` (`gem.log` has a session's `GEM.PRG` output, `mediad.log` the media server's) |

## The process model

Every program on GemX is a Linux process, and every process belongs to someone. There are no "GEM tasks" apart
from processes, and nothing runs in supervisor mode.

- **GEM.PRG is the display server** of a session. It runs as the person, owns the display through DRM/KMS, reads
  the keyboard and mouse from evdev and keeps the windows, the menu bar and the events. It listens on
  `/run/gem/socket`; a program connects the first time its AES or VDI needs the server, and the server accepts
  only the session's own person. [The AES and the VDI](#the-aes-and-the-vdi) describes the transport.
- **A GEM program is a client.** It runs as its own process, links `libaes` and `libvdi`, and draws in its own
  process into the screen that GEM.PRG shares with it. When the process ends, its connection closes and GEM.PRG
  removes its windows and menu bar at once, whether it called `appl_exit` or not.
- **Starting programs.** The Desktop, `shel_write` and `Pexec` start a program with `posix_spawn`. GEM.PRG watches
  each program it starts and tells the starter when it ends (`CH_EXIT`). A bundle that names sandbox rights is
  started through `/System/libexec/sandbox`.
- **Desk accessories** are ordinary programs in `/System/GEM/share/accessories`.
- **Global memory.** Each session has one region of shared memory, made by `sessiond` and mapped by libtos at the
  same address in every process of the session. `Mxalloc` with MiNT's global flag gives a block of it, so a
  pointer in a message means the same thing to the program that receives it.
- **Text programs** run on a terminal: the Console window (a GEM program that runs `bash` on a
  pseudo-terminal), an SSH session or the text console. GEMDOS's console calls use the process's standard
  input and output, whichever of these they are.

Because programs are processes, everything Linux offers applies: pre-emptive scheduling on every CPU, threads,
signals, pipes, sockets, `fork` and `exec`. MiNT's calls for these (`Pfork`, `Fpipe`, `Psignal`, `Fsocket` ...)
are mapped onto Linux's.

## What a program may and may not write

A program runs with its person's rights, and the folders say the rest:

| Place | May write? | Notes |
|---|---|---|
| `/System`, and everything under it | no | read-only slot; `/System/Settings` only through `admind` |
| `/Applications` | no | only the installer, through `admind` |
| `/home/NAME` (your own) | yes | `nosuid`, `nodev`; other people's homes cannot be read |
| `~/.local/share/NAME`, `~/.cache/NAME` | yes | your program's own data and cache |
| `/tmp` | yes | shared, case-folding, cleared at each start |
| `/Media/VOLUME` | yes, the person at the screen | `nosuid`, `nodev`, `noexec`: nothing there runs |
| `/var` outside the home folders | no | root's and the servers' |

A sandboxed application has less: its own data folders, the clipboard, `/tmp` and `/run/gem` always, the home folder only with
the right `files.user`, `/Media` only with `files.media`, the network only with `net.client` or
`net.server`, and the GPU and the NPU only with `gpu`. Nothing it can write can it run. If your application can do without a right, do not ask for it;
[Applications and bundles](#applications-and-bundles) shows how rights are declared.

> Keep settings in `~/.config` or `~/.local/share/NAME`, never next to the program. An application's bundle is in
> `/Applications`, which no program can write.
