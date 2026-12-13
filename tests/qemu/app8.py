# app8.py - gate app8 (X11f0, X11f1): Preview, and the documents each application opens (NAME.inf's types)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app8.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard and mouse:
#   - /Applications/Preview.axf: Preview.prg, its .inf (its types: PDF and pictures) and icon; AbiWord's, Gnumeric's,
#     Calendar's, Contacts' and Notepad's .inf files their types too;
#   - Preview under GEM.PRG /X with a PDF of several pages (AbiWord's, made here): opened fitted to the window's
#     width (screenshot), Page Down: page 2, Ctrl+0: 100%; a PNG: fitted into the window (screenshot); an SVG
#     (librsvg's loader): opened; Ctrl+Q each time;
#   - its view on the window's own sliders (AESXCL's ax_form_scrollbar; no TScrollBars of its own): the PDF at 100%,
#     the window's down arrow a step, its track a page;
#   - the Desktop (GEM.PRG /X, GEMTRACE): each bundle with types said to open them (Preview's PDF, Calendar's
#     .ics ...); a PDF in Home's window double-clicked: Preview opens it.
# Screenshots in out\app8.
import glob, os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import pim0  # noqa: E402
from app14 import frame, mid, STEP  # noqa: E402  (a GEM window's parts: wframe.h's layout)

OUT = os.path.join(os.path.dirname(base0.OUT), 'app8')
GEM = '/System/GEM/libexec/GEM.PRG'
PREVIEW = '/Applications/Preview.axf/Preview.prg'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
HOME = '/home/gate'
LF = chr(10)
SVG = ('<svg xmlns="http://www.w3.org/2000/svg" width="300" height="200" viewBox="0 0 300 200">'
       '<rect width="300" height="200" fill="#dfe8f5"/><circle cx="150" cy="100" r="70" fill="#c03030"/>'
       '<text x="150" y="190" font-size="18" text-anchor="middle">GemX</text></svg>' + LF)

FORM = re.compile(r'^AESXCL: form PreviewForm "[^"]*" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$',
                  re.M)
SCROLLED = r'^AESXCL: control PreviewForm\.VertScrollBar scrolled to (\d+)$'
checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app8: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app8: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    # (app5's, from whichever lane ran it: gates runs them side by side)
    png = os.path.join(os.path.dirname(base0.OUT), 'app5', 'calendar-month.png')
    if not os.path.exists(png):
        top = os.path.dirname(os.path.dirname(base0.OUT))
        png = max(glob.glob(os.path.join(top, 'out*', 'app5', 'calendar-month.png')), key=os.path.getmtime,
                  default=png)
    m = base0.Machine(disk, 119, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        w, h, px = base0.ppm(p)
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    def key(k, n=1):
        for _ in range(n):
            m.keys(*(k if isinstance(k, tuple) else (k,)))
            time.sleep(0.3)

    def preview(arg, log):
        base0.ssh('cd /tmp; (AXTRACE=1 %s /X %s +%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, prg, arg, log),
                  timeout=30)
        return wait_log(log, r'^PREVIEW: (opened|not opened)', 60)

    def quit_preview(log):
        n0 = len(wait_log(log, r'.', 1))
        key(('ctrl', 'q'))
        return wait_log(log, r'^GEM: ended', 30, n0)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        prg = base0.app_prg('Preview')              # (AXAPPS: a build since the disk)
        r, out = base0.ssh('B=/Applications; ls $B/Preview.axf $B/Preview.axf/RESOURCE; '
                           'grep -h "^types" $B/Preview.axf/Preview.inf $B/AbiWord.axf/AbiWord.inf $B/Gnumeric.axf/Gnumeric.inf '
                           '$B/Calendar.axf/Calendar.inf $B/Contacts.axf/Contacts.inf $B/Notepad.axf/Notepad.inf', timeout=30)
        check('/Applications/Preview.axf (its types PDF and pictures); AbiWord, Gnumeric, Calendar, Contacts, Notepad typed too',
              r == 0 and 'Preview.prg' in out and 'Preview.ico' in out and 'types = *.pdf,*.png' in out
              and '*.docx' in out and '*.xlsx' in out and 'types = *.ics' in out and 'types = *.vcf' in out
              and '*.txt' in out, out)

        # a PDF of several pages, AbiWord's; a PNG; an SVG
        r, out = base0.ssh("awk 'BEGIN { for (i = 1; i <= 160; i++) print \"Line \" i \" of the GemX Preview gate, a "
                           "paragraph long enough to fill its line.\" }' > /tmp/long.txt && "
                           "abiword --to=pdf -o /tmp/long.pdf /tmp/long.txt && head -c 5 /tmp/long.pdf && "
                           "cp /tmp/long.pdf %s/report.pdf" % HOME, timeout=180)
        ok = out.startswith('%PDF') and pim0.put(open(png, 'rb').read(), '/tmp/cal.png') and pim0.put(SVG.encode(), '/tmp/star.svg')
        check('a PDF of several pages made (AbiWord), a PNG and an SVG put', ok, out)

        text = preview('/tmp/long.pdf', '/tmp/pv1.out')
        op = re.search(r'^PREVIEW: opened /tmp/long.pdf: a PDF of (\d+) pages, (\d+)x(\d+) points, zoom (\d+)%$', text, re.M)
        time.sleep(1.5)
        n = shot('preview-pdf')
        check('Preview: the PDF opened, %s pages, fitted to the window (%s%%; %d colours)'
              % (op.group(1) if op else '?', op.group(4) if op else '?', n),
              op and int(op.group(1)) >= 2 and 50 <= int(op.group(4)) <= 200 and n > 4, text[-500:])
        n0 = len(text)
        m.pointer(400, 400, click='left')           # (the view: its keys)
        key('pgdn')
        text = wait_log('/tmp/pv1.out', r'^PREVIEW: page 2 of', 15, n0)
        key(('ctrl', '0'))
        text = wait_log('/tmp/pv1.out', r'^PREVIEW: zoom 100%$', 15, n0)
        check('Page Down: page 2; Ctrl+0: actual size (100%)',
              re.search(r'^PREVIEW: page 2 of \d+$', text[n0:], re.M) and re.search(r'^PREVIEW: zoom 100%$', text[n0:], re.M),
              text[-400:])

        # the view on the window's own sliders (AESXCL's ax_form_scrollbar), no scroll bars of its own
        forms = FORM.findall(text)
        cur = [int(n) for n in forms[-1][:4]] if forms else None
        work = [int(n) for n in forms[-1][4:]] if forms else None
        own = re.findall(r'^AESXCL: control PreviewForm\.[VH]Scroll .*$', text, re.M)
        check('the window has both sliders (form %s, work %s), the view no scroll bars of its own (%d)'
              % (cur, work, len(own)),
              cur and not own and cur[0] + cur[2] - (work[0] + work[2]) >= STEP
              and cur[1] + cur[3] - (work[1] + work[3]) >= STEP, text[-600:])
        p = frame(cur) if cur else None
        n0 = len(text)
        if p:
            m.pointer(*mid(p['down']))
            time.sleep(0.2)
            m.pointer(*mid(p['down']), click='left')
        text = wait_log('/tmp/pv1.out', SCROLLED, 15, n0)
        to = [int(n) for n in re.findall(SCROLLED, text[n0:], re.M)]
        check("the window's down arrow: a step (scrolled to %s)" % to, to and to[-1] == 40, text[-400:])
        n0 = len(text)
        if p:
            vt = p['vtrack']
            m.pointer(vt[0] + vt[2] // 2, vt[1] + vt[3] - 4)
            time.sleep(0.2)
            m.pointer(vt[0] + vt[2] // 2, vt[1] + vt[3] - 4, click='left')     # (the track's foot: a page)
        text = wait_log('/tmp/pv1.out', SCROLLED, 15, n0)
        to = [int(n) for n in re.findall(SCROLLED, text[n0:], re.M)]
        time.sleep(1)
        shot('preview-sliders')
        check("the window's track: a page (scrolled to %s)" % to, to and to[-1] > 200, text[-400:])
        text = quit_preview('/tmp/pv1.out')
        check('Ctrl+Q: Preview ended', re.search(r'^PREVIEW: ended$', text, re.M), text[-300:])

        text = preview('/tmp/cal.png', '/tmp/pv2.out')
        op = re.search(r'^PREVIEW: opened /tmp/cal.png: a picture of 1024x768, zoom (\d+)%$', text, re.M)
        time.sleep(1.5)
        n = shot('preview-png')
        check('a PNG (1024x768) fitted into the window (%s%%; %d colours)' % (op.group(1) if op else '?', n),
              op and int(op.group(1)) < 100 and n > 30, text[-400:])
        quit_preview('/tmp/pv2.out')
        text = preview('/tmp/star.svg', '/tmp/pv3.out')
        check('an SVG (librsvg\'s loader) opened, 300x200 at 100%',
              re.search(r'^PREVIEW: opened /tmp/star.svg: a picture of 300x200, zoom 100%$', text, re.M), text[-400:])
        quit_preview('/tmp/pv3.out')

        # the Desktop: the bundles' types; a PDF double-clicked opens in Preview
        log = '/tmp/desk.out'
        base0.ssh('cd /tmp; (AXTRACE=1 GEMTRACE=1 %s /X %s +/T > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, DESKTOP, log), timeout=30)
        text = wait_log(log, r'^DESKTOP: icon Applications at', 90)
        opens = dict(re.findall(r'^DESKTOP: bundle (\S+) opens (.+)$', text, re.M))
        check('the Desktop: each bundle with types said to open them (Preview: PDF; Calendar: .ics; AbiWord: .docx)',
              '*.pdf' in opens.get('/Applications/Preview.axf/Preview.prg', '') and
              opens.get('/Applications/Calendar.axf/Calendar.prg') == '*.ics' and
              '*.docx' in opens.get('/Applications/AbiWord.axf/AbiWord.prg', ''), '\n'.join('%s: %s' % kv for kv in opens.items()))
        icons = dict((nm, (int(x), int(y))) for nm, x, y in re.findall(r'^DESKTOP: icon (.+) at (\d+),(\d+)$', text, re.M))
        found = None
        if 'Home' in icons:
            x, y = icons['Home']
            m.pointer(x, y)
            time.sleep(0.2)
            for _ in range(2):
                for down in (True, False):
                    m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                    time.sleep(0.03)
            text = wait_log(log, r'^DESKTOP: window \d+ item report\.pdf at', 20)
            found = re.search(r'^DESKTOP: window \d+ item report\.pdf at (\d+),(\d+)$', text, re.M)
        if found:
            n0 = len(text)
            x, y = int(found.group(1)), int(found.group(2))
            m.pointer(x, y)
            time.sleep(0.2)
            for _ in range(2):
                for down in (True, False):
                    m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                    time.sleep(0.03)
            text = wait_log(log, r'^PREVIEW: opened', 40, n0)
            time.sleep(1.5)
            shot('desktop-pdf')
        check("report.pdf double-clicked in Home's window: Preview opens it",
              found and re.search(r'^PREVIEW: opened %s/report\.pdf: a PDF of' % HOME, text, re.M), text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app8: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app8: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
