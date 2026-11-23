# atari1.py - gate atari1 (X15d, D32): a free game and a free demo in Hatari on GemX, full screen, with sound
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\atari1.py [DISK]
#
# tests/68k/mkx15d.py fetches the two (their hashes pinned; nothing of theirs in GemX's tree): Frank the Frog
# (geekychris/atari_st_games, MIT) and Diego Parrilla's AtariST Silly Demo (GPL-3.0) on a floppy's AUTO folder.
# A copy of the base0 disk boots with a display and QEMU's HD Audio written to a WAV file; as the first person:
#   - Hatari's settings: an STE with 4 MB (the demo's), its sound at 48 kHz (SDL's, on ALSA);
#   - the game: ATARIRUN.PRG ~/Atari/FROG/FROG.PRG -- EmuTOS starts it from C: at once, its title on all of the
#     screen (no desktop, EmuTOS's or GEM's); Space: the game, its screen moving; Esc: the game ends, Hatari with it
#     (--auto-quit), GEM.PRG /X with it;
#   - the demo: ATARIRUN.PRG ~/Games/SILLY.ST -- the floppy boots, its AUTO folder runs the demo: full screen and
#     moving; AltGr+Q ends Hatari;
#   - the sound: Hatari's audio opened (SDL3's ALSA), each one's music in QEMU's sound output (seconds of it).
#   (GEM.PRG /X ends with its program: a gate has no Desktop to come back to, the screen dark after.)
# Screenshots are kept in out\atari1.
import math, os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
from snd0 import wav_samples  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'atari1')
GEM = '/System/GEM/libexec/GEM.PRG'
RUN = '/System/GEM/libexec/ATARIRUN.PRG'
GEMDESK = (60, 125, 78)                     # GEM's desktop green (tos4)

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('atari1: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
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


def loud_seconds(wav):
    """seconds of QEMU's sound output with something in them (a quarter second's RMS over 300 of 32767)"""
    x, rate = wav_samples(wav)
    if not rate:
        return 0.0, 0
    step = rate // 4
    loud = 0
    for at in range(0, len(x) - step, step):
        seg = x[at:at + step]
        if math.sqrt(sum(v * v for v in seg) / step) > 300:
            loud += 1
    return loud / 4, len(x) // rate


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('atari1: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    mat = os.path.join(OUT, 'x15d')
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tests', '68k', 'mkx15d.py'), mat],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('atari1: mkx15d: ' + (r.stdout + r.stderr)[-800:])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    wavs = {}

    def shot(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        pts = [px(x, y) for x in range(0, w, 8) for y in range(0, h, 8)]
        return pts, sum(1 for c in pts if c == GEMDESK), len(set(pts))

    def moving(a, b):
        return sum(1 for p, q in zip(a, b) if p != q) * 100 // max(len(a), 1)

    # the game and the demo each in a machine of its own: each one's sound its own WAV
    for part in ('game', 'demo'):
        wav = os.path.join(OUT, part + '.wav')
        if os.path.exists(wav):
            os.remove(wav)
        wavs[part] = wav
        if os.path.exists(kh):
            os.remove(kh)
        shutil.copyfile(src, disk)
        m = base0.Machine(disk, 145, gem=True, wav=wav)
        try:
            check('%s: INIT ready' % part, m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
            check('%s: SSH' % part, base0.ssh_ready())
            m.pointer(40, 40)
            base0.ssh('mkdir -p ~/Games ~/Atari/FROG')
            ok = gem0a.put(os.path.join(mat, 'FROG', 'FROG.PRG'), '/home/gate/Atari/FROG/FROG.PRG')
            ok &= gem0a.put(os.path.join(mat, 'SILLY.ST'), '/home/gate/Games/SILLY.ST')
            r, out = base0.ssh('chmod 644 ~/Games/SILLY.ST; hatari --machine ste --memsize 4 --sound 48000 '
                               '--confirm-quit false --statusbar false --log-level info --saveconfig; '
                               'grep -iE "^(nMachineType|STRamSize_KB|bEnableSound|nPlaybackFreq) *=" '
                               '~/.config/hatari/hatari.cfg')
            check('%s: the material (mkx15d.py) on the machine; Hatari an STE, 4 MB, sound at 48 kHz' % part,
                  ok and re.search(r'(?i)bEnableSound = TRUE', out) and '48000' in out, out)

            if part == 'game':
                start('cd /tmp; %s /X %s +/home/gate/Atari/FROG/FROG.PRG' % (GEM, RUN), '/tmp/game.out')
                text = wait_for('/tmp/game.out', r'programs started')
                white = 100
                for k in range(30 * base0.SLOW):         # EmuTOS's start (its white screen, "EmuTOS Version"),
                    time.sleep(1)                       # then the game's title: black, its frog and words
                    pts, desk, cols = shot('frog-title')
                    white = sum(1 for c in pts if min(c) > 200) * 100 // len(pts)
                    if cols >= 30 and white < 20 and desk == 0:
                        break
                check('game: FROG.PRG run at once from C: (--auto): its title full screen (%d colours, %d%% white, '
                      '%d desktop)' % (cols, white, desk), cols >= 30 and white < 20 and desk == 0, text[-400:])
                time.sleep(4 * base0.SLOW)              # its music playing
                m.keys('spc')
                time.sleep(3 * base0.SLOW)
                a, desk, cols = shot('frog-play')
                time.sleep(1)
                b, _, _ = shot('frog-play2')
                mv = moving(a, b)
                check('game: Space: the game, its screen moving (%d%% changed in a second), no desktop' % mv,
                      mv >= 1 and desk == 0)
                time.sleep(5 * base0.SLOW)
                m.keys('esc')
                text = wait_for('/tmp/game.out', r'^ended with', 20)
                if 'ended with' not in text:
                    m.keys('esc')                       # (Esc from the game to its title, then out)
                    text = wait_for('/tmp/game.out', r'^ended with', 30)
                open(os.path.join(OUT, 'game.out'), 'w', encoding='utf-8').write(text)
                check('game: Esc: the game ended, Hatari with it (--auto-quit), GEM.PRG /X too',
                      'Autostarted program ended (0)' in text and re.search(r'^GEM: ended$', text, re.M) and
                      'ended with 0' in text, text[-600:])
                check('game: Hatari\'s sound opened (SDL\'s ALSA)', 'Could not init audio' not in text,
                      ''.join(l + '\n' for l in text.splitlines() if 'audio' in l.lower()))
            else:
                start('cd /tmp; %s /X %s +/home/gate/Games/SILLY.ST' % (GEM, RUN), '/tmp/demo.out')
                text = wait_for('/tmp/demo.out', r'programs started')
                white = cols = 0
                for k in range(60 * base0.SLOW):         # the floppy booted (EmuTOS's white screen, 17 colours),
                    time.sleep(1)                       # AUTO\SILYDEMO.PRG loaded from it at an ST's floppy's
                    pts, desk, cols = shot('demo-title')    # speed: its title ("Press any key"), white, a picture
                    white = sum(1 for c in pts if min(c) > 200) * 100 // len(pts)
                    if white >= 50 and cols >= 50 and desk == 0:
                        break
                check('demo: SILLY.ST booted from A:, its AUTO folder\'s demo: its title full screen (%d%% white, '
                      '%d colours, %d desktop)' % (white, cols, desk), white >= 50 and cols >= 50 and desk == 0,
                      text[-400:])
                time.sleep(2 * base0.SLOW)
                m.keys('spc')                           # "Press any key to start": the rest loaded (some 20 s)
                a = None
                cols = mv = 0
                for k in range(60 * base0.SLOW):
                    time.sleep(1)
                    b, desk, cols = shot('demo')
                    if a and cols >= 8 and desk == 0:
                        mv = moving(a, b)
                        if mv >= 2:
                            break
                    a = b
                check('demo: a key: the demo running full screen, moving (%d colours, %d%% changed in a second)'
                      % (cols, mv), cols >= 8 and mv >= 2 and desk == 0)
                time.sleep(15 * base0.SLOW)             # its music
                shot('demo2')
                m.keys('alt_r', 'q')
                text = wait_for('/tmp/demo.out', r'^ended with', 30)
                open(os.path.join(OUT, 'demo.out'), 'w', encoding='utf-8').write(text)
                check('demo: AltGr+Q: Hatari ended, GEM.PRG /X too',
                      'ATARIRUN: booting' in text and re.search(r'^GEM: ended$', text, re.M) and
                      'ended with 0' in text, text[-600:])
                check('demo: Hatari\'s sound opened (SDL\'s ALSA)', 'Could not init audio' not in text,
                      ''.join(l + '\n' for l in text.splitlines() if 'audio' in l.lower()))
            base0.ssh('poweroff')
            m.ended(60)
        finally:
            m.kill()
        loud, secs = loud_seconds(wav)
        check('%s: its music in QEMU\'s sound output (%.1f s of %d s)' % (part, loud, secs), loud >= 3)

    print('atari1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('atari1: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
