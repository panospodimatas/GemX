# cvewatch.py - the known security holes in GemX's pinned sources (X28h)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\cvewatch.py [--open] [--json FILE] [NAME...]
#       every pin of tools/pins.txt (or those whose name is NAME) is looked up in OSV.dev (api.osv.dev),
#       which gathers:
#         - Alpine's secdb (ecosystem Alpine:v3.N, the newest Alpine release): the holes Alpine fixed, each
#           with the version that fixed it;
#         - Debian's security tracker (ecosystem Debian, every release): each hole with the version that
#           fixed it, or none yet, and Debian's urgency;
#         - the kernel CNA's records, linux-cve-announce's (ecosystem Linux): each hole with the stable
#           release that fixed it on each branch;
#         - RustSec and GitHub's advisories (ecosystem crates.io) for the Rust crates.
#       The report:
#         - FIX: the pins a newer release fixes a hole in -- the release, and the holes;
#         - the kernel: how many holes the next stable releases of its branch fix (kernel.org's
#           releases.json says the newest);
#         - OPEN: holes known with no fix released yet (Debian's, not those Debian calls unimportant); with
#           --open each one, else their number;
#         - not checked: the pins with nothing to look up (firmware, data, the Rust toolchain, sources
#           pinned by commit).
#       It ends with 1 when a fix is there to take, else 0.  Run it by hand and before every release
#       (tools/release.py); a fix ships as a signed A/B update (tools/mkupdate.py).
#   --json FILE   the findings as JSON too.
#
# Nothing is sent but the packages' names and versions.  Debian's and Alpine's versions carry their own
# revisions (8.14.1-2+deb13u2, 3.5.4-r1): only the upstream part is compared with GemX's, so a fix Debian or
# Alpine backported to an older release counts as fixed in GemX's newer one.
import concurrent.futures, json, os, re, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
OSV = 'https://api.osv.dev/v1/query'
RELEASES = 'https://www.kernel.org/releases.json'

# GemX's name -> (Debian's source package, Alpine's package); None: that distribution has none
NAMES = {
    'sqlite': ('sqlite3', 'sqlite'), 'gstreamer': ('gstreamer1.0', 'gstreamer'),
    'gst-plugins-base': ('gst-plugins-base1.0', 'gst-plugins-base'),
    'gst-plugins-good': ('gst-plugins-good1.0', 'gst-plugins-good'),
    'gst-plugins-bad': ('gst-plugins-bad1.0', 'gst-plugins-bad'), 'gst-libav': ('gst-libav1.0', 'gst-libav'),
    'wpe': ('wpewebkit', 'wpewebkit'), 'gtk3': ('gtk+3.0', 'gtk+3.0'), 'glib': ('glib2.0', 'glib'),
    'libsoup': ('libsoup3', 'libsoup3'), 'libpng': ('libpng1.6', 'libpng'), 'libgcrypt': ('libgcrypt20', 'libgcrypt'),
    'gnutls': ('gnutls28', 'gnutls'), 'slang': ('slang2', 'slang'), 'openjpeg': ('openjpeg2', 'openjpeg'),
    'xz': ('xz-utils', 'xz'), 'wpa_supplicant': ('wpa', 'wpa_supplicant'), 'libnl': ('libnl3', 'libnl3'),
    'enchant': ('enchant-2', 'enchant2'), 'libical': ('libical3', 'libical'), 'pango': ('pango1.0', 'pango'),
    'sdl3': ('libsdl3', 'sdl3'), 'procps': ('procps', 'procps-ng'), 'claws': ('claws-mail', 'claws-mail'),
    'gumbo': ('gumbo-parser', 'gumbo-parser'), 'libtasn1': ('libtasn1-6', 'libtasn1'), 'libcap': ('libcap2', 'libcap'),
    'libusb': ('libusb-1.0', 'libusb'), 'libxkbcommon': ('libxkbcommon', 'libxkbcommon'), 'icu': ('icu', 'icu'),
    'make': ('make-dfsg', 'make'), 'netsurf': ('netsurf', None), 'abiword': ('abiword', None),
    'zlib-ng': ('zlib-ng', 'zlib-ng'), 'libdrm': ('libdrm', 'libdrm'), 'boost': (None, 'boost'),
    'sdl2-compat': ('sdl2-compat', 'sdl2-compat'), 'gdk-pixbuf': ('gdk-pixbuf', 'gdk-pixbuf'),
    'rubyinstaller': ('ruby3.4', 'ruby'), 'llvm': (None, None), 'emutos': (None, None),
    'emutos-src': (None, None), 'chimerautils': (None, None), 'hwdata': (None, None), 'fast_float': (None, None),
    'vulkan-headers': (None, None), 'spirv-headers': (None, None), 'scintilla': (None, None),
    'lexilla': (None, None), 'win_flex_bison': (None, None), 'gperf': ('gperf', None),
}
# pins with nothing to look up: data, firmware, the toolchain's binaries, sources pinned by commit
SKIP = {'firmware': 'firmware', 'rpifw': 'firmware', 'rpifw4': 'firmware', 'cports': 'recipes, by commit',
        'tzdata': 'data', 'ca-certificates': 'data (Mozilla\'s CA list)', 'libreoffice-26.8.3': 'dictionaries',
        'msys2': 'build host\'s m4', 'llvm': 'LLVM, the compilers (no distribution\'s package to compare)',
        'host/busybox': 'busybox-w32, the build host\'s shell (its own FRP releases)'}
# the version where the file's name does not say it plainly
VERSIONS = {'sqlite-autoconf-3550000': '3.55.0', 'scintilla567': '5.6.7', 'lexilla554': '5.5.4',
            'icu4c-78.3-sources': '78.3', 'boost_1_92_0': '1.92.0'}
# holes that do not reach GemX's build of a part: (GemX's name, CVE) -> why
NOT_AFFECTED = {
    ('mpv', 'CVE-2026-123095'): 'in mpv\'s ytdl_hook Lua script: GemX builds mpv with -Dlua=disabled',
    ('librsvg', 'CVE-2026-96889'): 'fixed in 2.62.4 (its bug #1241, RUSTSEC-2026-0305); Debian went on to 2.63.2',
}
HOST = ('host', 'host/', 'llvm', 'crates-host', 'msys2', 'rust-')   # only the Windows build host runs these


def pins(names=()):
    """(name, version, ecosystem kind, folder) per pin; kind: crate, kernel, pkg or skip (version: why)"""
    seen = set()
    for line in open(os.path.join(HERE, 'pins.txt'), encoding='utf-8'):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        folder, url = line.split()[:2]
        file = url.rstrip('/').split('/')[-1]
        if folder.split('/')[0] in ('crates', 'crates-host') or file.endswith('.crate'):
            m = re.match(r'(.+?)-(\d[\w.+-]*)\.crate$', file)
            item = (m.group(1), m.group(2), 'crate', folder)
        elif folder == 'linux':
            item = ('linux', re.search(r'linux-([\d.]+)\.tar', file).group(1), 'kernel', folder)
        elif folder in SKIP or folder.split('/')[-1] in SKIP or folder.startswith('rust-') or 'busybox' in file:
            key = 'host/busybox' if 'busybox' in file else folder if folder in SKIP else folder.split('/')[-1]
            item = (key.split('/')[-1], SKIP.get(key, 'the Rust toolchain (rustc, cargo, std)'), 'skip', folder)
        else:
            base = re.sub(r'\.(tar\.\w+|tgz|tbz2|zip|exe|7z|whl|pem)$', '', file)
            name = folder.split('/')[-1] if folder.startswith(('pkg/', 'host/')) else \
                re.sub(r'[-_]v?\d.*$', '', base)
            if name == 'host' or name == folder:
                name = re.sub(r'[-_]v?\d.*$', '', base) if folder == 'host' else name
            if re.fullmatch(r'[0-9a-f]{40}', base):
                item = (name, 'pinned by commit %s' % base[:7], 'skip', folder)
            else:
                v = VERSIONS.get(base)
                if not v:
                    m = re.search(r'(?:^|[-_]|(?<=[a-z]))v?(\d+(?:\.\d+)*[a-z]?\d*)(?:-sources|-1-x64)?$', base)
                    v = m.group(1) if m else None
                if not v:
                    item = (name, 'no version in %s' % file, 'skip', folder)
                elif NAMES.get(name, (1, 1)) == (None, None):
                    item = (name, v + ', no Debian or Alpine package to compare', 'skip', folder)
                else:
                    item = (name, v, 'pkg', folder)
        if names and item[0] not in names:
            continue
        if item[:3] not in seen:
            seen.add(item[:3])
            yield item


def post(body):
    req = urllib.request.Request(OSV, data=json.dumps(body).encode(), headers={'Content-Type': 'application/json'})
    for attempt in range(4):
        try:
            with urllib.request.urlopen(req, timeout=180) as r:
                return json.load(r)
        except OSError:
            if attempt == 3:
                raise


def query(name, eco, version):
    """every OSV record for NAME at VERSION in ECO, all pages"""
    body, out = {'package': {'name': name, 'ecosystem': eco}, 'version': version}, []
    while True:
        d = post(body)
        out += d.get('vulns', [])
        if not d.get('next_page_token'):
            return out
        body['page_token'] = d['next_page_token']


def vkey(v):
    """an upstream version's sort key: Debian's epoch and revision, Alpine's -rN and the like dropped"""
    v = re.sub(r'^\d+:', '', v)
    v = re.sub(r'-r\d+$', '', v)
    v = re.sub(r'-[^-]*$', '', v) if re.search(r'-[\w.+~]*$', v) and not re.fullmatch(r'[\d.]+', v) else v
    v = re.split(r'[+~]', v)[0]
    return [(0, int(p)) if p.isdigit() else (1, p) for p in re.findall(r'\d+|[a-z]+', v.lower())]


def cve(rec):
    """the record's CVE (or its own id)"""
    for a in [rec['id']] + rec.get('aliases', []) + rec.get('upstream', []):
        if a.startswith('CVE-'):
            return a
    return rec['id']


def fixes(rec, name, prefix):
    """the fixed versions of NAME in the record's ECOSYSTEM ranges whose ecosystem starts with PREFIX"""
    out = []
    for a in rec.get('affected', []):
        p = a.get('package') or {}
        if p.get('name') == name and p.get('ecosystem', '').startswith(prefix):
            for rg in a.get('ranges', []):
                out += [e['fixed'] for e in rg.get('events', []) if 'fixed' in e]
    return out


def testing(rec, name):
    """the version Debian's newest release fixed the record's hole in, '' if none yet, None if it has no NAME"""
    best, out = -1, None
    for a in rec.get('affected', []):
        p = a.get('package') or {}
        m = re.fullmatch(r'Debian(?::(\d+))?', p.get('ecosystem', ''))
        if p.get('name') == name and m and int(m.group(1) or 999) > best:
            best = int(m.group(1) or 999)
            fx = [e['fixed'] for rg in a.get('ranges', []) for e in rg.get('events', []) if 'fixed' in e]
            out = max(fx, key=vkey) if fx else ''
    return out


def urgency(rec, name):
    for a in rec.get('affected', []):
        if (a.get('package') or {}).get('name') == name:
            u = (a.get('ecosystem_specific') or {}).get('urgency')
            if u:
                return u
    return ''


def newest_alpine():
    """Alpine's newest release OSV knows (curl 7.0 has holes in every one)"""
    best = None
    for n in range(23, 40):
        if query('curl', 'Alpine:v3.%d' % n, '7.0.0-r0'):
            best = 'Alpine:v3.%d' % n
        elif best:
            return best
    return best or 'Alpine:v3.23'


def check_pkg(name, version, alpine):
    deb, alp = NAMES.get(name, (name, name))
    ours, found, open_ = vkey(version), {}, {}
    if alp:
        for rec in query(alp, alpine, version + '-r0'):
            fx = [f for f in fixes(rec, alp, 'Alpine') if vkey(f) > ours]
            if fx:
                found.setdefault(cve(rec), set()).update(re.sub(r'-r\d+$', '', f) for f in fx)
    if deb:
        # OSV compares Debian's way, epoch first: GemX's 10.6p2 is older than openssh's 1:3.4, so the query
        # brings every record; each is judged here by Debian's newest release (testing), upstream parts only
        for rec in query(deb, 'Debian', version):
            fx = testing(rec, deb)
            if fx is None:
                continue
            if fx:
                if vkey(fx) > ours:
                    found.setdefault(cve(rec), set()).add(re.split(r'[~+]', re.sub(r'^\d+:', '', re.sub(r'-[^-]*$', '', fx)))[0])
            elif urgency(rec, deb) != 'unimportant':
                open_[cve(rec)] = urgency(rec, deb) or 'not yet assigned'
    for c in found:
        open_.pop(c, None)
    for c in [c for c in list(found) + list(open_) if (name, c) in NOT_AFFECTED]:
        found.pop(c, None), open_.pop(c, None)
    return found, open_


def informational(rec):
    """RustSec's notices that are no hole: unmaintained, unsound and the like"""
    for a in rec.get('affected', []):
        i = (a.get('database_specific') or {}).get('informational')
        if i:
            return i
    return None


def check_crates(items):
    """per crate: ({hole: [fixed versions]}, {notice id: kind})"""
    def one(item):
        name, version, holes, notes = item[0], item[1], {}, {}
        for r in query(name, 'crates.io', version):
            if informational(r):
                notes[r['id']] = informational(r)
            else:
                holes[cve(r)] = sorted({f for f in fixes(r, name, 'crates.io') if vkey(f) > vkey(version)}, key=vkey)
        return item, holes, notes
    with concurrent.futures.ThreadPoolExecutor(16) as ex:
        return list(ex.map(one, items))


def check_kernel(version):
    branch = '.'.join(version.split('.')[:2])
    ours, by_fix, open_ = vkey(version), {}, []
    for rec in query('Kernel', 'Linux', version):
        fx = [f for f in fixes(rec, 'Kernel', 'Linux') if f.startswith(branch + '.') and vkey(f) > ours]
        if fx:
            by_fix.setdefault(min(fx, key=vkey), []).append(cve(rec))
        else:
            open_.append(cve(rec))
    newest = None
    try:
        with urllib.request.urlopen(RELEASES, timeout=60) as r:
            for rel in json.load(r).get('releases', []):
                if rel.get('version', '').startswith(branch + '.'):
                    newest = rel['version']
    except OSError:
        pass
    return by_fix, open_, newest


def main(argv):
    show_open = '--open' in argv
    jfile = argv[argv.index('--json') + 1] if '--json' in argv else None
    names = [a for i, a in enumerate(argv) if not a.startswith('--') and (i == 0 or argv[i - 1] != '--json')]
    items = list(pins(names))
    pkgs = [i for i in items if i[2] == 'pkg']
    crates = [i for i in items if i[2] == 'crate']
    kernel = [i for i in items if i[2] == 'kernel']
    skipped = [i for i in items if i[2] == 'skip']
    alpine = newest_alpine() if pkgs else None
    report = {'fix': [], 'open': [], 'kernel': None, 'skipped': [[i[0], i[1]] for i in skipped]}
    print('cvewatch: %d pins: %d packages (OSV: Debian, %s), %d crates, %s; %d not checked'
          % (len(items), len(pkgs), alpine, len(crates), 'the kernel' if kernel else 'no kernel', len(skipped)))

    with concurrent.futures.ThreadPoolExecutor(12) as ex:
        results = list(ex.map(lambda i: (i, check_pkg(i[0], i[1], alpine)), pkgs))
    for (name, version, _, folder), (found, open_) in results:
        if found:
            to = max((f for s in found.values() for f in s), key=vkey)
            report['fix'].append({'name': name, 'version': version, 'folder': folder, 'host': folder.startswith(HOST),
                                  'fixed_by': to, 'holes': {c: sorted(s, key=vkey) for c, s in sorted(found.items())}})
        if open_:
            report['open'].append({'name': name, 'version': version, 'host': folder.startswith(HOST), 'holes': open_})
    report['notices'] = []
    for (name, version, _, folder), found, notes in check_crates(crates):
        if notes:
            report['notices'].append({'name': name, 'version': version, 'folder': folder, 'notices': notes})
        if found:
            fx = [f for s in found.values() for f in s]
            report['fix'].append({'name': name, 'version': version, 'folder': folder, 'host': folder.startswith(HOST),
                                  'fixed_by': max(fx, key=vkey) if fx else 'none yet',
                                  'holes': {c: s for c, s in sorted(found.items())}})

    if report['fix']:
        print('\nFIX -- a newer release fixes these (* only the Windows build host runs it).  The version is the\n'
              '  newest one any hole needs, as Debian, Alpine or the crate\'s advisory gives it: the first release\n'
              '  a distribution shipped with the fix, so the project\'s own fix may be in an earlier point release.')
        for f in sorted(report['fix'], key=lambda f: (f['host'], f['name'])):
            print('  %s%-22s %-14s -> %-14s %d: %s' % ('*' if f['host'] else ' ', f['name'], f['version'],
                                                     f['fixed_by'], len(f['holes']), ' '.join(f['holes'])))
    else:
        print('\nFIX -- none: no pin has a hole a newer release fixes')

    if kernel:
        name, version = kernel[0][0], kernel[0][1]
        by_fix, open_, newest = check_kernel(version)
        n = sum(len(c) for c in by_fix.values())
        report['kernel'] = {'version': version, 'newest': newest, 'fixed_by': {k: sorted(v) for k, v in by_fix.items()},
                            'open': sorted(open_)}
        print('\nthe kernel %s: %d holes fixed in later %s releases (newest %s), %d with no fix on the branch yet'
              % (version, n, '.'.join(version.split('.')[:2]), newest or '?', len(open_)))
        for k in sorted(by_fix, key=vkey):
            print('  %-10s fixes %d' % (k, len(by_fix[k])))

    if report['notices']:
        print('\nnotices -- crates RustSec warns about, no hole to fix (unmaintained, unsound):')
        for n in sorted(report['notices'], key=lambda n: n['name']):
            print('  %s%-22s %-14s %s' % ('*' if n['folder'].startswith(HOST) else ' ', n['name'], n['version'],
                                         ' '.join('%s (%s)' % kv for kv in sorted(n['notices'].items()))))
    n = sum(len(o['holes']) for o in report['open'])
    print('\nOPEN -- %d holes known with no fix released yet (Debian\'s), in %d packages%s'
          % (n, len(report['open']), ':' if show_open else ' (--open lists them)'))
    for o in sorted(report['open'], key=lambda o: o['name']):
        if show_open:
            print('  %s%-22s %-14s %s' % ('*' if o['host'] else ' ', o['name'], o['version'],
                                       ' '.join('%s(%s)' % (c, u) for c, u in sorted(o['holes'].items()))))
    print('\nnot checked: %s' % ', '.join('%s (%s)' % (i[0], i[1]) for i in skipped))
    if jfile:
        with open(jfile, 'w', encoding='utf-8') as f:
            json.dump(report, f, indent=1)
    return 1 if report['fix'] or (report['kernel'] and report['kernel']['fixed_by']) else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
