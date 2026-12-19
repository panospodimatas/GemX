# release.py - a GemX release: the ISO, the sources beside it, the checksums (X24f)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\release.py [--key KEY.pem] [--sources-only] [--dirty] [--known-holes]
#       out\release\ (GEMX_ARCH's out folder):
#         gemx-VERSION-x86_64.iso     tools/mkiso.py's ISO, its slot trusting the release's system key: GEMX.PEM in
#                                     /System/GEM/share/keys is KEY's public half, not the gates' (tools/mkupdate.py's
#                                     system-gate.pem), so the release's updates and GemX's signed bundles are KEY's;
#         gemx-VERSION-sources\       the source of every part of the system (tools/licenses.py's parts): each pinned
#                                     file it is built from, in pins.txt's folders (pkg\NAME\..., linux\, firmware\,
#                                     crates\ ...), GemX's repository at the release's commit (gemx-VERSION.tar.gz,
#                                     git archive: tools\, patches\, recipes\ -- how each part is built and changed),
#                                     SOURCES.TXT (each file, its size, SHA-256 and where it came from), LICENSES.TXT,
#                                     COPYING.TXT;
#         SHA256SUMS                  the ISO's SHA-256 and every source file's (sha256sum -c's lines);
#         SHA256SUMS.sig, RELEASE.PEM KEY's ECDSA P-256 signature over SHA256SUMS (DER) and its public half:
#                                     openssl dgst -sha256 -verify RELEASE.PEM -signature SHA256SUMS.sig SHA256SUMS
#   KEY is by default claudelocal\gemx\keys\system-release.pem, never in the repository and never the gates' key;
#   made once with "py -I tools\mkupdate.py genkey PATH" (keep a copy offline: without it no update can reach a
#   released system).  The release is of a commit: a working tree with changes is refused (--dirty: a trial).
#   The build tools themselves (LLVM's compilers, the host's make, busybox-w32, Python) are not offered: the
#   GPL's "major components" exception; LLVM's source is, for the runtimes in the slot.
#   First tools/cvewatch.py looks the pins up (X28h): a release with a known hole a newer release fixes is refused
#   (--known-holes: made anyway, the report kept as out\cvewatch.txt; --dirty trials skip the watch).
import hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, fetch, hostw  # noqa: E402

KEY = os.path.join('D:\\claudelocal', 'gemx', 'keys', 'system-release.pem')
OUT = os.path.join(arch.OUT, 'release')
MB = 1 << 20


def die(msg):
    sys.exit('release: ' + msg)


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(MB), b''):
            h.update(b)
    return h.hexdigest()


def git(*args):
    return subprocess.run(['git', '-C', REPO] + list(args), capture_output=True, text=True, check=True).stdout


def place(src, dst):
    """a hard link where it can (the same volume: no copy of 2 GB), else a copy"""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    try:
        os.link(src, dst)
    except OSError:
        shutil.copyfile(src, dst)


def sources(version, ps):
    """gemx-VERSION-sources: every part's pinned files, the repository's archive, SOURCES.TXT; its files"""
    top = os.path.join(OUT, 'gemx-%s-sources' % version)
    if os.path.isdir(top):
        hostw.rmtree(top)
    os.makedirs(top)
    urls = {fetch.path_of(f, u): u for f, u, a, h in fetch.pins()}
    lines, done = [], set()
    for p in ps:
        for pin in p.pins:
            if pin in done:
                continue
            done.add(pin)
            rel = os.path.relpath(pin, fetch.DL).replace(os.sep, '/')
            place(pin, os.path.join(top, *rel.split('/')))
            lines.append((rel, p.name, urls.get(pin, '')))
    tgz = 'gemx-%s.tar.gz' % version
    commit = git('rev-parse', 'HEAD').strip()
    subprocess.run(['git', '-C', REPO, 'archive', '--format=tar.gz', '--prefix=gemx-%s/' % version,
                    '-o', os.path.join(top, tgz), 'HEAD'], check=True)
    lines.insert(0, (tgz, 'gemx', 'https://github.com/panospodimatas/GemX/tree/' + commit))
    import licenses, mkiso
    os.makedirs(os.path.join(arch.OUT, 'licenses'), exist_ok=True)
    open(os.path.join(arch.OUT, 'licenses', 'INDEX.TXT'), 'w', encoding='utf-8', newline='\n').write(
        licenses.index(ps, version))
    for name, data in mkiso.texts():
        open(os.path.join(top, name), 'wb').write(data)
    text = ['GemX %s: the source of every part of the system (X24f)' % version, '',
            'Each file: its SHA-256, size, the part it builds (LICENSES.TXT: the part\'s terms) and where it came from.',
            'gemx-%s.tar.gz is GemX\'s repository at commit %s: GemX\'s own code, and in' % (version, commit),
            'tools/, patches/ and recipes/ how every other part is built and what GemX changes in it.',
            'Rust\'s library inside librsvg-2.so.2 is rust-std %s from static.rust-lang.org (MIT OR Apache-2.0).' %
            __import__('rust').VERSION, '']
    files = []
    for rel, part, url in lines:
        path = os.path.join(top, *rel.split('/'))
        files.append(path)
        text.append('%s %12d  %-18s %s  %s' % (sha256(path), os.path.getsize(path), part, rel, url))
    open(os.path.join(top, 'SOURCES.TXT'), 'w', encoding='utf-8', newline='\r\n').write('\n'.join(text) + '\n')
    print('release: %s: %d files, %d MB' % (os.path.basename(top), len(files),
                                           sum(os.path.getsize(f) for f in files) // MB))
    return top


def sums(key):
    """SHA256SUMS over everything in OUT (but the sums and the signature), signed by key"""
    import p256
    out = []
    for root, dirs, fs in os.walk(OUT):
        dirs.sort()
        for f in sorted(fs):
            if f in ('SHA256SUMS', 'SHA256SUMS.sig', 'RELEASE.PEM'):
                continue
            path = os.path.join(root, f)
            out.append('%s  %s' % (sha256(path), os.path.relpath(path, OUT).replace(os.sep, '/')))
    data = ('\n'.join(out) + '\n').encode('utf-8')
    open(os.path.join(OUT, 'SHA256SUMS'), 'wb').write(data)
    d = p256.load_private(open(key).read())
    open(os.path.join(OUT, 'SHA256SUMS.sig'), 'wb').write(p256.sign(d, data))
    open(os.path.join(OUT, 'RELEASE.PEM'), 'w', newline='\n').write(p256.public_pem(d))
    print('release: SHA256SUMS: %d files, signed' % len(out))


def main(argv):
    key, iso, dirty, holes = KEY, True, False, False
    while argv:
        a = argv.pop(0)
        if a == '--key' and argv:
            key = os.path.abspath(argv.pop(0))
        elif a == '--sources-only':
            iso = False
        elif a == '--dirty':
            dirty = True
        elif a == '--known-holes':
            holes = True
        else:
            die('usage: release.py [--key KEY.pem] [--sources-only] [--dirty] [--known-holes]')
    if not os.path.exists(key):
        die('no release key %s: make it with  py -I tools\\mkupdate.py genkey %s  (and keep a copy offline)' % (key, key))
    import mkupdate
    if os.path.abspath(key) == os.path.abspath(mkupdate.SYSTEM_KEY):
        die('the release key must not be the gates\' system key')
    if git('status', '--porcelain').strip() and not dirty:
        die('the working tree has changes: a release is of a commit (--dirty for a trial)')
    if not dirty:
        report = os.path.join(arch.OUT, 'cvewatch.txt')
        with open(report, 'w', encoding='utf-8') as f:
            r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'cvewatch.py'), '--open',
                                '--json', os.path.join(arch.OUT, 'cvewatch.json')], stdout=f, stderr=subprocess.STDOUT)
        if r.returncode and not holes:
            die('tools/cvewatch.py: a pin has a hole a newer release fixes (or OSV.dev did not answer): see %s;'
                ' --known-holes to release anyway' % report)
    import licenses, mkdisk, mkiso
    version = mkdisk.SYSTEM_VERSION
    if iso and os.path.isdir(OUT):
        hostw.rmtree(OUT)                   # (an older version's ISO not summed with this one's)
    os.makedirs(OUT, exist_ok=True)
    if iso:
        mkupdate.SYSTEM_KEY = key           # the slot's GEMX.PEM: the release key's public half
        mkiso.live(out=os.path.join(OUT, 'gemx-%s-%s.iso' % (version, arch.ARCH)),
                   work=os.path.join(arch.OUT, 'disk', 'release'))
    sources(version, licenses.parts())
    sums(key)


if __name__ == '__main__':
    main(sys.argv[1:])
