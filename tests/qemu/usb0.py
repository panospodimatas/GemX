# usb0.py - gate usb0 (X9b): volumes in /Media -- MEDIAD mounting a USB stick and a CD, the Desktop following
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\usb0.py [DISK]
#
# The NetBSD edition's usb0 on Linux.  tools/fat.py makes a FAT stick with no partition table, GATESTICK, holding
# HELLO.TXT; tools/iso.py an ISO 9660 disc, GATECD.  A copy of the base0 disk (GEM off: the screen the gate
# person's) boots with a display, an xHCI controller and an empty SATA CD drive; INIT starts MEDIAD.  The
# Desktop runs under GEM.PRG /X.  Then, through QEMU's monitor:
#   - the stick plugged in (usb-storage): the kernel's uevent, MEDIAD mounts it on /Media/GATESTICK, the
#     person's (uid=1000), nosuid, nodev, noexec; HELLO.TXT read, a file written; the Desktop puts its icon
#     on the desktop (a screenshot kept);
#   - ejected as the Desktop does it ("eject /Media/GATESTICK" on /run/mediad.sock): unmounted, its icon
#     gone; plugged out and in again: mounted again, the file written before there; plugged out while
#     mounted: unmounted at once;
#   - the disc put in the drive: the block layer's polling sees it, MEDIAD mounts /Media/GATECD read-only;
#     ejected through the socket: unmounted, the tray open.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import fat  # noqa: E402
import iso  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'usb0')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
HELLO = b'hello from the stick\n'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('usb0: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def mounts(path):
    """/proc/mounts' line for path, '' when it is not mounted"""
    r, out = base0.ssh('cat /proc/mounts', timeout=30)
    return next((l for l in out.splitlines() if l.split()[1:2] == [path]), '')


def until(cond, secs=30):
    for _ in range(secs * base0.SLOW):
        v = cond()
        if v:
            return v
        time.sleep(1)
    return cond()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('usb0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    hello = os.path.join(OUT, 'HELLO.TXT')
    open(hello, 'wb').write(HELLO)
    stick = os.path.join(OUT, 'stick.img')
    fat.make(stick, 32, 'GATESTICK', {'HELLO.TXT': hello})
    disc = iso.make(os.path.join(OUT, 'gatecd.iso'), 'GATECD', {'HELLO.TXT': b'hello from the disc\n'})
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    cd = (['-device', 'ide-cd,drive=cdd,bus=ide.2,id=cd0'] if base0.ARCH == 'x86_64' else   # (virt: no IDE;
          ['-device', 'usb-bot,id=bot,bus=xhci.0', '-device', 'scsi-cd,drive=cdd,bus=bot.0,id=cd0'])  # a USB drive)
    m = base0.Machine(disk, 70, gem=True, extra=['-device', 'qemu-xhci,id=xhci',
                                                 '-drive', 'if=none,id=cdd,media=cdrom'] + cd)
    f = lambda p: p.replace(os.sep, '/')

    def desk_log():
        return base0.ssh('cat /tmp/usb0desk.out', timeout=30)[1]

    def plug():
        m.qmp('blockdev-add', **{'driver': 'raw', 'node-name': 'stick',
                                 'file': {'driver': 'file', 'filename': f(stick)}})
        m.qmp('device_add', driver='usb-storage', id='stickdev', drive='stick', bus='xhci.0', removable=True)

    def unplug():
        m.qmp('device_del', id='stickdev')
        for _ in range(20 * base0.SLOW):
            if not any(d.get('qdev') == 'stickdev' or 'stickdev' in str(d) for d in m.qmp('query-block')):
                break
            time.sleep(0.5)
        time.sleep(1)
        try:
            m.qmp('blockdev-del', **{'node-name': 'stick'})
        except RuntimeError:
            pass

    def eject(path):
        return base0.ssh("printf 'eject %s\\n' | nc -U -N /run/mediad.sock" % path, timeout=30)[1].strip()

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, out = base0.ssh("/System/libexec/init status | grep '^mediad '", timeout=30)
        check('MEDIAD running (INIT\'s status)', re.search(r'^mediad on [1-9]\d* ', out, re.M), out)
        base0.ssh('cd /tmp; (%s /X %s > /tmp/usb0desk.out 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP),
                  timeout=30)
        check('the Desktop under GEM.PRG /X', until(lambda: re.search(r'^DESKTOP: \d+ icons', desk_log(), re.M), 90))

        # ---- the stick ----
        plug()
        line = until(lambda: mounts('/Media/GATESTICK'), 40)
        opts = line.split()[3] if line else ''
        check('the stick plugged in: /Media/GATESTICK, vfat, the person\'s (uid=1000), nosuid, nodev, noexec',
              line.split()[2:3] == ['vfat'] and all(o in opts.split(',') for o in ('nosuid', 'nodev', 'noexec')) and
              'uid=1000' in opts, line)
        r, out = base0.ssh('cat /Media/GATESTICK/HELLO.TXT; echo written > "/Media/GATESTICK/From GemX.txt" && '
                           'ls /Media/GATESTICK', timeout=30)
        check('HELLO.TXT read; a file with a long name written', HELLO.decode().strip() in out and 'From GemX.txt' in out,
              out)
        text = until(lambda: (lambda t: t if 'volume GATESTICK on the desktop' in t else '')(desk_log()), 20)
        check('the Desktop: GATESTICK\'s icon on the desktop', text, desk_log()[-500:])
        time.sleep(2)
        m.pointer(1000, 740)
        time.sleep(0.5)
        ppm = os.path.join(OUT, 'stick.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'stick.png'))
        ans = eject('/Media/GATESTICK')
        gone = until(lambda: not mounts('/Media/GATESTICK'), 10)
        text = until(lambda: (lambda t: t if 'volume GATESTICK gone' in t else '')(desk_log()), 20)
        check('ejected through /run/mediad.sock (%s): unmounted, the Desktop\'s icon gone' % ans,
              ans == 'ok' and gone and text, desk_log()[-400:])
        unplug()
        time.sleep(2)
        plug()
        line = until(lambda: mounts('/Media/GATESTICK'), 40)
        r, out = base0.ssh('cat "/Media/GATESTICK/From GemX.txt"', timeout=30)
        check('plugged out and in again: mounted again, the file written before there', line and 'written' in out,
              line + out)
        unplug()
        gone = until(lambda: not mounts('/Media/GATESTICK'), 20)
        check('plugged out while mounted: unmounted at once', gone)

        # ---- the disc ----
        m.qmp('blockdev-change-medium', id='cd0', filename=f(disc), format='raw')
        line = until(lambda: mounts('/Media/GATECD'), 40)
        r, out = base0.ssh('cat /Media/GATECD/hello.txt', timeout=30)
        check('the disc put in: /Media/GATECD, iso9660, read-only; HELLO.TXT read',
              line.split()[2:3] == ['iso9660'] and 'ro' in line.split()[3].split(',') and 'hello from the disc' in out,
              line + out)
        ans = eject('/Media/GATECD')
        gone = until(lambda: not mounts('/Media/GATECD'), 10)
        tray = [b for b in m.qmp('query-block') if b.get('qdev', '').endswith('cd0') or b.get('device') == 'cdd']
        check('the disc ejected (%s): unmounted, the tray open' % ans,
              ans == 'ok' and gone and tray and tray[0].get('tray_open'), str(tray))
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('usb0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('usb0: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
