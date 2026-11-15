# tos0.py - gate tos0 (X3): GEMDOS, the BIOS and the XBIOS from a Gem-X program, answered by
# libtos in user space (plan section 5; GemBSD's N3 gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\tos0.py [DISK]
#
# tests/tos/calls.c, child.c, stmode.c and globalread.c are built for Gem-X against libtos (tools/gemx.py) and copied
# to a machine booted from a copy of the base0 disk (tools\mkdisk.py base0; its slot holds
# libtos in /System/GEM/lib), into the first person's ~/tos.  Over SSH, in /tmp, with GEMX=TOS0:
# "calls boot" must answer every check and end with 42; its lines are printed, the failed ones
# named.  stmode (an ST-mode program, patches/linux/gemx-st-mode.patch) must find every address
# it has below 2 GB and share global memory with globalread, a native program.  NetCon
# (/System/GEM/bin/NetCon) answers commands with -c and typed on a pty.  Then "calls boot
# shutdown": Shutdown(3) through INIT powers the machine off.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gemx  # noqa: E402

OUT = os.path.join(base0.OUT, '..', 'tos0')

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('tos0: %-46s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def put(local, remote):
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', 'cat > %s && chmod 755 %s' % (remote, remote)],
                       input=open(local, 'rb').read(), capture_output=True)
    return r.returncode == 0


NETCON = '/System/GEM/bin/NetCon'


def typed(keys):
    """NetCon on a pty (ssh -tt) in /tmp, the keys typed a chunk at a time; what it wrote"""
    p = subprocess.Popen([base0.SSH, '-tt', '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                          '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                          '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                          'gate@127.0.0.1', 'cd /tmp; exec ' + NETCON],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    time.sleep(3)
    for k in keys:
        try:
            p.stdin.write(k.encode('utf-8'))
            p.stdin.flush()
        except OSError:			# it has ended: what it wrote tells why
            break
        time.sleep(1.5)
    try:
        out, _ = p.communicate(timeout=20)
    except (subprocess.TimeoutExpired, OSError):
        p.kill()
        out = p.stdout.read()
    return out.decode('utf-8', 'replace')


def netcon_checks():
    """NetCon (cli/), libtos's first real user: its commands with -c, then typed on a terminal"""
    nc = [('pwd', lambda o: o.strip() == '/home/gate', 'netcon -c pwd: the home'),
          ('ls /System/GEM', lambda o: 'bin' in o and 'lib' in o, 'netcon -c ls'),
          ('mkdir /tmp/NcDir', lambda o: o.strip() == '', 'netcon -c mkdir'),
          ('ls -l /TMP/ncdir/..', lambda o: 'NcDir' in o, 'netcon -c ls -l, a path in another case'),
          ('cd /tmp/ncdir', lambda o: o.strip() == '', 'netcon -c cd'),
          ('echo hello world', lambda o: o.strip() == 'hello world', 'netcon -c echo'),
          ('show /home', lambda o: 'Free clusters' in o, 'netcon -c show'),
          ('rmdir /tmp/ncdir', lambda o: o.strip() == '', 'netcon -c rmdir'),
          ('nosuchprog', lambda o: 'file not found' in o, 'netcon -c: no such program')]
    for cmd, ok, what in nc:
        r, o = base0.ssh('%s -c "%s"' % (NETCON, cmd))
        check(what, ok(o), o.strip()[:120])
    r, o = base0.ssh('%s -c "test 1 = 2"; echo "rc=$?"' % NETCON)
    check("netcon -c: a program's code, no message", 'rc=1' in o and 'error' not in o, o.strip()[:120])
    out = typed(['mkdir Wörter\r', 'cd wö\t\r', 'pwd\r', 'cd ..\r', '\x1b[A\x1b[A\x1b[A\r', 'rmdir wörter\r', 'exit\r'])
    check('netcon on a terminal: it starts', 'Welcome to NetCon' in out, out[:120].replace('\r', ' ').replace('\n', ' '))
    check('Tab completes a name in another case (UTF-8)', 'cd Wörter' in out, out[-200:].replace('\x1b', '^['))
    check('its prompt is the folder', '/tmp/Wörter>' in out)
    check('pwd typed', out.count('/tmp/Wörter\r') >= 1)
    check('history: up three times is the cd again', out.count('\r/tmp/Wörter>\x1b[K') >= 2)
    check("VT52's clear screen as ANSI", '\x1b[H\x1b[2J' in out)


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('tos0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.libtos()
    calls = gemx.program([os.path.join(REPO, 'tests', 'tos', 'calls.c')], os.path.join(OUT, 'calls'), ['-ltos'])
    child = gemx.program([os.path.join(REPO, 'tests', 'tos', 'child.c')], os.path.join(OUT, 'child'), ['-ltos'])
    stmode = gemx.program([os.path.join(REPO, 'tests', 'tos', 'stmode.c')], os.path.join(OUT, 'stmode'), ['-ltos'], st=3)
    reader = gemx.program([os.path.join(REPO, 'tests', 'tos', 'globalread.c')], os.path.join(OUT, 'globalread'),
                          ['-ltos', '-lm', '-lz'])
    linger = gemx.program([os.path.join(REPO, 'tests', 'tos', 'linger.c')], os.path.join(OUT, 'linger'), ['-ltos'])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 3)
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/tos')
        check('the test programs copied to ~/tos', put(calls, 'tos/calls') and put(child, 'tos/child') and
              put(stmode, 'tos/stmode') and put(reader, 'tos/globalread') and put(linger, 'tos/linger'))
        r, o = base0.ssh('cd /tmp && GEMX=TOS0 ~/tos/calls boot; echo "exit $?"', timeout=180)
        lines = o.split('\n')
        failed = [l for l in lines if 'FAIL' in l]
        for l in failed:
            print('  ' + l)
        summary = next((l for l in lines if re.match(r'tos0: \d+ passed', l)), '')
        # (AUX is standard error: Cauxout's '+' arrives after the program's standard output)
        check('calls: every check answered, 42', 'exit 42' in lines and not failed,
              summary + ('' if 'exit 42' in lines else '; ends: ' + ' | '.join(lines[-3:])))
        check('Cauxout on AUX (standard error)', lines[-1:] == ['+'])
        r, o = base0.ssh('~/tos/stmode; echo "exit $?"', timeout=60)
        lines = o.split('\n')
        for l in lines:
            if 'FAIL' in l or 'globalread' in l or 'plain Malloc gave' in l:
                print('  ' + l)
        check('ST mode: below 2 GB, global memory shared', 'exit 42' in lines and not any('FAIL' in l for l in lines),
              next((l for l in lines if re.match(r'stmode: \d+ passed', l)), ''))
        # X5: a block asked to linger outlives its taker (a message's data from a sender that ended)
        r, o = base0.ssh('a=$(~/tos/linger write) && ~/tos/linger read $a; echo "exit $?"', timeout=60)
        check('global memory: a lingering block outlives its taker, another is given back', o.endswith('exit 0'), o)
        netcon_checks()
        r, o = base0.ssh('cd /tmp && GEMX=TOS0 ~/tos/calls boot shutdown', timeout=60)
        ended = m.ended(60)
        check('Shutdown(3) through INIT powers off', ended and
              re.search(r'^Gem-X INIT: poweroff asked by uid 1000$', m.text(), re.M) is not None, o.split('\n')[-1])
    finally:
        m.kill()
    print('tos0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('tos0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
