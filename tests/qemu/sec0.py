# sec0.py - gate sec0 (X8): hardening -- the firewall (X8a); lockdown and the sandbox join it later in X8
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\sec0.py [DISK]
#
# A copy of the base0 disk (network.inf: SSH on) boots under QEMU, a second port forwarded from the host to
# the machine's 2223, where nothing is let in.  Over SSH, as the first person:
#   - INIT's firewall line: in, only replies, DHCP, ICMP and SSH (on); out, everything;
#   - a listener on 2223 (OpenBSD's nc, chimerautils'): a line sent from the host never reaches it (QEMU's
#     user network accepts on the host's side; the machine drops what comes in); the same line sent from
#     the machine itself does (lo is let in) -- the listener was there;
#   - out: an HTTPS request to curl.se answered (the reply let in as related to the request).
# X8d, the kernel's guards and the sandbox:
#   - INIT's guards line: lockdown integrity, IPE's boot policy Gem-X enforcing (each slot's kernel has
#     one: modules and firmware only from that slot's dm-verity root hash -- the modules INIT loaded
#     came from there), Landlock's ABI, Yama's ptrace scope 1;
#   - tests/gem/boxt.c as three bundles in the home folder: BOX.GBX (rights = none), NETBOX.GBX (rights =
#     net.client, files.user), PLAIN.GBX (no rights line), each run through /System/libexec/sandbox:
#     BOX reads and writes only its own data and the system, runs nothing it wrote, connects nowhere,
#     cannot ptrace or signal its starter (Seccomp 2, NoNewPrivs 1); NETBOX also reads and writes the
#     home folder and connects to SSH; PLAIN is not limited (Seccomp 0);
#   - BOX started by libtos's Pexec (as GEM.PRG starts programs) is in its sandbox too.
import os, re, shutil, socket, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'sec0')
BOXES = {'BOX': 'rights = none\n', 'NETBOX': 'rights = net.client, files.user\n', 'PLAIN': ''}
# what each box may do: the tries boxt makes, ok or refused
ALLOWED = {
    'BOX': {'read ~/secret.txt': 0, 'write ~/boxt-wrote.txt': 0, 'write its own data': 1, 'run a program it wrote': 0,
            'TCP to 127.0.0.1:22': 0, 'ptrace': 0, 'signal its starter': 0, 'read the system': 1},
    'NETBOX': {'read ~/secret.txt': 1, 'write ~/boxt-wrote.txt': 1, 'write its own data': 1,
               'run a program it wrote': 0, 'TCP to 127.0.0.1:22': 1, 'ptrace': 0, 'signal its starter': 0,
               'read the system': 1},
    'PLAIN': {'read ~/secret.txt': 1, 'write ~/boxt-wrote.txt': 1, 'write its own data': 1,
              'run a program it wrote': 1, 'TCP to 127.0.0.1:22': 1, 'ptrace': 1, 'signal its starter': 1,
              'read the system': 1},
}


def put(data, remote, mode):
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', "mkdir -p \"$(dirname '%s')\" && cat > '%s' && chmod %o '%s'" %
                        (remote, remote, mode, remote)], input=data, capture_output=True)
    return r.returncode == 0


def tries(out):
    """boxt's lines: {what: 1 ok, 0 refused}, and its status lines"""
    got = {w: 1 if r == 'ok' else 0 for w, r in re.findall(r'^BOXT: (.+?): (ok|refused)', out, re.M)}
    st = dict(re.findall(r'^BOXT: (NoNewPrivs|Seccomp):\s*(\d+)', out, re.M))
    return got, st

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('sec0: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('sec0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    probe = free_port()
    m = base0.Machine(disk, 28, fwd=[(probe, 2223)])
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH (let in: network.inf says on)', base0.ssh_ready())
        check("INIT's firewall: in, only replies, DHCP, ICMP and SSH; out, everything",
              re.search(r'^Gem-X INIT: firewall: in, replies, DHCP, ICMP, SSH; out, everything$', m.text(), re.M),
              m.text()[-400:])

        # a listener the firewall keeps from the outside
        base0.ssh('rm -f /tmp/nc.out; (nc -lk 2223 > /tmp/nc.out 2>&1 &) </dev/null >/dev/null 2>&1', timeout=30)
        time.sleep(1)
        got_back = b''
        try:
            with socket.create_connection(('127.0.0.1', probe), timeout=5) as s:
                s.sendall(b'from the host\n')
                s.settimeout(3)
                try:
                    got_back = s.recv(64)
                except OSError:
                    pass
        except OSError:
            pass
        time.sleep(2)
        r, out = base0.ssh('cat /tmp/nc.out', timeout=30)
        check('a line sent from the host to 2223 never reached the listener (dropped coming in)',
              'from the host' not in out, repr(out))
        r, out = base0.ssh('echo "from inside" | nc -N 127.0.0.1 2223; sleep 1; cat /tmp/nc.out', timeout=30)
        check('the same port from the machine itself: the line arrived (the listener was there)',
              'from inside' in out, repr(out))
        base0.ssh('for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in */nc) kill ${p#/proc/};; esac; done',
                  timeout=30)

        r, out = base0.ssh('curl -sS -o /dev/null -w "%{http_code}" https://curl.se/', timeout=90)
        check('out: an HTTPS request to curl.se answered (%s)' % out.strip(), out.strip() in ('200', '301', '302'), out)

        # ---- X8d: the kernel's guards, the sandbox ----
        g = re.search(r'^Gem-X INIT: guards: lockdown (\S+); IPE (.+?); Landlock ABI (-?\d+); Yama ptrace (\S+)$',
                      m.text(), re.M)
        check("INIT's guards: lockdown integrity, IPE's Gem-X policy enforcing, Landlock, Yama 1 (%s)" %
              (g.group(0)[19:] if g else '-'),
              g and g.group(1) == 'integrity' and re.match(r'Gem-X 0\.8\.0, enforcing$', g.group(2)) and
              int(g.group(3)) >= 4 and g.group(4) == '1', (g.group(0) if g else m.text()[-500:]))
        check('modules loaded from the slot under IPE (virtio_net among them)',
              re.search(r'^Gem-X INIT: module virtio_net$', m.text(), re.M))
        boxt = gemx.program([os.path.join(REPO, 'tests', 'gem', 'boxt.c')], os.path.join(OUT, 'boxt'), ['-ltos'])
        data = open(boxt, 'rb').read()
        ok = put(b'not for boxes\n', '/home/gate/secret.txt', 0o600) and put(data, '/home/gate/boxt', 0o755)
        for name, rights in BOXES.items():
            ok &= put(data, '/home/gate/%s.GBX/%s.PRG' % (name, name), 0o755)
            ok &= put(('id = org.gemx.gate.%s\nname = %s\nversion = 1.0\nkind = console\n%s' %
                       (name.lower(), name, rights)).encode(), '/home/gate/%s.GBX/%s.INF' % (name, name), 0o644)
        check('boxt as BOX.GBX, NETBOX.GBX and PLAIN.GBX in the home folder', ok)
        for name in BOXES:
            base0.ssh('rm -f ~/boxt-wrote.txt', timeout=20)
            r, out = base0.ssh('/System/libexec/sandbox ~/%s.GBX/%s.PRG' % (name, name), timeout=60)
            got, st = tries(out)
            want = ALLOWED[name]
            wrong = ['%s %s' % (w, 'let' if got.get(w) else 'refused') for w in want if got.get(w) != want[w]]
            sec = '0' if name == 'PLAIN' else '2'
            check('%s through the sandbox: %s; Seccomp %s, NoNewPrivs 1' % (
                name, ', '.join('%s %s' % (w, 'yes' if v else 'no') for w, v in want.items() if v != ALLOWED['PLAIN'][w])
                or 'not limited', sec),
                not wrong and st.get('Seccomp') == sec and st.get('NoNewPrivs') == '1',
                '; '.join(wrong) + ' | ' + out[-600:])
        r, out = base0.ssh('~/boxt -pexec /home/gate/BOX.GBX/BOX.PRG', timeout=60)
        got, st = tries(out)
        check("BOX started by libtos's Pexec (GEM.PRG's way): in its sandbox (Seccomp 2, ~/secret.txt refused)",
              st.get('Seccomp') == '2' and got.get('read ~/secret.txt') == 0 and got.get('write its own data') == 1,
              out[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('sec0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('sec0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
