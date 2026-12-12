# Testing and gates

GemX is tested by *gates*: Python scripts that boot a GemX disk in QEMU on the build host, drive it over SSH, the
serial console and QEMU's monitor, and check what it does. A change is done when the gates it touches pass. This
chapter explains how the tests are laid out, how a gate works, how `tools/gates.py` picks and runs the gates a
change needs, how to read a failure, and how to write a new gate. The Reference, *Gates*, lists every gate with
what it checks.

## The tests folder

| Folder | What is in it |
|---|---|
| `tests/qemu` | the gates, one script per gate (`base0.py`, `tos0.py`, `gem0d.py` ...), and their helpers |
| `tests/boot` | the tiny programs the first disks boot instead of INIT (`boot0init.c`, `disk0init.c`) and `gxprobe.c` |
| `tests/tos` | GEMDOS, BIOS, XBIOS and MiNT test programs (`calls.c`, `hypcalls.c`, `stmode.c` ...) for tos0 and tos1 |
| `tests/gem`, `tests/g5` | GEM test programs and the G5 suite gem0d runs |
| `tests/68k` | Atari programs made for GEM68's gate |
| `tests/gtk`, `tests/gpu`, `tests/web`, `tests/lib`, `tests/pim` | test programs for the GTK, GPU, web, library and PIM gates |
| `tests/dev` | a Makefile and hello programs dev0 compiles on the machine |
| `tests/mac` | `mac0.py`, `mac1.py`: checks on a real Mac mini over the LAN |

Helpers in `tests/qemu` that are not gates themselves:

| Helper | What it does |
|---|---|
| `base0.py` | the base0 gate, and the shared machinery every gate imports: `Machine`, `ssh()`, `check()` ... |
| `qmpdrive.py` | follows a gate's log and types, moves and clicks over QMP when a program asks |
| `davsim.py` | a CalDAV and CardDAV server for the PIM gates |
| `ippsim.py`, `pwg.py` | IPP printers and their raster format for prt0 |
| `mailsim.py` | an IMAP and SMTP server for the mail gate |
| `ax0cases.py` | the cases ax0 runs |
| `atarihdd.py`, `atarirun.py` | an Atari hard-disk image and Atari program runs |

## What a gate does

Every gate follows the same pattern, from `tests/qemu/tos0.py`:

1. Build what it tests on the host, if it needs anything beyond the disk (tos0 builds `tests/tos/*.c` with `gemx.program()`).
1. Copy the disk to `out\base0\run.img`, copy the firmware's empty variables to `efivars.fd`, and delete `known_hosts`. The disk itself is never booted, so every run starts from the same state.
1. Start a QEMU machine with `base0.Machine(disk, n)`; its serial console goes to `out\base0\serialN.log`.
1. Wait for INIT's "GemX INIT: ready" line on the console.
1. Wait for SSH, copy test programs in, run them as the first person `gate`, and check their output.
1. Print one line per check, then a summary, and exit with status 1 if any check failed.

A gate's output has this shape (the times and counts vary):

```text
tos0: INIT ready                                     ok  (T s)
tos0: SSH                                            ok
tos0: calls: every check answered, 42                ok  (tos0: N passed ...)
...
tos0: N of N checks passed
tos0: PASSED
```

Run any gate directly from the repository's root:

```sh
py -I tests\qemu\tos0.py [DISK]
```

DISK defaults to the disk the gate boots, usually `out\base0\disk.img`. Build that disk first
(`py -I tools\mkdisk.py base0`); a gate that finds no disk says which command makes it.

### The QEMU machine

`Machine` in `tests/qemu/base0.py` starts QEMU from `C:\Program Files\qemu` with:

| Setting | Value |
|---|---|
| Machine | `q35` with WHPX (`-accel whpx,kernel-irqchip=off -accel tcg -cpu host`), 4 CPUs, 1 GB unless the gate asks otherwise |
| Firmware | OVMF: `edk2-x86_64-code.fd` read-only, a copy of the variables as `efivars.fd` |
| Disk | the run copy as a virtio disk |
| Network | QEMU's user network with the guest's port 22 at `127.0.0.1:2231`; `fwd` adds more ports |
| Console | the serial port written to `serialN.log`; `-no-reboot`, so a restart ends QEMU |
| Display (`gem=True`) | virtio-gpu at 1024 x 768, virtio keyboard, mouse and tablet, and QMP on a free local port |
| Sound (`wav=PATH`) | Intel HD Audio, written to a WAV file |

The methods a gate uses:

| Method or function | What it does |
|---|---|
| `m.wait_for(pattern, secs)` | waits for a regular expression on the serial console; true if it came |
| `m.text()` | the serial log so far |
| `m.ended(secs)` | waits for QEMU to end (after `poweroff` or a restart) |
| `m.kill()` | stops QEMU; call it in a `finally` |
| `m.keys(*combo)` | presses keys through QMP |
| `m.pointer(x, y, click=...)` | moves the tablet pointer and clicks |
| `m.screendump(path)` | saves the screen as a PPM file |
| `base0.png_from_ppm(ppm, png)` | turns that into a PNG beside the gate's output |
| `base0.ssh(cmd, user='gate', timeout=60)` | runs a command over SSH with the gate's key; returns `(exit status, output)` |
| `base0.ssh_ready()` | waits until SSH answers |
| `base0.app_prg(name)` | the path of an application's program; with `AXAPPS` set, a newer bundle from that folder is copied in first |
| `base0.check(name, ok, detail)` | records and prints one check |

### Variables for gate runs

| Variable | Effect |
|---|---|
| `GEMX_CPU=Penryn` | x86-64 under TCG emulating that CPU instead of WHPX, so an instruction the PC floor lacks faults (D7); uses `out-cpu` and port 2239 |
| `GEMX_MEM=512M` | every machine with that much memory, the smallest GemX is meant for; uses `out-mem` and port 2238 |
| `GEMX_ARCH` | runs the gate for another architecture under TCG (`out-ARCH`) |
| `AXAPPS` | a folder of application bundles (`out\gemx\axapps`) to test without building a new disk |

The Reference, *Environment variables*, has the rest.

## Choosing gates: tools/gates.py

A full regression is long. `tools/gates.py` works out which gates a change needs from the files it touches (X23).

```sh
py -I tools\gates.py                      the gates for the change since origin/main
py -I tools\gates.py --since REF          the same, since another commit
py -I tools\gates.py --push               those plus the quick set: before a push
py -I tools\gates.py --full               every gate
py -I tools\gates.py tos0 tos1            just these
```

Without `--run` it only prints the gates and the disks they boot:

```text
gates (1 files changed since origin/main): gem68 lib0 tos0 tos1 gem0e snd0
disks: base0
```

(That is a change to one file in `lib/tos/`; the gates come in the full regression's order.)

Add `--run` to build the disks and run the gates:

```sh
py -I tools\gates.py --push --run
py -I tools\gates.py --full --run --lanes 2
py -I tools\gates.py tos0 --run --no-disks
```

A disk is built again only when its inputs changed: the repository's tree at HEAD, the changes not committed and
the files not tracked. Its key is kept beside it in `.gates-key`, with the disk's time, so a disk built by hand
since is built again. `--no-disks` uses the disks as they are; use it only when you know the disk already holds
your change.

### How the choice is made

Every changed file -- committed since REF, staged, unstaged or new -- is matched against the table `AREAS` in
`tools/gates.py` by the start of its path. The first match gives its gates, so narrow entries come before wide
ones:

| A change to | Gates |
|---|---|
| `doc/`, `README.md` | none |
| the other architectures' fragments and patches | none (they are built, not gated) |
| `tools/pkg.py`, `tools/sysroot.py`, `tools/hostw.py`, `tools/pins.txt`, `patches/musl`, `tools/winhost/` | every gate |
| `kernel/`, `patches/linux/`, `tools/kernel.py` | the kernel set: boot0, boot1, boot2, disk0, base0, upd0, sec0, drv0, objtool0, usb0, net0, snd0, gem0b, gem0c |
| `lib/tos/` | tos0, tos1, lib0, snd0, gem0e, gem68 |
| `apps/notepad/` | app14 |
| `tests/qemu/NAME.py` | that gate |

A file no area names gets the quick set and a line "gates: FILE: no area names it (the quick set for it; extend
AREAS)". When you add a new source folder or tool, add its line to `AREAS` in the same commit.

| Set | Gates | When |
|---|---|---|
| affected | from `AREAS` | every commit |
| quick (`QUICK`) | boot0, disk0, base0, gem0d, gem0f, upd0 | added before every push |
| full (`ALL`) | every gate, ax0 last | before an ISO, a release, and weekly |

### Running

With `--run`, `gates.py`:

1. builds AESXCL first (`aesxcl.py all`) if ax0 or an application gate is among them;
1. builds each disk the gates boot whose inputs changed, with `mkdisk.py` (most boot base0; boot0, disk0 and dev0 boot their own, boot2 boots `mac0 qemu tty0`), or with `mkiso.py` for the ISO's gates (iso0, inst0, bios0, bios1);
1. runs the gates one after another, or two at a time with `--lanes 2`.

Each step's whole output goes to `D:\claudelocal\gemx\out\gates-MMDD-HHMM\NAME.log`; the screen gets one line per
step with the log's last line:

```text
mkdisk-base0 ok      LAST LINE OF ITS LOG
tos0       ok      tos0: PASSED
upd0       FAILED  LAST LINE OF ITS LOG
gates: 1 of 2 passed, failed: upd0; logs in D:\claudelocal\gemx\out\gates-MMDD-HHMM
```

The exit status is 1 if any gate failed.

> Run one gate run at a time. Every gate on base0 boots `out\base0\run.img` with SSH at port 2231 and writes
> `serialN.log` in the same folder, and `mkdisk.py` rewrites the disks the next gate boots. Two runs at once
> corrupt each other's results. `GEMX_CPU` and `GEMX_MEM` runs have their own folders and ports and are the only
> exception.

### Two lanes

`--lanes 2` runs two gates at a time (X23). Lane 0 works in `out` as ever; lane 1 works in `out-lane1`, with
`GEMX_LANE=1` set for its gates, so `base0.py` gives it its own folders and ports 100 above lane 0's (SSH at 2331).
The disks and what the gates read beside them are hard-linked into `out-lane1` from `out`; what a gate writes as
it runs -- its copy of the disk, the firmware's variables, logs, screenshots -- is each lane's own.

Some gates do not share the machine:

| Set in `tools/gates.py` | Gates | Why |
|---|---|---|
| `ALONE` | prt0, gem0d, app5 | prt0's printers use fixed host ports; gem0d and app5 are timed. They run with the other lane idle. |
| `APART` | upd0, bios2, mac1 | each builds the update file in `obj\gemx`, so only one of them runs at a time |

Gates are for x86-64. The other architectures are built but not gated for now.

## When a gate fails

1. Read the failed checks in the run's `NAME.log`. Each `FAILED` line has a detail in parentheses: the output that did not match.
1. Read the serial log, `out\base0\serialN.log` (or the gate's own folder). Every INIT step, module and server restart is a line there. base0 prints the last 40 lines itself when it fails.
1. Check for kernel trouble: base0 fails on any `WARNING:`, `Oops`, `BUG:` or `Call Trace` in the console.
1. Look at screenshots for GEM gates: they are saved as PNG files in the gate's folder under `out`.
1. Read the machine's own logs. Every server INIT starts logs to `/var/log/NAME.log` on Data, and INIT says which log when a server ends.

Run the failing gate alone again with `--no-disks` (or directly) while you fix it; rebuild the disk only when the
fix is in the system itself.

### Reading Data after the run: ext4cat

When the machine gave no shell -- it hung, or the gate stopped QEMU -- the logs are still in the run copy's Data
partition. `tools/ext4cat.py` reads an ext4 file system inside a disk image on Windows:

```sh
py -I tools\ext4cat.py IMAGE OFFSET_MB PATH...
py -I tools\ext4cat.py D:\claudelocal\gemx\out\base0\run.img OFFSET log/sshd.log
```

OFFSET_MB is where the partition starts, in MiB. The partitions follow each other from 1 MiB in the order of
[The partition layout](#the-partition-layout), each a whole number of MiB, so Data starts at 1 MiB plus the sizes
of the ESP, both slots and swap. It replays the journal's committed transactions over the
image first (a stopped machine leaves recent writes there), then lists a folder or prints a file. Names match
case-insensitively. It never writes.

## gxrun: running one program on GemX

`tools/gxrun.py` keeps a base0 machine running in the background and runs single programs on it, for when you
need a quick answer from a real GemX system:

```sh
py -I tools\gxrun.py start
py -I tools\gxrun.py D:\path\to\program arg1 arg2
py -I tools\gxrun.py stop
```

`start` boots a copy of the base0 disk (`out\gxrun\run.img`) with SSH at `127.0.0.1:2232` (`GXRUN_PORT` picks
another). Each run copies the program to `/tmp`, runs it as the gate person, removes it, and passes its output
and exit status back. The base0 gate uses gxrun to check itself, and objtool0 uses it to run Linux's objtool on
GemX.

## Gates on real machines

`tests/mac/mac0.py` and `mac1.py` check GemX on the Mac mini 2014 over the LAN: the machine boots the `mac0` stick
(`py -I tools\mkdisk.py mac0`), and the script logs in over SSH with base0's key at `ADDRESS` (default `$MAC`).
They check the hardware the kernel found, the GPU, sound and video. Use them after changes to the kernel's
configuration, the boot, or graphics. `mkdisk.py mac0 qemu` makes the same disk for a dry run in QEMU.

## Tests that run on the host

Some checks need no machine at all. Run them when you touch the code they cover:

| Command | What it checks |
|---|---|
| `py -I tools\lp64.py` | the LP64 rewriter's self-test |
| `py -I tools\p256.py selftest` | the P-256 signing code against RFC 6979's test vector and a fresh key |
| `py -I tools\kernel.py config pc` | that every fragment's setting holds |
| `py -I tools\userland.py check` | the slot's contents (see [Building the system](#building-the-system)) |
| `py -I tools\hypcover.py` | which TOS, MiNT, AES and VDI calls GemX has, against the list in `tools/toshyp.csv`; exits 1 when one GemX should have is missing |
| `py -I tools\mkmanual.py check` | that every example in the manuals compiles (and links, when the libraries are built) |

## Writing a gate

Write a new gate when you add something a person or a program can see: a call, a service, an application, a
driver. Start from a gate close to yours (tos0 for programs run over SSH, gem0f or an app gate for GEM, upd0 for
several boots) and keep its shape:

```python
# name0.py - gate name0 (Xn): what it proves, in a sentence or two
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\name0.py [DISK]
#
# How it does it: what it builds, what it copies in, what it runs and what it checks.
import os, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('name0: %-46s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('name0: no %s (py -I tools\\mkdisk.py base0)' % src)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 3)
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, o = base0.ssh('cat /System/GEM/share/SystemVersion')
        check('the system says its version', r == 0 and o == '0.8.0', o)
    finally:
        m.kill()
    print('name0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('name0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
```

Then:

- Add the gate's name to `ALL` in `tools/gates.py`, and to `DISK` if it boots anything but base0.
- Add `AREAS` lines that send changes to the code it tests to it.
- Make every check's name say what is expected, and its detail what was seen, so a failure explains itself.
- Wait for conditions (`wait_for`, `ssh_ready`), never for a fixed time when there is something to wait for.
- Never leave QEMU running: kill the machine in `finally`.
