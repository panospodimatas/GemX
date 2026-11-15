# vid0.py - gate vid0 (X7b): video -- FFmpeg on VA-API's library (GemBSD's N12 gl0, its FFmpeg part)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\vid0.py [DISK]
#
# A copy of the base0 disk boots under QEMU, whose virtio GPU has no video engine: VA-API's library loads and
# FFmpeg offers it (the Mac mini decodes on its GPU, mac0); here, as the first person over SSH, a clip is made
# (FFmpeg's testsrc2, MPEG-2 in Matroska), probed and decoded again on the CPU.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'vid0')
FF = '/System/bin/ffmpeg -hide_banner -nostdin'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('vid0: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('vid0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 27)
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        r, out = base0.ssh('%s -hwaccels' % FF, timeout=60)
        check('ffmpeg: VA-API among its hwaccels (libva loaded)', r == 0 and re.search(r'^vaapi$', out, re.M), out[-300:])
        r, out = base0.ssh('cd /tmp; rm -f clip.mkv; %s -f lavfi -i testsrc2=size=320x240:rate=25 -t 2 -c:v mpeg2video '
                           'clip.mkv 2>&1 | tail -2; /System/bin/ffprobe -v error -show_entries '
                           'stream=codec_name,width,height clip.mkv; %s -i clip.mkv -f framemd5 - 2>/dev/null | '
                           'grep -c "^0,"' % (FF, FF), timeout=300)
        open(os.path.join(OUT, 'ffmpeg.log'), 'w', encoding='utf-8').write(out)
        frames = re.search(r'^(\d+)\s*$', out.strip().split('\n')[-1])
        check('ffmpeg: a 2 s clip made (testsrc2, MPEG-2 in Matroska), probed, decoded again (%s frames)'
              % (frames.group(1) if frames else '-'),
              'codec_name=mpeg2video' in out and 'width=320' in out and frames and int(frames.group(1)) == 50, out[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('vid0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('vid0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
