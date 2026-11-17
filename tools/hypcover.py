# hypcover.py - Gem-X against tos.hyp, "The documentation for TOS" (https://freemint.github.io/tos.hyp/en/)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\hypcover.py fetch      tos.hyp's function lists -> tools/toshyp.csv (its snapshot, in git)
#   py -I tools\hypcover.py [report]   tools/toshyp.csv against Gem-X's headers -> doc/tos-hyp-coverage.html,
#                                      and a summary here; exit 1 when a function to have is missing
#
# Every function of tos.hyp's lists -- GEMDOS, BIOS, XBIOS, AES, VDI -- and Line-A's sixteen.  What Gem-X has
# (the user's rule, 2026-11-17): every one, natively (libtos, libaes, libvdi, libgem: the headers below) and for
# GEM68's Atari programs, but the calls of hardware and third-party extensions an Atari ST, STE, TT or Falcon
# does not have -- those are dropped (DROP below: their "present in" column).
import csv, html, os, re, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
CSV = os.path.join(HERE, 'toshyp.csv')
DOC = os.path.join(REPO, 'doc', 'tos-hyp-coverage.html')
BASE = 'https://freemint.github.io/tos.hyp/en/'
PAGES = (('GEMDOS', 'gemdos_functions.html', 2), ('BIOS', 'bios_functions.html', 2),
         ('XBIOS', 'xbios_functions.html', 2), ('AES', 'aes_functions.html', 2), ('VDI', 'vdi_functions.html', 1))
LINEA = ['linea_init', 'linea_putpixel', 'linea_getpixel', 'linea_line', 'linea_hline', 'linea_fillrect',
         'linea_fillpoly', 'linea_bitblt', 'linea_textblt', 'linea_showmouse', 'linea_hidemouse', 'linea_transform',
         'linea_undrawsprite', 'linea_drawsprite', 'linea_copyraster', 'linea_seedfill']
HEADERS = ['lib/tos/include/osbind.h', 'lib/tos/include/mintbind.h', 'lib/tos/include/linea.h', 'gem/lib/aes/aes.h',
           'gem/lib/vdi/vdi.h', 'gem/lib/gemlib/gem.h']

# dropped: hardware and third-party extensions no Atari of Atari's had ("present in" starts with one of these)
DROP = {
    'GEMDOS': ['Atari Network Service', "C'Task", 'Dir_Lwr', 'MIDI_COM', 'MultiGEM', 'NAP', 'PAMs', 'PowerDOS',
               'STEmulator', 'SysMon', 'TekBios'],
    'BIOS': ['?', 'DOLMEN', 'Drive B Simulator', 'Lantech', 'PC GEMDOS', 'ST-Computer', 'Videotext', 'xVT52'],
    'XBIOS': ['CENTScreen', 'Cookie Jar Manager', 'Crazy-Dots', 'ct60', 'Hatari', 'Janus', 'Manhatten', 'MATRIX',
              'MetaDOS', 'Milan', 'OverScan', 'PCI-BIOS', 'SAM', 'SWE', 'Trapper', 'xVT52'],
    'AES': [],
    'VDI': ['', 'Driver from Thierry Rodolfo'],     # (''): the tablet's, plotter's and film recorder's escapes
}


# a C name Gem-X gives a call under another: POSIX has shutdown (socket's), so XaAES's is xa_shutdown
ALIASES = {'shutdown': 'xa_shutdown'}


def fetch():
    out = []
    for api, page, ncol in PAGES:
        t = urllib.request.urlopen(BASE + page, timeout=60).read().decode('utf-8', 'replace')
        for tr in re.findall(r'<tr[^>]*>(.*?)</tr>', t, re.S | re.I):
            c = [html.unescape(re.sub(r'<[^>]+>', '', x)).replace('\xa0', ' ').strip()
                 for x in re.findall(r'<t[dh][^>]*>(.*?)</t[dh]>', tr, re.S | re.I)]
            if len(c) <= ncol or not re.match(r'^-?\d', c[0]):
                continue
            present = ' '.join(x for x in c[ncol + 1:] if x)
            for n in re.split(r'[,/ ]+', c[ncol]):
                if re.match(r'^[A-Za-z_]\w+$', n) and n not in ('reserved', 'unknown', 'same', 'as'):
                    out.append((api, c[0], n, present, page))
    for i, n in enumerate(LINEA):
        out.append(('LINEA', '0xA00%X' % i, n, 'TOS', 'linea_main.html'))
    seen = set()
    with open(CSV, 'w', newline='', encoding='utf-8') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['api', 'number', 'name', 'present', 'page'])
        for r in out:
            if (r[0], r[2]) not in seen:
                seen.add((r[0], r[2]))
                w.writerow(r)
    print('hypcover: %d functions in %s' % (len(seen), CSV))


def declared():
    have = set()
    for h in HEADERS:
        p = os.path.join(REPO, *h.split('/'))
        if os.path.exists(p):
            t = re.sub(r'/\*.*?\*/', '', open(p, encoding='utf-8', errors='replace').read(), flags=re.S)
            have.update(re.findall(r'\b(\w+)\s*\(', t))
    return have


def _src(*parts):
    p = os.path.join(REPO, *parts)
    return re.sub(r'/\*.*?\*/', '', open(p, encoding='utf-8', errors='replace').read(), flags=re.S) \
        if os.path.exists(p) else ''


def _cases(text):
    """the numbers of a C text's case labels"""
    out = set()
    for m in re.finditer(r'\bcase\s+(-?0x[0-9A-Fa-f]+|-?\d+)\s*:', text):
        out.add(int(m.group(1), 0))
    return out


def _split(text, marker):
    i = text.find(marker)
    return (text, '') if i < 0 else (text[:i], text[i:])


def implemented():
    """what answers each call: 'native' -- libtos's dispatchers (GEMDOS, BIOS, XBIOS) and the C functions
    defined in libaes, libvdi, libgem, libtos (AES, VDI, Line-A); 'trap' -- GEM68's TRAP #1, #13 and #14
    (gem/gem68), and the AES's and VDI's opcode dispatchers (aes(), vdi(): GEM68's and the binding arrays')"""
    tos = os.path.join(REPO, 'lib', 'tos')
    g = ''.join(_src('lib', 'tos', f) for f in sorted(os.listdir(tos)) if f.endswith('.c') and f != 'bios.c')
    gemdos = {n for n in _cases(g) if n >= 0}
    bios, xbios = _split(_split(_src('lib', 'tos', 'bios.c'), 'long tos_bios(')[1], 'long tos_xbios(')
    bx, xx = _split(_src('lib', 'tos', 'xbiosx.c'), 'long tos_xbiosx(')
    bios += _split(bx, 'long tos_biosx(')[1]
    xbios += xx
    g68b, g68x = _split(_src('gem', 'gem68', 'bios.c'), 'uint32_t xbios68(')
    defined = set()
    for d in ('gem/lib/aes', 'gem/lib/vdi', 'gem/lib/gemlib', 'lib/tos'):
        dd = os.path.join(REPO, *d.split('/'))
        for f in os.listdir(dd):
            if f.endswith('.c'):
                defined.update(re.findall(r'^[A-Za-z_][\w \t\*]*?\b(\w+)\s*\([^;{]*\)\s*\{', _src(d, f), re.M))
                # functions a macro makes: SETCOLOR(vst_fg_color, 200, 0) and the like
                defined.update(re.findall(r'\b[A-Z][A-Z0-9_]*\((\w+),\s*-?\d', _src(d, f)))
    aes_ops = _cases(_split(_src('gem', 'lib', 'aes', 'aes.c'), 'long aes(AESPB')[1]) | \
        _cases(_split(_src('gem', 'lib', 'aes', 'aesx.c'), 'void aesx(AESPB')[1])
    vdi_ops = _cases(_split(_src('gem', 'lib', 'vdi', 'vdi.c'), 'void vdi(VDIPB')[1]) | \
        _cases(_split(_split(_src('gem', 'lib', 'vdi', 'vdix.c'), 'void vdix(struct ws')[1], '/* ---- the C bindings')[0]) | \
        {n for n in range(190, 256)} & _cases(_split(_src('gem', 'lib', 'vdi', 'vdix.c'), 'static void font_call(')[1])
    linea68 = {0} | _cases(_src('gem', 'gem68', 'linea68.c'))
    # GEM68's beyond its own switch: mint68.c's table of plain calls and its cases, its XBIOS and DSP
    m68 = _src('gem', 'gem68', 'mint68.c')
    g68_gemdos = {int(x, 16) for x in re.findall(r'\{\s*(0x[0-9A-Fa-f]+),\s*"[wlns]*"\s*\}', m68)} | \
        _cases(_split(_split(m68, 'uint32_t mint68(uint32_t sp')[1], 'uint32_t xbiosx68(')[0])
    g68_xbios = _cases(_split(_split(m68, 'uint32_t xbiosx68(')[1], 'uint32_t dsp68(')[0])
    if 'dsp68(sp)' in _src('gem', 'gem68', 'bios.c'):
        g68_xbios |= set(range(96, 128))
    aes68_ops = _cases(_split(_src('gem', 'gem68', 'aes68.c'), 'void aes68(uint32_t pb)')[1])
    return {
        'native': {'GEMDOS': gemdos, 'BIOS': _cases(bios), 'XBIOS': _cases(xbios), 'defined': defined},
        'linea68': {n & 0xf for n in linea68 if (n & 0xfff0) in (0, 0xa000)},
        'trap': {'GEMDOS': _cases(_src('gem', 'gem68', 'gemdos.c')) | g68_gemdos, 'BIOS': _cases(g68b),
                 'XBIOS': _cases(g68x) | g68_xbios, 'AES': aes_ops | {o for o in aes68_ops if o >= 0x7100},
                 'VDI': vdi_ops},
    }


def _num(s):
    """tos.hyp's number: '0x3D', '61', '-1,4', '0,3' -> the main opcode"""
    s = s.strip().split(',')[0].strip()
    try:
        return int(s, 0)
    except ValueError:
        return None


def state(r, imp):
    """(native, trap): each 'yes' or 'no'"""
    api, name, n = r['api'], r['name'], _num(r['number'])
    if api in ('GEMDOS', 'BIOS', 'XBIOS'):
        return ('yes' if n in imp['native'][api] else 'no', 'yes' if n in imp['trap'][api] else 'no')
    d = imp['native']['defined']
    if api == 'LINEA':                      # $A000 + i: linea0 .. lineaf (<linea.h>), GEM68's linea()
        i = (n or 0) & 0xf
        return 'yes' if 'linea%x' % i in d else 'no', 'yes' if i in imp['linea68'] else 'no'
    name = ALIASES.get(name, name)
    native = 'yes' if name in d or 'mt_' + name in d else 'no'
    if api == 'VDI' and n == -2:            # vq_gdos: TRAP #2 with D0 -2, GEM68's own answer
        return native, 'yes' if '0x5F46534D' in _src('gem', 'gem68', 'gem68.c') else 'no'
    return native, 'yes' if n in imp['trap'][api] else 'no'


def dropped(api, present):
    return any(present == d or (d and present.startswith(d)) for d in DROP.get(api, ()))


def report():
    rows = list(csv.DictReader(open(CSV, encoding='utf-8')))
    imp = implemented()
    tally = {}
    for r in rows:
        if dropped(r['api'], r['present']):
            r['state'], r['native'], r['trap'] = 'dropped', '', ''
        else:
            r['native'], r['trap'] = state(r, imp)
            r['state'] = 'yes' if r['native'] == 'yes' and r['trap'] == 'yes' else 'missing'
        t = tally.setdefault(r['api'], {'yes': 0, 'missing': 0, 'dropped': 0})
        t[r['state']] += 1
    tot = {k: sum(t[k] for t in tally.values()) for k in ('yes', 'missing', 'dropped')}
    for api, t in tally.items():
        nat = sum(1 for r in rows if r['api'] == api and r['native'] == 'yes')
        trp = sum(1 for r in rows if r['api'] == api and r['trap'] == 'yes')
        print('hypcover: %-7s %4d there, %4d missing, %4d dropped  (native %d, trap %d of %d)'
              % (api, t['yes'], t['missing'], t['dropped'], nat, trp, t['yes'] + t['missing']))
    print('hypcover: all     %4d there, %4d missing, %4d dropped' % (tot['yes'], tot['missing'], tot['dropped']))
    write_doc(rows, tally, tot)
    return tot['missing'] == 0


def write_doc(rows, tally, tot):
    e = html.escape
    out = ['<title>tos.hyp Coverage</title>', '<meta name="claude:viewport-fit-sides" content="cover">', STYLE,
           '<main><p class="eyebrow">Gem-X &middot; generated by tools/hypcover.py</p><h1>tos.hyp coverage</h1>',
           '<p class="lede">Every function in <a href="%s">The documentation for TOS</a>, and what answers it on '
           'Gem-X. <b>Native</b>: a program recompiled for Gem-X calls it by its Atari name (libtos\'s GEMDOS, BIOS '
           'and XBIOS; the C functions of libaes, libvdi, libgem, libtos). <b>Trap</b>: GEM68\'s Atari programs reach '
           'it (its TRAP #1, #13, #14; the AES\'s and VDI\'s opcode dispatchers). A function counts as there when '
           'both have it. Hardware and third-party extensions that no Atari ST, STE, TT or Falcon had are dropped.</p>'
           % BASE,
           '<div class="totals"><div><b>%d</b><span>there</span></div><div><b>%d</b><span>missing</span></div>'
           '<div><b>%d</b><span>dropped</span></div></div>' % (tot['yes'], tot['missing'], tot['dropped'])]
    for api in tally:
        t = tally[api]
        out.append('<h2>%s <small>%d there &middot; %d missing &middot; %d dropped</small></h2>'
                   % (api, t['yes'], t['missing'], t['dropped']))
        out.append('<div class="scroll"><table><thead><tr><th>No.</th><th>Function</th><th>Present in</th>'
                   '<th>Native</th><th>Trap</th><th>Gem-X</th></tr></thead><tbody>')
        for r in rows:
            if r['api'] == api:
                out.append('<tr class="%s"><td>%s</td><td><a href="%s%s">%s</a></td><td>%s</td><td>%s</td><td>%s</td>'
                           '<td>%s</td></tr>' % (r['state'], e(r['number']), BASE, e(r['page']), e(r['name']),
                                                 e(r['present']), r['native'], r['trap'], r['state']))
        out.append('</tbody></table></div>')
    out.append('</main>')
    os.makedirs(os.path.dirname(DOC), exist_ok=True)
    open(DOC, 'w', encoding='utf-8', newline='\n').write('\n'.join(out) + '\n')
    print('hypcover: %s' % DOC)


STYLE = '''<style>
:root{--bg:#f6f5f1;--fg:#1d1c19;--mute:#6b675e;--line:#dcd8cd;--card:#fff;--ok:#2f7a3b;--miss:#b3401d;--drop:#8a857a;--accent:#2b4f8c}
@media (prefers-color-scheme:dark){:root:not([data-theme="light"]){--bg:#17171a;--fg:#ecebe6;--mute:#a19d93;--line:#34343a;--card:#202024;--ok:#6cc47a;--miss:#f08a64;--drop:#8d897f;--accent:#8fb0ec;color-scheme:dark}}
:root[data-theme="dark"]{--bg:#17171a;--fg:#ecebe6;--mute:#a19d93;--line:#34343a;--card:#202024;--ok:#6cc47a;--miss:#f08a64;--drop:#8d897f;--accent:#8fb0ec;color-scheme:dark}
body{background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,sans-serif}
main{max-width:980px;margin:0 auto;padding-block:32px 64px;padding-left:max(16px,env(safe-area-inset-left,0px));padding-right:max(16px,env(safe-area-inset-right,0px))}
.eyebrow{color:var(--mute);text-transform:uppercase;letter-spacing:.08em;font-size:12px;margin:0}
h1{margin:.2em 0 .4em;font-size:30px;text-wrap:balance}h2{margin-top:2em;font-size:20px}h2 small{color:var(--mute);font-weight:400;font-size:13px;margin-left:8px}
.lede{max-width:68ch;color:var(--mute)}a{color:var(--accent)}
.totals{display:flex;flex-wrap:wrap;gap:12px;margin:20px 0}.totals div{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:10px 16px;min-width:110px}
.totals b{display:block;font-size:24px}.totals span{color:var(--mute);font-size:13px}
.scroll{overflow-x:auto;border:1px solid var(--line);border-radius:8px;background:var(--card)}
table{border-collapse:collapse;width:100%;font-size:13px}th,td{text-align:left;padding:5px 10px;border-bottom:1px solid var(--line);white-space:nowrap}
th{color:var(--mute);font-weight:600}td:first-child{font-variant-numeric:tabular-nums;color:var(--mute)}
tr.yes td:last-child{color:var(--ok)}tr.missing td:last-child{color:var(--miss);font-weight:600}tr.dropped td{color:var(--drop)}
</style>'''

if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'report'
    if what == 'fetch':
        fetch()
    else:
        sys.exit(0 if report() else 1)
