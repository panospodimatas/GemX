# tos1.py - gate tos1: tos.hyp's GEMDOS, BIOS and XBIOS calls from a program recompiled for Gem-X (libtos's
# mint.c, xbiosx.c, xbsound.c)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\tos1.py [DISK]
#
# tests/tos/hypcalls.c is built for Gem-X against libtos (tools/gemx.py) and copied to a machine booted from a
# copy of the base0 disk, into the first person's ~/tos.  Over SSH, in /tmp, "hypcalls" must answer every
# check and end with 42: FreeMiNT's files, pipes, links, 64-bit stat and seek, poll, scatter and gather, memory
# maps; processes, ids, limits, sysctl, uptime; signals by FreeMiNT's numbers, alarms; Pfork and Pmsg between
# two processes, Psemaphore; sockets (a pair, loopback TCP); System V's shared memory, semaphores and message
# queues; the BIOS's Getmpb, Rwabs, etv_timer; the XBIOS's palettes and modes (ST, TT, Falcon), Supexec,
# Protobt, the NVRAM, the MFP's timer A, the YM2149 and Dosound, the Falcon's sound.
import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gemx, pim0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'tos1')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('tos1: %-64s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-1500:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('tos1: no %s (tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    prog = gemx.program([os.path.join(REPO, 'tests', 'tos', 'hypcalls.c')], os.path.join(OUT, 'hypcalls'), ['-ltos'])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 126, wav=os.path.join(OUT, 'out.wav'))
    try:
        up = m.wait_for(r'^Gem-X INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        base0.ssh('mkdir -p ~/tos', timeout=30)
        check('hypcalls copied to ~/tos', pim0.put(open(prog, 'rb').read(), '/home/gate/tos/hypcalls', '755'))
        r, out = base0.ssh('cd /tmp && ~/tos/hypcalls; echo "exit $?"', timeout=180)
        open(os.path.join(OUT, 'hypcalls.out'), 'w', encoding='utf-8').write(out)
        failed = [l for l in out.splitlines() if 'FAILED' in l]
        n = len([l for l in out.splitlines() if l.rstrip().endswith(' ok')])
        check('hypcalls: %d checks, every one answered, 42' % n, 'exit 42' in out and not failed and n > 80,
              '\n'.join(failed) or out[-800:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('tos1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('tos1: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
