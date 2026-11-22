#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
podonor.py - GemX's words in a language taken from the free desktops' own translations where they say the same
thing (the user, 2026-11-22): each msgid of gem/lang/LL/{aes,desktop}.po that a donor catalogue has word for word
gets that catalogue's msgstr -- its translators' words, a native team's -- and a "# from: DONOR" comment; the rest
stay as they are (GemX's own) and are counted.

The donors, first found first taken, all of them GPL-2.0-or-later compatible (GemX's licence): GTK 3 and GLib
(LGPL-2.1+), Geany (GPL-2+), Gnumeric (GPL-2 or 3), AbiWord (GPL-2+) -- the sources tools/pkg.py already has -- and
any further catalogue named with --po (Xfce's GPL-2+, LibreOffice's MPL-2.0: its licence the caller's to check).
A match ignores mnemonics (_x, &x, ~x),
"..." against "…", and a trailing colon only when both have it; a donor's fuzzy or empty entry is not taken; a
plural takes all its forms only when the donor has the same number.

    py -I tools/podonor.py LL [LL ...] [--po LL=LABEL=PATH ...] [--dry]
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
DONORS = [('gtk3', 'GTK 3'), ('glib', 'GLib'), ('geany', 'Geany'), ('gnumeric', 'Gnumeric'), ('abiword', 'AbiWord')]


def unq(s):
    s = s.strip()
    return s[1:-1] if s.startswith('"') and s.endswith('"') else s


def parse(path):
    """[{id, plural, str: {n: text}, ctx, fuzzy, comments: [lines]}] -- strings still escaped, as in the file"""
    out, cur, key, comments = [], None, None, []
    for line in open(path, encoding='utf-8', errors='replace').read().replace('\r\n', '\n').split('\n'):
        if line.startswith('#'):
            if cur is not None and key is not None:
                out.append(cur)
                cur, key = None, None
            comments.append(line)
            continue
        if line.startswith('msgctxt '):
            if cur is not None:
                out.append(cur)
            cur = {'ctx': unq(line[8:]), 'id': None, 'plural': None, 'str': {}, 'comments': comments}
            comments, key = [], 'ctx'
        elif line.startswith('msgid '):
            if cur is not None and cur.get('id') is not None:
                out.append(cur)
                cur = None
            if cur is None:
                cur = {'ctx': None, 'plural': None, 'str': {}, 'comments': comments}
                comments = []
            cur['id'], key = unq(line[6:]), 'id'
        elif line.startswith('msgid_plural '):
            cur['plural'], key = unq(line[13:]), 'plural'
        elif line.startswith('msgstr['):
            n = int(line[7:line.index(']')])
            cur['str'][n], key = unq(line[line.index(']') + 1:]), n
        elif line.startswith('msgstr '):
            cur['str'][0], key = unq(line[7:]), 0
        elif line.startswith('"') and cur is not None:
            if key == 'ctx':
                cur['ctx'] += unq(line)
            elif key in ('id', 'plural'):
                cur[key] += unq(line)
            elif key is not None:
                cur['str'][key] += unq(line)
    if cur is not None and cur.get('id') is not None:
        out.append(cur)
    for e in out:
        e['fuzzy'] = any(c.startswith('#,') and 'fuzzy' in c for c in e['comments'])
    return out


def norm(s):
    """the English as a key: no mnemonics, … as ..., blanks squeezed"""
    s = s.replace('…', '...')
    s = re.sub(r'_(?=\w)', '', s)
    s = re.sub(r'&(?=\w)', '', s)
    s = re.sub(r'~(?=\w)', '', s)          # (LibreOffice's mnemonics)
    return re.sub(r'\s+', ' ', s).strip()


def clean(s):
    """a donor's translation as GemX writes it: no mnemonics, ... as GemX's source has it decided by the caller"""
    s = re.sub(r'_(?=\w)', '', s)
    s = re.sub(r'&(?=\w)', '', s)
    s = re.sub(r'~(?=\w)', '', s)
    return s


def nplurals(entries):
    for e in entries:
        if e['id'] == '':
            m = re.search(r'nplurals\s*=\s*(\d+)', e['str'].get(0, ''))
            return int(m.group(1)) if m else None
    return None


def donor_tables(ll, extra, first=()):
    """the donors' tables for language ll: first's (LL, LABEL, PATH) before all (a program's own sibling's: WebKitGTK
    for WPE), then tools/pkg.py's sources, then extra's"""
    import pkg
    tabs = [(label, p) for e_ll, label, p in first if e_ll == ll and os.path.exists(p)]
    for name, label in DONORS:
        try:
            src = pkg.unpack(name)
        except BaseException:
            continue
        p = os.path.join(src, 'po', {'no': 'nb'}.get(ll, ll) + '.po')     # (GemX's "no" is Norwegian Bokmål)
        if os.path.exists(p):
            tabs.append((label, p))
    for e_ll, label, p in extra:
        if e_ll == ll:
            tabs.append((label, p))
    out = []
    for label, p in tabs:
        ents = parse(p)
        n = nplurals(ents)
        t = {}
        for e in ents:
            if e['id'] == '' or e['fuzzy'] or not all(e['str'].values()) or not e['str']:
                continue
            k = (norm(e['id']), norm(e['plural']) if e['plural'] else None)
            if k not in t or (t[k]['ctx'] and not e['ctx']):
                t[k] = e
        out.append((label, t, n))
    return out


FMT = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?(?:l|ll|h)?[diouxXsScfegu%]|%\.\*s|%\*s')


def take(ll, extra, dry):
    tabs = donor_tables(ll, extra)
    report = []
    for dom in ('aes', 'desktop'):
        path = os.path.join(ROOT, 'gem', 'lang', ll, dom + '.po')
        text = open(path, encoding='utf-8').read().replace('\r\n', '\n')
        ents = parse(path)
        mine = nplurals(ents)
        taken = 0
        total = 0
        for e in ents:
            if e['id'] == '':
                continue
            total += 1
            if any(c.startswith('# from: ') for c in e['comments']):
                taken += 1                      # (a donor's already: run again, it stays)
                continue
            k = (norm(e['id']), norm(e['plural']) if e['plural'] else None)
            for label, t, n in tabs:
                d = t.get(k)
                if not d:
                    continue
                if e['plural'] and (n != mine or len(d['str']) != len(e['str'])):
                    continue
                # the same format specifiers, the same edges (a leading or trailing blank)
                if sorted(FMT.findall(e['id'])) != sorted(FMT.findall(d['str'][0])):
                    continue
                new = {}
                for i, s in d['str'].items():
                    s = clean(s)
                    if e['id'].endswith('…') and s.endswith('...'):
                        s = s[:-3] + '…'
                    if e['id'].endswith('...') and s.endswith('…'):
                        s = s[:-1] + '...'
                    lead = len(e['id']) - len(e['id'].lstrip(' '))
                    trail = len(e['id']) - len(e['id'].rstrip(' '))
                    s = ' ' * lead + s.strip(' ') + ' ' * trail
                    new[i] = s
                if any(not v.strip() for v in new.values()):
                    continue                    # (a donor's blank: not a translation)
                old_block = render(e)
                e['str'] = new
                e['from'] = label
                new_block = render(e)
                if old_block in text:
                    text = text.replace(old_block, '# from: %s\n' % label + new_block, 1)
                    taken += 1
                break
        if not dry:
            open(path, 'w', encoding='utf-8', newline='\n').write(text)
        report.append('%s %d/%d' % (dom, taken, total))
    print('podonor: %s: %s (donors: %s)' % (ll, ', '.join(report), ', '.join(l for l, _, _ in tabs) or 'none'))


def render(e):
    """an entry's msgid/msgstr lines as this tool reads them back (one line each, as GemX's catalogues are)"""
    s = ''
    if e.get('ctx') is not None:
        s += 'msgctxt "%s"\n' % e['ctx']
    s += 'msgid "%s"\n' % e['id']
    if e['plural'] is not None:
        s += 'msgid_plural "%s"\n' % e['plural']
        for i in sorted(e['str']):
            s += 'msgstr[%d] "%s"\n' % (i, e['str'][i])
    else:
        s += 'msgstr "%s"\n' % e['str'].get(0, '')
    return s


def main(argv):
    langs, extra, dry = [], [], False
    i = 0
    while i < len(argv):
        if argv[i] == '--po':                   # LL=LABEL=PATH: "hsb=LibreOffice vcl=.../vcl.po"
            ll, label, p = argv[i + 1].split('=', 2)
            extra.append((ll, label, p))
            i += 2
            continue
        if argv[i] == '--dry':
            dry = True
        else:
            langs.append(argv[i])
        i += 1
    for ll in langs:
        take(ll, extra, dry)


if __name__ == '__main__':
    main(sys.argv[1:])
