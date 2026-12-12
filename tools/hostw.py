# hostw.py - the Windows host tools the kernel build needs (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\hostw.py [make|busybox|winhost|wrap|perl|python3|pkgconfig|libelf|openssl|mke2fs|gperf|bison|all]
#   py -I tools\hostw.py diff-e2fs      write patches\e2fsprogs-win\windows-host.patch
#
# Everything lands in D:\claudelocal\gemx\host\bin, which tools/kernel.py puts first on PATH:
#   make.exe        GNU make 4.4.1, built here with llvm-mingw's clang (make's own Windows port)
#   busybox.exe     busybox-w32, plus one hard link per applet (sh.exe, sed.exe, awk.exe ...)
#   flex.exe, bison.exe   win_flex_bison 2.5.25 (its data folder beside them)
# The downloads come from tools/fetch.py (pins.txt, folder "host").
import hashlib, os, re, shutil, subprocess, sys, tarfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch  # noqa: E402

GEMX = os.path.join('D:\\claudelocal', 'gemx')
HOST = os.path.join(GEMX, 'host')
BIN = os.path.join(HOST, 'bin')
SRC = os.path.join(HOST, 'src')
LLVM_MINGW = os.path.join('D:\\claudelocal', 'llvm-mingw', 'llvm-mingw-20261020-ucrt-x86_64', 'bin')
CC = os.path.join(LLVM_MINGW, 'clang.exe')
# D52 (X27g, X27h): RISC-V's code is GemX's own LLVM's (every back end; llvm-mingw has no RISC-V), the same 23.1.4;
# programs for the Windows host stay llvm-mingw's (CC above, the kernel's HOSTCC)
RISCV = os.environ.get('GEMX_ARCH', 'x86_64').startswith('riscv')
LLVM_TARGET = os.path.join('D:\\claudelocal', 'llvm-all-win', 'bin') if RISCV else LLVM_MINGW


def dl(name):
    for folder, url, _a, _h in fetch.pins():
        if folder == 'host' and name in url:
            return fetch.path_of(folder, url)
    sys.exit('hostw: no pin for ' + name)


def rmtree(path):
    """shutil.rmtree that also removes read-only files (e2fsprogs marks generated ones so)."""
    import stat

    def fix(func, p, exc):
        os.chmod(p, stat.S_IWRITE)
        func(p)
    shutil.rmtree(path, onexc=fix)


def build_gperf():
    """GNU gperf 3.3 for the host (fontconfig's object names; from the NetBSD edition's tools/hosttools.py): its
    sources compiled directly with tools/winhost/gperf/config.h, gnulib's fread_file replaced by
    tools/winhost/gperf/readfile.c, mingw-w64's getopt_long; host\\bin\\gperf.exe."""
    tgz = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'pkg/gperf'][0]
    top = os.path.join(SRC, 'gperf-3.3')
    if not os.path.isdir(top):
        os.makedirs(SRC, exist_ok=True)
        with tarfile.open(tgz) as t:
            t.extractall(SRC, filter='data')
    own = os.path.join(WINHOST, 'gperf')
    obj = os.path.join(HOST, 'obj', 'gperf')
    os.makedirs(obj, exist_ok=True)
    srcs = [os.path.join(top, 'src', f + '.cc') for f in ('arraylist bool-array hash-table input keyword-list keyword '
                                                          'main options output positions search version').split()]
    srcs += [os.path.join(top, 'lib', f) for f in ('hash.cc', 'gl_map.c', 'gl_hash_map.c', 'xsize.c')]
    srcs += [os.path.join(own, 'readfile.c')]
    cxx = os.path.join(LLVM_MINGW, 'clang++.exe')
    objs = []
    for s in srcs:
        o = os.path.join(obj, os.path.splitext(os.path.basename(s))[0] + '.o')
        run([CC if s.endswith('.c') else cxx, '-O2', '-w', '-I' + own, '-I' + os.path.join(top, 'lib'),
             '-I' + os.path.join(top, 'src'), '-include', os.path.join(own, 'config.h'), '-c', s, '-o', o])
        objs.append(o)
    exe = os.path.join(BIN, 'gperf.exe')
    run([cxx, '-static', '-o', exe] + objs + [os.path.join(LIB, 'binmode.o')])
    print('hostw: gperf.exe')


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
    # an empty libdl.a: build-machine helpers link -ldl (bash's man2html) and need none of it
    dl_a = os.path.join(LIB, 'libdl.a')
    if os.path.exists(dl_a):
        os.remove(dl_a)
    run([os.path.join(LLVM_MINGW, 'llvm-ar.exe'), 'rcs', dl_a])
    print('hostw: binmode.o, libwinhost.a, libdl.a')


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


LLVMW = os.path.join(HOST, 'llvmw-all' if RISCV else 'llvmw')       # (RISC-V's wrappers start GemX's LLVM, D52)
WRAPPED = ('clang', 'clang++', 'ld.lld', 'llvm-ar', 'llvm-nm', 'llvm-objcopy', 'llvm-objdump', 'llvm-readelf',
           'llvm-strip', 'llvm-ranlib')


def build_wrap():
    """gxwrap.exe as each LLVM tool in host\\llvmw: /dev/null arguments become NUL."""
    os.makedirs(LLVMW, exist_ok=True)
    exe = os.path.join(LLVMW, 'gxwrap.exe')
    real = LLVM_TARGET.replace('\\', '\\\\')
    run([CC, '-O2', '-Wall', '-municode', '-DREAL_DIR=L"%s"' % real,
         os.path.join(WINHOST, 'wrap', 'gxwrap.c'), '-o', exe])
    # (GemX's LLVM, D52, installs llvm-readobj alone: the same program is llvm-readelf by its name)
    readelf = os.path.join(LLVM_TARGET, 'llvm-readelf.exe')
    if not os.path.exists(readelf):
        shutil.copyfile(os.path.join(LLVM_TARGET, 'llvm-readobj.exe'), readelf)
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


E2FS_PATCH = os.path.join(os.path.dirname(HERE), 'patches', 'e2fsprogs-win', 'windows-host.patch')
E2FS_FILES = ('misc/create_inode.c', 'misc/mke2fs.c')


def e2fs_top():
    return os.path.join(SRC, 'e2fsprogs-1.47.4')


def diff_e2fs():
    """windows-host.patch from the unpacked e2fsprogs' changed files against the tarball."""
    import difflib
    top = e2fs_top()
    out = []
    with tarfile.open(dl('e2fsprogs-1.47.4')) as t:
        for rel in E2FS_FILES:
            old = t.extractfile('e2fsprogs-1.47.4/' + rel).read().decode('utf-8').splitlines(keepends=True)
            new = open(os.path.join(top, rel), encoding='utf-8', newline='').read().splitlines(keepends=True)
            out.append(''.join(difflib.unified_diff(old, new, 'a/' + rel, 'b/' + rel)))
    os.makedirs(os.path.dirname(E2FS_PATCH), exist_ok=True)
    with open(E2FS_PATCH, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# windows-host.patch - mke2fs on the Windows host (tools/hostw.py diff-e2fs)\n'
                '# MinGW readdir has no d_reclen; E2FS_CASEFOLD_ROOT / E2FS_CASEFOLD_EXACT give the\n'
                '# directories the casefold flag (D27); E2FS_SPEC adds symlinks, modes and owners.\n'
                '# All of it is what a Windows source tree can\'t carry.\n' + ''.join(out))
    print('hostw: ' + E2FS_PATCH)


def build_mke2fs():
    """e2fsprogs 1.47.4's mke2fs.exe (ext4 images, casefold, -d) with its own configure/Makefiles.
    -D_FILE_OFFSET_BITS=64 for everything: windows_io.c includes windows.h before defining it,
    and then a 48-byte struct stat met a 56-byte fstat64 (stack overwrite)."""
    top = e2fs_top()
    h = hashlib.sha256(open(E2FS_PATCH, 'rb').read()).hexdigest()[:16]
    stamp = os.path.join(top, '.gemx-' + h)
    if not os.path.exists(stamp):
        if os.path.isdir(top):
            rmtree(top)
        with tarfile.open(dl('e2fsprogs-1.47.4')) as t:
            t.extractall(SRC, filter='data')
        run([os.path.join(BIN, 'busybox.exe'), 'patch', '-p1', '-i', E2FS_PATCH], cwd=top, env=env())
        open(stamp, 'w').close()
    obj = os.path.join(HOST, 'obj', 'e2fsprogs')
    if os.path.isdir(obj):
        rmtree(obj)
    os.makedirs(obj)
    e = env()
    e['TMPDIR'] = os.path.join(GEMX, 'tmp')
    os.makedirs(e['TMPDIR'], exist_ok=True)
    sh = os.path.join(BIN, 'busybox.exe')
    cfg = ('CC=clang CFLAGS="-O2 -D_FILE_OFFSET_BITS=64" AR=llvm-ar RANLIB=llvm-ranlib SED=sed GREP=grep '
           'EGREP="grep -E" FGREP="grep -F" AWK=awk MKDIR_P="mkdir -p" ac_cv_path_EGREP_TRADITIONAL="grep -E" '
           'ac_cv_path_SED=sed ac_cv_path_GREP=grep ac_cv_path_EGREP="grep -E" ac_cv_path_FGREP="grep -F" '
           '%s/configure --build=x86_64-w64-mingw32 --host=x86_64-w64-mingw32 --disable-nls --disable-fuse2fs '
           '--disable-e2initrd-helper --disable-uuidd --disable-debugfs --disable-imager --disable-resizer '
           '--disable-defrag --disable-tdb --disable-tls --without-libarchive --disable-fsck'
           % os.path.relpath(top, obj).replace('\\', '/'))
    run([sh, 'sh', '-c', cfg], cwd=obj, env=e)
    make = os.path.join(BIN, 'make.exe')
    run([make, '-C', 'lib/et', '-j4'], cwd=obj, env=e)            # compile_et first
    run([make, '-C', 'lib/ext2fs', 'ext2_types.h', 'ext2_err.h'], cwd=obj, env=e)
    for d in ('lib/uuid', 'lib/blkid', 'lib/e2p', 'lib/ext2fs', 'lib/support'):
        run([make, '-C', d, '-j4'], cwd=obj, env=e)
    run([make, '-C', 'misc', 'mke2fs'], cwd=obj, env=e)
    shutil.copyfile(os.path.join(obj, 'misc', 'mke2fs.exe'), os.path.join(BIN, 'mke2fs.exe'))
    shutil.copyfile(os.path.join(obj, 'misc', 'mke2fs.conf'), os.path.join(HOST, 'mke2fs.conf'))
    print('hostw: mke2fs.exe')


def build_pkgconfig():
    """host\\bin\\pkg-config.exe: Python running tools/pkgconf.py (copied to host\\bin)."""
    script = os.path.join(BIN, 'pkgconf.py')
    shutil.copyfile(os.path.join(HERE, 'pkgconf.py'), script)
    esc = lambda s: s.replace('\\', '\\\\')
    run([CC, '-O2', '-Wall', '-municode', '-DREAL_EXE=L"%s"' % esc(sys.executable),
         '-DEXTRA_ARG=L"%s"' % script.replace('\\', '/'),
         os.path.join(WINHOST, 'wrap', 'gxwrap.c'), '-o', os.path.join(BIN, 'pkg-config.exe')])
    print('hostw: pkg-config.exe')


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
    # make and busybox first: they make host\bin, and OpenSSL's and mke2fs's builds run them
    if what in ('make', 'all'):
        build_make()
    if what in ('busybox', 'all'):
        install_busybox()
    if what in ('winhost', 'all'):
        build_winhost()
    if what in ('wrap', 'all'):
        build_wrap()
    if what in ('perl', 'all'):
        build_perl()
    if what in ('python3', 'all'):
        build_python3()
    if what in ('pkgconfig', 'all'):
        build_pkgconfig()
    if what in ('libelf', 'all'):
        build_libelf()
    if what in ('openssl', 'all'):
        build_openssl()
    if what in ('mke2fs', 'all'):
        build_mke2fs()
    if what == 'diff-e2fs':
        diff_e2fs()
    if what in ('gperf', 'all'):
        build_gperf()
    if what in ('bison', 'all'):
        install_bison()
