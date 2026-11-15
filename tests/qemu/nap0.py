# nap0.py - gate nap0 (X6h): NAppGUI over GTK on Gem-X's GEM (GemBSD's N8 gate, its first three parts)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\nap0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X (tools/nappgui.py's builds; the demos copied to ~/nappgui):
#   - hello: its window drawn where it asks (500,200); its button clicked: the text view under it shows
#     the click; its closer ends it;
#   - guihello: its window within the desktop; "Buttons" chosen in its list: the page beside the list
#     changes; its closer ends it;
#   - Notepad (/Applications/Notepad.gbx, Scintilla 5.6.7 on its own NAppGUI platform): a file named on
#     its command line opened, its menus in GEM's bar, Ctrl+End and words typed, Ctrl+S saved (read over
#     SSH), Ctrl+Q ends it.
# (GemBSD's NetSurf and web-view parts come with NetSurf.)  Screenshots are kept in out\nap0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, nappgui  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'nap0')
GEM = '/System/GEM/libexec/GEM.PRG'
DEMO = '/home/gate/nappgui'
NOTEPAD = '/Applications/Notepad.gbx/Notepad.prg'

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
                                                   for d in ('hello', 'guihello')))

        # hello: a label, a button, a text view (demo/hello/main.c)
        start(DEMO + '/hello', 'hello.out')
        text = wait_log('hello.out', r'GTK3 GdkGemxDisplay backend', 90)
        check("hello: NAppGUI started on GTK's GEM backend", "Starting log for 'hello'" in text and
              'GdkGemxDisplay' in text, text[-500:])
        time.sleep(4)
        before = shot('hello')
        check('hello: its window drawn (%d colours)' % colours(before), colours(before) > 12)
        view = (510, 265, 750, 355)         # the text view, under the button
        click(629, 241)                     # "Click Me!"
        time.sleep(2)
        after = shot('hello-clicked')
        check('hello: the button clicked, the text view shows it', area(before, *view) != area(after, *view))
        text = end((508, 190), 'hello.out')
        check('hello: its closer ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # guihello: NAppGUI's widgets, a page for each in its list
        start(DEMO + '/guihello', 'guihello.out')
        wait_log('guihello.out', r'GTK3 GdkGemxDisplay backend', 90)
        time.sleep(5)
        before = shot('guihello')
        w, h, px = before
        right = max((x for x in range(w - 1, 0, -1) if px(x, 300) != px(w - 1, 300)), default=w)
        check('guihello: its window within the desktop', right < w - 1 or px(w - 1, 300) != px(w - 1, 600))
        # where GEM put it (moved in to fit: its left edge on its title bar's row), the rest from there --
        # GemBSD's places were for a window at x 215
        desk = px(w - 2, h - 2)
        wx = next((x for x in range(w) if px(x, 190) != desk), 215)
        dx = wx - 215
        page = (420 + dx, 215, min(1010 + dx, w - 4), 460)      # beside the list
        click(251 + dx, 291)                # "Buttons"
        time.sleep(2)
        after = shot('guihello-buttons')
        check('guihello: "Buttons" chosen, its page shown (the window at x %d)' % wx,
              area(before, *page) != area(after, *page))
        text = end((224 + dx, 190), 'guihello.out')
        check('guihello: its closer ends it', re.search(r'^GEM: ended', text, re.M), text[-300:])

        # Notepad: Scintilla in a NAppGUI window
        base0.ssh('printf "Gem-X\\n" > /tmp/np.txt', timeout=30)
        start(NOTEPAD + ' +/tmp/np.txt', 'notepad.out')
        text = wait_log('notepad.out', r'^NOTEPAD: ready', 90)
        check('Notepad: the file named on its command line opened',
              re.search(r'^NOTEPAD: opened /tmp/np.txt, 6 bytes$', text, re.M), text[-500:])
        text = wait_log('notepad.out', r'^GTKGEM: item View/', 20)
        titles = re.findall(r'^GTKGEM: menu (\w+) at', text, re.M)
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
