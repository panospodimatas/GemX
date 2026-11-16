# app1.py - gate app1 (X8b): applications installed and run from the Desktop (GemBSD's .gbx gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app1.py [DISK]
#
# Long names ("My big application.gbx", "My big program.prg": mixed case, spaces), bundles .gbx, installed
# and run from the Desktop; the shell's side is app0's, whose bundles() makes the applications
# (tests/gem/gbxhello.c's program: each run adds "GBXHELLO: running as PATH" to /tmp/gbxhello.log).  A copy
# of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the gate person (an
# admin), the gates' bundle key in ~/.config/gemx/keys:
#   - HELLO.GBX, an old 8.3 bundle, installed beforehand with appinst; "My big application.gbx" and
#     "My big program.prg" in the person's home;
#   - GEM.PRG /X the Desktop (/T, GEMTRACE: where items, alerts' buttons and the password's field are): Home's
#     window lists both long names whole;
#   - "My big application.gbx" double-clicked: an application not installed -- Cancel, Open or Install asked;
#     Install, an admin's password typed: admind installs it, /Applications/My big application.gbx;
#   - "My big program.prg" dragged onto Applications' icon: not signed, Install chosen: admind installs it as
#     "My big program.gbx/My big program.prg";
#   - the Desktop started again, the dock keeping "My big application" (DESKTOP.INF's DOCK=): Applications'
#     window shows the three bundles with their own names (NAME.INF's "My big application", the stem as it is
#     "My big program", HELLO.GBX's "Hello") beside the system's, every bundle .gbx;
#   - each run by a double click there, "My big application" again from the dock: /tmp/gbxhello.log has the
#     two long paths and the 8.3 one.
# Screenshots (Applications' window, each alert) are kept in out\app1.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import mkgbx  # noqa: E402
import app0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app1')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.gbx/Desktop.prg'
PW = app0.PW
BIG_APP, BIG_PRG = app0.BIG_APP, app0.BIG_PRG
APPS = '/Applications'
HOME = '/home/gate'
KEYS = {' ': 'spc', '-': 'minus'}
PIDS = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in *%s) echo ${p#/proc/};; esac; done'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app1: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app1: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    prog = gemx.program([os.path.join(REPO, 'tests', 'gem', 'gbxhello.c')], os.path.join(OUT, 'gbxhello'))
    app0.OUT = OUT
    apps = app0.bundles(prog)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 30, gem=True)
    shots = [0]
    desk = ['/tmp/desk1.out']

    def log_text():
        return base0.ssh('cat %s' % desk[0], timeout=30)[1]

    def wait_for(pattern, secs=60, count=1, after=0):
        text = ''
        for _ in range(secs):
            text = log_text()
            if len(re.findall(pattern, text[after:], re.M)) >= count:
                break
            time.sleep(1)
        open(os.path.join(OUT, os.path.basename(desk[0]) + '.log'), 'w', encoding='utf-8').write(text)
        return text

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))

    def dclick(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        for _ in range(2):
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                time.sleep(0.03)

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        m.pointer(x, y, click='left')

    def drag(x0, y0, x1, y1):
        m.pointer(x0, y0)
        time.sleep(0.2)
        m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': True, 'button': 'left'}}])
        time.sleep(1.2)         # past the double click's time: the press reported where it was, on the icon
        for k in range(1, 5):
            m.pointer(x0 + (x1 - x0) * k // 4, y0 + (y1 - y0) * k // 4)
        time.sleep(0.4)
        m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': False, 'button': 'left'}}])
        time.sleep(0.3)

    def type_text(text):
        for ch in text:
            keys = (['shift', ch.lower()] if ch.isupper() else [ch]) if ch.isalnum() else [KEYS[ch]]
            m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
            time.sleep(0.12)

    def alert(text, after, label):
        """the last alert after `after`: its buttons' names, and label's middle (None if it has none); a
        screenshot of it"""
        found = re.findall(r'^AES: alert button \d+ "\s*(.*?)\s*" at (\d+),(\d+) (\d+)x(\d+)$', text[after:], re.M)
        if not found:
            return [], None
        ones = [i for i, l in enumerate(re.findall(r'^AES: alert button (\d+) ', text[after:], re.M)) if l == '1']
        mine = found[ones[-1]:] if ones else found
        shots[0] += 1
        shot('alert%d' % shots[0])
        at = next(((int(x) + int(w) // 2, int(y) + int(h) // 2) for n, x, y, w, h in mine if n == label), None)
        return [f[0] for f in mine], at

    def window_items(text, path):
        """the last window opened on path: {item name: (x, y)}, {bundle name: its label}"""
        parts = re.split(r'^DESKTOP: window \d+ opened: %s/?,.*$' % re.escape(path), text, flags=re.M)
        if len(parts) < 2:
            parts = re.split(r'^DESKTOP: window \d+ opened: %s/?\b.*$' % re.escape(path), text, flags=re.M)
        if len(parts) < 2:
            return {}, {}
        after = parts[-1]
        items = {n: (int(x), int(y)) for n, x, y in re.findall(r'^DESKTOP: window \d+ item (.+) at (\d+),(\d+)$',
                                                                after, re.M)}
        labels = dict(re.findall(r'^DESKTOP: window \d+ bundle (.+?): (.*), (?:its own|a program\'s) icon$',
                                 after, re.M))
        return items, labels

    def runs():
        return base0.ssh('cat /tmp/gbxhello.log 2>/dev/null', timeout=30)[1]

    def start_desktop(name):
        desk[0] = '/tmp/%s.out' % name
        base0.ssh('cd /tmp; (GEMTRACE=1 %s /X %s +/T > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP, desk[0]),
                  timeout=30)
        wait_for(r'^DESKTOP: \d+ icons, the dock', secs=90)
        text = wait_for(r'^DESKTOP: icon Applications at', secs=30)     # once the desk is drawn
        time.sleep(1)
        return text, dict((n, (int(x), int(y))) for n, x, y in
                          re.findall(r'^DESKTOP: icon (.+) at (\d+),(\d+)$', text, re.M))

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        pub = open(os.path.splitext(mkgbx.gate_key())[0] + '.pub', 'rb').read()
        ok = app0.put(pub, HOME + '/.config/gemx/keys/GATE.PEM') and \
            app0.send({'HELLO.GBX': apps['HELLO.GBX']}, dest='/tmp/app') and \
            app0.send({BIG_APP + '.gbx': apps[BIG_APP + '.gbx'], BIG_PRG + '.prg': apps[BIG_PRG + '.prg']}, dest=HOME)
        code, out = app0.appinst('-q /tmp/app/HELLO.GBX')
        check('HELLO.GBX (an 8.3 bundle) installed beforehand with appinst', ok and code == 0, out)

        text, icons = start_desktop('desk1')
        check('the Desktop: Home and Applications on the desk', 'Home' in icons and 'Applications' in icons,
              text[-400:])
        if 'Home' not in icons or 'Applications' not in icons:
            sys.exit('app1: FAILED: no Home or Applications icon')

        # Home's window: both long names whole
        dclick(*icons['Home'])
        text = wait_for(r'^DESKTOP: window \d+ opened: %s' % HOME, secs=20)
        items, labels = window_items(text, HOME)
        check('Home\'s window: "%s.gbx" (its label "%s") and "%s.prg", their long names whole'
              % (BIG_APP, BIG_APP, BIG_PRG),
              BIG_APP + '.gbx' in items and BIG_PRG + '.prg' in items and labels.get(BIG_APP + '.gbx') == BIG_APP,
              ', '.join(items) + ' | ' + repr(labels))

        # "My big application.gbx" double-clicked: Cancel, Open or Install; Install, an admin's password
        if BIG_APP + '.gbx' in items:
            at = len(text)
            dclick(*items[BIG_APP + '.gbx'])
            text = wait_for(r'^AES: alert button \d+ ', secs=20, after=at)
            names, b = alert(text, at, 'Install')
            check('a bundle not installed, double-clicked: Cancel, Open or Install asked (%s)' % ', '.join(names),
                  names == ['Cancel', 'Open', 'Install'], text[at:])
            if b:
                click(*b)
                text = wait_for(r'^DESKTOP: password asked', secs=30, after=at)
                if re.search(r'^DESKTOP: password asked', text[at:], re.M):
                    time.sleep(0.5)
                    shots[0] += 1
                    shot('alert%d' % shots[0])
                    type_text(PW)
                    m.keys('ret')
                text = wait_for(r'^DESKTOP: install .* by admind: ', secs=90, after=at)
            else:
                m.keys('ret')                       # an alert not asked for: away
            r, ls = base0.ssh("ls '%s/%s.gbx'" % (APPS, BIG_APP), timeout=30)
            check("Install: admind installed it (the admin's password typed), %s/%s.gbx" % (APPS, BIG_APP),
                  re.search(r'^DESKTOP: install .*%s by admind: 0 ' % re.escape(BIG_APP + '.gbx'), text[at:], re.M)
                  is not None and '%s.prg' % BIG_APP in ls, text[at:] + ls)
            time.sleep(1)
            text = log_text()
            if re.search(r'^AES: alert button', text[at:].split('by admind:')[-1], re.M):
                m.keys('ret')                       # "... is installed." OK
                time.sleep(1)

        # "My big program.prg" dragged onto Applications: not signed, Install
        if BIG_PRG + '.prg' in items:
            # Home's window may cover Applications' icon: moved down by its title bar first (its items with it)
            win = re.findall(r'^AES: DESKTOP\s+window \d+ at (\d+),(\d+) (\d+)x(\d+)$', log_text(), re.M)
            wx, wy, ww, wh = (int(v) for v in win[-1]) if win else (24, 35, 682, 471)
            down = 280
            drag(wx + ww // 2, wy + 9, wx + ww // 2, wy + 9 + down)
            time.sleep(1)
            px, py = items[BIG_PRG + '.prg']
            at = len(log_text())
            drag(px, py + down, *icons['Applications'])
            text = wait_for(r'^AES: alert button \d+ ', secs=60, after=at)
            names, b = alert(text, at, 'Install')
            if b:
                click(*b)
                text = wait_for(r'^DESKTOP: install .*%s by admind: \d+ ' % re.escape(BIG_PRG + '.prg'), secs=90,
                                count=2, after=at)
            elif names:
                m.keys('ret')
            r, ls = base0.ssh("ls '%s/%s.gbx'" % (APPS, BIG_PRG), timeout=30)
            check('"%s.prg" dragged onto Applications: not signed, Install chosen, installed as "%s.gbx/%s.prg"'
                  % (BIG_PRG, BIG_PRG, BIG_PRG), b is not None and '%s.prg' % BIG_PRG in ls, text[at:] + ls)

        # the Desktop again, the dock keeping "My big application" (its .prg there now)
        base0.ssh("mkdir -p ~/.config/gemx; printf 'DOCK=%s/%s.gbx/%s.prg\\r\\n' >> ~/.config/gemx/DESKTOP.INF"
                  % (APPS, BIG_APP, BIG_APP), timeout=30)
        for p in base0.ssh(PIDS % 'Desktop.prg', timeout=30)[1].split():
            base0.ssh('kill -TERM %s' % p, timeout=20)
        wait_for(r'^GEM: ended', secs=30)
        time.sleep(2)
        first = icons
        text, icons = start_desktop('desk2')
        icons = icons or first
        docks = re.findall(r'^DESKTOP: the dock at y (\d+):(.*)$', text, re.M)
        dock = {}
        if docks:
            for part in docks[-1][1].split(' | '):
                mm = re.match(r'^\s*(.+) (\d+)$', part)
                if mm:
                    dock[mm.group(1)] = int(mm.group(2))
        check('the dock keeps "%s" (NAME.INF\'s name)' % BIG_APP, BIG_APP in dock, repr(dock))

        # Applications: the three bundles with their names
        dclick(*icons['Applications'])
        text = wait_for(r'^DESKTOP: window \d+ opened: /Applications', secs=20)
        time.sleep(2)
        text = log_text()
        items, labels = window_items(text, '/Applications')
        want = {BIG_APP + '.gbx': BIG_APP, BIG_PRG + '.gbx': BIG_PRG, 'HELLO.GBX': 'Hello'}
        check('Applications: "%s", "%s" and HELLO.GBX\'s "Hello", each with its own name' % (BIG_APP, BIG_PRG),
              all(labels.get(k) == v for k, v in want.items()), repr(labels))
        check('Applications: every bundle .gbx, the system\'s too (%s)' % ', '.join(sorted(labels)),
              len(labels) >= 6 and all(n.lower().endswith('.gbx') for n in labels), repr(labels))
        shot('applications')

        # each run from Applications' window, then "My big application" from the dock
        for name in (BIG_APP + '.gbx', BIG_PRG + '.gbx', 'HELLO.GBX'):
            if name in items:
                at = len(log_text())
                dclick(*items[name])
                time.sleep(5)
                text = log_text()
                if re.search(r'^AES: alert button', text[at:], re.M):
                    alert(text, at, 'OK')
                    m.keys('ret')
                    time.sleep(1)
                # a console program runs in a Console window, which stays over Applications' window: closed
                for p in base0.ssh(PIDS % 'Console.prg', timeout=30)[1].split():
                    base0.ssh('kill -TERM %s' % p, timeout=20)
                time.sleep(2)
        if BIG_APP in dock:
            before = runs().count('%s.prg' % BIG_APP)
            click(dock[BIG_APP], int(docks[-1][0]))
            time.sleep(5)
            check('"%s" started from the dock' % BIG_APP, runs().count('%s.prg' % BIG_APP) > before,
                  runs() + log_text()[-500:])
        log = runs()
        open(os.path.join(OUT, 'gbxhello.log'), 'w', encoding='utf-8').write(log)
        for path in ('%s/%s.gbx/%s.prg' % (APPS, BIG_APP, BIG_APP), '%s/%s.gbx/%s.prg' % (APPS, BIG_PRG, BIG_PRG),
                     '%s/HELLO.GBX/HELLO.PRG' % APPS):
            check('run from the Desktop: %s' % path, 'GBXHELLO: running as %s' % path in log,
                  log + '\n' + '\n'.join(re.findall(r'^DESKTOP: .* not started .*$', log_text(), re.M)))
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app1: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
