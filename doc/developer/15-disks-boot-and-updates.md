# Disks, boot and updates

A GemX machine boots from a GPT disk with two sealed system slots, an ESP holding GemX's boot program and one
kernel per slot, encrypted swap and a Data partition. `tools/mkdisk.py` writes such disks on the build host for
the gates; on a person's machine the installer on GemX's ISO writes the same layout. This chapter explains how
those disks are made, how the machine starts from one, how a signed update replaces the system, and how the ISO
is made. The programmer's view of the same layout -- what is read-only, where to keep data -- is in
[Sealed slots and the Data partition](#sealed-slots-and-the-data-partition).

## The disks mkdisk.py writes

```sh
py -I tools\mkdisk.py KIND [ARGS]
```

| Kind | Command | What it is | Written to |
|---|---|---|---|
| `boot0` | `mkdisk.py boot0 [MACHINE]` | the smallest test: an ESP with the kernel as `EFI\BOOT\BOOTX64.EFI` and an EROFS slot whose `/sbin/init` is `tests/boot/boot0init.c` | `out\boot0\disk.img` |
| `disk0` | `mkdisk.py disk0 [MACHINE]` | the full partition layout with a test INIT (`tests/boot/disk0init.c`): ext4 slots with case folding under dm-verity, swap, Data | `out\disk0\disk.img` |
| `base0` | `mkdisk.py base0 [MACHINE]` | the real system: the listed userland, INIT, modules and firmware, both slots, Data with SSH on and the gate's first person | `out\base0\disk.img` |
| `dev0` | `mkdisk.py dev0 [MACHINE]` | `base0` with the Developer component in the slots | `out\dev0\disk.img` |
| `mac0` | `mkdisk.py mac0` | `base0` for a USB stick on a real PC (the Mac mini 2014): GEM on with the gate person's session, the console on the screen, INIT's boot log on the ESP, 1024 MB Data, 512 MB swap | `out\mac0\disk.img` |
| `mac0 qemu` | `mkdisk.py mac0 qemu [CONSOLE]` | the same disk with the serial console (or CONSOLE, e.g. `tty0`) for QEMU | `out\mac0-qemu[-CONSOLE]\disk.img` |
| `update` | `mkdisk.py update OUT.UPD [MACHINE]` | a signed update file holding base0's slot as version 0.8.1 | OUT.UPD |

MACHINE defaults to the architecture's machine (`pc` on x86-64). Every PC disk has the same kernel, built from
`kernel/pc.config` with every driver (D8).

The `base0` family is built for testing: its Data partition already holds an admin called `gate` with an SSH key
(`out\base0\gate_key`, made with `ssh-keygen` on first use) and a test password from `tools/mkdisk.py`, and its
slots trust the gates' signing key. Never give such a disk to anyone as a system.

> A disk is rebuilt from nothing each time. `mkdisk.py` removes its work folder (`out\disk\KIND`) first, so do not
> keep anything there, and do not run it while a gate is using that disk.

## The partition layout

`write_gpt()` in `tools/mkdisk.py` writes a GPT with partitions aligned to 1 MiB, in this order:

| Partition label | Type | Contents | Size on base0 |
|---|---|---|---|
| `EFI` | EFI system partition | FAT16 (`tools/fat.py`): the boot program, the kernels, the boot picture | 64 MB (128 MB on arm64) |
| `GemX-A` | Linux file system | slot A: ext4 with case folding, read-only, with its dm-verity hash tree after the data | the slot image plus a quarter, plus 8 MB |
| `GemX-B` | Linux file system | slot B: the same image | the same |
| `GemX-Swap` | Linux swap | empty; INIT puts dm-crypt over it at each start | 64 MB |
| `GemX-Data` | Linux file system | ext4 with case folding and a journal, mounted at `/var` | 128 MB |

The slots get a quarter more room than the image needs because an update may be larger than the system it
replaces. The kernel and INIT find partitions by their labels (`PARTLABEL=GemX-A`), never by number. The layout is
D26 in `doc/plan.html`.

## The slot

A slot is made in four steps by `slot_image()` in `tools/mkdisk.py`.

1. `d26_tree()` makes the root folders (`/System/bin`, `/System/lib`, `/System/GEM/...`, `/Applications`, `/home`, `/var` ...) and the spec lines for `/bin` -> `System/bin`, `/usr` -> `System`, `/etc` -> `System/Settings`.
1. `userland.assemble()` copies the listed packages and GemX's own parts in, and `userland.check()` checks them (see [Building the system](#building-the-system)).
1. The kernel's modules go into `/System/Modules`, the firmware into `/System/Drivers/Firmware`, the version into `/System/GEM/share/SystemVersion`, and the public half of the system key into `/System/GEM/share/keys/GEMX.PEM`.
1. `mke2fs()` writes the ext4 image and `verity.make()` appends the hash tree.

### ext4 with case folding

Names on GemX are case-insensitive and stored as given (D27). The slot and Data are ext4 file systems with the
`casefold` feature and UTF-8 encoding, written by `mke2fs.exe` (see [Host tools](#host-tools)) from a staged
folder:

```text
mke2fs.exe -q -F -t ext4 -b 4096 -O casefold,^has_journal -E encoding=utf8,hash_seed=UUID,root_owner=0:0 -U UUID -L GemX-A -d STAGE IMAGE SIZEM
```

GemX's patch to e2fsprogs (`patches/e2fsprogs-win/windows-host.patch`) adds what a Windows folder cannot carry,
through environment variables `mke2fs()` sets:

| Variable | Effect |
|---|---|
| `E2FS_CASEFOLD_ROOT=1` | the root and every new folder get the case-folding flag |
| `E2FS_CASEFOLD_EXACT` | folders (with everything below them) that keep exact, case-sensitive names: `/System/include`, `/System/Drivers/Firmware`, `/System/Drivers/DeviceTrees` |
| `E2FS_SPEC` | a file of spec lines applied after the copy |
| `E2FSPROGS_FAKE_TIME` | a fixed time for the file system's own stamps |

A spec line is one of:

| Line | Meaning |
|---|---|
| `l /PATH TARGET` | a symbolic link |
| `m /PATH MODE UID GID` | a file's mode and owner |
| `r /PATH` | remove (the slot has no `lost+found`) |

`mke2fs()` first writes `m` lines giving every folder 0755 and every file 0644, owned by root, because Windows
reports 0777 and 0666; the tools' own lines come after and win. Every staged file gets the same time (`EPOCH`),
so the same tree always gives the same image and the same root hash.

Before writing, `fold_clashes()` looks for two names in one folded folder that fold to the same name (Python's
`casefold()` after NFD normalisation). One would hide the other, so `mkdisk.py` stops with "names that fold
together (D27)" and lists them. Fix the package (rename, or install into an exact folder) rather than adding an
exception.

### dm-verity

`tools/verity.py` appends a dm-verity hash tree (format version 1, 4 KiB blocks, SHA-256, a salt) right after the
image's data, so one partition holds both. There is no verity superblock: every value the kernel needs is in the
table on its command line. For a slot of version V the salt is SHA-256 of `gemx:slot:V`, which keeps the root hash
reproducible.

```sh
py -I tools\verity.py IMAGE
```

appends the tree to IMAGE and prints the values; `mkdisk.py` calls the same functions.

## The slot's kernel

Each slot has its own kernel image. `slot_kernel()` links the PC kernel again with a built-in command line that
names that slot and its root hash, and an IPE boot policy that names the same hash. The command line is the
only one the kernel reads (`CONFIG_CMDLINE_OVERRIDE` on x86-64, `CONFIG_CMDLINE_FORCE` on arm64): the firmware's
options are ignored, so a kernel and its slot are one sealed thing.

```text
dm-mod.create="gemx-a,,,ro,0 SECTORS verity 1 PARTLABEL=GemX-A PARTLABEL=GemX-A 4096 4096 BLOCKS BLOCKS sha256 ROOT SALT"
dm-mod.waitfor=PARTLABEL=GemX-A root=/dev/dm-0 rootfstype=ext4 ro rootwait panic=10 console=ttyS0,115200
vt.global_cursor_default=0 init=/System/libexec/init
```

(One line in the kernel; split here to fit.) `panic=10` matters: a slot that cannot start restarts the machine by
itself, and the firmware then starts the other slot. When the console is the screen (`mac0`, `tty0`),
`screen_options()` adds `quiet loglevel=3 printk.devkmsg=on` so nothing but the boot picture shows.

The IPE policy allows kernel modules and firmware only from the running slot's dm-verity root hash:

```text
policy_name=GemX policy_version=0.8.0
DEFAULT action=ALLOW
DEFAULT op=KMODULE action=DENY
op=KMODULE dmverity_roothash=sha256:ROOT action=ALLOW
DEFAULT op=FIRMWARE action=DENY
op=FIRMWARE dmverity_roothash=sha256:ROOT action=ALLOW
```

So a module or a firmware file on Data, in `/tmp` or on a stick is refused even if it is signed. Programs are not
limited by IPE; their sandbox is Landlock's.

The modules themselves are built once with any command line and stay the same for both slots (`with_modules=False`
on the slot kernels). The details of the configuration are in [The kernel and drivers](#the-kernel-and-drivers).

## The ESP and the boot program

The firmware does not start the kernel directly. It starts GemX's boot program, `boot/gemxboot.c`, which draws the
boot picture and then starts the kernel for its slot.

| File on the ESP | What it is |
|---|---|
| `EFI/GEMX/A.EFI`, `EFI/GEMX/B.EFI` | the boot program, started by the firmware's entries `Boot0A00` ("GemX A") and `Boot0B00` ("GemX B") |
| `EFI/GEMX/KERNELA.EFI`, `EFI/GEMX/KERNELB.EFI` | each slot's kernel (an EFI stub image) |
| `EFI/GEMX/BOOT.IMG` | the boot picture |
| `EFI/BOOT/BOOTX64.EFI` | the boot program again, on the removable-media path (`BOOTAA64.EFI` on arm64) |
| `EFI/BOOT/KERNEL.EFI` | the confirmed slot's kernel, for the removable path |
| `EFI/GEMX/BOOTLOG` | on `mac0` only: asks INIT to write its boot log to `EFI/GEMX/BOOTLOG.TXT` |

The boot program starts the kernel named after itself: `A.EFI` starts `KERNELA.EFI`, `B.EFI` starts
`KERNELB.EFI`, any other name starts `KERNEL.EFI`. If the picture cannot be read it starts the kernel anyway; if the
kernel cannot start it returns the error, and the firmware goes on to its next boot entry. It leaves a UEFI
variable, `GemXBoot`, saying what it did, which the boot screen prints on the console once Linux is up.

It is a freestanding UEFI program with its own inflate. `tools/efiboot.py` builds it with llvm-mingw's clang for
`x86_64-unknown-windows` (or `aarch64`) and lld's PE linker as an EFI application:

```sh
py -I tools\efiboot.py
```

prints the path of the result, `obj\efiboot\GEMXBOOT.EFI`.

### Intel Macs and PCs without UEFI

A Mac's firmware starts the removable path, `EFI/BOOT/BOOTX64.EFI`, whatever its boot entries say. So the boot
program also reads GemX's *boot block*, at sector 40 of the disk (X24d): the slot to start first, and a slot to
start once, which it takes off the block before starting it so that a failed trial falls back. The updater keeps
the block where it would keep `BootOrder` and `BootNext` when the firmware is Apple's or there is no UEFI, and
`update status` says which it uses. `tools/macicon.py` makes `.VolumeIcon.icns`, the bee the Mac's boot picker
shows, at the top of the ESP.

A PC without UEFI runs the protective MBR's boot code, `boot/biosmbr.S` (X24e). It reads GemX's BIOS loader,
`boot/gemxbios.S`, which `tools/biosboot.py` builds with llvm-mingw's clang into a 4 KiB flat binary. The loader
reads the same boot block, finds `EFI/GEMX/KERNELA.EFI` or `KERNELB.EFI` by name in the ESP, and starts it through
Linux's 16-bit boot protocol: an EFI-stub kernel is a bzImage too, and its command line is built in. It picks the
largest 32-bit VESA mode within the display's EDID size, which simpledrm then takes. The updater writes this code
and the block on every installed disk, so a disk starts on either kind of PC. Under a BIOS the screen shows the
BIOS's text until INIT's boot screen, and disks with 4096-byte sectors are not read. The 32-bit Raspberry Pis have no UEFI: their first
partition holds the Pi firmware, `config.txt`, the device trees and the kernels `KERNELA.IMG` and `KERNELB.IMG`
(`pi_boot()` in `tools/mkdisk.py`).

### The boot picture

`doc/images/gemx-boot.png` is converted by `tools/bootimage.py` into a simple format both the boot program and
Linux can show without an image library: `GXBOOT1` and a zero byte, the width and height as little-endian 32-bit
numbers, then the pixels as XRGB8888 in one zlib stream.

```sh
py -I tools\bootimage.py [PNG [OUT]]
```

The same picture is in the slot as `/System/share/boot/boot.img`. Once INIT has `/dev` and `/proc`, it starts
`/System/libexec/bootscreen` (`init/bootscreen.c`), which draws it again on the firmware's framebuffer
(simpledrm) and once more when the GPU's driver takes over the display. Both programs scale the picture the same
way -- aspect kept, nearest pixels, centred on black -- so it does not jump. With GEM on, GEM.PRG takes the
display from it; with GEM off, INIT ends it at "ready".

## How the machine starts

1. The firmware starts `A.EFI` or `B.EFI` (or `BOOTX64.EFI` from a stick or on a Mac); under a BIOS, the MBR's code starts GemX's BIOS loader.
1. The boot program shows the picture and starts `KERNELA.EFI` or `KERNELB.EFI`.
1. The kernel reads only its built-in command line. `dm-mod.create` sets up `/dev/dm-0` over the slot's partition with the root hash; the kernel mounts it read-only as `/` and starts `/System/libexec/init`. There is no initramfs.
1. INIT mounts the kernel's file systems, starts the boot screen, loads the modules every device asks for, mounts Data, starts encrypted swap, brings the network up, and starts sshd, sessiond, admind and mediad.
1. INIT says "GemX INIT: ready" (or "ready, N steps failed"), then runs `update boot` to make or mend the boot entries and settle a trial.

INIT's steps are described in [INIT](#init); module loading is in [The kernel and drivers](#the-kernel-and-drivers).
On a gate disk the console is the serial port, so every line appears in the gate's serial log.

## Signed updates

An update replaces the whole system: a new slot image and its two kernels, signed together. The machine writes it
into the slot that is not running, tries it once, and keeps it only if it comes up.

### Making an update file

```sh
py -I tools\mkdisk.py update D:\path\V2.UPD
```

builds base0's slot as version 0.8.1 (`UPDATE_VERSION` in `tools/mkdisk.py`), its two kernels, and calls
`tools/mkupdate.py` to write and sign the file. `mkupdate.py` can also be run directly on images you made:

```sh
py -I tools\mkupdate.py SLOT.ext4 A.EFI B.EFI OUT.UPD --version V [--key KEY.pem]
py -I tools\mkupdate.py genkey KEY.pem
```

The file is text lines, an empty line, then the gzipped data:

```text
GemX update 1
version = 0.8.1
size = N
sha256 = HEX
kernel.a = N HEX
kernel.b = N HEX
signer = BASE64
signature = BASE64

(the image, kernel A and kernel B, gzip)
```

`signature` is ECDSA P-256 over SHA-256 of the lines above it, so the checksums of the image and both kernels are
signed. `signer` is the public key.

### Keys

| Key | Where | Used for |
|---|---|---|
| The system key | `D:\claudelocal\gemx\keys\system-gate.pem` on the build host, made at first use, never in the repository | signing updates (`tools/mkupdate.py`) |
| Its public half | `/System/GEM/share/keys/GEMX.PEM` in every slot `mkdisk.py` makes | trusted by INIT and the updater |
| A person's own keys | `/var/db/gem/keys/*.PEM`, trusted only when `/var/db/gem/DEVELOPER.INF` says `own_keys = yes` | a developer's own updates |
| The bundle key | `D:\claudelocal\gemx\keys\axf-gate.pem` | signing application bundles for the gates (`tools/mkaxf.py`) |

`init/sysseal.c` does the checking on the machine, on OpenSSL. The keys in the build host's `keys` folder are the
gates' test keys. `tools/p256.py selftest` checks the build host's own P-256 code.

### On the machine

The updater is `/System/libexec/update` (`init/update.c`), run by root; admind's `UPDATE` request runs it for an
admin.

| Command | What it does |
|---|---|
| `update status` | the slots, which one is running, the firmware's boot order, any trial |
| `update verify FILE` | checks the signature and the checksums only |
| `update install FILE` | verifies, writes the image into the other slot and its kernel to the ESP, reads the slot back to check it, and sets `BootNext` to it; `-` reads the file from standard input |
| `update rollback` | puts the other slot first in the boot order again (not one whose trial failed) |
| `update boot` | INIT's own, after "ready": makes or mends the boot entries and settles a trial |

Nothing is written until the whole file has been read and every checksum matches the signed ones. The running
slot is the one `/proc/cmdline` names; the ESP is mounted at `/run/esp` only while it changes.

A trial works like this:

1. `update install` writes slot B (say) and sets `BootNext` to `Boot0B00`. `BootNext` is used for one start only.
1. At the next start the firmware starts B. If B cannot start, `panic=10` restarts the machine and the firmware falls back to the boot order, which still starts A.
1. If B comes up, INIT runs `update boot`. It confirms B as soon as GEM.PRG takes connections (at once if GEM is off), within 120 seconds (`CONFIRM_SECS`). Confirming puts B first in `BootOrder` and makes B's kernel the removable path's `KERNEL.EFI`; the boot program and the picture on the ESP become B's too.
1. If GEM.PRG does not come up in time, the trial fails: A goes first again, the machine restarts on A, and B is marked failed until a new system is written into it.

The trial's state is in `/var/db/update/state` (`trial = SLOT`, `from = SLOT`, `version = ...`, `failed = SLOT`);
everything the updater does is logged in `/var/log/update.log`.

The updater's exit statuses (`init/update.c`):

| Exit status | Meaning |
|---|---|
| 0 | done |
| 2 | wrong usage |
| 10 | the file is not there, or not an update file |
| 13 | signed by a key that is not trusted |
| 14 | the signature does not match |
| 15 | the system does not match its signed checksum |
| 16 | the slots: not found, too small (refused before anything is written), or a write failed |
| 17 | the firmware's boot entries could not be changed |
| 18 | a rollback to a slot that failed, or nothing to roll back to |
| 19 | the system is not newer than the running one (no downgrade) |

The gate upd0 tries the refusals and a full update with its trial; see [Testing and gates](#testing-and-gates).

## Installation media

GemX is installed from one hybrid ISO for x86-64 (X24). Written whole to a USB stick or burnt to a CD or DVD, it
starts PCs with UEFI, PCs with only a BIOS, and Intel Macs, runs GemX live, and installs it.

```sh
py -I tools\mkiso.py [live [MACHINE]]
```

writes `out\iso\gemx-VERSION-x86_64.iso`. It is an ISO 9660 file system that is also a GPT disk, as xorriso's
hybrid images are: the ISO's unused first 32 KiB hold the protective MBR and the GPT, and each large file of the
ISO is also a partition.

| File on the ISO | Partition | What it is |
|---|---|---|
| `EFI.IMG` | EFI | the ESP (31 MB, El Torito's limit), also El Torito's EFI boot image: gemxboot, `KERNEL.EFI` for a stick and `KERNELCD.EFI` for a CD |
| `BIOSBOOT.BIN` | none | GemX's BIOS loader, El Torito's default x86 boot image |
| `INSTALL.IMG` | GemX-Install | the installed system's ESP, as base0's: gemxboot and both slots' kernels |
| `LIVE.IMG` | GemX-Live | the live slot: ext4 and its dm-verity hash tree |
| `README.TXT`, `COPYING.TXT`, `LICENSES.TXT` | none | a note, the GPL's text, and every part of the system with its terms |

gemxboot sees where it was started from and starts the kernel for it: on a CD the slot is mapped from `/dev/sr0`
at its place in the ISO, on a stick it is the partition `GemX-Live`. An installed GemX's slots are `GemX-A` and
`GemX-B`, so there is no clash.

### The live system

INIT knows the live slot by its device, `gemx-live`. With no `GemX-Data` partition it puts Data in memory (a
case-folded tmpfs on `/var`, no swap), turns GEM on and logs in the person `live`, an admin without a password.
Nothing of the gates is in the image: no gate key, no gate person, SSH off.

### The installer

`INSTALL.PRG` (`apps/install`, on AESXCL) is on the live Desktop as its Install icon. It lists the disks through
admind (`SYSTEM disks`), and asks admind for `SYSTEM install DISK` with the first person's name and password. The
live person asks with an empty password, which admind takes on the live system only. admind runs
`/System/libexec/sysinstall` (`init/sysinstall.c`) as root, which:

1. writes a new GPT: EFI, GemX-A, GemX-B, GemX-Swap and GemX-Data;
1. writes `INSTALL.IMG` into the EFI partition whole;
1. copies the live slot into GemX-A, reads GemX-A back into GemX-B, and compares the two SHA-256 sums;
1. clears the start of GemX-Swap and makes Data, ext4 with case folding, holding the first person for INIT to turn into an account at the first start;
1. makes the firmware's boot entries through the updater (`update entries DISK`).

The disk the live system started from is never offered. An `INSTALL.INF` at the top of a stick (`disk`, its exact
`size` in bytes, `name`, `password`, `restart`) installs without questions; both the disk's name and its size must
match, so no other disk is erased.

### A release

`tools/release.py` makes `out\release` from a commit:

| File | What it is |
|---|---|
| `gemx-VERSION-x86_64.iso` | the ISO, its slot trusting the release's system key, not the gates' |
| `gemx-VERSION-sources\` | the source of every part of the system: each pinned file it is built from, GemX's repository at the release's commit, `SOURCES.TXT` with each file's SHA-256 and where it came from |
| `SHA256SUMS`, `SHA256SUMS.sig`, `RELEASE.PEM` | the checksums, the release key's signature over them, and its public half |

The release key is by default `D:\claudelocal\gemx\keys\system-release.pem`, made once with
`py -I tools\mkupdate.py genkey PATH`. It is never in the repository, and without it no update can reach a
released system, so keep a copy offline. `release.py` refuses a working tree with changes (`--dirty` makes a
trial). `tools/licenses.py check` lists every part of the slot with its licence's files and fails on a part with
none; the slot carries them in `/System/share/licenses`, with `INDEX.TXT`.

The gates iso0 (the ISO as a CD and as a stick, to the live Desktop), inst0 (an install onto an empty disk, then
that disk alone), and bios0 and bios1 (the same under SeaBIOS) test it. mac1 checks a Mac's start under QEMU with
a Mac mini's firmware tables; the real Macs are still owed.

### tools/iso.py

`tools/iso.py` is not GemX's ISO: it writes a small ISO 9660 image (level 1, 8.3 names, no Joliet or Rock Ridge) that
the usb0 gate uses as a test disc.

```python
import iso; iso.make(path, 'GATECD', {'HELLO.TXT': b'...'})
```
