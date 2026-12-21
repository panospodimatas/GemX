# sysroot.py - the target sysroot, built on the Windows host (D3, D5; X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\sysroot.py [headers|musl-static|builtins|musl|cxx|all]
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
import arch, fetch, hostw, kernel  # noqa: E402

GEMX = hostw.GEMX
SYSROOT = arch.SYSROOT                      # (GEMX_ARCH's: sysroot_64, sysrootarch64)
TARGET = arch.TRIPLE
MUSL_PATCH = os.path.join(REPO, 'patches', 'musl-win', 'windows-host.patch')


def die(msg):
    sys.exit('sysroot: ' + msg)


def musl_tarball():
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'musl'][0]


def musl_src():
    return os.path.join(GEMX, 'src', os.path.basename(musl_tarball())[:-len('.tar.gz')])


def run(cmd, cwd, log=None, extra_env=None):
    env = hostw.env()
    env.update(extra_env or {})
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


def sysroot_dir():
    """The sysroot is a case-sensitive folder: the kernel's headers have names that differ only in
    case (linux/netfilter/xt_MARK.h, xt_mark.h)."""
    if not os.path.isdir(SYSROOT):
        kernel.case_sensitive(os.path.dirname(SYSROOT))
        os.makedirs(SYSROOT)
    return SYSROOT


def headers():
    """The kernel's user headers (6.18.69): Kbuild's headers target, copied by us (headers_install
    copies with rsync)."""
    src = kernel.unpack()
    obj = os.path.join(arch.OBJ, 'kernel', 'headers')
    if not os.path.isdir(obj):
        kernel.case_sensitive(obj)
    fw = lambda p: p.replace('\\', '/')
    if kernel.make(src, ['O=' + fw(obj), 'headers'], os.path.join(obj, 'headers.log')):
        print(open(os.path.join(obj, 'headers.log'), encoding='utf-8', errors='replace').read()[-3000:])
        die('make headers failed')
    top = os.path.join(obj, 'usr', 'include')
    dst = os.path.join(sysroot_dir(), 'usr', 'include')
    n = 0
    for root, dirs, files in os.walk(top):
        for f in files:
            if f.endswith('.h'):
                d = os.path.join(dst, os.path.relpath(root, top))
                os.makedirs(d, exist_ok=True)
                shutil.copyfile(os.path.join(root, f), os.path.join(d, f))
                n += 1
    print('sysroot: %d kernel headers in %s' % (n, dst))


def musl(static_only=False):
    src = musl_src()
    # the Windows host build's patch, then GemX's own (patches/musl: the loader's default path)
    own = os.path.join(REPO, 'patches', 'musl')
    patches = ([MUSL_PATCH] if os.path.exists(MUSL_PATCH) else []) + sorted(
        os.path.join(own, p) for p in (os.listdir(own) if os.path.isdir(own) else []) if p.endswith('.patch'))
    # (X27g: and on RISC-V patches/musl-riscv, its clone.s's stack alignment -- the other ports' musl as it was)
    rv = os.path.join(REPO, 'patches', 'musl-riscv')
    if arch.ARCH.startswith('riscv'):
        patches += sorted(os.path.join(rv, p) for p in os.listdir(rv) if p.endswith('.patch'))
    h = hashlib.sha256(b''.join(open(p, 'rb').read() for p in patches)).hexdigest()[:16]
    stamp = os.path.join(src, '.gemx-' + h)
    if not os.path.exists(stamp):
        if os.path.isdir(src):
            shutil.rmtree(src)
        with tarfile.open(musl_tarball()) as t:
            t.extractall(os.path.dirname(src), filter='data')
        for p in patches:
            run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', p], src)
        open(stamp, 'w').close()
    obj = os.path.join(arch.OBJ, 'musl')
    if os.path.isdir(obj):
        shutil.rmtree(obj)
    os.makedirs(obj)
    fw = lambda p: p.replace('\\', '/')
    cc = 'clang --target=%s -fuse-ld=lld' % TARGET
    sh = os.path.join(hostw.BIN, 'busybox.exe')
    libcc = os.path.join(RESOURCE, 'lib', arch.TRIPLE_FULL, 'libclang_rt.builtins.a')
    if not static_only and not os.path.exists(libcc):
        die('no compiler-rt builtins (py -I tools\\sysroot.py builtins)')
    run([sh, 'sh', '-c', 'CC="%s" AR=llvm-ar RANLIB=llvm-ranlib LIBCC="%s" %s/configure --target=%s '
         '--prefix=/usr --syslibdir=/System/lib --disable-wrapper' % (cc, fw(libcc) if not static_only else ' ',
                                                                       fw(src), TARGET)], obj,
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
    # musl's install links the loader to /usr/lib/libc.so with an absolute symlink, which
    # busybox makes into a Windows path; in the sysroot the loader is a copy (D26: /usr is
    # /System, so on the disk both names are one file)
    ld = os.path.join(SYSROOT, 'System', 'lib', arch.LOADER)
    if os.path.lexists(ld):
        os.remove(ld)
    shutil.copyfile(os.path.join(SYSROOT, 'usr', 'lib', 'libc.so'), ld)
    print('sysroot: musl in ' + SYSROOT)


LLVM_VER = '23.1.4'
RESOURCE = os.path.join(SYSROOT, 'usr', 'lib', 'clang', LLVM_VER.split('.')[0])
CMAKE = shutil.which('cmake') or 'cmake'
NINJA = os.path.join('D:\\claudelocal', 'tools-venv', 'mesa', 'Scripts', 'ninja.exe')


def llvm_tarball():
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'llvm'][0]


def llvm_src():
    """llvm-project's runtimes (compiler-rt, libunwind, libc++abi, libc++) and the CMake parts
    they need, unpacked once from the pinned whole tree."""
    top = os.path.join(GEMX, 'src', 'llvm-project-%s.src' % LLVM_VER)
    stamp = os.path.join(top, '.gemx-runtimes2')
    if not os.path.exists(stamp):
        pre = 'llvm-project-%s.src/' % LLVM_VER
        keep = tuple(pre + d for d in ('compiler-rt/', 'cmake/', 'libunwind/', 'libcxx/', 'libcxxabi/', 'runtimes/',
                                       'llvm/cmake/', 'llvm/utils/llvm-lit', 'third-party/',
                                       'libc/'))      # libc++ uses llvm-libc's shared/ headers
        print('sysroot: unpacking the LLVM runtimes (a few minutes)')
        with tarfile.open(llvm_tarball()) as t:
            for m in t:
                if m.name.startswith(keep):
                    t.extract(m, os.path.dirname(top), filter='data')
        open(stamp, 'w').close()
    return top


def cmake_cross(src, obj, extra, destdir=None, keep=False, env=None, target=None):
    """A CMake build for GEMX_ARCH's linux-musl with llvm-mingw's clang through gxwrap; keep: the build folder
    kept, so that a long build (devkit's LLVM) goes on where it stopped; target: another --target (builtins')."""
    target = target or TARGET
    if os.path.isdir(obj) and not keep:
        shutil.rmtree(obj)
    os.makedirs(obj, exist_ok=True)
    fw = lambda p: p.replace('\\', '/')
    w = lambda n: fw(os.path.join(hostw.LLVMW, n + '.exe'))
    args = [CMAKE, '-G', 'Ninja', '-S', fw(src), '-B', fw(obj), '-DCMAKE_MAKE_PROGRAM=' + fw(NINJA),
            '-DCMAKE_SYSTEM_NAME=Linux', '-DCMAKE_SYSTEM_PROCESSOR=' + arch.A['cmake'], '-DCMAKE_BUILD_TYPE=Release',
            '-DCMAKE_C_COMPILER=' + w('clang'), '-DCMAKE_CXX_COMPILER=' + w('clang'),
            '-DCMAKE_ASM_COMPILER=' + w('clang'), '-DCMAKE_C_COMPILER_TARGET=' + target,
            '-DCMAKE_CXX_COMPILER_TARGET=' + target, '-DCMAKE_ASM_COMPILER_TARGET=' + target,
            '-DCMAKE_SYSROOT=' + fw(SYSROOT), '-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY',
            '-DCMAKE_AR=' + w('llvm-ar'), '-DCMAKE_RANLIB=' + w('llvm-ranlib'), '-DCMAKE_NM=' + w('llvm-nm'),
            # programs the build runs are the host's, never the sysroot's (Poppler found its Linux sed, X11a)
            '-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER'] + extra
    run(args, obj, os.path.join(obj, 'configure.log'), env)        # (env: pkg-config's for the sysroot, X11a)
    run([NINJA], obj, os.path.join(obj, 'build.log'), env)
    run([CMAKE, '--install', '.'], obj, os.path.join(obj, 'install.log'),
        {'DESTDIR': destdir.replace('\\', '/')} if destdir else None)


def builtins():
    """compiler-rt's builtins and crtbegin/crtend, in a clang resource directory inside the
    sysroot (clang -resource-dir=<sysroot>/usr/lib/clang/23 --rtlib=compiler-rt)."""
    top = llvm_src()
    target, extra = TARGET, []
    if arch.ARCH == 'arm':
        # compiler-rt knows 32-bit ARM by the triple's first word: armv6kz is none of its names, so its
        # full set (arm) for the ARM1176 with VFP, then where clang looks for armv6kz's (X18)
        target = 'arm-linux-musleabihf'
        f = '-march=armv6kz -mfpu=vfpv2 -mfloat-abi=hard'
        # (its new double-precision assembly needs ARMv6T2's movw: the C helpers instead; VFP does them anyway)
        extra = ['-DCMAKE_C_FLAGS=' + f, '-DCMAKE_ASM_FLAGS=' + f, '-DCOMPILER_RT_ARM_OPTIMIZED_FP=OFF']
    if arch.ARCH in ('i386', 'riscv32'):
        # (X27e) i386's uint64_t is 4-byte aligned in memory, so clang makes OpenSSL's __atomic_load(&u64) a call to
        # the generic helper: compiler-rt's atomic.c in the builtins, lock-free for 8 bytes (CMPXCHG8B), not -latomic;
        # (X27g) RV32's A extension has no 64-bit LR/SC: the same helpers (locked there)
        extra = ['-DCOMPILER_RT_EXCLUDE_ATOMIC_BUILTIN=OFF']
    cmake_cross(os.path.join(top, 'compiler-rt', 'lib', 'builtins'), os.path.join(arch.OBJ, 'builtins'),
                ['-DCOMPILER_RT_DEFAULT_TARGET_ONLY=ON', '-DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=ON',
                 '-DCMAKE_INSTALL_PREFIX=' + RESOURCE.replace('\\', '/')] + extra, target=target)
    if target != TARGET:
        made = os.path.join(RESOURCE, 'lib', target.replace('-linux-', '-unknown-linux-', 1))
        shutil.copytree(made, os.path.join(RESOURCE, 'lib', arch.TRIPLE_FULL), dirs_exist_ok=True)
    # the compiler's own headers (stddef.h, stdarg.h, the intrinsics) beside them
    inc = os.path.join(os.path.dirname(hostw.LLVM_MINGW), 'lib', 'clang', LLVM_VER.split('.')[0], 'include')
    shutil.copytree(inc, os.path.join(RESOURCE, 'include'), dirs_exist_ok=True)
    print('sysroot: compiler-rt builtins in ' + RESOURCE)


def cxx():
    """libunwind, libc++abi and libc++ (LLVM's runtimes build) for musl, on compiler-rt, into
    <sysroot>/usr; C++ programs then link with --rtlib=compiler-rt --unwindlib=libunwind
    -stdlib=libc++ (D3: LLVM only)."""
    top = llvm_src()
    fw = lambda p: p.replace('\\', '/')
    rt = '-resource-dir=%s --rtlib=compiler-rt' % fw(RESOURCE)
    cmake_cross(os.path.join(top, 'runtimes'), os.path.join(arch.OBJ, 'cxx'), [
        '-DLLVM_ENABLE_RUNTIMES=libunwind;libcxxabi;libcxx', '-DCMAKE_INSTALL_PREFIX=' + fw(os.path.join(SYSROOT, 'usr')),
        '-DCMAKE_C_FLAGS=' + rt, '-DCMAKE_CXX_FLAGS=' + rt, '-DCMAKE_ASM_FLAGS=' + rt,
        '-DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld --unwindlib=none',
        '-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld --unwindlib=none',
        # musl and compiler-rt are in the sysroot by now: let CMake's checks link test programs
        # (compile-only checks found -latomic and __cxa_thread_atexit_impl that musl hasn't)
        '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
        '-DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF', '-DLIBCXX_HAS_MUSL_LIBC=ON',
        '-DLIBUNWIND_USE_COMPILER_RT=ON', '-DLIBCXXABI_USE_COMPILER_RT=ON', '-DLIBCXX_USE_COMPILER_RT=ON',
        '-DLIBCXXABI_USE_LLVM_UNWINDER=ON', '-DLIBCXXABI_ENABLE_STATIC_UNWINDER=OFF',
        # CMake's checks only compile in a cross build; musl has no __cxa_thread_atexit_impl
        '-DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=OFF',
        '-DLIBCXX_INCLUDE_TESTS=OFF', '-DLIBCXX_INCLUDE_BENCHMARKS=OFF', '-DLIBCXXABI_INCLUDE_TESTS=OFF',
        '-DLIBUNWIND_INCLUDE_TESTS=OFF', '-DLIBCXX_ENABLE_LOCALIZATION=ON',
        '-DLIBCXX_INSTALL_MODULES=OFF', '-DLLVM_INCLUDE_TESTS=OFF', '-DLLVM_INCLUDE_DOCS=OFF'])
    print('sysroot: libunwind, libc++abi, libc++ in ' + os.path.join(SYSROOT, 'usr'))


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
    if not os.path.exists(os.path.join(hostw.LLVMW, 'gxwrap.exe')):
        hostw.build_wrap()          # (RISC-V's own wrappers, host\llvmw-all: clang on PATH is llvm-mingw's otherwise, D52)
    # the order matters: compiler-rt needs musl's headers, musl's libc.so needs compiler-rt
    if what in ('headers', 'all'):
        headers()
    if what in ('musl-static', 'all'):
        musl(static_only=True)
    if what in ('builtins', 'all'):
        builtins()
    if what in ('musl', 'all'):
        musl()
    if what in ('cxx', 'all'):
        cxx()
