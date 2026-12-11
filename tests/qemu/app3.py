# app3.py - gate app3 (X11b2): AbiWord 3.0.8 and wv 1.2.9 (the NetBSD edition's N17b2 gate on GemX)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app3.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH:
#   - /Applications/AbiWord.axf: AbiWord.prg a link to /System/bin/abiword, its .inf and icon;
#   - abiword --version: 3.0.8; its data (.ui files, the strings in GemX's languages, the templates);
#   - conversions with no display (abiword --to): an HTML page with a heading, bold words and a table made .docx
#     (the OpenXML plugin), the .docx made .odt (OpenDocument), the .odt made text again -- the words and the
#     table's cells kept, the bold and the table through the .odt's HTML; the font the document asks for;
#   - a Word 97 file (AbiWord's own test/wp/Word97Test.doc) read through wv, as text;
#   - the .odt as PDF (Cairo);
#   - the program under GEM.PRG /X: the document as .abw opened in AbiWord's window (screenshot), words typed at its
#     end, Ctrl+S saves (read back by a conversion), Ctrl+Q ends it and GEM.PRG /X with it.
# Screenshots in out\app3.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app3')
GEM = '/System/GEM/libexec/GEM.PRG'
DIR = '/home/gate/Documents/pages'
HTML = (b'<html><body><h1>Quarterly report</h1>\n<p>GemX writes <b>bold words</b> and plain ones.</p>\n'
        b'<table border="1"><tr><td>Rent</td><td>1200</td></tr><tr><td>Food</td><td>450</td></tr></table>\n'
        b'<p>The end.</p></body></html>\n')
WORD97 = os.path.join('D:\\claudelocal', 'gemx', 'src', 'pkg', 'abiword', 'test', 'wp', 'Word97Test.doc')
TYPED = 'gemx pages 2026'
KEYS = {' ': 'spc'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app3: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def ssh_args():
    return [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'), '-o', 'StrictHostKeyChecking=accept-new',
            '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1']


def put(data, remote):
    return subprocess.run(ssh_args() + ["cat > '%s'" % remote], input=data, capture_output=True).returncode == 0


def get(remote):
    return subprocess.run(ssh_args() + ["cat '%s'" % remote], capture_output=True).stdout


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app3: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 111, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        w, h, px = base0.ppm(p)
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/AbiWord.axf; ls -l $B/AbiWord.prg; cat $B/AbiWord.inf; ls $B/RESOURCE', timeout=30)
        check('/Applications/AbiWord.axf: AbiWord.prg, its .inf and icon',
              r == 0 and '-> /System/bin/abiword' in out and 'name = AbiWord' in out and 'abiword.ico' in out, out[-300:])

        r, out = base0.ssh('abiword --version 2>&1; S=/System/share/abiword-3.0; set -- $S/ui/*.ui; echo ui $#; '
                           'set -- $S/templates/*.awt*; echo templates $#; ls $S/strings', timeout=60)
        ui = re.search(r'^ui (\d+)', out, re.M)
        tm = re.search(r'^templates (\d+)', out, re.M)
        check('abiword --version 3.0.8; its .ui files, strings and templates',
              r == 0 and '3.0.8' in out and 'el.strings' in out and 'de.strings' in out and ui and int(ui.group(1)) >= 40
              and tm and int(tm.group(1)) >= 70, out[-400:])

        base0.ssh('mkdir -p %s; rm -f %s/*' % (DIR, DIR), timeout=30)
        put(HTML, DIR + '/a.html')
        r, out = base0.ssh('cd %s; abiword --to=docx a.html && abiword --to=odt a.docx && abiword --to=txt a.odt && '
                           'abiword --to=html -o b.html a.odt; ls -l; cat a.txt' % DIR, timeout=240)
        text = ' '.join(out.split())
        check("HTML -> docx -> odt -> text: the heading, the words and the table's cells kept",
              r == 0 and all(w in text for w in ('Quarterly report', 'bold words', 'Rent', '1200', '450', 'The end.')),
              out[-600:])
        html = get(DIR + '/b.html').decode('utf-8', 'replace')
        open(os.path.join(OUT, 'b.html'), 'w', encoding='utf-8').write(html)
        check('the .odt as HTML: bold kept, a table',
              re.search(r'font-weight:\s*bold|<b>|<strong>', html) and '<table' in html, html[-400:])
        fonts = sorted(set(re.findall(r"font-family:\s*'?([^;']+)", html)))
        # since the Liberation fonts (2026-11-22) a name with a metric twin gets the twin (fontconfig's
        # 30-metric-aliases.conf), the generic families still GemX's faces (61-gemx.conf)
        r, out = base0.ssh('fc-match serif; fc-match "Times New Roman"; fc-match monospace', timeout=30)
        lines = [l for l in out.splitlines() if ': "' in l]
        check("the document's fonts GemX's (%s); serif -> Noto Sans, Times New Roman -> Liberation Serif, "
              "monospace -> Fira Code" % ', '.join(fonts),
              fonts and all(f.strip() in ('Noto Sans', 'Liberation Sans', 'Liberation Serif') for f in fonts)
              and len(lines) == 3 and '"Noto Sans"' in lines[0] and '"Liberation Serif"' in lines[1]
              and '"Fira Code"' in lines[2], out[-300:])

        put(open(WORD97, 'rb').read(), DIR + '/w.doc')
        r, out = base0.ssh('cd %s; abiword --to=txt w.doc && cat w.txt' % DIR, timeout=120)
        check('a Word 97 file read through wv', r == 0 and 'Richard Of York Gave Battle In Vain' in out, out[-400:])

        r, out = base0.ssh('cd %s; abiword --to=pdf a.odt && head -c 5 a.pdf; echo; ls -l a.pdf' % DIR, timeout=120)
        check('the .odt as PDF (Cairo)', r == 0 and out.startswith('%PDF-'), out[-300:])

        base0.ssh('cd %s; abiword --to=abw -o c.abw a.odt' % DIR, timeout=120)
        log = '/tmp/pages.out'
        base0.ssh('cd /tmp; (%s /X /System/bin/abiword +%s/c.abw > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DIR, log),
                  timeout=30)
        n = 0
        for _ in range(60 * base0.SLOW):
            time.sleep(2 * base0.SLOW)
            n = shot('pages')
            if n > 30:
                break
        time.sleep(5 * base0.SLOW)
        n = shot('pages')
        check("AbiWord's window drawn on the display (%d colours)" % n, n > 30)
        m.keys('ctrl', 'end')
        time.sleep(0.5)
        m.keys('ret')
        for ch in TYPED:
            m.keys(KEYS.get(ch, ch))
            time.sleep(0.12)
        time.sleep(1)
        shot('pages-typed')
        m.keys('ctrl', 's')
        out = ''
        for _ in range(30 * base0.SLOW):
            time.sleep(1)
            r, out = base0.ssh('cd %s; abiword --to=txt -o d.txt c.abw 2>&1; cat d.txt' % DIR, timeout=60)
            if TYPED in out:
                break
        check('words typed at the end, Ctrl+S saved: read back', TYPED in out, out[-400:])
        m.keys('ctrl', 'q')
        text = ''
        for _ in range(40 * base0.SLOW):
            time.sleep(1)
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(r'^GEM: ended', text, re.M):
                break
        open(os.path.join(OUT, 'pages.out.log'), 'w', encoding='utf-8').write(text)
        check('Ctrl+Q: AbiWord ended, GEM.PRG /X with it', re.search(r'^GEM: ended$', text, re.M), text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app3: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app3: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
