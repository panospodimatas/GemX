# dev0.py - gate dev0 (X9e): the Developer component -- clang, lld and GNU make on GemX, the SDK
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\dev0.py [DISK]
#
# The NetBSD edition's dev0 on Linux.  DISK (default out\dev0\disk.img, tools\mkdisk.py dev0: base0's with the
# Developer component in the slots) boots under QEMU with a display; as the gate person, over SSH, tests/dev's
# sources put in ~/dev (/tmp runs nothing: noexec):
#   - cc: hello.c compiled, linked (GemX's loader, compiler-rt, the crt files from /System/lib) and run;
#   - c++: hello.cc -- iostream, map, vector, an exception thrown and caught (libc++, libc++abi, libunwind);
#   - make: GNU make's rule builds it again ($(CC) is cc);
#   - the tools: clang's version (ARCH-linux-musl, GemX's defaults), ld.lld, llvm-ar making an archive;
#   - a GEM program: gemhello.c built with -lgem -laes -lvdi -ltos (GEM's SDK, /System/GEM/include and
#     /System/GEM/lib) and run under GEM.PRG /X: its window on the screen (a screenshot kept);
#   - B10c: clang's back ends (every one: x86-64, AArch64, ARM, RISC-V (A12), WebAssembly) and lld's linkers by their names (ld.lld,
#     lld-link, wasm-ld); with the windows-x64 kit on the disk (tools\mkdisk.py with AESXCL_KITS), hello.c and
#     winform.c (an AESXCL form) built for Windows x64 as AESBuilder's windows-x64.ini builds them, their PE read
#     back, both brought here and run on this Windows host (winform.exe's form shown, its timer ending it);
#   - B10e: the Unix kits (linux-x64, linux-arm32, freebsd-x64, netbsd-arm64: every system, every CPU family), each
#     built with by its own GemX-edition NAME.ini read from the disk, as AESBuilder reads it: hello.c, hello.cc
#     (C++, the system's own library) and winform.c (AESXCL, libaesxcl.so beside it), their ELF read back -- the
#     machine, the system's loader, libaesxcl.so needed.  They are brought here (OUT\unix\NAME) for running in
#     that system's VM; the gate itself runs none of them.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import gem0a  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'dev0')
GEM = '/System/GEM/libexec/GEM.PRG'
# musl's loader and clang's target: 32-bit ARM's ARMv6 hard-float userland (X18, D35) has its own names
LOADER = '/System/lib/ld-musl-%s.so.1' % {'arm': 'armhf'}.get(base0.ARCH, base0.ARCH)
TARGET = {'arm': 'armv6kz-unknown-linux-musleabihf'}.get(base0.ARCH, base0.ARCH + '-unknown-linux-musl')

res = []
WIN = '/System/share/aesxcl/targets/windows-x64'     # (B10c: AESBuilder's Windows kit, GemX's edition)
WINFLAGS = '--target=x86_64-w64-mingw32 --sysroot=%s/sysroot -fuse-ld=lld -Qunused-arguments -static -O2' % WIN
WINGUI = ('-mwindows -I{0}/include -L{0}/lib -laesxcl -llexilla -lscintilla -lc++ -limm32 -lole32 -loleaut32 -luuid '
          '-lmsimg32 -lgdi32 -luser32 -lcomdlg32 -luxtheme -ldwmapi -lshell32 -lshlwapi -lcomctl32 -lwinmm -lpthread').format(WIN)


def get(remote, local):
    """a file of GemX's brought here (cat over SSH)"""
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', 'cat ' + remote], capture_output=True)
    if r.returncode or not r.stdout:
        return False
    os.makedirs(os.path.dirname(local), exist_ok=True)
    open(local, 'wb').write(r.stdout)
    return True


def windows():
    """B10c: the back ends, the linkers' names; Windows x64 from GemX with the kit"""
    r, out = base0.ssh('clang -print-targets; ld.lld --version; lld-link --version; wasm-ld --version', timeout=60)
    check(all(t in out for t in ('x86-64', 'aarch64', 'arm ', 'riscv64', 'riscv32', 'wasm32')) and out.count('LLD 23') >= 3,
          "B10c: clang's back ends x86-64, aarch64, arm, riscv64, riscv32, wasm32; lld as ld.lld, lld-link, wasm-ld", out)
    if 'kit' not in base0.ssh('test -d %s && echo kit' % WIN, timeout=30)[1]:
        print('dev0: no windows-x64 kit on the disk (tools\\mkdisk.py dev0 with AESXCL_KITS): not built for Windows')
        return
    r, out = base0.ssh('cd ~/dev && cc %s -o hello.exe hello.c && llvm-objdump -f hello.exe' % WINFLAGS, timeout=120)
    check('coff-x86-64' in out, 'Windows: hello.c built for Windows x64 (the windows-x64 kit, lld)', out)
    r, out = base0.ssh('cd ~/dev && cc %s -std=gnu11 -o winform.exe winform.c %s && llvm-objdump -f winform.exe && '
                       'llvm-readobj --coff-imports winform.exe | grep Name:' % (WINFLAGS, WINGUI), timeout=300)
    dlls = sorted(set(re.findall(r'Name: (\S+)', out)))
    check('coff-x86-64' in out and 'USER32.dll' in dlls and not any('c++' in d or 'pthread' in d for d in dlls),
          "Windows: winform.c (AESXCL) built for Windows x64, static: Windows's own DLLs alone", ' '.join(dlls))
    win = os.path.join(OUT, 'windows')
    shutil.rmtree(win, ignore_errors=True)
    got = get('dev/hello.exe', os.path.join(win, 'hello.exe')) and get('dev/winform.exe', os.path.join(win, 'winform.exe')) \
        and get(WIN + '/fonts/UNIFONT.OTF', os.path.join(win, 'fonts', 'UNIFONT.OTF'))
    out = ''
    if got:
        try:
            out = subprocess.run([os.path.join(win, 'hello.exe'), 'windows'], capture_output=True, text=True,
                                 timeout=30).stdout
            out += subprocess.run([os.path.join(win, 'winform.exe')], cwd=win, capture_output=True, text=True,
                                  timeout=60).stdout
        except subprocess.TimeoutExpired as x:
            out += ' (timed out: %s)' % x.cmd
    check('HELLO: built on GemX, sum(100) = 5050, windows' in out and
          'WINFORM: shown, form 320x160, button "Hello"' in out and 'WINFORM: ended' in out,
          'Windows: both run here, on Windows (winform.exe\'s form shown, its timer ending it)', out.strip())


# B10e: the kits checked, their ELF machine and loader (a FreeBSD's or NetBSD's program the system's own note)
UNIX = {'linux-x64': ('X86-64', '/lib64/ld-linux-x86-64.so.2', 'GNU'),
        'linux-arm32': ('ARM', '/lib/ld-linux-armhf.so.3', 'GNU'),
        'freebsd-x64': ('X86-64', '/libexec/ld-elf.so.1', 'FreeBSD'),
        'netbsd-arm64': ('AArch64', '/libexec/ld.elf_so', 'NetBSD')}
TARGETS = '/System/share/aesxcl/targets'


def ini_flags(name):
    """NAME.ini's keys (GemX's edition, on the disk), ${here} ${sysroot} ${triple} put in as AESBuilder puts them"""
    r, text = base0.ssh('cat %s/%s.ini' % (TARGETS, name), timeout=30)
    v = {}
    for l in text.splitlines():
        if '=' in l and not l.lstrip().startswith(';'):
            k, _, x = l.partition('=')
            v[k.strip()] = x.strip()
    here = '%s/%s' % (TARGETS, name)
    for _ in range(3):
        for k in v:
            v[k] = v[k].replace('${here}', here).replace('${triple}', v.get('triple', '')).replace(
                '${sysroot}', v.get('sysroot', ''))
    return v


def unix():
    """B10e: the Unix kits from GemX: C, C++ and an AESXCL form for each, by its own .ini"""
    for name, (machine, loader, os_) in UNIX.items():
        if 'kit' not in base0.ssh('test -f %s/%s.ini && echo kit' % (TARGETS, name), timeout=30)[1]:
            print('dev0: no %s kit on the disk (AESXCL_KITS): not built for it' % name)
            continue
        v = ini_flags(name)
        g = lambda k: v.get(k, '')
        c = '%s %s' % (g('cflags'), g('ldflags'))
        cmd = ('cd ~/dev && mkdir -p {n} && {cc} {c} -O2 -o {n}/hello hello.c {libs} && '
               '{cxx} {c} {cxxflags} -O2 -o {n}/hellopp hello.cc {libs} {cxxlibs} && '
               '{cc} {c} {gc} -std=gnu11 -O2 -o {n}/winform winform.c {gl} {libs} && '
               'for f in hello hellopp winform; do echo "== $f"; llvm-readelf -h -l -d -n {n}/$f; done'
               ).format(n=name, cc=g('cc') or 'clang', cxx=g('cxx') or 'clang++', c=c, libs=g('libs'),
                        cxxflags=g('cxxflags'), cxxlibs=g('cxxlibs'), gc=g('guicflags'), gl=g('guilibs'))
        r, out = base0.ssh(cmd, timeout=600)
        parts = dict(re.findall(r'== (\w+)\n(.*?)(?=\n== |\Z)', out, re.S))
        ok = len(parts) == 3 and all(('Machine:' in p and machine in p.split('Machine:')[1].split('\n')[0])
                                     and loader in p for p in parts.values())
        ok = ok and 'libaesxcl.so' in parts.get('winform', '') and (os_ == 'GNU' or os_ in out)
        check(ok, '%s: hello.c, hello.cc, winform.c (AESXCL) by its .ini; %s, %s' % (name, machine, loader),
              out[-1500:])
        d = os.path.join(OUT, 'unix', name)
        shutil.rmtree(d, ignore_errors=True)
        for f in ('hello', 'hellopp', 'winform'):
            get('dev/%s/%s' % (name, f), os.path.join(d, f))


def check(ok, what, detail=''):
    ok = bool(ok)
    res.append(ok)
    print('dev0: %-96s %s%s' % (what, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-900:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('dev0: no %s (py -I tools\\mkdisk.py dev0)' % src)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 95, gem=True, kernel=os.path.join(os.path.dirname(os.path.abspath(src)), 'KERNELA.IMG'))
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p ~/dev', timeout=30)
        ok = all(gem0a.put(os.path.join(REPO, 'tests', 'dev', f), 'dev/' + f)
                 for f in ('hello.c', 'hello.cc', 'gemhello.c', 'Makefile', 'winform.c'))
        check(up and ok, 'INIT ready, SSH; tests/dev in ~/dev')
        r, out = base0.ssh('cd ~/dev && cc -O2 -Wall -o hello hello.c && ./hello gate', timeout=120)
        check('HELLO: built on GemX, sum(100) = 5050, gate' in out, 'cc: hello.c compiled, linked and run', out)
        r, out = base0.ssh('cd ~/dev && readelf -l hello | grep interpreter; readelf -d hello | grep NEEDED', timeout=60)
        check(LOADER in out and 'libc.so' in out, "its loader GemX's (%s), musl its library" % LOADER, out)
        r, out = base0.ssh('cd ~/dev && c++ -O2 -std=c++17 -o hellopp hello.cc && ./hellopp', timeout=300)
        check('HELLOPP: gem 2, bsd 1, 3 numbers, caught 1' in out,
              'c++: hello.cc -- the standard library, an exception caught (libc++)', out)
        r, out = base0.ssh('cd ~/dev && make CC=cc && ./hello-made made', timeout=120)
        check('HELLO: built on GemX, sum(100) = 5050, made' in out, 'make: GNU make\'s rule, $(CC) cc', out)
        r, out = base0.ssh('cd ~/dev && clang --version; ld.lld --version; cc -c hello.c -o h.o && '
                           'llvm-ar rcs libh.a h.o && llvm-nm libh.a | grep " T main"', timeout=120)
        check(re.search(r'clang version 23\.', out) and 'Target: ' + TARGET in out and 'LLD' in out
              and ' T main' in out, 'the tools: clang 23 for %s, ld.lld, llvm-ar and llvm-nm' % TARGET, out)
        r, out = base0.ssh('cd ~/dev && cc -O2 -o gemhello gemhello.c -lgem -laes -lvdi -ltos && echo built', timeout=120)
        check('built' in out, "a GEM program built with GEM's SDK (-lgem -laes -lvdi -ltos)", out)
        base0.ssh('rm -f /tmp/gemhello.done; cd /tmp; (%s /X ~/dev/gemhello > /tmp/gemhello.out 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % GEM, timeout=30)
        text = ''
        for _ in range(60 * base0.SLOW):
            text = base0.ssh('cat /tmp/gemhello.out', timeout=30)[1]
            if 'GEMHELLO: shown' in text:
                break
            time.sleep(1)
        time.sleep(1)
        os.makedirs(OUT, exist_ok=True)
        ppm = os.path.join(OUT, 'gemhello.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'gemhello.png'))
        check('GEMHELLO: shown' in text, 'it runs under GEM.PRG: its window on the screen (gemhello.png)', text)
        base0.ssh('touch /tmp/gemhello.done', timeout=30)
        time.sleep(2)
        windows()
        unix()
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('dev0: %d of %d checks passed' % (sum(res), len(res)))
    if not all(res):
        sys.exit(1)
    print('dev0: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
