#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
l10nfill.py - a ported program's translations filled from the free desktops' translators (the user, 2026-11-22): for
each language GemX speaks (gem/lang), the entries the program's own catalogue lacks -- no language, an entry left
empty or fuzzy -- that a donor has word for word (tools/podonor.py's matching and donors; the program itself never its
own donor) are kept in recipes/l10n/PROGRAM/LL.po, each marked "# from: DONOR"; the rest stay the program's or
English.  The system's assembly (tools/userland.py) merges them in:
    Gnumeric, Claws Mail, Geany, Midnight Commander, GTK 3, GLib   their gettext catalogue: the package's entries and the additions
    NetSurf     its Messages (LL/Messages): its own value, else the additions', else English
    AbiWord     its strings/LL.strings: the package's .po and the additions (abiword.py's abi_strings; the additions
                keep the .po's "#. ID" and "#:" lines, which it reads)

    py -I tools/l10nfill.py make PROGRAM [--po LL=LABEL=PATH ...] [--donors FILE]   the additions (the donors' catalogues)
    PROGRAM: gnumeric, abiword, claws, geany, mc, gtk3, glib, netsurf
    py -I tools/l10nfill.py make-mo PACKAGE [DOMAIN ...] [--donors FILE]   any package, from the catalogues it installs
    py -I tools/l10nfill.py make-src PACKAGE DOMAIN [--donors FILE]  any package, from its source's po/
"""
import glob
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
L10N = os.path.join(ROOT, 'recipes', 'l10n')
PROGRAMS = {
    # name: (pkg source, the .po file of a language, the donor label it is itself)
    'gnumeric': ('gnumeric', lambda src, ll: os.path.join(src, 'po', {'no': 'nb'}.get(ll, ll) + '.po'), 'Gnumeric'),
    'abiword': ('abiword', lambda src, ll: abi_po(src, ll), 'AbiWord'),
    'claws': ('claws', lambda src, ll: region_po(src, ll), 'Claws Mail'),     # (GPL-3+: filled, never a donor)
    'geany': ('geany', lambda src, ll: region_po(src, ll), 'Geany'),
    'mc': ('mc', lambda src, ll: region_po(src, ll), 'Midnight Commander'),     # (GPL-3+: filled, never a donor)
    'gtk3': ('gtk3', lambda src, ll: region_po(src, ll), 'GTK 3'),        # (donors too: never their own)
    'glib': ('glib', lambda src, ll: region_po(src, ll), 'GLib'),
}
MO = {'gnumeric': 'gnumeric-*.mo', 'claws': 'claws-mail.mo', 'geany': 'geany.mo', 'mc': 'mc.mo', 'gtk3': 'gtk30.mo',
      'glib': 'glib20.mo'}   # gettext programs'
NS_LANGS = {'zh': 'zh_CN'}              # (NetSurf's FatMessages: its languages' codes)


def ns_messages():
    """NetSurf's FatMessages, the keys GemX's front end reads ('all' and 'gtk'): {key: {lang: value}}, keys in order"""
    import pkg
    vals, order = {}, []
    for line in open(os.path.join(pkg.unpack('netsurf'), 'netsurf', 'resources', 'FatMessages'), encoding='utf-8'):
        m = re.match(r'^([a-zA-Z_]+)\.([a-z]+)\.([^:]*):(.*)$', line.rstrip('\n'))
        if not m or m.group(2) not in ('all', 'gtk'):
            continue
        if m.group(3) not in vals:
            vals[m.group(3)] = {}
            order.append(m.group(3))
        vals[m.group(3)].setdefault(m.group(1), m.group(4))
    return vals, order


def make_netsurf(extra):
    """NetSurf's Messages: for each key NetSurf has not in the language, the donor's words for its English"""
    import podonor
    vals, order = ns_messages()
    os.makedirs(os.path.join(L10N, 'netsurf'), exist_ok=True)
    for ll in langs():
        tabs = podonor.donor_tables(ll, [e for e in extra if e[0] == ll])
        adds = []
        for key in order:
            en = vals[key].get('en')
            if not en or ll in vals[key] or NS_LANGS.get(ll, ll) in vals[key]:
                continue
            k = (podonor.norm(en.replace('\\n', '\n')), None)
            for label, t, n in tabs:
                d = t.get(k)
                if d and not d['plural'] and sorted(podonor.FMT.findall(en)) == sorted(podonor.FMT.findall(d['str'][0])):
                    w = podonor.clean(d['str'][0])
                    if w.strip() and '\n' not in w and '\\n' not in w:
                        adds.append('# from: %s\nmsgctxt "%s"\nmsgid "%s"\nmsgstr "%s"' % (label, key, en.replace('"', '\\"'),
                                                                                           w))
                        break
        out = os.path.join(L10N, 'netsurf', ll + '.po')
        if adds:
            head = ('# netsurf in %s: its Messages\' keys it lacks, from the free desktops\' translators (tools/l10nfill.py;'
                    ' msgctxt the key)\n# SPDX-License-Identifier: GPL-2.0-or-later\nmsgid ""\nmsgstr ""\n'
                    '"Content-Type: text/plain; charset=UTF-8\\n"\n"Language: %s\\n"') % (ll, ll)
            open(out, 'w', encoding='utf-8', newline='\n').write('\n\n'.join([head] + adds) + '\n')
        elif os.path.exists(out):
            os.remove(out)
        print('l10nfill: netsurf %s: %d keys added' % (ll, len(adds)), flush=True)


def netsurf_messages(ll, work):
    """NetSurf's Messages of language ll in work -- its own value, else the additions', else English -- None when
    there are no additions (NetSurf's own, tools/netsurf.py's, stands)"""
    import podonor
    add = os.path.join(L10N, 'netsurf', ll + '.po')
    if not os.path.exists(add):
        return None
    words = {e['ctx']: e['str'][0] for e in podonor.parse(add) if e['id'] and e['ctx']}
    vals, order = ns_messages()
    text = '# NetSurf\'s Messages (%s): its own, the free desktops\' translators\' (tools/l10nfill.py), else English\n' % ll
    for key in order:
        v = vals[key].get(NS_LANGS.get(ll, ll), words.get(key, vals[key].get('en')))
        if v is not None:
            text += '%s:%s\n' % (key, v)
    out = os.path.join(work, 'netsurf', ll, 'Messages')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, 'w', encoding='utf-8', newline='\n').write(text)
    return out


def region_po(src, ll):
    """a .po named by the language or by language and region ("el_GR", "pt_PT"; Norwegian "nb")"""
    for c in [{'no': 'nb'}.get(ll, ll)] + sorted(os.path.basename(p)[:-3] for p in glob.glob(os.path.join(src, 'po', ll + '_*.po'))):
        p = os.path.join(src, 'po', c + '.po')
        if os.path.exists(p):
            return p
    return os.path.join(src, 'po', ll + '.po')


def abi_po(src, ll):
    """AbiWord's .po of language ll as tools/abiword.py picks it: LL, LL-LL, then any LL-*.po ("el-GR")"""
    cands = ({'no': ['nb-NO']}.get(ll) or [ll, '%s-%s' % (ll, ll.upper())]) + sorted(
        os.path.basename(p)[:-3] for p in glob.glob(os.path.join(src, 'po', ll + '-*.po')))
    for c in cands:
        p = os.path.join(src, 'po', c + '.po')
        if os.path.exists(p):
            return p
    return os.path.join(src, 'po', ll + '.po')


TEMPLATE = {'gnumeric': 'de', 'abiword': 'de', 'claws': 'de', 'geany': 'de', 'mc': 'de', 'gtk3': 'de', 'glib': 'de'}   # the catalogue standing for the program's


def langs():
    return sorted(d for d in os.listdir(os.path.join(ROOT, 'gem', 'lang')) if os.path.isdir(os.path.join(ROOT, 'gem', 'lang', d)))


def blocks(path):
    """a .po's entries as text blocks with their parsed id, context and strings"""
    import podonor
    text = open(path, encoding='utf-8', errors='replace').read().replace('\r\n', '\n')
    out = []
    for b in re.split(r'\n\s*\n', text):
        if 'msgid ' not in b:
            continue
        tmp = os.path.join(os.environ.get('TEMP', '/tmp'), 'l10nfill-one.po')
        open(tmp, 'w', encoding='utf-8').write(b + '\n')
        es = podonor.parse(tmp)
        if es:
            out.append((b, es[0]))
    return out


def make(prog, extra):
    import pkg
    import podonor
    srcname, po_of, self_label = PROGRAMS[prog]
    src = pkg.unpack(srcname)
    template = blocks(po_of(src, TEMPLATE[prog]))
    os.makedirs(os.path.join(L10N, prog), exist_ok=True)
    for ll in langs():
        tabs = [t for t in podonor.donor_tables(ll, [e for e in extra if e[0] == ll]) if t[0] != self_label]
        own = {}
        p = po_of(src, ll)
        if os.path.exists(p):
            for e in podonor.parse(p):
                if e['id'] and not e['fuzzy'] and e['str'] and all(e['str'].values()):
                    own[(e['ctx'], e['id'], e['plural'])] = True
        adds = []
        for b, e in template:
            if not e['id'] or (e['ctx'], e['id'], e['plural']) in own:
                continue
            k = (podonor.norm(e['id']), podonor.norm(e['plural']) if e['plural'] else None)
            for label, t, n in tabs:
                d = t.get(k)
                if not d or (e['plural'] and len(d['str']) != len(e['str'])):
                    continue
                if sorted(podonor.FMT.findall(e['id'])) != sorted(podonor.FMT.findall(d['str'][0])):
                    continue
                strs = {i: podonor.clean(s) for i, s in d['str'].items()}
                if any(not s.strip() for s in strs.values()):
                    continue
                keep = [l for l in b.split('\n') if l.startswith('#.') or l.startswith('#:')]
                ent = ['# from: %s' % label] + keep
                if e['ctx'] is not None:
                    ent.append('msgctxt "%s"' % e['ctx'])
                ent.append('msgid "%s"' % e['id'])
                if e['plural'] is not None:
                    ent.append('msgid_plural "%s"' % e['plural'])
                    ent += ['msgstr[%d] "%s"' % (i, strs[i]) for i in sorted(strs)]
                else:
                    ent.append('msgstr "%s"' % strs[0])
                adds.append('\n'.join(ent))
                break
        out = os.path.join(L10N, prog, ll + '.po')
        if adds:
            head = ('# %s in %s: the entries its own catalogue lacks, from the free desktops\' translators (tools/l10nfill.py)\n'
                    '# SPDX-License-Identifier: GPL-2.0-or-later\nmsgid ""\nmsgstr ""\n'
                    '"Content-Type: text/plain; charset=UTF-8\\n"\n"Language: %s\\n"') % (prog, ll, ll)
            open(out, 'w', encoding='utf-8', newline='\n').write('\n\n'.join([head] + adds) + '\n')
        elif os.path.exists(out):
            os.remove(out)
        print('l10nfill: %s %s: %d entries added (its own: %d)' % (prog, ll, len(adds), len(own)), flush=True)


# ---- the assembly's side ----------------------------------------------------------------------------------------

def read_mo(path):
    """a .mo's entries {key: value} (keys as msgfmt writes them: context EOT original, plurals NUL-joined)"""
    data = open(path, 'rb').read()
    magic = struct.unpack('<I', data[:4])[0]
    e = '<' if magic == 0x950412de else '>'
    n, oo, to = struct.unpack(e + 'III', data[8:20])
    out = {}
    for i in range(n):
        ol, op = struct.unpack(e + 'II', data[oo + 8 * i:oo + 8 * i + 8])
        tl, tp = struct.unpack(e + 'II', data[to + 8 * i:to + 8 * i + 8])
        out[data[op:op + ol].decode('utf-8', 'replace')] = data[tp:tp + tl].decode('utf-8', 'replace')
    return out


# ---- any package's gettext catalogues, from what it installs (the user, 2026-11-22: every program with its own
# translations): its domains' entries (all languages' together: the English) and each language's own; additions in
# recipes/l10n/PACKAGE/DOMAIN/LL.po ---------------------------------------------------------------------------

def pkg_domains(pkg_dir):
    """{domain: {locale folder: .mo path}} of a built package (out/pkg/NAME)"""
    out = {}
    for p in glob.glob(os.path.join(pkg_dir, 'usr', 'share', 'locale', '*', 'LC_MESSAGES', '*.mo')):
        out.setdefault(os.path.basename(p)[:-3], {})[p.split(os.sep)[-3]] = p
    return out


def own_folder(folders, ll):
    """the package's locale folder for GemX's language ll: ll, Norwegian's nb, else ll_REGION"""
    for d in [{'no': 'nb'}.get(ll, ll)] + sorted(f for f in folders if f.startswith(ll + '_')):
        if d in folders:
            return d
    return None


def key_parts(k):
    """a .mo key as (context, msgid, msgid_plural)"""
    ctx = None
    if '\x04' in k:
        ctx, k = k.split('\x04', 1)
    ident, _, plural = k.partition('\0')
    return ctx, ident, plural or None


def make_mo(pkgname, pkg_dir, extra, self_label=None, only=()):
    """the additions of every domain pkg_dir installs (only those named, when named), for every language GemX speaks"""
    for dom, folders in sorted(pkg_domains(pkg_dir).items()):
        if only and dom not in only:
            continue
        fill_domain(pkgname, dom, {d: read_mo(p) for d, p in folders.items()}, extra, self_label)


def make_src(pkgname, dom, extra, self_label=None):
    """the additions of a package's domain from its source's po/*.po -- for one built without its translations
    until now (bash, GStreamer: built again with them, it installs DOMAIN.mo)"""
    import mkmo
    import pkg
    src = pkg.unpack(pkgname)
    cats = {}
    tmp = os.path.join(os.environ.get('TEMP', '/tmp'), 'l10nfill-src.po')
    for p in glob.glob(os.path.join(src, 'po', '*.po')):
        raw = open(p, 'rb').read()          # (in the charset its header names: bash's older ones are not UTF-8)
        m = re.search(rb'charset=([-\w]+)', raw)
        try:
            text = raw.decode(m.group(1).decode() if m else 'utf-8')
        except (LookupError, UnicodeDecodeError):
            text = raw.decode('utf-8', 'replace')
        open(tmp, 'w', encoding='utf-8').write(text)
        cats[os.path.basename(p)[:-3]] = mkmo.parse(tmp)
    fill_domain(pkgname, dom, cats, extra, self_label)


def make_sibling(pkgname, dom, sibdir, label, extra):
    """a package that has no translations of its own but a sibling's -- WPE WebKit, WebKitGTK's catalogues for the
    same strings (WebCore's, LGPL-2+) -- its catalogue in each language: the sibling's words first, then the donors'"""
    import mkmo
    cats = {'_sibling_' + os.path.basename(p)[:-3]: mkmo.parse(p) for p in glob.glob(os.path.join(sibdir, '*.po'))}
    first = [(ll, label, os.path.join(sibdir, ll + '.po')) for ll in langs()]
    fill_domain(pkgname, dom, cats, extra, first=first)


def fill_domain(pkgname, dom, cats, extra, self_label=None, first=()):
    """the additions of one domain: cats {locale folder: {key: translation}} (all of them together: its English)"""
    import podonor
    if True:
        folders = cats
        allkeys = {}
        for d, pairs in cats.items():
            for k, v in pairs.items():
                if k:
                    allkeys.setdefault(k, v.count('\0') + 1)
        os.makedirs(os.path.join(L10N, pkgname, dom), exist_ok=True)
        added = []
        for ll in langs():
            tabs = [t for t in podonor.donor_tables(ll, [e for e in extra if e[0] == ll], first) if t[0] != self_label]
            od = own_folder(folders, ll)
            own = folders[od] if od else {}
            adds = []
            for k, nforms in sorted(allkeys.items()):
                if own.get(k):
                    continue
                ctx, ident, plural = key_parts(k)
                kk = (podonor.norm(ident), podonor.norm(plural) if plural else None)
                for label, t, n in tabs:
                    d = t.get(kk)
                    if not d or (plural and (not d['plural'] or len(d['str']) < 2)):
                        continue
                    if sorted(podonor.FMT.findall(ident)) != sorted(podonor.FMT.findall(d['str'][0])):
                        continue
                    strs = {i: podonor.clean(s) for i, s in d['str'].items()}
                    if any(not s.strip() for s in strs.values()) or any('\n' in s for s in strs.values()):
                        continue
                    e = ['# from: %s' % label] + (['msgctxt "%s"' % esc_po(ctx)] if ctx is not None else [])
                    e.append('msgid "%s"' % esc_po(ident))
                    if plural:
                        e.append('msgid_plural "%s"' % esc_po(plural))
                        e += ['msgstr[%d] "%s"' % (i, strs[i]) for i in sorted(strs)]
                    else:
                        e.append('msgstr "%s"' % strs[0])
                    adds.append('\n'.join(e))
                    break
            out = os.path.join(L10N, pkgname, dom, ll + '.po')
            if adds:
                head = ('# %s (%s) in %s: the entries its own catalogue lacks, from the free desktops\' translators '
                        '(tools/l10nfill.py)\n# SPDX-License-Identifier: GPL-2.0-or-later\nmsgid ""\nmsgstr ""\n'
                        '"Content-Type: text/plain; charset=UTF-8\\n"\n"Language: %s\\n"') % (pkgname, dom, ll, ll)
                open(out, 'w', encoding='utf-8', newline='\n').write('\n\n'.join([head] + adds) + '\n')
            elif os.path.exists(out):
                os.remove(out)
            added.append('%s %d' % (ll, len(adds)))
        if not os.listdir(os.path.join(L10N, pkgname, dom)):
            os.rmdir(os.path.join(L10N, pkgname, dom))
        print('l10nfill: %s %s (%d entries): %s' % (pkgname, dom, len(allkeys), ', '.join(added)), flush=True)


def extra_files(argv):
    """the arguments that are --donors' file"""
    return [argv[i + 1] for i, a in enumerate(argv[:-1]) if a == '--donors']


def esc_po(s):
    return s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t')


def merge_mo(pkgname, pkg_dir, ll, work):
    """every domain of pkgname with additions for ll merged: [(file, place under the locale folder)]"""
    import mkmo
    base = os.path.join(L10N, pkgname)
    out = []
    if not os.path.isdir(base):
        return out
    doms = pkg_domains(pkg_dir)
    for dom in sorted(os.listdir(base)):
        add = os.path.join(base, dom, ll + '.po')
        if not os.path.isdir(os.path.join(base, dom)) or not os.path.exists(add):
            continue
        folders = doms.get(dom, {})
        od = own_folder(folders, ll)
        pairs = read_mo(folders[od]) if od else {'': 'Content-Type: text/plain; charset=UTF-8\nLanguage: %s\n' % ll}
        for k, v in mkmo.parse(add).items():
            if k and not pairs.get(k):
                pairs[k] = v
        target = od if od and od.split('_')[0] == ll else ll
        f = os.path.join(work, pkgname, target, dom + '.mo')
        os.makedirs(os.path.dirname(f), exist_ok=True)
        mkmo.write(pairs, f)
        out.append((f, '%s/LC_MESSAGES/%s.mo' % (target, dom)))
    return out


def program_mo(prog, pkg_dir, ll, work):
    """a gettext program's (MO's) merged catalogue of language ll in work, None with no additions: (the file, its
    place under the locale folder: the package's own folder for the language -- "el_GR" -- or GemX's "ll")"""
    import mkmo
    add = os.path.join(L10N, prog, ll + '.po')
    if not os.path.exists(add):
        return None
    loc = os.path.join(pkg_dir, 'usr', 'share', 'locale')
    names = [os.path.basename(p) for p in glob.glob(os.path.join(loc, '*', 'LC_MESSAGES', MO[prog])) if 'functions' not in p]
    if not names and '*' not in MO[prog]:
        names = [MO[prog]]                  # (a name without a version: known even where the package has none)
    if not names:
        return None
    name = names[0]
    dirs = [{'no': 'nb'}.get(ll, ll)] + sorted(os.path.basename(p) for p in glob.glob(os.path.join(loc, ll + '_*')))
    own_dir = next((d for d in dirs if os.path.exists(os.path.join(loc, d, 'LC_MESSAGES', name))), None)
    own = os.path.join(loc, own_dir, 'LC_MESSAGES', name) if own_dir else None
    pairs = read_mo(own) if own else {'': 'Content-Type: text/plain; charset=UTF-8\nLanguage: %s\n' % ll}
    for k, v in mkmo.parse(add).items():
        if k and not pairs.get(k):
            pairs[k] = v
    target = own_dir if own_dir and own_dir.split('_')[0] == ll else ll    # ("nb" is not GemX's: its "no")
    out = os.path.join(work, prog, target, name)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    mkmo.write(pairs, out)
    return out, '%s/LC_MESSAGES/%s' % (target, name)


def abiword_po(ll, work):
    """the merged .po of language ll for abi_strings (the package's own and the additions), None: no additions"""
    import pkg
    add = os.path.join(L10N, 'abiword', ll + '.po')
    srcname, po_of, _ = PROGRAMS['abiword']
    own = po_of(pkg.unpack(srcname), ll)
    if not os.path.exists(add) and not os.path.exists(own):
        return None
    text = open(own, encoding='utf-8', errors='replace').read() if os.path.exists(own) else ''
    if os.path.exists(add):                 # (a language GemX speaks AbiWord's package has no .strings of: its own)
        text += '\n\n' + open(add, encoding='utf-8').read()
    out = os.path.join(work, 'abiword', ll + '.po')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, 'w', encoding='utf-8', newline='\n').write(text)
    return out


def main(argv):
    if len(argv) >= 2 and argv[0] == 'make' and argv[1] in PROGRAMS:
        extra, i = [], 2
        while i < len(argv):
            if argv[i] == '--po':
                ll, label, p = argv[i + 1].split('=', 2)
                extra.append((ll, label, p))
                i += 2
            elif argv[i] == '--donors':           # a file of LL=LABEL=PATH lines
                for line in open(argv[i + 1], encoding='utf-8'):
                    if line.strip():
                        ll, label, p = line.strip().split('=', 2)
                        extra.append((ll, label, p))
                i += 2
            else:
                i += 1
        make(argv[1], extra)
        return 0
    if len(argv) >= 2 and argv[0] == 'make-mo':      # make-mo PACKAGE [--donors FILE]: from its installed catalogues
        import pkg
        extra = []
        if '--donors' in argv:
            for line in open(argv[argv.index('--donors') + 1], encoding='utf-8'):
                if line.strip():
                    extra.append(tuple(line.strip().split('=', 2)))
        only = [a for a in argv[2:] if not a.startswith('--') and a not in extra_files(argv)]
        make_mo(argv[1], os.path.join(pkg.DEST, argv[1]), extra, only=only)   # (out/pkg/NAME: the package built)
        return 0
    if len(argv) >= 3 and argv[0] == 'make-src':     # make-src PACKAGE DOMAIN [--donors FILE]: from its source's po/
        extra = []
        if '--donors' in argv:
            for line in open(argv[argv.index('--donors') + 1], encoding='utf-8'):
                if line.strip():
                    extra.append(tuple(line.strip().split('=', 2)))
        make_src(argv[1], argv[2], extra)
        return 0
    if len(argv) >= 5 and argv[0] == 'make-sibling':     # make-sibling PACKAGE DOMAIN DIR LABEL [--donors FILE]
        extra = []
        if '--donors' in argv:
            for line in open(argv[argv.index('--donors') + 1], encoding='utf-8'):
                if line.strip():
                    extra.append(tuple(line.strip().split('=', 2)))
        make_sibling(argv[1], argv[2], argv[3], argv[4], extra)
        return 0
    if len(argv) >= 2 and argv[0] == 'make' and argv[1] == 'netsurf':
        extra = []
        if '--donors' in argv:
            for line in open(argv[argv.index('--donors') + 1], encoding='utf-8'):
                if line.strip():
                    extra.append(tuple(line.strip().split('=', 2)))
        make_netsurf(extra)
        return 0
    sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
