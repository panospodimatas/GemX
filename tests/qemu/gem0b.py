# gem0b.py - gate gem0b (X5b): GEM's screen on the display, through DRM/KMS (the NetBSD edition's N6b gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0b.py [DISK]
#
# A copy of the base0 disk boots with a display (virtio-gpu, its driver a signed module INIT
# loads); over SSH, as the first person: INIT gave them the DRM device, the fonts and themes are
# there; GEM.PRG /X ~/gemt/draw: GEM.PRG is the DRM master and makes the screen the display's
# size; DRAW draws three bars and "GemX" through libvdi into the shared screen; GEM.PRG copies
# the drawn tiles to the display.  QEMU's screendump (QMP) must show the bars in their colours,
# the text, and the desktop around them (out\gem0b\screen.png kept); when GEM.PRG ends, the
# console is back.  Then the screen's mode: the person's SCREEN.INF (Settings, Screen) 1280x1024, and
# 640x480 asked (GEM_MODE) giving 800x600, the least (the user, 2026-11-23).
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0b')
GEM = '/System/GEM/libexec/GEM.PRG'

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('gem0b: %-52s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def near(c, want, tol=40):
    return all(abs(a - b) <= tol for a, b in zip(c, want))


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0b: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    draw = gemx.program([os.path.join(REPO, 'tests', 'gem', 'draw.c')], os.path.join(OUT, 'draw'),
                        ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 6, gem=True)
    ssh = base0.ssh
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('virtio-gpu loaded by its alias', re.search(r'^GemX INIT: module virtio_gpu$', m.text(), re.M) is not None)
        check('SSH', base0.ssh_ready())
        r, o = ssh('stat -f "%Su %Sp" /dev/dri/card0; ls /System/Fonts/UNIFONT.OTF /System/GEM/share/themes/tos4.theme')
        check("INIT: the display the person's; the fonts and themes there",
              o.startswith('gate crw-------') and 'UNIFONT.OTF' in o and 'tos4.theme' in o, ' | '.join(o.split('\n')))
        ssh('mkdir -p ~/gemt')
        check('draw copied', gem0a.put(draw, 'gemt/draw'))
        ssh('cd /tmp; rm -f /tmp/draw.done; (%s /X ~/gemt/draw > /tmp/gem.out 2>&1; echo "GEM.PRG ended with $?" >> '
            '/tmp/gem.out) </dev/null >/dev/null 2>&1 &' % GEM)
        o = ''
        for _ in range(60 * base0.SLOW):
            time.sleep(1)
            r, o = ssh('cat /tmp/gem.out')
            if 'DRAW: drawn' in o or 'ended with' in o:
                break
        for l in o.split('\n'):
            if l.startswith(('GEM:', 'DRAW', 'theme')):
                print('  ' + l)
        check('GEM.PRG on the display (KMS); DRAW drew', 'DRAW: drawn' in o and 'GEM: display' in o, o[-300:])
        check('GEM.PRG: atomic modesetting on the primary plane (X7)', 'GEM: atomic modesetting, primary plane' in o,
              o[-300:])
        time.sleep(1.0 * base0.SLOW)                # the copier's next pass
        w, h, px = m.screendump(os.path.join(OUT, 'screen.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'screen.ppm'), os.path.join(OUT, 'screen.png'))
        print('  screendump %dx%d: %s' % (w, h, os.path.join(OUT, 'screen.png')))
        red, green, blue = px(200, 150), px(420, 150), px(640, 150)
        check('the three bars on the display in their colours', near(red, (255, 0, 0)) and near(green, (0, 255, 0)) and
              near(blue, (0, 0, 255)), '%s %s %s' % (red, green, blue))
        ink = sum(1 for y in range(270, 310) for x in range(100, 260) if max(px(x, y)) < 80)
        check('the text drawn in the system font (%d dark pixels)' % ink, ink > 150)
        bg = px(w - 20, h - 20)
        check('the desktop around them, drawn by GEM.PRG', bg != (0, 0, 0) and not near(bg, red), str(bg))
        ssh(': > /tmp/draw.done')
        for _ in range(30 * base0.SLOW):
            r, o = ssh('cat /tmp/gem.out')
            if 'ended with' in o:
                break
            time.sleep(1)
        check('GEM.PRG ended with DRAW, with 0', 'GEM.PRG ended with 0' in o, o[-200:])
        time.sleep(1)
        w2, h2, px2 = m.screendump(os.path.join(OUT, 'after.ppm'))
        check('the console back after GEM.PRG', not near(px2(200, 150), (255, 0, 0)), str(px2(200, 150)))
        # the screen's mode (the user, 2026-11-23): the one chosen in Settings (SCREEN.INF), never under 800x600
        for name, prep, want in (('SCREEN.INF 1280x1024', 'mkdir -p ~/.config/gemx; printf "# Settings\\nmode = 1280x1024'
                                  '\\n" > ~/.config/gemx/SCREEN.INF; ', (1280, 1024)),
                                 ('640x480 asked: 800x600, the least', 'export GEM_MODE=640x480; ', (800, 600))):
            ssh('cd /tmp; rm -f /tmp/draw.done; (%s%s /X ~/gemt/draw > /tmp/gem.out 2>&1; echo "GEM.PRG ended with $?" >> '
                '/tmp/gem.out) </dev/null >/dev/null 2>&1 &' % (prep, GEM))
            for _ in range(60 * base0.SLOW):
                time.sleep(1)
                r, o = ssh('cat /tmp/gem.out')
                if 'DRAW: drawn' in o or 'ended with' in o:
                    break
            for l in o.split('\n'):
                if l.startswith('GEM: display') or 'the least' in l or 'chosen mode' in l:
                    print('  ' + l)
            time.sleep(1.0 * base0.SLOW)
            w3, h3, px3 = m.screendump(os.path.join(OUT, 'mode.ppm'))
            if want == (800, 600):
                base0.png_from_ppm(os.path.join(OUT, 'mode.ppm'), os.path.join(OUT, 'screen-800x600.png'))
            check('%s: GEM.PRG at %dx%d, the display too' % (name, want[0], want[1]),
                  'GEM: display /dev/dri/card0, %dx%d' % want in o and (w3, h3) == want and
                  near(px3(200, 150), (255, 0, 0)), '%dx%d; %s' % (w3, h3, o[-300:]))
            ssh(': > /tmp/draw.done')
            for _ in range(30 * base0.SLOW):
                r, o = ssh('cat /tmp/gem.out')
                if 'ended with' in o:
                    break
                time.sleep(1)
        check('800x600 the least: said so', 'GEM: 640x480 under the least, 800x600: 800x600' in o, o[-300:])
        ssh('rm -f ~/.config/gemx/SCREEN.INF')
        ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0b: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0b: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
