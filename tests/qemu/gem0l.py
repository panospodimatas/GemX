# gem0l.py - gate gem0l (X6f): one theme (D19), both pairs -- TOS4 and Platinum switched with GEM and GTK
# open (GemBSD's N7i gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0l.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, GEM.PRG /X starts the Desktop (a GEM program) and Geany (GTK's),
# GTK_GEMX_MENU_TRACE set for GTK's side of GEM's lines.  Then, as the Desktop's Appearance does it,
# the choice is written and GEM.PRG asked to read it again (tests/gem/settheme.c):
#   - TOS4 first: GEM's theme TOS4 paired with TOS-X4, GTK's TOS-X4;
#   - Platinum: GEM's theme Platinum, its colours partly Mac-OS-9's gtk.css's (D19), GTK's Mac-OS-9 at
#     once (AP_THEME); the desktop Platinum's, the screen drawn again;
#   - TOS4 again: both back; then the person's own desktop colour (slate blue, white labels) at once,
#     kept for their next session (~/.config/gemx/THEME.INF), another person getting the theme's own.
# Screenshots of each are kept in out\gem0l.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0l')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.gbx/Desktop.prg'
SETTHEME = '~/gemt/settheme'
LOG = '/tmp/gem0l.out'
KILL_GEM = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in */GEM.PRG) kill ${p#/proc/};; esac; done'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0l: %-76s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def log(pattern, secs=60, path=LOG):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('LC_ALL=C cat -v %s' % path, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(path) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def hexof(c):
    return '#%02x%02x%02x' % c


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0l: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    settheme = gemx.program([os.path.join(REPO, 'tests', 'gem', 'settheme.c')], os.path.join(OUT, 'settheme'),
                            ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 22, gem=True)

    def shot(name):
        img = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return img

    def choose(name):
        r, out = base0.ssh('%s %s' % (SETTHEME, name), timeout=30)
        check('settheme %s: chosen, GEM.PRG asked to read it again' % name, ('SETTHEME: %s' % name) in out, out)

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/gemt')
        check('settheme copied', gem0a.put(settheme, 'gemt/settheme'))
        base0.ssh('rm -f ~/.config/gemx/THEME.INF; printf "One theme for GEM and GTK\\n" > /tmp/gem0l.txt', timeout=30)
        base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 %s /X %s +/T /System/bin/geany +/tmp/gem0l.txt > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP, LOG), timeout=30)
        text = log(r'^GTKGEM: theme TOS-X4$', 120)
        check('GEM: TOS4, paired with TOS-X4', re.search(r"^GEM: theme tos4, TOS-X4's colours \d+$", text, re.M),
              text[-600:])
        check("Geany: GTK's theme TOS-X4", re.search(r'^GTKGEM: theme TOS-X4$', text, re.M), text[-600:])
        time.sleep(6)
        tos4 = shot('tos4')
        w, h, px = tos4
        desk = (1010, 740)                  # a corner of the desktop no window covers
        check("TOS4's desktop, muted ST green", hexof(px(*desk)) == '#3c7d4e', hexof(px(*desk)))

        choose('platinum')
        text = log(r'^GTKGEM: theme Mac-OS-9$', 40)
        mm = re.search(r"^GEM: theme platinum, Mac-OS-9's colours (\d+)$", text, re.M)
        check("GEM: Platinum, its colours from Mac-OS-9's gtk.css (D19: %s)" % (mm.group(1) if mm else '-'),
              mm and int(mm.group(1)) >= 10, text[-600:])
        check("Geany: GTK's theme Mac-OS-9 at once", re.search(r'^GTKGEM: theme Mac-OS-9$', text, re.M), text[-600:])
        time.sleep(5)
        plat = shot('platinum')
        w, h, px = plat
        check("Platinum's desktop", hexof(px(*desk)) == '#6666cc', hexof(px(*desk)))
        changed = sum(1 for y in range(30, h, 8) for x in range(0, w, 8) if tos4[2](x, y) != px(x, y))
        check('the screen drawn again in the other pair (%d of %d points changed)' % (changed, (h // 8) * (w // 8)),
              changed > 2000)

        choose('tos4')
        text = log(r'^GTKGEM: theme Mac-OS-9$\n(.*\n)*GTKGEM: theme TOS-X4$', 40)
        check('Geany: back to TOS-X4', len(re.findall(r'^GTKGEM: theme TOS-X4$', text, re.M)) >= 2, text[-600:])
        time.sleep(5)
        back = shot('tos4-again')
        check("TOS4's desktop again", hexof(back[2](*desk)) == '#3c7d4e', hexof(back[2](*desk)))

        # the person's desktop colour: slate blue, white labels, at once
        icons = re.findall(r'^DESKTOP: icon (\S+) at (\d+),(\d+)$', log(r'^DESKTOP: icon ', 5), re.M)

        def labels_white(img):
            """white pixels in the first desktop icon's label, under its picture"""
            if not icons:
                return 0
            x, y = int(icons[0][1]), int(icons[0][2])
            return sum(1 for yy in range(y + 18, y + 36) for xx in range(x - 36, x + 36)
                       if hexof(img[2](xx, yy)) == '#ffffff')
        r, out = base0.ssh('%s --desktop "#3a5a8c" "#ffffff"' % SETTHEME, timeout=30)
        check('settheme --desktop: slate blue chosen, GEM.PRG asked to read it again', 'SETTHEME: #3a5a8c' in out, out)
        time.sleep(5)
        slate = shot('slate')
        white = labels_white(slate)
        check('the desktop slate blue at once, its labels white (%s, %d white points in a label)'
              % (hexof(slate[2](*desk)), white), hexof(slate[2](*desk)) == '#3a5a8c' and white > 10)

        m.keys('ctrl', 'q')                 # Geany's Quit (it has the keyboard)
        text = log(r'^GEM: GEANY +\(slot \d+\) gone', 30)
        check('Ctrl+Q: Geany ended', re.search(r'^GEM: GEANY +\(slot \d+\) gone', text, re.M), text[-300:])
        base0.ssh(KILL_GEM, timeout=30)     # the session: GEM.PRG's SIGTERM
        text = log(r'^GEM: ended|^GEM: quit', 40)
        check('the session ended', re.search(r'^GEM: ended|^GEM: quit', text, re.M), text[-300:])

        # a new session of the same person: still slate blue (THEME.INF's); another person: the theme's own
        base0.ssh('cd /tmp; (%s /X %s +/T > /tmp/gem0l-2.out 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP),
                  timeout=30)
        log(r'^DESKTOP: \d+ icons, the dock', 60, '/tmp/gem0l-2.out')
        time.sleep(3)
        again = shot('slate-again')
        check('a new session: the desktop still slate blue (%s)' % hexof(again[2](*desk)),
              hexof(again[2](*desk)) == '#3a5a8c')
        r, out = base0.ssh('mkdir -p /tmp/other && env HOME=/tmp/other %s --show' % SETTHEME, timeout=30)
        check("another person: TOS4's own, muted ST green and white labels",
              'SETTHEME: desktop #3c7d4e, labels #ffffff' in out, out)
        base0.ssh(KILL_GEM, timeout=30)
        time.sleep(2)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0l: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0l: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
