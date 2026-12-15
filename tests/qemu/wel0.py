# wel0.py - gate wel0 (X28c): the Welcome form -- a machine with no one on it yet (a Pi's card, a disk written
# from GemX's image) asks for its first person, their language, keyboard and time zone, and grows Data
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\wel0.py [DISK]
#
# A copy of the base0 disk, made GROW larger (its Data then short of the disk's end, as an image written to a
# larger card), started with a display, QEMU's virtio keyboard and tablet:
#   1. GEM off: the gate person (an admin) asks admind to remove GEM.OFF and then themselves (their home kept): no
#      one is left on the machine
#   2. GEM on: INIT's sessiond shows LOGIN.PRG, which finds no one and shows the Welcome form; the machine is
#      stopped once its lines are on Data, and LOGIN.PRG's lines (where the fields and buttons are) are read from
#      Data's log/gem.log here (tools/ext4cat.py: no one can log in over SSH now)
#   3. GEM on again (LOGIN.PRG's lines in gem.log go when the session starts: its choices are sessiond's line here): the form filled through QEMU's tablet and keyboard -- the name, the password twice, the
#      language moved on twice (Greek, Greece: the keyboard GR, the zone Europe/Athens), Data's growing left on --
#      and Start: sessiond made the person an admin, wrote their LANG.INF and the time zone, grew Data, started
#      their session (GEM with LANG el_GR.UTF-8); read from Data afterwards: LANG.INF, the accounts
#   4. GEM on once more: the login form with the new person, no Welcome form
# A screenshot of the filled form is kept in out\wel0.
import os, re, shutil, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gemx, mkdisk  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'wel0')
GROW = 1024 * mkdisk.MB
PW, PW_ANN = mkdisk.GATE_PASSWORD, 'ann-Secret-5'
KEYS = {' ': 'spc', '-': 'minus', '.': 'dot', '/': 'slash', '_': None}
SETTLE = 40                 # seconds for Data's writes to reach the disk before QEMU is stopped (writeback's 30)

GATE = 'wel0'               # (rpi0 runs welcome() under its own name)
checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('%s: %-100s %s%s' % (GATE, name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def put_file(local, remote):
    with open(local, 'rb') as f:
        r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                            '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                            'gate@127.0.0.1', 'cat > %s' % remote], stdin=f, capture_output=True)
    return r.returncode == 0


def admin(action, then=''):
    r, out = base0.ssh("echo '%s' | ~/admintest gate %s; echo \"rc=$?\"%s" % (PW, action, then), timeout=120)
    code = int(re.search(r'rc=(\d+)', out).group(1)) if re.search(r'rc=(\d+)', out) else -1
    return code, out


def data_mb(disk):
    """GemX-Data's start in the disk image, in MB (for ext4cat)"""
    with open(disk, 'rb') as f:
        f.seek(512)
        h = f.read(92)
        lba, count, size = struct.unpack_from('<QII', h, 72)
        for k in range(count):
            f.seek(lba * 512 + k * size)
            e = f.read(size)
            if e[56:128].decode('utf-16-le').rstrip('\0') == 'GemX-Data':
                return struct.unpack_from('<Q', e, 32)[0] * 512 // mkdisk.MB
    return 0


def on_data(disk, path):
    """a file of Data's (its path under /var), read from the image; '' if none"""
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'ext4cat.py'), disk, str(data_mb(disk)), path],
                       capture_output=True)
    return r.stdout.decode('utf-8', 'replace').replace('\r', '') if r.returncode == 0 else ''


def welcome(disk, kernel, n=72, out=OUT):
    """steps 2 to 4 on disk, a machine with no one on it: the Welcome form found, filled and started (ann, Greek),
    Data grown to the disk's end, then the login form (rpi0's too: the Pis' release image, X28b)"""
    m = None
    try:
        # ---- 2. the Welcome form, where its parts are ----
        m = base0.Machine(disk, n, gem=True, kernel=kernel)
        shown = m.wait_for(r'^GemX SESSION: the login form shown$', 240)
        check('2: INIT\'s sessiond: LOGIN.PRG shown', shown, m.text()[-400:])
        m.pointer(40, 40)                   # (the tablet's first event: Linux drops one equal to QEMU's 0, 0)
        time.sleep(SETTLE * base0.SLOW)
        m.kill()
        log = on_data(disk, 'log/gem.log')
        at = dict((w, (int(x), int(y))) for w, x, y in re.findall(r'^LOGIN: welcome (?:field|button) (\S+) at (\d+),(\d+)$', log, re.M))
        check('2: the Welcome form, not the login form (no one on the machine)',
              re.search(r'^LOGIN: welcome$', log, re.M) and not re.search(r'^LOGIN: \d+ people', log, re.M), log[-400:])
        want = ['name', 'password', 'again', 'zone', 'language+', 'grow', 'start']
        check('2: its fields and buttons, Data\'s growing offered (%s)' % ', '.join(sorted(at)), all(w in at for w in want),
              log[-600:])
        check('2: the defaults: English (United States), US, America/New_York, grow on',
              re.search(r'^LOGIN: welcome language en_US, keyboard US, zone America/New_York, grow yes$', log, re.M))
        if not all(w in at for w in want):
            raise SystemExit(1)

        # ---- 3. filled, Start ----
        m = base0.Machine(disk, n + 1, gem=True, kernel=kernel)

        def type_text(text):
            for ch in text:
                if ch.isalpha():
                    keys = ['shift', ch.lower()] if ch.isupper() else [ch]
                elif ch.isdigit():
                    keys = [ch]
                else:
                    keys = [KEYS[ch]]
                m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
                time.sleep(0.12)

        def click(where):
            x, y = at[where]
            m.pointer(x, y)
            time.sleep(0.3)
            m.pointer(x, y, click='left')
            time.sleep(0.6)

        check('3: LOGIN.PRG shown again', m.wait_for(r'^GemX SESSION: the login form shown$', 240))
        m.pointer(40, 40)
        time.sleep(8 * base0.SLOW)          # (the form drawn)
        click('name')
        type_text('ann')
        click('password')
        type_text(PW_ANN)
        click('again')
        type_text(PW_ANN)
        click('language+')
        click('language+')
        time.sleep(2)
        m.screendump(os.path.join(out, 'welcome.ppm'))
        base0.png_from_ppm(os.path.join(out, 'welcome.ppm'), os.path.join(out, 'welcome.png'))
        click('start')
        made = m.wait_for(r'^GemX SESSION: welcome: ann made', 120)
        t = m.text()
        check('3: sessiond: ann made, an admin; el_GR, keyboard GR, LANG.INF written, time zone Europe/Athens set',
              made and re.search(r'^GemX SESSION: welcome: ann made, an admin; el_GR, keyboard GR \(LANG.INF written\), '
                                 r'time zone Europe/Athens \(set\)$', t, re.M),
              '\n'.join(re.findall(r'^GemX SESSION: .*$', t, re.M)))
        check('3: Data grown to the disk\'s end (sysinstall grow, 0)',
              m.wait_for(r'^GemX SESSION: welcome: Data grown: sysinstall grow 0$', 120) and
              re.search(r"^GemX INSTALL: grow: Data's ext4 from \d+ MB to \d+ MB$", m.text(), re.M),
              '\n'.join(re.findall(r'^GemX (?:INSTALL|SESSION): .*$', m.text(), re.M)))
        check('3: ann\'s session started', m.wait_for(r'^GemX SESSION: GEM started as ann$', 60))
        time.sleep(SETTLE * base0.SLOW)
        m.kill()
        log = on_data(disk, 'log/gem.log')
        inf = on_data(disk, 'home/ann/.config/gemx/LANG.INF')
        passwd, group = on_data(disk, 'Settings/passwd'), on_data(disk, 'Settings/group')
        check('3: GEM.PRG as ann with LANG el_GR.UTF-8', re.search(r'^GEM: LANG el_GR\.UTF-8,', log, re.M), log[-600:])
        check('3: ann\'s LANG.INF: locale el_GR, keyboard GR', re.search(r'^locale = el_GR$', inf, re.M) and
              re.search(r'^keyboard = GR$', inf, re.M) and re.search(r'^keyboards = GR,US$', inf, re.M), inf)
        check('3: the accounts: ann, uid 1000, in wheel; gate gone',
              re.search(r'^ann:x:1000:', passwd, re.M) and not re.search(r'^gate:', passwd, re.M) and
              re.search(r'^wheel:[^:]*:\d+:(.*,)?ann(,|$)', group, re.M), passwd[-300:] + ' | ' + group[-300:])

        # ---- 4. the login form now ----
        m = base0.Machine(disk, n + 2, gem=True, kernel=kernel)
        shown = m.wait_for(r'^GemX SESSION: the login form shown$', 240)
        check('4: Data\'s e2fsck -p clean on the grown Data',
              re.search(r'^GemX INIT: Data: e2fsck -p /dev/%s5: 0$' % base0.DISK, m.text(), re.M),
              '\n'.join(re.findall(r'^GemX INIT: Data.*$', m.text(), re.M)))
        m.pointer(40, 40)
        time.sleep(SETTLE * base0.SLOW)
        m.kill()
        log = on_data(disk, 'log/gem.log')
        check('4: the login form with ann, no Welcome form', shown and re.search(r'^LOGIN: 1 people$', log, re.M) and
              re.search(r'^LOGIN: person ann at', log, re.M) and not re.search(r'^LOGIN: welcome', log, re.M), log[-400:])
    finally:
        if m:
            m.kill()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('wel0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'wel.img')
    shutil.copyfile(src, disk)
    with open(disk, 'r+b') as f:
        f.truncate(os.path.getsize(src) + GROW)
    kernel = os.path.join(base0.OUT, 'KERNELA.IMG') if base0.DIRECT else None
    if not base0.DIRECT:
        shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = None
    try:
        # ---- 1. no one left ----
        m = base0.Machine(disk, 71, gem=True, kernel=kernel)
        check('1: GEM.OFF: INIT ready, SSH', m.wait_for(r'^GemX INIT: ready$', 180) and base0.ssh_ready(), m.text()[-300:])
        ok = put_file(admintest, 'admintest') and base0.ssh('chmod 755 ~/admintest')[0] == 0
        r1 = admin('DELETE GEM.OFF')
        r2 = admin('ACCOUNT remove gate -k', '; sync; sleep 1; sync')
        check('1: admind: GEM.OFF away, the gate person removed (the home kept)', ok and r1[0] == 0 and r2[0] == 0 and
              'gate removed' in r2[1], r1[1][-200:] + ' | ' + r2[1][-200:])
        time.sleep(3)
        m.kill()

        m = None
        welcome(disk, kernel)
    finally:
        if m:
            m.kill()
        print('wel0: %s (%d of %d checks)' % ('PASSED' if checks and all(checks) else 'FAILED', sum(checks), len(checks)))
    sys.exit(0 if checks and all(checks) else 1)


if __name__ == '__main__':
    main(sys.argv[1:])
