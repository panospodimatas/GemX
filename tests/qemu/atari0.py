# atari0.py - gate atari0 (X15c, D32): Atari disks and games on GemX -- drive A: (an ST floppy's image mounted by
# mediad, GEM68 running a program from it), and ATARIRUN.PRG (Hatari full screen, no EmuTOS desktop seen)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\atari0.py [DISK]
#
# A copy of the base0 disk boots with a display; as the first person over SSH, with tests/68k/mkx15.py's material:
#   - drive A: (D32): /Media/A there and empty; FILES.ST put in (tests/gem/floppyt.c: "floppy 0" and the image to
#     mediad, as the Desktop puts one) -- mounted FAT, its files there; GEM68 runs A:\DRIVEA.TOS from it (Drvmap A:
#     and C:, Dgetdrv A:, A:\README.TXT opened); a file written on the disk; taken out ("eject /Media/A"), put in
#     again: the file in the image; BOOT.ST put in over it (the disk changed, as an ST's drive takes one); out;
#   - ATARIRUN.PRG BOOT.ST under GEM.PRG /X: Hatari full screen, the disk booted (its boot sector: the ST's
#     background red) -- red on the screen, GEM's desktop gone; AltGr+Q: Hatari ends, GEM.PRG /X with it;
#   - ATARIRUN.PRG ~/Atari/QUIT7.TOS: EmuTOS started with C: and QUIT7.TOS run at once (--auto), red; its end
#     Hatari's (--auto-quit, exit 7) -- back by itself, no EmuTOS desktop;
#   - a program outside C: refused (126).
# Screenshots are kept in out\atari0.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'atari0')
GEM = '/System/GEM/libexec/GEM.PRG'
RUN = '/System/GEM/libexec/ATARIRUN.PRG'
GEMDESK = (60, 125, 78)                     # GEM's desktop green (tos4)

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('atari0: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def start(cmd, log):
    base0.ssh('(%s > %s 2>&1; echo "ended with $?" >> %s) </dev/null >/dev/null 2>&1 &' % (cmd, log, log), timeout=30)


def wait_for(log, pattern, secs=60):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % log, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    return text


def build():
    os.makedirs(OUT, exist_ok=True)
    mat = os.path.join(OUT, 'x15')
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tests', '68k', 'mkx15.py'), mat],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('atari0: mkx15: ' + r.stderr[-800:])
    floppyt = gemx.program([os.path.join(REPO, 'tests', 'gem', 'floppyt.c')], os.path.join(OUT, 'floppyt'))
    return mat, floppyt


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('atari0: no %s (py -I tools\\mkdisk.py base0)' % src)
    mat, floppyt = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 144, gem=True)

    def shot(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        pts = [px(x, y) for x in range(0, w, 8) for y in range(0, h, 8)]
        red = sum(1 for c in pts if c[0] > 150 and c[1] < 90 and c[2] < 90)
        desk = sum(1 for c in pts if c == GEMDESK)
        return red * 100 // len(pts), desk

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)
        base0.ssh('mkdir -p ~/Games ~/Atari')
        ok = all(gem0a.put(os.path.join(mat, f), '/home/gate/Games/' + f) for f in ('FILES.ST', 'BOOT.ST'))
        ok &= gem0a.put(os.path.join(mat, 'QUIT7.TOS'), '/home/gate/Atari/QUIT7.TOS')
        ok &= gem0a.put(os.path.join(mat, 'QUIT7.TOS'), '/home/gate/Games/QUIT7.TOS')
        ok &= gem0a.put(floppyt, '/home/gate/floppyt')
        base0.ssh('chmod 644 ~/Games/*.ST; hatari --machine st --sound off --confirm-quit false --statusbar false '
                  '--log-level info --saveconfig')
        check('the material on the machine (mkx15.py, floppyt)', ok)

        # drive A: (D32)
        r, out = base0.ssh('test -d /Media/A && ! grep -q " /Media/A " /proc/mounts && echo EMPTY')
        check('/Media/A there, no disk in it', out.strip() == 'EMPTY', out)
        r, out = base0.ssh('~/floppyt ~/Games/FILES.ST; grep " /Media/A " /proc/mounts; ls /Media/A')
        check('FILES.ST into drive A: (mediad): FAT on /Media/A, its files', 'FLOPPYT: ok' in out and
              ' vfat ' in out and re.search(r'(?i)^drivea\.tos$', out, re.M) and
              re.search(r'(?i)^readme\.txt$', out, re.M), out)
        r, out = base0.ssh('/System/GEM/libexec/GEM68.PRG /Media/A/DRIVEA.TOS; echo "rc=$?"', timeout=60)
        check('GEM68 runs A:\\DRIVEA.TOS: Drvmap A: and C:, Dgetdrv A:, A:\\README.TXT', 'DRIVEA ok' in out and
              'rc=0' in out, out)
        r, out = base0.ssh('echo "written on A:" > /Media/A/NEW.TXT && ~/floppyt -e; grep -c " /Media/A " /proc/mounts; '
                           '~/floppyt ~/Games/FILES.ST; cat /Media/A/NEW.TXT')
        check('a file written on A:, the disk out and in again: in the image', out.count('FLOPPYT: ok') == 2 and
              re.search(r'^0$', out, re.M) and 'written on A:' in out, out)
        r, out = base0.ssh('~/floppyt ~/Games/BOOT.ST; ls /Media/A; ~/floppyt -e; ls -A /Media/A | wc -l')
        check('BOOT.ST put in over it (the disk changed), then out: A: empty', out.count('FLOPPYT: ok') == 2 and
              not re.search(r'(?i)drivea', out) and re.search(r'(?i)^readme\.txt$', out, re.M) and
              out.strip().endswith('0'), out)

        # ATARIRUN.PRG: a disk booted in Hatari, full screen
        start('cd /tmp; %s /X %s +/home/gate/Games/BOOT.ST' % (GEM, RUN), '/tmp/boot.out')
        text = wait_for('/tmp/boot.out', r'programs started')
        time.sleep(10 * base0.SLOW)
        red, desk = shot('boot')
        check('ATARIRUN BOOT.ST: booted full screen, its red (%d%% of the screen, %d desktop)' % (red, desk),
              red >= 60 and desk == 0, text[-400:])
        m.keys('alt_r', 'q')                # Hatari's quit (AltGr+Q; --confirm-quit false)
        text = wait_for('/tmp/boot.out', r'^ended with', 30)
        open(os.path.join(OUT, 'boot.out'), 'w', encoding='utf-8').write(text)
        time.sleep(2 * base0.SLOW)
        red, desk = shot('boot-after')
        check('AltGr+Q: Hatari ended, GEM.PRG /X with it, the screen given back',
              'ATARIRUN: booting' in text and re.search(r'^GEM: ended$', text, re.M) and 'ended with 0' in text,
              text[-500:])

        # ATARIRUN.PRG: a program on C: run at once, its end Hatari's
        start('cd /tmp; %s /X %s +/home/gate/Atari/QUIT7.TOS' % (GEM, RUN), '/tmp/quit7.out')
        text = wait_for('/tmp/quit7.out', r'programs started')
        t0 = time.time()
        reds = []
        for k in range(12 * base0.SLOW):
            time.sleep(1)
            red, desk = shot('quit7')
            reds.append(red)
            if red >= 60:
                break
        check('ATARIRUN QUIT7.TOS: run at once from C: (--auto), its red (%d%%)' % max(reds), max(reds) >= 60)
        text = wait_for('/tmp/quit7.out', r'^ended with', 60)
        open(os.path.join(OUT, 'quit7.out'), 'w', encoding='utf-8').write(text)
        check('its Pterm(7): Hatari ended by itself (--auto-quit), %.0f s' % (time.time() - t0),
              'Autostarted program ended (7)' in text and re.search(r'^GEM: ended, 1 programs failed$', text, re.M), text[-600:])

        r, out = base0.ssh('%s ~/Games/QUIT7.TOS; echo "rc=$?"' % RUN)
        check('a program outside C: refused (126)', 'rc=126' in out and 'not on C:' in out, out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('atari0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('atari0: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
