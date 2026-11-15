# gem0k.py - gate gem0k (X6e): a GTK window's main scrolled part scrolled by the AES window's sliders
# (GemBSD's N7h gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0k.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X with GTK_GEMX_MENU_TRACE, which has GTK's side of GEM
# (gem/gtk) say which part got the window's sliders, where the frame is, and each scroll:
#   - GTKT --scroll (tests/gtk/gtkt.c): a GtkTextView of 200 lines in a GtkScrolledWindow fills the
#     window: the frame has both sliders (the scrolled window's scrollbars gone); the knob dragged to
#     the track's middle, the down arrow a line, the track under the knob a page, the right arrow a
#     column;
#   - Geany with a file of 300 lines: Scintilla's editor, the window's main part, gives its own
#     scrollbars to the frame; the down arrow scrolls it.
# Screenshots are kept in out\gem0k.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gem0i  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0k')
GEM = '/System/GEM/libexec/GEM.PRG'
BOX = 19                # a part of the frame (gem/lib/aes/wframe.h): the right bar's and the bottom bar's width

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0k: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def wait_for(out, pattern, secs=40, log='gtkt'):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, log + '.out.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def frame(text, kind):
    found = re.findall(r'^GTKGEM: sliders %s (h|v|hv) in (-?\d+),(-?\d+),(\d+),(\d+)$' % kind, text, re.M)
    if not found:
        return None
    d, x, y, w, h = found[-1]
    return d, int(x), int(y), int(w), int(h)


def scrolls(text, d):
    return [float(v) for v in re.findall(r'^GTKGEM: scrolled %s (\d+) of \d+$' % d, text, re.M)]


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0k: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gtkt = gem0i.gtk_program([os.path.join(REPO, 'tests', 'gtk', 'gtkt.c')], os.path.join(OUT, 'gtkt'))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 21, gem=True)

    def shot(name):
        m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        m.pointer(x, y, click='left')

    def drag(x0, y0, x1, y1):
        m.pointer(x0, y0)
        time.sleep(0.2)
        m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': True, 'button': 'left'}}])
        time.sleep(0.4)
        for k in range(1, 5):
            m.pointer(x0 + (x1 - x0) * k // 4, y0 + (y1 - y0) * k // 4)
        time.sleep(0.4)
        m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': False, 'button': 'left'}}])
        time.sleep(0.3)

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        check('gtkt copied', gem0a.put(gtkt, 'gtkt'))

        # GTKT --scroll: a GtkScrolledWindow
        out = '/tmp/gtkt.out'
        base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 %s /X ~/gtkt +--scroll > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, out), timeout=30)
        text = wait_for(out, r'^GTKGEM: sliders GtkScrolledWindow', 120)
        f = frame(text, 'GtkScrolledWindow')
        check("GTKT's GtkScrolledWindow has the frame's two sliders", f and f[0] == 'hv', text[-800:])
        if f:
            _, x, y, w, h = f
            right, bottom = x + w - BOX // 2 - 1, y + h - BOX // 2 - 1      # the right bar's middle, the bottom bar's
            time.sleep(1.5)
            shot('gtkt')
            track_top, track_end = y + 2 * (BOX - 1) + 1, y + h - 2 * (BOX - 1) - 1
            drag(right, track_top + 8, right, (track_top + track_end) // 2)   # the knob, from the track's top, to its middle
            text = wait_for(out, r'^GTKGEM: scrolled v', 15)
            v = scrolls(text, 'v')
            check('the knob dragged to the middle: half way down', v and v[-1] > 500, text[-400:])
            click(right, bottom - (BOX - 1))                                # the down arrow, above the sizer
            text = wait_for(out, r'^GTKGEM: scrolled v (\d+) .*\n(.*\n)*GTKGEM: scrolled v', 15)
            v2 = scrolls(text, 'v')
            check('the down arrow: a line down', len(v2) >= 2 and 0 < v2[-1] - v2[-2] < 100, str(v2))
            click(right, track_end - 3)                                     # the track under the knob
            text = wait_for(out, r'^GTKGEM: scrolled v (\d+) .*\n(.*\n)*GTKGEM: scrolled v (\d+) .*\n(.*\n)*'
                                 r'GTKGEM: scrolled v', 15)
            v3 = scrolls(text, 'v')
            check('the track under the knob: a page down', len(v3) >= 3 and v3[-1] - v3[-2] > 100, str(v3))
            click(right - (BOX - 1), bottom)                                # the right arrow, left of the sizer
            text = wait_for(out, r'^GTKGEM: scrolled h', 15)
            hs = scrolls(text, 'h')
            check('the right arrow: a column right', hs and hs[-1] > 0, text[-400:])
            time.sleep(1)
            shot('gtkt-scrolled')
        m.keys('ctrl', 'q')
        text = wait_for(out, r'^GEM: ended', 30)
        check('Ctrl+Q quits GTKT', 'GTKT: quit' in text, text[-300:])

        # Geany: Scintilla's own scrollbars
        base0.ssh('i=1; while [ $i -le 300 ]; do echo "line $i of Gem-X"; i=$((i+1)); done > /tmp/gem0k.txt', timeout=30)
        gout = '/tmp/geany.out'
        base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 %s /X /System/bin/geany +/tmp/gem0k.txt > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (GEM, gout), timeout=30)
        text = wait_for(gout, r'^GTKGEM: sliders ScintillaObject', 120, 'geany')
        f = frame(text, 'ScintillaObject')
        check("Geany's editor has the frame's sliders", f and 'v' in f[0], text[-800:])
        if f:
            _, x, y, w, h = f
            right, bottom = x + w - BOX // 2 - 1, y + h - BOX // 2 - 1
            time.sleep(3)
            shot('geany')
            click(right, bottom - (BOX - 1))                                # the down arrow
            text = wait_for(gout, r'^GTKGEM: scrolled v', 15, 'geany')
            v = scrolls(text, 'v')
            check("the down arrow scrolls Geany's editor", v and v[-1] > 0, text[-400:])
            click(right, bottom - 2 * (BOX - 1) - 20)
            time.sleep(1.5)
            shot('geany-scrolled')
        m.keys('ctrl', 'q')
        text = wait_for(gout, r'^GEM: ended', 40, 'geany')
        check('Ctrl+Q ends Geany', re.search(r'^GEM: ended$', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0k: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0k: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
