# gemx.py - Gem-X's own libraries, built for Gem-X on the Windows host (X3)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gemx.py libtos       lib/tos -> D:\claudelocal\gemx\out\gemx\tos:
#                                    libtos.so.0 (and libtos.so for links), include\ (osbind.h ...)
#   py -I tools\gemx.py netcon       cli/ -> out\gemx\netcon\NetCon (/System/GEM/bin)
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


def main(argv):
    if not argv or argv[0] not in ('libtos', 'netcon'):
        die('usage: gemx.py libtos|netcon')
    {'libtos': libtos, 'netcon': netcon}[argv[0]]()


if __name__ == '__main__':
    main(sys.argv[1:])
