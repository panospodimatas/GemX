# app12.py - gate app12: Music -- the person's songs in an AESXCL form (X22), libmpv's sound (owed from X11)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app12.py [DISK]
#
# A copy of the base0 disk boots with a display and QEMU's HD Audio (its output a WAV file here).  As the gate
# person, over SSH and at the keyboard:
#   - /Applications/Music.axf: its program, .inf (its types: mp3, flac, ogg ...) and icon;
#   - GemX's ffmpeg makes three songs in ~/Music, each LEN s (under TCG times base0.SLOW) of a tone, with tags:
#     "Low" (440 Hz, FLAC) and "High" (880 Hz, Ogg Vorbis) on Ada's "Tones" (tracks 1 and 2), and "Middle"
#     (660 Hz, AAC in .m4a) of Grace's, with no album (FFmpeg's own encoders: GemX's has no LAME);
#   - Music under GEM.PRG /X: the three listed by artist, album, track -- Low, High, Middle -- with their lengths,
#     the first chosen; Return: Low plays; Space: paused, Space: resumed; at its end High follows by itself;
#     Ctrl+Right: Middle; it plays to its end, the list's end; Ctrl+Q;
#   - QEMU's WAV: 440 Hz and 880 Hz there, each well above its neighbours.
# A screenshot in out\app12.
import os, re, shutil, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
from snd0 import goertzel, wav_samples  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app12')
GEM = '/System/GEM/libexec/GEM.PRG'
PRG = '/Applications/Music.axf/Music.prg'
LEN = 8 * base0.SLOW                    # each song's length: long enough for the keys (and SSH's polls) under TCG

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app12: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


class Follow:
    """a guest's log as it is written, over one SSH connection kept open (tail -f): on a loaded PC a new connection
    can take longer than a song, and what was read then was a song old"""

    def __init__(self, log):
        self.log = log
        self.start()

    def start(self):
        self.data = b''
        self.p = subprocess.Popen(base0.ssh_args('tail -n +1 -f %s' % self.log), stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        threading.Thread(target=self.read, args=(self.p,), daemon=True).start()

    def read(self, p):
        while True:
            got = p.stdout.read1(65536)
            if not got:
                break
            self.data += got

    def text(self):
        """its whole lines"""
        return self.data[:self.data.rfind(b'\n') + 1].decode('utf-8', 'replace').replace('\r', '')

    def wait(self, pattern, secs=60, since=0):
        """its text once PATTERN is there after SINCE, or after SECS (times base0.SLOW)"""
        end = time.time() + secs * base0.SLOW
        while not re.search(pattern, self.text()[since:], re.M) and time.time() < end:
            time.sleep(0.1)
            if self.p.poll() is not None:           # (the connection lost: another, the log from its start)
                time.sleep(1)
                self.start()
        text = self.text()
        open(os.path.join(OUT, os.path.basename(self.log) + '.log'), 'w', encoding='utf-8').write(text)
        return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app12: no %s (py -I tools\\mkdisk.py base0)' % src)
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
    m = base0.Machine(disk, 131, gem=True, wav=wav)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/Music.axf; ls $B $B/RESOURCE; grep ^types $B/Music.inf', timeout=30)
        check('/Applications/Music.axf: its program, .inf (mp3, flac, ogg ...) and icon',
              r == 0 and 'Music.prg' in out and 'Music.ico' in out and '*.mp3,*.flac,*.ogg' in out, out)
        tone = ('ffmpeg -v error -f lavfi -i sine=frequency=%d:sample_rate=44100 -t ' + str(LEN) + ' %s -y %s')
        songs = [(440, '-c:a flac -metadata title=Low -metadata artist=Ada -metadata album=Tones -metadata track=1',
                  '"$HOME/Music/Ada/Tones/01 low.flac"'),
                 (880, '-c:a vorbis -strict -2 -ac 2 -metadata title=High -metadata artist=Ada -metadata album=Tones '
                       '-metadata track=2', '"$HOME/Music/Ada/Tones/02 high.ogg"'),
                 (660, '-c:a aac -metadata title=Middle -metadata artist=Grace', '"$HOME/Music/middle.m4a"')]
        cmd = 'mkdir -p "$HOME/Music/Ada/Tones" && ' + ' && '.join(tone % s for s in songs) + ' && ls -lR "$HOME/Music"'
        r, out = base0.ssh(cmd, timeout=240 * base0.SLOW)
        check('ffmpeg: three songs in ~/Music (FLAC, Ogg Vorbis, AAC; %d s each)' % LEN, r == 0, out[-600:])

        prg = base0.app_prg('Music')                # (AXAPPS: a build since the disk)
        if os.environ.get('APP12_PRG'):           # (a build tried without a new disk)
            import pim0
            pim0.put(open(os.environ['APP12_PRG'], 'rb').read(), '/tmp/Music.prg', '755')
            prg = '/tmp/Music.prg'
        log = '/tmp/music.out'
        base0.ssh('cd /tmp; : > %s; (AXTRACE=1 %s /X %s >> %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (log, GEM, prg, log), timeout=30)
        follow = Follow(log)
        text = follow.wait(r'^MUSIC: ready', 90)
        rows = re.findall(r'^MUSIC: song (\d+): (.*?) \| (.*?) \| (.*?) \| (\d+) \| ([\d.]+) s$', text, re.M)
        order = [t for _, t, _, _, _, _ in rows]
        lens = [float(x[5]) for x in rows]
        check('Music: 3 songs, by artist, album and track (%s), each %s s long'
              % (', '.join(order) or '?', '/'.join('%.1f' % x for x in lens)),
              re.search(r'^MUSIC: 3 songs in /home/\S+/Music$', text, re.M) and order == ['Low', 'High', 'Middle']
              and all(LEN - 0.6 <= x <= LEN + 0.6 for x in lens) and rows[0][2] == 'Ada' and rows[0][3] == 'Tones',
              text[-800:])
        time.sleep(1 * base0.SLOW)
        p = os.path.join(OUT, 'list.ppm')
        m.pointer(1000, 740)
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, 'list.png'))
        n0 = len(text)
        m.keys('ret')                               # the first row, chosen when the list was read
        text = follow.wait(r'^MUSIC: playing \S+01 low\.flac: Low by Ada', 30, n0)
        op = re.search(r'^MUSIC: playing (\S+.*?): (.*?) by (.*?), ([\d.]+) s, (\S+)$', text[n0:], re.M)
        check('Return: Low by Ada plays (%s, %s s)' % (op.group(5) if op else '?', op.group(4) if op else '?'),
              op and op.group(2) == 'Low' and op.group(5) == 'flac', text[-500:])
        text = follow.wait(r'^MUSIC: at 1 s', 30, n0)
        n1 = len(text)
        m.keys('spc')
        text = follow.wait(r'^MUSIC: paused$', 15, n1)
        time.sleep(1 * base0.SLOW)
        m.keys('spc')
        text = follow.wait(r'^MUSIC: resumed$', 15, n1)
        check('Space: paused; Space again: resumed', re.search(r'^MUSIC: paused$', text[n1:], re.M) and
              re.search(r'^MUSIC: resumed$', text[n1:], re.M), text[-400:])
        p = os.path.join(OUT, 'music.ppm')
        m.pointer(1000, 740)
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, 'music.png'))
        text = follow.wait(r'^MUSIC: playing \S+02 high\.ogg: High by Ada', LEN + 30, n1)
        check('at its end, High follows by itself', re.search(r'^MUSIC: ended 0$', text[n1:], re.M) and
              re.search(r'^MUSIC: playing \S+02 high\.ogg: High by Ada, [\d.]+ s, vorbis$', text[n1:], re.M),
              text[-400:])
        # (from High's own line: its "at 1 s" can be in what was read already -- looked for after that, it was the next
        # song's, and the key came a song late)
        high = re.search(r'^MUSIC: playing \S+02 high\.ogg', text, re.M)
        text = follow.wait(r'^MUSIC: at 1 s', 30, high.start() if high else len(text))
        n2 = len(text)
        m.keys('ctrl', 'right')             # (not held: GEM repeats a key after 400 ms, Middle was skipped too)
        text = follow.wait(r'^MUSIC: playing \S+middle\.m4a: Middle by Grace', 30, n2)
        check('Ctrl+Right: Middle by Grace (AAC), High not played to its end',
              re.search(r'^MUSIC: playing \S+middle\.m4a: Middle by Grace, [\d.]+ s, aac$', text[n2:], re.M) and
              not re.search(r'^MUSIC: ended 1$', text[n2:], re.M), text[-400:])
        text = follow.wait(r"^MUSIC: the list's end$", LEN + 30, n2)
        check("Middle plays to its end: the list's end",
              re.search(r"^MUSIC: ended 2$(?s:.*)^MUSIC: the list's end$", text[n2:], re.M), text[-300:])
        n3 = len(text)
        m.keys('ctrl', 'q')
        text = follow.wait(r'^GEM: ended', 30, n3)
        check('Ctrl+Q: Music ended', re.search(r'^MUSIC: ended$', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    x, rate = wav_samples(wav)
    best = {440: 0.0, 880: 0.0}
    if rate:
        step = rate // 4
        for at in range(0, len(x) - step, step):
            seg = x[at:at + step]
            p = {f: goertzel(seg, rate, f) for f in (300, 440, 600, 880, 1200, 2000)}
            for f in best:
                best[f] = max(best[f], p[f] / max(max(v for k, v in p.items() if k not in (440, 880)), 1.0))
    check("QEMU's sound output: 440 Hz (%.0f times its neighbours) and 880 Hz (%.0f times)" % (best[440], best[880]),
          best[440] > 50 and best[880] > 50)
    print('app12: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app12: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
