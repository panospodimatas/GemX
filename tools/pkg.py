# pkg.py - Gem-X's packages, cross-built on the Windows host (D4, D5; X2)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\pkg.py NAME...       build NAME (and what it needs first, once)
#   py -I tools\pkg.py list          the recipes and whether each is built
#
# A recipe (RECIPES below) names the pinned source (pins.txt, folder pkg/NAME), the build style
# and its arguments, taken from Chimera's cports at the pinned commit (D4): configure flags,
# and the musl patches in recipes/NAME/*.patch.  Styles:
#   autoconf  the package's configure with --host=x86_64-linux-musl, run by busybox's sh; in a
#             cross build configure runs no target programs
#   cmake     a CMake cross build (tools/sysroot.py's cmake_cross)
#   meson     a meson cross build (a cross file, no target programs)
#   make      the package's Makefile with the variables given
#   custom    a function of its own (bzip2, OpenSSL's Configure)
# Every package is installed with DESTDIR into D:\claudelocal\gemx\out\pkg\NAME, then merged
# into the sysroot (so later packages build against it) and into out\root, the system tree
# mkdisk.py puts in the slots (/usr there is /System, D26).  Symlinks in an install go to
# out\root.spec as spec lines (patches/e2fsprogs-win), copies into the sysroot.
import hashlib, json, os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import fetch, hostw, sysroot  # noqa: E402

GEMX = hostw.GEMX
SRC = os.path.join(GEMX, 'src', 'pkg')
OBJ = os.path.join(GEMX, 'obj', 'pkg')
DEST = os.path.join(GEMX, 'out', 'pkg')
ROOT = os.path.join(GEMX, 'out', 'root')
SPEC = os.path.join(GEMX, 'out', 'root.spec')
S = sysroot.SYSROOT
TARGET = sysroot.TARGET
LOADER = '/System/lib/ld-musl-x86_64.so.1'

# every Gem-X program (plan section 9); _FORTIFY_SOURCE through fortify-headers once installed
HARDEN = ('-O2 -fstack-protector-strong -fstack-clash-protection -ftrivial-auto-var-init=zero -fPIC')

RECIPES = {
    # headers only: _FORTIFY_SOURCE for musl (Chimera's choice)
    'fortify-headers': {'style': 'make', 'make': ['PREFIX=/usr'], 'install': ['install'], 'deps': []},
    # zlib with zlib-ng's speed; the zlib API (cports zlib-ng-compat)
    'zlib-ng': {'style': 'cmake', 'cmake': ['-DZLIB_COMPAT=ON', '-DZLIB_ENABLE_TESTS=OFF', '-DWITH_GTEST=OFF',
                                            '-DBUILD_TESTING=OFF'], 'deps': ['fortify-headers']},
    'xz': {'style': 'autoconf', 'configure': ['--disable-nls', '--disable-doc', '--disable-static'],
           'deps': ['fortify-headers']},
    'bzip2': {'style': 'custom', 'deps': ['fortify-headers']},
    # sys/cdefs.h, queue.h, tree.h, error.h: files in cports itself
    'musl-bsd-headers': {'style': 'cports-files', 'files': {
        'cdefs.h': 'usr/include/sys/cdefs.h', 'queue.h': 'usr/include/sys/queue.h',
        'tree.h': 'usr/include/sys/tree.h', 'error.h': 'usr/include/error.h'}, 'deps': []},
    # no terminfo database yet (installing it runs tic, a host build: X4 with the terminals)
    'ncurses': {'style': 'autoconf', 'configure': [
        '--disable-root-access', '--disable-setuid-environ', '--enable-big-core', '--enable-ext-colors',
        '--enable-fvisibility', '--enable-pc-files', '--enable-widec', '--without-debug', '--without-ada',
        '--with-shared', '--without-manpages', '--without-tests', '--without-progs', '--disable-db-install',
        '--with-pkg-config-libdir=/usr/lib/pkgconfig', '--without-cxx-binding', '--disable-stripping',
        '--with-build-cc=clang', '--without-pkg-config'],      # it wants a /path; the libdir is given
        'hook': 'ncurses_post', 'deps': ['fortify-headers']},
    'libedit': {'style': 'make', 'make': ['PREFIX=/usr'], 'install': ['install'], 'hook': 'libedit_post',
                'deps': ['ncurses']},
    'libxo': {'style': 'autoconf', 'configure': ['--disable-gettext', '--disable-static'],
              'deps': ['musl-bsd-headers']},
    'attr': {'style': 'autoconf', 'configure': ['--disable-nls', '--disable-static'], 'deps': ['fortify-headers']},
    'acl': {'style': 'autoconf', 'configure': ['--disable-nls', '--disable-static'], 'deps': ['attr']},
    # D10: Chimera's BSD-derived core tools (cports' options; tiny = the smaller set of features)
    'chimerautils': {'style': 'meson', 'meson': [
        '--libexecdir=/usr/libexec/chimerautils', '-Dchimera_realpath=enabled', '-Dtiny=enabled',
        '-Dzstd=disabled', '-Dpam=disabled', '-Dselinux=disabled'],
        'deps': ['acl', 'libedit', 'libxo', 'openssl', 'zlib-ng', 'xz', 'bzip2', 'ncurses', 'musl-bsd-headers']},
    # the system's OpenSSL 3 (D9 of GemBSD carried over); the host tools pin its source
    'openssl': {'style': 'custom', 'pin': ('host', 'openssl-3.6.5'), 'deps': ['zlib-ng']},
}


# ---- recipe hooks (cports' install functions, as Python) --------------------------------------------
def cports_file(path):
    """A file from the pinned cports tree (main/NAME/files/...)."""
    tgz = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'cports'][0]
    with tarfile.open(tgz) as t:
        top = t.getnames()[0].split('/')[0]
        return t.extractfile(top + '/' + path).read()


def put(dest, rel, data, mode=None):
    p = os.path.join(dest, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, 'wb').write(data)


def link(dest, rel, target):
    p = os.path.join(dest, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    if os.path.lexists(p):
        os.remove(p)
    os.symlink(target, p)


def build_bzip2(src, obj, dest, env, runner):
    make = os.path.join(hostw.BIN, 'make.exe')
    cc = env['CC']
    flags = ['CC=' + cc, 'AR=llvm-ar', 'RANLIB=llvm-ranlib', 'CFLAGS=' + env['CFLAGS'] + ' -D_FILE_OFFSET_BITS=64',
             'LDFLAGS=' + env['LDFLAGS']]
    runner([make, '-f', 'Makefile-libbz2_so'] + flags, src)
    runner([make, 'bzip2recover', 'libbz2.a'] + flags, src)
    put(dest, 'usr/bin/bzip2', open(os.path.join(src, 'bzip2-shared'), 'rb').read())
    put(dest, 'usr/bin/bzip2recover', open(os.path.join(src, 'bzip2recover'), 'rb').read())
    for a in ('bunzip2', 'bzcat'):
        link(dest, 'usr/bin/' + a, 'bzip2')
    put(dest, 'usr/lib/libbz2.so.1.0.8', open(os.path.join(src, 'libbz2.so.1.0.8'), 'rb').read())
    for a in ('libbz2.so', 'libbz2.so.1', 'libbz2.so.1.0'):
        link(dest, 'usr/lib/' + a, 'libbz2.so.1.0.8')
    put(dest, 'usr/lib/libbz2.a', open(os.path.join(src, 'libbz2.a'), 'rb').read())
    put(dest, 'usr/include/bzlib.h', open(os.path.join(src, 'bzlib.h'), 'rb').read())


def ncurses_post(src, obj, dest, env):
    """As cports: the narrow names point at the wide libraries (linker scripts), libtinfo links."""
    lib = os.path.join(dest, 'usr', 'lib')
    for name in ('curses', 'ncurses', 'form', 'panel', 'menu'):
        p = os.path.join(lib, 'lib%s.so' % name)
        if os.path.lexists(p):
            os.remove(p)
        put(dest, 'usr/lib/lib%s.so' % name, b'INPUT(-l%sw)\n' % name.encode())
    put(dest, 'usr/lib/libcursesw.so', b'INPUT(-lncursesw)\n')
    link(dest, 'usr/lib/libtinfo.so', 'libncursesw.so')
    link(dest, 'usr/lib/libtinfo.so.6.6', 'libncursesw.so.6.6')
    link(dest, 'usr/lib/libtinfo.so.6', 'libtinfo.so.6.6')
    link(dest, 'usr/lib/pkgconfig/tinfo.pc', 'ncursesw.pc')


def libedit_post(src, obj, dest, env):
    """As cports: readline's names for libedit."""
    for f, rel in (('readline.h', 'usr/include/readline/readline.h'), ('history.h', 'usr/include/readline/history.h'),
                   ('libhistory.so', 'usr/lib/libhistory.so'), ('libreadline.so', 'usr/lib/libreadline.so')):
        put(dest, rel, cports_file('main/libedit/files/' + f))
    link(dest, 'usr/lib/pkgconfig/readline.pc', 'libedit.pc')


HOOKS = {'ncurses_post': ncurses_post, 'libedit_post': libedit_post}
CUSTOM = {'bzip2': build_bzip2, 'openssl': lambda *a: build_openssl(*a)}   # defined further down


def die(msg):
    sys.exit('pkg: ' + msg)


def pin(name):
    """The pinned source: folder pkg/NAME, or the recipe's 'pin' = (folder, part of the URL) for a
    source the host tools already pin (OpenSSL)."""
    want = RECIPES.get(name, {}).get('pin', ('pkg/' + name, ''))
    for folder, url, a, h in fetch.pins():
        if folder == want[0] and want[1] in url:
            return fetch.path_of(folder, url)
    die('no pin for %s (pins.txt, folder %s)' % (name, want[0]))


MESON = os.path.join('D:\\claudelocal', 'tools-venv', 'mesa', 'Scripts', 'meson.exe')


def meson_cross(env, path):
    """A meson cross file for x86_64-linux-musl from the same compilers and flags."""
    q = lambda words: '[' + ', '.join("'%s'" % w for w in words) + ']'
    cc, cxx = env['CC'].split(), env['CXX'].split()
    text = ('[binaries]\nc = %s\ncpp = %s\nar = \'llvm-ar\'\nstrip = \'llvm-strip\'\nnm = \'llvm-nm\'\n'
            'pkg-config = \'%s\'\n\n[properties]\nneeds_exe_wrapper = true\n'
            'pkg_config_libdir = %s\nsys_root = \'%s\'\n\n'
            '[built-in options]\nc_args = %s\ncpp_args = %s\nc_link_args = %s\ncpp_link_args = %s\n\n'
            '[host_machine]\nsystem = \'linux\'\ncpu_family = \'x86_64\'\ncpu = \'x86_64\'\nendian = \'little\'\n'
            % (q(cc), q(cxx), env['PKG_CONFIG'], q(env['PKG_CONFIG_LIBDIR'].split(';')),
               env['PKG_CONFIG_SYSROOT_DIR'], q(env['CFLAGS'].split()), q(env['CXXFLAGS'].split()),
               q(env['LDFLAGS'].split()), q(env['LDFLAGS'].split())))
    open(path, 'w', newline='\n').write(text)
    return path


def build_openssl(src, obj, dest, env, runner):
    """OpenSSL for the system: its Configure (linux-x86_64, cports' options), run with perl.exe."""
    perl = os.path.join(hostw.BIN, 'perl.exe')
    make = os.path.join(hostw.BIN, 'make.exe')
    e = dict(env)
    e['PERL'] = perl.replace('\\', '/')
    # flags as VAR=value: loose words like '-isystem DIR' read as a second target
    # recipes/openssl/gemx.conf: linux-x86_64 with response files (libcrypto.so's link is > 32 KB)
    conf = os.path.join(REPO, 'recipes', 'openssl', 'gemx.conf').replace('\\', '/')
    cfg = [perl, src.replace('\\', '/') + '/Configure', '--config=' + conf, 'gemx-x86_64', '--prefix=/usr',
           '--openssldir=/etc/ssl',
           '--libdir=lib', 'shared', 'no-tests', 'no-docs', 'enable-ec_nistp_64_gcc_128', 'no-zstd', 'no-brotli',
           'CC=' + env['CC'], 'AR=llvm-ar', 'RANLIB=llvm-ranlib', 'CFLAGS=' + env['CFLAGS'],
           'LDFLAGS=' + env['LDFLAGS']]
    runner(cfg, obj, e)
    runner([make, '-j4', 'build_libs'], obj, e)
    runner([make, '-j4', 'build_programs'], obj, e)
    runner([make, '-j1', 'install_sw', 'install_ssldirs', 'DESTDIR=' + dest.replace('\\', '/')], obj, e)


def tool_env():
    e = hostw.env()
    fw = lambda p: p.replace('\\', '/')
    # the runtime and linker choice live in CC (libtool drops --rtlib and -fuse-ld from link lines);
    # -Qunused-arguments keeps the link-only flags quiet on compiles, else -Werror checks fail
    base = ('--target=%s --sysroot=%s -resource-dir=%s --rtlib=compiler-rt --unwindlib=libunwind '
            '-fuse-ld=lld -Qunused-arguments' % (TARGET, fw(S), fw(sysroot.RESOURCE)))
    fortify = os.path.join(S, 'usr', 'include', 'fortify')
    cflags = HARDEN + (' -isystem %s -D_FORTIFY_SOURCE=3' % fw(fortify) if os.path.isdir(fortify) else '')
    e.update({
        'CC': 'clang ' + base, 'CXX': 'clang++ %s -stdlib=libc++ -nostdinc++ -isystem %s' % (
            base, fw(os.path.join(S, 'usr', 'include', 'c++', 'v1'))),
        'CFLAGS': cflags, 'CXXFLAGS': cflags,
        'LDFLAGS': '-fuse-ld=lld -Wl,-z,relro,-z,now -Wl,--dynamic-linker=' + LOADER,
        # LD: libtool asks clang for 'ld' and gets llvm-mingw's Windows linker front end (then no
        # shared libraries); ld.lld is the ELF linker
        'LD': 'ld.lld', 'AR': 'llvm-ar', 'RANLIB': 'llvm-ranlib', 'NM': 'llvm-nm', 'STRIP': 'llvm-strip',
        'OBJCOPY': 'llvm-objcopy', 'OBJDUMP': 'llvm-objdump', 'READELF': 'llvm-readelf',
        'TMPDIR': fw(os.path.join(GEMX, 'tmp')),        # forward slashes: shell scripts eat backslashes
        # programs some packages build to run during the build (ncurses' make_hash ...)
        'BUILD_CC': 'clang', 'CC_FOR_BUILD': 'clang',
        # (NCURSES_STATIC: ncurses' headers would use DLL imports on Windows)
        'BUILD_CPPFLAGS': '-DNCURSES_STATIC -isystem ' + fw(hostw.HINC), 'CPPFLAGS_FOR_BUILD': '-isystem ' + fw(hostw.HINC),
        'NINJA': fw(sysroot.NINJA),                     # meson looks for it on PATH otherwise
        'PKG_CONFIG': fw(os.path.join(hostw.BIN, 'pkg-config.exe')),
        'PKG_CONFIG_LIBDIR': ';'.join(fw(os.path.join(S, 'usr', d, 'pkgconfig')) for d in ('lib', 'share')),
        'PKG_CONFIG_SYSROOT_DIR': fw(S),
        # autoconf can't find busybox's applets without .exe
        'SED': 'sed', 'GREP': 'grep', 'EGREP': 'grep -E', 'FGREP': 'grep -F', 'AWK': 'awk', 'MKDIR_P': 'mkdir -p',
        'ac_cv_path_SED': 'sed', 'ac_cv_path_GREP': 'grep', 'ac_cv_path_EGREP': 'grep -E',
        'ac_cv_path_FGREP': 'grep -F', 'ac_cv_path_EGREP_TRADITIONAL': 'grep -E',
        'gl_cv_posix_shell': 'sh',              # gnulib's probe looks in Unix paths
        # answers configure can't get by running programs in a cross build (musl's behaviour)
        'ac_cv_func_malloc_0_nonnull': 'yes', 'ac_cv_func_realloc_0_nonnull': 'yes',
    })
    os.makedirs(e['TMPDIR'], exist_ok=True)
    return e


def run(cmd, cwd, env, log):
    exe = cmd[0] if os.path.isabs(cmd[0]) else shutil.which(cmd[0], path=env['PATH'])
    with open(log, 'a', encoding='utf-8', errors='replace') as f:
        f.write('\n$ %s\n' % ' '.join(cmd))
        f.flush()
        r = subprocess.run([exe] + cmd[1:], cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        print(open(log, encoding='utf-8', errors='replace').read()[-4000:])
        die('failed: %s (log %s)' % (' '.join(cmd[:3]), log))


def unpack(name):
    """The source, with recipes/NAME/*.patch applied (busybox patch -p1)."""
    tarball = pin(name)
    patches = sorted(os.path.join(REPO, 'recipes', name, p) for p in os.listdir(os.path.join(REPO, 'recipes', name))
                     if p.endswith('.patch')) if os.path.isdir(os.path.join(REPO, 'recipes', name)) else []
    h = hashlib.sha256(open(tarball, 'rb').read(1 << 20))
    for p in patches:
        h.update(open(p, 'rb').read())
    top = os.path.join(SRC, name)
    stamp = os.path.join(top, '.gemx-' + h.hexdigest()[:16])
    if os.path.exists(stamp):
        return top
    if os.path.isdir(top):
        hostw.rmtree(top)
    os.makedirs(SRC, exist_ok=True)
    tmp = top + '.unpack'
    if os.path.isdir(tmp):
        hostw.rmtree(tmp)
    with tarfile.open(tarball) as t:
        t.extractall(tmp, filter='tar')
    inner = os.listdir(tmp)
    os.rename(os.path.join(tmp, inner[0]) if len(inner) == 1 else tmp, top)
    if os.path.isdir(tmp):
        hostw.rmtree(tmp)
    for p in patches:
        run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', p], top, tool_env(),
            os.path.join(GEMX, 'tmp', name + '-patch.log'))
    open(stamp, 'w').close()
    return top


def merge(name):
    """out\\pkg\\NAME into the sysroot (files) and out\\root (files + spec lines for links)."""
    dest = os.path.join(DEST, name)
    links = []
    for root, dirs, files in os.walk(dest):
        rel = os.path.relpath(root, dest)
        for n in dirs + files:
            p = os.path.join(root, n)
            r = os.path.normpath(os.path.join(rel, n))
            if os.path.islink(p):
                target = os.readlink(p).replace('\\', '/')
                links.append('l /%s %s' % (r.replace(os.sep, '/'), target))
                real = os.path.normpath(os.path.join(root, target))
                if os.path.isfile(real):
                    os.makedirs(os.path.dirname(os.path.join(S, r)), exist_ok=True)
                    shutil.copyfile(real, os.path.join(S, r))
            elif os.path.isfile(p):
                for top in (S, ROOT):
                    d = os.path.join(top, r)
                    os.makedirs(os.path.dirname(d), exist_ok=True)
                    shutil.copyfile(p, d)
    old = open(SPEC, encoding='utf-8').read().splitlines() if os.path.exists(SPEC) else []
    keep = [l for l in old if not l.startswith('# ' + name + ' ') and l not in links]
    with open(SPEC, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(keep + links) + ('\n' if keep or links else ''))
    json.dump({'links': links}, open(os.path.join(DEST, name + '.json'), 'w'))


def built(name):
    return os.path.exists(os.path.join(DEST, name + '.json'))


def build(name, done=None):
    """Build NAME; its dependencies only when they aren't built yet."""
    done = done if done is not None else set()
    if name in done:
        return
    r = RECIPES.get(name) or die('no recipe ' + name)
    for d in r.get('deps', []):
        if not built(d):
            build(d, done)
    src = unpack(name) if r['style'] != 'cports-files' else None
    obj = os.path.join(OBJ, name)
    dest = os.path.join(DEST, name)
    for p in (obj, dest):
        if os.path.isdir(p):
            hostw.rmtree(p)
    os.makedirs(obj)
    os.makedirs(dest)
    log = os.path.join(OBJ, name + '.log')
    if os.path.exists(log):
        os.remove(log)
    env = tool_env()
    fw = lambda p: p.replace('\\', '/')
    make = os.path.join(hostw.BIN, 'make.exe')
    style = r['style']
    if style == 'autoconf':
        args = ['--host=' + TARGET, '--build=x86_64-w64-mingw32', '--prefix=/usr', '--sysconfdir=/etc',
                '--localstatedir=/var', '--libdir=/usr/lib'] + r.get('configure', [])
        rel = os.path.relpath(src, obj).replace('\\', '/')
        run([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', '-c', '%s/configure %s' % (rel, ' '.join(
            "'%s'" % a for a in args))], obj, env, log)
        run([make, '-j4'], obj, env, log)
        run([make, 'install', 'DESTDIR=' + fw(dest)], obj, env, log)
    elif style == 'make':
        run([make, '-C', fw(src)] + r.get('make', []), obj, env, log)
        run([make, '-C', fw(src)] + r.get('make', []) + ['DESTDIR=' + fw(dest)] + r.get('install', ['install']),
            obj, env, log)
    elif style == 'cmake':
        rt = '-resource-dir=%s --rtlib=compiler-rt --unwindlib=libunwind -Qunused-arguments' % fw(sysroot.RESOURCE)
        extra = ['-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
                 '-DCMAKE_C_FLAGS=%s %s' % (env['CFLAGS'], rt), '-DCMAKE_CXX_FLAGS=%s %s' % (env['CXXFLAGS'], rt),
                 '-DCMAKE_EXE_LINKER_FLAGS=' + env['LDFLAGS'], '-DCMAKE_SHARED_LINKER_FLAGS=' + env['LDFLAGS'],
                 '-DCMAKE_INSTALL_LIBDIR=lib'] + r.get('cmake', [])
        sysroot.cmake_cross(src, obj, extra, destdir=dest)
    elif style == 'cports-files':
        for f, rel in r['files'].items():
            put(dest, rel, cports_file('main/%s/files/%s' % (name, f)))
    elif style == 'custom':
        CUSTOM[name](src, obj, dest, env, lambda cmd, cwd, e=env: run(cmd, cwd, e, log))
    elif style == 'meson':
        cross = meson_cross(env, os.path.join(obj, 'cross.ini'))
        build_dir = os.path.join(obj, 'build')
        run([MESON, 'setup', fw(build_dir), fw(src), '--cross-file', fw(cross), '--prefix=/usr', '--libdir=lib',
             '--sysconfdir=/etc', '--localstatedir=/var', '--buildtype=release', '--wrap-mode=nodownload']
            + r.get('meson', []), obj, env, log)
        run([MESON, 'compile', '-C', fw(build_dir)], obj, env, log)
        e = dict(env)
        e['DESTDIR'] = fw(dest)
        run([MESON, 'install', '-C', fw(build_dir), '--no-rebuild'], obj, e, log)
    else:
        die('unknown style ' + style)
    if r.get('hook'):
        HOOKS[r['hook']](src, obj, dest, env)
    merge(name)
    done.add(name)
    print('pkg: %s built' % name)


if __name__ == '__main__':
    if not sys.argv[1:] or sys.argv[1] == 'list':
        for n in RECIPES:
            print('%-20s %s' % (n, 'built' if os.path.exists(os.path.join(DEST, n + '.json')) else '-'))
        sys.exit(0)
    done = set()
    for n in sys.argv[1:]:
        build(n, done)
