# usr0.py - gate usr0 (X5): several people (D22) -- logging in and out, each one's own, admins
# (GemBSD's N11c gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\usr0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet.  No one
# logs in as root: first, with GEM off (GEM.OFF), the gate person -- an admin, with a password
# (mkdisk's GATE_PASSWORD) -- asks admind for what is root's: bob, a person who is not an admin, with
# a password and the gate's key; LOGIN.INF without autologin; GEM.OFF away.  The machine started
# again, INIT's sessiond shows the login form (GEM.PRG /X LOGIN.PRG as _gem), and:
#   - the form lists both, the console's devices _gem's; a wrong password typed: refused; the right
#     one: the person's session, GEM and the Desktop, the devices theirs;
#   - bob (over SSH) cannot read the gate's home (0700), write the machine's settings or its
#     applications; admind refuses bob's own password (not an admin);
#   - the gate person logs out (shel_write's partial shutdown, the Desktop's Log out): their programs
#     ended, the devices _gem's again, the login form again; bob logs in: his session, the devices his;
#   - admind's account actions: the gate person (an admin) makes bob an admin, then not.
# A screenshot of the login form is kept in out\usr0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx, mkdisk  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'usr0')
PW_GATE, PW_BOB = mkdisk.GATE_PASSWORD, 'bob-Secret-3'
KEYS = {' ': 'spc', '-': 'minus', '.': 'dot'}
ADMIN = '~/gemt/admintest'
# the devices a session owns: their owners' uids, one a line
DEVICES = 'stat -f %u /dev/dri/card0 /dev/input/event*'
# the person's GEM programs still running (none after a log out)
GEMPROCS = 'for p in /proc/[0-9]*; do [ "$(stat -f %%Su $p 2>/dev/null)" = %s ] && readlink $p/exe; done | grep -ci "\\.prg$"'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('usr0: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def admin(action, data='', who='gate', pw=PW_GATE, prog=ADMIN):
    """one request to admind, as admintest sends it (the Desktop's way): (exit code, answer)"""
    body = pw + '\n' + data
    return base0.ssh("printf '%%s' '%s' | %s %s %s" % (body.replace("'", "'\\''"), prog, who, action),
                     user=who, timeout=90)


def owners():
    r, o = base0.ssh(DEVICES, timeout=30)
    return set(o.split()) if r == 0 else {'?'}


def build():
    gout = os.path.join(gemx.OUT, 'gem')
    gemx.gem()
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    return {
        'admintest': gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                                  os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai]),
        'logout': gemx.program([os.path.join(REPO, 'tests', 'gem', 'logout.c')], os.path.join(OUT, 'logout'),
                               ['-L' + gout, '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags()),
    }


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('usr0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    progs = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)

    # ---- GEM off: bob made, the login form asked for, all through admind ----
    m = base0.Machine(disk, 15, gem=True)
    try:
        check('GEM.OFF: INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('GEM.OFF: SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/gemt')
        check('admintest and logout copied to ~/gemt', all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
        r, key = base0.ssh('cat ~/.ssh/authorized_keys')
        steps = [admin('ACCOUNT add bob -r Bob', PW_BOB + '\n'), admin('ACCOUNT key bob', key.strip() + '\n'),
                 admin('WRITE LOGIN.INF', '; usr0: the login form, no autologin\n'), admin('DELETE GEM.OFF')]
        r, out = admin('ACCOUNT list')
        r2, homes = base0.ssh('ls -ld /home/gate /home/bob; id bob')
        check('admind, asked by the gate person: bob added (password, key), LOGIN.INF written, GEM.OFF away',
              all(s[0] == 0 for s in steps) and re.search(r'^gate 1000 admin ', out, re.M) and
              re.search(r'^bob 1001 ', out, re.M) and homes.count('drwx------') == 2,
              ' | '.join(s[1][-120:] for s in steps) + ' || ' + out[-200:] + ' || ' + homes)
        r, out = admin('ACCOUNT list', who='gate', pw='not-the-password')
        check("admind: a wrong password refused", r != 0 and 'not an admin' in out, out[-200:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()

    # ---- GEM on: the login form ----
    m = base0.Machine(disk, 16, gem=True)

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

    def gem_log(pattern, secs=60):
        text = ''
        for _ in range(secs):
            r, text = base0.ssh('cat /var/log/gem.log', timeout=30)
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        return text

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.3)
        m.pointer(x, y, click='left')
        time.sleep(0.5)

    def log_in(name, pw, wrong=None):
        text = gem_log(r'^LOGIN: person %s at' % name, 60)
        people = dict((n, (int(x), int(y))) for n, x, y in re.findall(r'^LOGIN: person (\S+) at (\d+),(\d+)', text, re.M))
        field = re.search(r'^LOGIN: field at (\d+),(\d+)', text, re.M)
        if name not in people or not field:
            return people, None
        click(*people[name])
        click(int(field.group(1)), int(field.group(2)))
        refused = None
        if wrong:
            type_text(wrong)
            m.keys('ret')
            refused = re.search(r'^LOGIN: refused %s' % name, gem_log(r'^LOGIN: refused %s' % name, 20), re.M)
        type_text(pw)
        m.keys('ret')
        return people, refused

    try:
        check('GEM on: INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('GEM on: SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        check("INIT's sessiond: the login form shown", m.wait_for(r'^Gem-X SESSION: the login form shown$', 60))
        gem_log(r'^LOGIN: person bob at', 60)
        time.sleep(1)
        m.screendump(os.path.join(OUT, 'login.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'login.ppm'), os.path.join(OUT, 'login.png'))
        o = owners()
        check("the console's devices _gem's while the form shows (%s)" % ', '.join(sorted(o)), o == {'92'})
        people, refused = log_in('gate', PW_GATE, wrong='wrong-one')
        check('the login form lists gate and bob (%s)' % ', '.join(people), 'gate' in people and 'bob' in people)
        check('a wrong password refused', refused)
        check("the right password: the gate person's session", m.wait_for(r'^Gem-X SESSION: GEM started as gate$', 60))
        text = gem_log(r'^DESKTOP: icon', 60)
        check("the gate person's Desktop started", 'DESKTOP: icon' in text, text[-300:])
        o = owners()
        check("the console's devices the gate person's (%s)" % ', '.join(sorted(o)), o == {'1000'})

        # bob, over SSH (the gate's key, admind put it there)
        r, out = base0.ssh('id -un; (ls /home/gate) 2>&1; (echo x > /etc/network.inf) 2>&1; '
                           '(echo x > /var/db/gem/LOGIN.INF) 2>&1; (: > /Applications/X) 2>&1', user='bob', timeout=60)
        check("bob cannot read the gate person's home, write the machine's settings or its applications",
              out.startswith('bob') and out.count('Permission denied') >= 4, out[-300:])
        base0.ssh('cp ~/gemt/admintest /tmp/admintest && chmod 755 /tmp/admintest')    # (bob's to run)
        r, out = admin('ACCOUNT admin bob yes', who='bob', pw=PW_BOB, prog='/tmp/admintest')
        check("admind refuses bob's own password (not an admin)", r != 0 and 'not an admin' in out, out[-200:])

        # the gate person logs out (their ssh session ends with them)
        base0.ssh('~/gemt/logout', timeout=30)
        check("the gate person logged out: the session ended", m.wait_for(r"^Gem-X SESSION: gate's session ended", 60))
        check('the login form shown again', m.wait_for(r'^Gem-X SESSION: the login form shown$', 60))
        time.sleep(3)
        r, n = base0.ssh(GEMPROCS % 'gate', user='bob', timeout=30)
        check("the gate person's GEM programs ended (%s left)" % n.strip(), n.strip() == '0', n)
        o = owners()
        check("the devices _gem's again (%s)" % ', '.join(sorted(o)), o == {'92'})
        people, _ = log_in('bob', PW_BOB)
        check('bob logged in: his session', m.wait_for(r'^Gem-X SESSION: GEM started as bob$', 60))
        time.sleep(2)
        o = owners()
        check("the devices bob's (%s)" % ', '.join(sorted(o)), o == {'1001'})

        # admind's account actions, asked by the gate person (an admin)
        r, out = admin('ACCOUNT admin bob yes')
        r1, g1 = base0.ssh('grep ^wheel /etc/group')
        r, out2 = admin('ACCOUNT admin bob no')
        r2, g2 = base0.ssh('grep ^wheel /etc/group')
        check('admind: the gate person made bob an admin, then not (%s; %s)' % (g1, g2),
              'bob' in g1.split(':')[-1] and 'bob' not in g2.split(':')[-1], out[-200:] + out2[-200:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('usr0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('usr0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
