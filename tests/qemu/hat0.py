# hat0.py - gate hat0 (X15a): Hatari on GemX -- the Atari emulator for games (D32), its SDL 2 calls through
# sdl2-compat to SDL3 and SDL3's GEM video driver, EmuTOS its TOS
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\hat0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the first
# person over SSH:
#   - hatari --version (2.6.1), hmsa there, EmuTOS's 1 MB image as Hatari's TOS (/System/share/hatari/tos.img);
#     libSDL2-2.0.so.0 sdl2-compat's, the running hatari's maps it and libSDL3.so.0;
#   - under GEM.PRG /X: hatari as an ST (no sound, no confirmation), SDL's "gem" driver: its window on the
#     display, EmuTOS booted in it -- its desktop's colours on the screen (screendump), the frames moving;
#     AltGr+N (the user's: a game's disks changed without leaving its screen): the next disk of drive A:'s set
#     (~/Games/Test_Disk1.st, Test_Disk2.st) inserted, as Hatari's log says; --run-vbls ending it by itself,
#     GEM.PRG /X with it;
#   - --fullscreen (X15b): SDL3's GEM driver gives Hatari the whole of GEM's screen -- EmuTOS everywhere, none of
#     GEM's desktop green left -- and back when it ends.
# Screenshots are kept in out\hat0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'hat0')
GEM = '/System/GEM/libexec/GEM.PRG'
VBLS = 1500 * base0.SLOW                    # 30 s of the ST's 50 Hz (under TCG longer: the waits before the
                                            # screenshots are SLOW times longer, and Hatari must outlast them)

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('hat0: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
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


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('hat0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 140, gem=True)

    def shot(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return w, h, px

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        r, out = base0.ssh('hatari --version 2>&1; command -v hmsa; wc -c < /System/share/hatari/tos.img; '
                           'head -c 64 /System/share/hatari/tos.img | od -An -c | tr -d " \\n" | grep -o ETOS')
        check('hatari 2.6.1, hmsa, EmuTOS (1 MB) its TOS', 'Hatari v2.6.1' in out and '/System/bin/hmsa' in out and
              '1048576' in out, out)
        r, out = base0.ssh('readlink -f /System/lib/libSDL2-2.0.so.0')
        check("libSDL2-2.0.so.0 sdl2-compat's (2.32.74)", 'libSDL2-2.0.so.0.3200.74' in out, out)

        # under GEM: Hatari's window by SDL3's GEM driver, EmuTOS booting in it; a two-disk set in ~/Games, its first
        # in drive A: (blank ST disks: EmuTOS boots past them)
        # Hatari's own settings in its configuration (--saveconfig: those before it): an ST, no sound, no question at
        # the end, no status bar -- GEM.PRG's +arguments are a GEMDOS command line, 125 characters at most
        base0.ssh('mkdir -p ~/Games && head -c 737280 /dev/zero > ~/Games/Test_Disk1.st && '
                  'cp ~/Games/Test_Disk1.st ~/Games/Test_Disk2.st && hatari --machine st --sound off '
                  '--confirm-quit false --statusbar false --log-level info --saveconfig')
        start('cd /tmp; SDL_VIDEO_DRIVER=gem %s /X /System/bin/hatari +--disk-a +/home/gate/Games/Test_Disk1.st '
              '+--run-vbls +%d' % (GEM, VBLS), '/tmp/hatari.out')
        text = wait_for('/tmp/hatari.out', r'programs started')
        check('GEM.PRG /X hatari: started', 'programs started' in text, text[-400:])
        time.sleep(12 * base0.SLOW)         # EmuTOS's boot (its logo, the memory test) to its desktop
        w, h, px = shot('emutos1')
        cols = set(px(x, y) for x in range(0, w, 3) for y in range(0, h, 3))
        time.sleep(2)
        shot('emutos2')
        check('the window on the display, EmuTOS drawn in it (%d colours)' % len(cols), len(cols) >= 4)
        r, out = base0.ssh('for p in /proc/[0-9]*; do [ "$(cat $p/comm 2>/dev/null)" = hatari ] && '
                           "grep -o 'libSDL[0-9][^ ]*' $p/maps | sort -u; done")
        check("hatari's SDL 2 calls: sdl2-compat's library, on libSDL3.so.0 (its maps)",
              'libSDL2-2.0.so.0.3200.74' in out and 'libSDL3.so.0' in out, out)
        # EmuTOS's ST low or medium desktop: its green ground (ST palette, 0x0070 -> 0,~224,0 or the TOS green)
        greens = sum(1 for c in cols if c[1] > 150 and c[0] < 100 and c[2] < 100)
        check("EmuTOS's desktop: its green", greens > 0, str(sorted(cols)[:12]))
        # the set's next disk without leaving the game's screen (the user's, 2026-11-23): AltGr+N -- GEM.PRG's PC
        # key (ot_key_pc) giving SDL its right Alt, Hatari's shortcut modifier
        m.pointer(512, 384)
        m.keys('alt_r', 'n')
        text = wait_for('/tmp/hatari.out', r"Inserted disk '/home/gate/Games/Test_Disk2\.st' to drive A", 15)
        check('AltGr+N: the set\'s next disk in drive A:, the game\'s screen kept (Test_Disk2.st)',
              "Inserted disk '/home/gate/Games/Test_Disk2.st' to drive A" in text, text[-500:])
        shot('nextdisk')
        text = wait_for('/tmp/hatari.out', r'^ended with', 90)
        open(os.path.join(OUT, 'hatari.out'), 'w', encoding='utf-8').write(text)
        check('--run-vbls %d: Hatari ended by itself, GEM.PRG /X with it' % VBLS,
              re.search(r'^GEM: ended$', text, re.M) and 'ended with 0' in text, text[-500:])

        # full screen (X15b): Hatari's own, which SDL3's GEM driver gives as the whole of GEM's screen (the AES's
        # wind_update and form_dial: the program's, then the screen as it was given back) -- GEM's desktop gone
        GEMDESK = (60, 125, 78)             # GEM's desktop green under the window (tos4)
        desk_before = sum(1 for c in [px(x, y) for x in range(0, w, 8) for y in range(0, h, 8)] if c == GEMDESK)
        start('cd /tmp; SDL_VIDEO_DRIVER=gem %s /X /System/bin/hatari +--fullscreen +--run-vbls +%d' % (GEM, VBLS),
              '/tmp/hatari-fs.out')
        text = wait_for('/tmp/hatari-fs.out', r'programs started')
        t1 = time.time()                    # (EmuTOS's slow boot, no --fast-boot: its desktop some 20 s on)
        while True:
            time.sleep(3 * base0.SLOW)
            w2, h2, px2 = shot('fullscreen')
            desk_full = sum(1 for c in [px2(x, y) for x in range(0, w2, 8) for y in range(0, h2, 8)] if c == GEMDESK)
            greens = sum(1 for x in range(0, w2, 8) for y in range(0, h2, 8)
                         if px2(x, y)[1] > 150 and px2(x, y)[0] < 100 and px2(x, y)[2] < 100)
            if greens > 1000 or time.time() - t1 > 45 * base0.SLOW:
                break
        check('--fullscreen: EmuTOS on all of the screen, GEM\'s desktop gone (%d -> %d of its pixels)'
              % (desk_before, desk_full), desk_before > 50 and desk_full == 0 and greens > 1000)
        text = wait_for('/tmp/hatari-fs.out', r'^ended with', 60)
        open(os.path.join(OUT, 'hatari-fs.out'), 'w', encoding='utf-8').write(text)
        time.sleep(2 * base0.SLOW)
        shot('after')
        check('ended: GEM.PRG /X with it, the screen given back',
              re.search(r'^GEM: ended$', text, re.M) and 'ended with 0' in text, text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('hat0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('hat0: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
