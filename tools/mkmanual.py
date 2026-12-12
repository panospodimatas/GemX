# mkmanual.py - GemX's books from their Markdown chapters: the User's Manual, the Programmer's and Developer's Manual
# and the Reference
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkmanual.py [user|developer|reference|all] [--artifact DIR]
#       doc/user/NN-*.md -> doc/user.html, doc/developer/NN-*.md -> doc/developer.html, doc/reference/NN-*.md ->
#       doc/reference.html (default: all);
#       --artifact DIR also writes each page into DIR, for publishing (the same page)
#   py -I tools\mkmanual.py check [NAME...]
#       compile every example of the books (or those NAMEs) for GemX with tools/pkg.py's compilers, against
#       the sysroot and the built headers in D:\claudelocal\gemx\out\gemx; objects in obj\manual
#
# A chapter is one Markdown file; its first line "# Title" is the chapter's title, numbered by the book.  The
# Markdown is a small, fixed subset (no raw HTML), so that the books read the same as text and as a page:
#   # ## ### headings          paragraphs            - and 1. lists (one level; a two-space indent continues)
#   ``` fenced code ```        > a note              | tables | with a |---| line under the header
#   `code`  **bold**  *italic*  [text](url)  [text](#anchor)   -- anchors are the headings' slugs (see slug())
# Generated parts: a line "<!-- mkref: WHAT ARGS -->" is replaced by tools/mkref.py's WHAT(ARGS) (the reference's
# tables of calls, tools, gates ...).
# An example: a fence "```c example NAME [lib ...]" (or c++) is a whole program; check compiles and links it with
# -lNAME for each lib (tos, aes, vdi, gem, cflib, windom ...).  "```c fragment NAME [lib ...]" is compiled only
# (-c).  Other fences are shown and not compiled.
import html, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
DOC = os.path.join(REPO, 'doc')
BOOKS = {
    'user': ('GemX User\'s Manual',
             'Using GemX: installing it, the Desktop, the applications, settings, files and disks, Atari programs.'),
    'developer': ('GemX Programmer\'s and Developer\'s Manual',
                  'Writing programs for GemX, and working on GemX itself.'),
    'reference': ('GemX Reference',
                  'Every call, library, file, setting, tool and gate of GemX, in tables.'),
}


def die(msg):
    sys.exit('mkmanual: ' + msg)


def chapters(book):
    d = os.path.join(DOC, book)
    if not os.path.isdir(d):
        die('no folder ' + d)
    return [os.path.join(d, f) for f in sorted(os.listdir(d)) if re.match(r'^\d\d-.*\.md$', f)]


def slug(text):
    """a heading's anchor: lower case, letters and digits, the rest one hyphen"""
    return re.sub(r'[^a-z0-9]+', '-', re.sub(r'<[^>]+>|`', '', text).lower()).strip('-')


# ---- the Markdown subset -------------------------------------------------------------------------------------

def inline(t):
    """`code`, **bold**, *italic*, [text](url) -- code spans first, untouched by the rest"""
    out, pos = [], 0
    for m in re.finditer(r'(`+)(.+?)\1', t):
        out.append(_inline_text(t[pos:m.start()]))
        out.append('<code>%s</code>' % html.escape(m.group(2).strip() if m.group(1) == '``' else m.group(2)))
        pos = m.end()
    out.append(_inline_text(t[pos:]))
    return ''.join(out)


def _inline_text(t):
    t = html.escape(t, quote=False)
    t = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', t)
    t = re.sub(r'(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])', r'<i>\1</i>', t)
    t = re.sub(r'\[([^\]]+)\]\(([^)\s]+)\)', lambda m: '<a href="%s">%s</a>' % (m.group(2).replace('"', '%22'),
                                                                            m.group(1)), t)
    return t


def cells(line):
    line = line.strip()
    if line.startswith('|'):
        line = line[1:]
    if line.endswith('|') and not line.endswith('\\|'):
        line = line[:-1]
    parts, cur, code = [], '', False
    for ch in line:                         # a | inside `code` is not a column
        if ch == '`':
            code = not code
        if ch == '|' and not code:
            parts.append(cur)
            cur = ''
        else:
            cur += ch
    parts.append(cur)
    return [p.strip().replace('\\|', '|') for p in parts]


def render(md, headings, chap):
    """Markdown -> HTML; headings gets (level, number, text, anchor) for the contents"""
    lines = md.split('\n')
    out, i, para = [], 0, []
    counter = [chap, 0, 0]

    def flush():
        if para:
            out.append('<p>%s</p>' % inline(' '.join(para)))
            para.clear()
    while i < len(lines):
        ln = lines[i]
        s = ln.strip()
        if s.startswith('```'):
            flush()
            info = s[3:].strip().split()
            j = i + 1
            body = []
            while j < len(lines) and not lines[j].strip().startswith('```'):
                body.append(lines[j])
                j += 1
            lang = info[0] if info else ''
            tag = ''
            if len(info) > 2 and info[1] in ('example', 'fragment'):
                tag = '<span class="ex">%s %s</span>' % (info[1], html.escape(info[2]))
            out.append('<pre class="code %s">%s<code>%s</code></pre>' % (html.escape(lang), tag,
                                                                         html.escape('\n'.join(body))))
            i = j + 1
            continue
        m = re.match(r'^(#{1,4})\s+(.*)$', s)
        if m:
            flush()
            lvl = len(m.group(1))
            text = m.group(2)
            if lvl == 1:
                num = '%d' % chap
                a = slug(text)
            elif lvl == 2:
                counter[1] += 1
                counter[2] = 0
                num = '%d.%d' % (chap, counter[1])
                a = slug(text)
            elif lvl == 3:
                counter[2] += 1
                num = '%d.%d.%d' % (chap, counter[1], counter[2])
                a = slug(text)
            else:
                num, a = '', slug(text)
            # a slug the book has already: the first keeps it (links go there), the others get -2, -3 ...
            SEEN[a] = SEEN.get(a, 0) + 1
            if SEEN[a] > 1:
                a = '%s-%d' % (a, SEEN[a])
            headings.append((lvl, num, text, a))
            out.append('<h%d id="%s">%s%s</h%d>' % (lvl, a, ('<span class="n">%s</span> ' % num) if num else '',
                                                   inline(text), lvl))
            i += 1
            continue
        if s.startswith('<!--') and s.endswith('-->'):
            flush()
            i += 1
            continue
        if s.startswith('|') and i + 1 < len(lines) and re.match(r'^\s*\|?\s*:?-{3,}', lines[i + 1]):
            flush()
            head = cells(s)
            rows = []
            j = i + 2
            while j < len(lines) and lines[j].strip().startswith('|'):
                rows.append(cells(lines[j]))
                j += 1
            t = ['<div class="scroll"><table><thead><tr>%s</tr></thead><tbody>' %
                 ''.join('<th>%s</th>' % inline(c) for c in head)]
            for r in rows:
                t.append('<tr>%s</tr>' % ''.join('<td>%s</td>' % inline(c) for c in r))
            t.append('</tbody></table></div>')
            out.append(''.join(t))
            i = j
            continue
        if re.match(r'^(-|\*|\d+\.)\s+', s):
            flush()
            ordered = bool(re.match(r'^\d+\.', s))
            items = []
            j = i
            while j < len(lines):
                l2 = lines[j]
                m2 = re.match(r'^(-|\*|\d+\.)\s+(.*)$', l2.strip()) if not l2.startswith('  ') else None
                if m2 and (bool(re.match(r'^\d+\.', l2.strip())) == ordered):
                    items.append([m2.group(2)])
                    j += 1
                elif l2.startswith('  ') and l2.strip() and items:
                    items[-1].append(l2.strip())
                    j += 1
                else:
                    break
            tg = 'ol' if ordered else 'ul'
            out.append('<%s>%s</%s>' % (tg, ''.join('<li>%s</li>' % inline(' '.join(it)) for it in items), tg))
            i = j
            continue
        if s.startswith('>'):
            flush()
            q = []
            while i < len(lines) and lines[i].strip().startswith('>'):
                q.append(lines[i].strip()[1:].strip())
                i += 1
            out.append('<div class="note">%s</div>' % ''.join('<p>%s</p>' % inline(p) for p in
                                                              ' \n'.join(q).split(' \n \n') if p))
            continue
        if not s:
            flush()
        else:
            para.append(s)
        i += 1
    flush()
    return '\n'.join(out)


def expand(md):
    """<!-- mkref: WHAT ARGS --> lines -> tools/mkref.py's Markdown"""
    if 'mkref:' not in md:
        return md
    sys.path.insert(0, HERE)
    import mkref
    return re.sub(r'^<!--\s*mkref:\s*(\w+)(.*?)-->\s*$',
                  lambda m: getattr(mkref, m.group(1))(*m.group(2).split()), md, flags=re.M)


# ---- the page ----------------------------------------------------------------------------------------------

def head_rev():
    try:
        r = subprocess.run(['git', '-C', REPO, 'log', '-1', '--format=%h %cs'], capture_output=True, text=True)
        return r.stdout.strip()
    except OSError:
        return ''


SEEN = {}


def build(book, artifact=None):
    title, lede = BOOKS[book]
    SEEN.clear()
    body, toc = [], []
    for n, path in enumerate(chapters(book), 1):
        md = expand(open(path, encoding='utf-8').read())
        hs = []
        body.append('<section class="chapter">%s</section>' % render(md, hs, n))
        toc.extend(hs)
    nav = ['<nav class="toc"><p class="eyebrow">Contents</p><ol>']
    for lvl, num, text, a in toc:
        if lvl == 1:
            nav.append('<li class="c"><a href="#%s"><span class="n">%s</span> %s</a></li>' % (a, num, inline(text)))
        elif lvl == 2:
            nav.append('<li class="s"><a href="#%s"><span class="n">%s</span> %s</a></li>' % (a, num, inline(text)))
    nav.append('</ol></nav>')
    rev = head_rev()
    page = ['<!DOCTYPE html>', '<html lang="en"><head><meta charset="utf-8">',
            '<meta name="viewport" content="width=device-width, initial-scale=1">',
            '<meta name="claude:viewport-fit-sides" content="cover">',
            '<title>%s</title>' % html.escape(title), STYLE, '</head><body>',
            '<header class="top"><p class="eyebrow">GemX &middot; generated by tools/mkmanual.py%s</p>'
            '<h1 class="book">%s</h1><p class="lede">%s</p></header>' %
            ((' from ' + html.escape(rev)) if rev else '', html.escape(title), html.escape(lede)),
            '<div class="wrap">', ''.join(nav), '<main>', '\n'.join(body), '</main></div></body></html>']
    text = '\n'.join(page) + '\n'
    out = os.path.join(DOC, book + '.html')
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    print('mkmanual: %s (%d chapters, %d KB)' % (out, len(chapters(book)), len(text) // 1024))
    if artifact:
        os.makedirs(artifact, exist_ok=True)
        a = os.path.join(artifact, book + '.html')
        with open(a, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        print('mkmanual: ' + a)


STYLE = '''<style>
:root{--bg:#f6f5f1;--fg:#1d1c19;--mute:#6b675e;--line:#dcd8cd;--card:#fff;--code:#efede6;--accent:#2b4f8c;--note:#eef2f9}
@media (prefers-color-scheme:dark){:root:not([data-theme="light"]){--bg:#17171a;--fg:#ecebe6;--mute:#a19d93;--line:#34343a;--card:#202024;--code:#232328;--accent:#8fb0ec;--note:#1f2633;color-scheme:dark}}
:root[data-theme="dark"]{--bg:#17171a;--fg:#ecebe6;--mute:#a19d93;--line:#34343a;--card:#202024;--code:#232328;--accent:#8fb0ec;--note:#1f2633;color-scheme:dark}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.6 system-ui,sans-serif}
.top{max-width:1240px;margin:0 auto;padding:32px max(16px,env(safe-area-inset-right,0px)) 8px max(16px,env(safe-area-inset-left,0px))}
.eyebrow{color:var(--mute);text-transform:uppercase;letter-spacing:.08em;font-size:12px;margin:0}
h1.book{margin:.2em 0 .2em;font-size:32px;text-wrap:balance}.lede{color:var(--mute);margin:0 0 8px}
.wrap{max-width:1240px;margin:0 auto;display:grid;grid-template-columns:280px minmax(0,1fr);gap:40px;padding:0 max(16px,env(safe-area-inset-right,0px)) 80px max(16px,env(safe-area-inset-left,0px))}
.toc{position:sticky;top:0;align-self:start;max-height:100vh;overflow:auto;padding:16px 0;font-size:14px}
.toc ol{list-style:none;margin:8px 0 0;padding:0}.toc li{margin:2px 0}.toc li.s{padding-left:22px;font-size:13px}
.toc li.c{margin-top:10px;font-weight:600}.toc a{color:var(--fg);text-decoration:none}.toc a:hover{color:var(--accent)}
.n{color:var(--mute);font-variant-numeric:tabular-nums;font-weight:400}
main{min-width:0;max-width:860px}
section.chapter{border-top:1px solid var(--line);padding-top:8px;margin-top:24px}
h1{font-size:28px;margin:.6em 0 .4em;text-wrap:balance}h2{font-size:21px;margin:1.8em 0 .4em}h3{font-size:17px;margin:1.4em 0 .3em}h4{font-size:15px;margin:1.2em 0 .2em}
p,li{max-width:76ch}a{color:var(--accent)}
code{font:13.5px/1.5 ui-monospace,SFMono-Regular,Consolas,monospace;background:var(--code);padding:1px 4px;border-radius:4px}
pre.code{background:var(--code);border:1px solid var(--line);border-radius:8px;padding:12px 14px;overflow-x:auto;position:relative}
pre.code code{background:none;padding:0;font-size:13px}
pre .ex{position:absolute;top:6px;right:10px;color:var(--mute);font:11px system-ui,sans-serif;text-transform:uppercase;letter-spacing:.06em}
.note{background:var(--note);border-left:3px solid var(--accent);border-radius:4px;padding:2px 14px;margin:1em 0}
.scroll{overflow-x:auto;border:1px solid var(--line);border-radius:8px;background:var(--card);margin:1em 0}
table{border-collapse:collapse;width:100%;font-size:14px}th,td{text-align:left;vertical-align:top;padding:6px 10px;border-bottom:1px solid var(--line)}
th{color:var(--mute);font-weight:600;white-space:nowrap}tr:last-child td{border-bottom:0}td code{white-space:nowrap}
@media (max-width:820px){.wrap{grid-template-columns:1fr}.toc{position:static;max-height:none;border-bottom:1px solid var(--line)}}
</style>'''


# ---- check: every example compiled ---------------------------------------------------------------------------

def examples(names=()):
    out = []
    for book in BOOKS:
        if not os.path.isdir(os.path.join(DOC, book)):
            continue
        for path in chapters(book):
            lines = expand(open(path, encoding='utf-8').read()).split('\n')
            i = 0
            while i < len(lines):
                s = lines[i].strip()
                info = s[3:].split() if s.startswith('```') else []
                j = i + 1
                if s.startswith('```'):
                    while j < len(lines) and not lines[j].strip().startswith('```'):
                        j += 1
                if len(info) > 2 and info[1] in ('example', 'fragment') and info[0] in ('c', 'c++', 'cpp'):
                    if not names or info[2] in names:
                        out.append((path, info[0], info[1], info[2], info[3:], '\n'.join(lines[i + 1:j]) + '\n'))
                i = j + 1 if s.startswith('```') else i + 1
    return out


def check(names):
    sys.path.insert(0, HERE)
    import arch, pkg, shutil, sysroot
    env = pkg.tool_env()
    gx = os.path.join(arch.OUT, 'gemx')
    si = os.path.join(sysroot.SYSROOT, 'usr', 'include')
    # the headers from the tree first (the build's out folders are rebuilt in place by other work), then what
    # only an install has (the GEM libraries' and AESXCL's SDK headers)
    inc = [os.path.join(REPO, 'lib', 'tos', 'include')] + \
        [os.path.join(REPO, 'gem', 'lib', d) for d in ('aes', 'vdi', 'theme', 'sys', 'gemlib')] + \
        [os.path.join(REPO, 'lib', 'pim')] + [os.path.join(si, s) for s in ('cairo', 'freetype2')] + \
        [os.path.join(gx, 'gem', 'include'), os.path.join(gx, 'aesxcl', 'include'),
         os.path.join(gx, 'aesxcl', 'include', 'aesxcl')]
    libdirs = [os.path.join(gx, 'tos'), os.path.join(gx, 'gem'), os.path.join(gx, 'aesxcl', 'lib'),
               os.path.join(gx, 'pim', 'lib')]
    obj = os.path.join(arch.OBJ, 'manual')
    os.makedirs(obj, exist_ok=True)
    bad = 0
    exs = examples(names)
    for path, lang, kind, name, libs, src in exs:
        cxx = lang != 'c'
        f = os.path.join(obj, name + ('.cpp' if cxx else '.c'))
        with open(f, 'w', encoding='utf-8', newline='\n') as fh:
            fh.write(src)
        cmd = env['CXX' if cxx else 'CC'].split() + env['CXXFLAGS' if cxx else 'CFLAGS'].split() + \
            (['-std=c++17', '-fdeclspec'] if cxx else ['-std=gnu11']) + ['-D_GNU_SOURCE', '-D__GEMX__', '-Wall', '-Wextra',
             '-Wno-unused-parameter'] + ['-I' + d for d in inc if os.path.isdir(d)]
        have = all(any(os.path.exists(os.path.join(d, 'lib%s.so' % l)) for d in libdirs) for l in libs)
        if kind == 'fragment' or not have:     # (a library not built here now: compiled, not linked)
            cmd += ['-c', f, '-o', os.path.join(obj, name + '.o')]
        else:
            cmd += env['LDFLAGS'].split() + [f, '-o', os.path.join(obj, name)] + \
                ['-L' + d for d in libdirs if os.path.isdir(d)] + ['-l' + l for l in libs] + \
                ['-Wl,--allow-shlib-undefined']
        exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
        r = subprocess.run([exe] + cmd[1:], env=env, capture_output=True, text=True)
        rel = os.path.relpath(path, REPO).replace('\\', '/')
        if r.returncode or r.stderr.strip():
            bad += r.returncode != 0
            print('mkmanual: %s %s (%s): %s\n%s' % ('FAIL' if r.returncode else 'warn', name, rel,
                                                  ' '.join(libs), (r.stderr or '')[-3000:]))
        else:
            print('mkmanual: ok   %s (%s)' % (name, rel))
    print('mkmanual: %d examples, %d failed' % (len(exs), bad))
    return bad == 0


def main(argv):
    if argv and argv[0] == 'check':
        sys.exit(0 if check(argv[1:]) else 1)
    art = None
    if '--artifact' in argv:
        k = argv.index('--artifact')
        art = argv[k + 1]
        argv = argv[:k] + argv[k + 2:]
    what = argv[0] if argv else 'all'
    for b in (BOOKS if what == 'all' else [what]):
        if b not in BOOKS:
            die('no book ' + b)
        if os.path.isdir(os.path.join(DOC, b)):
            build(b, art)


if __name__ == '__main__':
    main(sys.argv[1:])
