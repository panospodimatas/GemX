# kernel.py - build a GemX kernel on the Windows host (D1, D5; X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\kernel.py MACHINE [CMDLINE]     configure, check and build kernel\MACHINE.config
#   py -I tools\kernel.py config MACHINE [CMDLINE]   only configure and check
#   py -I tools\kernel.py diff FILE...          write patches\kbuild-win\windows-host.patch from
#                                               the unpacked tree's FILEs against the tarball
#
# The pinned source is unpacked once into D:\claudelocal\gemx\src\linux-VER, a folder with
# Windows' per-folder case sensitivity on (the tree has names that differ only in case).
# patches\linux\*.patch (the kernel's own GemX patches) and patches\kbuild-win\*.patch (what
# Kbuild needs to run on Windows; nothing in them changes the kernel that is built) are applied
# whenever they change.  The configuration is allnoconfig + kernel\gemx.config + the architecture's +
# kernel\MACHINE.config + the built-in command line; every symbol the fragments set must keep its
# value.  A machine fragment with a 'gemx-every-driver' line (pc.config: the PC's one kernel, D8) gets
# a second pass, every_driver(): every driver Linux has for the architecture as a signed module.  The build runs in D:\claudelocal\gemx\obj\kernel\MACHINE (O=) with GNU make, busybox's
# sh and the llvm-mingw tools through tools/hostw.py's environment; the image and its .config
# land in D:\claudelocal\gemx\out\kernel\MACHINE.
import difflib, hashlib, io, os, re, shutil, struct, subprocess, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, fetch, hostw, lp64  # noqa: E402

GEMX = hostw.GEMX
SRCROOT = os.path.join(GEMX, 'src')
DEFAULT_CMDLINE = 'root=PARTLABEL=GemX-A rootfstype=erofs ro rootwait console=%s init=/sbin/init' % arch.A['console']
WINPATCH = os.path.join(REPO, 'patches', 'kbuild-win', 'windows-host.patch')


def die(msg):
    sys.exit('kernel: ' + msg)


def tarball():
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'linux'][0]


def version():
    return os.path.basename(tarball())[:-len('.tar.xz')]


def patch_hash():
    """the patches' (and lp64.py's) hash: each set of patches has a tree of its own"""
    h = hashlib.sha256()
    for p in patches() + [os.path.join(HERE, 'lp64.py')]:
        h.update(open(p, 'rb').read())
    h.update(repr(LP64_HOST).encode())
    return h.hexdigest()[:16]


def srcdir():
    """the unpacked tree: D:\\claudelocal\\gemx\\src\\linux-VER-HASH -- one per set of patches, so two
    worktrees with different patches never unpack over each other's build (X16: one did, mid-build)"""
    return os.path.join(SRCROOT, version() + '-' + patch_hash()[:8])


def patches():
    out = []
    # (patches\linux-ARCH: one architecture's alone -- the Pis' VideoCore services, X18d2 -- the others' trees and
    # their hash untouched)
    for sub in ('linux', 'linux-' + arch.ARCH, 'kbuild-win'):
        d = os.path.join(REPO, 'patches', sub)
        if os.path.isdir(d):
            out += [os.path.join(d, n) for n in sorted(os.listdir(d)) if n.endswith('.patch')]
    return out


def case_sensitive(path):
    os.makedirs(path, exist_ok=True)
    r = subprocess.run(['fsutil', 'file', 'setCaseSensitiveInfo', path, 'enable'], capture_output=True, text=True)
    if r.returncode:
        die('could not make %s case-sensitive: %s' % (path, r.stdout.strip() or r.stderr.strip()))


# Kbuild's host programs whose output ends up in the kernel image (or checks it): built for the
# Windows host they get lp64.py's rewrite in the unpacked tree, as objtool does in its copy.
# Only host-side files: nothing here is compiled for the target.
LP64_HOST = [
    'scripts/mod/modpost.c', 'scripts/mod/modpost.h', 'scripts/mod/file2alias.c', 'scripts/mod/sumversion.c',
    'scripts/mod/symsearch.c', 'scripts/mod/mk_elfconfig.c', 'scripts/kallsyms.c', 'scripts/sorttable.c',
    'scripts/include/*.h', 'scripts/insert-sys-cert.c', 'arch/x86/tools/relocs*.[ch]',
    'arch/x86/boot/tools/build.c', 'arch/x86/boot/compressed/mkpiggy.c', 'arch/x86/entry/vdso/vdso2c.[ch]',
    'usr/gen_init_cpio.c',
]


def lp64_tree(src):
    import glob
    n = 0
    for pat in LP64_HOST:
        for p in sorted(glob.glob(os.path.join(src, *pat.split('/')))):
            text = open(p, encoding='utf-8', errors='surrogateescape', newline='').read()
            new = lp64.rewrite(text)
            if new != text:
                with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
                    f.write(new)
                n += 1
    return n


def links_as_copies(top):
    """The tarball's symlinks have forward-slash targets that native Windows programs can't
    follow; replace each with a copy of what it points to."""
    links = []
    for root, dirs, files in os.walk(top):
        for n in dirs + files:
            p = os.path.join(root, n)
            if os.path.islink(p):
                links.append(p)
    done = 0
    for p in links:
        target = os.path.normpath(os.path.join(os.path.dirname(p), os.readlink(p).replace('/', os.sep)))
        if not os.path.exists(target):
            continue
        os.unlink(p) if not os.path.isdir(p) else os.rmdir(p)
        if os.path.isdir(target):
            shutil.copytree(target, p, symlinks=False)
        else:
            shutil.copyfile(target, p)
        done += 1
    return done


# Windows caps a command line at 32767 characters.  atomisp (staging's Atom camera driver) names 136
# include folders, each a full path in the source tree: its compiles came to 35462 (error 87).  Clang's
# -iprefix says the folder once and -iwithprefixbefore adds each one under it, in the same order.
# Done to every tree, old or new, and only where it is missing, so the patches' hash -- and with it
# srcdir's name and every other object -- stays as it is.
SHORT_INCLUDES = [('drivers/staging/media/atomisp/Makefile', 'atomisp')]


def short_includes(src):
    for rel, var in SHORT_INCLUDES:
        p = os.path.join(src, rel)
        if not os.path.exists(p):
            continue
        t = open(p, encoding='utf-8', newline='').read()
        if '-iwithprefixbefore' in t:
            continue
        n = t.count('-I$(%s)/' % var)
        t = t.replace('-I$(%s)/' % var, '-iwithprefixbefore /')
        old = 'ccflags-y += $(INCLUDES)'
        if n == 0 or t.count(old) != 1:
            die('short_includes: %s changed upstream' % rel)
        t = t.replace(old, 'ccflags-y += -iprefix $(%s) $(INCLUDES)' % var)
        open(p, 'w', encoding='utf-8', newline='').write(t)
        print('kernel: %s: %d include folders under one -iprefix' % (rel, n))


# The device trees' list in each vendor's folder (scripts/Makefile.dtbs, arm64's every board, D8) is one
# shell command with an echo per board and, through if_changed, the same again in the .cmd file: NXP's
# freescale folder came to well over 32767 (error 87).  make writes the list itself with $(file ...), no
# shell; FORCE rewrites it each build (it is read by dtbs_install only).  Same rules as SHORT_INCLUDES.
DTBS_LIST_OLD = '$(obj)/dtbs-list: $(dtb-y) FORCE\n\t$(call if_changed,gen_order)\n'
DTBS_LIST_NEW = ('$(obj)/dtbs-list: $(dtb-y) FORCE\n'
                 '\t$(file >$@)$(foreach m,$(real-prereqs),$(file >>$@,$(if $(filter %/dtbs-list,$m),'
                 '$(file <$m),$m))) @:\n')


def short_lists(src):
    p = os.path.join(src, 'scripts', 'Makefile.dtbs')
    if not os.path.exists(p):
        return
    t = open(p, encoding='utf-8', newline='').read()
    if DTBS_LIST_NEW in t:
        return
    if t.count(DTBS_LIST_OLD) != 1:
        die('short_lists: scripts/Makefile.dtbs changed upstream')
    open(p, 'w', encoding='utf-8', newline='').write(t.replace(DTBS_LIST_OLD, DTBS_LIST_NEW))
    print('kernel: scripts/Makefile.dtbs: the device trees\' lists written by make, not a shell')


def unpack():
    """The source tree with our patches (its own folder per set of patches: srcdir)."""
    stamp = '.gemx-' + patch_hash()
    src = srcdir()
    if os.path.exists(os.path.join(src, stamp)):
        short_includes(src)
        short_lists(src)
        return src
    if os.path.isdir(src):
        print('kernel: removing a half-made tree')
        shutil.rmtree(src)
    case_sensitive(SRCROOT)
    print('kernel: unpacking %s into %s (a few minutes)' % (version(), os.path.basename(src)))
    tmp = src + '.unpack'                   # (the tarball's own folder name stays free for others)
    if os.path.isdir(tmp):
        shutil.rmtree(tmp)
    case_sensitive(tmp)
    with tarfile.open(tarball()) as t:
        t.extractall(tmp, filter='tar')
    os.rename(os.path.join(tmp, version()), src)
    os.rmdir(tmp)
    print('kernel: %d symlinks replaced by copies' % links_as_copies(src))
    for p in patches():
        print('kernel: patch %s' % os.path.relpath(p, REPO))
        r = subprocess.run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', p], cwd=src, env=hostw.env())
        if r.returncode:
            die('patch failed: ' + p)
    print('kernel: %d host-program sources rewritten for LP64' % lp64_tree(src))
    short_includes(src)
    short_lists(src)
    open(os.path.join(src, stamp), 'w').close()
    return src


def make(src, args, log=None):
    cflags, ldflags = hostw.kbuild_flags()
    cmd = ['make.exe', 'ARCH=' + arch.KARCH, 'LLVM=1', 'HOSTCFLAGS=' + cflags, 'HOSTLDFLAGS=' + ldflags] + args
    if hostw.RISCV:                         # (D52: the host's programs llvm-mingw's, the kernel GemX's LLVM's)
        # (through host\llvmw's gxwrap, as the other architectures': it links each program's name beside its .exe)
        host = os.path.join(hostw.HOST, 'llvmw')
        cmd[3:3] = ['HOSTCC=' + os.path.join(host, 'clang.exe').replace('\\', '/'),
                    'HOSTCXX=' + os.path.join(host, 'clang++.exe').replace('\\', '/')]
    env = hostw.env()
    # the banner: no Windows user or machine name, an English UTC time (busybox's date would
    # print Windows' localized time zone)
    env['KBUILD_BUILD_USER'] = 'gemx'
    env['KBUILD_BUILD_HOST'] = 'windows'
    env.setdefault('KBUILD_BUILD_TIMESTAMP', time.strftime('%a %b %d %H:%M:%S UTC %Y', time.gmtime()))
    exe = shutil.which('make.exe', path=env['PATH'])
    if log:
        with open(log, 'w', encoding='utf-8', errors='replace') as f:
            return subprocess.run([exe] + cmd[1:], cwd=src, env=env, stdout=f, stderr=subprocess.STDOUT).returncode
    return subprocess.run([exe] + cmd[1:], cwd=src, env=env).returncode


def fragments(machine, out, cmdline, extra=()):
    os.makedirs(out, exist_ok=True)
    cl = os.path.join(out, 'cmdline.config')
    with open(cl, 'w', newline='\n') as f:
        # a Kconfig string: backslashes and quotes escaped (dm-mod.create="..." has quotes)
        f.write('CONFIG_CMDLINE="%s"\n' % cmdline.replace('\\', '\\\\').replace('"', '\\"'))
        for line in extra:                  # a slot's own settings (X8d: its IPE boot policy)
            f.write(line + '\n')
    frags = [os.path.join(REPO, 'kernel', 'gemx.config'), os.path.join(REPO, 'kernel', 'arch-%s.config' % arch.ARCH),
             os.path.join(REPO, 'kernel', machine + '.config'), cl]
    for f in frags:
        if not os.path.exists(f):
            die('no ' + f)
    return frags


# D8 (X16): every driver Linux has for the architecture.  The folders whose Kconfig entries count as
# drivers: the drivers and sound trees, and the parts of net/ that are the cores of device families
# (Wi-Fi, Bluetooth, NFC, CAN, 802.15.4) -- their drivers need them.
DRIVER_DIRS = ['drivers', 'sound', 'net/wireless', 'net/mac80211', 'net/bluetooth', 'net/rfkill', 'net/nfc',
               'net/can', 'net/ieee802154', 'net/mac802154']
# fbdev's old card drivers claim the same graphics cards as DRM's (nvidiafb and nouveau, radeonfb and radeon);
# like the distributions, GemX doesn't load them, so they aren't built.  The console's options stay as the
# fragments set them.
NO_MODULES = ['drivers/video/fbdev']
KEEP = ['drivers/video']
# tests, debugging aids and build checks are not drivers; evbug logs every key pressed
DENY = re.compile(r'DEBUG|(^|_)TESTS?($|_)|SELFTEST|KUNIT|COMPILE_TEST|WERROR|FAULT_INJECT|EVBUG|VERBOSE')
# the SoC families an architecture's kernel can run on (arm64's ARCH_* entries): every one turned on, so
# their clocks, pins, power domains and interrupt controllers are there and every board's device tree is
# built (the 'dtbs' target builds the trees of the families turned on)
PLATFORMS = {'arm64': ['arch/arm64/Kconfig.platforms']}
# On such an architecture a board also needs drivers Kconfig makes bool, not tristate: a SoC's IOMMU (Rockchip's
# display driver depends on it), PCIe host, pins, clocks, timers, its serial port's console.  Every bool that
# depends on a SoC family (an ARCH_* in its 'depends on') is turned on, and every bool the kernel's own
# defconfig for the architecture turns on (what its maintainers found the boards need).
DEFCONFIG = {'arm64': 'arch/arm64/configs/defconfig'}


def kconfig_entries(src):
    """Every config and menuconfig entry in DRIVER_DIRS' Kconfig files and the architecture's PLATFORMS
    file: {symbol: (type, prompted, menuconfig, dir, selects, soc)}, soc true when it depends on a SoC family;
    entries inside a choice are left out (their defaults pick one)."""
    found = {}
    walks = []
    for top in DRIVER_DIRS:
        for root, dirs, files in os.walk(os.path.join(src, *top.split('/'))):
            walks.append((root, [n for n in files if n.startswith('Kconfig')]))
    for f in PLATFORMS.get(arch.KARCH, []):
        walks.append((os.path.join(src, *os.path.dirname(f).split('/')), [os.path.basename(f)]))
    for root, names in walks:
        rel = os.path.relpath(root, src).replace('\\', '/')
        for n in names:
            cur, choice = None, 0
            for line in open(os.path.join(root, n), encoding='utf-8', errors='replace'):
                s = line.strip()
                m = re.match(r'(menuconfig|config)\s+(\w+)$', s)
                if m:
                    cur = [m.group(2), None, False, m.group(1) == 'menuconfig', rel, set(), False]
                    if not choice:
                        found.setdefault(cur[0], cur)
                    continue
                if re.match(r'(choice|endchoice|menu|endmenu|if|endif|comment|source)\b', s):
                    choice += 1 if s.startswith('choice') else -1 if s.startswith('endchoice') else 0
                    cur = None
                    continue
                if cur is None:
                    continue
                m = re.match(r'(bool|tristate|def_bool|def_tristate)\b\s*(.*)', s)
                if m and cur[1] is None:
                    cur[1] = m.group(1).replace('def_', '')
                    # (a prompt in either quotes: IPMI's and some USB gadgets' are in single ones)
                    cur[2] = cur[2] or (not m.group(1).startswith('def_') and m.group(2)[:1] in ('"', "'"))
                elif s.startswith('prompt'):
                    cur[2] = True
                elif s.startswith('select '):
                    cur[5].add(s.split()[1])
                elif s.startswith('depends on') and re.search(r'\bARCH_\w+', s):
                    cur[6] = True
    return {k: tuple(v[1:]) for k, v in found.items()}


def every_driver(src, obj, out, frags):
    """The second pass for a gemx-every-driver machine: the first pass's .config kept for the rest of
    the kernel; in DRIVER_DIRS every driver with a prompt a module, every menu of drivers on, everything
    else there at Kconfig's own default (alldefconfig), and the fragments over it all again."""
    entries = kconfig_entries(src)
    inside = lambda d, dirs: any(d == p or d.startswith(p + '/') for p in dirs)
    mine, off = set(), set()
    for fr in frags:
        for line in open(fr, encoding='utf-8'):
            m = re.match(r'(CONFIG_\w+)=(\w*)', line.strip())
            if m:
                mine.add(m.group(1)[7:])
                if m.group(2) == 'n':
                    off.add(m.group(1)[7:])
    lines = []
    for line in open(os.path.join(obj, '.config'), encoding='utf-8'):
        m = re.match(r'(?:# )?CONFIG_(\w+)[= ]', line)
        if m and m.group(1) in entries and not inside(entries[m.group(1)][3], KEEP) and m.group(1) not in mine:
            continue                        # a driver's symbol: to its default or a module below
        lines.append(line.rstrip('\n'))
    # what selects them, through any number of selects (LP5521 selects LP55XX_COMMON, which selects the
    # firmware helper)
    grew = True
    while grew:
        grew = False
        for sym, e in entries.items():
            if sym not in off and e[4] & off:
                off.add(sym)
                grew = True
    defc = set()
    if arch.KARCH in DEFCONFIG:
        for line in open(os.path.join(src, *DEFCONFIG[arch.KARCH].split('/')), encoding='utf-8'):
            m = re.match(r'CONFIG_(\w+)=y$', line.strip())
            if m:
                defc.add(m.group(1))
    socs = arch.KARCH in PLATFORMS
    nm = nb = 0
    refused = []
    for sym, (typ, prompted, menu, d, sel, soc) in sorted(entries.items()):
        if sym in mine or not prompted or DENY.search(sym) or inside(d, KEEP):
            continue
        if sel & off:                       # it would turn on what the fragments keep off (ublk: io_uring)
            refused.append('%s (%s)' % (sym, ' '.join(sorted(sel & off))))
            lines.append('CONFIG_%s=n' % sym)     # off, not at its default (DELL_RBU's is m)
            continue
        if typ == 'tristate' and not inside(d, NO_MODULES):
            lines.append('CONFIG_%s=m' % sym)     # HD Audio's codecs too: INIT loads them before a controller
            nm += 1
        elif typ == 'bool' and (menu or d.startswith('arch/') or sym.startswith('ARCH_')      # a menu of drivers, a SoC
                                or (socs and (soc or sym in defc))):       # a SoC's own, or the defconfig's
            lines.append('CONFIG_%s=y' % sym)
            nb += 1
    for fr in frags:
        lines += [l.rstrip('\n') for l in open(fr, encoding='utf-8')]
    allc = os.path.join(out, 'allconfig-drivers')
    open(allc, 'w', newline='\n').write('\n'.join(lines) + '\n')
    fw = lambda p: p.replace('\\', '/')
    log = os.path.join(out, 'config-drivers.log')
    if make(src, ['O=' + fw(obj), 'KCONFIG_ALLCONFIG=' + fw(allc), 'alldefconfig'], log):
        print(open(log, encoding='utf-8', errors='replace').read()[-3000:])
        die('the every-driver configuration failed')
    print('kernel: every driver: %d drivers asked for as modules, %d menus of drivers on' % (nm, nb))
    if refused:
        print('kernel: left out, they turn on what GemX keeps off: ' + ', '.join(refused))


def every_driver_machine(machine):
    """kernel\\MACHINE.config asks for every driver (its 'gemx-every-driver' line: the PC's, D8)"""
    f = os.path.join(REPO, 'kernel', machine + '.config')
    return os.path.exists(f) and 'gemx-every-driver' in open(f, encoding='utf-8').read()


def configure(machine, cmdline, extra=()):
    src = unpack()
    obj = os.path.join(arch.OBJ, 'kernel', machine)
    out = os.path.join(arch.OUT, 'kernel', machine)
    frags = fragments(machine, out, cmdline, extra)
    allc = os.path.join(out, 'allconfig')
    with open(allc, 'w', newline='\n') as f:
        for fr in frags:
            f.write(open(fr, encoding='utf-8').read())
    if not os.path.isdir(obj):
        case_sensitive(obj)                 # output files may differ only in case too
    fw = lambda p: p.replace('\\', '/')
    if make(src, ['O=' + fw(obj), 'KCONFIG_ALLCONFIG=' + fw(allc), 'allnoconfig'], os.path.join(out, 'config.log')):
        print(open(os.path.join(out, 'config.log'), encoding='utf-8', errors='replace').read()[-3000:])
        die('configuration failed')
    if every_driver_machine(machine):
        every_driver(src, obj, out, frags)
    cfg = {}
    for line in open(os.path.join(obj, '.config'), encoding='utf-8'):
        m = re.match(r'(CONFIG_\w+)=(.*)', line)
        if m:
            cfg[m.group(1)] = m.group(2)
    # what the fragments want, a later fragment's value winning as in the merge (arch-arm.config turns
    # off what 32-bit ARM hasn't: 64BIT, KASLR, ThinLTO -- X18)
    want = {}
    for fr in frags:
        for line in open(fr, encoding='utf-8'):
            m = re.match(r'(CONFIG_\w+)=(.*)', line.strip())
            if m:
                want[m.group(1)] = m.group(2)
    bad = []
    for sym, val in want.items():
        got = cfg.get(sym)
        if val == 'n':
            if got in ('y', 'm'):
                bad.append('%s should be off but is %s' % (sym, got))
        elif got != val:
            bad.append('%s=%s wanted, got %s' % (sym, val, got or '(not set)'))
    for b in bad:
        print('kernel: ' + b)
    if bad:
        die('configuration check FAILED')
    ny = sum(1 for v in cfg.values() if v == 'y')
    nm = sum(1 for v in cfg.values() if v == 'm')
    print('kernel: configuration checked (%d built in, %d modules)' % (ny, nm))
    shutil.copyfile(os.path.join(obj, '.config'), os.path.join(out, 'config'))
    return src, obj, out, nm


def objtool(src, obj):
    """objtool for the Windows host, straight from the kernel tree's sources (tools/objtool/Build,
    tools/objtool/arch/x86/Build, tools/lib/subcmd/Build) with llvm-mingw, libelf and winhost.
    Kbuild's own way (tools/build) partially links with ld -r, which COFF can't do.  Only the PC's
    kernel has it (arm64 has no objtool, X13a)."""
    if not arch.A['objtool']:
        return
    out = os.path.join(obj, 'tools', 'objtool')
    o_dir = os.path.join(out, 'win')
    # objtool assumes LP64 (long = 64 bits); Windows is LLP64.  Compile a copy of its sources
    # rewritten by lp64.py; system headers stay as they are.
    t = os.path.join(o_dir, 'tools')
    for sub in ('objtool', 'include', 'lib', os.path.join('arch', 'x86')):
        for root, dirs, files in os.walk(os.path.join(src, 'tools', sub)):
            rel = os.path.relpath(root, os.path.join(src, 'tools'))
            dst = os.path.join(t, rel)
            os.makedirs(dst, exist_ok=True)
            for n in files:
                a, b = os.path.join(root, n), os.path.join(dst, n)
                if os.path.exists(b) and os.path.getmtime(b) >= os.path.getmtime(a):
                    continue
                if n.endswith(('.c', '.h')):
                    text = open(a, encoding='utf-8', errors='surrogateescape', newline='').read()
                    with open(b, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
                        f.write(lp64.rewrite(text))
                else:
                    shutil.copyfile(a, b)
    inc = os.path.join(o_dir, 'include')
    os.makedirs(os.path.join(inc, 'subcmd'), exist_ok=True)
    os.makedirs(os.path.join(o_dir, 'arch', 'x86', 'lib'), exist_ok=True)
    for h in os.listdir(os.path.join(t, 'lib', 'subcmd')):
        if h.endswith('.h'):
            shutil.copyfile(os.path.join(t, 'lib', 'subcmd', h), os.path.join(inc, 'subcmd', h))
    # the instruction attribute tables, as arch/x86/Build makes them
    inat = os.path.join(o_dir, 'arch', 'x86', 'lib', 'inat-tables.c')
    with open(inat, 'wb') as f:
        r = subprocess.run([os.path.join(hostw.BIN, 'busybox.exe'), 'awk', '-f', os.path.join(t, 'arch', 'x86', 'tools', 'gen-insn-attr-x86.awk'),
                            os.path.join(t, 'arch', 'x86', 'lib', 'x86-opcode-map.txt')], stdout=f, env=hostw.env())
    if r.returncode:
        die('inat-tables.c failed')
    sources = [os.path.join(t, 'objtool', s) for s in (
        'weak.c', 'check.c', 'special.c', 'builtin-check.c', 'elf.c', 'objtool.c', 'orc_gen.c', 'orc_dump.c',
        'arch/x86/special.c', 'arch/x86/decode.c', 'arch/x86/orc.c')]
    sources += [os.path.join(t, 'lib', s) for s in ('string.c', 'ctype.c', 'str_error_r.c', 'rbtree.c')]
    sources += [os.path.join(t, 'lib', 'subcmd', s + '.c') for s in (
        'exec-cmd', 'help', 'pager', 'parse-options', 'run-command', 'sigchain', 'subcmd-config')]
    # -mno-ms-bitfields: GCC's (Linux's) bitfield layout; MinGW's default makes the packed
    # struct orc_entry 8 bytes instead of 6 and the kernel rejects the ORC table
    flags = ['-O2', '-g0', '-std=gnu11', '-D_GNU_SOURCE', '-DBUILD_ORC', '-mno-ms-bitfields', '-Wshorten-64-to-32',
             '-Wno-format', '-Wno-pointer-sign',
             '-isystem', hostw.HINC, '-include', 'winhost.h',
             '-I' + os.path.join(t, 'include'), '-I' + os.path.join(t, 'include', 'uapi'),
             '-I' + os.path.join(t, 'arch', 'x86', 'include', 'uapi'), '-I' + os.path.join(t, 'arch', 'x86', 'include'),
             '-I' + os.path.join(t, 'objtool', 'include'), '-I' + os.path.join(t, 'objtool', 'arch', 'x86', 'include'),
             '-I' + inc, '-I' + os.path.dirname(inat)]
    objs = []
    fstamp = os.path.join(o_dir, 'flags.txt')       # new flags: compile everything again
    same_flags = os.path.exists(fstamp) and open(fstamp).read() == repr(flags)
    for s in sources:
        o = os.path.join(o_dir, os.path.relpath(s, t).replace('\\', '_').replace('/', '_')[:-2] + '.o')
        if not same_flags or not os.path.exists(o) or os.path.getmtime(o) < os.path.getmtime(s):
            r = subprocess.run([hostw.CC] + flags + ['-c', s, '-o', o])
            if r.returncode:
                die('objtool: %s failed' % os.path.relpath(s, src))
        objs.append(o)
    open(fstamp, 'w').write(repr(flags))
    exe = os.path.join(out, 'objtool.exe')
    alias = os.path.join(out, 'objtool')           # the name Kbuild runs
    libs = [os.path.join(hostw.LIB, 'binmode.o'), os.path.join(hostw.LIB, 'libelf.a'), os.path.join(hostw.LIB, 'libwinhost.a')]
    # Kbuild makes every object depend on objtool's time (cmd_gen_objtooldep): linking it again on each
    # configure -- each disk, each update -- compiled the whole kernel again, 3 hours a time
    if os.path.exists(exe) and os.path.exists(alias) and all(os.path.getmtime(o) <= os.path.getmtime(exe) for o in objs + libs):
        return
    r = subprocess.run([hostw.CC, '-o', exe] + objs + libs)
    if r.returncode:
        die('objtool: link failed')
    if os.path.exists(alias):
        os.remove(alias)
    os.link(exe, alias)
    print('kernel: objtool built for Windows')


def modules(machine):
    """MACHINE's modules built (make modules, incremental) and installed for the slot, before the
    image: the configuration's command line is the default one until build() sets the slot's.  With
    every driver on an architecture with PLATFORMS (arm64), every board's device tree too (D8)."""
    if once_here():
        src, obj, out, nm = once(machine, True)
        if nm:
            modules_install(src, obj, out)
        return
    src, obj, out, nm = configure(machine, DEFAULT_CMDLINE)
    if not nm:
        return
    objtool(src, obj)
    fw = lambda p: p.replace('\\', '/')
    # vmlinux first: modpost checks the modules against vmlinux's exports (vmlinux.symvers), which a
    # `make modules` alone leaves as the last build had them -- an option newly built in (the sound core,
    # nf_conntrack) was then "undefined" for its modules
    trees = every_driver_machine(machine) and arch.KARCH in PLATFORMS
    if make(src, ['-s', 'O=' + fw(obj), '-j' + str(os.cpu_count() or 4), 'vmlinux', 'modules'] + (['dtbs'] if trees else [])):
        die('the modules failed')
    if trees:
        print('kernel: %d device trees' % device_trees(obj, out))
    modules_install(src, obj, out)


# X23: the PC's kernel built once.  A slot's kernel differs from the next only in its built-in command line
# (its dm-verity table) and IPE's boot policy (its root hash); a new CONFIG_CMDLINE re-linked the whole
# ThinLTO kernel, 17 to 95 minutes, seven times and more a regression.  Now the kernel is built with
# placeholders of a fixed size for the two, and a slot's kernel is that build with its own text written over
# them -- vmlinux's copies (setup.c's builtin_cmdline, IPE's boot_policy.c) and the EFI stub's (x86-stub.c's
# parse_options, file.c's UTF-16 one) -- its bzImage made again from the patched vmlinux by Kbuild's own saved
# commands (.cmd files: objcopy, gzip, mkpiggy, the stub's link, setup, a few seconds).  The kernel a slot
# boots holds exactly its command line and its policy, as before; the checks are the same.  A build whose
# inputs did not change is not run at all (make alone took 10 minutes to find nothing to do), and its banner
# time stays the first build's (KBUILD_BUILD_TIMESTAMP: a new time re-linked everything too).
CMDLINE_ROOM = 1536                         # the longest command line a slot may have (COMMAND_LINE_SIZE 2048)
POLICY_ROOM = 2048                          # IPE's boot policy, padded with empty lines (the parser skips them)
CMDLINE_MARK = 'gemx.cmdline-placeholder='
POLICY_MARK = 'policy_name=gemx-policy-placeholder'
# once()'s inputs are the fragments, the patched tree, the placeholders and the toolchain; a change here to how the
# kernel is configured or built (configure, every_driver, objtool, make()'s arguments) counts up ONCE_RECIPE
ONCE_RECIPE = 1
# a kernel without a policy of its own (boot0, disk0): IPE allows everything, as with none
OPEN_POLICY = 'policy_name=GemX-open policy_version=0.8.0\nDEFAULT action=ALLOW\n'


def once_here():
    """the kernel built once: the PC's (x86-64) only; the other architectures build each command line"""
    return arch.ARCH == 'x86_64'


def placeholder_cmdline():
    return CMDLINE_MARK + 'Q' * (CMDLINE_ROOM - len(CMDLINE_MARK))


def placeholder_policy():
    p = POLICY_MARK + ' policy_version=0.0.0\nDEFAULT action=ALLOW\n'
    return p + '\n' * (POLICY_ROOM - len(p))


def once(machine, with_modules):
    """MACHINE's kernel with the placeholders, built only when its inputs changed; returns configure()'s
    (src, obj, out, number of modules)."""
    import json
    src = unpack()
    obj = os.path.join(arch.OBJ, 'kernel', machine)
    out = os.path.join(arch.OUT, 'kernel', machine)
    if not os.path.isdir(obj):
        case_sensitive(obj)
    pol = os.path.join(obj, 'gemx-ipe.pol')     # beside the objects, named relatively (a D: would read as a rule)
    ptext = placeholder_policy()
    if not os.path.exists(pol) or open(pol, encoding='utf-8', newline='').read() != ptext:
        open(pol, 'w', encoding='utf-8', newline='\n').write(ptext)     # its time is make's input: kept when the same
    cmdline = placeholder_cmdline()
    extra = ['CONFIG_IPE_BOOT_POLICY="gemx-ipe.pol"']
    h = hashlib.sha256()
    for f in fragments(machine, out, cmdline, extra):
        h.update(open(f, 'rb').read())
    h.update(repr((ONCE_RECIPE, os.path.basename(src), patch_hash(), ptext, hostw.LLVMW, hostw.CC, machine)).encode())
    key = h.hexdigest()
    image = os.path.join(obj, *arch.A['image'].split('/'))
    stampf = os.path.join(obj, '.gemx-once')
    try:
        old = json.load(open(stampf))
    except (OSError, ValueError):
        old = {}
    same = old.get('key') == key
    if same and (old.get('modules') or not with_modules) and os.path.exists(image) and os.path.exists(os.path.join(obj, 'vmlinux')):
        print('kernel: inputs as at %s: not built again' % old['time'])
        os.makedirs(out, exist_ok=True)
        shutil.copyfile(os.path.join(obj, '.config'), os.path.join(out, 'config'))
        return src, obj, out, old['nm']
    if os.path.exists(stampf):
        os.remove(stampf)
    ts = old['time'] if same else time.strftime('%a %b %d %H:%M:%S UTC %Y', time.gmtime())
    os.environ['KBUILD_BUILD_TIMESTAMP'] = ts
    try:
        src, obj, out, nm = configure(machine, cmdline, extra)
        objtool(src, obj)
        targets = [arch.A['image_name'], 'vmlinux'] + (['modules'] if nm and with_modules else [])
        start = time.time()
        if make(src, ['-s', 'O=' + obj.replace('\\', '/'), '-j' + str(os.cpu_count() or 4)] + targets):
            die('the build failed')
        print('kernel: built once in %d s (the placeholders\' kernel%s)' % (time.time() - start, ', modules' if 'modules' in targets else ''))
    finally:
        del os.environ['KBUILD_BUILD_TIMESTAMP']
    json.dump({'key': key, 'time': ts, 'modules': bool(with_modules or not nm), 'nm': nm}, open(stampf, 'w'))
    return src, obj, out, nm


def put(data, old, new, n, what):
    """old's n places in data written over with new, NULs after it"""
    if len(new) > len(old):
        die('%s: %d bytes, room for %d' % (what, len(new), len(old)))
    new = new + bytes(len(old) - len(new))
    found = []
    i = data.find(old)
    while i >= 0:
        found.append(i)
        i = data.find(old, i + 1)
    if len(found) != n:
        die('%s: the placeholder %d times, %d wanted' % (what, len(found), n))
    for i in found:
        data[i:i + len(old)] = new


def replay(work, target):
    """target made again in work by the command Kbuild saved for it (its .cmd file)"""
    d, f = os.path.split(target)
    line = open(os.path.join(work, d, '.' + f + '.cmd'), encoding='utf-8').readline()
    cmd = line.split(' := ', 1)[1].rstrip('\n').replace('$(pound)', '#').replace('$$', '$')
    r = subprocess.run([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', '-c', cmd], cwd=work, env=hostw.env())
    if r.returncode:
        die('%s: %s failed' % (work, target))


def slot_image(obj, out, cmdline, policy):
    """out\\bzImage: the kernel built once with cmdline and policy in place of the placeholders"""
    if '\n' in cmdline or '\0' in cmdline:
        die('a command line of one line')
    work = os.path.join(out, 'image')
    if os.path.isdir(work):
        hostw.rmtree(work)
    # (the EFI stub's lib.a is a thin archive: its objects beside it, by name)
    for d in ('arch/x86/boot', 'include/generated', 'arch/x86/include/generated', 'drivers/firmware/efi/libstub'):
        shutil.copytree(os.path.join(obj, *d.split('/')), os.path.join(work, *d.split('/')))
    ph = placeholder_cmdline().encode()
    pp = placeholder_policy().encode()
    pol = policy.encode()
    pol += b'\n' * (len(pp) - len(pol))         # newlines, not NULs: the policy's length may be a constant
    data = bytearray(open(os.path.join(obj, 'vmlinux'), 'rb').read())
    put(data, ph, cmdline.encode(), 1, 'vmlinux\'s command line')
    put(data, pp, pol, 1, 'vmlinux\'s IPE policy')
    open(os.path.join(work, 'vmlinux'), 'wb').write(data)
    b = 'arch/x86/boot/'
    for t in ('compressed/vmlinux.bin', 'compressed/vmlinux.bin.gz', 'compressed/piggy.S', 'compressed/piggy.o',
              'compressed/vmlinux'):
        replay(work, b + t)
    stub = os.path.join(work, *(b + 'compressed/vmlinux').split('/'))
    data = bytearray(open(stub, 'rb').read())
    put(data, ph, cmdline.encode(), 1, 'the EFI stub\'s command line')
    # file.c's UTF-16 copy (its initrd= loader): in the stub only where that code is linked -- not the PC's
    # (file.o holds it, compressed/vmlinux and vmlinux do not: konce, 2026-12-07)
    u16 = placeholder_cmdline().encode('utf-16-le')
    if data.count(u16):
        put(data, u16, cmdline.encode('utf-16-le'), 1, 'the EFI stub\'s UTF-16 command line')
    open(stub, 'wb').write(data)
    for t in ('vmlinux.bin', 'zoffset.h', 'header.o', 'setup.elf', 'setup.bin', 'bzImage'):
        replay(work, b + t)
    shutil.copyfile(os.path.join(work, *(b + 'bzImage').split('/')), os.path.join(out, 'bzImage'))
    hostw.rmtree(work)


def build(machine, cmdline, ipe_policy=None, with_modules=True):
    """bzImage (arm64: Image) with cmdline built in; ipe_policy: IPE's boot policy's text, built in too (X8d: a slot's);
    with_modules False: the image alone (a slot's own kernel; its modules are modules()' already)"""
    if once_here():
        start = time.time()
        src, obj, out, nm = once(machine, with_modules)
        slot_image(obj, out, cmdline, ipe_policy or OPEN_POLICY)
        if nm and with_modules:
            modules_install(src, obj, out)
        print('kernel: built in %d s: %s (%d bytes)' % (time.time() - start, os.path.join(out, 'bzImage'),
                                                      os.path.getsize(os.path.join(out, 'bzImage'))))
        return
    extra = []
    if ipe_policy:
        pobj = os.path.join(arch.OBJ, 'kernel', machine)
        os.makedirs(pobj, exist_ok=True)
        # beside the build's objects, named relatively: a D: in a make target would read as a rule
        open(os.path.join(pobj, 'gemx-ipe.pol'), 'w', newline='\n').write(ipe_policy)
        extra.append('CONFIG_IPE_BOOT_POLICY="gemx-ipe.pol"')
    src, obj, out, nm = configure(machine, cmdline, extra)
    objtool(src, obj)
    fw = lambda p: p.replace('\\', '/')
    jobs = str(os.cpu_count() or 4)
    image = arch.A['image_name']            # bzImage, arm64's Image (both UEFI programs: the EFI stub)
    dtbs = arch.A.get('dtbs', [])           # the boards' device trees (the 32-bit Pis' firmware loads one, X18)
    targets = [image] + dtbs + (['modules'] if nm and with_modules else [])
    start = time.time()
    if make(src, ['-s', 'O=' + fw(obj), '-j' + jobs] + targets):
        die('the build failed')
    took = time.time() - start
    shutil.copyfile(os.path.join(obj, *arch.A['image'].split('/')), os.path.join(out, image))
    for d in dtbs:
        os.makedirs(os.path.join(out, 'dtbs'), exist_ok=True)
        shutil.copyfile(os.path.join(obj, 'arch', arch.A['ksrc'], 'boot', 'dts', *d.split('/')),
                        os.path.join(out, 'dtbs', os.path.basename(d)))
    if nm and with_modules:
        modules_install(src, obj, out)
    print('kernel: built in %d s: %s (%d bytes)' % (took, os.path.join(out, image),
                                                  os.path.getsize(os.path.join(out, image))))


def device_trees(obj, out):
    """Every board's device tree and overlay the build made (D8 on arm64: /System/Drivers/DeviceTrees),
    in their vendors' folders, copied to out/MACHINE/dtbs fresh; returns how many."""
    top = os.path.join(obj, 'arch', arch.A['ksrc'], 'boot', 'dts')
    dest = os.path.join(out, 'dtbs')
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    n = 0
    for root, dirs, files in os.walk(top):
        for f in files:
            if f.endswith(('.dtb', '.dtbo')):
                d = os.path.join(dest, os.path.relpath(root, top))
                os.makedirs(d, exist_ok=True)
                shutil.copyfile(os.path.join(root, f), os.path.join(d, f))
                n += 1
    return n


def modinfo(ko):
    """A module's .modinfo section: (key, value) pairs, in order."""
    data = open(ko, 'rb').read()
    if data[4] == 1:                        # a 32-bit ELF (32-bit ARM's, X18): the same fields, 4-byte ones
        shoff = struct.unpack_from('<I', data, 0x20)[0]
        shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
        secs = [struct.unpack_from('<IIIIIIIIII', data, shoff + i * shentsize) for i in range(shnum)]
    else:
        shoff = struct.unpack_from('<Q', data, 0x28)[0]
        shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x3a)
        secs = [struct.unpack_from('<IIQQQQIIQQ', data, shoff + i * shentsize) for i in range(shnum)]
    strtab = secs[shstrndx]
    name = lambda s: data[strtab[4] + s[0]:data.index(b'\0', strtab[4] + s[0])].decode()
    for s in secs:
        if name(s) == '.modinfo':
            raw = data[s[4]:s[4] + s[5]]
            return [tuple(e.decode('utf-8', 'replace').split('=', 1)) for e in raw.split(b'\0') if b'=' in e]
    return []


def modules_install(src, obj, out):
    """The modules of modules.order, each signed with Kbuild's own sign-file and key (what
    modules_install does with MODULE_SIG_ALL; modules_install itself refuses a path with a drive
    colon, and there is no depmod on Windows), put flat into out/MACHINE/modules for
    /System/Modules with the two files INIT reads (no kmod): modules.alias ("alias PATTERN NAME")
    and modules.dep ("NAME: DEP ...")."""
    dest = os.path.join(out, 'modules')
    os.makedirs(dest, exist_ok=True)
    sign = os.path.join(obj, 'scripts', 'sign-file.exe')
    key = os.path.join(obj, 'certs', 'signing_key.pem')
    cert = os.path.join(obj, 'certs', 'signing_key.x509')
    zst = 'CONFIG_MODULE_COMPRESS_ZSTD=y\n' in open(os.path.join(obj, '.config'), encoding='utf-8').read()
    if zst:
        from compression import zstd       # Python 3.14's own
    todo = []
    for line in open(os.path.join(obj, 'modules.order'), encoding='utf-8'):
        rel = line.strip()
        if rel:
            todo.append((rel, os.path.join(obj, *rel[:-2].split('/')) + '.ko'))

    def one(item):
        """(name, aliases, deps, unpacked size, signed now): a module signed (and compressed) unless the
        installed one is newer than the build's (D8: thousands of them, each disk would sign them again)"""
        rel, ko = item
        info = modinfo(ko)
        name = dict(info).get('name', os.path.basename(ko)[:-3]).replace('-', '_')
        signed = os.path.join(dest, name + '.ko')
        final = signed + ('.zst' if zst else '')
        done = os.path.exists(final) and os.path.getmtime(final) >= os.path.getmtime(ko)
        size = 0
        if not done:
            r = subprocess.run([sign, 'sha512', key, cert, ko, signed], env=hostw.env(), capture_output=True, text=True)
            if r.returncode or not open(signed, 'rb').read().endswith(b'~Module signature appended~\n'):
                raise RuntimeError('signing %s failed: %s' % (rel, r.stdout + r.stderr))
            if zst:                         # D8: signed, then compressed; the kernel unpacks it (MODULE_DECOMPRESS)
                data = open(signed, 'rb').read()
                open(final + '.tmp', 'wb').write(zstd.compress(data, level=19))
                os.replace(final + '.tmp', final)
                os.remove(signed)
                size = len(data)
        dep = [d.replace('-', '_') for d in dict(info).get('depends', '').split(',') if d]
        # an alias with a space (MediaTek's sound cards name themselves "mt2701 cs42448 soc card") matches
        # no device's MODALIAS, and INIT's "alias PATTERN NAME" would read its second word as the module
        return (name, ['alias %s %s' % (v, name) for k, v in info if k == 'alias' and not any(c.isspace() for c in v)],
                '%s:%s' % (name, ''.join(' ' + d for d in dep)), size, not done)

    import concurrent.futures
    try:
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as ex:
            results = list(ex.map(one, todo))
    except RuntimeError as e:
        die(str(e))
    aliases = [a for r in results for a in r[1]]
    deps = [r[2] for r in results]
    keep = set(r[0] + ('.ko.zst' if zst else '.ko') for r in results) | {'modules.alias', 'modules.dep'}
    for n in os.listdir(dest):              # modules no longer built
        if n not in keep:
            os.remove(os.path.join(dest, n))
    open(os.path.join(dest, 'modules.alias'), 'w', newline='\n').write('\n'.join(aliases) + '\n')
    open(os.path.join(dest, 'modules.dep'), 'w', newline='\n').write('\n'.join(deps) + '\n')
    fresh = sum(1 for r in results if r[4])
    if len(deps) > 50:
        size = sum(os.path.getsize(os.path.join(dest, n)) for n in os.listdir(dest))
        print('kernel: %d modules (%d signed now)%s, %d aliases, %d MB' % (
            len(deps), fresh, ' zstd-compressed' if zst else '', len(aliases), size >> 20))
    else:
        print('kernel: %d modules signed and installed (%s), %d aliases' % (len(deps), ' '.join(
            d.split(':')[0] for d in deps), len(aliases)))


def diff(files):
    """windows-host.patch: the named files of the unpacked tree against the pristine tarball."""
    src = srcdir()
    ver = version()
    chunks = []
    with tarfile.open(tarball()) as t:
        for rel in sorted(set(f.replace('\\', '/') for f in files)):
            old = t.extractfile(ver + '/' + rel).read().decode('utf-8').splitlines(keepends=True)
            new = open(os.path.join(src, rel), encoding='utf-8', newline='').read().splitlines(keepends=True)
            d = list(difflib.unified_diff(old, new, 'a/' + rel, 'b/' + rel))
            if d:
                chunks.append(''.join(d))
    os.makedirs(os.path.dirname(WINPATCH), exist_ok=True)
    head = ('# windows-host.patch - what Kbuild needs to run on the Windows host (tools/kernel.py diff)\n'
            '# Nothing here changes the kernel that is built.\n')
    with open(WINPATCH, 'w', encoding='utf-8', newline='\n') as f:
        f.write(head + ''.join(chunks))
    print('kernel: %s (%d files)' % (os.path.relpath(WINPATCH, REPO), len(chunks)))


def main(argv):
    if not argv:
        die('usage: kernel.py [config] MACHINE [CMDLINE] | diff FILE...')
    if argv[0] == 'diff':
        diff(argv[1:])
    elif argv[0] == 'config':
        configure(argv[1], argv[2] if len(argv) > 2 else DEFAULT_CMDLINE)
    else:
        build(argv[0], argv[1] if len(argv) > 1 else DEFAULT_CMDLINE)


if __name__ == '__main__':
    main(sys.argv[1:])
