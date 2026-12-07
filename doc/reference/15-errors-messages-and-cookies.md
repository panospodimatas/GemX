# Errors, messages and cookies

This chapter lists the numbers a GemX program meets at run time: the error codes the TOS layer returns, how
Linux's errors become them, the AES messages and their numbers, the cookie jar that libtos and GEM68 provide,
and the exit codes GemX's own programs document. The calls themselves are in the chapters on GEMDOS, BIOS and
XBIOS, MiNT, the AES and the VDI.

## GEMDOS and BIOS error codes

A GEMDOS, BIOS or XBIOS call returns a negative number on failure. The names come from
`lib/tos/include/gemerror.h` (EmuTOS's names), which a program includes; libtos's own copy is in
`lib/tos/tos.h`. Codes from -1 to -31 are BIOS-level errors (`IS_BIOS_ERROR(n)` is true for them); from -32 on
they are GEMDOS-level.

| Code | Name | Meaning | Notes for GemX |
|---|---|---|---|
| 0 | `E_OK` | no error | |
| -1 | `ERR` | general error | `EERROR` in `lib/tos/tos.h`; also the answer for a Linux error with no mapping |
| -2 | `EDRVNR` | drive not ready | Linux `EBUSY` |
| -3 | `EUNCMD` | unknown command | |
| -4 | `E_CRC` | CRC error | |
| -5 | `EBADRQ` | bad request | returned by some XBIOS extensions (`lib/tos/xbiosx.c`) |
| -6 | `E_SEEK` | seek error | Linux `ESPIPE` |
| -7 | `EMEDIA` | unknown media | |
| -8 | `ESECNF` | sector not found | |
| -9 | `EPAPER` | no paper | |
| -10 | `EWRITF` | write fault | |
| -11 | `EREADF` | read fault | |
| -12 | `EGENRL` | general error | |
| -13 | `EWRPRO` | write protected | Linux `EROFS`: a read-only volume |
| -14 | `E_CHNG` | media changed | |
| -15 | `EUNDEV` | unknown device | Linux `ENODEV` |
| -16 | `EBADSF` | bad sectors on format | |
| -17 | `EOTHER` | insert other disk | |
| -32 | `EINVFN` | invalid function number | also a call GemX refuses; Linux `ENOSYS` |
| -33 | `EFILNF` | file not found | Linux `ENOENT` |
| -34 | `EPTHNF` | path not found | Linux `ENOTDIR` |
| -35 | `ENHNDL` | no handles left | Linux `EMFILE` |
| -36 | `EACCDN` | access denied | Linux `EACCES`, `EEXIST`, `ENOTEMPTY`, `EISDIR`; also admind's "refused" |
| -37 | `EIHNDL` | invalid handle | Linux `EBADF` |
| -39 | `ENSMEM` | not enough memory | Linux `ENOMEM` |
| -40 | `EIMBA` | invalid memory block address | Linux `EFAULT`: a bad pointer passed to a call |
| -46 | `EDRIVE` | invalid drive | Linux `ENXIO` |
| -48 | `ENSAME` | not the same drive (rename) | Linux `EXDEV` |
| -49 | `ENMFIL` | no more files | `Fsnext` at the end of a search |
| -58 | `ELOCKED` | a record is locked | FreeMiNT's number (`Flock`) |
| -64 | `ERANGE_TOS` | range error | FreeMiNT's `EBADARG`; not `ERANGE`, which is C's (`<errno.h>`) |
| -65 | `EINTRN` | internal error | also: no answer from a system service |
| -66 | `EPLFMT` | invalid program format | Linux `ENOEXEC` |
| -67 | `EGSBF` | memory block cannot grow | `Mshrink`/`Setblock` |

## Linux errors as TOS codes

libtos makes every call on Linux and turns `errno` into a TOS code with `tos_err()` (`lib/tos/main.c`). Where
TOS has a meaning it is used (the table above); for the rest GemX uses FreeMiNT's numbers. An error not in the
list becomes -1. A TOS call leaves the program's own `errno` as it found it.

| Linux `errno` | TOS code | Linux `errno` | TOS code |
|---|---|---|---|
| `ENOENT` | -33 | `EPERM` | -38 |
| `ENOTDIR` | -34 | `ESRCH` | -20 |
| `EMFILE` | -35 | `EINTR` | -128 |
| `EACCES` | -36 | `EIO` | -90 |
| `EEXIST` | -36 | `E2BIG` | -125 |
| `ENOTEMPTY` | -36 | `ECHILD` | -21 |
| `EISDIR` | -36 | `EDEADLK` | -22 |
| `EBADF` | -37 | `ENOTBLK` | -23 |
| `ENOMEM` | -39 | `EBUSY` | -2 |
| `EFAULT` | -40 | `EINVAL` | -25 |
| `ENXIO` | -46 | `ENFILE` | -50 |
| `EXDEV` | -48 | `ENOTTY` | -87 |
| `ENOEXEC` | -66 | `ETXTBSY` | -70 |
| `ENOSYS` | -32 | `EFBIG` | -71 |
| `EROFS` | -13 | `ENOSPC` | -91 |
| `ENODEV` | -15 | `ESPIPE` | -6 |
| `EMLINK` | -82 | `EPIPE` | -81 |
| `EDOM` | -89 | `ERANGE` | -88 |
| `ELOOP` | -80 | `ENAMETOOLONG` | -86 |
| `EILSEQ` | -27 | `EUSERS` | -101 |
| `EDQUOT` | -102 | `ESTALE` | -103 |
| `EREMOTE` | -104 | `ENOLCK` | -110 |
| `EBADMSG` | -114 | `EIDRM` | -115 |
| `EMULTIHOP` | -116 | `ENODATA` | -117 |
| `ENOLINK` | -118 | `ENOMSG` | -119 |
| `ENOSR` | -120 | `ENOSTR` | -121 |
| `EOVERFLOW` | -122 | `EPROTO` | -123 |
| `ETIME` | -124 | | |

Sockets (FreeMiNT's numbers):

| Linux `errno` | TOS code | Linux `errno` | TOS code |
|---|---|---|---|
| `ENOTSOCK` | -300 | `EDESTADDRREQ` | -301 |
| `EMSGSIZE` | -302 | `EPROTOTYPE` | -303 |
| `ENOPROTOOPT` | -304 | `EPROTONOSUPPORT` | -305 |
| `ESOCKTNOSUPPORT` | -306 | `EOPNOTSUPP` | -307 |
| `EPFNOSUPPORT` | -308 | `EAFNOSUPPORT` | -309 |
| `EADDRINUSE` | -310 | `EADDRNOTAVAIL` | -311 |
| `ENETDOWN` | -312 | `ENETUNREACH` | -313 |
| `ENETRESET` | -314 | `ECONNABORTED` | -315 |
| `ECONNRESET` | -316 | `EISCONN` | -317 |
| `ENOTCONN` | -318 | `ESHUTDOWN` | -319 |
| `ETIMEDOUT` | -320 | `ECONNREFUSED` | -321 |
| `EHOSTDOWN` | -322 | `EHOSTUNREACH` | -323 |
| `EALREADY` | -324 | `EINPROGRESS` | -325 |
| `EAGAIN` | -326 | `ENOBUFS` | -327 |
| `ETOOMANYREFS` | -328 | | |

## EmuCon's error messages

EmuCon (`cli/`) prints a message for a TOS code and for a few codes of its own (`cli/cmd.h`, `errmsg()` in
`cli/cmdutil.c`). Its own codes are internal to EmuCon; any other code is printed as "error code N".

| Code | Name | Message |
|---|---|---|
| -33 | `EFILNF` | file not found |
| -34 | `EPTHNF` | path not found |
| -35 | `ENHNDL` | no more file handles |
| -36 | `EACCDN` | can't create file |
| -39 | `ENSMEM` | not enough memory |
| -46 | `EDRIVE` | invalid drive |
| -100 | `USER_BREAK` | interrupted |
| -101 | `NOT_DIRECTORY` | invalid path |
| -102 | `DISK_FULL` | can't write to disk (full?) |
| -103 | `CMDLINE_LENGTH` | cmdline too long |
| -104 | `DIR_NOT_EMPTY` | directory not empty (`EACCDN` for a folder) |
| -105 | `CANT_DELETE` | can't delete file (read-only?) (`EACCDN` for a file) |
| -125 | `CHANGE_RES` | (none; returned by the `mode` command) |
| -126 | `INVALID_PARAM` | invalid parameter |
| -127 | `WRONG_NUM_ARGS` | wrong number of arguments |

A program's own exit code is not reported as an error (`cli/cmdmain.c`).

## AES messages

A message is eight 16-bit words: word 0 the kind, word 1 the sender's application id, word 2 the length of any
extra data, words 3 to 7 the kind's own values. The numbers are in `gem/lib/aes/aes.h`; `<gem.h>`
(`gem/lib/gemlib/gem.h`, gemlib's names for source compatibility) adds the rest. The column *Sent by* names the
GemX part that sends the message at this commit; a dash means the number is defined for programs to use, but no
GemX component sends it.

| Number | Name | Header | Sent by | Words 3-7 |
|---|---|---|---|---|
| 10 | `MN_SELECTED` | `aes.h` | GEM.PRG (`gem/server/menu.c`) | word 3 the title, word 4 the item, word 7 the item's box |
| 20 | `WM_REDRAW` | `aes.h` | GEM.PRG (`gem/server/wind.c`) | window handle, rectangle x, y, w, h |
| 21 | `WM_TOPPED` | `aes.h` | GEM.PRG | window handle, its rectangle |
| 22 | `WM_CLOSED` | `aes.h` | GEM.PRG | window handle |
| 23 | `WM_FULLED` | `aes.h` | GEM.PRG | window handle |
| 24 | `WM_ARROWED` | `aes.h` | GEM.PRG | window handle, what (a line or a page) |
| 25 | `WM_HSLID` | `aes.h` | GEM.PRG | window handle, slider position |
| 26 | `WM_VSLID` | `aes.h` | GEM.PRG | window handle, slider position |
| 27 | `WM_SIZED` | `aes.h` | GEM.PRG | window handle, new rectangle |
| 28 | `WM_MOVED` | `aes.h` | GEM.PRG | window handle, new rectangle |
| 29 | `WM_NEWTOP` | `aes.h` | - | |
| 30 | `WM_UNTOPPED` | `aes.h` | GEM.PRG | window handle |
| 31 | `WM_ONTOP` | `aes.h` | GEM.PRG | window handle |
| 33 | `WM_BOTTOMED` (`WM_BOTTOM` in `gem.h`) | `aes.h` | - | |
| 34 | `WM_ICONIFY` | `aes.h` | - | |
| 35 | `WM_UNICONIFY` | `aes.h` | - | |
| 36 | `WM_ALLICONIFY` | `aes.h` | - | |
| 37 | `WM_TOOLBAR` | `gem.h` | - | |
| 38 | `WM_REPOSED` | `gem.h` | - | |
| 40 | `AC_OPEN` | `aes.h` | GEM.PRG (an accessory's menu entry) | words 3 and 4 the accessory's menu id |
| 41 | `AC_CLOSE` | `aes.h` | - | |
| 50 | `AP_TERM` | `aes.h` | - | |
| 50 | `CT_UPDATE` | `gem.h` | - | |
| 51 | `AP_TFAIL` | `aes.h` | - | |
| 51 | `CT_MOVE` | `gem.h` | - | |
| 52 | `AP_AESTERM` | `gem.h` | - | |
| 52 | `CT_NEWTOP` | `gem.h` | - | |
| 53 | `CT_SWITCH`, `CT_KEY` | `gem.h` | - | |
| 57 | `AP_RESCHG` | `aes.h` | - | |
| 60 | `SHUT_COMPLETED` | `aes.h` | - | |
| 61 | `RESCH_COMPLETED` (`RESCHG_COMPLETED` in `gem.h`) | `aes.h` | - | |
| 63 | `AP_DRAGDROP` | `aes.h` | - | |
| 72 | `SH_WDRAW` | `aes.h` | - | |
| 80 | `SC_CHANGED` | `gem.h` | - | |
| 82 | `PRN_CHANGED` | `gem.h` | - | |
| 83 | `FNT_CHANGED` | `gem.h` | - | |
| 88 | `THR_EXIT` | `gem.h` | - | |
| 89 | `PA_EXIT` | `gem.h` | - | |
| 90 | `CH_EXIT` | `aes.h` | GEM.PRG (`gem/server/gem.c`) | the ended program's application id, its exit code |
| 100 | `WM_M_BDROPPED` | `gem.h` | - | |
| 101 | `SM_M_SPECIAL` | `gem.h` | - | |
| 345 | `WM_WHEEL` | `gem.h` | - | |
| 22360 | `WM_SHADED` | `gem.h` | - | |
| 22361 | `WM_UNSHADED` | `gem.h` | - | |

`CH_EXIT` goes to the program that started another with `shel_write`; GEM.PRG's own children are not reported.

### GemX's own messages

GemX adds four message numbers, all in `gem/lib/aes/aes.h`. Each number is two ASCII letters.

| Number | Name | Sent by | Words | What the receiver does |
|---|---|---|---|---|
| `0x4154` ("AT") | `AP_THEME` | GEM.PRG, to every program, when the Desktop asks it to read the theme again | none | libaes reloads the theme's colours and pens itself before the redraws that follow; a program only redraws |
| `0x414C` ("AL") | `AP_LANG` | GEM.PRG, to every program, when the language is chosen again | words 4-7: the locale as eight bytes, for example `el_GR` | libaes sets `LANG` to `LOCALE.UTF-8` and the message locale; the program relabels its menus and windows |
| `0x4149` ("AI") | `AP_INPUT` | the Desktop (`gem/desktop/deskset.c`), broadcast with `shel_write(SHW_BROADCAST)` | word 1 the sender | the double-click speed or the cursor's blink was changed |
| `0x4144` ("AD") | `OT_SYSMENU` | nothing: no longer sent | word 3 the item | (kept as a defined number only) |

`MENU_CHANGED` (2) is not a message: it is a `menu_bar` mode (with `MENU_INQUIRE` -1, `MENU_HIDE` 0,
`MENU_SHOW` 1). `menu_bar(tree, MENU_CHANGED)` tells GEM.PRG that the program built its menu bar again; GEM.PRG
takes a copy and draws it if it is the bar shown.

### Event masks

The `evnt_multi` flags, from `gem/lib/aes/aes.h`:

| Value | Name | Event |
|---|---|---|
| `0x01` | `MU_KEYBD` | a key |
| `0x02` | `MU_BUTTON` | a mouse button |
| `0x04` | `MU_M1` | the mouse enters or leaves rectangle 1 |
| `0x08` | `MU_M2` | the mouse enters or leaves rectangle 2 |
| `0x10` | `MU_MESAG` | a message |
| `0x20` | `MU_TIMER` | a timer |

### Protocol messages with pointers

Some messages between programs carry pointers: the AV protocol, BubbleGEM and OLGA. libaes looks at each such
message in `appl_write` (`gem/lib/aes/xlate.c`) and copies the data the pointer refers to into global memory
both programs can read, so a 64-bit program and an ST-mode one can talk to each other. The copy lives in a
block that is kept for 30 seconds after the sender ends. The pointer's position is the word where it starts.

| Number | Name | Pointer at word(s) | What it points to |
|---|---|---|---|
| `0x4700` | `AV_PROTOKOLL` | 6 | the program's name |
| `0x4701` | `VA_PROTOSTATUS` | 6 | the server's name |
| `0x4704` | `AV_STATUS` | 3 | status text (256 bytes at most) |
| `0x4705` | `VA_SETSTATUS` | 3 | status text (256 bytes at most) |
| `0x4711` | `VA_START` | 3 | the command line |
| `0x4717` | `VA_OBJECT` | 3 | object names |
| `0x4720` | `AV_OPENWIND` | 3, 5 | the path, the wildcards |
| `0x4722` | `AV_STARTPROG` | 3, 5 | the program, its command line |
| `0x4725` | `VA_DRAGACCWIND` | 6 | the objects' names |
| `0x4728` | `AV_COPY_DRAGGED` | 4 | the destination |
| `0x4730` | `AV_PATH_UPDATE` | 3 | the path |
| `0x4733` | `VA_THAT_IZIT` | 5 | the object's name |
| `0x4734` | `AV_DRAG_ON_WINDOW` | 6 | the objects' names |
| `0x4738` | `AV_STARTED` | 3 | the command line given back |
| `0x4740` | `AV_XWIND` | 3, 5 | the folder, the mask |
| `0x4751` | `AV_VIEW` | 3 | the file |
| `0x4753` | `AV_FILEINFO` | 3 | the file |
| `0x4754` | `VA_FILECHANGED` | 3 | the file |
| `0x4755` | `AV_COPYFILE` | 3, 5 | the sources, the destination |
| `0x4757` | `AV_DELFILE` | 3 | the files |
| `0x4760` | `VA_PATH_UPDATE` | 3 | the path |
| `0xBABB` | `BUBBLEGEM_SHOW` | 5 | the help text (255 characters at most) |
| `0x1238` | `OLGA_UPDATE` | 3 | the file name |
| `0x123a` | `OLGA_RENAME` | 3, 5 | the old and new names |
| `0x123d` | `OLGA_LINK` | 3 | the file name |
| `0x123e` | `OLGA_UNLINK` | 3 | the file name |
| `0x123f` | `OLGA_UPDATED` | 3 | the file name |
| `0x1240` | `OLGA_RENAMELINK` | 3, 5 | the old and new names |
| `0x1241` | `OLGA_LINKRENAMED` | 3, 5 | the old and new names |
| `0x1243` | `OLGA_OBJECTS` | 6 | the objects' text |
| `0x1244` | `OLGA_BREAKLINK` | 3 | the file name |
| `0x1245` | `OLGA_LINKBROKEN` | 3 | the file name |
| `0x1246` | `OLGA_START` | 6 | the command line |
| `0x1248` | `OLGA_INFO` | 3 | the file name |
| `0x124a` | `OLGA_ACTIVATE` | 3 | extensions of four bytes each (word 5 their count) |
| `0x1252` | `OLGA_NOTIFY` | 3 | the file name |

Replies that hand a pointer back to its sender (`BUBBLEGEM_ACK`, `OLGA_NOTIFIED`) get the sender's original
pointer again. OLGA's embedding messages are passed unchanged.

## The cookie jar

### Native programs (libtos)

A native GemX program reads cookies with `Getcookie` (`<mint/cookie.h>`) or `Ssystem(S_GETCOOKIE, ...)`. The
jar is fixed, except for `_AKP` and `_IDT`, which belong to the session: `Ssystem(S_SETCOOKIE, ...)` in one
program changes them for GEM.PRG and every other program (they live in the session's global memory). Any other
cookie cannot be set (`EACCDN`). A cookie not in the jar answers `C_NOTFOUND` (-1), or -1 from `Ssystem`.
Source: `lib/tos/bios.c`, `lib/tos/global.c`.

| Cookie | Hex name | Value | Meaning |
|---|---|---|---|
| `_CPU` | `0x5F435055` | 0 | no 680x0 processor |
| `_FPU` | `0x5F465055` | 0 | no 680x0 floating-point unit |
| `_MCH` | `0x5F4D4348` | `0xFFFFFFFF` | no ST-compatible hardware |
| `_VDO` | `0x5F56444F` | `0xFFFFFFFF` | no ST-compatible video hardware |
| `_SND` | `0x5F534E44` | 0 | no Atari sound hardware (sound goes through `<sound.h>` and ALSA) |
| `_AKP` | `0x5F414B50` | 0 by default (US) | the keyboard layout (low byte); settable |
| `_IDT` | `0x5F494454` | `0x122d` by default | 24-hour clock, year-month-day, `-` as separator; settable |

`<mint/cookie.h>` also defines `C__FLK` (`_FLK`); it is not in GemX's jar, so `Getcookie` answers
`C_NOTFOUND`.

`Ssystem` modes that libtos answers:

| Mode | Name | Answer |
|---|---|---|
| -1 | `S_INQUIRE` | 0: `Ssystem` is there |
| 0 | `S_OSNAME` | `0x47454D58` ("GEMX") |
| 8 | `S_GETCOOKIE` | the value into the given address, or as the answer when the address is 0; -1 if there is no such cookie |
| 9 | `S_SETCOOKIE` | 0 for `_AKP` and `_IDT`; `EACCDN` for any other cookie |
| 100 | `S_CLOCKUTC` | 0: TOS's clock is local time |
| other | | `EINVFN` |

### `_AKP` keyboard codes

The low byte of `_AKP` names the keyboard layout. `gem/lib/sys/gemsys.c` maps GemX's layout names to these
codes; 64 and up are GemX's own, for layouts TOS has no number for.

| Code | Layout | Code | Layout | Code | Layout |
|---|---|---|---|---|---|
| 0 | `US` | 14 | `NL` | 28 | `RS` |
| 1 | `DE` | 15 | `CZ` | 30 | `MK` |
| 2 | `FR` | 16 | `HU` | 31 | `GR` |
| 3 | `UK` | 17 | `PL` | 32 | `LV` |
| 4 | `ES` | 18 | `LT` | 33 | `IL` |
| 5 | `IT` | 19 | `RU` | 35 | `PT` |
| 6 | `SE` | 20 | `EE` | 36 | `BE` |
| 7 | `SF` (Swiss French) | 21 | `BY` | 54 | `CA` |
| 8 | `SG` (Swiss German) | 22 | `UA` | 64 | `AL` |
| 9 | `TR` | 23 | `SK` | 65 | `IS` |
| 10 | `FI` | 24 | `RO` | 66 | `CF` (Canadian French) |
| 11 | `NO` | 25 | `BG` | 67 | `LA` (Latin American) |
| 12 | `DK` | 27 | `HR` | | |
| 13 | `SA` (Arabic) | | | | |

An unknown layout name is refused with -64 (`ERANGE_TOS`).

### Atari programs (GEM68)

GEM68 runs a 68000 program in a machine that looks like a Falcon030 with TOS 4.04, and builds its own cookie
jar in the emulated memory (`setup_os()` in `gem/gem68/gem68.c`). The jar has room for 16 entries. `Ssystem`
from an Atari program goes to libtos, so `_AKP` and `_IDT` read through `Ssystem` are the session's.

| Cookie | Value | Meaning |
|---|---|---|
| `_CPU` | 30 | a 68030 |
| `_MCH` | `0x00030000` | a Falcon030 |
| `_VDO` | `0x00030000` | Falcon video |
| `_SND` | `0x17` | the YM2149, DMA sound both ways and the matrix (no DSP) |
| `_AKP` | 0 | US |
| `_FDC` | `0x01415443` | a floppy controller entry ("ATC") |
| `_FPU` | `0x00040000` | a 68881 |
| `NVDI` | address of a small structure | NVDI 5 (version `0x0500`, date 01.01.2026, GDOS on): the VDI's fonts are vector fonts, so programs that look for NVDI ask for them |

GEM68's other fixed values: `os_version` 4.04, `phystop` 14 MB of ST-RAM, `_bootdev` C:, `_drvbits` C: and A:
while a disk image is inserted, `sshiftmd` high resolution.

Atari programs run under Hatari through `ATARIRUN.PRG` see the cookie jar of the TOS image Hatari starts, not
GemX's.

## Exit codes

GemX's own programs document these exit codes. Commands of the listed userland (bash, chimerautils, OpenSSH)
keep their usual codes.

### Common conventions

| Code | Meaning | Used by |
|---|---|---|
| 0 | done | every program |
| 126 | could not drop to the user's identity, could not set up the sandbox, or refused to run | `/System/libexec/sandbox` (`init/sandbox.c`), sessiond, admind; GEM68 for an Atari program outside C: (`~/Atari`) or when C: cannot be confined |
| 127 | the program could not be started (`execv` failed) | sessiond, admind, update's helper |

### update (`/System/libexec/update`)

| Code | Name | Meaning |
|---|---|---|
| 0 | `E_OK` | done |
| 2 | `E_USAGE` | wrong command line |
| 10 | `E_NOFILE` | not there, or not an update file |
| 13 | `E_UNTRUSTED` | signed by a key that is not trusted |
| 14 | `E_SIGNATURE` | the signature does not match |
| 15 | `E_CHECKSUM` | the system does not match its signed checksum |
| 16 | `E_SLOT` | the slots: not found, too small, or a write failed (also: the update is larger than the slot, before anything is written) |
| 17 | `E_BOOT` | the firmware's boot entries could not be changed |
| 18 | `E_REFUSED` | a rollback to a slot that failed, or nothing to roll back to |
| 19 | `E_OLDER` | the update is not newer than the running system (no downgrades) |

### account (`/System/libexec/account`)

| Code | Meaning |
|---|---|
| 0 | done |
| 1 | refused (`account check`: the password is wrong) |
| 2 | wrong command line |
| 3 | no such person |
| 4 | the person already exists |
| 5 | the account files could not be written |

### Other programs

| Program | Code | Meaning |
|---|---|---|
| `pimsync` (`lib/pim/pimsync.c`) | 1 | a sync could not be done (the reason is printed) |
| `pimsync` | 2 | wrong command line |
| `openurl` (`gem/openurl/openurl.c`) | 2 | no browser is installed |

A GEM program that another started with `shel_write` reports its exit code to its parent in `CH_EXIT`'s word
4.
