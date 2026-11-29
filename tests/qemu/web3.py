# web3.py - gate web3 (X10e): video and audio in WPE WebKit through GStreamer (the NetBSD edition's N12b5 gate on Linux)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web3.py [DISK]
#
# A copy of the base0 disk boots with a display and QEMU's HD Audio, its output written to a WAV (snd0's).
# Over SSH, as the gate person:
#   - GemX's ffmpeg makes ~/media/clip.mp4: 3 s of testsrc2 at 320x240 (MPEG-4 part 2), an 880 Hz tone (AAC);
#   - GStreamer's registry has the demuxers, FFmpeg's decoders (gst-libav), the parsers, ALSA's sink and the
#     elements WebKit's player asks for; gst-launch-1.0's playbin decodes the clip to its end;
#   - GEM.PRG /X webwin with tests/web/media.html beside the clip (a file: page loads only files of its own
#     folder), ~/media in WebKit's sandbox read-only (WEBWIN_SANDBOX: the web process's GStreamer reads the
#     clip itself, and the sandbox's /tmp is its own), autoplay allowed (webwin's policy): canPlayType "probably" for H.264/AAC in MP4 and VP9/Opus in
#     WebM, the clip's metadata (320x240, 3 s), played to its end, a seek to its first second, a 660 Hz tone
#     through Web Audio;
#   - the screen: the clip's frame in the page (testsrc2's colours);
#   - QEMU's WAV, once it has ended: the clip's 880 Hz and Web Audio's 660 Hz, each well above its neighbours.
# A screenshot of the page in out\web3.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import web0  # noqa: E402
from snd0 import goertzel, wav_samples  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'web3')
GEM = '/System/GEM/libexec/GEM.PRG'
WEB = '/home/gate/web'
MEDIA = '/home/gate/media'      # the page and the clip (X14: not /tmp)
ELEMENTS = ('qtdemux', 'matroskademux', 'avdec_h264', 'avdec_vp9', 'avdec_vp8', 'avdec_opus', 'avdec_aac',
            'avdec_mpeg4', 'h264parse', 'vp9parse', 'playbin3', 'decodebin3', 'alsasink', 'appsink',
            'scaletempo', 'fakevideosink', 'webvttenc')       # the last three WebKit's player asks for

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web3: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def saturated(ppm):
    """the pixels whose channels differ by more than 100 (testsrc2's colours; GEM's desk and the page's greys do not)"""
    w, h, at = base0.ppm(ppm)
    n = 0
    for y in range(0, h, 2):
        for x in range(0, w, 2):
            r, g, b = at(x, y)
            if max(r, g, b) - min(r, g, b) > 100:
                n += 1
    return n * 4


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('web3: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    exe = web0.webwin(OUT)
    wav = os.path.join(OUT, 'out.wav')
    if os.path.exists(wav):
        os.remove(wav)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 103, gem=True, wav=wav)

    def wait_for(log, pattern, secs=180):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
        return text

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s %s' % (WEB, MEDIA), timeout=30)
        ok = gem0a.put(exe, 'web/webwin')
        check('INIT ready, SSH; webwin in ~/web', up and ok)
        r, out = base0.ssh('ffmpeg -v error -f lavfi -i testsrc2=size=320x240:rate=25 -f lavfi '
                           '-i sine=frequency=880:sample_rate=48000 -t 3 -c:v mpeg4 -q:v 4 -c:a aac -b:a 96k -shortest '
                           '-y %s/clip.mp4 && ls -l %s/clip.mp4' % (MEDIA, MEDIA), timeout=120)
        check('ffmpeg: the clip (MPEG-4 part 2 and AAC in MP4, 3 s)', r == 0 and 'clip.mp4' in out, out[-600:])
        r, out = base0.ssh('for e in %s; do gst-inspect-1.0 $e >/dev/null 2>&1 && echo "GST $e ok" || '
                           'echo "GST $e missing"; done' % ' '.join(ELEMENTS), timeout=240)
        open(os.path.join(OUT, 'inspect.log'), 'w', encoding='utf-8').write(out)
        missing = re.findall(r'^GST (\S+) missing$', out, re.M)
        check("GStreamer's registry: demuxers, FFmpeg's decoders, parsers, ALSA's sink (%d elements)" % len(ELEMENTS),
              len(re.findall(r'^GST \S+ ok$', out, re.M)) == len(ELEMENTS), 'missing ' + ' '.join(missing))
        r, out = base0.ssh('gst-launch-1.0 -q playbin uri=file://%s/clip.mp4 video-sink=fakesink audio-sink=fakesink '
                           '&& echo GSTPLAY ok' % MEDIA, timeout=120)
        check('gst-launch-1.0: playbin decodes the clip to its end', 'GSTPLAY ok' in out, out[-600:])
        log = '/tmp/media.out'
        gem0a.put(os.path.join(REPO, 'tests', 'web', 'media.html'), 'web/media.html')
        base0.ssh('cp %s/media.html %s/media.html' % (WEB, MEDIA), timeout=30)     # (beside the clip)
        base0.ssh('cd /tmp; (env WEBWIN_SANDBOX=%s %s /X %s/webwin +file://%s/media.html?tone=%d +%d +640 +420 > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &'
                  % (MEDIA, GEM, WEB, MEDIA, 1500 * base0.SLOW, 15 * base0.SLOW, log), timeout=30)   # (TCG: a longer tone, limit)
        text = wait_for(log, r'^WEBWIN (js|load failed)')
        r = re.search(r'^WEBWIN js (.*)$', text, re.M)
        res = r.group(1) if r else ''
        check('the page: its check() ran to the end', r and 'failed' not in res, text[-800:])
        can = re.search(r'can ([^|]*)', res)
        kinds = can.group(1).strip().split(',') if can else []
        check('canPlayType: H.264/AAC in MP4 and VP9/Opus in WebM "probably" (%s)' % (can.group(1).strip() if can else ''),
              len(kinds) >= 2 and kinds[0] == 'probably' and kinds[1] == 'probably', res)
        check("the clip's metadata: 320x240, 3 s", re.search(r'meta 320x240 3\.0', res), res)
        pl = re.search(r'played (\d+\.\d) frames (-?\d+)', res)
        check('played to its end (%s s, %s frames painted)' % (pl.group(1) if pl else '?', pl.group(2) if pl else '?'),
              pl and float(pl.group(1)) >= 2.9 and int(pl.group(2)) > 0, res)
        check("a seek to 1 s, Web Audio's context running",
              re.search(r'seek 1\.0', res) and re.search(r'audio running \d+', res), res)
        time.sleep(2 * base0.SLOW)
        m.pointer(1000, 740)
        ppm = os.path.join(OUT, 'media.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'media.png'))
        n = saturated(ppm)
        check("the screen: the clip's frame in the page (%d of testsrc2's coloured pixels)" % n, n > 3000)
        wait_for(log, r'^GEM: ended', secs=60)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    x, rate = wav_samples(wav)
    best = {880: 0.0, 660: 0.0}
    if rate:
        step = rate // 4
        for at in range(0, len(x) - step, step):
            seg = x[at:at + step]
            p = {f: goertzel(seg, rate, f) for f in (500, 660, 880, 1200, 2000)}
            for f in best:
                others = max(v for k, v in p.items() if k != f)      # (the other tone too: the clip's 880 Hz
                #  leaks into 660 Hz's bin enough to pass alone)
                best[f] = max(best[f], p[f] / max(others, 1.0))
    check("QEMU's sound output: the clip's 880 Hz (%.0f times its neighbours)" % best[880], best[880] > 50)
    if base0.ARCH == 'arm':
        # X18e: under TCG, WebKit's Web Audio sink on 32-bit ARM gets xruns and clock-skew corrections all along and
        # QEMU hears nothing (gst-launch's alsasink, slaved to the system clock or not, plays every tone there);
        # the tone is the board's check (X18g, the Pi 3 B+)
        print("web3: QEMU's sound output: Web Audio's 660 Hz (%.0f times its neighbours): the board's check on 32-bit ARM"
              % best[660])
    else:
        check("QEMU's sound output: Web Audio's 660 Hz (%.0f times its neighbours)" % best[660], best[660] > 50)
    print('web3: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('web3: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
