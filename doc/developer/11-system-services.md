# System services

A handful of small programs run GemX for you: INIT starts the machine, sessiond runs the login form and each
person's GEM, admind makes the changes only an admin may make, and mediad mounts sticks and discs. None of them
is setuid and nobody logs in as root; a program asks them for things over a UNIX socket, in plain text lines.
This chapter says what each service is, how your program uses it, and which files and sockets are involved. It
ends with the libraries and helpers a program meets every day: settings, the PIM library, printing, the network,
links and the console.

| Service | Program | Runs as | Socket | Log |
|---|---|---|---|---|
| INIT | `/System/libexec/init` | root, process 1 | `/run/init.ctl` | the console, or the kernel's log |
| sessiond | `/System/libexec/sessiond` | root | `/run/session.sock` (the login form's only) | `/var/log/sessiond.log` |
| admind | `/System/libexec/admind` | root | `/run/admin.sock` | `/var/log/admind.log` |
| mediad | `/System/libexec/mediad` | root | `/run/mediad.sock` | `/var/log/mediad.log` |
| PRINTD | `/System/GEM/libexec/PRINTD.PRG` | the person | `/var/spool/gem/PRINTD.FIFO` | `PRINTD.LOG` in the queue |
| GEM.PRG | `/System/GEM/libexec/GEM.PRG` | the person | in `/run/gem` | `/var/log/gem.log` |

## INIT

INIT (`init/init.c`) is process 1. It does the start-up in a fixed order, each step a line "GemX INIT: ..." (in
the kernel's log while the boot screen shows):

1. The kernel's file systems (`/proc`, `/sys`, `/dev`, `/dev/pts`, `/dev/shm`, `/run`), the binfmt_misc rule
  that hands Atari programs to GEM68 (see [Atari programs](#atari-programs)), and the boot screen
  (`/System/libexec/bootscreen`).
1. The modules: each device's alias matched in `/System/Modules/modules.alias`, loaded with what it depends on;
  again for every device the kernel adds later. Firmware comes from `/System/Drivers/Firmware`.
1. Data (the partition GemX-Data): checked, mounted at `/var`; the two overlays `/Applications` and
  `/System/Settings`; `/home`; `/tmp` and `/Media` as case-folded tmpfs.
1. Swap, encrypted with a key made at each start and never stored.
1. The machine's name and the network, from `network.inf` (below).
1. The first person, on a machine installed without a screen (`/var/db/gem/first-person`).
1. The firewall, then sshd if `network.inf` says `ssh = on`.
1. sessiond (unless `/var/db/gem/GEM.OFF` is there), admind and mediad.

Then it says "ready", restarts any of its servers that ends (at most five times a minute; the server's last log
line is said), and lets the updater confirm a new system on trial ([Disks, boot and updates](#disks-boot-and-updates)).

**How a program uses it.** Through `/run/init.ctl`, or the `init` program as its client. Anyone may ask for
`init status`; `init poweroff`, `init reboot` and `init gem on|off` are for root and the admins (the group
wheel), checked by the socket's peer credentials. A GEM program rarely needs them: the Desktop's Log out is
`shel_write(SHW_SHUTDOWN, 1, 0, "", "")` and its Shut down `shel_write(SHW_SHUTDOWN, 2, 0, "", "")`, the AES's
own calls (`gem/desktop/deskopt.c`). Every server INIT starts writes to `/var/log/NAME.log`.

## Sessions: sessiond and the login form

sessiond (`init/sessiond.c`) shows the login form, then runs the chosen person's GEM, over and over. The form is
`GEM.PRG /X LOGIN.PRG` run as `_gem`, an account with no rights; `LOGIN.PRG` (`gem/login/login.c`) lists the people
(accounts from uid 1000, by their real names) and asks sessiond on `/run/session.sock` ("LOGIN name" and the
password, a line each; "SHUTDOWN", "RESTART"). Only `_gem`'s group may connect: no other program can try
passwords there.

When a person is accepted, the console's devices and `/run/gem` become theirs, and GEM.PRG starts as them in their
home with this environment, which every program of the session inherits:

| Variable | Value |
|---|---|
| `HOME`, `USER`, `LOGNAME`, `SHELL` | the person's |
| `PATH` | `/System/bin:/System/GEM/bin` |
| `XDG_DATA_DIRS` | `/System/share` |
| `LANG` | `C.UTF-8` until GEM.PRG sets the person's from `LANG.INF` |
| `CODEPAGE`, `ATARICP` | set by GEM.PRG: see [Languages and keyboards](#languages-and-keyboards) |
| `GEMX_GLOBAL_FD` | the session's global memory, which libtos maps in every process |

When their GEM.PRG ends (the Desktop's Log out or Shut down), every process of theirs is ended, the devices go
back to root, and the form shows again. `/var/db/gem/LOGIN.INF`'s `autologin = NAME` starts NAME's session at the
machine's start without the form (once).

## admind: what only an admin may change

The machine's settings, its installed applications and the accounts belong to root. admind (`init/admind.c`) is
the one way to change them: a program sends a request with an admin's name and password on `/run/admin.sock`,
and admind checks the password (a person in the group wheel), does one fixed action, and answers. Anyone may
connect; the password decides. The asker must be a person (uid from 1000) or root; a wrong password is answered
after a second.

A request is lines; the data, when an action needs it, follows `LEN`:

```text
ADMIN name
password
ACTION args ...
LEN n
(n bytes of data)
```

The answer is `OK code` followed by the action's output, or `NO why`.

| Action | What it does |
|---|---|
| `WRITE NAME` | writes a setting whole with the data: `NETWORK.INF`, `MODULES.INF`, `DEVELOPER.INF`, `LOGIN.INF`, `GEM.OFF`, `PRINTERS.INF`, `TIMEZONE` (the data a zone name, "Europe/Athens") |
| `DELETE NAME` | removes one of those; with `TIMEZONE` removed, the machine's time is UTC |
| `INSTALL PATH [-y]` | installs a bundle, folder or program into `/Applications` with appinst; `-y` accepts an unsigned one. PATH is copied first by a child running as the asker |
| `UNINSTALL NAME` | `appinst -r NAME` |
| `ACCOUNT ARGS ...` | the account tool (below): add, remove, password, admin, key; the data is its input |
| `PRINTER NAME URI` | adds a printer (PRINTD's `/ADD`) |
| `UPDATE status`, `UPDATE rollback`, `UPDATE verify PATH`, `UPDATE install PATH` | the updater's actions |

**How a program uses it.** Ask the person for an admin's name and password -- the Desktop's dialog in
`gem/desktop/deskadm.c` shows the way: the person's own name first, the password as stars, forgotten when the
dialog closes -- and send the request. `admin_request()` in `gem/desktop/appinst/adminreq.c` is the Desktop's
client, 60 lines you can copy: it returns the action's exit code, `-1` when refused (with the reason), `-2` when
admind does not answer. Never keep the password longer than the change needs, and wipe it
(`explicit_bzero`) when done.

## The accounts

The accounts are Linux's own files, `/etc/passwd`, `/etc/shadow` and `/etc/group`; `/etc` is
`/System/Settings`, so they survive an update. `/System/libexec/account` (`init/account.c`) is the only program
that writes them, root's; admind runs it for the Desktop's Users page.

| Command | What it does |
|---|---|
| `account list` | name, uid, admin or not, home, one a line |
| `account add NAME [-a] [-r REAL]` | a person: the next uid from 1000, a group of their own, `/home/NAME` (0700) with Desktop, Documents, Downloads, Music, Pictures, Videos, Atari, Fonts, Developer and Developer/Exact; bash; the password from the input (none: SSH keys only); `-a` an admin |
| `account password NAME` | the password from the input's first line |
| `account key NAME` | an SSH key added to `~/.ssh/authorized_keys` |
| `account admin NAME yes|no` | in wheel or not |
| `account remove NAME [-k]` | the account gone, its home too unless `-k` |
| `account check NAME` | exit 0 if the input's first line is NAME's password |

Its exit codes: 0 done, 1 refused, 2 wrong use, 3 no such person, 4 there already, 5 the files could not be
written. A program reads accounts the ordinary way (`getpwnam`, `getpwent`); people are the accounts from uid
1000.

## mediad: sticks, cards and discs

mediad (`init/mediad.c`) mounts every file system of a removable disk -- a USB stick or card reader, a CD or DVD
-- under `/Media`, named by its label (else the device's name), for the person at the screen. Everything there is
mounted `nosuid,nodev,noexec`: nothing on a stick runs. A disc is read-only. A disk that goes is unmounted.

When someone logs in, what is in `/Media` already becomes theirs: sessiond sends mediad `session` (root's alone)
before it starts their GEM, and mediad mounts each volume again as theirs. One that is still in use stays as it is.
The last person's floppy image is taken out of drive A:.

**How a program uses it.** A volume is a folder: list `/Media`, or read the mount table and keep the entries
under `/Media/`, as the Desktop does (`gem/desktop/deskvol.c`). A bundle that runs in the sandbox needs the right
`files.media` to see it ([Applications and bundles](#applications-and-bundles)). To eject one, send
`eject /Media/NAME` on `/run/mediad.sock`; the volume's owner, an admin or root may. The answer is one line,
`ok` or why not ("in use", "not yours" ...); a disc's tray opens.

```c example c11_eject
/* eject.c - a volume under /Media ejected through mediad: eject /Media/NAME */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 2 || strncmp(argv[1], "/Media/", 7)) {
        fprintf(stderr, "usage: eject /Media/NAME\n");
        return 2;
    }
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/run/mediad.sock");
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        perror("eject: mediad");
        return 1;
    }
    char req[300], ans[200];
    int n = snprintf(req, sizeof(req), "eject %s\n", argv[1]);
    if (n <= 0 || n >= (int)sizeof(req) || write(s, req, (size_t)n) != n) {
        close(s);
        return 1;
    }
    ssize_t got = read(s, ans, sizeof(ans) - 1);
    close(s);
    ans[got > 0 ? got : 0] = 0;
    ans[strcspn(ans, "\n")] = 0;
    if (strcmp(ans, "ok")) {
        fprintf(stderr, "eject: %s\n", ans[0] ? ans : "no answer");
        return 1;
    }
    return 0;
}
```

Build it with `cc -o eject eject.c` and try `./eject /Media/MYSTICK`.

An Atari floppy image double-clicked on the Desktop is mediad's too: it goes into drive A:, mounted at
`/Media/A` (D32; [Atari programs](#atari-programs)).

## Settings: the machine's and the person's

**The machine's.** `/System/Settings` (also reachable as `/etc`) is an overlay: the sealed defaults from the slot
(`init/settings` in the source: `passwd`, `group`, `shadow`, `hostname`, `hosts`, `network.inf`, `profile`,
`shells`, `fonts/conf.d/61-gemx.conf`) under the changes kept on Data in `/var/Settings`. Only admind writes it.
What an admin changed is exactly the contents of `/var/Settings`; an update brings new defaults without touching
it. Settings that are not files of `/etc` live in `/var/db/gem` (`LOGIN.INF`, `GEM.OFF`, `DEVELOPER.INF`, the
printers) and are changed through admind too. Your program may read them (all but `/etc/shadow`); it may change
none of them directly.

**The person's.** Each person's preferences are in `~/.config/gemx`, written by the Desktop's Settings and read
by GEM and the programs:

| File | What it keeps |
|---|---|
| `LANG.INF` | the language, locale, code pages and keyboard layouts |
| `THEME.INF` | the theme, light or dark, the accent, GTK's font, the desktop's colours |
| `INPUT.INF` | the double-click speed (`dclick`, 0-4) and the cursor's blink |
| `SCREEN.INF` | the screen's mode for GEM's next start (`mode = WxH`) |
| `SOUND.INF` | the volume and Mute of the menu bar's slider |
| `DESKTOP.INF` | the Desktop's own (its windows, the dock) |
| `WEB.INF` | the web browser for links (`browser = netsurfwpe` or `netsurf`) |
| `GEM.CFG` | FreeGEM's program properties (`program.section=value`) |
| `NVRAM` | the TT's and Falcon's 50 bytes of NVRAM, for programs that ask |
| `keys/` | the person's own keys for bundle signatures |
| `pim/` | the PIM library's sync accounts |

A change to the language, the theme or the input settings is told to every running program (`AP_LANG`,
`AP_THEME`, `AP_INPUT`); see [Languages and keyboards](#languages-and-keyboards).

Your own program keeps its data in `~/.local/share/NAME` and its cache in `~/.cache/NAME`: these are the places
the sandbox always lets a bundle write. Put nothing of your own in `~/.config/gemx`.

## The system's seal and its updates

The system is one signed, read-only slot (dm-verity); `init/sysseal.c` checks signatures for INIT and the
updater: ECDSA P-256 over SHA-256, the trusted keys the PEM files in `/System/GEM/share/keys`, plus
`/var/db/gem/keys` when `DEVELOPER.INF` says `own_keys = yes` (`init/sysseal.h`). A bundle's signature is
checked against the same system keys and the person's own in `~/.config/gemx/keys`
(`gem/desktop/appinst/appsign.c`).

An update (`init/update.c`; the mechanism is [Disks, boot and updates](#disks-boot-and-updates)) writes a whole new
system into the other slot and starts it once on trial at the next start. What that means for your program:

- Nothing under `/System` ever changes while the machine runs, and you can never write there.
- After an update the person's home, `/Applications`' installed bundles, `/var/Settings` and `/var/db` are as they
  were: keep your data in the home and it survives every update.
- The running system's version is the first line of `/System/GEM/share/SystemVersion` ("0.8.1": dotted numbers).
  An admin's program can ask admind for `UPDATE status`.

## The PIM library

libpim (`lib/pim`, `/System/GEM/lib/libpim.so.0`) keeps the person's calendar, contacts and reminders, the data
of Calendar, Contacts and Reminders. They are in one SQLite file, `~/.local/share/gemx/pim/pim.db`, one row an
item (D50, X25). Each row holds the item's own text as CalDAV and CardDAV keep it, under the name it has on a
server:

| Kind | Name | Text |
|---|---|---|
| events (`PIM_CALENDAR`) | `UID.ics` | a VCALENDAR with one VEVENT (RFC 5545, through libical) |
| reminders (`PIM_REMINDERS`) | `UID.ics` | a VCALENDAR with one VTODO |
| contacts (`PIM_CONTACTS`) | `UID.vcf` | one vCard 4.0 (3.0 and 2.1 read too) |

pim.db is in WAL mode, so several programs read it while one writes: Calendar, Contacts, Reminders and `pimsync`
at once. `pim_version()` returns a number that changes when another program has changed pim.db; keep it, and load
the items again when it differs. Use libpim's calls, never SQLite directly: the file's tables are libpim's own.

Before X25 each item was a file in `calendar/`, `contacts/` and `reminders/` beside pim.db. A person's first start
with pim.db reads those folders in and leaves them as they were, as a backup (`pim_dir(kind)` names them).

The first program to open pim.db checks it. A damaged pim.db is set aside as `pim.db.damaged-STAMP`, and the newest
backup is put in its place, or a new pim.db is made when there is none; `pim_repaired(&aside, &from)` tells a
program that this happened, so it can say so. Once a day the first program to open pim.db also writes a backup,
`backup/pim-DATE.db` beside it, keeping the newest seven (`pim_backup(force)` makes one now).

Times are `time_t`; an all-day event runs from the local midnight of its first day to the one after its last.
The zone is the machine's (`pim_zone()`). What libpim does not edit -- alarms, attendees, other vCard lines -- is
kept when an item is saved again.

| Calls | What they do |
|---|---|
| `pim_events_load`, `pim_events_free`, `pim_event_save`, `pim_event_delete`, `pim_event_clear` | events: a list loaded, one saved (a new UID when empty) or deleted |
| `pim_occurrences(list, from, to, &out)` | the occurrences in `[from, to)`, repetitions (RRULE) expanded, by start |
| `pim_ics_import`, `pim_ics_export` | a `.ics` file in or out |
| `pim_todos_load`, `pim_todos_sort`, `pim_todo_save`, `pim_todo_delete` | reminders |
| `pim_contacts_load`, `pim_contacts_sort`, `pim_contact_save`, `pim_contact_delete` | contacts |
| `pim_vcard_parse`, `pim_vcard_write`, `pim_vcf_import`, `pim_vcf_export` | vCards |
| `pim_account_load`, `pim_account_save`, `pim_account_delete`, `pim_sync` | CalDAV and CardDAV sync |
| `pim_search(text, max, &hits)` | Find everywhere's search: every item and Notes' files, the best first |
| `pim_link`, `pim_unlink`, `pim_links` | links between two items, or an item and a note, both ways |

`pim_search` is the search behind the Desktop's Find everywhere: a full-text index in pim.db, kept as items are
written, and Notes' files in `~/Documents/Notes` (`pim_notes_dir()`), looked at again when a search begins. Case
and accents do not matter, Greek's included. Each hit (`PimHit`) has its kind (`PIM_NOTES` for a note), UID, a
title, a detail line and a time. An item's links go when it is deleted, a note's when its file is gone.

A sync goes both ways, by the server's ETags and the items' contents; when both sides changed an item, the
server's wins and the person's is kept beside it in pim.db as `NAME.ics.conflict` or `NAME.vcf.conflict`, which
the applications do not show. Each kind has one account, `~/.config/gemx/pim/KIND.inf` (0600): the server's
address, the user and an app-specific password. `pimsync` does the same from a shell: `pimsync` syncs all three kinds, `pimsync account KIND URL USER` sets an
account (the password on its input).

```c example c11_pim pim
/* agenda.c - the next seven days' events and the open reminders; "agenda add TEXT" adds a reminder for tomorrow */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pim.h>

static int add(const char *text)
{
    PimTodo t;
    memset(&t, 0, sizeof(t));
    snprintf(t.summary, sizeof(t.summary), "%s", text);
    t.has_due = 1;
    t.due = time(NULL) + 24 * 3600;
    int r = pim_todo_save(&t);              /* t.uid filled in */
    pim_todo_clear(&t);
    return r;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "add"))
        return add(argv[2]) ? 1 : 0;

    PimEvents events = { 0 };
    if (pim_events_load(&events) < 0) {
        fprintf(stderr, "agenda: no calendar\n");
        return 1;
    }
    time_t now = time(NULL);
    PimOccurrence *occ = NULL;
    size_t n = pim_occurrences(&events, now, now + 7 * 24 * 3600, &occ);
    for (size_t k = 0; k < n; k++) {
        char when[40];
        struct tm tm;
        localtime_r(&occ[k].start, &tm);
        if (occ[k].ev->allday)
            strftime(when, sizeof(when), "%a %d %b", &tm);
        else
            strftime(when, sizeof(when), "%a %d %b %H:%M", &tm);
        printf("%-18s %s\n", when, occ[k].ev->summary);
    }
    free(occ);
    pim_events_free(&events);

    PimTodos todos = { 0 };
    if (pim_todos_load(&todos) >= 0) {
        pim_todos_sort(&todos);             /* the open ones first */
        for (size_t k = 0; k < todos.n && !todos.v[k].done; k++)
            printf("[ ] %s\n", todos.v[k].summary);
        pim_todos_free(&todos);
    }
    return 0;
}
```

The Developer component installs `pim.h` in `/System/GEM/include` and the link name
`/System/GEM/lib/libpim.so`, both on the compiler's default paths:

```sh
cc -o agenda agenda.c -lpim
./agenda add "Call the printer's shop"
./agenda
```

## Printing

GemX prints through the VDI's printers (`gem/lib/vdi/vdiprint.c`): a program opens a printer's workstation and
draws on its pages with the ordinary VDI calls. Device 21 is the default printer, 22 to 30 the machine's first
to ninth printers; `v_opnprn` opens one by the print dialog's `PRN_SETTINGS` (`pdlg_*`, `gem/lib/aes/pdlg.c`).
Use the print dialog when your program has one: the person picks the printer, the paper and the file.

"Print to PDF" is GemX's own printer (D47): always there, the first in every list, never removed, and the default
-- device 21 -- unless the machine's printers file names another default. Its file is the one the print dialog
names (in `~/Documents`, the document's name); a program that prints without the dialog gets a save dialog at its
first page, with a name made up as "PROGRAM date time.pdf". Cancel prints nothing.

A page for a real printer becomes PDF or PWG raster in the queue, `/var/spool/gem` (`Jnnnnn.PDF` or `.PWG` and
its `Jnnnnn.JOB`). The VDI then writes a byte to `/var/spool/gem/PRINTD.FIFO`; PRINTD.PRG
(`gem/desktop/print/printd.c`, started by the VDI when none is running) sends the job by IPP (`ipp://`, `ipps://`),
to a USB printer's port (`usb://lpN`) or to TCP 9100 (`socket://`), turning the raster into Apple's URF, PCL or
ESC/P 2 where the printer wants it. A job that fails is kept and tried again (after 30 seconds, then longer;
failed after 20 tries).

The printers are kept in `/var/db/gem/printers/PRINTERS.INF`. PRINTD also has a command line, the Settings'
Printers page's: `/FIND` (USB and mDNS), `/QUERY uri`, `/ADD name uri`, `/REMOVE name`, `/DEFAULT name`, `/LIST`,
`/CANCEL Jnnnnn`, `/RETRY Jnnnnn`, `/ONCE`. An ordinary person adds a printer through admind (`PRINTER NAME URI`).
`tests/gem/prntest.c` prints the same pages on every kind of printer and is the best reference for the calls.

## The network

INIT sets the network up from `/System/Settings/network.inf` (`/etc/network.inf`), written by the Desktop's
Settings through admind:

```ini
; name     the machine's name (default: /etc/hostname)
; address  dhcp, or A.B.C.D/N on the wired interface, with router and dns
; ssh      on: sshd, keys only; off by default
address = dhcp
ssh = off
```

The other keys: `name`, `router`, `dns`, and `wifi` and `wifi_key` for wpa_supplicant on the wireless
interfaces. `/etc/modules.inf`'s `modules` line names drivers to load with no device asking.

**The firewall** (nftables, made by INIT before any server starts):

| Direction | Allowed |
|---|---|
| in | the loopback; replies to the machine's own connections; ICMP and ICMPv6; DHCP (UDP 68 and 546); SSH (TCP 22) only when `ssh = on` |
| forwarded | nothing |
| out | everything |

So a program may connect anywhere, but a server it starts is reachable from the loopback alone. There is no
per-program rule to open a port. A sandboxed bundle also needs `net.client` to connect out and `net.server` to
listen ([Applications and bundles](#applications-and-bundles)).

**SSH is off by default.** An admin turns it on in Settings (`ssh = on`); then sshd accepts keys only (no
passwords, no root, `/System/share/ssh/sshd_config`), its host key made once in `/var/db/ssh`, an admin's
changes in `/etc/ssh/sshd_config.d`. SFTP is on with it. `tools/gxrun.py` runs a program on a GemX machine over
SSH from the build host ([Testing and gates](#testing-and-gates)).

## Links: openurl

To open a web address, run `/System/GEM/libexec/openurl URL` (`gem/openurl/openurl.c`). It starts the browser the
person chose in the Desktop's Settings (`~/.config/gemx/WEB.INF`: NetsurfWPE or NetSurf; with no choice,
NetsurfWPE where it is installed, else NetSurf), which replaces openurl as a GEM client of your session. It exits
with 2 when no browser is installed. GTK programs reach it through GIO: `gemx-web.desktop` is the default for
http, https and HTML (`gem/openurl/mimeapps.list`).

```c fragment c11_openurl
#include <signal.h>
#include <spawn.h>
#include <stddef.h>

extern char **environ;

/* the address in the person's browser; 0 started.  (SIGCHLD ignored once, so no zombie is left) */
int open_link(const char *url)
{
    char *argv[] = { "/System/GEM/libexec/openurl", (char *)url, NULL };
    pid_t pid;
    signal(SIGCHLD, SIG_IGN);
    return posix_spawn(&pid, argv[0], NULL, NULL, argv, environ);
}
```

## The console window

`Console.axf` (`gem/console/console.c`, CONSOLE.PRG) is the terminal of GEM: a program on a pseudo-terminal of
its own in a GEM window, drawn in Unifont's 8x16 cells. With no program named it runs the person's shell (`SHELL`,
else bash) as a login shell, `TERM=xterm`, in `HOME`. It understands TOS's VT52 and the ANSI sequences an SSH
terminal program writes, sends keys as xterm does (a character in UTF-8), reports the mouse to programs that ask
in xterm's way (Turbo Vision does), and resizes the terminal with the window.

Its command line: `CONSOLE [/T] [/W] [program [arguments]]`. `/W` waits for a key when the program ends, so its
last words can be read: this is how the Desktop runs a console program or a bundle of `kind = console`. Its File
menu opens another shell or an EmuCon window. GEM68 opens one by itself for an Atari program that prints before it
is a GEM program.
