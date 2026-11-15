# gem0a.py - gate gem0a (X5a): GEM.PRG, the display service's core, with no screen (GemBSD's N6a gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0a.py [DISK]
#
# tests/gem's appa, appb and appc are built for Gem-X against libaes, libvdi and libtos and copied
# to a machine booted from a copy of the base0 disk (tools\mkdisk.py base0; its slot holds GEM's
# libraries and GEM.PRG).  Over SSH, as the first person:
#   - INIT made /run/gem, the person's, 0700, for the server's socket;
#   - a program with no server: appl_init fails, cleanly;
#   - GEM.PRG /X starts APPA and APPB: appl_init over the socket, appl_find/search, messages,
#     evnt_multi's time and message, APPC killed and dropped by the server at once, aes() and
#     vdi() by their blocks; GEM.PRG ends when they have, with 0;
#   - a second GEM.PRG is refused while one runs; a program's AES sees its server die and ends
#     it; a new server starts over the old socket.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gemx  # noqa: E402

OUT = os.path.join(base0.OUT, '..', 'gem0a')
GEM = '/System/GEM/libexec/GEM.PRG'
T = '~/gemt'

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('gem0a: %-50s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def put(local, remote):
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', 'cat > %s && chmod 755 %s' % (remote, remote)],
                       input=open(local, 'rb').read(), capture_output=True)
    return r.returncode == 0


def build():
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    flags = gemx.gem_flags()
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    return {n: gemx.program([os.path.join(REPO, 'tests', 'gem', n + '.c')], os.path.join(OUT, n), libs, flags=flags)
            for n in ('appa', 'appb', 'appc')}


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0a: no %s (py -I tools\\mkdisk.py base0)' % src)
    progs = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 5)
    ssh = base0.ssh
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, o = ssh('stat -f "%Sp %Su" /run/gem')
        check("/run/gem: the person's, 0700", o.strip() == 'drwx------ gate', o)
        ssh('mkdir -p ~/gemt')
        check('the test programs copied', all(put(p, 'gemt/' + n) for n, p in progs.items()))

        r, o = ssh('%s/appc; echo "appc ended with $?"' % T, timeout=30)
        check('no server: appl_init fails, the program ends', 'appc ended with 1' in o, o.strip()[-150:])

        r, o = ssh('cd /tmp && %s /X %s/appa %s/appb 2>&1; echo "GEM.PRG ended with $?"' % (GEM, T, T), timeout=120)
        lines = o.split('\n')
        for l in lines:
            if l.startswith('GEM:') or 'FAIL' in l:
                print('  ' + l)
        oks = sum(1 for l in lines if l.startswith('GEM0A ok'))
        bad = [l for l in lines if l.startswith('GEM0A FAIL')]
        check('GEM.PRG /X appa appb: every check, ended with 0 (%d)' % oks,
              not bad and oks >= 15 and 'GEM.PRG ended with 0' in o, o[-300:] if bad or oks < 15 else '')
        check('the server said APPC was gone when its socket closed',
              any(l.startswith('GEM: APPC') and 'gone' in l for l in lines))

        ssh('cd /tmp && (%s > /tmp/gem1.out 2>&1 & echo $! > /tmp/gem1.pid) </dev/null >/dev/null 2>&1; sleep 2' % GEM)
        r, o = ssh('%s; echo "second ended with $?"' % GEM, timeout=30)
        check('a second GEM.PRG is refused', 'already running' in o and 'second ended with 1' in o, o.strip()[-150:])
        ssh('(%s/appc > /tmp/appc.out 2>&1; echo "appc ended with $?" >> /tmp/appc.out) </dev/null >/dev/null 2>&1 & '
            'sleep 2' % T)
        r, o = ssh('kill -9 $(cat /tmp/gem1.pid); sleep 2; cat /tmp/appc.out', timeout=30)
        check("GEM.PRG killed: its program's AES sees it and ends it",
              'AES: the GEM server has gone; appc ends' in o and 'appc ended with 1' in o, o.strip()[-200:])
        r, o = ssh('ls -l /run/gem/socket && cd /tmp && %s /X; echo "third ended with $?"' % GEM, timeout=60)
        check("a new GEM.PRG starts over the dead one's socket", 'srw-------' in o and
              "GEM: the AES's server on /run/gem/socket" in o and 'third ended with 0' in o, o.strip()[-250:])
        ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0a: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0a: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
