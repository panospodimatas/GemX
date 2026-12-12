# mesaclc.py - Mesa's build programs for the Windows host (X26a): mesa_clc, vtn_bindgen2, glslangValidator
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mesaclc.py [all|llvm|spirv|translator|glslang|clc]
#
# Mesa's Intel drivers (iris, anv, hasvk) and NVK carry shaders written in OpenCL C, compiled while Mesa
# builds: mesa_clc turns them into SPIR-V (clang's front end and Khronos' SPIRV-LLVM-Translator), vtn_bindgen2
# makes C from that.  A cross build runs both as the build machine's programs (meson's -Dmesa-clc=system), so
# they are Windows programs here, built from the same pinned sources:
#   llvm        LLVM 23.1.4 and clang's libraries, static, for Windows (llvm-mingw), the tablegen programs
#               tools/devkit.py's (obj\llvm-host)
#   spirv       SPIRV-Tools (vulkan-sdk-1.4.363.0, on the SDK's SPIRV-Headers), static
#   translator  SPIRV-LLVM-Translator 23.1.4 (LLVM 23's), static, on the SPIRV-Headers commit it names
#   glslang     glslangValidator 16.6.0: the Vulkan drivers' GLSL (meta shaders, ray tracing's BVH) to SPIR-V
#   clc         Mesa 26.2.5's own mesa_clc and vtn_bindgen2, from tools/pkg.py's source (recipes/mesa applied),
#               a native meson build with no drivers
# Everything lands in D:\claudelocal\gemx\host\clc (bin\: mesa_clc.exe, vtn_bindgen2.exe, glslangValidator.exe;
# lib\ and include\ the libraries'); GemX's system carries none of it.
import os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import fetch, hostw, sysroot  # noqa: E402

GEMX = os.path.join('D:\\claudelocal', 'gemx')
PREFIX = os.path.join(hostw.HOST, 'clc')
SRC = os.path.join(hostw.HOST, 'src')
OBJ = os.path.join(GEMX, 'obj', 'host-clc')
TOP = os.path.join(GEMX, 'src', 'llvm-project-%s.src' % sysroot.LLVM_VER)
HOST_TBLGEN = os.path.join(GEMX, 'obj', 'llvm-host', 'bin')          # (tools/devkit.py tblgen)
CMAKE = os.path.join(os.path.dirname(sysroot.NINJA), 'cmake.exe')         # (the meson venv's, beside ninja)
CC = os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe')
CXX = os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang++.exe')
fw = lambda p: p.replace('\\', '/')


def die(msg):
    sys.exit('mesaclc: ' + msg)


def run(cmd, cwd, log, env=None):
    with open(log, 'a', encoding='utf-8', errors='replace') as f:
        f.write('\n$ %s\n' % ' '.join(cmd))
        f.flush()
        r = subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, env=env)
    if r.returncode:
        print(open(log, encoding='utf-8', errors='replace').read()[-3000:])
        die('failed: %s (log %s)' % (' '.join(cmd[:3]), log))


def env():
    e = dict(os.environ)
    e['PATH'] = os.pathsep.join([os.path.join(PREFIX, 'bin'), hostw.LLVM_MINGW, hostw.BIN,
                                 os.path.dirname(sysroot.NINJA), os.path.join(os.environ['SystemRoot'], 'System32')])
    return e


def tarball(folder):
    for f, url, _a, _h in fetch.pins():
        if f == folder:
            return fetch.path_of(f, url)
    die('no pin in folder ' + folder)


def unpack(folder):
    """host/NAME's tarball into host\\src (its one top folder), once."""
    t = tarball(folder)
    with tarfile.open(t) as tf:
        top = tf.getmembers()[0].name.split('/')[0]
        dst = os.path.join(SRC, top)
        stamp = os.path.join(dst, '.gemx-unpacked')
        if not os.path.exists(stamp):
            if os.path.isdir(dst):
                hostw.rmtree(dst)
            tf.extractall(SRC, filter='data')
            open(stamp, 'w').close()
    return dst


def cmake(name, src, args):
    obj = os.path.join(OBJ, name)
    os.makedirs(obj, exist_ok=True)
    log = os.path.join(OBJ, name + '.log')
    if os.path.exists(log):
        os.remove(log)
    run([CMAKE, '-G', 'Ninja', '-S', fw(src), '-B', fw(obj), '-DCMAKE_MAKE_PROGRAM=' + fw(sysroot.NINJA),
         '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_C_COMPILER=' + fw(CC), '-DCMAKE_CXX_COMPILER=' + fw(CXX),
         '-DCMAKE_INSTALL_PREFIX=' + fw(PREFIX), '-DCMAKE_PREFIX_PATH=' + fw(PREFIX),
         '-DBUILD_SHARED_LIBS=OFF',
         # static programs: llvm-mingw's libc++ and libunwind DLLs are not on a build's path (0xC0000135)
         '-DCMAKE_EXE_LINKER_FLAGS=-static'] + args, obj, log, env())
    return obj, log


def llvm():
    """LLVM's and clang's static libraries, headers, llvm-config and the CMake package (mesa_clc's and the
    translator's), for Windows."""
    import devkit
    devkit.full_src()
    for t in ('llvm-tblgen.exe', 'llvm-min-tblgen.exe', 'clang-tblgen.exe'):
        if not os.path.exists(os.path.join(HOST_TBLGEN, t)):
            die('no %s (py -I tools\\devkit.py tblgen)' % t)
    obj, log = cmake('llvm', os.path.join(TOP, 'llvm'), [
        '-DLLVM_ENABLE_PROJECTS=clang', '-DLLVM_TARGETS_TO_BUILD=X86',
        '-DLLVM_TABLEGEN=' + fw(os.path.join(HOST_TBLGEN, 'llvm-tblgen.exe')),
        '-DCLANG_TABLEGEN=' + fw(os.path.join(HOST_TBLGEN, 'clang-tblgen.exe')),
        '-DLLVM_INCLUDE_TESTS=OFF', '-DLLVM_INCLUDE_EXAMPLES=OFF', '-DLLVM_INCLUDE_BENCHMARKS=OFF',
        '-DLLVM_INCLUDE_DOCS=OFF', '-DCLANG_INCLUDE_TESTS=OFF', '-DCLANG_INCLUDE_DOCS=OFF',
        '-DLLVM_BUILD_TOOLS=OFF', '-DCLANG_BUILD_TOOLS=OFF', '-DLLVM_INCLUDE_UTILS=OFF',
        '-DLLVM_ENABLE_ZLIB=OFF', '-DLLVM_ENABLE_ZSTD=OFF', '-DLLVM_ENABLE_LIBXML2=OFF',
        '-DLLVM_ENABLE_LIBEDIT=OFF', '-DLLVM_ENABLE_LIBPFM=OFF',
        '-DLLVM_ENABLE_BINDINGS=OFF', '-DCLANG_ENABLE_STATIC_ANALYZER=OFF',
        '-DCLANG_ENABLE_OBJC_REWRITER=OFF'])
    run([sysroot.NINJA, 'llvm-config', 'install-llvm-libraries', 'install-llvm-headers', 'install-cmake-exports',
         'install-clang-libraries', 'install-clang-headers', 'install-clang-resource-headers',
         'install-clang-cmake-exports'], obj, log, env())
    # (llvm-config has no install target with the tools off: it reads its prefix from where it is)
    shutil.copyfile(os.path.join(obj, 'bin', 'llvm-config.exe'), os.path.join(PREFIX, 'bin', 'llvm-config.exe'))
    # (LLVM's CMake package names the tablegen programs it was built with: the translator's find_package wants them)
    for t in ('llvm-tblgen.exe', 'llvm-min-tblgen.exe', 'clang-tblgen.exe'):
        shutil.copyfile(os.path.join(HOST_TBLGEN, t), os.path.join(PREFIX, 'bin', t))
    print('mesaclc: LLVM %s and clang libraries in %s' % (sysroot.LLVM_VER, PREFIX))


def spirv():
    # (the headers not installed: the translator wants its own, newer ones; Mesa carries its own)
    hdr = unpack('host/spirv-headers')
    tools = unpack('host/spirv-tools')
    obj, log = cmake('spirv-tools', tools, [
        '-DSPIRV-Headers_SOURCE_DIR=' + fw(hdr), '-DSPIRV_SKIP_TESTS=ON', '-DSPIRV_SKIP_EXECUTABLES=ON',
        '-DSPIRV_WERROR=OFF', '-DSPIRV_TOOLS_BUILD_STATIC=ON'])
    run([sysroot.NINJA, 'install'], obj, log, env())
    print('mesaclc: SPIRV-Tools in %s' % PREFIX)


def translator():
    hdr = unpack('host/spirv-headers-translator')        # (its spirv-headers-tag.conf's commit)
    src = unpack('host/spirv-llvm-translator')
    obj, log = cmake('spirv-llvm-translator', src, [
        '-DLLVM_DIR=' + fw(os.path.join(PREFIX, 'lib', 'cmake', 'llvm')),
        '-DLLVM_EXTERNAL_SPIRV_HEADERS_SOURCE_DIR=' + fw(hdr), '-DLLVM_SPIRV_INCLUDE_TESTS=OFF',
        '-DLLVM_SPIRV_BUILD_EXTERNAL=YES'])
    run([sysroot.NINJA, 'install'], obj, log, env())
    print('mesaclc: SPIRV-LLVM-Translator in %s' % PREFIX)


def glslang():
    src = unpack('host/glslang')
    obj, log = cmake('glslang', src, ['-DENABLE_OPT=OFF', '-DGLSLANG_TESTS=OFF', '-DENABLE_GLSLANG_BINARIES=ON',
                                      '-DENABLE_HLSL=OFF', '-DENABLE_SPVREMAPPER=OFF'])
    run([sysroot.NINJA, 'install'], obj, log, env())
    exe = os.path.join(PREFIX, 'bin', 'glslangValidator.exe')
    if not os.path.exists(exe):                 # (glslang 14 and later: glslang.exe, the old name a link on Unix)
        shutil.copyfile(os.path.join(PREFIX, 'bin', 'glslang.exe'), exe)
    print('mesaclc: glslangValidator in %s' % os.path.dirname(exe))


def clc():
    """mesa_clc and vtn_bindgen2 from Mesa's own source: a native meson build with no drivers."""
    import pkg
    src = pkg.unpack('mesa')
    obj = os.path.join(OBJ, 'mesa')
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    log = os.path.join(OBJ, 'mesa.log')
    if os.path.exists(log):
        os.remove(log)
    native = os.path.join(obj, 'native.ini')
    open(native, 'w', newline='\n').write(
        "[binaries]\nc = '%s'\ncpp = '%s'\nar = '%s'\nllvm-config = '%s'\npkg-config = '%s'\n"
        "%s[properties]\npkg_config_libdir = ['%s']\n" % (
            fw(CC), fw(CXX), fw(os.path.join(hostw.LLVM_MINGW, 'llvm-ar.exe')),
            fw(os.path.join(PREFIX, 'bin', 'llvm-config.exe')), fw(os.path.join(hostw.BIN, 'pkg-config.exe')),
            pkg.glib_binaries(),                    # (meson's venv as python3.N: mako, yaml, packaging; win_bison)
            fw(os.path.join(PREFIX, 'lib', 'pkgconfig'))))
    e = env()
    e['PKG_CONFIG_LIBDIR'] = fw(os.path.join(PREFIX, 'lib', 'pkgconfig'))
    build = os.path.join(obj, 'build')
    run(pkg.MESON + ['setup', fw(build), fw(src), '--native-file', fw(native), '--buildtype=release',
                     '--wrap-mode=nodownload', '-Ddefault_library=static', '-Dprefer_static=true',
                     '-Dc_link_args=-static', '-Dcpp_link_args=-static',
                     '-Dgallium-drivers=', '-Dvulkan-drivers=', '-Dplatforms=', '-Dglx=disabled', '-Degl=disabled',
                     '-Dgbm=disabled', '-Dopengl=false', '-Dgles1=disabled', '-Dgles2=disabled', '-Dllvm=enabled',
                     '-Dshared-llvm=disabled', '-Dmesa-clc=enabled', '-Dinstall-mesa-clc=true',
                     '-Dmesa-clc-bundle-headers=enabled', '-Dspirv-tools=enabled', '-Dzlib=disabled',
                     '-Dzstd=disabled', '-Dexpat=disabled', '-Dxmlconfig=disabled', '-Dvalgrind=disabled',
                     '-Dlibunwind=disabled', '-Dbuild-tests=false', '-Dtools=', '-Dvideo-codecs=',
                     '-Dmicrosoft-clc=disabled', '-Dshader-cache=disabled', '-Dperfetto=false'], obj, log, e)
    run(pkg.MESON + ['compile', '-C', fw(build), 'mesa_clc', 'vtn_bindgen2'], obj, log, e)
    for n in ('mesa_clc', 'vtn_bindgen2'):
        hits = [os.path.join(r, n + '.exe') for r, _, fs in os.walk(build) if n + '.exe' in fs]
        if not hits:
            die('no %s.exe in %s' % (n, build))
        shutil.copyfile(hits[0], os.path.join(PREFIX, 'bin', n + '.exe'))
    print('mesaclc: mesa_clc and vtn_bindgen2 in %s' % os.path.join(PREFIX, 'bin'))


STEPS = {'llvm': llvm, 'spirv': spirv, 'translator': translator, 'glslang': glslang, 'clc': clc}

if __name__ == '__main__':
    os.makedirs(SRC, exist_ok=True)
    os.makedirs(OBJ, exist_ok=True)
    for a in sys.argv[1:] or ['all']:
        if a == 'all':
            for f in (llvm, spirv, translator, glslang, clc):
                f()
        elif a in STEPS:
            STEPS[a]()
        else:
            die('unknown step ' + a)
