# lib0.py - gate lib0 (X4): the libraries, built on Windows, at work on Gem-X (GemBSD's N5 gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\lib0.py [DISK]
#
# tests/lib's programs are built for Gem-X (tools/gemx.py) and copied to a machine booted from a
# copy of the base0 disk (tools\mkdisk.py base0; its slot holds the libraries, the certificates
# and the fonts), into the first person's ~/lib, and run there over SSH:
#   libs   pixman, cairo (RGB16_565, ARGB32, FreeType glyphs, PDF), FriBidi, libcurl with OpenSSL,
#          zlib, brotli, HTTP/2 and the certificate bundle; "net": one HTTPS request to curl.se,
#          the server verified (skipped when QEMU's network has no way out) -- ends with 13
#   glibt  GLib 2.90: GRegex (PCRE2), a GObject signal through libffi, the main loop, GIO, a
#          thread pool, UTF-8 -- ends with 0
#   textt  fontconfig (a name in another case finds Noto Sans in /System/Fonts), HarfBuzz shaping
#          Greek, cairo-ft drawing the shaped glyphs -- ends with 0
#   sdlt   SDL3: offscreen video, dummy audio, threads, timers -- ends with 0
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gemx  # noqa: E402

OUT = os.path.join(base0.OUT, '..', 'lib0')
TESTS = [  # program, sources, libraries, the code it ends with, its arguments
    ('libs', ['libs.c'], ['-lcairo', '-lpixman-1', '-lfreetype', '-lfribidi', '-lcurl', '-lcrypto'], 13, 'net'),
    ('glibt', ['glibt.c'], ['-lgio-2.0', '-lgobject-2.0', '-lglib-2.0'], 0, ''),
    ('textt', ['textt.c'], ['-lcairo', '-lfontconfig', '-lharfbuzz', '-lfreetype'], 0, ''),
    ('sdlt', ['sdlt.c'], ['-lSDL3'], 0, ''),
]

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('lib0: %-46s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def put(local, remote):
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', 'cat > %s && chmod 755 %s' % (remote, remote)],
                       input=open(local, 'rb').read(), capture_output=True)
    return r.returncode == 0


def build():
    """the test programs, against the sysroot's libraries (GLib's headers in their own folders)"""
    import sysroot
    inc = os.path.join(sysroot.SYSROOT, 'usr', 'include')
    flags = ['-I' + os.path.join(inc, d) for d in ('cairo', 'pixman-1', 'freetype2', 'fribidi', 'harfbuzz',
                                                    'glib-2.0')]
    flags += ['-I' + os.path.join(sysroot.SYSROOT, 'usr', 'lib', 'glib-2.0', 'include'), '-Wno-unused-parameter']
    os.makedirs(OUT, exist_ok=True)
    progs = {}
    for name, srcs, libs, code, args in TESTS:
        progs[name] = gemx.program([os.path.join(REPO, 'tests', 'lib', s) for s in srcs], os.path.join(OUT, name),
                                   libs, flags=flags)
    return progs


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('lib0: no %s (py -I tools\\mkdisk.py base0)' % src)
    progs = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 4)
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/lib')
        check('the test programs copied to ~/lib', all(put(p, 'lib/' + n) for n, p in progs.items()))
        for name, srcs, libs, code, args in TESTS:
            r, o = base0.ssh('cd /tmp && ~/lib/%s %s; echo "exit $?"' % (name, args), timeout=180)
            lines = o.split('\n')
            bad = [l for l in lines if 'FAIL' in l or 'checks failed' in l or 'not found' in l or 'Error' in l]
            for l in bad + [l for l in lines if 'skipped' in l or 'HTTPS' in l]:
                print('  ' + l)
            summary = next((l for l in reversed(lines) if re.search(r'done|every check|failed', l)), lines[-2:-1])
            check('%s: every check, %d' % (name, code), ('exit %d' % code) in lines and not bad, summary)
        r, o = base0.ssh('fc-list 2>/dev/null | wc -l; ls /System/Fonts | tr "\\n" " "')
        print('  fonts: ' + ' '.join(o.split('\n')))
        base0.ssh('poweroff')
        check('poweroff', m.ended(60))
    finally:
        m.kill()
    print('lib0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('lib0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
