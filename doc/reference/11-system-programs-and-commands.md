# System programs and commands

This chapter lists the programs of GemX's own on the system slot: where each is, what it does, who starts it
and its options. It then lists the commands built into EmuCon and the requests each of GemX's servers answers on
its socket. Programs that come from upstream packages (bash, Chimera's core tools, OpenSSH, dhcpcd, nftables
...) are not listed; `tools/userland.list` names them.

Names are case-insensitive on GemX (D27), so `/System/GEM/bin/EmuCon` and `/System/GEM/bin/emucon` are the same
file. The tables give each name as `tools/userland.py` installs it.

## The programs by folder

| Path | Package | Built by | What it is |
|---|---|---|---|
| `/System/libexec/init` | gemx-init | `tools/userland.py` (`init/init.c`) | INIT, process 1 |
| `/System/libexec/bootscreen` | gemx-init | `tools/userland.py` (`init/bootscreen.c`) | the boot screen while the machine starts |
| `/System/libexec/sessiond` | gemx-init | `tools/userland.py` (`init/sessiond.c`) | the login form and each person's session |
| `/System/libexec/admind` | gemx-init | `tools/userland.py` (`init/admind.c`) | the admin helper: settings, installs, accounts, updates |
| `/System/libexec/mediad` | gemx-init | `tools/userland.py` (`init/mediad.c`) | mounts removable volumes in `/Media` |
| `/System/libexec/account` | gemx-init | `tools/userland.py` (`init/account.c`) | the accounts tool |
| `/System/libexec/update` | gemx-init | `tools/userland.py` (`init/update.c`, `init/sysseal.c`) | the updater of the A/B slots |
| `/System/libexec/sandbox` | gemx-init | `tools/userland.py` (`init/sandbox.c`) | runs a bundle under Landlock and seccomp |
| `/System/bin/poweroff`, `/System/bin/reboot` | gemx-init | links to `../libexec/init` | INIT's client: power off, restart |
| `/System/bin/appinst` | gemx-gem | `tools/gemx.py desktop` (`gem/desktop/appinst/`) | installs and removes applications |
| `/System/bin/pimsync` | gemx-aesxcl | `tools/pim.py` (`lib/pim/pimsync.c`) | syncs calendars, contacts and reminders with CalDAV/CardDAV |
| `/System/bin/netsurf-wpe` | gemx-wpe | `tools/wpegem.py` | NetsurfWPE: NetSurf's GTK 3 front end with WPE WebKit as its engine |
| `/System/bin/tvdemo`, `tvedit`, `tvhello` | gemx-tvision | `tools/tvision.py` | Turbo Vision's demo, editor and hello programs, for a terminal |
| `/System/bin/aesxcl-cc`, `aesxcl-c++` | the Developer component | `tools/aesxcl.py sdk`, put in by `tools/devkit.py` | `cc` and `c++` with AESXCL's headers and `-laesxcl` |
| `/System/GEM/bin/EmuCon` | gemx-tos | `tools/gemx.py emucon` (`cli/`) | EmuCon, the TOS command line |
| `/System/GEM/libexec/GEM.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/server/`) | the GEM server: the AES's server, the display, input |
| `/System/GEM/libexec/GEMVDI.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/server/gemvdi.c`) | the VDI's drivers from ASSIGN.SYS, then GEM.PRG |
| `/System/GEM/libexec/LOGIN.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/login/login.c`) | the login form |
| `/System/GEM/libexec/Desktop.axf/Desktop.prg` | gemx-gem | `tools/gemx.py desktop` (`gem/desktop/`) | the GEM Desktop |
| `/System/GEM/libexec/PRINTD.PRG` | gemx-gem | `tools/gemx.py desktop` (`gem/desktop/print/`) | the print queue's server |
| `/System/GEM/libexec/VNCSRV.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/server/vncsrv.c`) | GEM's screen over VNC, on the loopback |
| `/System/GEM/libexec/GEM68.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/gem68/`, `third_party/musashi`) | runs an Atari program in an emulated 68000 |
| `/System/GEM/libexec/ATARIRUN.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/hatari/atarirun.c`) | runs an Atari disk or program in Hatari, full screen |
| `/System/GEM/libexec/openurl` | gemx-gem | `tools/gemx.py gem` (`gem/openurl/openurl.c`) | opens links in the person's web browser |
| `/System/GEM/share/accessories/CALC.PRG` | gemx-gem | `tools/gemx.py gem` (`gem/acc/calc.c`) | the Calculator, a desk accessory |
| `/System/share/boot/GEMXBOOT.EFI` | gemx-init | `tools/efiboot.py` (`boot/gemxboot.c`) | the UEFI boot program; the updater copies it to the ESP |

The system's applications are bundles in `/System/GEM/Applications`, the sealed half of `/Applications`:

| Bundle | Program | Built by | What it is | Arguments |
|---|---|---|---|---|
| `Console.axf` | `Console.prg` | `tools/gemx.py apps` (`gem/console/console.c`) | a terminal window running the person's shell | see [Console.prg](#console-prg) |
| `Activity.axf` | `Activity.prg` | `tools/axapps.py` (`apps/activity`) | the person's processes, what they take | none |
| `Archives.axf` | `Archives.prg` | `tools/axapps.py` (`apps/archives`) | archives expanded and made (libarchive) | files to open; `-z FILE ...` makes a zip of them |
| `Calendar.axf` | `Calendar.prg` | `tools/axapps.py` (`apps/calendar`) | the calendar (libpim) | `.ics` files to import |
| `Contacts.axf` | `Contacts.prg` | `tools/axapps.py` (`apps/contacts`) | the address book (libpim) | `.vcf` files to import |
| `Movies.axf` | `Movies.prg` | `tools/axapps.py` (`apps/movies`) | films and sound (libmpv) | a file to play |
| `Music.axf` | `Music.prg` | `tools/axapps.py` (`apps/music`) | the music player (libmpv) | a file to play |
| `NetSurf.axf` | `NetSurf.prg` | `tools/axapps.py` (`apps/netsurf`) | the web browser on NetSurf's engine | `[-v] [URL]`; `-v` logs its fetches on standard error |
| `Notepad.axf` | `Notepad.prg` | `tools/axapps.py` (`apps/notepad`) | the text editor (Scintilla) | files to open |
| `Notes.axf` | `Notes.prg` | `tools/axapps.py` (`apps/notes`) | Markdown notes in `~/Documents/Notes` | files to open |
| `Preview.axf` | `Preview.prg` | `tools/axapps.py` (`apps/preview`) | PDF documents and pictures | a file to open |
| `Reminders.axf` | `Reminders.prg` | `tools/axapps.py` (`apps/reminders`) | the to-do list (libpim) | none |
| `Screenshot.axf` | `Screenshot.prg` | `tools/axapps.py` (`apps/screenshot`) | the screen or its front window as a PNG | none: its window; `-now [-window] [-wait N]`: one taken at once (after N seconds), no window; `-window` the front window only |
| `Midnight Commander.axf`, `Gnumeric.axf`, `Claws Mail.axf`, `AbiWord.axf`, `NetsurfWPE.axf` | a link to `/System/bin/mc`, `gnumeric`, `claws-mail`, `abiword`, `netsurf-wpe` | `tools/userland.py` (`LINK_BUNDLES`) | ported programs given a bundle (NAME.inf and icon) | the program's own |

Each AESXCL application prints what it did on standard output when `AXTRACE` is set (see the Reference,
*Environment variables*).

## INIT

`/System/libexec/init` (`init/init.c`) is process 1. The kernel starts it from its built-in command line
(`init=/System/libexec/init`). It prints each step as `GemX INIT: ...` and then `ready`.

| Step | What INIT does |
|---|---|
| 1 | mounts `/proc`, `/sys`, `/dev` (devtmpfs), `/dev/pts`, `/dev/shm`, `/run`; starts `bootscreen` |
| 2 | loads the modules each device's `MODALIAS` asks for from `/System/Modules/modules.alias` and `modules.dep` (`finit_module`), and again for each device added later; firmware from `/System/Drivers/Firmware` |
| 3 | checks the partition `GemX-Data` (`e2fsck -p`) and mounts it on `/var`; the overlays `/Applications` and `/System/Settings`; `/home`; `/tmp` and `/Media` as case-folded tmpfs |
| 4 | swap on `GemX-Swap` through dm-crypt with a fresh random key |
| 5 | the machine's name and the network from `network.inf`: `lo`, the modules `modules.inf` names, DHCP or a fixed address, Wi-Fi |
| 6 | the first person when `/var/db/gem/first-person` exists (a headless install); the firewall (nftables) |
| 7 | sshd when `network.inf` says `ssh = on`; the host key made once in `/var/db/ssh` |
| 8 | sessiond (unless `/var/db/gem/GEM.OFF` exists) and admind; registers GEM68.PRG with `binfmt_misc` for Atari programs |

INIT starts and restarts these servers. A server that ends is started again, at most five times a minute.

| Server | Command | When |
|---|---|---|
| dhcpcd | `/System/bin/dhcpcd -B -q -j /var/log/dhcpcd.log` | `address = dhcp` in `network.inf` |
| wpa_supplicant | `/System/bin/wpa_supplicant` with the wireless interfaces | `wifi` set in `network.inf` |
| sshd | `/System/bin/sshd -D -e` | `ssh = on` in `network.inf` |
| sessiond | `/System/libexec/sessiond` | unless `/var/db/gem/GEM.OFF` exists |
| admind | `/System/libexec/admind` | always |
| mediad | `/System/libexec/mediad` | always |

Signals to INIT: `SIGTERM` restarts the machine, `SIGUSR2` powers it off, `SIGINT` (Ctrl+Alt+Delete) restarts it.

Run by another name, or not as process 1, the same program is INIT's client:

| Command | Effect | Who may |
|---|---|---|
| `init status` | INIT's state | anyone |
| `poweroff`, `init poweroff` | the machine shut down and off | root and admins (group `wheel`) |
| `reboot`, `init reboot` | the machine shut down and restarted | root and admins |
| `init gem on`, `init gem off` | `/var/db/gem/GEM.OFF` removed or made: GEM at the next start or not | root and admins |

### The control socket /run/init.ctl

The client and libtos send one line to `/run/init.ctl`; INIT checks the caller with the socket's peer
credentials.

| Request | Effect | Who may |
|---|---|---|
| `status` | INIT's state | anyone |
| `poweroff` | shut down and power off (libtos's `Shutdown`) | root and admins |
| `reboot` | shut down and restart | root and admins |
| `settime SECONDS` | the clock set (libtos's `Tsetdate`, `Tsettime`) | root and admins |
| `gem on`, `gem off` | GEM at the next start or not | root and admins |

## bootscreen

`/System/libexec/bootscreen [IMAGE]` (`init/bootscreen.c`). INIT starts it first. It draws `IMAGE` (default
`/System/share/boot/boot.img`, `tools/bootimage.py`'s form) on the first DRM card with a connected output, and
draws again when the GPU's driver takes the display over. It hands the display to GEM.PRG and ends when another
framebuffer is shown, after 180 seconds at most, or when INIT ends it at `ready` with GEM off.

## sessiond

`/System/libexec/sessiond` (`init/sessiond.c`), started by INIT as root, no options. In a loop it shows the login
form (GEM.PRG `/X` LOGIN.PRG, as the account `_gem`), then runs the chosen person's session: the console's
devices and `/run/gem` given to them, a new global-memory memfd, GEM.PRG as them in their home, its output in
`/var/log/gem.log`. When their GEM.PRG ends, all their processes are ended and the login form shows again.

`/var/db/gem/LOGIN.INF` with `autologin = NAME` starts NAME's session without the form at the machine's start.

Requests on `/run/session.sock` (root's; only `_gem`'s group may connect):

| Request | Answer | Effect |
|---|---|---|
| `LOGIN name`, then the password on the next line | `OK` or `NO` (after a second) | the person accepted for the session |
| `SHUTDOWN` | | the machine powered off through INIT |
| `RESTART` | | the machine restarted through INIT |

## admind

`/System/libexec/admind` (`init/admind.c`), started by INIT as root, no options. It is the only writer of the
machine's settings, of the installed half of `/Applications` and of the accounts. No GemX program is setuid.

A request on `/run/admin.sock` is lines: `ADMIN name`, the admin's password, the action, and for `WRITE` and
`ACCOUNT` a line `LEN n` followed by n bytes of data. The caller must be a person (uid from 1000) or root; the
named admin must be in `wheel`. The answer is `OK code` followed by the action's output, or `NO why`. A wrong
password is answered after a second.

| Action | Effect |
|---|---|
| `WRITE NAME` | the setting NAME written whole with the data |
| `DELETE NAME` | the setting NAME removed |
| `INSTALL PATH [-y]` | `appinst` installs PATH into `/Applications`; PATH is first copied by a child running as the asker; `-y` accepts an unsigned bundle |
| `UNINSTALL NAME` | `appinst -r NAME` |
| `ACCOUNT ARGS ...` | the account tool with ARGS (`add`, `remove`, `password`, `admin`, `key`; not `check`), the data its input |
| `PRINTER NAME URI` | `PRINTD.PRG /ADD NAME URI` |
| `UPDATE status` | `update status` |
| `UPDATE rollback` | `update rollback` |
| `UPDATE verify PATH` | `update verify PATH` |
| `UPDATE install PATH` | `update install -`, with PATH opened with the asker's rights |

The settings `WRITE` and `DELETE` accept:

| NAME | File |
|---|---|
| `NETWORK.INF` | `/etc/network.inf` |
| `MODULES.INF` | `/etc/modules.inf` |
| `DEVELOPER.INF` | `/var/db/gem/DEVELOPER.INF` |
| `LOGIN.INF` | `/var/db/gem/LOGIN.INF` |
| `GEM.OFF` | `/var/db/gem/GEM.OFF` |
| `PRINTERS.INF` | `/var/db/gem/printers/PRINTERS.INF` |
| `TIMEZONE` | `/var/db/gem/localtime`, made a link to `/System/share/zoneinfo/NAME` (the data is the zone's name, such as `Europe/Athens`); deleted, the machine's time is UTC |

## mediad

`/System/libexec/mediad` (`init/mediad.c`), started by INIT as root, no options. It mounts every file system of a
removable disk (USB sticks and card readers, `sd*` and `mmcblk*`; CDs and DVDs, `sr*`) at `/Media/LABEL`, for the
person at the screen, `nosuid,nodev,noexec`; a disc read-only. It learns of disks from the kernel's uevents. Its
log is `/var/log/mediad.log`.

Requests on `/run/mediad.sock`:

| Request | Who may | Effect |
|---|---|---|
| `eject /Media/NAME` | the volume's owner, an admin, root | unmounted unless in use; a disc's tray opened; answer `ok` or why not |
| `floppy OFFSET`, with an open image file passed (`SCM_RIGHTS`) | the person | the Atari floppy image put on a loop device from OFFSET and mounted as FAT at `/Media/A`; the disk in A: before is taken out |

## account

`/System/libexec/account` (`init/account.c`), root's. INIT runs it for a headless install's first person; admind
runs it for the Desktop's Users page. It edits `/etc/passwd`, `/etc/shadow` and `/etc/group` (in the Settings
overlay) under the lock `/run/account.lock`.

| Command | Effect |
|---|---|
| `account list` | name, uid, admin or not, home; one a line |
| `account add NAME [-a] [-r REAL]` | a person: the next uid from 1000, a group of their own, `/home/NAME` (0700) with Desktop, Documents, Downloads, Music, Pictures, Videos, Atari, Fonts, Developer, Developer/Exact and what `/System/share/skel` holds; bash; the password from the input's first line (none: keys only); `-a` an admin; `-r` the real name |
| `account password NAME` | the password from the input's first line |
| `account key NAME` | the input's first line added to `~/.ssh/authorized_keys` |
| `account admin NAME yes|no` | in `wheel` or not |
| `account remove NAME [-k]` | the account removed, its home too unless `-k` |
| `account check NAME` | exit 0 when the input's first line is NAME's password, else 1 |

Exit codes: 0 done, 1 refused, 2 wrong use, 3 no such person, 4 there already, 5 the files could not be written.

## update

`/System/libexec/update` (`init/update.c`), root's; admind's `UPDATE` actions run it for an admin. Its log is
`/var/log/update.log`, its state `/var/db/update/state`.

| Command | Effect |
|---|---|
| `update status` | the slots, the one running, the firmware's boot order, a trial |
| `update verify FILE` | an update file's signature and its system's checksums checked |
| `update install FILE` or `-` | verified, written into the other slot (its kernel into the ESP), read back and checked, tried at the next start (`BootNext`); `-` reads the file from the input. Exit 19 when the system is not newer than the running one, 16 when it is larger than the slot |
| `update rollback` | the other slot first in the boot order again (not one whose trial failed) |
| `update boot` | INIT's, once the system is up: the boot entries made or mended; a trial confirmed or failed and rolled back |

`tools/mkupdate.py` writes update files; their format is in `init/update.c`'s opening comment, and chapter 15 of
the Programmer's and Developer's Manual explains slots and updates.

## sandbox

`/System/libexec/sandbox PROGRAM [ARG ...]` (`init/sandbox.c`). libtos's `Pexec` runs every bundle whose NAME.inf
has a `rights =` line through it, so the Desktop, the dock and `shel_write` do. It applies Landlock rules for the
rights named (`none`, `files.user`, `files.media`, `net.client`, `net.server`, `gpu`), a seccomp deny list and no new
privileges, then runs PROGRAM. Without Landlock in the kernel it refuses to run the program.

## appinst

`/System/bin/appinst` (`gem/desktop/appinst/appinst.c`) installs an application into `/Applications` as
`NAME.axf`. Run by anyone but root it asks for an admin's password and passes the job to admind.

| Command | Effect |
|---|---|
| `appinst [-y] [-q] SOURCE` | install SOURCE: a bundle `NAME.axf`, a folder holding `NAME.PRG`, or a program; its signature checked |
| `appinst -r [-d] [-q] NAME` | `/Applications/NAME.axf` moved to the Trash (`~/.local/share/Trash`); `-d` removes its data `~/.local/share/NAME` too |
| `-y` | yes to replacing an installed one and to an unsigned or untrusted one (without a terminal both are otherwise refused) |
| `-q` | only the result's line |
| `-A NAME` | the admin whose password is asked (else the person running it) |

The exit code is 0 when done, else the number of the result in `appinst.h`'s `enum ai_result`:

| Code | Name | Meaning |
|---|---|---|
| 0 | `AI_OK` | installed or removed |
| 1 | `AI_EXISTS` | already installed and replacing was not asked |
| 2 | `AI_E_NOSRC` | the source is not there |
| 3 | `AI_E_KIND` | neither a bundle, a folder nor a program |
| 4 | `AI_E_SHAPE` | no `NAME.PRG` at its top |
| 5 | `AI_E_NAME` | a name an application cannot have |
| 6 | `AI_E_SAME` | the source is the installed bundle itself |
| 7 | `AI_E_WRITE` | `/Applications` could not be written |
| 8 | `AI_E_NOTINST` | removing: no such application |
| 9 | `AI_E_MEM` | out of memory |
| 10 | `AI_UNSIGNED` | not signed, and not accepted |
| 11 | `AI_UNTRUSTED` | signed by a key not trusted, and not accepted |
| 12 | `AI_E_SIGN` | its files do not match its signature |
| 13 | `AI_E_INF` | its NAME.inf has a bad line or an unknown kind |
| 14 | `AI_E_OS` | its NAME.inf's `min_os` is a later GemX |

## pimsync

`/System/bin/pimsync` (`lib/pim/pimsync.c`) syncs libpim's data with CalDAV and CardDAV accounts.

| Command | Effect |
|---|---|
| `pimsync [calendar|contacts|reminders ...]` | each one named synced with its account (all three when none is named); reminders use the calendar's account when they have none |
| `pimsync account KIND URL USER` | KIND's account set; the password from the input's first line |
| `pimsync account KIND --delete` | KIND's account forgotten |
| `pimsync account KIND` | KIND's account shown (not its password) |

Exit status 1 when a sync failed, 2 for a wrong command line.

## GEM.PRG

`/System/GEM/libexec/GEM.PRG` (`gem/server/gem.c`) is the AES's server and owns the display, the keyboards and the
mouse. sessiond starts it for each session; only one runs per session. It listens on `/run/gem/socket`
(`GEM_SOCKET`), sets the session's `LANG`, `CODEPAGE` and `ATARICP`, starts the desk accessories in
`/System/GEM/share/accessories`, and with no program named starts the Desktop.

```text
GEM.PRG [/X] [/ACC] [/THEME:name] [program [+argument ...] ...]
```

| Option | Effect |
|---|---|
| `program` | started beside the others (not waited for); each `+argument` after it goes on its command line (125 characters at most) |
| `/X` | ends when the programs it started have ended; exit 1 if any failed (the gates' verdict); no Desktop, no accessories |
| `/ACC` | with `/X`: start the desk accessories too |
| `/THEME:name` | use that theme |

## GEMVDI.PRG

`/System/GEM/libexec/GEMVDI.PRG` (`gem/server/gemvdi.c`) reads ASSIGN.SYS, puts it in the shared memory
`GEMVDI` that every program's libvdi reads, starts GEM.PRG with the arguments left and waits for it. Without
GEMVDI.PRG the VDI uses the same table built in. Nothing on the system starts it by itself.

```text
GEMVDI [/A:file] [/M:WxH] [/S:name,WxH] [GEM.PRG's arguments]
```

| Option | Effect |
|---|---|
| `/A:file` | this ASSIGN.SYS instead of `/System/GEM/share/vdi/ASSIGN.SYS` |
| `/M:WxH` | the screen's size where ASSIGN.SYS names none |
| `/S:name,WxH` | the screen is the named shared memory, W x H pixels of XRGB, not the display |

## LOGIN.PRG

`/System/GEM/libexec/LOGIN.PRG` (`gem/login/login.c`), run by sessiond as GEM.PRG `/X` LOGIN.PRG under `_gem`. It
shows the people (accounts from uid 1000) as buttons and a password field, and asks sessiond on
`/run/session.sock`. Restart and Shut down ask sessiond too. No options.

## The Desktop

`/System/GEM/libexec/Desktop.axf/Desktop.prg` (`gem/desktop/`). GEM.PRG starts it when it is given no program.

| Option | Effect |
|---|---|
| `/H:folder` | the person's folder (else `HOME`, else `/`) |
| `/T` | keeps where it drew what in the shared memory `*DESKTOP` for its gate, and ends when the gate says so |

## Console.prg

`/System/GEM/Applications/Console.axf/Console.prg` (`gem/console/console.c`) runs a program on a pseudo-terminal
in a GEM window: by default the person's shell (`SHELL`, else `/System/bin/bash`, as a login shell). It reads
VT52 and the ANSI escapes, and passes xterm's mouse reports. Its File menu opens another window with the shell or
with EmuCon.

```text
CONSOLE [/T] [/W] [program [arguments]]
CONSOLE [/W] /M fd program
```

| Option | Effect |
|---|---|
| `/W` | after the program ends, the window waits for a key before it closes |
| `/T` | keeps its cells and what it did in the shared memory `*CONSOLE`, for the Desktop's gate |
| `/M fd` | the terminal is the program's own, `fd` its master (inherited); GEM68's for a TOS program that writes text |

## PRINTD.PRG

`/System/GEM/libexec/PRINTD.PRG` (`gem/desktop/print/printd.c`). The VDI starts it when it has queued a job and
no server is reading `/var/spool/gem/PRINTD.FIFO`. It sends the queue (`/var/spool/gem`) to each job's printer
(`ipp://`, `ipps://`, `usb://lpN`, `socket://`). admind runs `/ADD` for the Settings.

| Command | Effect |
|---|---|
| `PRINTD` | the server |
| `PRINTD /ONCE` | the queue sent once, then ended |
| `PRINTD /FIND [host:port]` | the printers on USB and on the network (mDNS), a line each |
| `PRINTD /QUERY uri` | a printer's attributes (IPP) |
| `PRINTD /ADD name uri` | a printer added to `/var/db/gem/printers/PRINTERS.INF` |
| `PRINTD /REMOVE name` | the printer taken out |
| `PRINTD /DEFAULT name` | the default printer (`Print to PDF` is GemX's own) |
| `PRINTD /LIST` | the queue |
| `PRINTD /CANCEL Jnnnnn` | a job taken out of the queue |
| `PRINTD /RETRY Jnnnnn` | a held or failed job tried again now |

## VNCSRV.PRG

`/System/GEM/libexec/VNCSRV.PRG` (`gem/server/vncsrv.c`) mirrors GEM's screen over RFB 3.8 on the loopback only,
with no VNC password; a viewer reaches it through an SSH tunnel (`ssh -L 5900:localhost:5900`). GEM.PRG takes a
viewer's keys and pointer from this program alone. It runs under GEM.PRG; nothing starts it by itself.

| Option | Effect |
|---|---|
| `-p port` | the port (5900) |
| `-n count` | end after that many viewers |

## GEM68.PRG

`/System/GEM/libexec/GEM68.PRG PROGRAM [ARGUMENTS]` (`gem/gem68/`) runs an Atari TOS program (`601Ah`) in
Musashi's 68000-family emulation; its GEMDOS, BIOS, XBIOS, AES and VDI calls are GemX's. INIT registers it with
the kernel's `binfmt_misc` (entry `GEM68`), so running an Atari program from C: (`~/Atari`) starts it; the
Desktop starts it itself for a program on `/Media`. A program that is neither in C: nor on the disk in drive A:
(`/Media/A`) is refused. See the
Programmer's and Developer's Manual, chapter 12.

## ATARIRUN.PRG

`/System/GEM/libexec/ATARIRUN.PRG` (`gem/hatari/atarirun.c`) runs Hatari full screen through SDL3's GEM driver,
held by Landlock. The Desktop starts it.

| Command | Effect |
|---|---|
| `ATARIRUN.PRG DISK.ST` | a floppy image (`.ST`, `.MSA`, `.STX`, `.DIM`) booted in drive A: |
| `ATARIRUN.PRG ~/Atari/X/G.PRG` | a program in C: (`.PRG`, `.TOS`, `.TTP`, `.APP`, `.GTP`) run in EmuTOS at once; Hatari ends with it |

Hatari's own settings are the person's, `~/.config/hatari/hatari.cfg`.

## openurl

`/System/GEM/libexec/openurl URL ...` (`gem/openurl/openurl.c`) opens the URLs in the browser chosen in the
Desktop's Settings (`~/.config/gemx/WEB.INF`, `browser = netsurfwpe` or `netsurf`); with no choice NetsurfWPE where
it is installed, else NetSurf. GTK programs reach it through GIO (`/System/share/applications/gemx-web.desktop`
and `mimeapps.list`). Exit 2 if no browser is installed.

## CALC.PRG

`/System/GEM/share/accessories/CALC.PRG` (`gem/acc/calc.c`) is the Calculator, a desk accessory. GEM.PRG starts
every program in `/System/GEM/share/accessories` when it starts; the accessory registers its name in the first
menu of every program's bar and opens its window on `AC_OPEN`.

## GEMXBOOT.EFI

`boot/gemxboot.c`, built by `tools/efiboot.py`, is the UEFI program in front of each slot's kernel. The firmware
starts it as `\EFI\GEMX\A.EFI` or `B.EFI` (boot entries `Boot0A00` "GemX A" and `Boot0B00` "GemX B") or as the
removable-media path `\EFI\BOOT\BOOTX64.EFI`. It draws `\EFI\GEMX\BOOT.IMG` and starts the kernel named after
itself: `KERNELA.EFI`, `KERNELB.EFI`, or `KERNEL.EFI` on the removable path. The updater writes these files.

## EmuCon

`/System/GEM/bin/EmuCon` (`cli/`) is OpenCon, EmuTOS's command line, as a GemX program linked with libtos: every
file, folder, program and console call goes through GEMDOS and the BIOS. Its paths are GemX's (`/`, no drive
letters). It is in English only.

| Command | Effect |
|---|---|
| `EmuCon` | the command line on the terminal it was started on |
| `EmuCon -c COMMAND` | that one command, then ends with its exit code |

The screen's size is the terminal's, else `COLUMNS` and `LINES`, else 80 x 25. One `>` redirects a command's
output to a file. Programs named without a folder are looked for in the `PATH` of its environment.

### EmuCon's built-in commands

The table is `cmdtable` in `cli/cmdint.c`. `help CMD` shows a command's help; `help all` every command's; `help
edit` the line-editing keys (the arrows for history and characters, Control with the arrows for words).

| Command | Other name | Arguments | Effect |
|---|---|---|---|
| `cat` | `type` | `<filespec> ...` | copy the files to standard output |
| `cd` | | `[<dir>]` | change the current folder, or show it |
| `chmod` | | `<mode> <filename>` | set the file's attributes: `r` read-only, `h` hidden, `s` system, `-` none |
| `cls` | `clear` | | clear the screen |
| `cp` | `copy` | `<filespec> <dest>` | copy files; with several files `<dest>` must be a folder |
| `echo` | | `<string> ...` | write the strings to standard output (quotes allowed) |
| `exit` | | | leave EmuCon |
| `help` | | `[<cmd>]` | help on a command, or the list of commands |
| `ls` | `dir` | `[-l] <path>` | list files; `-l` a detailed list |
| `mkdir` | `md` | `<dir>` | make a folder |
| `mode` | | `con[:] [res=<r>] [delay=<m>] [rate=<n>]` | show or set the console's resolution and the keyboard's repeat delay and rate |
| `more` | | `<filespec>` | show a file, pausing every screenful |
| `mv` | `move` | `<filespec> <dir>` | move files into a folder |
| `path` | | `[<searchpath>]` | set or show the search path for programs |
| `pwd` | | | show the current folder |
| `ren` | | `<oldname> <newname>` | rename a file |
| `rm` | `del` | `[-q] <filespec>` | delete files; `-q` asks for each |
| `rmdir` | `rd` | `<dir>` | delete a folder |
| `show` | | `[<folder>]` | information on the volume of the folder or of the current folder |
| `version` | | | the GEMDOS version |
| `wrap` | | `[on|off]` | set or show line wrap |

Any other word is run as a program.
