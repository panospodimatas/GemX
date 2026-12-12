# devkit.py - the Developer component (X9e): clang, lld and LLVM's tools for GemX, GNU make, the SDK
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\devkit.py tblgen     LLVM's and clang's tablegen as Windows programs (llvm-mingw)
#   py -I tools\devkit.py llvm       clang, lld and the LLVM tools cross-built for GEMX_ARCH's linux-musl
#   py -I tools\devkit.py            both, then GNU make (tools/pkg.py's recipe)
#
# D3 (LLVM only) for the machine itself: the same pinned llvm-project as the sysroot's runtimes, built on
# the Windows host -- first the tablegen programs the build runs (Windows .exe files), then LLVM, clang
# and lld for GemX with tools/sysroot.py's CMake cross build, one shared libLLVM, clang's defaults
# GemX's: compiler-rt, libunwind, libc++, lld.  add(stage, spec) puts the component into a slot
# (tools/mkdisk.py dev0):
#   /System/bin            clang, clang++, clang-cpp, cc, c++, cpp, ld.lld, ld, llvm-ar, -nm, -objcopy, -objdump,
#                          -ranlib, -readelf, -strip, -size, -strings, -addr2line, -symbolizer, make;
#                          wasm-opt, wasm-emscripten-finalize (A12: binaryen's, the web kit's, libbinaryen.so);
#                          ARCH-unknown-linux-musl.cfg: GemX's loader, GEM's headers and libraries
#   /System/lib            libLLVM, libclang-cpp; the crt files, musl's archives, every library's link name
#   /System/lib/clang/23   clang's own headers, compiler-rt's builtins and crtbegin/crtend; Windows's builtins
#                          (lib/windows: llvm-mingw's, the same LLVM)
#   /System/share/aesxcl/targets   the cross kits (AESBuilder's, B10c/B10e): AESXCL_KITS's NAME.ini and NAME/
#
# Every back end (B10c): GemX's clang builds for GemX's other CPUs, Linux, the BSDs, Windows (lld-link, x86-64's
# mingw-w64 in its kit), RISC-V's systems (A12: riscv64, riscv32) and the web (wasm-ld), whatever CPU it runs on.  GEMX_DEVKIT: the component's folder
# (out[-ARCH]\devkit by default; its LLVM's objects beside it in obj[-ARCH]: one built apart from the one in use)
#   /System/include        the SDK's headers: musl's, Linux's, libc++'s, every library's (exact names)
#   /System/GEM/include    GEM's: the AES, the VDI, gemlib, libtos (osbind.h, mintbind.h ...)
#   /System/GEM/lib        libaes.so, libvdi.so, libgem.so, libtos.so, libpim.so ... (the link names)
import os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw, sysroot  # noqa: E402

GEMX = hostw.GEMX
VER = sysroot.LLVM_VER
MAJOR = VER.split('.')[0]
TOP = os.path.join(GEMX, 'src', 'llvm-project-%s.src' % VER)
HOST_OBJ = os.path.join(GEMX, 'obj', 'llvm-host')       # (the tablegen programs: Windows's, any target's)
DEST = os.environ.get('GEMX_DEVKIT') or os.path.join(arch.OUT, 'devkit')
CROSS_OBJ = os.path.join(arch.OBJ, 'llvm-gemx' + ('-' + os.path.basename(DEST) if os.environ.get('GEMX_DEVKIT') else ''))
LOADER = '/System/lib/' + arch.LOADER
# LLVM's back ends: every one AESBuilder builds for (B10c; before, the machine's alone: X13e, arm X18e)
TARGETS = 'X86;AArch64;ARM;RISCV;WebAssembly'
CFG = arch.TRIPLE_FULL + '.cfg'
fw = lambda p: p.replace('\\', '/')

# what the component's /System/bin keeps of LLVM's install (LLVM_INSTALL_TOOLCHAIN_ONLY): one file a program
# (CMake's install on Windows copies where it would link), the others links to it, each acting by its name
TOOLS = ('clang', 'lld', 'llvm-ar', 'llvm-nm', 'llvm-objcopy', 'llvm-objdump', 'llvm-readobj', 'llvm-size',
         'llvm-strings', 'llvm-symbolizer', 'llvm-cxxfilt')
LINKS = {'clang++': 'clang', 'clang-cpp': 'clang', 'ld.lld': 'lld', 'llvm-ranlib': 'llvm-ar',
         'lld-link': 'lld', 'wasm-ld': 'lld',      # (B10c: lld's Windows and WebAssembly linkers, by their names)
         'llvm-strip': 'llvm-objcopy', 'llvm-readelf': 'llvm-readobj', 'llvm-addr2line': 'llvm-symbolizer',
         # the names programs and Makefiles call them by
         'cc': 'clang', 'c++': 'clang++', 'cpp': 'clang-cpp', 'ld': 'ld.lld', 'ar': 'llvm-ar', 'nm': 'llvm-nm',
         'ranlib': 'llvm-ranlib', 'strip': 'llvm-strip', 'objcopy': 'llvm-objcopy', 'objdump': 'llvm-objdump',
         'readelf': 'llvm-readelf', 'size': 'llvm-size', 'strings': 'llvm-strings', 'addr2line': 'llvm-addr2line'}
# the libraries the tools need (NEEDED): the real files, no link names
LIBS = ('libLLVM.so.%s.1' % MAJOR, 'libclang-cpp.so.%s.1' % MAJOR)
CONFIG = '''# GemX's clang (X9e): the target's defaults, read by clang, clang++ and clang-cpp (their folder's
# %s).  /usr is /System: musl's and the SDK's headers in /System/include, the libraries
# in /System/lib; the loader is GemX's own; GEM's headers and libraries beside them
-Wl,--dynamic-linker=%s
-isystem /System/GEM/include
-L/System/GEM/lib
''' % (CFG, LOADER)


def die(msg):
    sys.exit('devkit: ' + msg)


def run(cmd, cwd, log, env=None):
    with open(log, 'a', encoding='utf-8', errors='replace') as f:
        f.write('\n$ %s\n' % ' '.join(cmd))
        f.flush()
        r = subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, env=env)
    if r.returncode:
        die('failed: %s (log %s)' % (' '.join(cmd[:3]), log))


def full_src():
    """llvm/, clang/ and lld/ beside the runtimes sysroot.py unpacked, from the same pinned tree."""
    sysroot.llvm_src()
    stamp = os.path.join(TOP, '.gemx-toolchain')
    if not os.path.exists(stamp):
        pre = 'llvm-project-%s.src/' % VER
        keep = tuple(pre + d for d in ('llvm/', 'clang/', 'lld/', 'cmake/', 'third-party/'))
        print('devkit: unpacking llvm, clang and lld (some minutes)')
        with tarfile.open(sysroot.llvm_tarball()) as t:
            for m in t:
                if m.name.startswith(keep):
                    t.extract(m, os.path.dirname(TOP), filter='data')
        open(stamp, 'w').close()
    return TOP


def tblgen():
    """llvm-tblgen, llvm-min-tblgen and clang-tblgen for Windows: the cross build runs them."""
    full_src()
    os.makedirs(HOST_OBJ, exist_ok=True)
    log = os.path.join(HOST_OBJ, 'build.log')
    if os.path.exists(log):
        os.remove(log)
    cc = fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe'))
    cxx = fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang++.exe'))
    run([sysroot.CMAKE, '-G', 'Ninja', '-S', fw(os.path.join(TOP, 'llvm')), '-B', fw(HOST_OBJ),
         '-DCMAKE_MAKE_PROGRAM=' + fw(sysroot.NINJA), '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_C_COMPILER=' + cc,
         '-DCMAKE_CXX_COMPILER=' + cxx, '-DLLVM_ENABLE_PROJECTS=clang', '-DLLVM_TARGETS_TO_BUILD=X86',
         '-DLLVM_INCLUDE_TESTS=OFF', '-DLLVM_INCLUDE_EXAMPLES=OFF', '-DLLVM_INCLUDE_BENCHMARKS=OFF',
         '-DLLVM_ENABLE_ZLIB=OFF', '-DLLVM_ENABLE_ZSTD=OFF', '-DLLVM_ENABLE_LIBXML2=OFF',
         # static: llvm-mingw's libc++ and libunwind DLLs are not on the build's path (0xC0000135)
         '-DCMAKE_EXE_LINKER_FLAGS=-static'], HOST_OBJ, log)
    run([sysroot.NINJA, 'llvm-tblgen', 'llvm-min-tblgen', 'clang-tblgen'], HOST_OBJ, log)
    print('devkit: tablegen built (%s)' % os.path.join(HOST_OBJ, 'bin'))


def llvm():
    """LLVM, clang and lld for GemX (GEMX_ARCH's linux-musl), installed into out[-ARCH]\\devkit\\llvm."""
    full_src()
    hb = os.path.join(HOST_OBJ, 'bin')
    if not os.path.exists(os.path.join(hb, 'clang-tblgen.exe')):
        tblgen()
    S = sysroot.SYSROOT
    rt = '-resource-dir=%s --rtlib=compiler-rt -Qunused-arguments' % fw(sysroot.RESOURCE)
    if arch.ARCH == 'aarch64':
        rt += ' -mno-outline-atomics'               # (pkg.py's HARDEN: libLLVM.so links -nostdlib's way)
    cxx = '%s -stdlib=libc++ -nostdinc++ -isystem %s' % (rt, fw(os.path.join(S, 'usr', 'include', 'c++', 'v1')))
    ld = '-fuse-ld=lld --unwindlib=libunwind -stdlib=libc++ -Wl,-z,relro,-z,now -Wl,--dynamic-linker=' + LOADER
    out = os.path.join(DEST, 'llvm')
    if os.path.isdir(out):
        hostw.rmtree(out)
    sysroot.cmake_cross(os.path.join(TOP, 'llvm'), CROSS_OBJ, [
        '-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
        '-DCMAKE_C_FLAGS=-O2 -fstack-protector-strong %s ' % arch.STACK_CLASH + rt,
        '-DCMAKE_CXX_FLAGS=-O2 -fstack-protector-strong %s ' % arch.STACK_CLASH + cxx,
        '-DCMAKE_EXE_LINKER_FLAGS=' + ld, '-DCMAKE_SHARED_LINKER_FLAGS=' + ld, '-DCMAKE_MODULE_LINKER_FLAGS=' + ld,
        # (sysroot.cmake_cross drives clang, not clang++: libc++ named at each C++ link's end)
        '-DCMAKE_CXX_STANDARD_LIBRARIES=-lc++',
        '-DLLVM_ENABLE_PROJECTS=clang;lld', '-DLLVM_TARGETS_TO_BUILD=' + TARGETS,
        '-DLLVM_HOST_TRIPLE=' + arch.TRIPLE, '-DLLVM_DEFAULT_TARGET_TRIPLE=' + arch.TRIPLE,
        '-DLLVM_TABLEGEN=' + fw(os.path.join(hb, 'llvm-tblgen.exe')),
        '-DLLVM_MIN_TABLEGEN=' + fw(os.path.join(hb, 'llvm-min-tblgen.exe')),
        '-DCLANG_TABLEGEN=' + fw(os.path.join(hb, 'clang-tblgen.exe')), '-DLLVM_NATIVE_TOOL_DIR=' + fw(hb),
        '-DLLVM_BUILD_LLVM_DYLIB=ON', '-DLLVM_LINK_LLVM_DYLIB=ON', '-DCLANG_LINK_CLANG_DYLIB=ON',
        '-DLLVM_INSTALL_TOOLCHAIN_ONLY=ON', '-DLLVM_ENABLE_PIC=ON',
        '-DLLVM_ENABLE_ZLIB=ON', '-DLLVM_ENABLE_ZSTD=OFF', '-DLLVM_ENABLE_LIBXML2=OFF', '-DLLVM_ENABLE_LIBEDIT=OFF',
        '-DLLVM_ENABLE_LIBPFM=OFF', '-DLLVM_ENABLE_BINDINGS=OFF', '-DLLVM_ENABLE_OCAMLDOC=OFF',
        '-DLLVM_INCLUDE_TESTS=OFF', '-DLLVM_INCLUDE_EXAMPLES=OFF', '-DLLVM_INCLUDE_BENCHMARKS=OFF',
        '-DLLVM_INCLUDE_DOCS=OFF', '-DCLANG_INCLUDE_TESTS=OFF', '-DCLANG_INCLUDE_DOCS=OFF',
        '-DCLANG_ENABLE_ARCMT=OFF', '-DCLANG_ENABLE_STATIC_ANALYZER=OFF', '-DCLANG_PLUGIN_SUPPORT=OFF',
        '-DCLANG_DEFAULT_RTLIB=compiler-rt', '-DCLANG_DEFAULT_UNWINDLIB=libunwind',
        '-DCLANG_DEFAULT_CXX_STDLIB=libc++', '-DCLANG_DEFAULT_LINKER=lld', '-DCLANG_DEFAULT_PIE_ON_LINUX=ON',
        '-DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF'], destdir=out, keep=True)
    # the back ends it was built for, read by add(): an LLVM built before B10c (the machine's alone) in the folder
    open(os.path.join(out, 'targets'), 'w', newline='\n').write(TARGETS + '\n')
    print('devkit: LLVM %s, clang and lld in %s' % (VER, out))


def add(stage, spec, gem_out):
    """the component into a slot being made (stage: its tree, spec: mke2fs's spec lines); the folders it wants with
    exact names (D27: the cross kits whose names would fold together), for mke2fs's exact list."""
    import pkg
    S = sysroot.SYSROOT
    llvm_out = os.path.join(DEST, 'llvm', 'usr')
    if not os.path.isdir(llvm_out):
        die('no %s (py -I tools\\devkit.py)' % llvm_out)
    stamp = os.path.join(DEST, 'llvm', 'targets')
    built = open(stamp).read().strip() if os.path.exists(stamp) else 'the machine\'s alone (before B10c)'
    if built != TARGETS:
        die('%s is LLVM for %s, not %s: py -I tools\\devkit.py again' % (DEST, built, TARGETS))
    sb = os.path.join(stage, 'System')

    def copy(src, rel, mode=0o644):
        d = os.path.join(sb, *rel.split('/'))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copyfile(src, d)
        spec.append('m /System/%s %04o 0 0' % (rel, mode))

    def link(rel, target):
        d = os.path.join(sb, *rel.split('/'))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        spec.append('l /System/%s %s' % (rel, target))

    def tree(src, rel):
        for root, dirs, files in os.walk(src):
            sub = os.path.relpath(root, src).replace('\\', '/')
            for f in files:
                p = os.path.join(root, f)
                r = rel + ('' if sub == '.' else '/' + sub) + '/' + f
                if os.path.islink(p):
                    link(r, os.readlink(p).replace('\\', '/'))
                else:
                    copy(p, r)
    # the tools, the links acting as the others, their libraries, clang's headers
    bindir = os.path.join(llvm_out, 'bin')
    for t in TOOLS:
        copy(os.path.join(bindir, t), 'bin/' + t, 0o755)
    for a, b in LINKS.items():
        link('bin/' + a, b)
    cfg = os.path.join(DEST, CFG)
    open(cfg, 'w', newline='\n').write(CONFIG)
    copy(cfg, 'bin/' + CFG)
    for f in LIBS:
        if os.path.exists(os.path.join(sb, 'lib', f)):
            continue                                # (libLLVM: the system's already, Mesa's on the PC, X26a)
        copy(os.path.join(llvm_out, 'lib', f), 'lib/' + f)
    tree(os.path.join(llvm_out, 'lib', 'clang', MAJOR, 'include'), 'lib/clang/%s/include' % MAJOR)
    tree(os.path.join(sysroot.RESOURCE, 'lib'), 'lib/clang/%s/lib' % MAJOR)
    # Windows's compiler-rt builtins (B10c): llvm-mingw's (its clang the same LLVM, 23.1.4, as GemX's), where clang
    # looks for a *-w64-mingw32 program's (lib/windows/libclang_rt.builtins-ARCH.a)
    mw = os.path.dirname(hostw.LLVM_MINGW)
    rtw = os.path.join(mw, 'lib', 'clang', MAJOR, 'lib', 'windows')
    if not os.path.isdir(rtw):
        die('no %s (llvm-mingw with clang %s)' % (rtw, MAJOR))
    for a in ('x86_64', 'aarch64', 'i386', 'arm'):
        f = 'libclang_rt.builtins-%s.a' % a
        if os.path.exists(os.path.join(rtw, f)):
            copy(os.path.join(rtw, f), 'lib/clang/%s/lib/windows/%s' % (MAJOR, f))
    # the SDK: every header, the crt files, musl's archives, every library's link name (to its .so.N)
    tree(os.path.join(S, 'usr', 'include'), 'include')
    lib = os.path.join(S, 'usr', 'lib')
    for f in sorted(os.listdir(lib)):
        p = os.path.join(lib, f)
        if os.path.isdir(p):
            continue
        if f.endswith('.o') or f in ('libc.a', 'libm.a', 'libpthread.a', 'librt.a', 'libdl.a', 'libutil.a',
                                     'libxnet.a', 'libcrypt.a', 'libresolv.a'):
            copy(p, 'lib/' + f)
        elif f.endswith('.so') and f != 'libc.so':
            if os.path.islink(p):
                link('lib/' + f, os.readlink(p).replace('\\', '/'))
            elif open(p, 'rb').read(4) != b'\x7fELF':
                copy(p, 'lib/' + f)                 # a linker script (libc++.so: libc++.so.1 and libc++abi)
    # Turbo Vision (tools/tvision.py): <tvision/tv.h>, -ltvision; a Borland program's own headers with
    # -I/System/include/tvision/compat/borland
    import tvision
    if not os.path.exists(os.path.join(tvision.OUT, 'include', 'tvision', 'tv.h')):
        die('no Turbo Vision (py -I tools\\tvision.py lib)')
    tree(os.path.join(tvision.OUT, 'include', 'tvision'), 'include/tvision')
    link('lib/libtvision.so', 'libtvision.so.0')
    # GEM's SDK
    gi = os.path.join(sb, 'GEM', 'include')
    for d in ('gem/lib/aes', 'gem/lib/vdi', 'gem/lib/theme', 'gem/lib/sys', 'gem/lib/gemlib', 'lib/tos/include'):
        src = os.path.join(REPO, *d.split('/'))
        for f in sorted(os.listdir(src)):
            if f.endswith('.h') and not os.path.exists(os.path.join(gi, f)):
                copy(os.path.join(src, f), 'GEM/include/' + f)
    for d in ('gem/lib/gemlib/mint', 'lib/tos/include/mint'):     # <mint/osbind.h>, <mint/cookie.h> ...
        src = os.path.join(REPO, *d.split('/'))
        for f in sorted(os.listdir(src)):
            if f.endswith('.h'):
                copy(os.path.join(src, f), 'GEM/include/mint/' + f)
    # the GEM libraries beyond gemlib (tools/gemlibs.py): <cflib.h>, <windom.h>, <flydial/*.h>, <graphics.h>,
    # <portab.h>, the Pure C and Turbo C profiles (compat/: -I/System/GEM/include/compat/purec -include
    # compat/purec.h; -include compat/turboc.h)
    import gemlibs
    if not os.path.exists(os.path.join(gemlibs.INC, 'cflib.h')):
        die('no GEM libraries (py -I tools\\gemlibs.py libs)')
    for root, dirs, files in os.walk(gemlibs.INC):
        sub = os.path.relpath(root, gemlibs.INC).replace(os.sep, '/')
        for f in sorted(files):
            rel = 'GEM/include/' + ('' if sub == '.' else sub + '/') + f
            if not os.path.exists(os.path.join(sb, *rel.split('/'))):     # (<portab.h>: gemlib's, above)
                copy(os.path.join(root, f), rel)
    for n in ('aes', 'vdi', 'gem', 'tos') + gemlibs.LIBS:
        link('GEM/lib/lib%s.so' % n, 'lib%s.so.0' % n)
    # AESXCL's SDK (tools/aesxcl.py, X22): <aesxcl.h> in /System/GEM/include/aesxcl, -laesxcl (and <axcode.h>,
    # -laxcode: TCodeEdit, A7c); aesxcl-cc and
    # aesxcl-c++, cc and c++ with them
    import aesxcl
    if not os.path.exists(os.path.join(aesxcl.OUT, 'include', 'aesxcl', 'aesxcl.h')):
        die('no AESXCL SDK (py -I tools\\aesxcl.py sdk)')
    tree(os.path.join(aesxcl.OUT, 'include', 'aesxcl'), 'GEM/include/aesxcl')
    link('GEM/lib/libaesxcl.so', 'libaesxcl.so.0')
    link('GEM/lib/libaxcode.so', 'libaxcode.so.0')                   # (<axcode.h>, -laxcode: TCodeEdit)
    for n in ('aesxcl-cc', 'aesxcl-c++'):
        copy(os.path.join(aesxcl.OUT, 'bin', n), 'bin/' + n, 0o755)
    # libpim (tools/pim.py, X11d): <pim.h> and -lpim, the calendars', contacts' and reminders' library
    copy(os.path.join(REPO, 'lib', 'pim', 'pim.h'), 'GEM/include/pim.h')
    link('GEM/lib/libpim.so', 'libpim.so.0')
    # GNU make
    make = os.path.join(pkg.DEST, 'make', 'usr', 'bin', 'make')
    if not os.path.exists(make):
        die('no make (py -I tools\\pkg.py make)')
    copy(make, 'bin/make', 0o755)
    # (A12) binaryen's steps of a web page's link (AES-X's web kit, its bin/aesxcl-web): after wasm-ld
    byn = os.path.join(pkg.DEST, 'binaryen', 'usr')
    if not os.path.exists(os.path.join(byn, 'lib', 'libbinaryen.so')):
        die('no binaryen (py -I tools\\pkg.py binaryen)')
    for n in ('wasm-opt', 'wasm-emscripten-finalize'):
        copy(os.path.join(byn, 'bin', n), 'bin/' + n, 0o755)
    copy(os.path.join(byn, 'lib', 'libbinaryen.so'), 'lib/libbinaryen.so', 0o755)
    return kits(copy, tree)


def kits(copy, tree):
    """the cross kits (B10c): AESXCL_KITS's NAME.ini files and NAME/ folders into /System/share/aesxcl/targets,
    as AESBuilder stages them (its GemX edition); a kit folder with names that fold together (a BSD's sysroot) kept
    with exact names, the others folded (windows-x64: a Windows program's <Windows.h> is mingw-w64's windows.h).
    No AESXCL_KITS: none."""
    src = os.environ.get('AESXCL_KITS')
    if not src:
        return []
    if not os.path.isdir(src):
        die('no %s (AESXCL_KITS)' % src)
    exact = []
    for n in sorted(os.listdir(src)):
        p = os.path.join(src, n)
        rel = 'share/aesxcl/targets/' + n
        if os.path.isdir(p):
            seen, clash = set(), False
            for root, dirs, files in os.walk(p):
                for f in dirs + files:
                    k = os.path.relpath(os.path.join(root, f), p).lower()
                    clash = clash or k in seen
                    seen.add(k)
            tree(p, rel)
            if clash:
                exact.append('/System/' + rel)
            print('devkit: kit %s (%s names)' % (n, 'exact' if clash else 'folded'))
        elif n.endswith('.ini'):
            copy(p, rel)
    return exact
    print('devkit: the Developer component in the slot (clang %s, lld, make, the SDK)' % VER)


def main(argv):
    if argv[:1] == ['tblgen']:
        tblgen()
    elif argv[:1] == ['llvm']:
        llvm()
    elif not argv:
        tblgen()
        llvm()
        import pkg
        pkg.build('make')
    else:
        die('usage: devkit.py [tblgen|llvm]')


if __name__ == '__main__':
    main(sys.argv[1:])
