# licenses.py - the terms GemX is given under, each part's as its authors give them (X24f)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\licenses.py check     every part of the slot with its licence's files found: a table, and the
#                                     parts with none (the run fails then)
#   py -I tools\licenses.py sources   the files GemX's binaries are built from, one a line (tools/release.py's)
#
# A part is a package of tools/userland.list (and the recipes it needs: fortify-headers, libcap), GemX's own
# code, the third-party code kept in third_party/ and fonts/, the kernel, linux-firmware and Rust's library
# (librsvg's, with its crates).  For each part:
#   - its SPDX expression: cports' template's (the pinned commit's, D4), or SPDX below for the parts cports
#     has not or names differently;
#   - its licence's files: the top folder's COPYING*, COPYRIGHT*, LICEN[CS]E*, NOTICE*, PATENTS*, OFL*, GPL*,
#     LGPL* and a LICENSES folder, from the unpacked source (tools/pkg.py's unpack, with GemX's patches);
#     with none there, the same in each folder one level down, and the next (netsurf-all's libraries, EmuTOS's doc/,
#     WebKit's Source/*/); libdrm's, its header's comment;
#   - its sources: the pinned files (tools/pins.txt) the part is built from; GemX's own, the repository.
# stage() puts the files into the slot as /System/share/licenses/PART/... and the table as
# /System/share/licenses/INDEX.TXT; linux-firmware's terms stay where tools/firmware.py puts them
# (/System/Drivers/Firmware: WHENCE, LICENSE*, LICENSES), INDEX.TXT points there.
import glob, os, re, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, fetch, hostw  # noqa: E402

DEST = 'System/share/licenses'
NAMES = re.compile(r'^(copying|copyright|licen[cs]e|notice|patents|ofl|gpl|lgpl|unlicense)([-._].*)?$', re.I)
GEMX = 'gemx'
# the parts cports names otherwise (D4's pinned commit)
CPORTS = {'openssl': 'openssl3', 'expat': 'libexpat', 'libffi': 'libffi8', 'gtk3': 'gtk+3', 'wpe': 'wpewebkit',
          'gumbo': 'gumbo-parser', 'claws': 'claws-mail'}
# the parts cports has not (their sources' own words)
SPDX = {GEMX: 'GPL-2.0-or-later', 'llvm-runtime': 'Apache-2.0 WITH LLVM-exception', 'llvm': 'Apache-2.0 WITH LLVM-exception', 'musl': 'MIT',
        'goffice': 'GPL-2.0-only OR GPL-3.0-only', 'gnumeric': 'GPL-2.0-only OR GPL-3.0-only',
        'wv': 'GPL-2.0-or-later', 'abiword': 'GPL-2.0-or-later', 'libetpan': 'BSD-3-Clause',
        'tzdata': 'Apache-2.0', 'claws': 'GPL-3.0-or-later',
        'wpe': 'LGPL-2.0-or-later AND LGPL-2.1-or-later AND BSD-2-Clause AND BSD-3-Clause', 'dicts': 'each dictionary its own (see its folder)', 'emutos': 'GPL-2.0-or-later',
        'hatari': 'GPL-2.0-or-later', 'netsurf': 'GPL-2.0-only AND MIT',
        'linux': 'GPL-2.0-only WITH Linux-syscall-note', 'linux-firmware': 'each file its own (WHENCE)',
        'rust-std': 'MIT OR Apache-2.0', 'librsvg-crates': "each crate's own (its Cargo.toml)",
        'cflib': 'LGPL-2.1', 'windom': 'LGPL-2.0-or-later', 'flydials': 'MIT', 'tvision': 'MIT', 'musashi': 'MIT',
        'hatari-dsp': 'GPL-2.0-or-later', 'emutos-fonts': 'GPL-2.0-or-later', 'noto': 'OFL-1.1', 'fira': 'OFL-1.1',
        'unifont': 'OFL-1.1 OR GPL-2.0-or-later WITH Font-exception-2.0', 'liberation': 'OFL-1.1',
        'liberation-narrow': 'GPL-2.0-only WITH Font-exception-2.0', 'scintilla': 'HPND', 'lexilla': 'HPND'}
# GemX's own packages of the list: the repository, and what they are built from besides
OWN = {'gemx-tos': ['hatari-dsp', 'emutos-fonts', 'musashi'], 'gemx-init': [], 'gemx-gem': ['cflib', 'windom', 'flydials'],
       'gemx-tvision': ['tvision'], 'gemx-aesxcl': ['scintilla', 'lexilla'], 'gemx-wpe': [], 'gemx-netsurf': ['netsurf'],
       'gemx-fonts': ['noto', 'fira', 'unifont', 'liberation', 'liberation-narrow']}
# a part whose terms are already in the slot: where (INDEX.TXT points there)
ELSEWHERE = {'dicts': '/System/share/hunspell/LICENSES (each dictionary\'s folder)',
             'linux-firmware': '/System/Drivers/Firmware: WHENCE, LICENSE*, LICENSES'}
# a part's terms in a source file's comment (no licence file of its own)
COMMENT = {'libdrm': 'xf86drm.h'}
# a part's sources besides its own pin: (pins.txt folder, part of the URL)
MORE_PINS = {'emutos': [('pkg/emutos-src', '')], 'librsvg-crates': [('crates', '')]}


def die(msg):
    sys.exit('licenses: ' + msg)


class Part:
    def __init__(self, name, spdx, files, pins, note=''):
        self.name, self.spdx, self.files, self.pins, self.note = name, spdx, files, pins, note


def licence_files(top, label=''):
    """[(path, name in the part's folder)]: the top folder's licence files, or each subfolder's one level down"""
    def at(d, pre):
        out = []
        for n in sorted(os.listdir(d)):
            p = os.path.join(d, n)
            if NAMES.match(n) and os.path.isfile(p):
                out.append((p, pre + n))
            elif n.lower() == 'licenses' and os.path.isdir(p):
                for root, _, fs in os.walk(p):
                    for f in sorted(fs):
                        q = os.path.join(root, f)
                        out.append((q, pre + os.path.relpath(q, d).replace(os.sep, '/')))
        return out
    def down(d, pre, depth):
        found = at(d, pre)
        if found or not depth:
            return found
        for n in sorted(os.listdir(d)):
            if os.path.isdir(os.path.join(d, n)) and not n.startswith('.'):
                found += down(os.path.join(d, n), pre + n + '/', depth - 1)
        return found
    return down(top, '', 2)


_cports = None


def cports_spdx(name):
    global _cports
    if _cports is None:
        _cports = {}
        tgz = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'cports'][0]
        with tarfile.open(tgz) as t:
            for m in t:
                p = m.name.split('/')
                if len(p) == 4 and p[3] == 'template.py' and m.isfile():
                    g = re.search(r'^license = "([^"]*)"', t.extractfile(m).read().decode('utf-8', 'replace'), re.M)
                    if g:
                        _cports.setdefault(p[2], g.group(1))
    return _cports.get(CPORTS.get(name, name))


def cports_files(name):
    """the licence files of a package that is cports' own files (main/NAME/files/LICENSE*)"""
    dest = os.path.join(arch.OUT, 'licenses', 'cports', name)
    if not os.path.isdir(dest):
        os.makedirs(dest)
        tgz = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'cports'][0]
        with tarfile.open(tgz) as t:
            for m in t:
                p = m.name.split('/')
                if len(p) == 5 and p[2] == name and p[3] == 'files' and NAMES.match(p[4]) and m.isfile():
                    open(os.path.join(dest, p[4]), 'wb').write(t.extractfile(m).read())
    return [(os.path.join(dest, n), n) for n in sorted(os.listdir(dest))]


def comment(path, name):
    """the first comment of a C file that says Copyright, as a file of its own: (path, 'COPYRIGHT.TXT')"""
    text = open(path, encoding='utf-8', errors='replace').read()
    for m in re.finditer(r'/\*.*?\*/', text, re.S):
        if 'Copyright' in m.group(0):
            dest = os.path.join(arch.OUT, 'licenses', 'comment', name + '.txt')
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            open(dest, 'w', encoding='utf-8', newline='\n').write(m.group(0) + '\n')
            return dest, 'COPYRIGHT.TXT'
    die('%s: no Copyright comment in %s' % (name, path))


def header(path, name):
    """a one-file source's leading comment (its terms) as a file of its own: (path, 'HEADER.TXT')"""
    lines = []
    for line in open(path, encoding='utf-8', errors='replace'):
        if not line.startswith('#') and lines:
            break
        lines.append(line)
    dest = os.path.join(arch.OUT, 'licenses', 'header', name + '.txt')
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    open(dest, 'w', encoding='utf-8', newline='\n').write(''.join(lines))
    return dest, 'HEADER.TXT'


def pin_files(folder, part=''):
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == folder and part in u]


def recipe_closure(names):
    import pkg
    seen = []

    def walk(n):
        if n in seen or n not in pkg.RECIPES:
            return
        seen.append(n)
        for d in pkg.RECIPES[n].get('deps', []):
            walk(d)
    for n in names:
        walk(n)
    return seen


def crate_licences(folder='crates'):
    """librsvg's crates (NVK's: folder pkg/mesa-crates): each crate's licence files out of its .crate (a gzip tar),
    or its Cargo.toml's line"""
    files, notes = [], []
    cache = os.path.join(arch.OUT, 'licenses', 'crates')
    for crate in sorted(pin_files(folder)):
        base = os.path.basename(crate)[:-len('.crate')] if crate.endswith('.crate') else os.path.basename(crate)
        dest = os.path.join(cache, base)
        if not os.path.isdir(dest):
            tmp = dest + '.part'
            os.makedirs(tmp, exist_ok=True)
            with tarfile.open(crate) as t:
                for m in t.getmembers():
                    p = m.name.split('/')
                    if len(p) == 2 and m.isfile() and (NAMES.match(p[1]) or p[1] == 'Cargo.toml'):
                        open(os.path.join(tmp, p[1]), 'wb').write(t.extractfile(m).read())
            os.rename(tmp, dest)
        own = [n for n in sorted(os.listdir(dest)) if n != 'Cargo.toml']
        for n in own:
            files.append((os.path.join(dest, n), 'crates/%s/%s' % (base, n)))
        if not own:
            toml = open(os.path.join(dest, 'Cargo.toml'), encoding='utf-8', errors='replace').read()
            g = re.search(r'^license\s*=\s*"([^"]*)"', toml, re.M)
            notes.append('%s: %s' % (base, g.group(1) if g else 'no licence named'))
    return files, notes


def parts(names=None):
    """every part of the slot (tools/userland.list's packages, or names), in a stable order"""
    import pkg, userland
    if names is None:
        names = [n for n, _ in userland.read_list()]
    out = []
    own = [n for n in names if n in OWN]
    if own:
        out.append(Part(GEMX, SPDX[GEMX], [(os.path.join(REPO, 'doc', 'license.txt'), 'COPYING')], [],
                        'GemX\'s own: ' + ', '.join(own) + ', gemxboot, the kernel\'s patches'))
        extra = []
        for n in own:
            extra += [x for x in OWN[n] if x not in extra]
        for x in extra:
            if x in ('netsurf', 'scintilla', 'lexilla'):      # (Scintilla, Lexilla: Notepad's and libaxcode's)
                top = pkg.unpack(x)
                out.append(Part(x, SPDX[x], licence_files(top), pin_files('pkg/' + x)))
                continue
            top = os.path.join(REPO, 'third_party' if os.path.isdir(os.path.join(REPO, 'third_party', x)) else 'fonts', x)
            files = licence_files(top)
            if x == 'musashi':                  # (its terms are readme.txt's "LICENSE AND COPYRIGHT")
                files = [(os.path.join(top, 'readme.txt'), 'readme.txt')]
            out.append(Part(x, SPDX[x], files, [], 'in GemX\'s repository, ' + os.path.relpath(top, REPO).replace(os.sep, '/')))
    if 'musl' in names:
        top = glob.glob(os.path.join(hostw.GEMX, 'src', 'musl-*'))[0]
        out.append(Part('musl', SPDX['musl'], licence_files(top), pin_files('musl')))
    if 'llvm-runtime' in names:
        import sysroot
        top = os.path.join(hostw.GEMX, 'src', 'llvm-project-%s.src' % sysroot.LLVM_VER)
        files = [(os.path.join(top, d, 'LICENSE.TXT'), d + '/LICENSE.TXT') for d in ('libcxx', 'libcxxabi', 'libunwind')]
        out.append(Part('llvm-runtime', SPDX['llvm-runtime'], files, pin_files('llvm')))
    if 'llvm' in names:                     # (X26a: libLLVM, the devkit's build of the pinned LLVM: no source of its own)
        import sysroot
        top = os.path.join(hostw.GEMX, 'src', 'llvm-project-%s.src' % sysroot.LLVM_VER)
        out.append(Part('llvm', SPDX['llvm'], [(os.path.join(top, 'llvm', 'LICENSE.TXT'), 'LICENSE.TXT')], pin_files('llvm')))
    for n in recipe_closure([n for n in names if n not in OWN and n != 'llvm']):
        if pkg.RECIPES[n]['style'] == 'cports-files':       # (files of cports' own tree: musl-bsd-headers)
            out.append(Part(n, cports_spdx(n), cports_files(n), pin_files('cports'), "from cports' tree"))
            continue
        if n == 'ca-certificates':                          # (one file, curl's cacert.pem: its terms its header)
            out.append(Part(n, cports_spdx(n) or 'MPL-2.0', [header(pkg.pin(n), n)], [pkg.pin(n)]))
            continue
        top = pkg.unpack(n)
        pins = [pkg.pin(n)]
        for folder, partial in MORE_PINS.get(n, []):
            pins += pin_files(folder, partial)
        files = [comment(os.path.join(top, COMMENT[n]), n)] if n in COMMENT else \
            [] if n in ELSEWHERE else licence_files(top)
        out.append(Part(n, cports_spdx(n) or SPDX.get(n, '?'), files, pins,
                        ('its terms in ' + ELSEWHERE[n]) if n in ELSEWHERE else ''))
        if n == 'librsvg':
            import rust
            docs = os.path.join(rust.PREFIX, 'share', 'doc', 'rust')
            files = [(os.path.join(docs, 'COPYRIGHT-library.html'), 'COPYRIGHT-library.html')]
            files += [(p, 'licenses/' + os.path.basename(p)) for p in sorted(glob.glob(os.path.join(docs, 'licenses', '*')))]
            out.append(Part('rust-std', SPDX['rust-std'], files, [],
                            'Rust %s\'s library, inside librsvg-2.so.2' % rust.VERSION))
            cf, notes = crate_licences()
            out.append(Part('librsvg-crates', SPDX['librsvg-crates'], cf, pin_files('crates'),
                            '%d crates inside librsvg-2.so.2%s' % (len(pin_files('crates')),
                                                                 ('; without a licence file: ' + '; '.join(notes)) if notes else '')))
    if 'mesa' in names and arch.ARCH == 'x86_64':  # (X26b: NVK's Rust -- Rust's std and the crates Mesa builds in)
        import rust
        docs = os.path.join(rust.PREFIX, 'share', 'doc', 'rust')
        files = [(os.path.join(docs, 'COPYRIGHT-library.html'), 'COPYRIGHT-library.html')]
        files += [(p, 'licenses/' + os.path.basename(p)) for p in sorted(glob.glob(os.path.join(docs, 'licenses', '*')))]
        out.append(Part('rust-std-nvk', SPDX['rust-std'], files, [],
                        'Rust %s\'s library, inside libvulkan_nouveau.so (NVK)' % rust.VERSION))
        cf, notes = crate_licences('pkg/mesa-crates')
        out.append(Part('mesa-crates', SPDX['librsvg-crates'], cf, pin_files('pkg/mesa-crates'),
                        'the crates NVK is built with (rustc-hash inside libvulkan_nouveau.so; the others its proc macros)')
                   )
    import kernel
    top = kernel.srcdir()
    kf = [(os.path.join(top, 'COPYING'), 'COPYING')] + [
        (os.path.join(top, 'LICENSES', *p.split('/')), 'LICENSES/' + p)
        for p in ('preferred/GPL-2.0', 'exceptions/Linux-syscall-note')]
    out.append(Part('linux', SPDX['linux'], kf, pin_files('linux'), 'the kernel, with GemX\'s patches (patches/linux*)'))
    out.append(Part('linux-firmware', SPDX['linux-firmware'], [], pin_files('firmware'),
                    'its terms in ' + ELSEWHERE['linux-firmware']))
    return out


def index(ps, version=''):
    lines = ['GemX %s: the parts of the system and their terms (X24f)' % version,
             '',
             'GemX\'s own code is GPL-2.0-or-later (gemx/COPYING).  Each other part keeps its authors\' terms: its',
             'files are in /System/share/licenses/PART; the source of every part is offered beside the ISO',
             '(gemx-%s-sources: SOURCES.TXT names each file and its checksum).' % version, '',
             '%-22s %s' % ('PART', 'TERMS (SPDX)')]
    for p in ps:
        lines.append('%-22s %s' % (p.name, p.spdx))
        if p.note:
            lines.append('%-22s   %s' % ('', p.note))
    return '\n'.join(lines) + '\n'


def stage(st, ps, version):
    """the parts' files into the slot's stage (userland.Stage st), INDEX.TXT beside them"""
    n = 0
    # a package's own folder there (SDL3's) keeps its name: the slot's names are one in any case
    own = {r.split('/')[3].lower(): r.split('/')[3] for r in st.origin if r.startswith(DEST + '/') and r.count('/') > 3}
    for p in ps:
        for src, rel in p.files:
            rel = '%s/%s/%s' % (DEST, own.get(p.name.lower(), p.name), rel)
            if rel not in st.origin:            # (a package that installs its own there keeps it: sdl2-compat)
                st.put_file(src, rel, 'gemx-licenses')
            n += 1
    path = os.path.join(arch.OUT, 'licenses', 'INDEX.TXT')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'w', encoding='utf-8', newline='\n').write(index(ps, version))
    st.put_file(path, DEST + '/INDEX.TXT', 'gemx-licenses')
    return n


def missing(ps):
    return [p.name for p in ps if not p.files and p.name not in ELSEWHERE] + \
        [p.name for p in ps if p.spdx == '?'] + \
        ['%s (%s)' % (p.name, src) for p in ps for src, _ in p.files if not os.path.isfile(src)]


def main(argv):
    if argv == ['check']:
        ps = parts()
        for p in ps:
            print('%-22s %-46s %3d files  %d pins' % (p.name, p.spdx[:46], len(p.files), len(p.pins)))
        bad = missing(ps)
        if bad:
            die('no licence files: ' + ', '.join(bad))
        print('licenses: %d parts, %d files' % (len(ps), sum(len(p.files) for p in ps)))
    elif argv == ['sources']:
        for p in parts():
            for f in p.pins:
                print(f)
    else:
        die('usage: licenses.py check | sources')


if __name__ == '__main__':
    main(sys.argv[1:])
