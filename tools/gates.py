# gates.py - which x86 gates a change needs, and running them (X23: a small change tested in minutes, not days)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gates.py [--since REF]             the gates the change since REF needs (default origin/main;
#                                                  the working tree's changes counted too), and the disks they boot
#   py -I tools\gates.py --push [--since REF]      those and the quick set (QUICK): before a push
#   py -I tools\gates.py --full                    every gate (ALL): before an ISO, and weekly
#   py -I tools\gates.py GATE...                   just those
#   ... --run [--no-disks]                         build the disks they boot (tools\mkdisk.py; --no-disks: as they
#                                                  are), then run the gates one after another; logs in
#                                                  out\gates-STAMP, a line each, the failed ones' last lines
#   ... --run --lanes 2                            two gates at a time (the second in out-lane1, its own ports)
#
# Each changed file is matched against AREAS, in order, by its path's start; the first match gives its gates.  A
# file no area names gets the quick set and is listed, so the map can be extended.  Documentation alone needs no
# gate.  A change to what every build shares (the C library, the toolchain's environment, the package pins) asks
# for the full set.  X27: GEMX_ARCH=aarch64 or arm runs that architecture's gates (QEMU's virt under TCG) in
# out-ARCH and out-ARCH-laneN; the gates an architecture has no machine for (NOT_ON) are left out of its sets.
import datetime, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
ARCH = os.environ.get('GEMX_ARCH', 'x86_64')
OUT = os.path.join('D:\\claudelocal', 'gemx', 'out' if ARCH == 'x86_64' else 'out-' + ARCH)
GEMX_SYSROOT = os.path.join('D:\\claudelocal', 'gemx', 'sysroot')   # (arch.py's SYSROOT, ARCH's folder in it)

# every gate, in the full regression's order (the long-running ax0 last)
ALL = ('prt0 desk0 gem68 gem0d gem0g gem0j gem0m gem0n gem0o app5 app6 app7 atari0 atari1 hat0 boot0 boot1 boot2 iso0 bios0 disk0 '
       'base0 lib0 tos0 tos1 usr0 sec0 app0 app1 upd0 grow0 time0 wel0 rpi0 gem0a gem0b gem0c gem0e gem0f gem0h gem0i gem0k gem0l snd0 '
       'gtk0 gemlib0 tvision0 gl0 vid0 net0 usb0 vnc0 dev0 web0 web1 web2 web3 web4 app2 app3 app4 pim0 pim1 app8 '
       'app9 app10 app11 app12 app13 app14 drv0 objtool0 inst0 bios1 bios2 mac1 ax0').split()
# before every push: the kernel and INIT up, the slots, GEM's windows, the Desktop, an update
QUICK = 'boot0 disk0 base0 gem0d gem0f upd0'.split()
# X27: what the other architectures have no machine for -- the PC's ISO, BIOS and Macs, objtool (x86's), the Mac's
# screen console; on 32-bit ARM the update's trial too (QEMU starts the kernel itself: no Pi firmware, no
# tryboot -- the boards', X18g)
PC_ONLY = 'boot2 iso0 bios0 inst0 bios1 bios2 mac1 objtool0 disk0'.split()
# (X27e/g/h: the 32-bit PC without the ISO, BIOS and Mac gates for now; RISC-V 32 like 32-bit ARM, QEMU starting its
# kernel; RISC-V 64 the kernel given too until its UEFI boot is built)
# (32-bit ARM and RISC-V 32: boot1 too -- QEMU starts the kernel itself, no GEMXBOOT.EFI to draw the picture; the
# Pis' firmware shows its own, tried on the boards)
# (X28b: the 32-bit Pis' release image, 32-bit ARM's alone)
ARM_ONLY = ['rpi0']
NOT_ON = {'aarch64': PC_ONLY, 'arm': PC_ONLY + ['upd0', 'boot1'], 'i386': PC_ONLY, 'riscv64': PC_ONLY + ['upd0'],
          'riscv32': PC_ONLY + ['upd0', 'boot1']}.get(ARCH, []) + ([] if ARCH == 'arm' else ARM_ONLY)
ALL = [g for g in ALL if g not in NOT_ON]
QUICK = [g for g in QUICK if g not in NOT_ON]
# the disk each gate boots (tools\mkdisk.py's arguments; 'iso' tools\mkiso.py's ISO); the rest boot base0's
DISK = {'boot0': 'boot0', 'disk0': 'disk0', 'dev0': 'dev0', 'boot2': 'mac0 qemu tty0', 'iso0': 'iso', 'bios0': 'iso', 'inst0': 'iso', 'bios1': 'iso',
        'rpi0': 'rpi --trial'}
# a gate's script that another imports (X24e: bios0.py runs iso0.py's boots, bios1.py inst0.py's, bios2.py upd0.py's
# on base0.py's machine)
USED_BY = {'iso0': ['bios0'], 'inst0': ['bios1'], 'upd0': ['bios2', 'mac1'], 'base0': ['bios2', 'mac1'], 'wel0': ['rpi0']}

GUI = 'gem0d gem0f desk0'
GTK = 'gem0i gem0j gem0k gem0l gtk0 app2 app3 app4'
APPS = 'app5 app6 app7 app8 app9 app10 app11 app12 app13 app14'
KERNEL = 'boot0 boot1 boot2 disk0 base0 upd0 sec0 drv0 objtool0 usb0 net0 snd0 gem0b gem0c'
WEB = 'web0 web1 web2 web3 web4'
FULL = '*'

# (path start, gates): the first that matches wins, so the narrow ones come first
AREAS = [
    # documentation: no gate
    ('doc/', ''), ('README.md', ''), ('gem/README.md', ''), ('cli/readme.txt', ''), ('.gitignore', ''),
    ('tools/toshyp.csv', ''), ('.gitattributes', FULL),
    # the other architectures: built, not gated
    ('kernel/arch-aarch64.config', ''), ('kernel/arch-arm.config', ''), ('kernel/arm64.config', ''),
    ('kernel/rpi.config', ''), ('patches/linux-arm/', ''), ('patches/linux-aarch64/', ''), ('patches/linux-i386/', ''), ('patches/linux-riscv64/', ''), ('patches/linux-riscv32/', ''), ('kernel/arch-riscv64.config', ''), ('kernel/arch-riscv32.config', ''), ('kernel/rv64.config', ''), ('kernel/rv32.config', ''), ('kernel/pc32.config', ''), ('kernel/arch-i386.config', ''), ('tools/rpivc04.py', ''), ('tests/mac/', ''),
    # what every build shares
    ('patches/musl', FULL), ('tools/sysroot.py', FULL), ('tools/pkg.py', FULL), ('tools/hostw.py', FULL),
    ('tools/arch.py', FULL), ('tools/fetch.py', FULL), ('tools/pins.txt', FULL), ('tools/winhost/', FULL),
    # the kernel, the boot and the disks
    ('kernel/', KERNEL), ('patches/linux/', KERNEL), ('patches/kbuild-win/', KERNEL), ('tools/kernel.py', KERNEL),
    ('tools/lp64.py', 'objtool0 boot0 base0'), ('tools/firmware.py', 'drv0 boot0 base0 rpi0'),
    ('boot/biosmbr.S', 'bios0 bios1 bios2'), ('boot/gemxbios.S', 'bios0 bios1 bios2'),
    ('tools/biosboot.py', 'bios0 bios1 bios2 iso0 base0'), ('tools/macicon.py', 'iso0 base0 mac1'),
    ('boot/gemxboot.c', 'boot0 boot1 boot2 iso0 inst0 disk0 upd0 mac1'),
    ('boot/', 'boot0 boot1 boot2 iso0 inst0 disk0 upd0'), ('tools/efiboot.py', 'boot0 boot1 boot2 iso0 inst0 disk0 upd0 mac1'),
    ('tools/mkiso.py', 'iso0 bios0 inst0 bios1'), ('tools/release.py', 'iso0'), ('tools/cvewatch.py', ''),
    ('tools/bootimage.py', 'boot1 boot2'), ('init/bootscreen.c', 'boot1 boot2'),
    ('tools/mkdisk.py', 'boot0 iso0 bios0 inst0 bios1 disk0 base0 upd0 bios2 mac1 dev0 boot2 rpi0'), ('tools/verity.py', 'iso0 bios0 inst0 disk0 base0 upd0'),
    ('tools/fat.py', 'boot0 iso0 bios0 inst0 disk0 base0 upd0'), ('tools/erofs.py', 'boot0 base0'), ('tools/ext4cat.py', 'disk0 base0 iso0'),
    ('patches/e2fsprogs-win/', 'disk0 base0 upd0'), ('tools/mkupdate.py', 'upd0'), ('tools/p256.py', 'upd0 app0 app1'),
    ('tools/rust.py', GTK),
    ('tools/userland.py', 'base0 lib0 usr0 sec0 gem0o ' + GUI), ('tools/licenses.py', 'base0 iso0'), ('tools/userland.list', 'base0 lib0 usr0 sec0 time0'), ('tests/qemu/time0.py', 'time0'), ('recipes/chrony/', 'time0'),
    # INIT and its services
    ('init/update.c', 'upd0 base0 inst0 bios1 bios2 mac1'), ('init/sysinstall.c', 'inst0 bios1 grow0 wel0'), ('init/mediad.c', 'usb0 usr0 desk0 atari0'), ('init/account.c', 'usr0 base0'),
    ('init/admind.c', 'usr0 base0 inst0 grow0'), ('init/doas.c', 'usr0 base0'), ('init/sandbox.c', 'sec0 app0 app1 gl0'), ('init/sysseal', 'sec0 base0 upd0'),
    ('init/sessiond.c', 'gem0f usr0 base0 wel0'), ('init/settings/', 'net0 gem0m gem0l desk0 time0'),
    ('init/', 'base0 usr0 sec0 upd0 usb0 net0 gem0f iso0 inst0 time0'),
    # the TOS libraries and the Atari side
    ('lib/tos/', 'tos0 tos1 lib0 snd0 gem0e gem68'), ('lib/st/', 'tos0 tos1 gem68'), ('lib/pim/', 'pim0 pim1 app5 app6 app7'),
    ('gem/gem68/', 'gem68 atari0 atari1'), ('third_party/musashi/', 'gem68 atari0'), ('tools/asm68.py', 'gem68 atari0'),
    ('tools/m68kmake.py', 'gem68 atari0'), ('third_party/emutos-fonts/', 'gem68 gem0d'),
    ('gem/hatari/', 'hat0 atari1'), ('recipes/hatari/', 'hat0 atari1'), ('third_party/hatari-dsp/', 'hat0 atari1'),
    ('tools/gen-purec.py', 'tos1'), ('cli/', 'gem0g tos0'),
    # GEM: the server, the libraries, the Desktop and its parts
    ('gem/server/', 'gem0a gem0b gem0c gem0d gem0n vnc0 ' + GUI), ('gem/kbd/', 'gem0n gem0c'),
    ('tools/genkbd.py', 'gem0n gem0c'), ('tools/mkkbd.py', 'gem0n gem0c'),
    ('gem/lib/', 'gem0d gem0e gemlib0 desk0 app1 ax0 gem0o ' + GUI), ('gem/acc/', 'gem0d desk0'),
    ('gem/desktop/', 'desk0 gem0f app1 usb0 gem0m gem0o iso0 inst0'), ('gem/icons/', 'desk0 gem0f'), ('tools/mkicons.py', 'desk0 gem0f'),
    ('tools/spacebee.py', 'desk0 gem0f'), ('doc/images/gemx-boot.png', 'desk0 gem0f'),
    ('gem/themes/', 'gem0l gem0m desk0'), ('gem/login/', 'usr0 gem0f wel0'), ('gem/openurl/', 'web1 app8'),
    ('gem/lang/', 'gem0m desk0'), ('tools/msgfmt.py', 'gem0m desk0'), ('tools/mkmo.py', 'gem0m desk0'),
    ('tools/msgpo.py', 'gem0m desk0'), ('tools/l10nfill.py', 'gem0m desk0'), ('recipes/l10n/', 'gem0m desk0'),
    ('gem/console/', 'gem0g tvision0 gem0o'), ('gem/sdl3/', 'gem0h hat0 atari1'),
    ('gem/gdk/', GTK), ('gem/gtk/', GTK), ('gem/wpe/', WEB), ('fonts/', 'gem0d gem0m desk0 prt0'),
    ('tools/gemx.py', 'gem0a gem0d gem0e tos0 ' + GUI), ('tools/mkaxf.py', 'app0 app1'), ('tools/gxrun.py', 'app0 app1 lib0'),
    # the GEM libraries beyond gemlib, Turbo Vision
    ('third_party/cflib/', 'gemlib0'), ('third_party/windom/', 'gemlib0'), ('third_party/flydials/', 'gemlib0'),
    ('tools/gemlibs.py', 'gemlib0'), ('third_party/tvision/', 'tvision0'), ('tools/tvision.py', 'tvision0'),
    # GemX's own applications, on AESXCL
    ('apps/screenshot/', 'app9'), ('apps/activity/', 'app9'), ('apps/archives/', 'app10'), ('apps/preview/', 'app8'),
    ('apps/movies/', 'app11'), ('apps/music/', 'app12'), ('apps/calendar/', 'app5'), ('apps/contacts/', 'app6'),
    ('apps/reminders/', 'app7'), ('apps/notes/', 'app7'), ('apps/find/', 'app7'), ('apps/pimui/', 'app5 app6 app7 pim1'),
    ('apps/netsurf/', 'app13 web1'), ('apps/notepad/', 'app14 gem0o'), ('apps/install/', 'inst0 iso0 bios1'), ('tools/axnotepad.py', 'app14'),
    ('tools/aesxcl.py', 'ax0 gem0m gem0o ' + APPS), ('tools/axapps.py', APPS + ' inst0'), ('tools/pim.py', 'pim0 pim1 app5 app6 app7'),
    ('tools/cc.py', 'app3 app4 app13 tvision0 web0 pim0'),
    # the ported programs and their libraries
    ('recipes/abiword/', 'app3'), ('recipes/wv/', 'app3'), ('tools/abiword.py', 'app3'), ('recipes/gnumeric/', 'app2'),
    ('recipes/claws/', 'app4'), ('recipes/libetpan/', 'app4'), ('tools/mail.py', 'app4'),
    ('recipes/netsurf-wpe/', 'web1 web4'), ('recipes/netsurf/', 'app13 web1 web4'), ('tools/netsurf.py', 'app13 web1 web4'),
    ('tools/nsgen.py', 'app13 web1'), ('recipes/wpe/', WEB), ('tools/wpegem.py', WEB), ('tools/wpepatch.py', WEB),
    ('recipes/mesa/', 'gl0 vid0 gem0h web0'), ('tools/mesaclc.py', 'gl0 vid0 gem0h web0'),
    ('tools/llvmconfig.py', 'gl0 vid0 gem0h web0'), ('tools/bindgen.py', 'gl0 vid0 gem0h web0'), ('recipes/cbindgen/', 'gl0 vid0 gem0h web0'), ('recipes/alsa-lib/', 'snd0 app11 app12 atari1'),
    ('recipes/openssh/', 'base0 sec0 usr0'), ('recipes/openssl/', 'base0 net0 app4 pim1 web0'),
    ('recipes/dhcpcd/', 'net0'), ('recipes/mc/', 'gem0g'), ('recipes/bash/', 'base0 gem0g'),
    ('recipes/ncurses/', 'gem0g tvision0'), ('recipes/readline/', 'base0 gem0g'), ('recipes/slang/', 'gem0g'),
    ('recipes/', 'base0 lib0 ' + GTK),
    ('tools/mesonw.py', GTK), ('tools/pkgconf.py', GTK), ('tools/intltool.py', GTK), ('tools/gresources.py', GTK),
    ('tools/gschemas.py', GTK), ('tools/gvdb.py', GTK), ('tools/gioquery.py', GTK), ('tools/xgettext.py', 'gem0m'),
    ('tools/devkit.py', 'dev0'), ('tests/dev/', 'dev0'),
    # tools that touch no image
    ('tools/gates.py', ''), ('tools/hypcover.py', ''), ('tools/podonor.py', ''), ('tools/rename-gemx.py', ''),
    ('tools/mkmanual.py', ''), ('tools/mkref.py', ''),
    ('tools/iso.py', ''),
    # the gates' own helpers
    ('tests/qemu/base0.py', ' '.join(QUICK)), ('tests/qemu/qmpdrive.py', 'gem0d ' + GUI), ('tests/qemu/davsim.py', 'pim1'),
    ('tests/qemu/ippsim.py', 'prt0'), ('tests/qemu/pwg.py', 'prt0'), ('tests/qemu/mailsim.py', 'app4'),
    ('tests/qemu/ax0cases.py', 'ax0'), ('tests/qemu/rpi0.py', 'rpi0'), ('tests/qemu/atarihdd.py', 'atari1'), ('tests/qemu/atarirun.py', ''),
    ('tests/qemu/g5-input.txt', 'gem0d'), ('tools/g5mkrsc.py', 'gem0d'),
    ('tests/68k/', 'gem68'), ('tests/g5/', 'gem0d'), ('tests/gem/boxt.c', 'sec0 gl0'),
    ('tests/gem/settheme.c', 'gem0l gem0m gem0o'), ('tests/gem/', 'gem0d'), ('tests/gtk/', 'gem0i'),
    ('tests/lib/', 'lib0'), ('tests/pim/', 'pim0'), ('tests/tos/', 'tos0 tos1'), ('tests/web/', 'web0'),
    ('tests/gpu/', 'gl0'), ('tests/boot/', 'boot0'),
]


def git(*args):
    return subprocess.run(['git', '-C', REPO] + list(args), capture_output=True, text=True, check=True).stdout


def changed(since):
    """the files changed since SINCE, committed or not (renames: both names)"""
    names = set(git('diff', '--name-only', since + '...HEAD').split())
    names |= set(git('diff', '--name-only', 'HEAD').split())
    names |= set(git('ls-files', '--others', '--exclude-standard').split())
    return sorted(names)


def gates_for(path):
    """(gates, known): the gates PATH needs; known False when no area names it"""
    gate = os.path.basename(path)[:-3] if path.startswith('tests/qemu/') and path.endswith('.py') else None
    if gate in ALL:
        return [gate] + USED_BY.get(gate, []), True
    for start, gates in AREAS:
        if path == start or path.startswith(start):
            return (list(ALL) if gates == FULL else gates.split()), True
    return list(QUICK), False


def choose(files):
    """the gates FILES need, in ALL's order, and the files no area names"""
    want, unknown = set(), []
    for f in files:
        g, known = gates_for(f)
        want |= set(g)
        if not known:
            unknown.append(f)
    return [g for g in ALL if g in want], unknown


def disks_for(gates):
    order = ['base0', 'boot0', 'disk0', 'dev0', 'mac0 qemu tty0', 'iso', 'rpi --trial']
    need = {DISK.get(g, 'base0') for g in gates if g != 'objtool0'} | ({'base0'} if 'objtool0' in gates else set())
    return [d for d in order if d in need]


# X23: a disk is built again only when its inputs changed.  The inputs are the repository as it stands -- HEAD's
# tree, the changes not committed and the files not tracked -- which pins everything else (the packages, AES-X,
# the kernel); a disk built from the same is the same.  Its key and its disk.img's time are kept beside it
# (.gates-key); a disk built some other way since (mkdisk.py by hand) has another time and is built again.
DISK_DIR = {'mac0 qemu tty0': 'mac0-qemu-tty0', 'rpi --trial': 'rpi'}


def inputs_key():
    import hashlib
    h = hashlib.sha256(git('rev-parse', 'HEAD^{tree}').encode())
    h.update(subprocess.run(['git', '-C', REPO, 'diff', 'HEAD', '--binary'], capture_output=True, check=True).stdout)
    for f in sorted(git('ls-files', '--others', '--exclude-standard').split()):
        h.update(f.encode())
        h.update(open(os.path.join(REPO, f), 'rb').read())
    # the packages built since (pkg.py writes out\pkg\NAME.json at each merge) and the sysroot's libc (musl): a disk
    # made before is made again, the sources the same -- X28h's pins, built for 32-bit ARM after its disks were
    # made, were not on them (2026-12-21)
    pkg = os.path.join(OUT, 'pkg')
    names = sorted(n for n in os.listdir(pkg) if n.endswith('.json')) if os.path.isdir(pkg) else []
    for p in [os.path.join(pkg, n) for n in names] + [os.path.join(GEMX_SYSROOT, ARCH, 'usr', 'lib', 'libc.so')]:
        if os.path.exists(p):
            h.update(('%s %d\n' % (os.path.basename(p), os.stat(p).st_mtime_ns)).encode())
    return h.hexdigest()


def disk_stamp(d):
    folder = os.path.join(OUT, DISK_DIR.get(d, d))
    if d == 'iso':                          # (X24a: out\iso\gemx-VERSION-x86_64.iso, mkdisk.py's SYSTEM_VERSION)
        import re
        v = re.search(r"^SYSTEM_VERSION = '([^']+)'", open(os.path.join(HERE, 'mkdisk.py')).read(), re.M).group(1)
        return os.path.join(folder, '.gates-key'), os.path.join(folder, 'gemx-%s-x86_64.iso' % v)
    if d == 'rpi --trial':                  # (X28b: out-arm\rpi\gemx-VERSION-rpi-trial.img)
        import re
        v = re.search(r"^SYSTEM_VERSION = '([^']+)'", open(os.path.join(HERE, 'mkdisk.py')).read(), re.M).group(1)
        return os.path.join(folder, '.gates-key'), os.path.join(folder, 'gemx-%s-rpi-trial.img' % v)
    return os.path.join(folder, '.gates-key'), os.path.join(folder, 'disk.img')


def disk_current(d, key):
    stamp, img = disk_stamp(d)
    try:
        k, t = open(stamp).read().split()
        return k == key and os.path.exists(img) and t == str(int(os.path.getmtime(img)))
    except (OSError, ValueError):
        return False


def disk_built(d, key):
    stamp, img = disk_stamp(d)
    if os.path.exists(img):
        open(stamp, 'w').write('%s %d\n' % (key, int(os.path.getmtime(img))))


def run(gates, build_disks, lanes=1):
    stamp = datetime.datetime.now().strftime('%m%d-%H%M')
    logs = os.path.join(OUT, 'gates-' + stamp)
    os.makedirs(logs, exist_ok=True)
    py = [sys.executable, '-I']

    def step(name, cmd, env=None):
        log = os.path.join(logs, name + '.log')
        with open(log, 'w', encoding='utf-8', errors='replace') as f:
            rc = subprocess.run(cmd, cwd=REPO, stdout=f, stderr=subprocess.STDOUT, env=env).returncode
        last = open(log, encoding='utf-8', errors='replace').read().strip().split('\n')[-1:]
        print('%-10s %s  %s' % (name, 'ok    ' if rc == 0 else 'FAILED', (last or [''])[0][:110]), flush=True)
        return rc
    if 'ax0' in gates or any(g in APPS.split() for g in gates):
        if step('aesxcl', py + [os.path.join(HERE, 'aesxcl.py'), 'all']):
            sys.exit('gates: AESXCL did not build: ' + logs)
    if build_disks:
        key = inputs_key()
        for d in disks_for(gates):
            if disk_current(d, key):
                print('%-10s as built from these inputs: not built again' % ('mkdisk-' + d.split()[0]), flush=True)
                continue
            tool = ['mkiso.py'] if d == 'iso' else ['mkdisk.py'] + d.split()
            if step('mkdisk-' + d.replace(' ', '-'), py + [os.path.join(HERE, tool[0])] + tool[1:]):
                sys.exit('gates: the disk %s did not build: %s' % (d, logs))
            disk_built(d, key)
    if lanes > 1:
        failed = run_lanes(gates, lanes, step, py)
    else:
        failed = [g for g in gates if step(g, py + [os.path.join(REPO, 'tests', 'qemu', g + '.py')])]
    print('gates: %d of %d passed%s; logs in %s' % (len(gates) - len(failed), len(gates),
                                                   (', failed: ' + ' '.join(failed)) if failed else '', logs))
    return 1 if failed else 0


# X23: two gates at a time.  Lane 0 is out\ as ever; lane N works in out-laneN\ (base0.py's GEMX_LANE: its own
# folders, its ports +100), the disks and what the gates read beside them hard-linked there from out\ (the
# gates boot copies or snapshots, never the disk itself).  A gate with fixed host ports of its own runs alone.
SHARED = ['base0', 'boot0', 'disk0', 'dev0', 'mac0-qemu-tty0',
          os.path.join('kernel', {'x86_64': 'pc', 'aarch64': 'arm64', 'arm': 'rpi', 'i386': 'pc32', 'riscv64': 'rv64', 'riscv32': 'rv32'}[ARCH]), 'tests68k',
          os.path.join('gemx', 'gemtests')]
ALONE = {'prt0',                            # ippsim.py's printer on 8631, 8632, 9100, 9101, 15353
         'gem0d', 'app5'}                   # timed: a growbox's frames, keys' autorepeat (failed beside another gate,
                                            # passed alone, 2026-12-07)
APART = {'upd0', 'bios2', 'mac1'}           # each builds the update file (mkdisk.update: the slot's programs into
                                            # obj\gemx): one of them at a time, the other lane runs another gate


# what a gate writes beside a disk as it runs -- its copy of the disk, the firmware's variables, the host keys it saw,
# its logs and screenshots: each lane its own, never linked (a link is the same file: hat0 and another gate wrote
# one run.img, 2026-12-07)
RUN_FILES = ('run*.img', '*.qcow2', '*.fd', 'known_hosts', '*.log', '*.ppm', '*.png', '*.json', '.gates-key')


def link_lane(n):
    """out-laneN: SHARED's files hard-linked from out (again where out's file is a new one), but a run's own"""
    import fnmatch
    dst_root = OUT + '-lane%d' % n
    linked = 0
    for top in SHARED:
        src_top = os.path.join(OUT, top)
        for root, dirs, files in os.walk(src_top):
            d = os.path.join(dst_root, os.path.relpath(root, OUT))
            os.makedirs(d, exist_ok=True)
            for f in files:
                a, b = os.path.join(root, f), os.path.join(d, f)
                own = any(fnmatch.fnmatch(f, pat) for pat in RUN_FILES)
                if os.path.exists(b):
                    if not os.path.samefile(a, b):
                        if own:
                            continue
                    elif not own:
                        continue
                    os.remove(b)                # (a run's file linked before: the lane's own from now)
                if not own:
                    os.link(a, b)
                    linked += 1
        # the kernel's tree: a file gone from out (a module now built in) goes from the lane too -- else drv0 counts
        # the lane's stale modules (5599 for 5593, 2026-12-14); the disks' folders keep a lane's own images
        if top.startswith('kernel'):
            for root, dirs, files in os.walk(os.path.join(dst_root, top)):
                for f in files:
                    b = os.path.join(root, f)
                    if not os.path.exists(os.path.join(OUT, os.path.relpath(b, dst_root))):
                        os.remove(b)
    return linked


def run_lanes(gates, lanes, step, py):
    import threading
    for n in range(1, lanes):
        print('gates: out-lane%d: %d files linked' % (n, link_lane(n)), flush=True)
    todo, failed, cond = list(gates), [], threading.Condition()
    running = [None] * lanes

    def pick(n):
        """the index in todo of the gate lane n may start now, or None"""
        if any(r in ALONE for r in running):
            return None
        for i, g in enumerate(todo):
            if g in ALONE:                  # it waits for the other lanes; nothing goes past it
                return None if i or any(r for j, r in enumerate(running) if j != n) else i
            if g in APART and any(r in APART for r in running):
                continue
            return i
        return None

    def lane(n):
        env = dict(os.environ, GEMX_LANE=str(n))
        while True:
            with cond:
                # in ALL's order; a gate of ALONE waits for the other lanes, and they for it; two of APART never together
                while todo and pick(n) is None:
                    cond.wait()
                if not todo:
                    return
                g = running[n] = todo.pop(pick(n))
            rc = step(g, py + [os.path.join(REPO, 'tests', 'qemu', g + '.py')], env)
            with cond:
                running[n] = None
                if rc:
                    failed.append(g)
                cond.notify_all()
    threads = [threading.Thread(target=lane, args=(n,)) for n in range(lanes)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    return [g for g in gates if g in failed]


def main(argv):
    since, push, full, go, disks, named, lanes = 'origin/main', False, False, False, True, [], 1
    it = iter(argv)
    for a in it:
        if a == '--since':
            since = next(it, None) or sys.exit('gates: --since REF')
        elif a == '--push':
            push = True
        elif a == '--full':
            full = True
        elif a == '--run':
            go = True
        elif a == '--lanes':
            lanes = int(next(it, '0') or 0) or sys.exit('gates: --lanes N')
        elif a == '--no-disks':
            disks = False
        elif a in ALL:
            named.append(a)
        else:
            sys.exit('gates: %s: not a gate or an option (see the head of tools\\gates.py)' % a)
    if full:
        gates, why = list(ALL), 'the full set'
    elif named:
        gates, why = [g for g in ALL if g in named], 'as named'
    else:
        files = changed(since)
        gates, unknown = choose(files)
        if push:
            gates = [g for g in ALL if g in set(gates) | set(QUICK)]
        why = '%d files changed since %s%s' % (len(files), since, ', and the quick set' if push else '')
        for f in unknown:
            print('gates: %s: no area names it (the quick set for it; extend AREAS)' % f)
    print('gates (%s): %s' % (why, ' '.join(gates) or 'none'))
    if gates:
        print('disks: ' + ', '.join(disks_for(gates)))
    if go and gates:
        return run(gates, disks, lanes)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
