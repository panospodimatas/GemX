# snd0.py - gate snd0 (X5j): sound through <sound.h> (libtos) on ALSA, dmix mixing, no sound server
# (the NetBSD edition's N9c gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\snd0.py [DISK]
#
# A copy of the base0 disk boots under QEMU with an HD Audio controller and codec (Linux's
# snd-hda-intel and the generic codec, built in) whose output QEMU writes to a WAV file.  As the first
# person, over SSH: the card is there (/proc/asound) and the person's (/dev/snd, INIT's for the GEM.OFF
# disks, sessiond's otherwise); tests/gem/sndt.c plays two streams at once -- 440 Hz at 44100 Hz 16-bit
# stereo, 1000 Hz at 8000 Hz 8-bit mono -- which alsa-lib's dmix mixes and resamples, then a 600 Hz
# stream a second at full volume and a second at a quarter.  The WAV, once QEMU has ended: both tones
# together (Goertzel's filters at 440 and 1000 Hz well above 700 and 2500), and the 600 Hz stream's two
# halves about sixteen times apart in power (snd_volume).
import math, os, shutil, struct, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'snd0')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('snd0: %-84s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def wav_samples(path):
    """the WAV's samples, mono (its channels averaged), and its rate"""
    data = open(path, 'rb').read() if os.path.exists(path) else b''
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        return [], 0
    at, rate, ch, bits, pcm = 12, 0, 0, 0, b''
    while at + 8 <= len(data):
        kind, size = data[at:at + 4], struct.unpack('<I', data[at + 4:at + 8])[0]
        body = data[at + 8:at + 8 + size] if size else data[at + 8:]     # QEMU killed: a size left 0
        if kind == b'fmt ':
            _, ch, rate, _, _, bits = struct.unpack('<HHIIHH', body[:16])
        elif kind == b'data':
            pcm = body
            break
        at += 8 + size + (size & 1)
    if bits != 16 or not ch:
        return [], rate
    n = len(pcm) // (2 * ch)
    vals = struct.unpack('<%dh' % (n * ch), pcm[:n * ch * 2])
    return [sum(vals[i * ch:(i + 1) * ch]) / ch for i in range(n)], rate


def goertzel(x, rate, f):
    """the power of frequency f in x"""
    w = 2 * math.pi * f / rate
    c = 2 * math.cos(w)
    s1 = s2 = 0.0
    for v in x:
        s1, s2 = v + c * s1 - s2, s1
    return (s1 * s1 + s2 * s2 - c * s1 * s2) / max(1, len(x))


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('snd0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    sndt = gemx.program([os.path.join(REPO, 'tests', 'gem', 'sndt.c')], os.path.join(OUT, 'sndt'), ['-ltos', '-lm'])
    wav = os.path.join(OUT, 'out.wav')
    if os.path.exists(wav):
        os.remove(wav)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 17, wav=wav)
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, cards = base0.ssh('cat /proc/asound/cards')
        check('the kernel: an HD Audio card (/proc/asound/cards)', 'HDA-Intel' in cards, cards)
        check("INIT: the card's playback controls on and up",
              m.wait_for(r'^GemX INIT: sound: 1 card, [1-9]\d* playback controls on and up$', 5))
        r, out = base0.ssh('stat -f "%Su %Lp %N" /dev/snd/pcmC0D0p /dev/snd/controlC0')
        check("the card's nodes the person's (INIT's, GEM off)", r == 0 and all(l.startswith('gate 600 ')
                                                                                 for l in out.split('\n')), out)
        check('sndt copied', gem0a.put(sndt, 'sndt'))
        r, out = base0.ssh('./sndt', timeout=120)
        open(os.path.join(OUT, 'sndt.log'), 'w').write(out)
        for l in out.split('\n'):
            if l.startswith('SNDT: output'):
                print('  ' + l)
        check('sndt: two streams open at once, then one at two volumes, written, drained, closed',
              'SNDT: output' in out and 'SNDT: streams 0 and 1' in out and 'SNDT: mixed, played' in out and
              'SNDT: played, full volume then a quarter' in out, out)
        time.sleep(1)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    x, rate = wav_samples(wav)
    loud = [k for k, v in enumerate(x) if abs(v) > 2000]
    check('the WAV: QEMU wrote what the device played (%d samples at %d Hz, %d loud)' % (len(x), rate, len(loud)),
          rate > 0 and len(loud) > rate)
    if loud:
        # the windows of a quarter of a second: the mixed part's (440 and 1000 strong), the volume part's (600)
        win = rate // 4
        mixed, vol = [], []
        for at in range(loud[0], loud[-1] - win, win):
            seg = x[at:at + win]
            p = {f: goertzel(seg, rate, f) for f in (440, 600, 700, 1000, 2500)}
            noise = max(p[700], p[2500], 1.0)
            if p[440] > 100 * noise and p[1000] > 100 * noise:
                mixed.append(p)
            elif p[600] > 30 * noise:
                vol.append(max(abs(v) for v in seg))     # its peak
        check('both tones together in the mix, 440 Hz and 1000 Hz far above 700 and 2500 (%d windows of a quarter '
              'second)' % len(mixed), len(mixed) >= 4)
        if len(vol) >= 4:
            # the peaks, the loud windows' median and the quiet ones': a gap in the stream (an emulated
            # machine's, X18's 32-bit ARM under TCG) leaves a window's peak as it is, not its power
            cut = (max(vol) * max(min(vol), 1.0)) ** 0.5
            med = lambda v: sorted(v)[len(v) // 2]
            hi, lo = med([v for v in vol if v >= cut]), med([v for v in vol if v < cut] or [max(vol)])
            check('the 600 Hz stream: a quarter volume, its peak a quarter (%.2f times less)'
                  % (hi / max(lo, 1.0)), 3.5 < hi / max(lo, 1.0) < 4.5)
        else:
            check('the 600 Hz stream heard (%d windows)' % len(vol), False)
    print('snd0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('snd0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
