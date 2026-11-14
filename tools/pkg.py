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
}


def die(msg):
    sys.exit('pkg: ' + msg)


def pin(name):
    for folder, url, a, h in fetch.pins():
        if folder == 'pkg/' + name:
            return fetch.path_of(folder, url)
    die('no pin for %s (pins.txt, folder pkg/%s)' % (name, name))


def tool_env():
    e = hostw.env()
    fw = lambda p: p.replace('\\', '/')
    # the runtime choice lives in CC (libtool drops --rtlib from link lines it passes on);
    # -Qunused-arguments keeps the link-only flags quiet on compiles, else -Werror checks fail
    base = ('--target=%s --sysroot=%s -resource-dir=%s --rtlib=compiler-rt --unwindlib=libunwind '
            '-Qunused-arguments' % (TARGET, fw(S), fw(sysroot.RESOURCE)))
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
        'TMPDIR': os.path.join(GEMX, 'tmp'),
        # autoconf can't find busybox's applets without .exe
        'SED': 'sed', 'GREP': 'grep', 'EGREP': 'grep -E', 'FGREP': 'grep -F', 'AWK': 'awk', 'MKDIR_P': 'mkdir -p',
        'ac_cv_path_SED': 'sed', 'ac_cv_path_GREP': 'grep', 'ac_cv_path_EGREP': 'grep -E',
        'ac_cv_path_FGREP': 'grep -F', 'ac_cv_path_EGREP_TRADITIONAL': 'grep -E',
        'gl_cv_posix_shell': 'sh',              # gnulib's probe looks in Unix paths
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


def build(name, done=None):
    done = done if done is not None else set()
    if name in done:
        return
    r = RECIPES.get(name) or die('no recipe ' + name)
    for d in r.get('deps', []):
        build(d, done)
    src = unpack(name)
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
        rt = '-resource-dir=%s' % fw(sysroot.RESOURCE)
        extra = ['-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
                 '-DCMAKE_C_FLAGS=%s %s' % (env['CFLAGS'], rt), '-DCMAKE_CXX_FLAGS=%s %s' % (env['CXXFLAGS'], rt),
                 '-DCMAKE_EXE_LINKER_FLAGS=' + env['LDFLAGS'], '-DCMAKE_SHARED_LINKER_FLAGS=' + env['LDFLAGS'],
                 '-DCMAKE_INSTALL_LIBDIR=lib'] + r.get('cmake', [])
        sysroot.cmake_cross(src, obj, extra, destdir=dest)
    else:
        die('unknown style ' + style)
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
