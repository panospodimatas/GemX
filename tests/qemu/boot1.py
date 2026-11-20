# boot1.py - the boot screen (init/bootscreen.c, tools/bootimage.py): shown while the machine starts,
# ended by INIT at "ready" with GEM off, handed over to GEM.PRG with GEM on
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\boot1.py [DISK]          (base0's disk: tools\mkdisk.py base0)
#
# base0's machine with a display (virtio-gpu, QMP), GEM off (base0's GEM.OFF):
#   - at start-up: bootscreen on the GPU's card, at its mode, before "ready", ended by INIT (GEM off);
#   - over SSH (the display the gate person's with GEM off): bootscreen again, the screen dumped and
#     compared with boot.img fitted to the mode as bootscreen fits it (aspect kept, nearest pixels,
#     centred on black);
#   - the hand-over: GEM.PRG started on top of it opens the display (bootscreen gave up master), draws,
#     and bootscreen ends by itself once GEM.PRG's framebuffer is on the CRTC.
# The screen as boot1\bootscreen.png.
import os, re, shutil, struct, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, bootimage, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'boot1')
GEM = '/System/GEM/libexec/GEM.PRG'
BOOTSCREEN = '/System/libexec/bootscreen'

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('boot1: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def expected():
    """boot.img's pixels (RGB) and a function: the colour bootscreen puts at (x, y) on a W x H mode."""
    img = bootimage.make()
    iw, ih = struct.unpack('<II', img[8:16])
    px = zlib.decompress(img[16:])

    def at(x, y, w, h):
        dw, dh = w, ih * w // iw
        if dh > h:
            dh, dw = h, iw * h // ih
        ox, oy = (w - dw) // 2, (h - dh) // 2
        if not (ox <= x < ox + dw and oy <= y < oy + dh):
            return (0, 0, 0)
        sx, sy = (x - ox) * iw // dw, (y - oy) * ih // dh
        b, g, r, _ = px[(sy * iw + sx) * 4:(sy * iw + sx) * 4 + 4]
        return (r, g, b)
    return at


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('boot1: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    at = expected()
    gemx.gem()
    draw = gemx.program([os.path.join(REPO, 'tests', 'gem', 'draw.c')], os.path.join(OUT, 'draw'),
                        ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 21, gem=True)
    ssh = base0.ssh
    try:
        ready = m.wait_for(r'INIT: ready$', 120 * base0.SLOW)
        t = m.text()
        check('INIT ready', ready, '%.1f s' % (time.time() - m.t0))
        b = re.search(r'^bootscreen: (/dev/dri/card\d+) (\d+)x(\d+)$', t, re.M)
        r_at = t.find('INIT: ready')
        check('at start-up: bootscreen on the GPU\'s card, before "ready"', b and 0 <= b.start() < r_at,
              b.group(0) if b else 'no bootscreen line')
        check('no bootscreen failure on the console', not re.search(r'^bootscreen: (no |.*refused)', t, re.M))
        check('SSH', base0.ssh_ready())
        r, o = ssh('ls -l %s /System/share/boot/boot.img' % BOOTSCREEN)
        check('bootscreen and boot.img in the slot', r == 0 and 'boot.img' in o, o)

        # bootscreen again, the gate person's (the display theirs with GEM off), the screen compared
        r, pid = ssh('(%s > /tmp/bs.out 2>&1 &) ; sleep 1; for p in /proc/[0-9]*; do '
                     'grep -qs bootscreen $p/comm && echo ${p#/proc/}; done' % BOOTSCREEN)
        pid = pid.strip().split('\n')[0] if pid.strip() else ''
        time.sleep(2.0 * base0.SLOW)
        w, h, px = m.screendump(os.path.join(OUT, 'screen.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'screen.ppm'), os.path.join(OUT, 'bootscreen.png'))
        print('  screendump %dx%d: %s' % (w, h, os.path.join(OUT, 'bootscreen.png')))
        pts = [(x, y) for y in range(8, h, max(1, h // 24)) for x in range(8, w, max(1, w // 32))]
        good = sum(1 for x, y in pts if all(abs(a - b) <= 24 for a, b in zip(px(x, y), at(x, y, w, h))))
        check('the screen is boot.img fitted to %dx%d (%d of %d points)' % (w, h, good, len(pts)),
              good >= len(pts) * 0.97)
        r, o = ssh('cat /tmp/bs.out')
        check('bootscreen said its card and mode', re.search(r'^bootscreen: /dev/dri/card\d+ %dx%d$' % (w, h), o, re.M), o)

        # the hand-over: GEM.PRG on top of it, bootscreen gone by itself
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
        check('GEM.PRG opened the display bootscreen showed; DRAW drew', 'DRAW: drawn' in o and 'GEM: display' in o,
              o[-300:])
        gone = False
        for _ in range(10 * base0.SLOW):
            if not pid or ssh('test -d /proc/%s' % pid)[0] != 0:
                gone = True
                break
            time.sleep(1)
        check('bootscreen ended by itself once GEM.PRG\'s screen was up', pid and gone, 'pid %s' % (pid or '-'))
        time.sleep(1.0 * base0.SLOW)
        w2, h2, px2 = m.screendump(os.path.join(OUT, 'gem.ppm'))
        check("GEM.PRG's screen on the display (DRAW's red bar)", all(abs(a - b) <= 40 for a, b in
                                                                     zip(px2(200, 150), (255, 0, 0))), str(px2(200, 150)))
        ssh(': > /tmp/draw.done')
    finally:
        m.kill()
    print('boot1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('boot1: PASSED (the screen in %s)' % os.path.join(OUT, 'bootscreen.png'))


if __name__ == '__main__':
    main(sys.argv[1:])
