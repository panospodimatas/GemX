# app11.py - gate app11 (X11g): Movies -- libmpv's software renderer in an AESXCL form (X22), ALSA's sound
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app11.py [DISK]
#
# A copy of the base0 disk boots with a display and QEMU's HD Audio (its output a WAV file here).  As the gate
# person, over SSH and at the keyboard:
#   - /Applications/Movies.axf: its program, .inf (its types: mp4, mkv, webm ...) and icon; libmpv there;
#   - GemX's ffmpeg makes /tmp/film.mp4: 8 s (under TCG 8 s times base0.SLOW) of testsrc2 at 320x240 (MPEG-4 part 2) with a 440 Hz tone (AAC);
#   - Movies under GEM.PRG /X with it: opened (its size, length and codecs), its frames drawn (screenshot:
#     testsrc2's colours), its time passing; Space: paused, Space: playing again; Left: back to the start; it
#     plays to its end; Ctrl+Q;
#   - QEMU's WAV: the film's 440 Hz, well above its neighbours.
# A screenshot in out\app11.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
from snd0 import goertzel, wav_samples  # noqa: E402
from web3 import saturated  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app11')
GEM = '/System/GEM/libexec/GEM.PRG'
PRG = '/Applications/Movies.axf/Movies.prg'
# the film's length: 8 s; under TCG (base0.SLOW) longer, so that its end (keep-open: paused there) does not come
# before the keys' checks (X22: 6 s was too short for them on a busy host -- the keys came after its end)
LEN = 8 * base0.SLOW

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app11: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app11: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    wav = os.path.join(OUT, 'out.wav')
    if os.path.exists(wav):
        os.remove(wav)
    m = base0.Machine(disk, 122, gem=True, wav=wav)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/Movies.axf; ls $B $B/RESOURCE; grep ^types $B/Movies.inf; ls /System/lib/libmpv*',
                           timeout=30)
        check('/Applications/Movies.axf: its program, .inf (mp4, mkv, webm ...) and icon; libmpv',
              r == 0 and 'Movies.prg' in out and 'Movies.ico' in out and '*.mp4,*.m4v,*.mkv' in out and 'libmpv.so.2' in out,
              out)
        r, out = base0.ssh('ffmpeg -v error -f lavfi -i testsrc2=size=320x240:rate=25 -f lavfi '
                           '-i sine=frequency=440:sample_rate=48000 -t %d -c:v mpeg4 -q:v 4 -c:a aac -b:a 96k -shortest '
                           '-y /tmp/film.mp4 && ls -l /tmp/film.mp4' % LEN, timeout=180 * base0.SLOW)
        check('ffmpeg: the film (MPEG-4 part 2 and AAC in MP4, %d s)' % LEN, r == 0 and 'film.mp4' in out, out[-600:])

        prg = base0.app_prg('Movies')                # (AXAPPS: a build since the disk)
        if os.environ.get('APP11_PRG'):           # (a build tried without a new disk)
            import pim0
            pim0.put(open(os.environ['APP11_PRG'], 'rb').read(), '/tmp/Movies.prg', '755')
            prg = '/tmp/Movies.prg'
        log = '/tmp/movies.out'
        base0.ssh('cd /tmp; (AXTRACE=1 GTK_GEMX_MENU_TRACE=1 %s /X %s +/tmp/film.mp4 > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (GEM, prg, log), timeout=30)
        text = wait_log(log, r'^MOVIES: at 2 s', 90)
        op = re.search(r'^MOVIES: opened /tmp/film.mp4: 320x240, ([\d.]+) s, video (.+), audio (\S+)$', text, re.M)
        frames = re.findall(r'^MOVIES: at (\d+) s, (\d+) frames$', text, re.M)
        p = os.path.join(OUT, 'movies.ppm')
        m.pointer(1000, 740)
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, 'movies.png'))
        sat = saturated(p)
        check('Movies: the film opened (320x240, %s s, %s and %s), its frames drawn (%s by 2 s; %d coloured pixels)'
              % (op.group(1) if op else '?', op.group(2) if op else '?', op.group(3) if op else '?',
                 frames[-1][1] if frames else '?', sat),
              # (10 frames by 2 s on a PC; under TCG -- 32-bit ARM's virt -- the decoding is the emulation's speed, not
              # a board's: frames drawn at all, the Pis' own rate tried on them, X28e)
              op and LEN - 0.5 <= float(op.group(1)) <= LEN + 0.5 and frames and
              int(frames[-1][1]) >= (10 if base0.SLOW == 1 else 1) and sat > 3000,
              text[-600:])
        hw = re.search(r'^MOVIES: decoding by (\S+)$', text, re.M)
        check("its decoder said: %s (QEMU's GPU has no VA-API: FFmpeg's own, \"no\")" % (hw.group(1) if hw else '?'),
              hw and hw.group(1) == 'no', text[-600:])
        m.pointer(400, 250, click='left')           # (the picture: its keys)
        time.sleep(0.3)
        n0 = len(text)
        m.keys('spc')
        text = wait_log(log, r'^MOVIES: paused$', 15, n0)
        m.keys('spc')
        text = wait_log(log, r'^MOVIES: playing$', 15, n0)
        check('Space: paused; Space again: playing', re.search(r'^MOVIES: paused$', text[n0:], re.M) and
              re.search(r'^MOVIES: playing$', text[n0:], re.M), text[-400:])
        n0 = len(text)
        m.keys('left')
        text = wait_log(log, r'^MOVIES: playing from 0\.\d s$', 15, n0)
        check('Left: back to its start', re.search(r'^MOVIES: playing from 0\.\d s$', text[n0:], re.M), text[-300:])
        text = wait_log(log, r'^MOVIES: at %d s' % (LEN - 1), 20 + LEN, n0)
        time.sleep(2 * base0.SLOW)
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('played to its end (%d s); Ctrl+Q: Movies ended' % (LEN - 1), re.search(r'^MOVIES: at %d s' % (LEN - 1), text, re.M) and
              re.search(r'^MOVIES: ended$', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    x, rate = wav_samples(wav)
    best = 0.0
    if rate:
        step = rate // 4
        for at in range(0, len(x) - step, step):
            seg = x[at:at + step]
            p = {f: goertzel(seg, rate, f) for f in (300, 440, 600, 1000, 2000)}
            best = max(best, p[440] / max(max(v for k, v in p.items() if k != 440), 1.0))
    check("QEMU's sound output: the film's 440 Hz (%.0f times its neighbours)" % best, best > 50)
    print('app11: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app11: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
