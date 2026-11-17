# nap0.py - gate nap0 (X6h): NAppGUI over GEM's AES on Gem-X (GemBSD's N8 gate, its first three parts;
# OpenTOS's backend and NappAES since 2026-11-17, NAppGUI over GTK dropped)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\nap0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X (tools/nappgui.py's builds; the demos copied to ~/nappgui).  Each
# NAppGUI program says where the AES put its window and its work area (NAPPGUI_TRACE: "NAPPGUI: window ...")
# and its menu bar's titles ("NAPPGUI: menu bar ..."); the gate's clicks are from there:
#   - hello: an AES window where it asks (its work area at 500,200); its button clicked: the text view under
#     it shows the click; its closer ends it;
#   - guihello: its window within the desktop; "Buttons" chosen in its list: the page beside the list
#     changes; its closer ends it;
#   - Notepad (/Applications/Notepad.gbx, Scintilla 5.6.7 on its own NAppGUI platform): a file named on
#     its command line opened, its menus in GEM's bar, Ctrl+End and words typed, Ctrl+S saved (read over
#     SSH), Ctrl+Q ends it.
#   - NetSurf (/Applications/NetSurf.gbx, OpenTOS's browser over NAppGUI, its engine libnsembed): a page
#     with a magenta box and a JPEG drawn, its menus in GEM's bar under its name, Ctrl+Q;
#   - NAppGUI's web view on NetSurf's engine (libnsembed, tests/nappgui/webt): the same page, its title.
# Screenshots are kept in out\nap0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, nappgui, pkg  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'nap0')
GEM = '/System/GEM/libexec/GEM.PRG'
DEMO = '/home/gate/nappgui'
NOTEPAD = '/Applications/Notepad.gbx/Notepad.prg'
NETSURF = '/Applications/NetSurf.gbx/NetSurf.prg'
PAGE = ('<html><head><title>Gem-X nap0</title></head><body style="margin:0">'
        '<div style="position:absolute;left:0;top:0;width:300px;height:100px;background:#ff00ff"></div>'
        '<img style="position:absolute;left:0;top:120px" width="128" height="128" src="nap0.jpg">'
        '</body></html>')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('nap0: %-64s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def start(prog, log):
    base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 NAPPGUI_TRACE=1 %s /X %s > /tmp/%s 2>&1) </dev/null >/dev/null 2>&1 &'
              % (GEM, prog, log), timeout=30)


def wait_log(log, pattern, secs=60):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat /tmp/%s' % log, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, log + '.log'), 'w', encoding='utf-8').write(text)
    return text


WINDOW = re.compile(r'^NAPPGUI: window "(.*)" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$', re.M)


def window(text):
    """the last window a NAppGUI program opened: its frame (x, y, w, h) and its work area, or None"""
    found = WINDOW.findall(text)
    if not found:
        return None
    v = [int(n) for n in found[-1][1:]]
    return v[:4], v[4:]


def closer(frame):
    """the closer in the frame's title bar (its left end): as the AES draws GEM's windows"""
    return frame[0] + 9, frame[1] + 10


def bar_titles(text):
    """the titles of the last menu bar a NAppGUI program made ("NAPPGUI: menu bar "File" ..., shown")"""
    bars = re.findall(r'^NAPPGUI: menu bar(.*), (?:shown|another\'s shown)$', text, re.M)
    return re.findall(r'"([^"]*)"', bars[-1]) if bars else []


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('nap0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    nappgui.demos()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 24, gem=True)

    def shot(name):
        img = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return img

    def colours(img):
        w, h, px = img
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    def area(img, x0, y0, x1, y1):
        return [img[2](x, y) for y in range(y0, y1, 3) for x in range(x0, x1, 3)]

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        m.pointer(x, y, click='left')

    def end(closer, log):
        click(*closer)                      # the window's closer: NAppGUI's program ends
        return wait_log(log, r'^GEM: ended', 30)

    def type_text(text):
        for ch in text:
            m.keys('shift', ch.lower()) if ch.isupper() else m.keys('spc' if ch == ' ' else ch)
            time.sleep(0.1)

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/nappgui')
        check('the demos copied to ~/nappgui', all(gem0a.put(os.path.join(nappgui.OUT, 'demos', d), 'nappgui/' + d)
                                                   for d in ('hello', 'guihello', 'webt')))

        # hello: a label, a button, a text view (demo/hello/main.c)
        start(DEMO + '/hello', 'hello.out')
        text = wait_log('hello.out', r'^NAPPGUI: window ', 90)
        win = window(text)
        check("hello: NAppGUI started over the AES, its window an AES window (%s)" % (win,), win, text[-500:])
        frame, work = win or ((499, 180, 300, 200), (500, 200, 298, 180))
        dx, dy = work[0] - 500, work[1] - 200   # (the places below: its work area at 500,200, where it asks)
        time.sleep(4)
        before = shot('hello')
        check('hello: its window drawn (%d colours)' % colours(before), colours(before) > 12)
        view = (510 + dx, 265 + dy, 750 + dx, 355 + dy)     # the text view, under the button
        click(629 + dx, 241 + dy)           # "Click Me!"
        time.sleep(2)
        after = shot('hello-clicked')
        check('hello: the button clicked, the text view shows it', area(before, *view) != area(after, *view))
        text = end(closer(frame), 'hello.out')
        check('hello: its closer ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # guihello: NAppGUI's widgets, a page for each in its list
        start(DEMO + '/guihello', 'guihello.out')
        text = wait_log('guihello.out', r'^NAPPGUI: window ', 90)
        time.sleep(5)
        before = shot('guihello')
        w, h, px = before
        win = window(text)
        frame = win[0] if win else (215, 180, 800, 500)
        check('guihello: its window within the desktop (%s)' % (frame,),
              win and frame[0] >= 0 and frame[0] + frame[2] <= w, text[-300:])
        # the places below were for a window at 215,180 (GemBSD's)
        dx, dy = frame[0] - 215, frame[1] - 180
        page = (420 + dx, 215 + dy, min(1010 + dx, w - 4), 460 + dy)      # beside the list
        click(251 + dx, 291 + dy)           # "Buttons"
        time.sleep(2)
        after = shot('guihello-buttons')
        check('guihello: "Buttons" chosen, its page shown (the window at %d,%d)' % tuple(frame[:2]),
              area(before, *page) != area(after, *page))
        text = end(closer(frame), 'guihello.out')
        check('guihello: its closer ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # Notepad: Scintilla in a NAppGUI window
        base0.ssh('printf "Gem-X\\n" > /tmp/np.txt', timeout=30)
        start(NOTEPAD + ' +/tmp/np.txt', 'notepad.out')
        text = wait_log('notepad.out', r'^NOTEPAD: ready', 90)
        check('Notepad: the file named on its command line opened',
              re.search(r'^NOTEPAD: opened /tmp/np.txt, 6 bytes$', text, re.M), text[-500:])
        text = wait_log('notepad.out', r'^NAPPGUI: menu bar .*"View"', 20)
        titles = bar_titles(text)
        check("Notepad: its menus in GEM's bar (%s)" % ', '.join(titles),
              all(t in titles for t in ('File', 'Edit', 'View')), text[-500:])
        check("Notepad: the bar's first title its name (%s)" % (titles[0] if titles else '-'),
              titles and titles[0] == 'Notepad', text[-300:])
        time.sleep(2)
        m.keys('ctrl', 'end')
        time.sleep(0.3)
        type_text('typed on GEM')
        time.sleep(0.5)
        shot('notepad')
        m.keys('ctrl', 's')
        text = wait_log('notepad.out', r'^NOTEPAD: saved /tmp/np.txt', 20)
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('Notepad: words typed, Ctrl+S saved them',
              'NOTEPAD: saved /tmp/np.txt' in text and 'Gem-X\ntyped on GEM' in saved, repr(saved[:80]))
        m.keys('ctrl', 'q')
        text = wait_log('notepad.out', r'^GEM: ended', 30)
        check('Notepad: Ctrl+Q ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # NetSurf: NetSurf.prg over NAppGUI on the AES, a page with a box and a JPEG (cairo's test picture); the
        # page a path from the root, as its file selector gives it
        page = os.path.join(OUT, 'nap0.html')
        open(page, 'w', encoding='utf-8').write(PAGE)
        jpeg = os.path.join(pkg.SRC, 'cairo', 'test', 'jpeg.jpg')
        check('NetSurf: the page and its JPEG copied', gem0a.put(page, '/tmp/nap0.html') and
              gem0a.put(jpeg, '/tmp/nap0.jpg'))
        start(NETSURF + ' +/tmp/nap0.html', 'netsurf.out')
        text = wait_log('netsurf.out', r'^NETSURF: shown file:///tmp/nap0.html', 90)
        check('NetSurf: the page shown, its title read (a path its file: address)',
              re.search(r'^NETSURF: shown file:///tmp/nap0.html "Gem-X nap0"$', text, re.M), text[-500:])
        titles = bar_titles(text)
        check("NetSurf: its menus in GEM's bar under its name (%s)" % ', '.join(titles),
              titles[:1] == ['NetSurf'] and 'Navigate' in titles, text[-500:])
        time.sleep(6)
        img = shot('netsurf')
        w, h, px = img
        box = [(x, y) for y in range(0, h, 2) for x in range(0, w, 2) if px(x, y) == (255, 0, 255)]
        check("NetSurf: the page's magenta box drawn (%d points)" % len(box), len(box) > 5000)
        if box:
            x0, y0 = min(b[0] for b in box), min(b[1] for b in box)
            pic = set(px(x, y) for y in range(y0 + 122, min(h, y0 + 246), 2) for x in range(x0 + 2, x0 + 126, 2))
            check('NetSurf: the JPEG drawn under it (%d colours; stb_image)' % len(pic), len(pic) > 30)
        m.keys('ctrl', 'q')
        text = wait_log('netsurf.out', r'^GEM: ended', 30)
        check('NetSurf: Ctrl+Q ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # NAppGUI's web view on NetSurf's engine
        start(DEMO + '/webt +file:///tmp/nap0.html', 'webt.out')
        text = wait_log('webt.out', r'^NAPPGUI: web view shown file:///tmp/nap0.html', 90)
        win = window(text)
        check("web view: NetSurf's engine loaded (libnsembed)", 'NAPPGUI: web views by libnsembed' in text, text[-500:])
        check('web view: the page shown, its title read',
              re.search(r'^NAPPGUI: web view shown file:///tmp/nap0.html "Gem-X nap0"$', text, re.M), text[-500:])
        time.sleep(3)
        img = shot('webt')
        w, h, px = img
        box = [(x, y) for y in range(0, h, 2) for x in range(0, w, 2) if px(x, y) == (255, 0, 255)]
        check("web view: the page's magenta box drawn (%d points)" % len(box), len(box) > 5000)
        text = end(closer(win[0]) if win else (68, 50), 'webt.out')     # its closer (window_origin(60, 60))
        check("web view: its window's closer ends it", re.search(r'^GEM: ended', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('nap0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('nap0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
