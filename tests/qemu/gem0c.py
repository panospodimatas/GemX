# gem0c.py - gate gem0c (X5c): the keys and the mouse, GEM.PRG's own, from evdev (GemBSD's N6c gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0c.py [DISK]
#
# A copy of the base0 disk boots with a display and QEMU's virtio keyboard and tablet; over SSH,
# as the first person: GEM.PRG /X ~/gemt/input.  INPUT says what it waits for ("INPUT: want
# ..."); this types it or points there over QMP.  GEM.PRG reads evdev and gives INPUT GEM's key
# words -- the US layout, then the German one from DE.KBD when INPUT puts DE in force -- and the
# mouse where it was pointed, a click there.  A screendump with the cursor at (200, 100) is kept
# (out\gem0c\screen.png).
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0c')
GEM = '/System/GEM/libexec/GEM.PRG'
# what INPUT asks for: QMP's qcodes
KEYS = {'a': ('a',), 'shift a': ('shift', 'a'), 'ctrl c': ('ctrl', 'c'), 'f1': ('f1',), 'up': ('up',),
        'kp_7': ('kp_7',), 'end': ('end',), 'y': ('y',), 'esc': ('esc',)}

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('gem0c: %-52s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0c: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    prog = gemx.program([os.path.join(REPO, 'tests', 'gem', 'input.c')], os.path.join(OUT, 'input'),
                        ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 8, gem=True)
    ssh = base0.ssh
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, o = ssh('ls /System/GEM/share/keymaps | wc -l; stat -f "%Su" /dev/input/event0 /dev/input/event1')
        lines = o.split('\n')
        check("the layouts on the slot; the keyboard and tablet the person's",
              lines and lines[0].strip().isdigit() and int(lines[0]) >= 20 and lines[1:3] == ['gate', 'gate'], ' | '.join(lines))
        ssh('mkdir -p ~/gemt')
        check('input copied', gem0a.put(prog, 'gemt/input'))
        ssh('cd /tmp; rm -f /tmp/corner.done; (%s /X ~/gemt/input > /tmp/gem.out 2>&1; echo "GEM.PRG ended with $?" >> '
            '/tmp/gem.out) </dev/null >/dev/null 2>&1 &' % GEM)
        seen, o, t0 = set(), '', time.time()
        while time.time() - t0 < 240:
            r, o = ssh('cat /tmp/gem.out')
            if 'ended with' in o:
                break
            wants = [l[len('INPUT: want '):].strip() for l in o.split('\n') if l.startswith('INPUT: want ')]
            fresh = [(i, w) for i, w in enumerate(wants) if (i, w) not in seen]
            if not fresh:
                time.sleep(0.5)
                continue
            i, w = fresh[0]
            seen.add((i, w))
            time.sleep(0.3)
            if w in KEYS:
                m.keys(*KEYS[w])
            elif w == 'mouse to 0 0':
                m.pointer(40, 40)               # (Linux drops an absolute event equal to the last: QEMU's starts at 0, 0)
                m.pointer(0, 0)
                time.sleep(0.3)
                ssh(': > /tmp/corner.done')
            elif w == 'mouse to 200 100, click':
                m.pointer(200, 100)
                time.sleep(0.5)
                m.screendump(os.path.join(OUT, 'screen.ppm'))
                base0.png_from_ppm(os.path.join(OUT, 'screen.ppm'), os.path.join(OUT, 'screen.png'))
                m.pointer(200, 100, click='left')
        lines = o.replace('\r', '').split('\n')
        for l in lines:
            if l.startswith(('INPUT =', 'GEM:')) or 'FAIL' in l:
                print('  ' + l)
        oks = sum(1 for l in lines if l.startswith('GEM0C ok'))
        check('INPUT: every check (%d), GEM.PRG ended with 0' % oks,
              not [l for l in lines if l.startswith('GEM0C FAIL')] and oks >= 13 and 'GEM.PRG ended with 0' in o, o[-400:])
        check('GEM.PRG took the German layout from DE.KBD', 'GEM: keyboard DE' in o, o[-200:])
        ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0c: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0c: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
