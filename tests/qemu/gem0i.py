# gem0i.py - gate gem0i (X6b): GTK 3 on GEM, GDK's gemx backend (GemBSD's N7d gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0i.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X, GTKT (tests/gtk/gtkt.c, built here into ~/gtkt) opens a
# GtkWindow -- a GEM window through GDK's gemx backend (gem/gdk) -- with a label, an entry, a check
# button and a button, and says where they are.  Over QMP: the button clicked twice (its count), the
# check button clicked (on), the entry clicked and a word typed into it (its text, each key), then the
# window's closer clicked: GTK's delete-event, the main loop's end, GEM.PRG /X ended.  Screenshots of
# the window are kept in out\gem0i.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx, pkg  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0i')
GEM = '/System/GEM/libexec/GEM.PRG'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0i: %-72s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def gtk_program(srcs, exe):
    """a GTK 3 program for Gem-X: pkg-config's gtk+-3.0 flags (the sysroot's)"""
    env = pkg.tool_env()
    r = subprocess.run([env['PKG_CONFIG'], '--cflags', '--libs', 'gtk+-3.0'], env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit('gem0i: pkg-config gtk+-3.0: ' + r.stderr)
    return gemx.program(srcs, exe, r.stdout.split(), flags=['-std=gnu11'])


def start(cmd, out):            # "cd /tmp;" not "cd /tmp &&" (gem0e.py says why)
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def wait_for(out, pattern, secs=60):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0i: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gtkt = gtk_program([os.path.join(REPO, 'tests', 'gtk', 'gtkt.c')], os.path.join(OUT, 'gtkt'))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 18, gem=True)

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        m.pointer(x, y, click='left')
        time.sleep(0.8)

    def shot(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        check('gtkt copied', gem0a.put(gtkt, 'gtkt'))
        out = '/tmp/gtkt.out'
        start('%s /X ~/gtkt' % GEM, out)
        text = wait_for(out, r'^GTKT: shown|^GEM: ended', 120)
        mm = re.search(r'^GTKT: shown "(.*)" window at (-?\d+),(-?\d+) (\d+)x(\d+); button at (\d+),(\d+); '
                       r'entry at (\d+),(\d+); check at (\d+),(\d+); backend (\S+)', text, re.M)
        check("GTKT: a GtkWindow shown through GDK's gemx backend", mm and mm.group(12) == 'GdkGemxDisplay', text[-800:])
        if mm:
            wx, wy = int(mm.group(2)), int(mm.group(3))
            bx, by, ex, ey, cx, cy = (int(mm.group(k)) for k in range(6, 12))
            time.sleep(1)
            n = shot('gtk-window')
            check('the window drawn on the display (%d colours)' % n, n > 20)
            click(bx, by)
            click(bx, by)
            text = wait_for(out, r'^GTKT: clicked 2$', 20)
            check('the button clicked twice', re.search(r'^GTKT: clicked 2$', text, re.M), text[-300:])
            click(cx, cy)
            text = wait_for(out, r'^GTKT: check on$', 20)
            check('the check button on', re.search(r'^GTKT: check on$', text, re.M), text[-300:])
            click(ex, ey)
            for ch in 'gem':
                m.keys(ch)
                time.sleep(0.2)
            m.keys('shift', 'b')
            text = wait_for(out, r'^GTKT: entry gemB$', 20)
            check('a word typed into the entry (gemB), each key a GDK key event',
                  re.search(r'^GTKT: entry gemB$', text, re.M) and re.search(r'^GTKT: key B$', text, re.M), text[-400:])
            m.keys('backspace')
            text = wait_for(out, r'^GTKT: entry gem$', 20)
            check("BackSpace: the entry's last letter gone", re.search(r'^GTKT: entry gem$', text, re.M), text[-300:])
            time.sleep(0.5)
            shot('gtk-used')
            # the closer: the window's top left corner, the frame's above the work area
            m.pointer(wx + 9, wy - 9)
            time.sleep(0.2)
            m.pointer(wx + 9, wy - 9, click='left')
            text = wait_for(out, r'^GEM: ended')
            check('the closer: delete-event, the main loop ended, GEM.PRG /X with it',
                  re.search(r'^GTKT: delete$', text, re.M) and re.search(r'^GTKT: done$', text, re.M) and
                  re.search(r'^GEM: ended$', text, re.M), text[-500:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0i: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0i: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
