# Environment variables

This chapter lists every environment variable GemX's own code reads or sets. The first half is the running
system: what INIT, sessiond and GEM.PRG put in a program's environment, and what the libraries, the servers and
the applications read. The second half is the build host: what `tools/*.py` and the gates in `tests/` read on
Windows.

A variable that a third-party library reads on its own (GTK's `GTK_THEME`, musl's `TZ`, mpv's options) is listed
only where GemX's code sets it or looks at it.

## Where a program's environment comes from

A program started in a person's session inherits its environment along this chain. Each row adds to or
replaces what the row above set.

| Who | Where | What it sets |
|---|---|---|
| INIT (process 1) | `init/init.c` | `PATH=/System/bin:/System/GEM/bin`, `HOME=/var/root`; every server INIT starts (sessiond, admind, mediad, sshd, dhcpcd, wpa_supplicant) inherits these |
| admind | `init/admind.c` | for the programs it runs (appinst, account, PRINTD.PRG, update): `PATH=/System/bin`, `HOME` the home of the person it runs the program as (a copy made as the asker), else `/var/root` |
| update | `init/update.c` | `PATH=/System/bin` |
| sessiond | `init/sessiond.c` | `PATH=/System/bin` for itself; for the person's GEM.PRG: `HOME`, `USER`, `LOGNAME`, `SHELL` from the account, `PATH=/System/bin:/System/GEM/bin`, `XDG_DATA_DIRS=/System/share`, `LANG=C.UTF-8` (only if not set), `GEMX_GLOBAL_FD=9` |
| GEM.PRG | `gem/server/gem.c` | `LANG` from `~/.config/gemx/LANG.INF` (its `locale` key, made `LL_CC.UTF-8`); removes `LC_ALL`, `LC_MESSAGES` and `LANGUAGE`; sets `CODEPAGE` and `ATARICP` from the language |
| GEMVDI.PRG | `gem/server/gemvdi.c` | `GEM_MODE` from ASSIGN.SYS's `MODE` or `/M:` when the screen is shown nowhere |
| The Desktop | `gem/desktop/deskset.c` | `HOSTNAME`, `LANG`, `CODEPAGE`, `ATARICP` when the person changes them in Settings: set in its own environment and sent to every program with `shel_write(SWM_ENVIRON, ENVIRON_CHANGE, ...)` |
| libaes | `gem/lib/aes/aes.c` | `LANG` again when the program receives `AP_LANG` (and `setlocale(LC_MESSAGES, ...)`) |
| Console.prg | `gem/console/console.c` | for the shell in its window: `COLUMNS`, `LINES`, `TERM=xterm`, `COLORTERM=truecolor`; `LC_CTYPE=en_US.UTF-8` when neither `LC_ALL`, `LC_CTYPE` nor a UTF-8 `LANG` is set |
| A login shell | `init/settings/profile` (`/etc/profile`) | `PATH=/System/bin:/System/GEM/bin` |
| sshd | `init/share/ssh/sshd_config` | `SetEnv PATH=/System/bin:/System/GEM/bin`; `PermitUserEnvironment no` |

A TOS program also sees its environment as TOS's block of strings in its basepage (`p_env`). libtos builds the
block from the Linux environment; `ARGV=` is TOS's extended-argument convention (`lib/tos/proc.c`,
`cli/cmdexec.c`, `gem/gem68/gem68.c`), not a variable a program sets by hand.

## Run time: the system and its libraries

| Variable | Read by | Values | Default | Effect |
|---|---|---|---|---|
| `HOME` | nearly every GemX program and library (`gem/lib/theme/theme.c`, `gem/lib/aes/aesx.c`, `gem/server/*.c`, `lib/tos/system.c`, `lib/pim/pim.c`, the Desktop, the applications ...) | a folder | set by sessiond from the account | where `~/.config/gemx` (the person's `.INF` settings), `~/Atari` (GEM68's C:), `~/.local/share` and the person's folders are found |
| `PATH` | `gem/lib/aes/shel.c` (`shel_find`), `gem/desktop/deskscr.c`, EmuCon (`cli/cmdmain.c`) | `:`-separated folders | `/System/bin:/System/GEM/bin` | where programs named without a folder are looked for |
| `SHELL` | `gem/console/console.c`, `gem/desktop/deskwin.c` | a program's path | the account's shell (bash) | the shell Console.prg runs when no program is named; the Desktop treats a program with this name as a shell |
| `COMSPEC` | `gem/desktop/deskwin.c` | a program's path | not set | a program with this name is opened by the Desktop as a shell in a Console window |
| `USER` | `gem/desktop/deskadm.c` | an account name | set by sessiond | the name offered first when the Desktop asks for an admin's password |
| `HOSTNAME` | `gem/desktop/deskset.c` | the machine's name | not set until changed in Settings | the name shown in Settings; the Desktop sets it for every program when the name is changed |
| `LANG` | GEM.PRG, the Desktop, Console.prg, libaes (`rsrc.c`), libvdi (`vdiprint.c`), GTK's GemX module (`gem/gtk/gtkgemx.c`) | `LL_CC.UTF-8`, e.g. `el_GR.UTF-8` | `C.UTF-8` (sessiond), then LANG.INF's locale | the language of every program (D19); libaes's `rsrc_load` looks for a resource in a folder named for its first two letters |
| `LANGUAGE`, `LC_ALL` | libaes (`gem/lib/aes/rsrc.c`), Console.prg | a locale | removed by GEM.PRG | checked before `LANG` when a translated resource file is looked for |
| `LC_CTYPE` | Console.prg | a locale | not set | when set, Console.prg leaves the shell's character set alone |
| `LC_PAPER` | libvdi (`gem/lib/vdi/vdiprint.c`) | a locale | falls back to `LANG` | the default paper size: Letter for `_US`, `_CA`, `_MX`, `_CL`, `_PH`; else A4 |
| `CODEPAGE` | libvdi and GEM68 (`codepages.h`), Notepad (`apps/notepad/charset.c`) | a PC code page number: 437, 720, 737, 775, 850, 852, 853, 855, 857, 858, 860-866, 869, 1125, 1131 | 858 | GemX's 8-bit character set for programs that use bytes, not UTF-8 (D33); set by GEM.PRG from the language |
| `ATARICP` | GEM68 (`gem/gem68/gem68.c`), libaes (`rsrc.c`), Notepad | `ST`, `KM`, `L2`, `RU`, `GR`, `TR` (either case) | `ST` | the Atari character set of Atari programs and of resource files made for the Atari; Notepad uses it for files under `~/Atari` |
| `TZ` | GEM.PRG's menu-bar clock (`gem/server/menu.c`), libpim (`lib/pim/pim.c`) | a zone name such as `Europe/Athens`, or `UTC` | not set: `/etc/localtime` | the time zone; GEM.PRG and the Desktop set it only for a moment while they read a zone's time |
| `XDG_DATA_HOME` | libpim (`lib/pim/pim.c`) | an absolute folder | `~/.local/share` | libpim keeps its calendars, contacts and reminders in `$XDG_DATA_HOME/gemx/pim/KIND` |
| `XDG_CONFIG_HOME` | libpim (`lib/pim/sync.c`) | an absolute folder | `~/.config` | libpim keeps its sync accounts in `$XDG_CONFIG_HOME/gemx/pim` |
| `XDG_DATA_DIRS` | GLib and GTK | folders | `/System/share` (sessiond) | where GTK programs find their shared data |
| `GEMX_GLOBAL_FD` | libtos (`lib/tos/global.c`) | a file-descriptor number | `9`, set by sessiond | the session's global memory (a memfd) that libtos maps at the same address in every process; without it libtos uses `/dev/shm/.gemx-global-UID` |
| `GEM_SOCKET` | `gem/lib/sys/gemsys.c` | a socket path | `/run/gem/socket` | the GEM server's socket a program connects to |
| `GEM_DISPLAY` | GEM.PRG (`gem/server/display.c`) | a DRM device such as `/dev/dri/card1`, or `none` | the first card of `card0` to `card7` that sets a mode | the display GEM.PRG shows its screen on; `none`: the screen is drawn and not shown |
| `GEM_MODE` | GEM.PRG (`display_kms.c`, `gemvdi.c`), `gemsys.c` | `WIDTHxHEIGHT` | `~/.config/gemx/SCREEN.INF`'s `mode`, else the output's preferred mode | the screen mode GEM.PRG asks for; for a screen shown nowhere its size (1024x768 when nothing says) |
| `GEM_KMS_ATOMIC` | GEM.PRG (`display_kms.c`) | `0` | atomic modesetting when the driver has it | `0` uses the legacy mode-setting calls |
| `GEM_KMS_FLIP` | GEM.PRG (`display_kms.c`) | `0` | page flips | `0` draws into one buffer instead of flipping two |
| `GEM_KEYBOARD` | GEM.PRG (`gem/server/keyb.c`) | an evdev device such as `/dev/input/event3` | every `/dev/input/event0` to `event31` that is a keyboard | the one keyboard GEM.PRG reads |
| `GEM_MOUSE` | GEM.PRG (`gem/server/mouse.c`) | an evdev device | every event device that is a mouse | the one mouse GEM.PRG reads |
| `OT_THEME` | the theme library (`gem/lib/theme/theme.c`): GEM.PRG, libaes, AESXCL, the Desktop | a theme's name or a `.theme` file's path | not set | that theme, outright; neither `~/.config/gemx/THEME.INF` nor `/System/GEM/share/themes/current` is read |
| `OT_SCHEME` | the theme library | `light`, `dark` | the choice files' | applied over whichever theme was chosen |
| `OT_ACCENT` | the theme library | a colour's name or `#rrggbb` | the choice files' | the accent colour, applied over the chosen theme |
| `SDL_VIDEO_DRIVER` | SDL3 | `gem` | set by ATARIRUN.PRG (`gem/hatari/atarirun.c`) | Hatari draws through SDL3's GEM driver |
| `WEBKIT_SKIA_ENABLE_CPU_RENDERING` | WPE WebKit | `1` | set (not overwritten) by GemX's WPE platform module (`gem/wpe/wpe-platform-gemx.c`, `wpe-display-gtk.c`) | WebKit renders pages on the CPU |
| `GTK_THEME` | GTK; GemX's GTK module (`gem/gtk/gtkgemx.c`) | a GTK theme name | not set | when set, the module does not choose the GTK theme paired with the GEM theme (D18) |
| `GTK_GEMX_SLIDERS` | GemX's GTK module (`gem/gtk/gtkgemx-sliders.c`) | `0` | GEM's sliders | `0` keeps GTK's own scrollbars in GTK programs |
| `MOVIES_HWDEC` | Movies (`apps/movies/movies.c`) | an mpv `hwdec` value such as `no` | `vaapi-copy` | the hardware video decoding mpv uses |
| `NETSURF_LOG` | NetSurf's engine | a NetSurf log filter | set by NetSurf.prg when it is started with `-v` | NetSurf's log of its fetches on standard error |

## Run time: traces and test switches

These variables only make programs say more, usually on standard output or standard error, or let a gate
replace a part. The gates (`tests/qemu/*.py`) set them; you can set them yourself when you look for a fault.

| Variable | Read by | Values | Effect |
|---|---|---|---|
| `AXTRACE` | every application in `apps/` and AESXCL | any (set) | the application says what it did on its standard output; AESXCL prints its `AESXCL: form ...` and `AESXCL: control ...` lines |
| `AESTRACE` | libaes (`gem/lib/aes/aes.c`) | any | `evnt_multi`'s mouse rectangles, keys and clicks, a line each (`AES: evnt_multi ...`); the test programs in `tests/g5` set it themselves |
| `GEMTRACE` | libaes (`aes.c`, `form.c`), GEM.PRG (`menu.c`) | any | a line when a program opens a window, shows its menu bar or ends |
| `GEMTRACE_INPUT` | GEM.PRG (`gem/server/gem.c`, `keyb.c`) | any | each change of the mouse buttons, the clicks counted, the keys |
| `GEMTRACE_MENU` | GEM.PRG (`gem/server/menu.c`) | any | the menu bar's titles and each drop-down's items with their places on the screen |
| `GTK_GEMX_MENU_TRACE` | GemX's GTK module (`gem/gtk/gtkgemx*.c`) | any | the GTK menus and sliders GemX's module turns into GEM's |
| `GEMX_WPE_DEBUG` | the WPE platform module (`gem/wpe/wpe-platform-gemx.c`) | any | each frame WebKit hands over, on standard error |
| `GEM68TRACE` | GEM68 (`gem/gem68/*.c`) | `1` GEMDOS, BIOS and XBIOS calls, resource loading; `2` the VDI's calls too; `3` the AES's calls and messages; `4` each AES call as it begins; `5` every object a tree draws | GEM68's trace on standard error |
| `GEM68WATCH` | GEM68 (`gem/gem68/gem68.c`) | a hexadecimal address in the ST's memory | every write to that long word, with the program counter |
| `GEM68CONSOLE` | GEM68 (`gem/gem68/bios.c`) | `-`, or a program's path | `-`: a TOS program's text goes to standard output, no Console window; a path: that program instead of `Console.prg` |
| `GEM68` | GEM68 (`gem/gem68/gem68.c`) | `plain` | a TOS program's console bytes are written as they are, without reading its VT52 escapes |
| `CHILD` | `tests/tos/child.c` | `1` | the test program checks that its parent passed the environment through Pexec |

## Build time: the host tools

These are read by the Python tools on the Windows build host. Set them in the shell before you run the tool
(`set GEMX_ARCH=aarch64` in cmd, `$env:GEMX_ARCH = 'aarch64'` in PowerShell).

| Variable | Read by | Values | Default | Effect |
|---|---|---|---|---|
| `GEMX_ARCH` | `tools/arch.py` (so every tool that imports it: `pkg.py`, `sysroot.py`, `kernel.py`, `gemx.py`, `userland.py`, `mkdisk.py`, `devkit.py`, `efiboot.py` ...), `tools/gxrun.py`, `tests/qemu/boot0.py`, `base0.py` | `x86_64`, `aarch64`, `arm` | `x86_64` | the target architecture; any other value stops the tool. The PC builds into `D:\claudelocal\gemx\obj` and `out`, another architecture into `obj-ARCH` and `out-ARCH`. `tools/rpivc04.py` sets it to `arm` itself |
| `GEMX_PHASES` | `tools/userland.py` | comma list of phases, e.g. `X3,X8` | all phases | which phases of `tools/userland.list` a slot takes (a new architecture grows phase by phase) |
| `GEMX_SKIP` | `tools/userland.py` | comma list of packages, e.g. `wpe,gemx-wpe` | none | packages left out of a slot within its phases; for gates only |
| `AESXCL_REPO` | `tools/aesxcl.py` | a folder | `%USERPROFILE%\ClaudeSpace\AES-X` | the clone of AES-X that the pinned commit is taken from (by `git archive`) |
| `AESXCL_TREE` | `tools/aesxcl.py` | a folder | not set | builds this AES-X working folder as it is, instead of the pinned commit |
| `AESXCL_BUILD` | `tools/aesxcl.py` | a folder | not set | a build apart (AES-X's own): outputs go to that folder's `out` and `obj`, nothing of GemX's is written; `tools\aesxcl.py aes` needs it |
| `GXRUN_PORT` | `tools/gxrun.py`, `tests/qemu/objtool0.py` | a TCP port | `2232` | the host port of the test machine's SSH; `tests/qemu/base0.py` passes `2231` to what it runs |
| `PKG_CONFIG_LIBDIR` | `tools/pkgconf.py` (the host's `pkg-config.exe`) | `;`-separated folders | set by `tools/pkg.py` | where `.pc` files are looked for |
| `PKG_CONFIG_SYSROOT_DIR` | `tools/pkgconf.py` | a folder | set by `tools/pkg.py` | put in front of `-I` and `-L` paths |
| `ProgramFiles` | `tools/hostw.py`, `tools/pkg.py` | Windows' folder | `C:\Program Files` | where Git for Windows' Perl and tools are found |
| `SystemRoot` | `tools/hostw.py` | Windows' folder | Windows' own | `System32` is put on the kernel build's `PATH` |
| `TEMP` | `tools/l10nfill.py` | a folder | `/tmp` | where its temporary `.po` files go |

The tools also make an environment of their own for the compilers they run, and they do not take these from
yours. `tools/hostw.py`'s `env()` (the kernel's make) puts its own `PATH`, `HOSTLDLIBS`, `BB_OVERRIDE_APPLETS=make`
and `BB_GLOBBING=0`, and removes `MAKEFLAGS`, `MFLAGS`, `MAKELEVEL`, `SHELL`, `CC`, `CFLAGS` and `LDFLAGS`.
`tools/pkg.py`'s `tool_env()` (every cross build) adds `CC`, `CXX`, `CFLAGS`, `CXXFLAGS` (the hardening flags),
`LDFLAGS`, `LD`, `AR`, `RANLIB`, `NM`, `STRIP`, `OBJCOPY`, `OBJDUMP`, `READELF`, `TMPDIR`, the `*_FOR_BUILD` and
`BUILD_*` compilers, `SH`, `NINJA`, `PKG_CONFIG`, `PKG_CONFIG_LIBDIR`, `PKG_CONFIG_SYSROOT_DIR` and autoconf's
answers for a cross build.

## Build time: the gates

Read by the QEMU gates in `tests/` (see the Reference, *Gates*).

| Variable | Read by | Values | Default | Effect |
|---|---|---|---|---|
| `GEMX_CPU` | `tests/qemu/base0.py` (x86-64 only) | a QEMU CPU model, e.g. `Penryn` | not set (WHPX, the host's CPU) | the gates run under QEMU's TCG with that CPU, so an instruction the model lacks faults; own output folder (`out-cpu`) and port |
| `GEMX_MEM` | `tests/qemu/base0.py` (x86-64 only, not with `GEMX_CPU`) | a QEMU memory size, e.g. `512M` | the gate's own | every gate machine gets that much memory; own output folder (`out-mem`) and port |
| `BASE0_BOARD` | `tests/qemu/base0.py` (`arm` only) | `virt`, `raspi1ap`, `raspi2b` | `virt` | the QEMU machine the 32-bit ARM gates boot |
| `BOOT0_BOARD` | `tests/qemu/boot0.py` (`arm` only) | `raspi1ap`, `raspi2b`, `virt` | `raspi2b` | the machine boot0 boots |
| `AXAPPS` | `tests/qemu/base0.py` (`app_prg`) | `tools/axapps.py`'s output folder | not set | a gate copies that build of an application's bundle to `/tmp/axapps` and runs it, instead of the one on the disk |
| `APP5_PRG`, `APP6_PRG`, `APP10_PRG`, `APP11_PRG`, `APP12_PRG` | `tests/qemu/app5.py`, `app6.py`, `app10.py`, `app11.py`, `app12.py` | a program file on the host | not set | that build of Calendar, Contacts, Archives, Movies or Music is put in `/tmp` and tried without a new disk |
| `APP5_LIB`, `APP6_LIB` | `tests/qemu/app5.py`, `app6.py` | a `libaesxcl.so.0` on the host | not set | that build of AESXCL is used by the gate's program |
| `APP4_INBOX` | `tests/qemu/app4.py` | `X,Y` | `120,273` | where the gate clicks for the mail inbox |
| `APP4_ROWS` | `tests/qemu/app4.py` | `X,Y1,Y2` | `480,141,160` | the message list's first two rows |
| `APP6_TITLE` | `tests/qemu/app6.py` | `X,Y` | `550,182` | the place of the window title the gate looks at |
| `PIM1_LOCAL` | `tests/qemu/pim1.py` | any | not set | this build's libpim and pimsync are copied to `/tmp` and used |
| `GEM68TRACE` | `tests/qemu/atarirun.py` | any | not set | the program is run with `GEM68TRACE=1` on the machine |
| `QMP_STEP` | `tests/qemu/qmpdrive.py` | seconds | `120` | each wait's limit in a QMP script |
| `MAC` | `tests/mac/mac0.py`, `mac1.py` | the Mac's address on the LAN | the script's own | the machine the Mac gates reach over SSH when none is given on the command line |
