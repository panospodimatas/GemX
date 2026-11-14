# sysroot.py - the target sysroot, built on the Windows host (D3, D5; X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\sysroot.py [headers|musl|all]
#
# D:\claudelocal\gemx\sysroot\x86_64 gets the kernel's user headers (make headers_install from
# the tree tools/kernel.py built) and musl (its own configure and Makefile, run with busybox's
# sh, GNU make and llvm-mingw's clang for x86_64-linux-musl).  The loader is
# /System/lib/ld-musl-x86_64.so.1 (D26).  patches\musl-win\*.patch adapt musl's build to
# Windows (response files for its two long command lines); nothing in them changes musl.
#
#   py -I tools\sysroot.py diff-musl     write patches\musl-win\windows-host.patch from the
#                                        unpacked musl's Makefile against the tarball
import difflib, hashlib, os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import fetch, hostw, kernel  # noqa: E402

GEMX = hostw.GEMX
SYSROOT = os.path.join(GEMX, 'sysroot', 'x86_64')
TARGET = 'x86_64-linux-musl'
MUSL_PATCH = os.path.join(REPO, 'patches', 'musl-win', 'windows-host.patch')


def die(msg):
    sys.exit('sysroot: ' + msg)


def musl_tarball():
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'musl'][0]


def musl_src():
    return os.path.join(GEMX, 'src', os.path.basename(musl_tarball())[:-len('.tar.gz')])


def run(cmd, cwd, log=None):
    env = hostw.env()
    exe = cmd[0] if os.path.isabs(cmd[0]) else shutil.which(cmd[0], path=env['PATH'])
    if log:
        with open(log, 'w', encoding='utf-8', errors='replace') as f:
            r = subprocess.run([exe] + cmd[1:], cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT)
    else:
        r = subprocess.run([exe] + cmd[1:], cwd=cwd, env=env)
    if r.returncode:
        if log:
            print(open(log, encoding='utf-8', errors='replace').read()[-3000:])
        die('failed: ' + ' '.join(cmd[:4]))


def headers():
    """The kernel's user headers (6.18.63), from the tree tools/kernel.py prepared."""
    src = kernel.unpack()
    obj = os.path.join(GEMX, 'obj', 'kernel', 'headers')
    os.makedirs(obj, exist_ok=True)
    fw = lambda p: p.replace('\\', '/')
    if kernel.make(src, ['O=' + fw(obj), 'INSTALL_HDR_PATH=' + fw(os.path.join(SYSROOT, 'usr')), 'headers_install'],
                   os.path.join(obj, 'headers.log')):
        print(open(os.path.join(obj, 'headers.log'), encoding='utf-8', errors='replace').read()[-3000:])
        die('headers_install failed')
    print('sysroot: kernel headers in ' + os.path.join(SYSROOT, 'usr', 'include'))


def musl(static_only=False):
    src = musl_src()
    h = hashlib.sha256(open(MUSL_PATCH, 'rb').read()).hexdigest()[:16] if os.path.exists(MUSL_PATCH) else 'none'
    stamp = os.path.join(src, '.gemx-' + h)
    if not os.path.exists(stamp):
        if os.path.isdir(src):
            shutil.rmtree(src)
        with tarfile.open(musl_tarball()) as t:
            t.extractall(os.path.dirname(src), filter='data')
        if os.path.exists(MUSL_PATCH):
            run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', MUSL_PATCH], src)
        open(stamp, 'w').close()
    obj = os.path.join(GEMX, 'obj', 'musl')
    if os.path.isdir(obj):
        shutil.rmtree(obj)
    os.makedirs(obj)
    fw = lambda p: p.replace('\\', '/')
    cc = 'clang --target=%s -fuse-ld=lld' % TARGET
    sh = os.path.join(hostw.BIN, 'busybox.exe')
    run([sh, 'sh', '-c', 'CC="%s" AR=llvm-ar RANLIB=llvm-ranlib LIBCC=" " %s/configure --target=%s '
         '--prefix=/usr --syslibdir=/System/lib --disable-wrapper' % (cc, fw(src), TARGET)], obj,
        os.path.join(obj, 'configure.log'))
    if static_only:
        # libc.so needs compiler-rt's builtins (__mulxc3 ...): until they are built, the
        # headers, the start files and the static libraries
        run(['make.exe', '-j4', 'lib/libc.a', 'lib/crt1.o', 'lib/rcrt1.o', 'lib/Scrt1.o', 'lib/crti.o',
             'lib/crtn.o', 'lib/libm.a', 'lib/libpthread.a', 'lib/librt.a', 'lib/libdl.a', 'lib/libutil.a',
             'lib/libxnet.a', 'lib/libresolv.a', 'lib/libcrypt.a'], obj, os.path.join(obj, 'make.log'))
        run(['make.exe', 'install-headers', 'DESTDIR=' + fw(SYSROOT)], obj, os.path.join(obj, 'install.log'))
        libdir = os.path.join(SYSROOT, 'usr', 'lib')
        os.makedirs(libdir, exist_ok=True)
        for n in os.listdir(os.path.join(obj, 'lib')):
            if n.endswith(('.a', '.o')):
                shutil.copyfile(os.path.join(obj, 'lib', n), os.path.join(libdir, n))
        print('sysroot: musl (static only) in ' + SYSROOT)
        return
    run(['make.exe', '-j4'], obj, os.path.join(obj, 'make.log'))
    run(['make.exe', 'install', 'DESTDIR=' + fw(SYSROOT)], obj, os.path.join(obj, 'install.log'))
    print('sysroot: musl in ' + SYSROOT)


def diff_musl():
    src = musl_src()
    name = os.path.basename(src)
    with tarfile.open(musl_tarball()) as t:
        old = t.extractfile(name + '/Makefile').read().decode('utf-8').splitlines(keepends=True)
    new = open(os.path.join(src, 'Makefile'), encoding='utf-8', newline='').read().splitlines(keepends=True)
    d = ''.join(difflib.unified_diff(old, new, 'a/Makefile', 'b/Makefile'))
    os.makedirs(os.path.dirname(MUSL_PATCH), exist_ok=True)
    with open(MUSL_PATCH, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# windows-host.patch - musl\'s build on the Windows host (tools/sysroot.py diff-musl)\n'
                '# Response files for the two long command lines; nothing here changes musl.\n' + d)
    print('sysroot: ' + os.path.relpath(MUSL_PATCH, REPO))


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'all'
    if what == 'diff-musl':
        diff_musl()
    if what in ('headers', 'all'):
        headers()
    if what in ('musl', 'all'):
        musl()
    if what == 'musl-static':
        musl(static_only=True)
