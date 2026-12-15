# app13.py - gate app13 (X22): NetSurf on AESXCL
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app13.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard, under GEM.PRG /X:
#   - NetSurf (NetSurf.axf: the browser on AESXCL, its page NetSurf's engine libnsembed in a paint box, webview.c)
#     with a page that is a path from the root, as its file selector gives it: the page shown, its title read;
#   - its form an AESXCL form, its menus in GEM's bar under its name (NetSurf, Navigate);
#   - the page drawn: its magenta box and, under it, a JPEG (cairo's test picture);
#   - the page's link (a green block) clicked: the second page shown (the mouse reaching the page);
#   - Alt+Left (Navigate > Back): the first page again;
#   - Ctrl+Q ends it.
#   - an https: page (openssl s_server on localhost, its certificate its own): curl reads the system's certificate
#     authorities (/etc/ssl/certs/ca-certificates.crt) and NetSurf asks about the certificate, its "Privacy error"
#     page -- not "Error occurred fetching page", the CA bundle unread (NetBSD's /etc/openssl/cert.pem until
#     2026-12-12).
#   - the window's own sliders (AESXCL's ax_form_scrollbar; no TScrollBars of its own): a long page; the window's
#     down arrow a line, its track a page (the page's magenta top gone from the window).
# With AXAPPS naming tools/axapps.py's out folder, the NetSurf.axf built there (base0.app_prg).  Screenshots in out\app13.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, pkg  # noqa: E402
from app14 import frame, mid, STEP  # noqa: E402  (a GEM window's parts: wframe.h's layout)

OUT = os.path.join(os.path.dirname(base0.OUT), 'app13')
GEM = '/System/GEM/libexec/GEM.PRG'
GREEN = (0, 160, 0)
PAGE = ('<html><head><title>GemX app13</title></head><body style="margin:0">'
        '<div style="position:absolute;left:0;top:0;width:300px;height:100px;background:#ff00ff"></div>'
        '<img style="position:absolute;left:0;top:120px" width="128" height="128" src="app13.jpg">'
        '<a href="app13b.html" style="position:absolute;left:340px;top:0;width:200px;height:100px;display:block;'
        'background:#00a000"></a>'
        '</body></html>')
PAGE2 = '<html><head><title>The second page</title></head><body><p>Followed.</p></body></html>'
PAGE3 = ('<html><head><title>A long page</title></head><body style="margin:0">'
         '<div style="height:200px;background:#ff00ff"></div><div style="height:3000px;background:#e0e0e0"></div>'
         '</body></html>')
FORM = re.compile(r'^AESXCL: form NetSurf "[^"]*" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$', re.M)

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app13: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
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
        sys.exit('app13: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 135, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        img = m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        return img

    def start(prg, log, args=''):
        base0.ssh('cd /tmp; (AXTRACE=1 GEMTRACE_MENU=1 %s /X %s%s > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, prg, args, log), timeout=30)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        m.pointer(40, 40)                   # (the tablet's first event: Linux drops one equal to QEMU's 0, 0)
        prg = base0.app_prg('NetSurf')      # (AXAPPS: a build since the disk)
        pages = [(os.path.join(OUT, 'app13.html'), PAGE), (os.path.join(OUT, 'app13b.html'), PAGE2),
                 (os.path.join(OUT, 'app13c.html'), PAGE3)]
        for p, body in pages:
            open(p, 'w', encoding='utf-8').write(body)
        jpeg = os.path.join(pkg.SRC, 'cairo', 'test', 'jpeg.jpg')
        check('the pages and the JPEG copied to /tmp (NetSurf: %s)' % prg,
              all(gem0a.put(p, '/tmp/' + os.path.basename(p)) for p, _ in pages) and gem0a.put(jpeg, '/tmp/app13.jpg'))

        log = '/tmp/netsurf.out'
        start(prg, log, ' +/tmp/app13.html')
        text = wait_log(log, r'^NETSURF: shown file:///tmp/app13.html', 90)
        check('NetSurf: the page shown, its title read (a path its file: address)',
              re.search(r'^NETSURF: ready$', text, re.M) and
              re.search(r'^NETSURF: shown file:///tmp/app13.html "GemX app13"$', text, re.M), text[-500:])
        form = re.search(r'^AESXCL: form NetSurf "[^"]*" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$',
                         text, re.M)
        check('NetSurf: its window an AESXCL form (%s)' % (form.group(0)[8:] if form else '-'), form, text[-500:])
        bars = re.findall(r'^AESXCL: menu bar (.*)$', text, re.M)
        titles = re.findall(r'"([^"]*)"', bars[-1]) if bars else []
        gem = re.findall(r'^GEM: the bar\'s titles:.*$', text, re.M)
        check("NetSurf: its menus in GEM's bar under its name (%s)" % ', '.join(titles),
              titles[:1] == ['NetSurf'] and 'Navigate' in titles[1:] and (not gem or 'Navigate' in gem[-1]),
              text[-500:])
        time.sleep(4 * base0.SLOW)
        img = shot('netsurf')
        w, h, px = img
        box = [(x, y) for y in range(0, h, 2) for x in range(0, w, 2) if px(x, y) == (255, 0, 255)]
        check("NetSurf: the page's magenta box drawn (%d points)" % len(box), len(box) > 5000)
        if box:
            x0, y0 = min(b[0] for b in box), min(b[1] for b in box)
            pic = set(px(x, y) for y in range(y0 + 122, min(h, y0 + 246), 2) for x in range(x0 + 2, x0 + 126, 2))
            check('NetSurf: the JPEG drawn under it (%d colours)' % len(pic), len(pic) > 30)
        green = [(x, y) for y in range(0, h, 2) for x in range(0, w, 2) if px(x, y) == GREEN]
        check('NetSurf: the link drawn (%d points)' % len(green), len(green) > 3000)

        n0 = len(text)
        if green:
            gx = sum(p[0] for p in green) // len(green)
            gy = sum(p[1] for p in green) // len(green)
            m.pointer(gx, gy)
            time.sleep(1)
            m.pointer(gx, gy, click='left')
        text = wait_log(log, r'^NETSURF: shown file:///tmp/app13b.html', 30, n0)
        time.sleep(1)
        shot('netsurf-link')
        check('NetSurf: the link clicked, the second page shown',
              re.search(r'^NETSURF: shown file:///tmp/app13b.html "The second page"$', text[n0:], re.M), text[-500:])

        n0 = len(text)
        m.keys('alt', 'left')
        text = wait_log(log, r'^NETSURF: shown file:///tmp/app13.html', 30, n0)
        check('NetSurf: Alt+Left (Navigate > Back), the first page again',
              re.search(r'^NETSURF: shown file:///tmp/app13.html "GemX app13"$', text[n0:], re.M), text[-500:])
        time.sleep(1)
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('NetSurf: Ctrl+Q ends it', re.search(r'^NETSURF: ended$', text, re.M) and
              re.search(r'^GEM: ended', text, re.M), text[-300:])

        # the window's own sliders (AESXCL's ax_form_scrollbar): a long page scrolled by them, no bars of its own
        log = '/tmp/netsurf-long.out'
        start(prg, log, ' +/tmp/app13c.html')
        text = wait_log(log, r'^NETSURF: shown file:///tmp/app13c.html', 90)
        time.sleep(3 * base0.SLOW)
        text = wait_log(log, r'^AESXCL: form NetSurf ', 5)
        forms = FORM.findall(text)
        cur = [int(n) for n in forms[-1][:4]] if forms else None
        work = [int(n) for n in forms[-1][4:]] if forms else None
        own = re.findall(r'^AESXCL: control NetSurf\.[VH]Scroll .*$', text, re.M)
        check('NetSurf: the window has both sliders (form %s, work %s), the page no scroll bars of its own (%d)'
              % (cur, work, len(own)),
              cur and not own and cur[0] + cur[2] - (work[0] + work[2]) >= STEP
              and cur[1] + cur[3] - (work[1] + work[3]) >= STEP, text[-600:])

        def magenta():
            w, h, px = shot('netsurf-long')
            return sum(1 for y in range(0, h, 2) for x in range(0, w, 2) if px(x, y) == (255, 0, 255))
        top = magenta()
        p = frame(cur) if cur else None
        n0 = len(text)
        if p:
            m.pointer(*mid(p['down']))
            time.sleep(0.2)
            m.pointer(*mid(p['down']), click='left')
        text = wait_log(log, r'^AESXCL: control NetSurf\.VertScrollBar scrolled to ', 15, n0)
        check("NetSurf: the window's down arrow, a line",
              re.search(r'^AESXCL: control NetSurf\.VertScrollBar scrolled to 40$', text[n0:], re.M), text[-400:])
        n0 = len(text)
        if p:
            vt = p['vtrack']
            m.pointer(vt[0] + vt[2] // 2, vt[1] + vt[3] - 4)
            time.sleep(0.2)
            m.pointer(vt[0] + vt[2] // 2, vt[1] + vt[3] - 4, click='left')     # (the track's foot: a page)
        text = wait_log(log, r'^AESXCL: control NetSurf\.VertScrollBar scrolled to ', 15, n0)
        to = [int(n) for n in re.findall(r'^AESXCL: control NetSurf\.VertScrollBar scrolled to (\d+)$', text[n0:], re.M)]
        time.sleep(1.5)
        left = magenta()
        shot('netsurf-sliders')
        check("NetSurf: the window's track, a page (scrolled to %s; the magenta top %d points, then %d)" % (to, top, left),
              to and to[-1] > 200 and top > 5000 and left == 0, text[-400:])
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('NetSurf: Ctrl+Q ends the long page', re.search(r'^GEM: ended', text[n0:], re.M), text[-300:])

        # https: curl given the system's certificate authorities
        r, out = base0.ssh('cd /tmp && openssl req -x509 -newkey rsa:2048 -nodes -keyout app13-key.pem -out app13-cert.pem'
                           ' -days 2 -subj /CN=localhost > app13-req.log 2>&1 && ls -l /etc/ssl/certs/ca-certificates.crt'
                           ' && (openssl s_server -accept 8443 -cert app13-cert.pem -key app13-key.pem -www -quiet'
                           ' > app13-tls.log 2>&1 </dev/null &) && sleep 1 && echo started', timeout=90)
        check('openssl: a certificate of its own, s_server on localhost:8443', r == 0 and 'started' in out, out[-300:])
        log = '/tmp/netsurf-tls.out'
        start(prg, log, ' +https://localhost:8443/')
        # (the page about:blank shown first; under TCG the TLS handshake takes seconds: the warning page waited for)
        text = wait_log(log, r'^NETSURF: shown .*"Privacy error"', 90)
        time.sleep(2 * base0.SLOW)
        shot('netsurf-https')
        shown = re.findall(r'^NETSURF: shown (.*)$', text, re.M)
        check('NetSurf: https: the system\'s certificate authorities read, its certificate questioned (%s)'
              % (shown[-1] if shown else '-'),
              shown and shown[-1].endswith('"Privacy error"'), text[-500:])
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('NetSurf: Ctrl+Q ends it again', re.search(r'^GEM: ended', text[n0:], re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app13: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app13: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
