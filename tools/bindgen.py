# bindgen.py - bindgen and cbindgen for the Windows host (X26b): NVK's Rust bindings to Mesa's C and back
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\bindgen.py [bindgen|cbindgen]      (both without an argument)
#
# cbindgen 0.29.4 (host/cbindgen) the other way round: NIL, NVK's image layout library in Rust, gets its C header
# from it.  Built the same way, into host\clc\bin\cbindgen.exe.
#
# Mesa's NVK (and its compiler NAK) is partly Rust; meson's rust.bindgen() runs bindgen on the build machine to
# turn Mesa's C headers into Rust.  bindgen-cli 0.73.2 (tools/pins.txt, host/bindgen-cli) is built here by
# cargo -- Rust 1.96.1, tools/rust.py's, for x86_64-pc-windows-gnu -- offline against the pinned crates (its
# Cargo.lock's: folder crates, and crates-host for those librsvg has not), and put beside the libclang.dll tools/mesaclc.py built (host\clc\bin), which
# it loads at run time (clang-sys's runtime feature; LIBCLANG_PATH names the folder), with llvm-mingw's
# libc++.dll and libunwind.dll that libclang.dll needs.  GemX's system carries none of it.
#
# The Windows programs Rust builds here are linked by llvm-mingw's clang and lld, not rust-mingw's GNU ld:
# windows-sys 0.61 declares its imports raw-dylib, and the import libraries rustc makes for those (with
# llvm-mingw's dlltool) come out of GNU ld as calls through import slots the loader never fills.  Rust's std
# for windows-gnu asks for libgcc and libgcc_eh, which llvm-mingw has as compiler-rt's builtins and LLVM's
# libunwind: copies under those names in host\clc\gcc-shim (windows_link()).
import os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch, hostw, mesaclc, pkg, rust  # noqa: E402

VERSION = '0.73.2'
TOOLS = {'bindgen': ('bindgen-cli', VERSION, 'bindgen'), 'cbindgen': ('cbindgen', '0.29.4', 'cbindgen')}
OBJ = os.path.join(mesaclc.GEMX, 'obj', 'host-bindgen')
BIN = os.path.join(mesaclc.PREFIX, 'bin')
EXE = os.path.join(BIN, 'bindgen.exe')
CBINDGEN = os.path.join(BIN, 'cbindgen.exe')
SHIM = os.path.join(mesaclc.PREFIX, 'gcc-shim')
LINKER = os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe')
MINGW = os.path.dirname(hostw.LLVM_MINGW)               # (llvm-mingw's top: bin\'s parent)


def windows_link():
    """rustc's arguments for a Windows program or proc macro linked by llvm-mingw (the shim made once)"""
    if not os.path.isdir(SHIM):
        os.makedirs(SHIM)
        shutil.copyfile(os.path.join(MINGW, 'lib', 'clang', '23', 'lib', 'windows', 'libclang_rt.builtins-x86_64.a'),
                        os.path.join(SHIM, 'libgcc.a'))
        shutil.copyfile(os.path.join(MINGW, 'x86_64-w64-mingw32', 'lib', 'libunwind.a'),
                        os.path.join(SHIM, 'libgcc_eh.a'))
    return ['-C', 'linker=' + LINKER.replace('\\', '/'), '-C', 'link-self-contained=no',
            '-C', 'link-arg=-L' + SHIM.replace('\\', '/'), '-C', 'link-arg=-static']


def build(tool='bindgen'):
    crate_name, version, exe_name = TOOLS[tool]
    rust.install()
    fetch.fetch('host/' + crate_name)                # (it stops here if the file fails its sum)
    crate = fetch.path_of('host/' + crate_name, '/%s-%s.crate' % (crate_name, version))
    obj = os.path.join(OBJ, tool)
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    with tarfile.open(crate) as tf:
        tf.extractall(obj, filter='data')
    src = os.path.join(obj, '%s-%s' % (crate_name, version))
    recipe = os.path.join(os.path.dirname(HERE), 'recipes', crate_name)     # (cbindgen's Cargo.lock: X28h)
    for p in sorted(os.listdir(recipe)) if os.path.isdir(recipe) else []:
        if p.endswith('.patch'):
            pkg.run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', os.path.join(recipe, p)], src,
                    pkg.tool_env(), os.path.join(obj, 'patch.log'))
    for f in ('rust-toolchain.toml', 'rust-toolchain'):  # (cbindgen's names a toolchain rustup would fetch)
        if os.path.exists(os.path.join(src, f)):
            os.remove(os.path.join(src, f))
    vendor = os.path.join(obj, 'vendor')
    fetch.fetch('crates-host')
    rust.vendor(vendor, [os.path.join(fetch.DL, 'crates-host')])
    env = rust.cargo_env(vendor)
    env['CARGO_TARGET_DIR'] = os.path.join(obj, 'target')
    # (no --target: the build machine's own build, so the flags reach build scripts and proc macros too)
    link = windows_link()
    env['CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER'] = LINKER
    env['CARGO_TARGET_X86_64_PC_WINDOWS_GNU_RUSTFLAGS'] = ' '.join(link[2:])
    log = os.path.join(obj, 'cargo.log')
    with open(log, 'w', encoding='utf-8') as f:
        r = subprocess.run([rust.cargo(), 'build', '--release', '--offline', '--locked', '--bin', exe_name],
                           cwd=src, env=env, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        sys.exit('bindgen: cargo failed for %s (log %s)' % (tool, log))
    os.makedirs(BIN, exist_ok=True)
    exe = os.path.join(BIN, exe_name + '.exe')
    shutil.copyfile(os.path.join(obj, 'target', 'release', exe_name + '.exe'), exe)
    for dll in ('libc++.dll', 'libunwind.dll'):         # (libclang.dll's; Windows looks beside the program)
        shutil.copyfile(os.path.join(MINGW, 'x86_64-w64-mingw32', 'bin', dll), os.path.join(BIN, dll))
    env = dict(os.environ, LIBCLANG_PATH=BIN)
    out = subprocess.run([exe, '--version'], env=env, capture_output=True, text=True)
    if out.returncode:
        sys.exit('bindgen: %s does not run (%d)' % (exe, out.returncode))
    print('bindgen: %s (%s)' % (exe, out.stdout.strip()))


if __name__ == '__main__':
    for name in sys.argv[1:] or list(TOOLS):
        if name not in TOOLS:
            sys.exit('usage: bindgen.py [bindgen|cbindgen]')
        build(name)
