# usr0.py - gate usr0 (X5): several people (D22) -- logging in and out, each one's own, admins
# (the NetBSD edition's N11c gate)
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
#   - a USB stick in place since the machine's start, mounted before anyone logged in (X28e): the person's who logs
#     in, to write on -- the gate person's, then bob's (and no more the gate person's); the gate person's floppy image
#     in drive A: taken out before bob's session;
#   - admind's account actions: the gate person (an admin) makes bob an admin, then not;
#   - doas (X28g, admind's RUN), on a terminal (ssh -tt): the gate person's command as root, in their folder, its
#     exit code theirs, Ctrl-C passed on, each logged by admind; a wrong password and bob's own refused, bob with
#     the gate person's (-a gate) let through.
# A screenshot of the login form is kept in out\usr0.
import os, re, shutil, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import atari0, base0, fat, gem0a, gemx, mkdisk  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'usr0')
PW_GATE, PW_BOB = mkdisk.GATE_PASSWORD, 'bob-Secret-3'
KEYS = {' ': 'spc', '-': 'minus', '.': 'dot'}
ADMIN = '~/gemt/admintest'
# the devices a session owns: their owners' uids, one a line
DEVICES = 'stat -f %u /dev/dri/card0 /dev/input/event*'
# the person's GEM programs still running (none after a log out)
GEMPROCS = 'for p in /proc/[0-9]*; do [ "$(stat -f %%Su $p 2>/dev/null)" = %s ] && readlink $p/exe; done | grep -ci "\\.prg$"'

STICK = '/Media/USRSTICK'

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


def doas(cmd, who='gate', pw=PW_GATE, then=None, timeout=60):
    """CMD (a doas line) on a terminal of its own, over ssh -tt: the password typed when doas asks for it -- its echo
    off with TCSAFLUSH, which drops what was typed before -- then THEN (seconds, bytes) if given: (exit code, output)"""
    args = [base0.SSH, '-tt', '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts').replace(os.sep, '/'),
            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
            '%s@127.0.0.1' % who, cmd]
    p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    got = bytearray()

    def reader():
        while True:
            b = p.stdout.read1(4096) if hasattr(p.stdout, 'read1') else p.stdout.read(1)
            if not b:
                return
            got.extend(b)
    th = threading.Thread(target=reader, daemon=True)
    th.start()
    end = time.time() + 30 * base0.SLOW
    while b'password:' not in got and time.time() < end and p.poll() is None:
        time.sleep(0.2)
    try:
        p.stdin.write(pw.encode() + b'\n')
        p.stdin.flush()
        if then:
            time.sleep(then[0] * base0.SLOW)
            p.stdin.write(then[1])
            p.stdin.flush()
    except OSError:
        pass
    try:
        p.wait(timeout * base0.SLOW)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
    th.join(5)
    return p.returncode, got.decode('utf-8', 'replace').replace('\r', '')


def owners():
    r, o = base0.ssh(DEVICES, timeout=30)
    return set(o.split()) if r == 0 else {'?'}


def stick_owner():
    """the uid the stick's mounted as (/proc/mounts), '' when it is not mounted"""
    r, o = base0.ssh('grep " %s " /proc/mounts' % STICK, user='bob', timeout=30)
    u = re.search(r'[ ,]uid=(\d+)', o)
    return u.group(1) if u else '0' if o.strip() else ''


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
    os.makedirs(atari0.OUT, exist_ok=True)
    mat, progs['floppyt'] = atari0.build()
    progs['FILES.ST'] = os.path.join(mat, 'FILES.ST')
    hello, stick = os.path.join(OUT, 'HELLO.TXT'), os.path.join(OUT, 'stick.img')
    open(hello, 'wb').write(b'hello from the stick\n')
    fat.make(stick, 32, 'USRSTICK', {'HELLO.TXT': hello})
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)

    # ---- GEM off: bob made, the login form asked for, all through admind ----
    m = base0.Machine(disk, 15, gem=True)
    try:
        check('GEM.OFF: INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('GEM.OFF: SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/gemt')
        check('%s copied to ~/gemt' % ', '.join(progs), all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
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
        # ---- doas (X28g): admind's RUN on the asker's terminal ----
        r, out = doas('cd /tmp && doas sh -c \'echo "uid=$(id -u) in=$PWD home=$HOME by=$DOAS_USER"\'')
        check('doas: the gate person\'s command as root, in their folder (%s)' % out.strip().split('\n')[-1][:60],
              r == 0 and 'uid=0 in=/tmp home=/var/root by=gate' in out, out[-300:])
        r, out = doas("doas sh -c 'exit 7'")
        check('doas: the command\'s exit code its own (7)', r == 7, '%d: %s' % (r, out[-200:]))
        r, out = doas('doas id -u', pw='not-the-password')
        check('doas: a wrong password refused', r == 1 and 'not an admin' in out and '\n0\n' not in out, out[-200:])
        r, out = doas('doas id -u', who='bob', pw=PW_BOB)
        check('doas: bob (not an admin), his own password refused', r == 1 and 'not an admin' in out, out[-200:])
        r, out = doas('doas -a gate id -u', who='bob', pw=PW_GATE)
        check('doas -a gate: bob with the gate person\'s password', r == 0 and re.search(r'^0$', out, re.M), out[-200:])
        t0 = time.time()
        r, out = doas('doas sleep 60', then=(3, b'\x03'), timeout=40)
        check('doas: Ctrl-C passed on (sleep ended by SIGINT: 130, %.0f s)' % (time.time() - t0), r == 130,
              '%d: %s' % (r, out[-200:]))
        r, out = doas('doas grep -c ": RUN " /var/log/admind.log')
        n = re.findall(r'^(\d+)$', out, re.M)
        check('doas: admind logged each command (%s)' % (n[-1] if n else '?'), n and int(n[-1]) >= 4, out[-200:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()

    # ---- GEM on: the login form ----
    m = base0.Machine(disk, 16, gem=True, extra=[
        '-device', 'qemu-xhci,id=xhci', '-drive', 'file=%s,format=raw,if=none,id=stick' % stick.replace(os.sep, '/'),
        '-device', 'usb-storage,bus=xhci.0,drive=stick,removable=on'])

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
        check('GEM on: INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('GEM on: SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        check("INIT's sessiond: the login form shown", m.wait_for(r'^GemX SESSION: the login form shown$', 60))
        gem_log(r'^LOGIN: person bob at', 60)
        time.sleep(1)
        m.screendump(os.path.join(OUT, 'login.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'login.ppm'), os.path.join(OUT, 'login.png'))
        o = owners()
        check("the console's devices _gem's while the form shows (%s)" % ', '.join(sorted(o)), o == {'92'})
        u = stick_owner()
        check('a stick in since the start: mounted while the form shows, not _gem\'s (uid %s)' % u, u not in ('', '92'))
        people, refused = log_in('gate', PW_GATE, wrong='wrong-one')
        check('the login form lists gate and bob (%s)' % ', '.join(people), 'gate' in people and 'bob' in people)
        check('a wrong password refused', refused)
        check("the right password: the gate person's session", m.wait_for(r'^GemX SESSION: GEM started as gate$', 60))
        text = gem_log(r'^DESKTOP: icon', 60)
        check("the gate person's Desktop started", 'DESKTOP: icon' in text, text[-300:])
        o = owners()
        check("the console's devices the gate person's (%s)" % ', '.join(sorted(o)), o == {'1000'})

        r, out = base0.ssh('cat %s/HELLO.TXT; echo one > %s/gate.txt && echo written' % (STICK, STICK))
        u = stick_owner()
        check('the stick the gate person\'s (uid %s), written on' % u, u == '1000' and 'hello' in out and 'written' in out, out)
        r, out = base0.ssh('~/gemt/floppyt ~/gemt/FILES.ST; ls -A /Media/A | wc -l')
        check('the gate person\'s floppy image in drive A:', 'FLOPPYT: ok' in out and out.split()[-1] != '0', out)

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
        check("the gate person logged out: the session ended", m.wait_for(r"^GemX SESSION: gate's session ended", 60))
        check('the login form shown again', m.wait_for(r'^GemX SESSION: the login form shown$', 60))
        time.sleep(3)
        r, n = base0.ssh(GEMPROCS % 'gate', user='bob', timeout=30)
        check("the gate person's GEM programs ended (%s left)" % n.strip(), n.strip() == '0', n)
        o = owners()
        check("the devices _gem's again (%s)" % ', '.join(sorted(o)), o == {'92'})
        people, _ = log_in('bob', PW_BOB)
        check('bob logged in: his session', m.wait_for(r'^GemX SESSION: GEM started as bob$', 60))
        time.sleep(2)
        o = owners()
        check("the devices bob's (%s)" % ', '.join(sorted(o)), o == {'1001'})

        r, out = base0.ssh('cat %s/gate.txt; echo two > %s/bob.txt && echo written; ls -A /Media/A | wc -l; '
                           'printf "session\\n" | nc -U -N /run/mediad.sock' % (STICK, STICK), user='bob')
        r, out2 = base0.ssh('(echo x > %s/gate2.txt) 2>&1' % STICK)
        u = stick_owner()
        check('the stick bob\'s (uid %s): what was on it, his file; the gate person writes there no more' % u,
              u == '1001' and out.startswith('one\nwritten\n') and 'Permission denied' in out2, out + ' | ' + out2)
        check('drive A: empty, the gate person\'s image out of it', re.search(r'^\s*0$', out, re.M), out)
        check('mediad: "session" is root\'s alone', 'not yours' in out, out)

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
