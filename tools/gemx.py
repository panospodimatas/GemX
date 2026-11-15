# gemx.py - Gem-X's own libraries, built for Gem-X on the Windows host (X3)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gemx.py libtos       lib/tos -> D:\claudelocal\gemx\out\gemx\tos:
#                                    libtos.so.0 (and libtos.so for links), include\ (osbind.h ...)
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


def program(srcs, exe, libs=()):
    """A Gem-X program from C files, linked with libtos (the tests, the TOS programs)."""
    env = pkg.tool_env()
    tos = os.path.join(OUT, 'tos')
    cc(env, env['CFLAGS'].split() + ['-fPIE', '-pie', '-I' + os.path.join(tos, 'include')] + env['LDFLAGS'].split() +
       list(srcs) + ['-L' + tos] + list(libs) + ['-o', exe], os.path.basename(exe))
    return exe


def main(argv):
    if argv != ['libtos']:
        die('usage: gemx.py libtos')
    libtos()


if __name__ == '__main__':
    main(sys.argv[1:])
