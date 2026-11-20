# tvision0.py - gate tvision0: Turbo Vision (magiblot's tvision, tools/tvision.py) in the Console window
# (the bare-metal edition's tvision64 gate on GemX)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\tvision0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the first person
# over SSH, under GEM.PRG /X, Console.prg /T (/Applications/Console.gbx) runs Turbo Vision's programs on its
# pseudo-terminal (TERM=xterm; the Console says each row it draws, "CONSOLE: row N: ..."):
#   - libtvision.so.0, tvdemo, tvedit, tvhello and tvdemo's help file installed;
#   - tvdemo: its menu bar and its status line drawn (ANSI, GemX's platform layer); Alt+F (ESC f, the
#     xterm's Meta) opens its File menu; a click on its Windows title (the xterm's SGR mouse report)
#     opens that menu; F1 shows its help (/System/share/tvision/demohelp.h32); Alt+X ends it and the Console
#     with it;
#   - tvedit with a file named: words typed in its editor, F2 saves them (read over SSH), Alt+X ends it.
# Screenshots in out\tvision0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'tvision0')
GEM = '/System/GEM/libexec/GEM.PRG'
CONSOLE = '/Applications/Console.gbx/Console.prg'
KEYS = {' ': 'spc', '-': 'minus', '.': 'dot'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('tvision0: %-84s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def start(cmd, out):            # "cd /tmp;" not "cd /tmp &&" (gem0e.py says why)
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def wait_for(out, pattern, secs=60, start=0):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text[start:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def rows(text):
    """the Console's rows as it drew them last: {row: text}"""
    got = {}
    for r, s in re.findall(r'^CONSOLE: row (\d+): (.*)$', text, re.M):
        got[int(r)] = s
    return got


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('tvision0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))      # (the architecture's own firmware variables)
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 27, gem=True)

    def shot(name):
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        os.remove(p)

    def type_text(text):
        for ch in text:
            keys = (['shift', ch.lower()] if ch.isupper() else [ch]) if ch.isalnum() else [KEYS[ch]]
            m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
            time.sleep(0.12)

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        r, out = base0.ssh('ls /System/lib/libtvision.so.0 /System/bin/tvdemo /System/bin/tvedit /System/bin/tvhello '
                           '/System/share/tvision/demohelp.h32', timeout=30)
        check('libtvision.so.0, tvdemo, tvedit, tvhello and the help file installed', r == 0, out)

        # tvdemo in a Console window
        log = '/tmp/tvdemo.out'
        start('%s /X %s +/T +/System/bin/tvdemo' % (GEM, CONSOLE), log)
        text = wait_for(log, r'^CONSOLE: row \d+: .*Alt-X')
        cells = re.search(r'^CONSOLE: cells at (\d+),(\d+), (\d+) by (\d+), each (\d+)x(\d+)', text, re.M)
        rw = rows(text)
        bar = next((s for s in rw.values() if 'File' in s and 'Windows' in s and 'Options' in s), '')
        status = next((s for s in rw.values() if 'Alt-X' in s), '')
        check("tvdemo: its menu bar and status line drawn (%r, %r)" % (bar.strip(), status.strip()), bar and status,
              text[-600:])
        time.sleep(2)
        shot('tvdemo')
        m.pointer(int(cells.group(1)) + 200 if cells else 300, int(cells.group(2)) + 200 if cells else 300)

        n0 = len(text)
        m.keys('alt', 'f')                  # the Console's Alt and a letter: ESC f (xterm's Meta)
        text = wait_for(log, r'^CONSOLE: row \d+: .*Change Dir', 20, n0)
        check('Alt+F: its File menu open (Open..., Change Dir...)', re.search(r'Change Dir', text[n0:]), text[-500:])
        time.sleep(1)
        shot('tvdemo-file')
        m.keys('esc')
        time.sleep(1)

        # the mouse: a click on the bar's Windows title, as the Console reports it (SGR, 1006)
        bar_row = next((r for r, s in rows(text).items() if 'Windows' in s and 'Options' in s), 0)
        col = rows(text).get(bar_row, '').find('Windows')
        n0 = len(text)
        if cells and col >= 0:
            cx, cy, cw, ch = int(cells.group(1)), int(cells.group(2)), int(cells.group(5)), int(cells.group(6))
            m.pointer(cx + (col + 2) * cw + cw // 2, cy + bar_row * ch + ch // 2)
            time.sleep(0.3)
            m.pointer(cx + (col + 2) * cw + cw // 2, cy + bar_row * ch + ch // 2, click='left')
        text = wait_for(log, r'^CONSOLE: row \d+: .*(Tile|Cascade)', 20, n0)
        check('a click on its Windows title: that menu open (Tile, Cascade) -- the mouse an xterm\'s',
              re.search(r'Tile|Cascade', text[n0:]), text[-500:])
        time.sleep(1)
        shot('tvdemo-windows')
        m.keys('esc')
        time.sleep(1)

        n0 = len(text)
        m.keys('f1')                        # its help: demohelp.h32 from /System/share/tvision
        text = wait_for(log, r'^CONSOLE: row \d+: .*Help', 20, n0)
        check('F1: its help window (/System/share/tvision/demohelp.h32)',
              re.search(r'Help', text[n0:]) and 'Could not open help file' not in text[n0:], text[-500:])
        time.sleep(1)
        shot('tvdemo-help')
        m.keys('esc')
        time.sleep(1)
        m.keys('alt', 'x')
        text = wait_for(log, r'^GEM: ended', 30)
        check('Alt+X: tvdemo ended, the Console and GEM.PRG /X with it',
              re.search(r'^CONSOLE: ended, /System/bin/tvdemo, 0$', text, re.M) and re.search(r'^GEM: ended', text, re.M),
              text[-400:])

        # tvedit with a file: words typed, F2 saves them
        base0.ssh('rm -f /tmp/tv.txt', timeout=30)
        log = '/tmp/tvedit.out'
        start('%s /X %s +/T +/System/bin/tvedit +/tmp/tv.txt' % (GEM, CONSOLE), log)
        text = wait_for(log, r'^CONSOLE: row \d+: .*tv\.txt')
        check('tvedit: its editor window for /tmp/tv.txt', re.search(r'tv\.txt', text), text[-500:])
        time.sleep(2)
        type_text('GemX tvision')
        time.sleep(1)
        shot('tvedit')
        m.keys('f2')
        time.sleep(2)
        r, saved = base0.ssh('cat /tmp/tv.txt', timeout=30)
        check('F2: the words typed saved (%r)' % saved[:40], 'GemX tvision' in saved, saved[-200:])
        m.keys('alt', 'x')
        text = wait_for(log, r'^GEM: ended', 30)
        check('Alt+X: tvedit ended', re.search(r'^GEM: ended', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('tvision0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('tvision0: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
