# mkref.py - the Reference's generated tables, from the sources (tools/mkmanual.py's "<!-- mkref: WHAT ARGS -->")
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkref.py WHAT [ARGS]     print one generated part (for checking by eye)
#
# Each function returns Markdown:
#   calls API [GROUP]    tos.hyp's functions of API (GEMDOS, BIOS, XBIOS, LINEA, AES, VDI; tools/toshyp.csv) that
#                        GemX has: number, name, its C binding from GemX's headers, the header, where tos.hyp says
#                        it comes from, and any call GemX lacks one way (tools/hypcover.py's state: native, GEM68's
#                        trap).  GROUP for GEMDOS: tos (TOS's and Atari's own) or mint (MiNT, MiNTNet, FreeMiNT,
#                        MagiC); for XBIOS: tos (the ST's, STE's and TT's) or falcon.
#   dropped API          the calls of API GemX leaves out (hardware and extensions no Atari had), compactly
#   extensions HEADER    what HEADER declares beyond tos.hyp's lists: GemX's own calls and constants, with the
#                        header's comment on each
#   tools                every build tool (tools/*.py): what it does and how to run it, from its own header
#   gates                every gate (tests/qemu): what it checks, the disk it boots, the sets it belongs to and
#                        the paths whose change calls for it (tools/gates.py)
#   summary              the totals of the call tables
import csv, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import hypcover  # noqa: E402

HYP = 'https://freemint.github.io/tos.hyp/en/'
HEADERS = ['lib/tos/include/osbind.h', 'lib/tos/include/mintbind.h', 'lib/tos/include/linea.h',
           'lib/tos/include/falcon.h', 'lib/tos/include/sound.h', 'lib/tos/include/xbsound.h',
           'lib/tos/include/conio.h', 'lib/tos/include/gemxsys.h', 'lib/tos/include/basepage.h',
           'gem/lib/aes/aes.h', 'gem/lib/vdi/vdi.h', 'gem/lib/gemlib/gem.h']
MINT = ('MiNT', 'MiNTNet', 'FreeMiNT', 'MagiC')


def md(t):
    """a table cell: | escaped, newlines gone"""
    return re.sub(r'\s+', ' ', str(t)).replace('|', '\\|').strip()


def code(t):
    t = re.sub(r'\s+', ' ', t).strip()
    return '`%s`' % t.replace('`', "'") if t else ''


# ---- the headers' declarations -------------------------------------------------------------------------------

_decl = None


def declarations():
    """name -> (binding text, header, comment), from every header in HEADERS: function-like macros and
    prototypes; the first header to declare a name wins, a plain name over its mt_ form"""
    global _decl
    if _decl is not None:
        return _decl
    _decl = {}
    for h in HEADERS:
        p = os.path.join(REPO, *h.split('/'))
        if not os.path.exists(p):
            continue
        text = open(p, encoding='utf-8', errors='replace').read()
        lines = text.split('\n')
        i = 0
        while i < len(lines):
            ln = lines[i]
            m = re.match(r'^\s*#\s*define\s+(\w+)\(([^)]*)\)', ln)
            if m:
                _add(m.group(1), '%s(%s)' % (m.group(1), m.group(2)), h, _comment(lines, i))
                i += 1
                continue
            m = re.match(r'^\s*(?:extern\s+)?((?:const\s+|unsigned\s+|signed\s+|struct\s+)*[A-Za-z_]\w*[\s\*]+)(\w+)\s*\(',
                         ln)
            if m and m.group(1).strip() not in ('return', 'else', 'typedef', 'if', 'while') and \
                    not ln.lstrip().startswith(('#', '/*', '*', '//')):
                j, decl = i, ln
                while ';' not in decl and '{' not in decl and j + 1 < len(lines) and j - i < 8:
                    j += 1
                    decl += ' ' + lines[j].strip()
                if ';' in decl and '{' not in decl.split(';')[0]:
                    d = re.sub(r'/\*.*?\*/', '', decl.split(';')[0]).strip()
                    d = re.sub(r'^extern\s+', '', d)
                    _add(m.group(2), d, h, _comment(lines, i, j))
                i = j + 1
                continue
            i += 1
    return _decl


def _add(name, binding, header, comment):
    if name.startswith('_'):
        return
    if name not in _decl:
        _decl[name] = (binding, header, comment)


def _comment(lines, i, j=None):
    """the comment on a declaration: on its own line(s), else the block just above it"""
    j = i if j is None else j
    tail = ' '.join(lines[i:j + 1])
    m = re.search(r'/\*(.*?)(\*/|$)', tail.split(';', 1)[-1] if ';' in tail else tail)
    if not m and '/*' in tail:
        m = re.search(r'/\*(.*?)(\*/|$)', tail)
    c = ''
    if m:
        c = m.group(1)
        k = j + 1                           # a comment that runs on under it (aligned * lines)
        while '*/' not in c and k < len(lines) and lines[k].strip().startswith('*'):
            c += ' ' + lines[k].strip().lstrip('*').split('*/')[0]
            k += 1
    else:
        k = i - 1
        block = []
        while k >= 0 and (lines[k].strip().startswith(('/*', '*')) or lines[k].strip().endswith('*/')):
            block.insert(0, lines[k].strip())
            if lines[k].strip().startswith('/*'):
                break
            k -= 1
        if block and block[0].startswith('/*'):
            c = ' '.join(b.lstrip('/*').rstrip('*/').strip() for b in block)
    c = re.sub(r'\s+', ' ', c.replace('*/', '')).strip(' *')
    return c


# ---- the calls -------------------------------------------------------------------------------------------------

def _rows():
    rows = list(csv.DictReader(open(hypcover.CSV, encoding='utf-8')))
    imp = hypcover.implemented()
    for r in rows:
        if hypcover.dropped(r['api'], r['present']):
            r['state'] = 'dropped'
        else:
            r['native'], r['trap'] = hypcover.state(r, imp)
            r['state'] = 'yes' if r['native'] == 'yes' and r['trap'] == 'yes' else 'missing'
    return rows


def _group(r, group):
    first = r['present'].split(' ')[0].rstrip(',;')
    if r['api'] == 'GEMDOS':
        mint = first in MINT
        return mint if group == 'mint' else not mint
    if r['api'] == 'XBIOS':
        falcon = first.startswith('Falcon')
        return falcon if group == 'falcon' else not falcon
    return True


def _num_key(r):
    ns = []
    for x in r['number'].split(','):
        try:
            ns.append(int(x.strip(), 0))
        except ValueError:
            ns.append(1 << 30)
    return (ns, r['name'])


def _ci(d, name):
    """a binding whose name differs in case alone (tos.hyp's locksnd, the header's Locksnd)"""
    low = name.lower()
    for k, v in d.items():
        if k.lower() == low:
            return v
    return None


def calls(api, group=None):
    d = declarations()
    rows = [r for r in _rows() if r['api'] == api and r['state'] != 'dropped' and (not group or _group(r, group))]
    rows.sort(key=_num_key)
    hexnum = api in ('GEMDOS', 'LINEA')
    out = ['| No. | Call | C binding | Header | From | GemX |', '|---|---|---|---|---|---|']
    for r in rows:
        name = r['name']
        alias = hypcover.ALIASES.get(name, name)
        n = hypcover._num(r['number'])
        b = d.get(alias) or d.get('mt_' + alias) or _ci(d, alias)
        if api == 'LINEA' and n is not None:        # MiNTLib's names: linea0 .. lineaf
            b = d.get('linea%x' % (n & 0xf)) or b
        num = ('0x%02X' % n if hexnum and n is not None and n >= 0 else r['number']) if n is not None else r['number']
        if r['state'] == 'yes':
            st = 'yes'
        else:
            st = 'native only' if r.get('native') == 'yes' else ('GEM68 only' if r.get('trap') == 'yes' else 'no')
        out.append('| %s | **%s** | %s | %s | %s | %s |' % (
            md(num), md(name), md(code(b[0])) if b else '', md('`<%s>`' % os.path.basename(b[1])) if b else '',
            md(r['present'] or '-'), st))
    page = dict((p[0], p[1]) for p in hypcover.PAGES).get(api, 'linea_main.html')
    head = '%d calls; tos.hyp\'s own description of each: [%s](%s%s).' % (len(rows), page, HYP, page)
    return head + '\n\n' + '\n'.join(out) + '\n'


def dropped(api):
    rows = [r for r in _rows() if r['api'] == api and r['state'] == 'dropped']
    if not rows:
        return 'None: GemX has every %s call tos.hyp lists.\n' % api
    by = {}
    for r in sorted(rows, key=_num_key):
        k = r['present'].split(',')[0].split(';')[0].strip() or '(a driver\'s escape)'
        by.setdefault(k, []).append(r['name'])
    out = ['| From | Calls left out |', '|---|---|']
    for k in sorted(by, key=str.lower):
        out.append('| %s | %s |' % (md(k), md(', '.join(by[k]))))
    return '%d calls left out:\n\n' % len(rows) + '\n'.join(out) + '\n'


def extensions(header):
    """what a header declares that tos.hyp's lists have not, in the header's order"""
    known = {r['name'] for r in _rows()} | {hypcover.ALIASES.get(r['name'], r['name']) for r in _rows()}
    d = declarations()
    items = [(n, v) for n, v in d.items() if v[1] == header and n not in known and
             not (n.startswith('mt_') and n[3:] in known)]
    if not items:
        return 'Nothing beyond tos.hyp\'s lists.\n'
    out = ['| Name | C binding | What |', '|---|---|---|']
    for n, (b, h, c) in items:
        out.append('| **%s** | %s | %s |' % (md(n), md(code(b)), md(c)))
    return '%d declarations in `%s`:\n\n' % (len(items), header) + '\n'.join(out) + '\n'


def summary():
    rows = _rows()
    out = ['| Family | In GemX | Left out | Native | GEM68 |', '|---|---|---|---|---|']
    for api in ('GEMDOS', 'BIOS', 'XBIOS', 'LINEA', 'AES', 'VDI'):
        rs = [r for r in rows if r['api'] == api]
        have = [r for r in rs if r['state'] != 'dropped']
        out.append('| %s | %d | %d | %d | %d |' % (
            'Line-A' if api == 'LINEA' else api, len(have), len(rs) - len(have),
            sum(1 for r in have if r.get('native') == 'yes'), sum(1 for r in have if r.get('trap') == 'yes')))
    return '\n'.join(out) + '\n'


# ---- the build tools -------------------------------------------------------------------------------------------

def _header(path):
    """a tool's leading comments and docstring, as lines without the comment marks (no SPDX line)"""
    lines = open(path, encoding='utf-8', errors='replace').read().split('\n')
    if lines and lines[0].startswith('#!'):
        lines = lines[1:]
    out, i = [], 0
    while i < len(lines) and lines[i].startswith('#'):
        out.append(lines[i][2:] if lines[i].startswith('# ') else lines[i][1:])
        i += 1
    while i < len(lines) and not lines[i].strip():
        i += 1
    if i < len(lines) and lines[i].lstrip().startswith(('"""', "'''")):
        q = lines[i].lstrip()[:3]
        first = lines[i].lstrip()[3:]
        if q in first:
            out.append(first.split(q)[0])
        else:
            out.append(first)
            for ln in lines[i + 1:]:
                if q in ln:
                    out.append(ln.split(q)[0])
                    break
                out.append(ln)
    out = [ln.rstrip() for ln in out if 'SPDX-License-Identifier' not in ln]
    while out and not out[0].strip():
        out.pop(0)
    return out


USAGE = re.compile(r'^(py |<the venv|msgfmt |mkrsc\.py |import |\S+\.py [A-Z\[])')


def _what(h):
    """the first paragraph, without the tool's name in front"""
    para = []
    for k, ln in enumerate(h):
        if not ln.strip() or (USAGE.match(ln.strip()) and not (k == 0 and ' -- ' in ln)):
            break
        para.append(ln.strip())
    t = ' '.join(para)
    t = re.sub(r'^(?:GemX\s*--\s*)?[\w.-]+\.py(?:\s+[A-Z0-9_. \[\]|-]*?)?\s+--?\s+', '', t)
    t = re.sub(r'^GemX\s*--\s*', '', t)
    return t, len(para)


def _short(t, n=170):
    return t if len(t) <= n else t[:n].rsplit(' ', 1)[0] + ' ...'


def tools():
    d = os.path.join(REPO, 'tools')
    names = sorted(f for f in os.listdir(d) if f.endswith('.py'))
    out = ['| Tool | What it does |', '|---|---|']
    info = []
    for f in names:
        h = _header(os.path.join(d, f))
        what, k = _what(h)
        usage, desc, para = [], [], []
        for ln in h[k:]:
            s = ln.strip()
            if USAGE.match(s) or (usage and ln.startswith('      ') and s and not para and not desc):
                usage.append(s if USAGE.match(s) else '    ' + s)
                continue
            if not s:
                if para:
                    desc.append(' '.join(para))
                    para = []
                continue
            para.append(s)
        if para:
            desc.append(' '.join(para))
        info.append((f, what, usage, desc))
        out.append('| [%s](#%s) | %s |' % (f, re.sub(r'[^a-z0-9]+', '-', f.lower()).strip('-'), md(_short(what))))
    out.append('')
    for f, what, usage, desc in info:
        out += ['### %s' % f, '']
        if what:
            out += [what[0].upper() + what[1:] + ('' if what.endswith(('.', ':')) else '.'), '']
        if usage:
            out += ['```text'] + usage + ['```', '']
        if desc and not desc[0].endswith(':'):
            # (a Markdown link a header shows as an example stays text)
            out += [re.sub(r'(\[[^\]]*\]\([^)]*\))', r'`\1`', desc[0]), '']
    return '\n'.join(out) + '\n'


# ---- the gates ------------------------------------------------------------------------------------------------

def gates():
    import gates as g
    d = os.path.join(REPO, 'tests', 'qemu')
    sets = {'quick': g.QUICK, 'kernel': g.KERNEL.split(), 'GUI': g.GUI.split(), 'GTK': g.GTK.split(),
            'apps': g.APPS.split(), 'web': g.WEB.split()}
    trig = {}
    for path, which in g.AREAS:
        if which in ('', g.FULL):
            continue
        for gate in which.split():
            trig.setdefault(gate, []).append(path)
    out = ['%d gates, in the full regression\'s order (`py -I tools\\gates.py --full`). The quick set, run before '
           'every push, is %s. A change to %s runs every gate.' % (
               len(g.ALL), ', '.join('`%s`' % q for q in g.QUICK),
               ', '.join('`%s`' % p for p, w in g.AREAS if w == g.FULL)), '',
           '| Gate | What it checks | Disk | Sets | Run when these change |', '|---|---|---|---|---|']
    for gate in g.ALL:
        p = os.path.join(d, gate + '.py')
        what = ''
        if os.path.exists(p):
            h = _header(p)
            text = ' '.join(ln.strip() for ln in h[:12])
            text = text.split('  py -I')[0]
            m = re.match(r'^\S+\.py\s*-\s*gate \w+(?:\s*\([^)]*\))?:\s*(.*)$', text)
            what = m.group(1) if m else re.sub(r'^\S+\.py\s*-\s*', '', text)
            what = re.split(r'(?<=[a-z\)])\s+py -I', what)[0]
            what = re.split(r'(?<=\.)\s', what)[0] if len(what) > 220 else what
        disk = g.DISK.get(gate, 'base0')
        member = [k for k, v in sets.items() if gate in v]
        paths = list(dict.fromkeys(trig.get(gate, [])))
        out.append('| **%s** | %s | %s | %s | %s |' % (gate, md(what), md(disk), md(', '.join(member)),
                                                     md(', '.join('`%s`' % t for t in paths))))
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__ if __doc__ else 'mkref: WHAT [ARGS]')
    print(globals()[sys.argv[1]](*sys.argv[2:]))
