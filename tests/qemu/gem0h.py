# gem0h.py - gate gem0h (X5h): SDL 3 on Gem-X, libSDL3.so.0 with the GEM video driver (GemBSD's N6h
# gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0h.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, SDL's own test programs (SDL's test/, unchanged, built here into ~/sdlt):
#   - without GEM: testver (the version, linked and run), testthread, testatomic, testtimer,
#     testaudioinfo (the dummy driver: audio on ALSA comes later in X5);
#   - under GEM.PRG /X: testdrawchessboard (SDL's renderer into a window, the "gem" video driver,
#     gem/sdl3/SDL_gemvideo.c), then testsprite (sprites moved, frames counted); each drawn on the
#     display (screendump), Escape ending it.
# Screenshots are kept in out\gem0h.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx, pkg  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0h')
GEM = '/System/GEM/libexec/GEM.PRG'
T = '/home/gate/sdlt'
SDL = os.path.join(pkg.SRC, 'sdl3')
VERSION = '3.4.18'
TESTS = {'testver': [], 'testthread': [], 'testatomic': [], 'testtimer': [], 'testaudioinfo': [],
         'testdrawchessboard': [], 'testsprite': ['testutils.c']}
DATA = ('icon.png', 'sample.wav', 'sample.png')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0h: %-76s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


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


def build():
    """SDL's test programs, unchanged, each with SDL's test library (src/test)"""
    tlib = [os.path.join(SDL, 'src', 'test', f) for f in sorted(os.listdir(os.path.join(SDL, 'src', 'test')))
            if f.endswith('.c')]
    flags = ['-std=gnu11', '-w', '-I' + os.path.join(SDL, 'include')]
    progs = {}
    for name, extra in TESTS.items():
        srcs = [os.path.join(SDL, 'test', name + '.c')] + [os.path.join(SDL, 'test', e) for e in extra] + tlib
        progs[name] = gemx.program(srcs, os.path.join(OUT, name), ['-lSDL3', '-lm'], flags=flags)
    return progs


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0h: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    progs = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 14, gem=True)

    def colours(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/sdlt')
        ok = all(gem0a.put(p, 'sdlt/' + n) for n, p in progs.items())
        ok &= all(gem0a.put(os.path.join(SDL, 'test', f), 'sdlt/' + f) for f in DATA)
        check("SDL's test programs and their pictures copied to ~/sdlt", ok)

        # without GEM
        r, out = base0.ssh('cd %s && ./testver 2>&1' % T)
        check('testver: SDL %s linked and run' % VERSION,
              r == 0 and 'Compiled version: ' + VERSION in out and 'Runtime version: ' + VERSION in out, out[-300:])
        for name in ('testthread', 'testatomic', 'testtimer'):
            r, out = base0.ssh('cd %s && ./%s 2>&1; echo "exit $?"' % (T, name), timeout=150)
            open(os.path.join(OUT, name + '.log'), 'w', encoding='utf-8').write(out)
            check('%s: ended well' % name, 'exit 0' in out, out[-300:])
        r, out = base0.ssh('cd %s && SDL_AUDIO_DRIVER=dummy ./testaudioinfo 2>&1; echo "exit $?"' % T)
        open(os.path.join(OUT, 'testaudioinfo.log'), 'w', encoding='utf-8').write(out)
        check("testaudioinfo: SDL's audio drivers listed, the dummy one in use", re.search(r'dummy', out, re.I) and
              'exit 0' in out, out[-300:])

        # under GEM: the "gem" video driver
        start('cd %s; SDL_VIDEO_DRIVER=gem %s /X %s/testdrawchessboard' % (T, GEM, T), '/tmp/chess.out')
        wait_for('/tmp/chess.out', r'programs started')
        time.sleep(4)
        n = colours('chessboard')
        check("testdrawchessboard: SDL's renderer in a GEM window, on the display (%d colours)" % n, n >= 3)
        m.pointer(512, 384)
        m.keys('esc')
        text = wait_for('/tmp/chess.out', r'^GEM: ended')
        check('testdrawchessboard: Escape ended it, GEM.PRG /X with it', re.search(r'^GEM: ended$', text, re.M), text[-400:])

        start('cd %s; SDL_VIDEO_DRIVER=gem %s /X %s/testsprite' % (T, GEM, T), '/tmp/sprite.out')
        wait_for('/tmp/sprite.out', r'programs started')
        time.sleep(4)
        a = colours('sprite1')
        time.sleep(1)
        colours('sprite2')
        p1 = open(os.path.join(OUT, 'sprite1.ppm'), 'rb').read()
        p2 = open(os.path.join(OUT, 'sprite2.ppm'), 'rb').read()
        check('testsprite: sprites drawn and moving (%d colours, the frames differ)' % a, a > 3 and p1 != p2)
        m.pointer(512, 384)
        m.keys('esc')
        text = wait_for('/tmp/sprite.out', r'^GEM: ended')
        fps = re.search(r'([\d.]+) frames per second', text)
        check('testsprite: Escape ended it (%s frames a second)' % (fps.group(1) if fps else '?'),
              re.search(r'^GEM: ended$', text, re.M) and fps, text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0h: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0h: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
