# gemx.py - Gem-X's own libraries, built for Gem-X on the Windows host (X3)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gemx.py libtos       lib/tos -> D:\claudelocal\gemx\out\gemx\tos:
#                                    libtos.so.0 (and libtos.so for links), include\ (osbind.h ...)
#   py -I tools\gemx.py netcon       cli/ -> out\gemx\netcon\NetCon (/System/GEM/bin)
#   py -I tools\gemx.py gem          gem/ -> out\gemx\gem: libvdi, libaes, libgem, GEM.PRG
#
# The flags are every Gem-X program's (plan section 9, tools/pkg.py's environment), with
# -Wall -Wextra -Werror.  libtos goes in /System/GEM/lib (D26), where musl's loader looks
# (patches/musl/gemx-paths.patch); tools/userland.py puts it in the slot (gemx-tos).
import os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import hostw, pkg  # noqa: E402

OUT = os.path.join(hostw.GEMX, 'out', 'gemx')
OBJ = os.path.join(hostw.GEMX, 'obj', 'gemx')
WARN = ['-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter']


def die(msg):
    sys.exit('gemx: ' + msg)


def cc(env, args, what):
    c = env['CC'].split()
    if subprocess.run([shutil.which(c[0], path=env['PATH'])] + c[1:] + args, env=env).returncode:
        die(what + ' failed')


def libtos():
    """libtos.so.0: GEMDOS, the BIOS and the XBIOS in user space (lib/tos, plan section 5)."""
    env = pkg.tool_env()
    src = os.path.join(REPO, 'lib', 'tos')
    obj = os.path.join(OBJ, 'tos')
    out = os.path.join(OUT, 'tos')
    for d in (obj, out):
        if os.path.isdir(d):
            hostw.rmtree(d)
        os.makedirs(d)
    objs = []
    for f in sorted(os.listdir(src)):
        if f.endswith('.c'):
            o = os.path.join(obj, f[:-2] + '.o')
            cc(env, env['CFLAGS'].split() + WARN + ['-fPIC', '-I' + src, '-I' + os.path.join(src, 'include'),
                                                     '-c', os.path.join(src, f), '-o', o], 'lib/tos/' + f)
            objs.append(o)
    so = os.path.join(out, 'libtos.so.0')
    cc(env, ['-shared', '-Wl,-soname,libtos.so.0', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs + ['-o', so],
       'linking libtos.so.0')
    shutil.copyfile(so, os.path.join(out, 'libtos.so'))      # for -ltos (no links on the host)
    shutil.copytree(os.path.join(src, 'include'), os.path.join(out, 'include'))
    print('gemx: libtos.so.0 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))
    return out


# an ST-mode program's C: old sources keep pointers in LONGs and WORDs (D17); clang takes them
ST_CFLAGS = ['-Wno-int-conversion', '-Wno-pointer-to-int-cast', '-Wno-int-to-pointer-cast',
             '-Wno-incompatible-pointer-types']


def program(srcs, exe, libs=(), st=0, flags=()):
    """A Gem-X program from C files, linked with libtos (the tests, the TOS programs); st: an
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


def netcon():
    """NetCon (cli/): OpenCon, EmuCON2's descendant, as a Gem-X program on libtos (X3)."""
    d = os.path.join(REPO, 'cli')
    out = os.path.join(OUT, 'netcon')
    os.makedirs(out, exist_ok=True)
    srcs = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.c')]
    return program(srcs, os.path.join(out, 'NetCon'), ['-ltos'],
                   flags=['-D__GEMX__', '-DSTANDALONE_CONSOLE', '-I' + d, '-Wno-unused-function',
                          '-Wno-sign-compare', '-Wno-unused-but-set-variable'])


# ---- GEM (X5): OpenTOS's VDI, AES and GEM.PRG on GemBSD's transport (gem/lib/sys/gemsys.c), on Linux ----
GEM = os.path.join(REPO, 'gem')
VDI_SRC = ['lib/vdi/%s.c' % f for f in ('vdi', 'vditext', 'vdiraster', 'vdiinput', 'vdivirt', 'vdiprint')] + \
    ['lib/sys/gemsys.c']
AES_SRC = ['lib/aes/%s.c' % f for f in ('aes', 'xlate', 'objc', 'rsrc', 'form', 'menu', 'graf', 'shel', 'fsel', 'wdlg',
                                        'fnts', 'edit', 'editdraw', 'look', 'colorsel', 'pdlg', 'egl')] + \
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


def compile_all(env, srcs, obj, flags):
    os.makedirs(obj, exist_ok=True)
    objs = []
    for s in srcs:
        o = os.path.join(obj, os.path.relpath(s, GEM).replace(os.sep, '_').replace('/', '_')[:-2] + '.o')
        cc(env, env['CFLAGS'].split() + flags + ['-c', s, '-o', o], os.path.relpath(s, REPO))
        objs.append(o)
    return objs


def gem():
    """libvdi.so.0, libaes.so.0, libgem.so.0 (/System/GEM/lib) and GEM.PRG, the server
    (/System/GEM/libexec), into out/gemx/gem (tools/userland.py puts them in the slot)."""
    env = pkg.tool_env()
    out = os.path.join(OUT, 'gem')
    obj = os.path.join(OBJ, 'gem')
    for d in (out, obj):
        if os.path.isdir(d):
            hostw.rmtree(d)
        os.makedirs(d)
    tos = os.path.join(OUT, 'tos')
    if not os.path.exists(os.path.join(tos, 'libtos.so')):
        libtos()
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
    # the VDI's drivers (X5e; GemBSD N6e): GEMVDI.PRG reads ASSIGN.SYS and starts GEM.PRG; the metafile
    # driver META.SLB is libmeta.so beside ASSIGN.SYS (/System/GEM/share/vdi)
    objs = compile_all(env, [os.path.join(GEM, 'lib', 'vdi', 'meta.c')], os.path.join(obj, 'libmeta'), ['-fPIC'] + gem_flags())
    cc(env, ['-shared', '-Wl,-soname,libmeta.so', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs +
       ['-o', os.path.join(out, 'libmeta.so')], 'linking libmeta.so')
    shutil.copyfile(os.path.join(GEM, 'server', 'ASSIGN.SYS'), os.path.join(out, 'ASSIGN.SYS'))
    program([os.path.join(GEM, 'server', 'gemvdi.c')], os.path.join(out, 'GEMVDI.PRG'), ['-L' + out, '-lvdi', '-ltos'],
            flags=gem_flags())
    return out


def main(argv):
    if not argv or argv[0] not in ('libtos', 'netcon', 'gem'):
        die('usage: gemx.py libtos|netcon|gem')
    {'libtos': libtos, 'netcon': netcon, 'gem': gem}[argv[0]]()


if __name__ == '__main__':
    main(sys.argv[1:])
