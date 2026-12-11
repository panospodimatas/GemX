# gemx.py - GemX's own libraries, built for GemX on the Windows host (X3)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gemx.py libtos       lib/tos -> D:\claudelocal\gemx\out\gemx\tos:
#                                    libtos.so.0 (and libtos.so for links), include\ (osbind.h ...)
#   py -I tools\gemx.py emucon       cli/ -> out\gemx\emucon\EmuCon (/System/GEM/bin)
#   py -I tools\gemx.py gem          gem/ -> out\gemx\gem: libvdi, libaes, libgem, GEM.PRG
#
# The flags are every GemX program's (plan section 9, tools/pkg.py's environment), with
# -Wall -Wextra -Werror.  libtos goes in /System/GEM/lib (D26), where musl's loader looks
# (patches/musl/gemx-paths.patch); tools/userland.py puts it in the slot (gemx-tos).
import contextlib, functools, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw, pkg  # noqa: E402

OUT = os.path.join(arch.OUT, 'gemx')         # (GEMX_ARCH's, X13a)
OBJ = os.path.join(arch.OBJ, 'gemx')
WARN = ['-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter']


def die(msg):
    sys.exit('gemx: ' + msg)


# X23: two gates at a time (tools/gates.py --lanes 2) share OBJ and OUT.  libtos() and gem() began with an empty
# folder each time, so one lane's build took away the objects, headers and libraries the other lane was compiling or
# linking against (gem0a, tos0, tos1, upd0: 2026-12-07).  Now (1) a build is skipped when its inputs' contents are
# those of the last one (the key in .inputs beside its output; a file only touched is no change), and (2) every build
# step holds one lock, so a second waits for the first and then finds it done.  GEMX_REBUILD=1 builds all the same.
_held, _lockf = 0, None


@contextlib.contextmanager
def locked():
    """one gemx build at a time, across processes; again in the same process is no wait"""
    global _held, _lockf
    if not _held:
        os.makedirs(OBJ, exist_ok=True)
        _lockf = open(os.path.join(OBJ, '.build-lock'), 'a+b')
        hold(_lockf)
    _held += 1
    try:
        yield
    finally:
        _held -= 1
        if not _held:
            unhold(_lockf)
            _lockf.close()
            _lockf = None


def one_at_a_time(fn):
    @functools.wraps(fn)
    def w(*a, **k):
        with locked():
            return fn(*a, **k)
    return w


def inputs_key(paths, extra=''):
    """the contents of paths (files, or folders walked), the toolchain's flags and the sysroot's libraries"""
    import sysroot
    h = hashlib.sha256(extra.encode())
    env = pkg.tool_env()
    h.update(repr([env.get(k) for k in ('CC', 'CFLAGS', 'LDFLAGS')]).encode())
    for d in (os.path.join(sysroot.SYSROOT, 'lib'), os.path.join(sysroot.SYSROOT, 'usr', 'lib')):
        if os.path.isdir(d):
            for e in sorted(os.scandir(d), key=lambda e: e.name):
                if e.is_file():
                    st = e.stat()
                    h.update(('%s %d %d\n' % (e.name, st.st_size, st.st_mtime_ns)).encode())
    for p in paths:
        files = [p] if os.path.isfile(p) else sorted(
            os.path.join(r, f) for r, ds, fs in os.walk(p) for f in fs if '__pycache__' not in r)
        for f in files:
            h.update(os.path.relpath(f, REPO).replace(os.sep, '/').encode() + b'\0')
            with open(f, 'rb') as fh:
                h.update(hashlib.sha256(fh.read()).digest())
    return h.hexdigest()


def up_to_date(out, key, what):
    try:
        with open(os.path.join(out, '.inputs')) as f:
            same = f.read().strip() == key
    except OSError:
        return False
    if same and not os.environ.get('GEMX_REBUILD'):
        print('gemx: %s: its inputs as last built' % what)
        return True
    return False


def built(out, key):
    with open(os.path.join(out, '.inputs'), 'w') as f:
        f.write(key + '\n')


def cc(env, args, what):
    c = env['CC'].split()
    if subprocess.run([shutil.which(c[0], path=env['PATH'])] + c[1:] + args, env=env).returncode:
        die(what + ' failed')


def libtos_key():
    return inputs_key([os.path.join(REPO, 'lib', 'tos'), os.path.join(REPO, 'third_party', 'emutos-fonts'),
                       os.path.join(REPO, 'third_party', 'hatari-dsp'), os.path.abspath(__file__)])


@one_at_a_time
def libtos():
    """libtos.so.0: GEMDOS, the BIOS and the XBIOS in user space (lib/tos, plan section 5)."""
    env = pkg.tool_env()
    src = os.path.join(REPO, 'lib', 'tos')
    obj = os.path.join(OBJ, 'tos')
    out = os.path.join(OUT, 'tos')
    key = libtos_key()
    if up_to_date(out, key, 'libtos'):
        return out
    for d in (obj, out):
        if os.path.isdir(d):
            hostw.rmtree(d)
        os.makedirs(d)
    objs = []
    # Line-A's fonts (linea.c): EmuTOS's ST system fonts (third_party/emutos-fonts, GPL-2.0-or-later)
    fonts = os.path.join(REPO, 'third_party', 'emutos-fonts')
    srcs = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith('.c')] + \
        [os.path.join(fonts, f) for f in sorted(os.listdir(fonts)) if f.endswith('.c')]
    for s in srcs:
        f = os.path.basename(s)
        o = os.path.join(obj, f[:-2] + '.o')
        cc(env, env['CFLAGS'].split() + WARN + ['-fPIC', '-I' + src, '-I' + os.path.join(src, 'include'), '-I' + fonts,
                                                 '-c', s, '-o', o], os.path.relpath(s, REPO))
        objs.append(o)
    so = os.path.join(out, 'libtos.so.0')
    cc(env, ['-shared', '-Wl,-soname,libtos.so.0', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs + ['-o', so],
       'linking libtos.so.0')
    shutil.copyfile(so, os.path.join(out, 'libtos.so'))      # for -ltos (no links on the host)
    shutil.copytree(os.path.join(src, 'include'), os.path.join(out, 'include'))
    print('gemx: libtos.so.0 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))
    # the Falcon's DSP56001 (tos.hyp coverage): Hatari's core, libdsp56k.so.0, which libtos's dsp.c loads
    dsp = os.path.join(REPO, 'third_party', 'hatari-dsp')
    dobjs = []
    for f in ('dsp_core.c', 'dsp_cpu.c', 'gemx_shim.c'):
        o = os.path.join(obj, 'dsp56k_' + f[:-2] + '.o')
        cc(env, env['CFLAGS'].split() + ['-fPIC', '-w', '-DHAVE_CONFIG_H', '-I' + dsp, '-c', os.path.join(dsp, f),
                                         '-o', o], 'third_party/hatari-dsp/' + f)
        dobjs.append(o)
    dso = os.path.join(out, 'libdsp56k.so.0')
    cc(env, ['-shared', '-Wl,-soname,libdsp56k.so.0', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + dobjs +
       ['-lm', '-o', dso],
       'linking libdsp56k.so.0')
    print('gemx: libdsp56k.so.0 (%d bytes)' % os.path.getsize(dso))
    built(out, key)
    return out


# an ST-mode program's C: old sources keep pointers in LONGs and WORDs (D17); clang takes them
ST_CFLAGS = ['-Wno-int-conversion', '-Wno-pointer-to-int-cast', '-Wno-int-to-pointer-cast',
             '-Wno-incompatible-pointer-types']


@one_at_a_time
def program(srcs, exe, libs=(), st=0, flags=()):
    """A GemX program from C files, linked with libtos (the tests, the TOS programs); st: an
    ST-mode program, its note's flags (lib/st/stnote.S: 1 below 2 GB, 3 plain Malloc global too)."""
    env = pkg.tool_env()
    tos = os.path.join(OUT, 'tos')
    extra = []
    if st:
        note = os.path.join(OBJ, 'stnote-%d.o' % st)
        os.makedirs(OBJ, exist_ok=True)
        cc(env, ['-DST_FLAGS=%d' % st, '-c', os.path.join(REPO, 'lib', 'st', 'stnote.S'), '-o', note], 'stnote.S')
        extra = ST_CFLAGS + [note]
    cc(env, env['CFLAGS'].split() + ['-fPIE', '-pie', '-I' + os.path.join(tos, 'include')] + env['LDFLAGS'].split() +
       extra + list(flags) + list(srcs) + ['-L' + tos] + list(libs) + ['-o', exe], os.path.basename(exe))
    return exe


@one_at_a_time
def emucon():
    """EmuCon (cli/): OpenCon, EmuCON2's descendant, as a GemX program on libtos (X3)."""
    d = os.path.join(REPO, 'cli')
    out = os.path.join(OUT, 'emucon')
    os.makedirs(out, exist_ok=True)
    srcs = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.c')]
    return program(srcs, os.path.join(out, 'EmuCon'), ['-ltos'],
                   flags=['-D__GEMX__', '-DSTANDALONE_CONSOLE', '-I' + d, '-Wno-unused-function',
                          '-Wno-sign-compare', '-Wno-unused-but-set-variable'])


# ---- GEM (X5): the bare-metal edition's VDI, AES and GEM.PRG on the NetBSD edition's transport (gem/lib/sys/gemsys.c), on Linux ----
GEM = os.path.join(REPO, 'gem')
VDI_SRC = ['lib/vdi/%s.c' % f for f in ('vdi', 'vditext', 'vdiraster', 'vdiinput', 'vdivirt', 'vdiprint', 'vdix')] + \
    ['lib/sys/gemsys.c']
AES_SRC = ['lib/aes/%s.c' % f for f in ('aes', 'xlate', 'objc', 'rsrc', 'form', 'menu', 'graf', 'shel', 'fsel', 'wdlg',
                                        'fnts', 'edit', 'editdraw', 'look', 'colorsel', 'pdlg', 'egl', 'aesx')] + \
    ['lib/theme/theme.c']
SERVER_SRC = ['server/%s.c' % f for f in ('gem', 'wind', 'menu', 'shel', 'display', 'display_kms', 'keyb', 'mouse')] + \
    ['lib/aes/%s.c' % f for f in ('objc', 'editdraw', 'look')] + ['lib/theme/theme.c']
GEM_CFLAGS = ['-std=gnu11', '-D_GNU_SOURCE', '-D__GEMX__', '-Wno-sign-compare', '-Wno-unused-function',
              '-Wno-unused-but-set-variable', '-Wno-missing-field-initializers', '-Wno-unused-variable',
              '-Wno-unused-parameter']


def gem_flags():
    import sysroot
    inc = os.path.join(sysroot.SYSROOT, 'usr', 'include')
    return GEM_CFLAGS + ['-I' + os.path.join(GEM, *d.split('/')) for d in
                         ('lib/aes', 'lib/vdi', 'lib/theme', 'lib/sys', 'lib/gemlib')] + \
        ['-I' + os.path.join(REPO, 'lib', 'tos', 'include')] + \
        ['-I' + os.path.join(inc, s) for s in ('cairo', 'freetype2', 'fribidi', 'pixman-1', 'libdrm')]


@one_at_a_time
def compile_all(env, srcs, obj, flags):
    os.makedirs(obj, exist_ok=True)
    objs = []
    for s in srcs:
        o = os.path.join(obj, os.path.relpath(s, GEM).replace(os.sep, '_').replace('/', '_')[:-2] + '.o')
        cc(env, env['CFLAGS'].split() + flags + ['-c', s, '-o', o], os.path.relpath(s, REPO))
        objs.append(o)
    return objs


@one_at_a_time
def gem():
    """libvdi.so.0, libaes.so.0, libgem.so.0 (/System/GEM/lib) and GEM.PRG, the server
    (/System/GEM/libexec), into out/gemx/gem (tools/userland.py puts them in the slot)."""
    env = pkg.tool_env()
    out = os.path.join(OUT, 'gem')
    obj = os.path.join(OBJ, 'gem')
    tos = os.path.join(OUT, 'tos')
    if not os.path.exists(os.path.join(tos, 'libtos.so')):
        libtos()
    key = inputs_key([GEM, os.path.join(REPO, 'lib', 'tos', 'include'), os.path.join(REPO, 'lib', 'st'),
                      os.path.join(REPO, 'third_party', 'musashi'), os.path.join(HERE, 'm68kmake.py'),
                      os.path.join(tos, 'libtos.so')], libtos_key())
    if up_to_date(out, key, 'gem') and os.path.exists(os.path.join(out, 'GEM.PRG')):
        return out
    for d in (out, obj):
        if os.path.isdir(d):
            hostw.rmtree(d)
        os.makedirs(d)
    link = ['-L' + out, '-L' + tos]

    def shared(name, srcs, libs, flags):
        objs = compile_all(env, [os.path.join(GEM, *s.split('/')) for s in srcs], os.path.join(obj, 'lib' + name),
                           ['-fPIC'] + flags)
        so = os.path.join(out, 'lib%s.so.0' % name)
        cc(env, ['-shared', '-Wl,-soname,lib%s.so.0' % name, '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs +
           link + ['-l' + l for l in libs] + ['-o', so], 'linking lib%s.so.0' % name)
        shutil.copyfile(so, os.path.join(out, 'lib%s.so' % name))
        print('gemx: lib%s.so.0 (%d bytes)' % (name, os.path.getsize(so)))

    shared('vdi', VDI_SRC, ('tos', 'cairo', 'freetype', 'fribidi', 'm'), gem_flags())
    shared('aes', AES_SRC, ('vdi', 'tos', 'cairo', 'm'), gem_flags())
    # gemlib's interface (<gem.h>, its mt_ calls): libgem.so.0 over libaes and libvdi
    shared('gem', ['lib/gemlib/gemlib.c', 'lib/gemlib/mt.c'], ('aes', 'vdi', 'tos'),
           ['-D__GEMLIB_SLB', '-I' + os.path.join(GEM, 'lib', 'gemlib')] + gem_flags())
    objs = compile_all(env, [os.path.join(GEM, *s.split('/')) for s in SERVER_SRC], os.path.join(obj, 'server'),
                       ['-fPIE'] + gem_flags())
    exe = os.path.join(out, 'GEM.PRG')
    cc(env, ['-fPIE', '-pie'] + env['LDFLAGS'].split() + objs + link + ['-lvdi', '-ltos', '-lcairo', '-ldrm', '-lm', '-o', exe],
       'linking GEM.PRG')
    print('gemx: GEM.PRG (%d bytes)' % os.path.getsize(exe))
    # the desk accessories (D123): the Calculator, CALC.PRG
    program([os.path.join(GEM, 'acc', 'calc.c')], os.path.join(out, 'CALC.PRG'), ['-L' + out, '-laes', '-lvdi', '-ltos'],
            flags=gem_flags())
    # the VDI's drivers (X5e; the NetBSD edition's N6e): GEMVDI.PRG reads ASSIGN.SYS and starts GEM.PRG; the metafile
    # driver META.SLB is libmeta.so beside ASSIGN.SYS (/System/GEM/share/vdi)
    objs = compile_all(env, [os.path.join(GEM, 'lib', 'vdi', 'meta.c')], os.path.join(obj, 'libmeta'), ['-fPIC'] + gem_flags())
    cc(env, ['-shared', '-Wl,-soname,libmeta.so', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs +
       ['-o', os.path.join(out, 'libmeta.so')], 'linking libmeta.so')
    shutil.copyfile(os.path.join(GEM, 'server', 'ASSIGN.SYS'), os.path.join(out, 'ASSIGN.SYS'))
    program([os.path.join(GEM, 'server', 'gemvdi.c')], os.path.join(out, 'GEMVDI.PRG'), ['-L' + out, '-lvdi', '-ltos'],
            flags=gem_flags())
    # VNCSRV.PRG (X9d): GEM's screen over VNC on the loopback (the NetBSD edition's N9e), its viewers' input given to GEM.PRG
    program([os.path.join(GEM, 'server', 'vncsrv.c')], os.path.join(out, 'VNCSRV.PRG'),
            ['-L' + out, '-laes', '-lvdi', '-ltos', '-lpthread'], flags=gem_flags())
    # GEM68.PRG (X12, the bare-metal edition's C9c): an Atari program (601Ah) run in Musashi's 68030 (MIT, third_party/musashi),
    # its calls the system's -- GEMDOS, the BIOS and the XBIOS libtos's, the AES and the VDI GEM's; Musashi's
    # opcode handlers made by tools/m68kmake.py (the bare-metal edition's Python port of m68kmake.c)
    mus = os.path.join(REPO, 'third_party', 'musashi')
    gen = os.path.join(OBJ, 'musashi')
    os.makedirs(gen, exist_ok=True)
    ops = os.path.join(gen, 'm68kops.c')
    if not os.path.exists(ops) or os.path.getmtime(ops) < os.path.getmtime(os.path.join(mus, 'm68k_in.c')):
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'm68kmake.py'), gen, os.path.join(mus, 'm68k_in.c')],
                           capture_output=True, text=True)
        if r.returncode:
            sys.exit('gemx: m68kmake: ' + r.stderr[-1500:])
    m68k_defs = ['-DM68K_EMULATE_010=1', '-DM68K_EMULATE_EC020=1', '-DM68K_EMULATE_020=1', '-DM68K_EMULATE_030=1',
                 '-DM68K_EMULATE_040=0', '-DM68K_EMULATE_PMMU=0', '-DM68K_TRAP_HAS_CALLBACK=1',
                 '-DM68K_ILLG_HAS_CALLBACK=1']
    program([os.path.join(mus, 'm68kcpu.c'), ops, os.path.join(mus, 'softfloat', 'softfloat.c')] +
            [os.path.join(GEM, 'gem68', n + '.c') for n in ('gem68', 'gemdos', 'drive68', 'bios', 'aes68', 'sound68', 'mint68', 'linea68')],
            os.path.join(out, 'GEM68.PRG'), ['-L' + out, '-Wl,-rpath-link,' + out, '-laes', '-lvdi', '-ltos', '-lm',
                                              '-lpthread', '-lasound'],
            flags=gem_flags() + m68k_defs + ['-I' + mus, '-I' + gen, '-I' + os.path.join(GEM, 'gem68'),
                                             '-fno-strict-aliasing', '-std=gnu11', '-w'])
    # ATARIRUN.PRG (X15c, D32): an Atari disk booted, or a program in C: run, in Hatari full screen, held by Landlock
    program([os.path.join(GEM, 'hatari', 'atarirun.c')], os.path.join(out, 'ATARIRUN.PRG'),
            ['-L' + out, '-Wl,-rpath-link,' + out, '-laes', '-lvdi', '-ltos'], flags=gem_flags())
    # openurl (X10e, D20): a link opened in the web browser the person chose (~/.config/gemx/WEB.INF)
    program([os.path.join(GEM, 'openurl', 'openurl.c')], os.path.join(out, 'openurl'))
    # the login form (sessiond's, as _gem): LOGIN.PRG
    program([os.path.join(GEM, 'login', 'login.c')], os.path.join(out, 'LOGIN.PRG'),
            ['-L' + out, '-laes', '-lvdi', '-ltos'], flags=gem_flags())
    built(out, key)
    return out


# ---- the Desktop (X5f): the bare-metal edition's, the NetBSD edition's N6f, a bundle as in C12 ---------------------------------
DESK_SRC = ['desktop/%s.c' % f for f in ('desktop', 'deskicon', 'deskinf', 'deskwin', 'deskfile', 'deskopt', 'deskscr',
                                         'deskset', 'deskvol', 'deskadm', 'sysinfo')] + \
    ['desktop/appinst/%s.c' % f for f in ('appinf', 'appcore', 'appsign', 'adminreq')] + \
    ['desktop/print/%s.c' % f for f in ('ipp', 'job', 'link', 'mdns', 'raster')]


@one_at_a_time
def desktop():
    """Desktop.axf (/System/GEM/libexec: GEM's own, GEM.PRG starts it, nobody chooses it): Desktop.prg, its
    icons in RESOURCE/ICONS (TOS4's made from their text maps, tools/mkicons.py), its words in
    LOCALE/LL/LC_MESSAGES/desktop.mo; and libaes's words, aes.mo, for /System/share/locale."""
    import mkicons, mkmo
    gout = os.path.join(OUT, 'gem')
    if not os.path.exists(os.path.join(gout, 'GEM.PRG')):
        gem()
    out = os.path.join(OUT, 'desktop')
    if os.path.isdir(out):
        hostw.rmtree(out)
    bundle = os.path.join(out, 'Desktop.axf')
    os.makedirs(bundle)
    d = os.path.join(GEM, 'desktop')
    program([os.path.join(GEM, *s.split('/')) for s in DESK_SRC], os.path.join(bundle, 'Desktop.prg'),
            ['-L' + gout, '-Wl,-rpath-link,' + gout, '-laes', '-lvdi', '-ltos', '-lcairo', '-lssl', '-lcrypto', '-lz', '-lm'],
            flags=gem_flags() + ['-I' + d, '-I' + os.path.join(d, 'appinst'), '-I' + os.path.join(d, 'print'),
                                 '-Wno-implicit-fallthrough', '-Wno-format-truncation', '-Wno-char-subscripts'])
    # appinst (X8b): the installer's command, /System/bin/appinst -- the Desktop's own code (the NetBSD edition's N9b)
    ad = os.path.join(d, 'appinst')
    program([os.path.join(ad, f + '.c') for f in ('appinst', 'appcore', 'appsign', 'appinf', 'adminreq')],
            os.path.join(out, 'appinst'), ['-L' + gout, '-ltos', '-lcrypto', '-lz'], flags=gem_flags() + ['-I' + ad])
    # sysinfo: System Info as text, /System/bin/sysinfo -- the Desktop's code (Desk > System Info, 2026-12-09)
    program([os.path.join(d, 'sysinfo.c')], os.path.join(out, 'sysinfo'), [], flags=['-DSYSINFO_MAIN', '-I' + d])
    # PRINTD.PRG (X9c): the print queue's server, /System/GEM/libexec -- the Desktop's printing code (the NetBSD edition's N9d)
    pd = os.path.join(d, 'print')
    program([os.path.join(pd, f + '.c') for f in ('printd', 'ipp', 'job', 'link', 'mdns', 'raster')],
            os.path.join(out, 'PRINTD.PRG'), ['-L' + gout, '-Wl,-rpath-link,' + gout, '-lvdi', '-ltos', '-lcairo', '-lssl',
                                              '-lcrypto', '-lz', '-lm'],
            flags=gem_flags() + ['-I' + pd, '-Wno-implicit-fallthrough', '-Wno-format-truncation'])
    # GemX's mascot, the space bee of the boot screen (2026-12-11; AESBuilder's icon is the same): the dock's first
    # picture, the About box's
    import spacebee
    spacebee.make(os.path.join(REPO, 'doc', 'images', 'gemx-boot.png'), os.path.join(bundle, 'RESOURCE', 'SPACEBEE.ICO'))
    icons =os.path.join(bundle, 'RESOURCE', 'ICONS')
    shutil.copytree(os.path.join(GEM, 'icons'), icons, ignore=shutil.ignore_patterns('src'))
    src = os.path.join(GEM, 'icons', 'TOS4', 'src')
    for f in sorted(os.listdir(src)):
        # (NAME16.txt: NAME.ICO's 16x16 image, mkicons's)
        if f.endswith('.txt') and not (f[:-4].endswith('16') and os.path.exists(os.path.join(src, f[:-6] + '.txt'))):
            mkicons.make(os.path.join(src, f), os.path.join(icons, 'TOS4', f[:-4].upper() + '.ICO'))
    langs = sorted(l for l in os.listdir(os.path.join(GEM, 'lang')) if os.path.isdir(os.path.join(GEM, 'lang', l)))
    for ll in langs:
        for dom, top in (('aes', os.path.join(out, 'locale')), ('desktop', os.path.join(bundle, 'LOCALE'))):
            po = os.path.join(GEM, 'lang', ll, dom + '.po')
            if os.path.exists(po):
                dd = os.path.join(top, ll, 'LC_MESSAGES')
                os.makedirs(dd, exist_ok=True)
                mkmo.write(mkmo.parse(po), os.path.join(dd, dom + '.mo'))
    print('gemx: Desktop.axf (Desktop.prg %d bytes; icons %s; %d languages)' %
          (os.path.getsize(os.path.join(bundle, 'Desktop.prg')), ', '.join(sorted(os.listdir(icons))), len(langs)))
    return out


def po_word(po, word):
    """word's translation in the catalogue po, '' none"""
    import re
    if not os.path.exists(po):
        return ''
    m = re.search(r'^msgid "%s"\nmsgstr "(.*)"$' % re.escape(word), open(po, encoding='utf-8').read(), re.M)
    return m.group(1) if m else ''


def system_bundle(bundle, ident, name, icon_src, types=''):
    """a system bundle's NAME.inf and its icon (RESOURCE/NAME.ico, from its text map, tools/mkicons.py): its
    name in English and in each language whose desktop.po has it.  NAME.axf holds NAME.prg and NAME.inf
    (natural names, the user's decision of 2026-11-13)"""
    import mkicons
    stem = os.path.basename(bundle)[:-4]
    mkicons.make(icon_src, os.path.join(bundle, 'RESOURCE', stem + '.ico'))
    lines = ['# %s, a GemX system application' % name, 'id = ' + ident, 'name = ' + name]
    for ll in sorted(os.listdir(os.path.join(GEM, 'lang'))):
        w = po_word(os.path.join(GEM, 'lang', ll, 'desktop.po'), name)
        if w:
            lines.append('name.%s = %s' % (ll, w))
    lines += ['icon = %s.ico' % stem, 'kind = gem'] + (['types = ' + types] if types else [])   # (the documents it opens)
    open(os.path.join(bundle, stem + '.inf'), 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')


@one_at_a_time
def apps():
    """the system's applications, /System/GEM/Applications (the lower half of /Applications): Console.axf,
    the person's shell on a terminal (X5g; the NetBSD edition's N6g)"""
    gout = os.path.join(OUT, 'gem')
    if not os.path.exists(os.path.join(gout, 'GEM.PRG')):
        gem()
    out = os.path.join(OUT, 'apps')
    if os.path.isdir(out):
        hostw.rmtree(out)
    b = os.path.join(out, 'Console.axf')
    os.makedirs(b)
    program([os.path.join(GEM, 'console', 'console.c')], os.path.join(b, 'Console.prg'),
            ['-L' + gout, '-Wl,-rpath-link,' + gout, '-laes', '-lvdi', '-ltos'],
            flags=gem_flags() + ['-Wno-format-truncation'])
    system_bundle(b, 'org.gemx.console', 'Console', os.path.join(GEM, 'console', 'icon.txt'))
    print('gemx: Applications: %s' % ', '.join(sorted(os.listdir(out))))
    return out


def main(argv):
    steps = {'libtos': libtos, 'emucon': emucon, 'gem': gem, 'desktop': desktop, 'apps': apps}
    if not argv or argv[0] not in steps:
        die('usage: gemx.py ' + '|'.join(steps))
    steps[argv[0]]()                    # (each step holds the build lock, locked())


def hold(f):
    """wait for f's one byte lock, Windows' or POSIX's"""
    import time
    try:
        import msvcrt
    except ImportError:
        import fcntl
        fcntl.flock(f.fileno(), fcntl.LOCK_EX)
        return
    f.seek(0)
    while True:
        try:
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
            return
        except OSError:
            time.sleep(0.5)


def unhold(f):
    try:
        import msvcrt
    except ImportError:
        import fcntl
        fcntl.flock(f.fileno(), fcntl.LOCK_UN)
        return
    f.seek(0)
    msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)


if __name__ == '__main__':
    main(sys.argv[1:])
