# hostw.py - the Windows host tools the kernel build needs (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\hostw.py [make|busybox|bison|all]
#
# Everything lands in D:\claudelocal\gemx\host\bin, which tools/kernel.py puts first on PATH:
#   make.exe        GNU make 4.4.1, built here with llvm-mingw's clang (make's own Windows port)
#   busybox.exe     busybox-w32, plus one hard link per applet (sh.exe, sed.exe, awk.exe ...)
#   flex.exe, bison.exe   win_flex_bison 2.5.25 (its data folder beside them)
# The downloads come from tools/fetch.py (pins.txt, folder "host").
import os, re, shutil, subprocess, sys, tarfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch  # noqa: E402

GEMX = os.path.join('D:\\claudelocal', 'gemx')
HOST = os.path.join(GEMX, 'host')
BIN = os.path.join(HOST, 'bin')
SRC = os.path.join(HOST, 'src')
LLVM_MINGW = os.path.join('D:\\claudelocal', 'llvm-mingw', 'llvm-mingw-20261020-ucrt-x86_64', 'bin')
CC = os.path.join(LLVM_MINGW, 'clang.exe')


def dl(name):
    for folder, url, _a, _h in fetch.pins():
        if folder == 'host' and name in url:
            return fetch.path_of(folder, url)
    sys.exit('hostw: no pin for ' + name)


def run(cmd, **kw):
    r = subprocess.run(cmd, **kw)
    if r.returncode:
        sys.exit('hostw: failed: ' + ' '.join(cmd[:6]))


# make's own source list for Windows (build_w32.bat), minus guile
MAKE_SOURCES = '''src/ar src/arscan src/commands src/default src/dir src/expand src/file src/function
src/getopt src/getopt1 src/guile src/hash src/implicit src/job src/load src/loadapi src/main src/misc
src/output src/read src/remake src/remote-stub src/rule src/shuffle src/signame src/strcache
src/variable src/version src/vpath src/w32/pathstuff src/w32/w32os src/w32/compat/posixfcn
src/w32/subproc/misc src/w32/subproc/sub_proc src/w32/subproc/w32err lib/fnmatch lib/glob
lib/getloadavg'''.split()


def build_make():
    tgz = dl('make-4.4.1')
    top = os.path.join(SRC, 'make-4.4.1')
    if not os.path.isdir(top):
        os.makedirs(SRC, exist_ok=True)
        with tarfile.open(tgz) as t:
            t.extractall(SRC, filter='data')
    obj = os.path.join(HOST, 'obj', 'make')
    os.makedirs(os.path.join(obj, 'src'), exist_ok=True)
    os.makedirs(os.path.join(obj, 'lib'), exist_ok=True)
    shutil.copyfile(os.path.join(top, 'src', 'config.h.W32'), os.path.join(obj, 'src', 'config.h'))
    shutil.copyfile(os.path.join(top, 'lib', 'glob.in.h'), os.path.join(obj, 'lib', 'glob.h'))
    shutil.copyfile(os.path.join(top, 'lib', 'fnmatch.in.h'), os.path.join(obj, 'lib', 'fnmatch.h'))
    objs = []
    for s in MAKE_SOURCES:
        o = os.path.join(obj, s.replace('/', '_') + '.o')
        run([CC, '-O2', '-std=gnu99', '-w', '-I' + os.path.join(obj, 'src'), '-I' + os.path.join(top, 'src'),
             '-I' + os.path.join(obj, 'lib'), '-I' + os.path.join(top, 'lib'),
             '-I' + os.path.join(top, 'src', 'w32', 'include'), '-DHAVE_CONFIG_H',
             '-c', os.path.join(top, *s.split('/')) + '.c', '-o', o])
        objs.append(o)
    os.makedirs(BIN, exist_ok=True)
    run([CC, '-o', os.path.join(BIN, 'make.exe')] + objs + ['-ladvapi32', '-luser32'])
    print('hostw: make.exe built')


def install_busybox():
    exe = dl('busybox-w64u')
    os.makedirs(BIN, exist_ok=True)
    bb = os.path.join(BIN, 'busybox.exe')
    shutil.copyfile(exe, bb)
    out = subprocess.run([bb, '--list'], capture_output=True, text=True).stdout.split()
    n = 0
    for applet in out:
        if applet in ('make', 'busybox'):       # GNU make is ours; pdpmake would shadow it
            continue
        link = os.path.join(BIN, applet + '.exe')
        if os.path.exists(link):
            os.remove(link)
        os.link(bb, link)
        n += 1
    print('hostw: busybox.exe + %d applet links' % n)


def install_bison():
    z = dl('win_flex_bison')
    with zipfile.ZipFile(z) as f:
        f.extractall(BIN)
    for a, b in (('win_flex.exe', 'flex.exe'), ('win_bison.exe', 'bison.exe')):
        shutil.copyfile(os.path.join(BIN, a), os.path.join(BIN, b))
    print('hostw: flex.exe, bison.exe')


WINHOST = os.path.join(HERE, 'winhost')
LIB = os.path.join(HOST, 'lib')


def build_winhost():
    """binmode.o and libwinhost.a for the kernel's host programs (HOSTLDFLAGS)."""
    os.makedirs(LIB, exist_ok=True)
    # the headers go to host\include: the repository's path has a space in it (ProtonDrive)
    shutil.copytree(os.path.join(WINHOST, 'include'), HINC, dirs_exist_ok=True)
    objs = []
    for name in sorted(os.listdir(WINHOST)):
        if name.endswith('.c'):
            o = os.path.join(LIB, name[:-2] + '.o')
            run([CC, '-O2', '-Wall', '-I' + os.path.join(WINHOST, 'include'), '-c',
                 os.path.join(WINHOST, name), '-o', o])
            objs.append(o)
    objs += build_regex()
    lib = os.path.join(LIB, 'libwinhost.a')
    if os.path.exists(lib):
        os.remove(lib)
    run([os.path.join(LLVM_MINGW, 'llvm-ar.exe'), 'rcs', lib] + [o for o in objs if not o.endswith('binmode.o')])
    print('hostw: binmode.o, libwinhost.a')


HINC = os.path.join(HOST, 'include')


def musl_tarball():
    for folder, url, _a, _h in fetch.pins():
        if folder == 'musl':
            return fetch.path_of(folder, url)


def build_regex():
    """musl's regex (TRE) for Windows: host\\include\\regex.h + objects in libwinhost.a."""
    tgz = musl_tarball()
    top = os.path.join(SRC, os.path.basename(tgz)[:-len('.tar.gz')])
    if not os.path.isdir(top):
        os.makedirs(SRC, exist_ok=True)
        with tarfile.open(tgz) as t:
            t.extractall(SRC, filter='data')
    os.makedirs(HINC, exist_ok=True)
    h = open(os.path.join(top, 'include', 'regex.h'), encoding='utf-8').read()
    h = h.replace('#include <features.h>\n', '').replace('#define __NEED_regoff_t\n#define __NEED_size_t\n\n#include <bits/alltypes.h>\n',
                                                           '#include <stddef.h>\ntypedef ptrdiff_t regoff_t;\n')
    h = h.replace('__restrict', '')
    assert 'alltypes' not in h
    open(os.path.join(HINC, 'regex.h'), 'w', encoding='utf-8', newline='\n').write(
        '/* musl 1.2.5 include/regex.h for Windows host programs (tools/hostw.py) */\n' + h)
    # musl's elf.h (it needs only stdint.h): relocs, sorttable, objtool
    shutil.copyfile(os.path.join(top, 'include', 'elf.h'), os.path.join(HINC, 'elf.h'))
    shutil.copyfile(os.path.join(top, 'include', 'ar.h'), os.path.join(HINC, 'ar.h'))
    shim = os.path.join(HOST, 'obj', 'regex')
    os.makedirs(shim, exist_ok=True)
    open(os.path.join(shim, 'locale_impl.h'), 'w', newline='\n').write(
        '/* stand-in for musl\'s internal locale_impl.h (tools/hostw.py) */\n#define LCTRANS_CUR(s) (s)\n')
    objs = []
    shutil.copyfile(os.path.join(top, 'include', 'fnmatch.h'), os.path.join(HINC, 'fnmatch.h'))
    for name in ('regcomp', 'regexec', 'regerror', 'tre-mem', 'fnmatch'):
        o = os.path.join(LIB, 'musl-' + name + '.o')
        run([CC, '-O2', '-w', '-Dhidden=', '-DCHARCLASS_NAME_MAX=14', '-DRE_DUP_MAX=255', '-I' + shim, '-isystem', HINC, '-c',
             os.path.join(top, 'src', 'regex', name + '.c'), '-o', o])
        objs.append(o)
    return objs


def build_libelf():
    """elfutils' libelf for objtool: host\\lib\\libelf.a, libelf.h, gelf.h, nlist.h and elf.h."""
    tbz = dl('elfutils-0.193')
    top = os.path.join(SRC, 'elfutils-0.193')
    if not os.path.isdir(top):
        os.makedirs(SRC, exist_ok=True)
        with tarfile.open(tbz) as t:
            t.extractall(SRC, filter='data')
    am = open(os.path.join(top, 'libelf', 'Makefile.am'), encoding='utf-8').read()
    m = re.search(r'^libelf_a_SOURCES\s*=\s*((?:.*\\\n)*.*)', am, re.M)
    sources = m.group(1).replace('\\\n', ' ').split()
    sources = [s for s in sources if s not in ('elf_compress.c', 'elf_compress_gnu.c')]
    here = os.path.join(WINHOST, 'libelf')
    obj = os.path.join(HOST, 'obj', 'libelf')
    os.makedirs(obj, exist_ok=True)
    os.makedirs(HINC, exist_ok=True)
    objs = []
    extra = {'libelf_nozlib.c': here, 'eu-search.c': os.path.join(top, 'lib')}
    for s in sources + list(extra):
        path = os.path.join(extra.get(s, os.path.join(top, 'libelf')), s)
        o = os.path.join(obj, s[:-2] + '.o')
        run([CC, '-O2', '-w', '-std=gnu11', '-DHAVE_CONFIG_H', '-I' + here, '-I' + os.path.join(top, 'libelf'),
             '-I' + os.path.join(top, 'lib'), '-isystem', HINC, '-c', path, '-o', o])
        objs.append(o)
    lib = os.path.join(LIB, 'libelf.a')
    if os.path.exists(lib):
        os.remove(lib)
    run([os.path.join(LLVM_MINGW, 'llvm-ar.exe'), 'rcs', lib] + objs)
    for h in ('libelf.h', 'gelf.h', 'nlist.h', 'elf.h'):
        shutil.copyfile(os.path.join(top, 'libelf', h), os.path.join(HINC, h))
    print('hostw: libelf.a (%d objects)' % len(objs))


LLVMW = os.path.join(HOST, 'llvmw')
WRAPPED = ('clang', 'ld.lld', 'llvm-ar', 'llvm-nm', 'llvm-objcopy', 'llvm-objdump', 'llvm-readelf',
           'llvm-strip', 'llvm-ranlib')


def build_wrap():
    """gxwrap.exe as each LLVM tool in host\\llvmw: /dev/null arguments become NUL."""
    os.makedirs(LLVMW, exist_ok=True)
    exe = os.path.join(LLVMW, 'gxwrap.exe')
    real = LLVM_MINGW.replace('\\', '\\\\')
    run([CC, '-O2', '-Wall', '-municode', '-DREAL_DIR=L"%s"' % real,
         os.path.join(WINHOST, 'wrap', 'gxwrap.c'), '-o', exe])
    for t in WRAPPED:
        dst = os.path.join(LLVMW, t + '.exe')
        if os.path.exists(dst):
            os.remove(dst)
        os.link(exe, dst)
    print('hostw: gxwrap as %d LLVM tools' % len(WRAPPED))


GIT_PERL = os.path.join(os.environ.get('ProgramFiles', r'C:\Program Files'), 'Git', 'usr', 'bin', 'perl.exe')
PERL5 = os.path.join(HOST, 'perl5')


def build_perl():
    """host\\bin\\perl.exe: Git for Windows' perl with -I host\\perl5 (modules Git's perl lacks)."""
    if not os.path.exists(GIT_PERL):
        sys.exit('hostw: no perl at ' + GIT_PERL + ' (Git for Windows)')
    shutil.copytree(os.path.join(WINHOST, 'perl5'), PERL5, dirs_exist_ok=True)
    esc = lambda s: s.replace('\\', '\\\\')
    run([CC, '-O2', '-Wall', '-municode', '-DREAL_EXE=L"%s"' % esc(GIT_PERL),
         '-DEXTRA_ARG=L"-I%s"' % PERL5.replace('\\', '/'),
         os.path.join(WINHOST, 'wrap', 'gxwrap.c'), '-o', os.path.join(BIN, 'perl.exe')])
    print("hostw: perl.exe (Git for Windows' perl + host\\perl5)")


OPENSSL = os.path.join(HOST, 'openssl')
OPENSSL_OPTS = ['no-shared', 'no-asm', 'no-tests', 'no-docs', 'no-module', 'no-legacy', 'no-engine',
                'no-ssl3', 'no-quic']


def build_openssl():
    """OpenSSL 3.6.5's libcrypto and openssl program for the host (module signing): its own
    Configure (mingw64) and Makefile, run with perl.exe, make.exe and busybox's sh."""
    tgz = dl('openssl-3.6.5')
    top = os.path.join(SRC, 'openssl-3.6.5')
    if not os.path.isdir(top):
        os.makedirs(SRC, exist_ok=True)
        with tarfile.open(tgz) as t:
            t.extractall(SRC, filter='data')
    obj = os.path.join(HOST, 'obj', 'openssl')
    os.makedirs(obj, exist_ok=True)
    e = env()
    e['PERL'] = os.path.join(BIN, 'perl.exe').replace('\\', '/')
    fw = lambda p: p.replace('\\', '/')
    perl = os.path.join(BIN, 'perl.exe')
    make = os.path.join(BIN, 'make.exe')
    run([perl, fw(os.path.join(top, 'Configure')), 'mingw64'] + OPENSSL_OPTS +
        ['--prefix=' + fw(OPENSSL), '--openssldir=' + fw(os.path.join(OPENSSL, 'ssl')),
         'CC=clang', 'AR=llvm-ar', 'RANLIB=llvm-ranlib', 'RC=llvm-windres'], cwd=obj, env=e)
    # one step at a time: install_sw with -j compiles some files twice at once
    for target, jobs in (('build_libs', '-j4'), ('build_programs', '-j4'), ('install_sw', '-j1')):
        run([make, jobs, target], cwd=obj, env=e)
    print('hostw: OpenSSL in ' + OPENSSL)


def build_python3():
    """host\\bin\\python3.exe: the Python running this script, under the name Kbuild calls."""
    esc = lambda s: s.replace('\\', '\\\\')
    run([CC, '-O2', '-Wall', '-municode', '-DREAL_EXE=L"%s"' % esc(sys.executable),
         os.path.join(WINHOST, 'wrap', 'gxwrap.c'), '-o', os.path.join(BIN, 'python3.exe')])
    print('hostw: python3.exe -> ' + sys.executable)


def kbuild_flags():
    """HOSTCFLAGS and HOSTLDFLAGS for make, with forward slashes."""
    fw = lambda p: p.replace('\\', '/')
    # -mno-ms-bitfields: GCC's bitfield layout, as on Linux; MinGW's default (Microsoft's) makes
    # objtool's packed struct orc_entry 8 bytes instead of 6
    return ('-mno-ms-bitfields -isystem ' + fw(HINC) + ' -isystem ' + fw(os.path.join(OPENSSL, 'include')) +
            ' -include winhost.h',
            '-L' + fw(LIB) + ' -L' + fw(os.path.join(OPENSSL, 'lib64')) + ' ' + fw(os.path.join(LIB, 'binmode.o')) + ' ' + fw(os.path.join(LIB, 'libwinhost.a')))


def env():
    """The environment the kernel's make runs in."""
    e = dict(os.environ)
    e['PATH'] = os.pathsep.join([LLVMW, BIN, os.path.join(OPENSSL, 'bin'), LLVM_MINGW,
                                 os.path.join(os.environ['SystemRoot'], 'System32')])
    # what a static libcrypto needs from Windows, after Kbuild's -lcrypto
    e['HOSTLDLIBS'] = '-lws2_32 -lcrypt32 -lgdi32 -luser32 -ladvapi32'
    e['BB_OVERRIDE_APPLETS'] = 'make'      # busybox's sh would run its own make
    e['BB_GLOBBING'] = '0'                 # busybox-w32 would expand * in a command line itself
    for k in ('MAKEFLAGS', 'MFLAGS', 'MAKELEVEL', 'SHELL', 'CC', 'CFLAGS', 'LDFLAGS'):
        e.pop(k, None)
    return e


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'all'
    if what in ('winhost', 'all'):
        build_winhost()
    if what in ('wrap', 'all'):
        build_wrap()
    if what in ('perl', 'all'):
        build_perl()
    if what in ('python3', 'all'):
        build_python3()
    if what in ('libelf', 'all'):
        build_libelf()
    if what in ('openssl', 'all'):
        build_openssl()
    if what in ('make', 'all'):
        build_make()
    if what in ('busybox', 'all'):
        install_busybox()
    if what in ('bison', 'all'):
        install_bison()
