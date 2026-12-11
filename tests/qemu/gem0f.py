# gem0f.py - gate gem0f (X5f): the Desktop, with volumes, started by GEM.PRG and by sessiond
# (the NetBSD edition's N6f gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0f.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet.  First,
# as the first person over SSH, GEM.PRG /X starts the Desktop (/System/GEM/libexec/Desktop.axf/
# Desktop.prg, its gates' /T):
#   - TOS4, the theme; the icon theme's pictures all read; the dock's pictures each its own; the dock begins
#     with the Desktop, the Assistant (Mentor's owl, X21) and the Console; a click on the Assistant says that
#     Mentor is not here yet;
#   - the desktop's icons: the volumes GemX (/), Home, Applications, Atari C: (~/Atari, D31) and the Trash, in place of
#     the ST's drives;
#   - a double click on GemX opens a window of / -- D26's four root names alone; ^W closes it;
#   - a double click on Home opens the person's folder (Documents, Downloads ...);
#   - a double click on Applications: the Console listed, its own icon, not the Desktop (GEM's
#     own, /System/GEM/libexec/Desktop.axf).
# Then INIT is told "gem on" (an admin's: GEM.OFF away) and the machine started again: INIT starts
# sessiond, which starts GEM.PRG as the gate person (LOGIN.INF's autologin), GEM the Desktop, its
# output in /var/log/gem.log; Calc, the desk accessory GEM.PRG starts, runs and is not on the
# dock.  Screenshots are kept in out\gem0f.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0f')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
# the session's programs: "USER PROGRAM" for each process whose program the person may read
PROCS = ('for p in /proc/[0-9]*; do e=$(readlink $p/exe 2>/dev/null) && echo "$(stat -f %Su $p) $e"; done')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0f: %-72s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def start(cmd, out):            # "cd /tmp;" not "cd /tmp &&" (gem0e.py says why)
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def wait_for(out, pattern, secs=90):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def dclick(m, x, y):
    m.pointer(x, y)
    for _ in range(2):              # each press and release its own report: one QMP call each
        for down in (True, False):
            m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
            time.sleep(0.03)


def shot(m, name):
    img = m.screendump(os.path.join(OUT, name + '.ppm'))
    base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
    return img


def colours(img):
    w, h, px = img
    return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))


def up(m, what):
    check('%s: INIT ready' % what, m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
    check('%s: SSH' % what, base0.ssh_ready())


def desktop_by_ssh(m):
    base0.ssh('mkdir -p ~/Atari/GAMES', timeout=30)     # (C:'s window: a folder in it)
    start('%s /X %s +/T' % (GEM, DESKTOP), '/tmp/desk.out')
    text = wait_for('/tmp/desk.out', r'^DESKTOP: \d+ icons, the dock|^GEM: ended')
    time.sleep(2)
    for l in text.split('\n'):
        if l.startswith(('GEM: theme', 'DESKTOP: icon theme', 'DESKTOP: the dock')):
            print('  ' + l.rstrip())
    check('GEM.PRG: TOS4, the theme', re.search(r'^GEM: theme tos4', text, re.M | re.I), text[-400:])
    mt = re.search(r'^DESKTOP: icon theme (\w+), (\d+) of (\d+) icons', text, re.M)
    check("the Desktop: TOS4's own icon set, its pictures read (%s)" % (mt.group(0)[9:] if mt else '-'),
          mt and mt.group(1) == 'TOS4' and mt.group(2) == mt.group(3) and int(mt.group(3)) > 0, text[-400:])
    pics = re.findall(r"^DESKTOP: the dock's pictures: (.*)$", text, re.M)
    check('the dock: each its own picture (%s)' % (pics[-1] if pics else '-'),
          pics and 'program' not in pics[-1] and 'drawn' not in pics[-1])
    # X21: the Assistant right after the Desktop (the bee), Mentor's owl its picture; a click says not here yet
    docks = re.findall(r'^DESKTOP: the dock at y (\d+): (.*)$', text, re.M)
    slots = [re.match(r'(.*) (\d+)$', p.strip()) for p in docks[-1][1].split(' | ')] if docks else []
    names = [s.group(1) for s in slots if s]
    check('the dock: the Desktop, the Assistant, the Console first (%s)' % ', '.join(names[:4]),
          names[:3] == ['Desktop', 'Assistant', 'Console'])
    check("the Assistant's picture: Mentor's owl", pics and 'Assistant the owl' in pics[-1])
    check("the Desktop's picture, the dock's first: the space bee (2026-12-11)",
          pics and pics[-1].strip().startswith('Desktop the space bee'))
    if len(names) > 1 and names[1] == 'Assistant':
        m.pointer(int(slots[1].group(2)), int(docks[-1][0]))
        for down in (True, False):
            m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
            time.sleep(0.03)
        t = wait_for('/tmp/desk.out', r'^DESKTOP: the Assistant: not here yet', secs=20)
        check('a click on the Assistant: Mentor not here yet, said',
              re.search(r'^DESKTOP: the Assistant: not here yet', t, re.M), t[-300:])
        time.sleep(1)
        shot(m, 'desktop-assistant')
        m.keys('ret')                           # the alert's OK
        time.sleep(1)
    icons = dict((n, (int(x), int(y))) for n, x, y in re.findall(r'^DESKTOP: icon (.+) at (\d+),(\d+)$', text, re.M))
    check("the desktop's icons: the volumes GemX, Home, Applications, Atari C: and the Trash (%s)" % ', '.join(icons),
          all(n in icons for n in ('GemX', 'Home', 'Applications', 'Atari C:', 'Trash')))
    n = colours(shot(m, 'desktop'))
    check('the Desktop drawn on the display (%d colours)' % n, n > 16)
    if 'GemX' in icons:
        dclick(m, *icons['GemX'])
        text = wait_for('/tmp/desk.out', r'^DESKTOP: window \d+ opened: /, ', secs=20)
        mw = re.search(r'^DESKTOP: window (\d+) opened: /, (\d+) items', text, re.M)
        items = re.findall(r'^DESKTOP: window \d+ item (\S+) at', text, re.M)
        check('a double click on GemX: a window of /, the four root names alone (%s)' % ', '.join(items[:20]),
              mw and int(mw.group(2)) == 4 and sorted(items) == ['Applications', 'Media', 'System', 'home'],
              mw.group(0) if mw else text[-300:])
        time.sleep(1)
        shot(m, 'desktop-root')
        m.keys('ctrl', 'w')                     # Close top window (^W)
        text = wait_for('/tmp/desk.out', r'^DESKTOP: a window closed, 0 open', secs=20)
        check('^W closed the window', re.search(r'^DESKTOP: a window closed, 0 open', text, re.M))
    if 'Home' in icons:
        dclick(m, *icons['Home'])
        text = wait_for('/tmp/desk.out', r'^DESKTOP: window \d+ opened: /home/gate/', secs=20)
        after = re.split(r'^DESKTOP: window \d+ opened: /home/gate/.*$', text, flags=re.M)
        items = re.findall(r'^DESKTOP: window \d+ item (\S+) at', after[-1], re.M) if len(after) > 1 else []
        check("a double click on Home: the person's folder, Documents and Downloads in it (%s)" % ', '.join(items[:12]),
              len(after) > 1 and 'Documents' in items and 'Downloads' in items, text[-300:])
        time.sleep(1)
        shot(m, 'desktop-home')
        m.keys('ctrl', 'w')
        wait_for('/tmp/desk.out', r'^DESKTOP: a window closed, 0 open', secs=20)
    if 'Atari C:' in icons:                    # GEM68's C: (D31): ~/Atari
        dclick(m, *icons['Atari C:'])
        text = wait_for('/tmp/desk.out', r'^DESKTOP: window \d+ opened: /home/gate/Atari/', secs=20)
        after = re.split(r'^DESKTOP: window \d+ opened: /home/gate/Atari/.*$', text, flags=re.M)
        items = re.findall(r'^DESKTOP: window \d+ item (\S+) at', after[-1], re.M) if len(after) > 1 else []
        check("a double click on Atari C:: a window of ~/Atari, GEM68's C: (%s)" % ', '.join(items[:12]),
              len(after) > 1 and 'GAMES' in items, text[-300:])
        time.sleep(1)
        shot(m, 'desktop-atari')
        m.keys('ctrl', 'w')
        wait_for('/tmp/desk.out', r'^DESKTOP: a window closed, 0 open', secs=20)
    if 'Applications' in icons:
        dclick(m, *icons['Applications'])
        text = wait_for('/tmp/desk.out', r'^DESKTOP: window \d+ opened: /Applications', secs=20)
        after = re.split(r'^DESKTOP: window \d+ opened: /Applications.*$', text, flags=re.M)
        items = re.findall(r'^DESKTOP: window \d+ item (\S+) at', after[-1], re.M) if len(after) > 1 else []
        check('Applications lists the Console, not the Desktop (%s)' % ', '.join(items[:20]),
              any(re.match(r'console', n, re.I) for n in items) and not any(re.match(r'desktop', n, re.I) for n in items))
        bundles = re.findall(r"^DESKTOP: window \d+ bundle (\S+): (.*), (its own|a program's) icon$", after[-1], re.M)
        check("every application its own icon, its name its NAME.inf's (%s)" % '; '.join('%s: %s' % b[:2] for b in bundles),
              bundles and all(b[2] == 'its own' for b in bundles))
        time.sleep(1)
        shot(m, 'desktop-apps')
    base0.ssh('for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in *Desktop.prg) kill ${p#/proc/};; esac; done',
              timeout=30)
    wait_for('/tmp/desk.out', r'^GEM: ended|^GEM: quit', secs=30)


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0f: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 11, gem=True)
    try:
        up(m, 'GEM.OFF')
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        desktop_by_ssh(m)
        r, o = base0.ssh('/System/libexec/init gem on')
        check('INIT: "gem on" from an admin (GEM.OFF away)', r == 0 and 'ok' in o, o)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()

    # sessiond's start
    m = base0.Machine(disk, 12, gem=True)
    try:
        up(m, 'GEM on')
        check("INIT's sessiond started GEM.PRG as the gate person (LOGIN.INF's autologin)",
              m.wait_for(r'^GemX SESSION: GEM started as gate$', 60))
        text = wait_for('/var/log/gem.log', r'^DESKTOP: \d+ icons, the dock')
        check('GEM.PRG under sessiond started the Desktop (/var/log/gem.log)',
              re.search(r'^DESKTOP: \d+ icons, the dock', text, re.M), text[-400:])
        time.sleep(4)
        r, procs = base0.ssh(PROCS, timeout=30)
        mine = [l for l in procs.split('\n') if l.startswith('gate ')]
        check('GEM.PRG, Desktop.prg and CALC.PRG run as the person',
              all(any(l.endswith(p) for l in mine) for p in ('/GEM.PRG', '/Desktop.prg', '/CALC.PRG')), procs[-400:])
        r, log = base0.ssh('cat /var/log/gem.log', timeout=30)
        docks = re.findall(r'^DESKTOP: the dock at y \d+: (.*)$', log, re.M)
        check('Calc is a desk accessory, not on the dock (%s)' % (docks[-1] if docks else '-'),
              docks and not any(re.search(r'\bcalc', d, re.I) for d in docks), log[-400:])
        r, o = base0.ssh('echo $GEMX_GLOBAL_FD; ls -l /proc/$(for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) '
                         'in */Desktop.prg) echo ${p#/proc/};; esac; done | head -1)/fd/9', timeout=30)
        check("the session's global memory: a memfd in the Desktop (fd 9, GEMX_GLOBAL_FD)", 'memfd:gemx-global' in o, o)
        time.sleep(2)
        n = colours(shot(m, 'desktop-session'))
        check('the Desktop on the display after the start (%d colours)' % n, n > 16)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0f: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0f: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
