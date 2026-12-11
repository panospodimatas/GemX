# The file system

This chapter lists where everything lives on a GemX disk: the partitions, the folders at the root, the sealed
system in `/System`, the writable Data partition behind `/var`, a person's home folder and the names a TOS
program sees. The layout is decision D26 in `doc/plan.html`; case folding is D27. The folders are made by
`tools/mkdisk.py` (the slot), `tools/userland.py` (what goes into it), `init/init.c` (Data's folders, the
mounts and the overlays) and `init/account.c` (a person's home). Where this chapter and the plan differ, this
chapter follows the code.

## The disk

A GemX disk is a GPT disk with five partitions, in this order. INIT and the updater find them by their GPT
names (`PARTLABEL`), never by number.

| GPT name | Partition type | File system | Mounted at | What it holds |
|---|---|---|---|---|
| `EFI` | EFI system partition | FAT, label `EFI` | not mounted; `/run/esp` only while INIT or the updater writes to it | GemX's boot program, the two slots' kernels, the boot picture |
| `GemX-A` | Linux file system | ext4 with case folding, no journal, read-only, under dm-verity | `/` when slot A runs | the system (slot A) |
| `GemX-B` | Linux file system | the same as `GemX-A` | `/` when slot B runs | the system (slot B), written by updates |
| `GemX-Swap` | Linux swap | swap inside dm-crypt (`aes-xts-plain64`, a random key made at each start and never stored) | swap | memory paged out |
| `GemX-Data` | Linux file system | ext4 with case folding and a journal, label `GemX-Data` | `/var` (`nosuid,nodev,noatime`), after `e2fsck -p` | everything that changes: homes, installed applications, settings, logs |

The slot image is formatted with 4096-byte blocks, `utf8` case folding, files owned by root, and fixed file
times, so the same tree always gives the same dm-verity root hash. Its hash tree is stored after the file
system in the same partition. The running slot's dm-verity table is part of that slot's kernel command line
(`dm-mod.create=`), and the device appears as `/dev/dm-0` (see the chapter *The kernel*).

Sizes are not fixed. `tools/mkdisk.py` makes each slot partition the slot image plus a quarter plus 8 MB (an
update may grow), the ESP a multiple of 64 MB (at least 64 MB; 128 MB on arm64), and gives swap and Data the
sizes of the disk it is making: 64 MB swap and 128 MB Data for the QEMU test disks (`base0`, `dev0`), 512 MB
swap and 1024 MB Data for a USB stick (`mac0`). An installer that sizes the partitions for a machine is
planned.

## The EFI system partition

The ESP holds no system files beyond what the firmware starts. `tools/mkdisk.py` writes it, and
`init/update.c` keeps it current after an update.

| File | What it is |
|---|---|
| `EFI/BOOT/BOOTX64.EFI` | GemX's boot program (`boot/gemxboot.c`) on the firmware's fallback path; `BOOTAA64.EFI` on arm64 |
| `EFI/BOOT/KERNEL.EFI` | the confirmed slot's kernel, which the fallback boot program starts |
| `EFI/GEMX/A.EFI`, `EFI/GEMX/B.EFI` | the boot program again, started by the firmware's boot entries `Boot0A00` ("GemX A") and `Boot0B00` ("GemX B") |
| `EFI/GEMX/KERNELA.EFI`, `EFI/GEMX/KERNELB.EFI` | each slot's signed kernel, its slot's root hash built into its command line; the file an update writes |
| `EFI/GEMX/BOOT.IMG` | the boot picture the boot program shows (from `/System/share/boot/boot.img`) |
| `EFI/GEMX/BOOTLOG` | a flag file: when present, INIT writes its boot log to the ESP from its very start |
| `EFI/GEMX/BOOTLOG.TXT` | INIT's boot log, written when the flag above or `/var/db/gem/BOOTLOG` is present |

On the 32-bit Raspberry Pi the partition holds the Pi's firmware, `config.txt`, the device trees,
`KERNELA.IMG`, `KERNELB.IMG` and `BOOT.IMG` at its top instead.

## The root folder

A slot's root holds four visible names: a Desktop window on the system's disk shows only these four
(`gem/desktop/deskwin.c`), while a shell's `ls /` shows all thirteen.

| Name | Kind | Mount options | Writable by | What it is |
|---|---|---|---|---|
| `Applications` | overlay | `nosuid,nodev` | admind (the installer) only | every GEM application: the system's bundles and the installed ones in one folder |
| `System` | the slot | read-only | nobody | the sealed system |
| `home` | bind mount of `/var/home` | `nosuid,nodev` | each person, their own folder | the people's home folders |
| `Media` | tmpfs with case folding | `nosuid,nodev,noexec`, mode 0755 | mediad | one folder per mounted removable volume |
| `bin` | link to `System/bin` | | | for `#!/bin/sh` scripts |
| `usr` | link to `System` | | | for `#!/usr/bin/env` and programs built with `--prefix=/usr` |
| `etc` | link to `System/Settings` | | | for programs that open `/etc/passwd`, `/etc/resolv.conf` and the like by name |
| `dev` | devtmpfs | `nosuid,noexec` | the kernel | device nodes; `/dev/pts` (devpts) and `/dev/shm` (tmpfs, 1777) inside |
| `proc` | proc | `nosuid,nodev,noexec`, `hidepid=invisible` | the kernel | processes; other people's processes are invisible |
| `sys` | sysfs | `nosuid,nodev,noexec` | the kernel | devices, with securityfs at `/sys/kernel/security` |
| `run` | tmpfs | `nosuid,nodev`, mode 0755 | root, and the folders below | sockets and state that live until the next start |
| `tmp` | tmpfs with case folding | `nosuid,nodev`, mode 1777 | everyone | temporary files |
| `var` | the Data partition | `nosuid,nodev,noatime` | root, and the folders below | everything that changes |

There is no `/lib`, `/sbin`, `/boot`, `/root`, `/opt`, `/srv`, `/mnt` or `/usr/local`. The admin's home is
`/var/root`. The slot has no `lost+found`; Data keeps its own.

## /System

`/System` is the slot: read-only, checked block by block by dm-verity, written only by the updater into the
other slot. `tools/userland.py` maps every package's install tree into it: `usr/bin`, `usr/sbin`, `bin` and
`sbin` into `/System/bin`; `usr/lib` and `lib` into `/System/lib`; `usr/libexec` into `/System/libexec`;
`usr/share` into `/System/share`; `etc` into `/System/Settings`. Headers, static archives, pkg-config and
CMake files, manuals and documentation are left out (the Developer component adds the headers).

| Folder | What it holds |
|---|---|
| `/System/bin` | the system's programs: Chimera's BSD-derived tools, bash, OpenSSH, nftables and the rest of `tools/userland.list`; `appinst`, `pimsync`, `netsurf-wpe`, Turbo Vision's `tvdemo`, `tvedit` and `tvhello`; `poweroff` and `reboot` (links to INIT); with the Developer component clang, lld, make and their links |
| `/System/lib` | musl (`libc.so`, the loader `ld-musl-x86_64.so.1`), libc++ and every shared library of the packages |
| `/System/lib/wpe-platform-2.0/modules` | WPE's GEM platform, `libwpe-platform-gemx.so` |
| `/System/libexec` | GemX's daemons and helpers: `init`, `account`, `sessiond`, `admind`, `mediad`, `update`, `sandbox`, `bootscreen`; packages' helpers such as `sftp-server` |
| `/System/Settings` | the sealed defaults of `/etc` (the lower half of the Settings overlay) |
| `/System/Fonts` | every font: the VDI's, fontconfig's and GTK's; fontconfig's only font folder |
| `/System/share` | shared data: `locale`, `zoneinfo`, `themes` (GTK's), `icons`, `applications`, `boot`, `ssh`, `netsurf`, `tvision`, `glib-2.0` and the packages' own |
| `/System/include` | the SDK's headers (Developer component); exact names, no case folding |
| `/System/Drivers` | user-space drivers and driver data: Mesa's drivers, VA-API drivers, printer filters |
| `/System/Drivers/Firmware` | linux-firmware, with its licences; exact names; the kernel's firmware folder |
| `/System/Drivers/DeviceTrees` | arm64 only: every board's device tree, in its vendor's folder; exact names |
| `/System/Modules` | every kernel module (`.ko.zst`: signed, zstd-compressed), with `modules.alias` and `modules.dep`, which INIT reads |
| `/System/GEM` | GEM's own parts (next section) |

Selected files in `/System/share`:

| Path | What it is |
|---|---|
| `/System/share/boot/boot.img` | the boot screen's picture, as `bootscreen` and the boot program read it |
| `/System/share/boot/GEMXBOOT.EFI` | the boot program the updater copies to the ESP (UEFI machines) |
| `/System/share/ssh/sshd_config`, `ssh_config`, `moduli` | OpenSSH's sealed configuration (OpenSSH looks in `/usr/share/ssh`, which is this folder) |
| `/System/share/applications/gemx-web.desktop`, `mimeapps.list` | GIO's handler that sends web links to `openurl` |
| `/System/share/locale` | translations (`.mo`), the AES's and the Desktop's among them |
| `/System/share/zoneinfo` | the time zones `/etc/localtime` points into |
| `/System/share/themes` | the GTK themes that pair with the GEM themes |
| `/System/share/skel` | copied into a new home folder, if it exists |

## /System/GEM

| Folder | What it holds |
|---|---|
| `/System/GEM/Applications` | the system's application bundles (`NAME.axf`): the lower half of `/Applications` |
| `/System/GEM/bin` | `EmuCon`, the TOS command line |
| `/System/GEM/lib` | GEM's and TOS's libraries: `libtos.so.0`, `libaes.so.0`, `libvdi.so.0`, `libgem.so.0`, `libcflib.so.0`, `libwindom.so.0`, `libflydial.so.0`, `libgraphics.so.0`, `libdsp56k.so.0`, `libaesxcl.so.0`, `libpim.so.0`; the second folder the loader searches |
| `/System/GEM/libexec` | GEM's programs that are not applications: `GEM.PRG`, `GEMVDI.PRG`, `LOGIN.PRG`, `GEM68.PRG`, `ATARIRUN.PRG`, `PRINTD.PRG`, `VNCSRV.PRG`, `openurl` and the Desktop's bundle `Desktop.axf` |
| `/System/GEM/include` | the GEM SDK's headers (Developer component) |
| `/System/GEM/share/accessories` | the desk accessories GEM.PRG starts (`CALC.PRG`) |
| `/System/GEM/share/keymaps` | the keyboard layouts, one `.KBD` file each (US is built in) |
| `/System/GEM/share/themes` | the appearance themes (`tos4.theme`, `platinum.theme`) and the machine's choice, `current` |
| `/System/GEM/share/vdi` | `ASSIGN.SYS` and the VDI's drivers (`libmeta.so`, the metafile driver) |
| `/System/GEM/share/keys` | the public keys the system trusts (`GEMX.PEM`): for updates and signed bundles |
| `/System/GEM/share/SystemVersion` | the system's version, one line; the updater compares against it |

## /var: the Data partition

INIT mounts Data on `/var` and makes any of these folders that are missing (it never removes one), so an older
Data works with a newer system.

| Folder | Mode | What it holds |
|---|---|---|
| `/var/home` | 0755 | the home folders, seen as `/home` |
| `/var/Applications` | 0755 | installed applications: the upper half of `/Applications` |
| `/var/Settings` | 0755 | an admin's changes to `/etc`: the upper half of `/System/Settings`; emptying it is a factory reset |
| `/var/.overlay/Applications`, `/var/.overlay/Settings` | 0700 | overlayfs's work folders |
| `/var/db` | 0755 | the machine's state |
| `/var/db/gem` | 0755 | GEM's machine-wide settings: `LOGIN.INF`, `DEVELOPER.INF`, `GEM.OFF`, `BOOTLOG`, `first-person`, `localtime` |
| `/var/db/gem/printers` | 2775, group `wheel` | `PRINTERS.INF`, the machine's printers |
| `/var/db/gem/keys` | | an admin's own trusted keys (used only with `own_keys = yes` in `DEVELOPER.INF`) |
| `/var/db/ssh` | 0755 | sshd's host key, made at the first start with SSH on |
| `/var/db/update` | | the updater's `state` file |
| `/var/log` | 0755 | each server's output (`NAME.log`), `gem.log`, `update.log`, `kernel.log` |
| `/var/cache` | 0755 | caches (fontconfig's in `/var/cache/fontconfig`) |
| `/var/spool/gem` | 0700, the person at the screen's | print jobs |
| `/var/tmp` | 1777 | temporary files that survive a restart; admind's work folder `/var/tmp/admind` |
| `/var/root` | 0700 | root's home |
| `/var/empty` | 0755 | an empty home for system accounts |
| `/var/chroot/ssh`, `/var/chroot/dhcpcd` | 0755 | the servers' empty roots |
| `/var/lib/dhcpcd` | 0755 | dhcpcd's leases |

## The overlays

INIT mounts the two overlays once Data is up. People and programs see one folder each.

| Mount point | Lower (sealed) | Upper (Data) | Work folder | Options |
|---|---|---|---|---|
| `/Applications` | `/System/GEM/Applications` | `/var/Applications` | `/var/.overlay/Applications` | `nosuid,nodev` |
| `/System/Settings` (`/etc`) | `/System/Settings` | `/var/Settings` | `/var/.overlay/Settings` | `nosuid,nodev,noexec` |

Only admind writes to either. The installer refuses to remove a system application, and an update brings new
defaults without touching an admin's changes.

## /run

`/run` is a tmpfs made at each start.

| Path | Owner | What it is |
|---|---|---|
| `/run/init.ctl` | INIT | INIT's control socket (`status`, `poweroff`, `reboot`, `settime`, `gem on|off`) |
| `/run/admin.sock` | admind | admins' requests |
| `/run/session.sock` | sessiond | the login form's requests; group `_gem`, mode 0660 |
| `/run/mediad.sock` | mediad | the Desktop's `eject` and `floppy` requests |
| `/run/gem` | the person at the screen, 0700 | GEM.PRG's socket (`/run/gem/socket`) |
| `/run/pipe` | everyone, 1777 | the FIFOs behind TOS's `PIPE:name` |
| `/run/esp` | root, 0700 | the ESP's mount point while it is written |
| `/run/wpa_supplicant.conf`, `/run/wpa_supplicant` | root; control socket group `wheel` | Wi-Fi, made from `network.inf` at each start |
| `/run/account.lock` | root | the account tool's lock |

## A person's home folder

`account add NAME` (`init/account.c`) makes `/home/NAME`, owned by the person, with bash as their shell.

| Folder | Mode | What it is for |
|---|---|---|
| `~` | 0700 | the home folder itself |
| `Desktop`, `Documents`, `Downloads`, `Music`, `Pictures`, `Videos` | 0755 | the person's files |
| `Atari` | 0755 | GEM68's drive C: (made again by GEM68 and the Desktop if it is gone) |
| `Fonts` | 0755 | the person's own fonts, which the VDI adds after the system's |
| `Developer` | 0755 | the person's builds |
| `Developer/Exact` | 0755 | exact names, no case folding: for source trees whose names differ only in case |
| `.config` | 0700 | settings |

Then the contents of `/System/share/skel` are copied in. Programs make further folders as they need them:

| Path | Made by | What it holds |
|---|---|---|
| `~/.config/gemx` | libtheme, the Desktop, libaes | the person's GEM settings (see the chapter *Configuration files*) |
| `~/.config/gemx/keys` | the person | extra public keys trusted for signed bundles |
| `~/.config/gemx/pim` | libpim | calendar and contacts sync accounts |
| `~/.config/hatari` | ATARIRUN.PRG, Hatari | Hatari's own settings |
| `~/.local/share/NAME` | a program (`ot_appdata`), the sandbox | an application's data |
| `~/.cache/NAME` | the sandbox | an application's cache |
| `~/.local/share/gemx/clipboard` | GEM.PRG, GTK programs | the clipboard (the AES's scrap folder) |
| `~/.local/share/gemx/pim/calendar`, `contacts`, `reminders` | libpim | one `.ics` or `.vcf` file per item |
| `~/.local/share/Trash/files`, `info` | the Desktop, appinst | the Trash, as freedesktop.org lays it out |
| `~/.cache/gemx/floppy` | the Desktop | unpacked `.MSA` floppy images while in drive A: |
| `~/Documents/Notes` | Notes | one Markdown file per note |
| `~/.ssh/authorized_keys` | `account key` | the person's SSH keys |

## /Media

mediad mounts each file system of a removable disk at `/Media/NAME`, where NAME is the volume's label (FAT's,
ISO 9660's volume id, ext2/3/4's), else the device's name. Every such mount is `nosuid,nodev,noexec`; FAT,
exFAT and NTFS files belong to the person at the screen; a CD or DVD is mounted read-only. `/Media/A` is
GEM68's drive A: an Atari floppy image the Desktop puts in is mounted there as FAT on a loop device, and the
empty folder stays when no disk is in.

## Names a TOS program sees

A GemX program that calls GEMDOS through libtos (`lib/tos/path.c`) sees one drive, A:, which is `/`. A
leading `A:` is dropped, any other letter is refused with `EDRIVE`, and `\` becomes `/`. These named objects
stand for files:

| TOS name | File |
|---|---|
| `CON:` | `/dev/tty` |
| `AUX:` | `/dev/ttyS0` |
| `NUL:` | `/dev/null` |
| `RANDOM:` | `/dev/urandom` |
| `SHM:name` | `/dev/shm/name` |
| `PIPE:name` | `/run/pipe/name` |

An Atari program run by GEM68 (`gem/gem68/gemdos.c`) sees different drives:

| Drive | Folder | Notes |
|---|---|---|
| C: | `~/Atari` | always there; the program must be inside it; names come back upper case, 8.3 |
| A: | `/Media/A` | only while a floppy image is in |

GEM68 holds itself and everything it starts to C: with Landlock (`gem/gem68/drive68.c`): C: read, written and
run; the system read and run; GEM's socket and shared memory; `~/.config/gemx`; the printers. A link in C:
to anything else of the person's leads nowhere.

## Case and names

Names are case-insensitive and keep their case on every GemX volume: the slots and Data (ext4 case folding),
`/tmp` and `/Media` (tmpfs case folding) and the two overlays. Names are UTF-8, folded with the kernel's
Unicode tables in strict mode. Folding is a flag on each folder that new folders inherit. These folders keep
exact names instead:

| Folder | Why |
|---|---|
| `/System/include` | the Linux headers have names that differ only in case (`xt_MARK.h`, `xt_mark.h`) |
| `/System/Drivers/Firmware` | linux-firmware's names |
| `/System/Drivers/DeviceTrees` | the boards' device trees (arm64) |
| `~/Developer/Exact` | the person's source trees with case-only clashes |

`tools/mkdisk.py` refuses to write a slot in which two names in one folding folder fold to the same name.
On a volume that does not fold (an ext4 disk from another machine, a network share, `~/Developer/Exact`),
libtos falls back to a scan with Unicode simple case folding; when two names differ only in case, the exact
one wins, otherwise the call fails with `EACCDN`.

## Sealed, overlaid and writable

| Path | State | Changed by |
|---|---|---|
| `/System` (except `Settings`) | sealed (dm-verity) | an update, into the other slot |
| `/System/Settings`, `/etc` | overlay: sealed defaults + Data | admind |
| `/Applications` | overlay: sealed bundles + Data | admind (install, uninstall) |
| `/var` | Data | root and the servers |
| `/home/NAME` | Data | the person |
| `/tmp`, `/Media`, `/run`, `/dev/shm` | memory, gone at the next start | their owners |
