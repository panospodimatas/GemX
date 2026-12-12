# rust.py - Rust for GemX's build: librsvg's compiler, on the Windows host only (D23; the NetBSD edition's N17a, X11a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\rust.py install
#       Rust 1.96.1 from tools\pins.txt's components -- rustc, cargo and the host's std for x86_64-pc-windows-gnu
#       (with rust-mingw, its linker for build scripts), and GemX's targets' std, x86_64- and
#       aarch64-unknown-linux-musl (GEMX_ARCH's in use, X13e) and arm-unknown-linux-musleabihf (the Pis' ARMv6
#       hard-float, X18), i686-unknown-linux-musl and riscv64gc-unknown-linux-musl (X27's 32-bit PC and RISC-V 64;
#       RISC-V 32 has no prebuilt std and carries no librsvg) --
#       unpacked into D:\claudelocal\gemx\host\rust.  No rustup: each component is a pinned file, checked by its
#       SHA-512 (the musl std's against static.rust-lang.org's published SHA-256 when it was pinned).
#
# GemX's system carries none of it: librsvg-2.so.2 has Rust's std inside, linked by our clang against the
# sysroot's musl (dynamic: -crt-static, not Rust's own bundled musl and crt files).  The crates a build needs
# are pinned too (folder crates: pkgsrc's distinfo's), unpacked as cargo's vendored sources (vendor()); cargo
# runs --offline --frozen against them.
import hashlib, json, os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, fetch, hostw, pkg, sysroot  # noqa: E402

VERSION = '1.96.1'
HOST = 'x86_64-pc-windows-gnu'
TARGET = arch.A['rust']                     # (x86_64-, aarch64-, i686-, riscv64gc-unknown-linux-musl, arm-...-musleabihf)
PREFIX = os.path.join(hostw.HOST, 'rust')
CARGO_HOME = os.path.join(hostw.HOST, 'cargo-home')
CRATES = os.path.join(fetch.DL, 'crates')
fw = lambda p: p.replace('\\', '/')


def install():
    # (each target's stamp: a target pinned later unpacks the folder again, the PC's keeping its old name)
    stamp = os.path.join(PREFIX, '.gemx-' + VERSION + ('' if arch.ARCH == 'x86_64' else '-' + TARGET))
    if os.path.exists(stamp):
        return
    fetch.fetch('rust-' + VERSION)
    if os.path.isdir(PREFIX):
        hostw.rmtree(PREFIX)
    os.makedirs(PREFIX)
    dl = os.path.join(fetch.DL, 'rust-' + VERSION)
    for f in sorted(os.listdir(dl)):
        if not f.endswith('.tar.xz'):
            continue
        with tarfile.open(os.path.join(dl, f)) as tf:
            top = f[:-len('.tar.xz')]
            comps = tf.extractfile(top + '/components').read().decode().split()
            for m in tf.getmembers():
                parts = m.name.split('/')
                if len(parts) < 3 or parts[1] not in comps or not m.isfile() or parts[2] == 'manifest.in':
                    continue
                out = os.path.join(PREFIX, *parts[2:])
                os.makedirs(os.path.dirname(out), exist_ok=True)
                with open(out, 'wb') as o:
                    shutil.copyfileobj(tf.extractfile(m), o)
        print('rust: %s unpacked' % f)
    open(stamp, 'w').write(VERSION + '\n')
    r = subprocess.run([os.path.join(PREFIX, 'bin', 'rustc.exe'), '--version'], capture_output=True, text=True)
    print('rust: %s' % r.stdout.strip())


def vendor(dest, more=()):
    """every crate of CRATES (and of the folders MORE: X26b's crates-host) unpacked in DEST as cargo's vendored
    sources: DEST/NAME-VERSION, its .cargo-checksum.json naming the archive's SHA-256 (its files unlisted)"""
    if os.path.isdir(dest):
        hostw.rmtree(dest)
    os.makedirs(dest)
    n = 0
    for path in sorted(os.path.join(d, f) for d in (CRATES,) + tuple(more) for f in os.listdir(d)):
        f = os.path.basename(path)
        if not f.endswith('.crate') or os.path.isdir(os.path.join(dest, f[:-len('.crate')])):
            continue
        with tarfile.open(path) as tf:
            tf.extractall(dest, filter='data')
        stem = f[:-len('.crate')]
        sha = hashlib.sha256(open(path, 'rb').read()).hexdigest()
        json.dump({'files': {}, 'package': sha}, open(os.path.join(dest, stem, '.cargo-checksum.json'), 'w'))
        n += 1
    print('rust: %d crates vendored in %s' % (n, dest))


def cargo_env(vendor_dir):
    """cargo's environment for x86_64-unknown-linux-musl: our clang and the sysroot as the linker (musl dynamic,
    GemX's loader, compiler-rt and libunwind), the vendored crates only, the sysroot's pkg-config for the -sys
    crates"""
    os.makedirs(CARGO_HOME, exist_ok=True)
    open(os.path.join(CARGO_HOME, 'config.toml'), 'w', encoding='utf-8', newline='\n').write(
        '[source.crates-io]\nreplace-with = "gemx-vendor"\n\n[source.gemx-vendor]\ndirectory = "%s"\n\n'
        '[net]\noffline = true\n' % fw(vendor_dir))
    env = pkg.tool_env()
    S = sysroot.SYSROOT
    # Rust's std for dynamic musl links -lgcc_s (its unwinder): GemX's is LLVM's libunwind -- a linker script
    # of that name, on the link path of Rust's links alone, names it
    shim = os.path.join(hostw.HOST, 'rust-shim')
    os.makedirs(shim, exist_ok=True)
    open(os.path.join(shim, 'libgcc_s.so'), 'w', newline='\n').write('INPUT(-lunwind)\n')
    link = ['-C', 'target-feature=-crt-static', '-C', 'link-self-contained=no', '-C', 'relocation-model=pic',
            '-C', 'link-arg=--target=' + sysroot.TARGET, '-C', 'link-arg=--sysroot=' + fw(S),
            '-C', 'link-arg=-resource-dir=' + fw(sysroot.RESOURCE), '-C', 'link-arg=--rtlib=compiler-rt',
            '-C', 'link-arg=--unwindlib=libunwind', '-C', 'link-arg=-fuse-ld=lld',
            '-C', 'link-arg=-Wl,--dynamic-linker=' + pkg.LOADER, '-C', 'link-arg=-Wl,-z,relro,-z,now',
            '-C', 'link-arg=-L' + fw(shim)]
    T = TARGET.upper().replace('-', '_')
    env.update({'CARGO_HOME': CARGO_HOME, 'RUSTC': os.path.join(PREFIX, 'bin', 'rustc.exe'),
                'CARGO_TARGET_%s_LINKER' % T: os.path.join(hostw.LLVMW, 'clang.exe'),
                'CARGO_TARGET_%s_RUSTFLAGS' % T: ' '.join(link),
                # build scripts and proc macros run on Windows: rust-mingw's own linker and libgcc (llvm-mingw's
                # x86_64-w64-mingw32-gcc, first on the path, has no libgcc or libgcc_eh)
                'CARGO_TARGET_X86_64_PC_WINDOWS_GNU_RUSTFLAGS': '-C link-self-contained=yes',
                'CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER': os.path.join(
                    PREFIX, 'lib', 'rustlib', HOST, 'bin', 'self-contained', 'x86_64-w64-mingw32-gcc.exe'),
                'PKG_CONFIG_ALLOW_CROSS': '1',
                'PATH': os.pathsep.join([os.path.join(PREFIX, 'bin'), env['PATH']])})
    # the C parts of -sys crates (cc's): the target's clang with the sysroot
    t = TARGET.replace('-', '_')
    env['CC_' + t] = env['CC']
    env['CFLAGS_' + t] = env['CFLAGS']
    env['AR_' + t] = 'llvm-ar'
    return env


def cargo():
    return os.path.join(PREFIX, 'bin', 'cargo.exe')


if __name__ == '__main__':
    if sys.argv[1:] == ['install']:
        install()
    else:
        sys.exit('usage: rust.py install')
