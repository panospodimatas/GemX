# Configuration files

This chapter lists every configuration file of GemX's own that a program, a person or an admin meets: where it
is, its keys and values, the default when a key or the whole file is missing, and who reads and who writes it.
Files that packages bring with their upstream defaults (dhcpcd's, OpenSSL's, mc's and the like) are listed
only where GemX changes or relies on them.

## The .INF format

Most of GemX's own settings are `.INF` files: UTF-8 text, one `key = value` per line, blanks around the `=`
ignored. A line starting with `#` or `;` is a comment. Some files group entries under `[section]` lines.
`<gemxsys.h>` has the system's reader, `ot_inf_parse` and `ot_inf_load`; several system programs read their
one or two keys with a small reader of their own that follows the same rules. Write keys in lower case, as the
tables show them; INIT's files compare keys without case, the others do not.

A program writing one of these files writes it whole, so comments and unknown keys a person added by hand may
be lost.

## Overview

| File | Scope | Read by | Written by |
|---|---|---|---|
| `/etc/network.inf` | machine | INIT, the Desktop | admind (the Desktop's Settings) |
| `/etc/modules.inf` | machine | INIT | admind |
| `/var/db/gem/LOGIN.INF` | machine | sessiond | admind |
| `/var/db/gem/DEVELOPER.INF` | machine | the updater (`init/sysseal.c`) | admind |
| `/var/db/gem/GEM.OFF` | machine | INIT, the updater | admind, INIT (`gem off`) |
| `/var/db/gem/BOOTLOG` | machine | INIT | `tools/mkdisk.py` (a USB stick's image) |
| `/var/db/gem/first-person` | machine, once | INIT | whoever makes the disk |
| `/var/db/gem/localtime` | machine | everything (through `/etc/localtime`) | admind (`TIMEZONE`) |
| `/var/db/gem/printers/PRINTERS.INF` | machine | libvdi, the print dialog, PRINTD.PRG | admind, libvdi, PRINTD.PRG |
| `/var/db/update/state` | machine | the updater | the updater |
| `/etc/passwd`, `/etc/group`, `/etc/shadow` | machine | everything | the account tool |
| `/etc/hostname`, `/etc/hosts`, `/etc/shells`, `/etc/profile` | machine | INIT, the C library, bash | sealed |
| `/etc/resolv.conf` | machine | the C library | INIT, dhcpcd |
| `/etc/fonts/conf.d/61-gemx.conf` | machine | fontconfig | sealed |
| `/System/share/ssh/sshd_config` | machine | sshd | sealed |
| `/System/GEM/share/vdi/ASSIGN.SYS` | machine | GEMVDI.PRG | sealed |
| `/System/GEM/share/themes/*.theme`, `current` | machine | libtheme | sealed |
| `~/.config/gemx/THEME.INF` | person | libtheme (GEM.PRG, libaes, AESXCL, the Desktop, GTK) | the Desktop (Appearance) |
| `~/.config/gemx/LANG.INF` | person | GEM.PRG, the Desktop | the Desktop (Locale, Keyboard) |
| `~/.config/gemx/INPUT.INF` | person | GEM.PRG, the Console, GTK | the Desktop |
| `~/.config/gemx/SCREEN.INF` | person | GEM.PRG | the Desktop (Screen) |
| `~/.config/gemx/SOUND.INF` | person | GEM.PRG | GEM.PRG (the menu bar's volume) |
| `~/.config/gemx/WEB.INF` | person | `openurl` | the Desktop |
| `~/.config/gemx/DESKTOP.INF` | person | the Desktop | the Desktop |
| `~/.config/gemx/GEM.CFG` | person | libaes | libaes (programs' property calls) |
| `~/.config/gemx/NVRAM` | person | libtos | libtos (`NVMaccess`) |
| `~/.config/gemx/NOTEPAD.ENC` | person | Notepad | Notepad |
| `~/.config/gemx/pim/KIND.inf` | person | libpim, `pimsync` | libpim (Calendar, Contacts, Reminders, `pimsync account`) |
| `~/.config/gemx/keys/*.PEM` | person | appinst, the Desktop | the person |
| `~/.cache/gemx/floppy/A.INF` | person | the Desktop | the Desktop |
| `~/.config/hatari/hatari.cfg` | person | Hatari | Hatari |
| `~/Atari/ASSIGN.SYS` | person | GEM68 | the person |
| `~/.ssh/authorized_keys` | person | sshd | the account tool (`account key`) |
| `NAME.axf/NAME.INF` | bundle | appinst, the Desktop, GEM.PRG, the sandbox, libtos | the bundle's maker (`tools/mkaxf.py`) |

`/etc` is `/System/Settings`, an overlay: a file there comes from the slot until an admin's change puts a copy
on Data (`/var/Settings`). Every file on the machine's side that a person may change is written through admind
(see the chapter *System programs and commands*), which asks for an admin's name and password.

## The machine's settings

### /etc/network.inf

The machine's name and network. INIT reads it once, at the start; a change takes effect at the next start
(the name also at once, for programs started after the change). The slot's default holds `address = dhcp` and
`ssh = off`.

| Key | Values | Default | Effect |
|---|---|---|---|
| `name` | a host name | `/etc/hostname`, else `gemx` | the machine's name (`sethostname`) |
| `address` | `dhcp`, or `A.B.C.D/N` | `dhcp` | `dhcp`: dhcpcd on every interface. A fixed address: set on the first wired interface (by name), with no DHCP there |
| `router` | `A.B.C.D` | none | with a fixed address: the default route |
| `dns` | addresses, separated by blanks or commas | none | with a fixed address: written into `/etc/resolv.conf` as `nameserver` lines |
| `wifi` | a network's name (SSID) | none | wpa_supplicant on each wireless interface (up to three) |
| `wifi_key` | the network's password, 8 to 63 characters; empty for an open network | none | WPA-PSK, WPA-PSK-SHA256 or SAE, with management frame protection |
| `ssh` | `on`, `off` | `off` | `on`: the firewall lets TCP port 22 in, and INIT starts sshd |

A name or password holding `"` or `\` is refused. INIT writes the Wi-Fi settings into
`/run/wpa_supplicant.conf` (mode 0600) at each start; its control socket in `/run/wpa_supplicant` is group
`wheel`'s. With a fixed address and Wi-Fi, dhcpcd runs on the radios only and leaves `/etc/resolv.conf` alone.

```ini
; a fixed address on the wired interface, SSH on
name = studio
address = 192.168.1.20/24
router = 192.168.1.1
dns = 192.168.1.1 9.9.9.9
ssh = on
```

### /etc/modules.inf

Kernel modules no device asks for (for example simulated radios). Not on the slot; an admin writes it through
admind (`WRITE MODULES.INF`).

| Key | Values | Default | Effect |
|---|---|---|---|
| `modules` | module names, separated by blanks or commas | none | INIT loads each (and what it depends on) at the start |

### /var/db/gem/LOGIN.INF

| Key | Values | Default | Effect |
|---|---|---|---|
| `autologin` | a person's account name | none | sessiond starts that person's session without the login form, once per machine start; after a log out the form shows |

### /var/db/gem/DEVELOPER.INF

| Key | Values | Default | Effect |
|---|---|---|---|
| `own_keys` | `yes`, `on`, `1`; anything else is no | no | the public keys in `/var/db/gem/keys` are trusted for system updates as well as `/System/GEM/share/keys` |

### Flag files in /var/db/gem

Only the presence of these files counts; their contents are ignored.

| File | Effect |
|---|---|
| `GEM.OFF` | INIT starts no sessiond: the display and `/run/gem` go to the first person (uid from 1000), who starts GEM.PRG themselves. The updater then confirms a trial slot at once. `/System/libexec/init gem on` (root or an admin) removes it, `gem off` makes it |
| `BOOTLOG` | INIT copies its state (its log, the kernel's log, modules, network, DRM and sound devices, `/var/log/*.log`) to `EFI/GEMX/BOOTLOG.TXT` on the ESP during the start, for a machine with no serial line |

### /var/db/gem/first-person

A headless install's first account. INIT reads it at the start, makes the account with
`/System/libexec/account` and deletes the file. It must be root's, mode 0600.

| Key | Values | Default | Effect |
|---|---|---|---|
| `name` | an account name | none (the file is ignored) | the account made |
| `admin` | `yes`, `no` | `no` | `yes`: the account is in `wheel` |
| `key` | an SSH public key line | none | added to `~/.ssh/authorized_keys` |
| `password` | the password | none (keys only) | the account's password |

### /etc/localtime and the time zone

`/etc/localtime` is a link on the slot to `/var/db/gem/localtime`, which admind's `TIMEZONE` request makes a
link to `/System/share/zoneinfo/NAME` (for example `Europe/Athens`). With no `localtime` on Data the machine's
time is UTC.

### /var/db/gem/printers/PRINTERS.INF

The machine's printers. libvdi reads it for the printer devices 21 to 30 and the print dialog; Settings'
Printers page writes it through admind (`WRITE PRINTERS.INF`), and `PRINTD.PRG /ADD` adds a printer (admind's
`PRINTER` request). The folder is group `wheel`'s and writable by it. Entries before the first section are the
defaults; each `[name]` section is a printer.

| Key | Where | Values | Meaning |
|---|---|---|---|
| `default` | defaults | a printer's section name | the default printer (device 21); none: Print to PDF |
| `printer` | defaults | a name | the printer last chosen |
| `paper` | defaults | a paper name | the paper last chosen |
| `orientation` | defaults | `portrait`, `landscape` | |
| `dpi` | defaults | a number | the resolution last chosen |
| `color` | defaults | `1`, `0` | colour or black and white |
| `sides` | defaults | a number | one- or two-sided |
| `copies` | defaults | a number | default 1 |
| `uri` | printer | an IPP address | where jobs go |
| `make` | printer | text | the printer's make and model |
| `pdl` | printer | a document format | what the printer takes |
| `dpi` | printer | up to three numbers | its resolutions |
| `color` | printer | `1`, `0` | it prints in colour |
| `duplex` | printer | `1`, `0` | it prints on both sides |
| `raw_text` | printer | `1` | it takes plain text |
| `media` | printer | paper names | its papers |
| `media_default` | printer | a paper name | its default paper |

### /var/db/update/state

The updater's record of a trial. Not for editing.

| Key | Meaning |
|---|---|
| `trial` | the slot on trial |
| `from` | the slot the trial started from |
| `version` | the version on trial |
| `failed` | a slot whose trial failed, until a new system is written into it |

### Accounts: /etc/passwd, /etc/group, /etc/shadow

Linux's own formats. Only `/System/libexec/account` writes them (for INIT's first person and for admind), each
file whole under the lock `/run/account.lock`; the changes live on Data. A person gets the next uid from 1000
(at most 29999), a group of their own, the home `/home/NAME` and the shell `/System/bin/bash`; an admin is
also in `wheel`. The slot's defaults:

| Account | uid | Home | Shell | Purpose |
|---|---|---|---|---|
| `root` | 0 | `/var/root` | `/System/bin/bash` | the admin; no password, no SSH login |
| `_dhcpcd` | 90 | `/var/chroot/dhcpcd` | `/System/bin/false` | dhcpcd's |
| `_gem` | 92 | `/var/empty` | `/System/bin/false` | the login form's |
| `nobody` | 65534 | `/var/empty` | `/System/bin/false` | |

| Group | gid | Group | gid |
|---|---|---|---|
| `root` | 0 | `input` | 97 |
| `tty` | 5 | `_dhcpcd` | 90 |
| `wheel` | 10 | `_gem` | 92 |
| `kvm` | 24 | `users` | 100 |
| `video` | 44 | `nobody` | 65534 |
| `audio` | 63 | | |

### Other files in /etc from GemX

| File | Contents |
|---|---|
| `/etc/hostname` | `gemx`: the name when `network.inf` names none |
| `/etc/hosts` | `localhost` for 127.0.0.1 and ::1 |
| `/etc/shells` | `/System/bin/bash`, `/bin/bash`, `/bin/sh` |
| `/etc/profile` | for login shells: `PATH=/System/bin:/System/GEM/bin`, `umask 022`, bash's prompt |
| `/etc/resolv.conf` | name servers: written by INIT from `network.inf`'s `dns` with a fixed address, else by dhcpcd |
| `/etc/fonts/conf.d/61-gemx.conf` | fontconfig's generic families: serif, sans-serif, cursive and fantasy to Noto Sans, monospace to Fira Code |

fontconfig is built with `/System/Fonts` as its only font folder and `/var/cache/fontconfig` as its cache. A
document asking for Times New Roman, Arial, Courier New or Arial Narrow gets the matching Liberation font
through fontconfig's own `30-metric-aliases.conf`.

## SSH and the firewall

### sshd

sshd reads `/System/share/ssh/sshd_config` (OpenSSH's `/usr/share/ssh`, moved there by
`recipes/openssh/confd.patch`). Its first line includes `/etc/ssh/sshd_config.d/*.conf`, so a file there, on
Data, overrides the sealed values: sshd takes the first value it reads.

| Setting | Value |
|---|---|
| `HostKey` | `/var/db/ssh/ssh_host_ed25519_key` (made by INIT at the first start with SSH on) |
| `PermitRootLogin` | `no` |
| `PubkeyAuthentication` | `yes`; keys from `~/.ssh/authorized_keys` |
| `PasswordAuthentication`, `KbdInteractiveAuthentication`, `PermitEmptyPasswords` | `no` |
| `AllowTcpForwarding` | `local` (a VNC viewer reaches VNCSRV.PRG through `ssh -L 5900:localhost:5900`) |
| `AllowStreamLocalForwarding`, `AllowAgentForwarding`, `X11Forwarding`, `PermitUserEnvironment` | `no` |
| `LoginGraceTime`, `MaxAuthTries` | 30, 3 |
| `Subsystem sftp` | `/System/libexec/sftp-server` |
| `SetEnv` | `PATH=/System/bin:/System/GEM/bin` |

### The firewall

The firewall has no file: INIT loads its nftables rules (`init/init.c`, `firewall()`) before any server
starts, as table `inet gemx`. Its one setting is `network.inf`'s `ssh`.

| Chain | Policy | Accepted |
|---|---|---|
| `input` | drop | the loopback; replies (`established,related`); ICMP and ICMPv6; UDP 68 (DHCP) and 546 (DHCPv6); TCP 22 when `ssh = on`. Invalid packets dropped |
| `forward` | drop | nothing |
| `output` | accept | everything |

## A person's settings: ~/.config/gemx

GEM's per-person settings live in `~/.config/gemx`, made (0755) by the first program that writes there. A
sandboxed bundle may read this folder.

### THEME.INF

The appearance. libtheme (`gem/lib/theme/theme.c`) chooses the theme from, in order: the environment
variable `OT_THEME`; this file; `/System/GEM/share/themes/current` (same keys; the slot ships none); the
default, `tos4`. `OT_SCHEME` and `OT_ACCENT` apply over whichever was chosen.

| Key | Values | Default | Meaning |
|---|---|---|---|
| `theme` | a theme's file name without `.theme` (`tos4`, `platinum`), or a path | `tos4` | the theme |
| `scheme` | `light`, `dark` | the theme's own | the theme's light or dark variant, when it has one |
| `accent` | a colour's name or `#rrggbb` | the theme's own | the accent colour |
| `font` | a Pango font name, `Noto Sans 11` | GTK's default | GTK programs' text font |
| `desktop` | `#rrggbb` | the theme's | the desktop's colour |
| `desktop-text` | `#rrggbb` | the theme's | the desktop icons' labels |

A change is sent to every program (`AP_THEME`).

### LANG.INF

The language, region, keyboards and character sets (the Desktop's Locale and Keyboard pages).

| Key | Values | Meaning |
|---|---|---|
| `locale` | a locale name, `el_GR` | GEM.PRG sets `LANG` to it plus `.UTF-8` for every program it starts, and removes `LC_ALL`, `LC_MESSAGES` and `LANGUAGE`; no file: INIT's `LANG` stays |
| `language` | a language code, up to 3 letters | the language chosen |
| `keyboards` | layout names | the person's layouts, offered in the menu bar |
| `keyboard` | a layout name, up to 8 characters | the layout in force (a `.KBD` file in `/System/GEM/share/keymaps`) |
| `codepage` | a number | GemX's PC code page chosen |
| `ataricp` | two characters | the Atari character set chosen |
| `country` | a number | kept, not used |

### INPUT.INF

| Key | Values | Default | Meaning |
|---|---|---|---|
| `dclick` | 0 to 4 | 3 | the double-click speed (`evnt_dclick`); GTK's double-click time is 150 + (4 - speed) * 80 ms |
| `blink` | `yes`, `no` | `yes` | the text cursor blinks (the Console, GTK) |

A change is sent to every program (`AP_INPUT`).

### SCREEN.INF

| Key | Values | Default | Meaning |
|---|---|---|---|
| `mode` | `WxH`, `1920x1080` | the output's preferred mode | the display mode at GEM's next start, if the output has it; never below 800x600. The environment variable `GEM_MODE` wins over it |

### SOUND.INF

Written by GEM.PRG whenever the menu bar's volume or mute changes; read when GEM.PRG starts.

| Key | Values | Default | Meaning |
|---|---|---|---|
| `volume` | 0 to 100 | the card's level | the master volume |
| `mute` | `0`, `1` | `0` | muted |

### WEB.INF

| Key | Values | Default | Meaning |
|---|---|---|---|
| `browser` | `netsurfwpe`, `netsurf` | NetsurfWPE where installed, else NetSurf | the browser `openurl` starts for web links |

### DESKTOP.INF

The Desktop's own file, in the Atari Desktop's format (lines end in CR LF; a field ends with `@`). It keeps the
desktop's icons, the installed applications and the preferences. Save desktop writes it; Read .INF file reads
another, a real ST's too. Lines the Desktop does not use (`#Q`, `#W`, `#K`, `#L` ...) are kept as read.

| Line | Meaning |
|---|---|
| `#R 02` | the file's revision |
| `#E b0 b1 b2 b3 b4` | the preferences, five hex bytes (below) |
| `#M x y icon icon L label@ path@` | a volume's icon at grid cell x, y |
| `#T ...` | the Trash |
| `#O ...` | the printer |
| `#X ...`, `#V ...` | a shortcut to a file, to a folder |
| `#G`, `#Y`, `#F`, `#P` `icon icon program@ types@ flags args@` | an installed application: GEM, GEM taking arguments, TOS, TOS taking arguments; flags bit 0 starts it in its own folder, bit 1 gives a document's full path, then its function key |
| `#I`, `#N`, `#D` `icon icon @ mask@` | the icon for programs, documents and folders that match a mask |
| `#Z 01 program@` | the program started when the Desktop starts |
| `DOCK=program` | an application kept in the dock, one line each, in order |
| `DOCKSET=1` | the first start's dock has been set |

The `#E` bytes: byte 0 holds text view (0x80), the sort key (bits 5-6), confirm deletes (0x10), confirm copies
(0x08) and the double-click speed (bits 0-2); byte 1 has 0x10 clear when replacing files is confirmed; bytes 2
and 3 are kept as read; byte 4 holds No sort (0x80), start applications in the top window's folder (0x40),
give full paths (0x20) and not Size to fit (0x10).

With no desktop icons in the file, the Desktop makes its own: the volumes (GemX, Home, Applications, Atari
C: and each `/Media` volume) along the top, the Trash at the foot. It also adds a `#G` line, at each start, for
each bundle in `/Applications` whose `NAME.INF` names document types.

### GEM.CFG

FreeGEM's program properties, read and written by libaes's property calls (`gem/lib/aes/aesx.c`).

| Line | Meaning |
|---|---|
| `program.section=value` | a property a program set |
| `shell=` | the shell's name |

### Other files in ~/.config/gemx

| File | Format | Meaning |
|---|---|---|
| `NVRAM` | 50 bytes and their checksum | the TT's and Falcon's NVRAM, for `NVMaccess` (libtos) |
| `NOTEPAD.ENC` | lines `ID<tab>path`, the newest first | the character set Notepad remembers for each file |
| `pim/KIND.inf` (`calendar.inf`, `contacts.inf`, `reminders.inf`), mode 0600 | `url`, `user`, `password` | a CalDAV or CardDAV account: the server's address, the user and an app-specific password. `$XDG_CONFIG_HOME/gemx/pim` when that is set. Reminders use the calendar's account when they have none |
| `keys/*.PEM` | public keys (PEM) | keys the person trusts for signed bundles, besides `/System/GEM/share/keys` |

### Other per-person files

| File | Meaning |
|---|---|
| `~/.cache/gemx/floppy/A.INF` | the floppy image in drive A: (an unpacked `.MSA`): its geometry and time on the first line, the `.MSA`'s path, the unpacked file's path |
| `~/.config/hatari/hatari.cfg` | Hatari's own settings (machine, TOS, sound, keys), used by ATARIRUN.PRG |
| `~/Atari/ASSIGN.SYS` | for Atari programs: if present, GEM68 reads its `PATH` and the font files it names (GDOS fonts); nothing is written |
| `~/.ssh/authorized_keys` | the person's SSH keys; `account key NAME` adds one |

## GEM's system files

### ASSIGN.SYS

`/System/GEM/share/vdi/ASSIGN.SYS`, read by GEMVDI.PRG (or the file `GEMVDI /A:file` names), which puts what it
says in shared memory for every program's VDI. A `;` starts a comment.

| Line | Meaning |
|---|---|
| `PATH = /System/Fonts/` | the folders `vst_load_fonts` reads, `;` between them |
| `MODE = WxH` | the size of a screen shown nowhere |
| `01 SCREEN` | device 1, the display (libvdi's own driver) |
| `21 PRINTER` | devices 21 to 30, the printers (libvdi's own) |
| `31 META.SLB` | device 31, GEM metafiles: a driver library in the file's folder (`libmeta.so`) |

### Theme files

`/System/GEM/share/themes/NAME.theme`: `key = value` lines with `#` comments; every key has a compiled-in
default. The keys (`gem/lib/theme/theme.c`'s `color_names` and `metric_names`):

| Key | Meaning |
|---|---|
| `label` | the theme's name in the settings |
| `scheme` | `light` or `dark`: what this file is |
| `variant.dark`, `variant.light` | the theme's other variant, a file beside it |
| `accent` | its accent colour |
| `icons` | the Desktop's icon set |
| `gtk-theme` | the GTK theme it pairs with (in `/System/share/themes`) |
| `font.ui`, `font.mono`, `font.hinting`, `font.antialias` | the fonts: family, style words, points at 96 dpi |
| `color.NAME` | a colour: `#rrggbb`, `accent`, `mix(a, b, f)` or `alpha(a, f)` |
| `metric.NAME` | a size or a style number |

## Application bundles: NAME.INF

Each bundle `NAME.axf` holds `NAME.INF` (the file name's case does not matter). It has no sections.
`tools/mkaxf.py` writes it.

| Key | Values | Default | Read by | Meaning |
|---|---|---|---|---|
| `id` | reverse domain name, `org.gemx.notepad` | none | appinst | the bundle's identity |
| `name` | text | the bundle's NAME | the Desktop, the dock | the name shown |
| `name.LL` | text | `name` | the Desktop, the dock | the name in language LL (`name.el`, `name.de`) |
| `version` | `1.2.10` | none | appinst | compared number by number |
| `icon` | a file in `RESOURCE/`, an `.ICO` | the kind's icon | the Desktop | the bundle's picture |
| `types` | patterns, `*.TXT,*.MD` | none | the Desktop | the documents it opens |
| `kind` | `gem`, `console`, `accessory` | `gem` | appinst, the Desktop, GEM.PRG | `console`: it runs in a Console window; `accessory`: GEM.PRG starts it as a desk accessory. Any other value refuses the install |
| `min_os` | a GemX version | none | appinst | the install is refused on an older system |
| `rights` | `none`, or a comma list of `files.user`, `files.media`, `net.client`, `net.server`, `gpu` | no line: no sandbox | libtos's Pexec, `/System/libexec/sandbox` | with the line, the program runs in the sandbox with these rights |

```ini
# My Editor, a GemX application bundle
id = org.example.myeditor
name = My Editor
name.de = Mein Editor
version = 1.0
icon = MYEDIT.ICO
types = *.TXT,*.MD
kind = gem
rights = files.user
```

## The Developer component

| File | Contents |
|---|---|
| `/System/bin/x86_64-unknown-linux-musl.cfg` | clang's defaults for GemX: `-Wl,--dynamic-linker=/System/lib/ld-musl-x86_64.so.1`, `-isystem /System/GEM/include`, `-L/System/GEM/lib` (the architecture's triple and loader on others) |
