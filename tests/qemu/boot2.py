# boot2.py - the boot screen where the console is the screen (the Mac mini's console=tty0): INIT's lines
# kept off it, so fbcon never takes the screen and nothing but the pictures shows until the Desktop
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\boot2.py [DISK]          (tools\mkdisk.py mac0 qemu tty0: out\mac0-qemu-tty0)
#
# boot1's gate has the console on the serial line, where INIT's text never reaches the screen; on the Mac
# mini it is the screen (tty0), and INIT's first line there ended fbcon's deferred takeover: its text over
# the picture.  Here QEMU's machine with mac0's disk built for the screen console (GEM on, the gate person
# logged in, INIT's boot log writing /var/log/kernel.log):
#   - the command line: console=tty0, quiet, printk.devkmsg=on;
#   - the kernel's log: INIT's lines there ("start (its lines in the kernel's log ...)", "ready"), the boot
#     program's note, and no "fbcon: Taking over console";
#   - the screen every half second (boot1's frames): the picture before INIT (the boot program, x86_64), then
#     only the picture until GEM.PRG's Desktop -- no blank frame, no text frame and no picture again after.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0, boot1  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'boot2')
checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('boot2: %-64s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(os.path.dirname(base0.OUT), 'mac0-qemu-tty0', 'disk.img')
    if not os.path.exists(src):
        sys.exit('boot2: no %s (py -I tools\\mkdisk.py mac0 qemu tty0)' % src)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    boot1.OUT = OUT                         # (boot1's frames into boot2's folder)
    at = boot1.expected()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    ssh = base0.ssh

    m = base0.Machine(disk, 23, gem=True, gpu=boot1.GPU)
    try:
        frames = boot1.sequence(m, 'seq', lambda t: False, at, 45)      # the first 45 s: the start
        up = base0.ssh_ready()
        check('SSH', up)
        log = ''
        for _ in range(60 * base0.SLOW):
            log = ssh('cat /var/log/gem.log 2>/dev/null')[1]
            if 'GEM: display' in log:
                break
            time.sleep(1)
        check("GEM.PRG took the display", 'GEM: display' in log, log[-200:])
        frames += boot1.sequence(m, 'seq', lambda t: False, at, 4)      # its Desktop
        w, h, px = m.screendump(os.path.join(OUT, 'desktop.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'desktop.ppm'), os.path.join(OUT, 'desktop.png'))

        r, cl = ssh('cat /proc/cmdline')
        opts = cl.split()
        check('the command line: console=tty0, quiet, printk.devkmsg=on',
              'console=tty0' in opts and 'quiet' in opts and 'printk.devkmsg=on' in opts,
              ' '.join(o for o in opts if not o.startswith(('dm-mod', 'root', 'ipe.'))))
        kl = ''
        for _ in range(15 * base0.SLOW):                # (the boot log writes it every 5 s)
            kl = ssh('cat /var/log/kernel.log 2>/dev/null')[1]
            if 'GemX INIT: ready' in kl:
                break
            time.sleep(1)
        open(os.path.join(OUT, 'kernel.log'), 'w', encoding='utf-8').write(kl)
        check("INIT's lines in the kernel's log", re.search(r"GemX INIT: start \(its lines in the kernel's log", kl)
              and 'GemX INIT: ready' in kl)
        check("bootscreen's lines there too, the boot program's note among them",
              re.search(r'bootscreen: the boot program: picture \d+x\d+, kernel ', kl))
        check('fbcon never took the screen (its takeover deferred to the end)', 'fbcon: Taking over console' not in kl,
              next((ln for ln in kl.splitlines() if 'fbcon' in ln), 'no fbcon line'))
        check('nothing on the serial line from INIT (its console the screen)', 'GemX INIT' not in m.text())

        kinds = [k for _, k, _i in frames]
        seen = ' '.join('%.1f:%s' % f[:2] for f in frames[:60])
        if boot1.FIRMWARE_FB:
            check('the picture before INIT (the boot program)', kinds and 'picture' in kinds[:len(kinds) // 2], seen)
        pic = kinds.index('picture') if 'picture' in kinds else -1
        after = kinds[pic:] if pic >= 0 else []
        # the picture, then the Desktop: no blank, and once something else is on the screen, never the picture again
        n = next((i for i, k in enumerate(after) if k != 'picture'), len(after))
        check('from the picture to the Desktop: only the picture (%d frames of it)' % n,
              pic >= 0 and 'blank' not in after and 'picture' not in after[n:], seen)
        check('the Desktop on the screen at the end', boot1.likeness(at, w, h, px) < 0.5 and not boot1.blank(w, h, px))
        ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('boot2: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('boot2: PASSED (the frames in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
