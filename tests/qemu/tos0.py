# tos0.py - gate tos0 (X3): GEMDOS, the BIOS and the XBIOS from a Gem-X program, answered by
# libtos in user space (plan section 5; GemBSD's N3 gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\tos0.py [DISK]
#
# tests/tos/calls.c and child.c are built for Gem-X against libtos (tools/gemx.py) and copied
# to a machine booted from a copy of the base0 disk (tools\mkdisk.py base0; its slot holds
# libtos in /System/GEM/lib), into the first person's ~/tos.  Over SSH, in /tmp, with GEMX=TOS0:
# "calls boot" must answer every check and end with 42; its lines are printed, the failed ones
# named.  Then "calls boot shutdown": Shutdown(3) through INIT powers the machine off.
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


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('tos0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.libtos()
    calls = gemx.program([os.path.join(REPO, 'tests', 'tos', 'calls.c')], os.path.join(OUT, 'calls'), ['-ltos'])
    child = gemx.program([os.path.join(REPO, 'tests', 'tos', 'child.c')], os.path.join(OUT, 'child'), ['-ltos'])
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
        check('calls and child copied to ~/tos', put(calls, 'tos/calls') and put(child, 'tos/child'))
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
