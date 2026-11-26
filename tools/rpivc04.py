# rpivc04.py - patches\linux-arm\rpi-vc04-services.patch: the Raspberry Pi kernel's VideoCore services on mainline
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\rpivc04.py [fetch]
#       fetch: raspberrypi/linux's files at RPI_SHA (rpi-6.18.y; GitHub's API for the folder's list, raw files
#       for each) into D:\claudelocal\gemx\dl\rpi-linux-<sha8>; then (always) the patch, written from those files
#       against the pinned kernel tarball's.
#
# X18d2 (D37, the one exception to the kernel's own drivers, D1): the VideoCore IV's video engine on the four Pis --
# bcm2835-codec (H.264 decode and encode, JPEG, resize as V4L2 memory-to-memory devices) and vc-sm-cma (its
# buffers from CMA, as dma-bufs), on the Pi kernel's VCHIQ and MMAL.  Its whole drivers/staging/vc04_services
# but bcm2835-audio (mainline's: the Pi kernel's asks the firmware for displays; HDMI's sound is vc4's), and of
# the media core only what those need: the VideoCore's 128-column NV12, the camera's grey-world white balance,
# videobuf2's vb2_core_expbuf_dmabuf.  bcm2835-isp comes along off (its uapi header not taken: X18f's cameras).
# On arm alone (tools/kernel.py: patches\linux-ARCH).  GPL-2.0, as the kernel.
import difflib, json, os, subprocess, sys, tarfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
os.environ['GEMX_ARCH'] = 'arm'
sys.path.insert(0, HERE)
import fetch, kernel  # noqa: E402

RPI_SHA = '490c210a4ff05d4684d556381af5e80e41fb0d38'        # rpi-6.18.y, 2026-11-24
RPI = os.path.join(fetch.DL, 'rpi-linux-' + RPI_SHA[:8])
SUB = 'drivers/staging/vc04_services/'
VB2C, VB2H = 'drivers/media/common/videobuf2/videobuf2-core.c', 'include/media/videobuf2-core.h'
MEDIA = ('include/uapi/linux/videodev2.h', 'drivers/media/v4l2-core/v4l2-ioctl.c', 'include/uapi/linux/v4l2-controls.h',
         'drivers/media/v4l2-core/v4l2-ctrls-defs.c', VB2C, VB2H)
OUT = os.path.join(REPO, 'patches', 'linux-arm', 'rpi-vc04-services.patch')


def get(path):
    dst = os.path.join(RPI, *path.split('/'))
    if not os.path.exists(dst):
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        url = 'https://raw.githubusercontent.com/raspberrypi/linux/%s/%s' % (RPI_SHA, path)
        with urllib.request.urlopen(url) as r, open(dst, 'wb') as o:
            o.write(r.read())


def walk(path):
    r = subprocess.run(['gh', 'api', 'repos/raspberrypi/linux/contents/%s?ref=%s' % (path, RPI_SHA)],
                       capture_output=True, text=True, check=True)
    for e in json.loads(r.stdout):
        walk(e['path']) if e['type'] == 'dir' else get(e['path']) if e['type'] == 'file' else None


def add_after(t, anchor, line):
    assert t.count(anchor) == 1, anchor
    i = t.index('\n', t.index(anchor) + len(anchor)) + 1
    return t[:i] + line + t[i:]


def span(t, a, b):
    i = t.index(a)
    return t[i:t.index(b, i) + len(b)]


def read(path):
    return open(os.path.join(RPI, *path.split('/')), 'rb').read().decode('utf-8')


def make():
    top = kernel.version() + '/'
    base = {}
    with tarfile.open(kernel.tarball()) as tf:
        for m in tf:
            n = m.name[len(top):] if m.name.startswith(top) else None
            if n and m.isfile() and (n.startswith(SUB) or n in MEDIA):
                base[n] = tf.extractfile(m).read().decode('utf-8')
    new = {}
    for d, _, fs in os.walk(os.path.join(RPI, *SUB.split('/'))):
        for f in fs:
            n = os.path.relpath(os.path.join(d, f), RPI).replace('\\', '/')
            if not n.startswith(SUB + 'bcm2835-audio/'):
                new[n] = read(n)
    gone = [n for n in base if n.startswith(SUB) and n not in new and '/bcm2835-audio/' not in n]
    assert not gone, gone
    # the VideoCore's 128-column NV12 (the codec's output)
    new[MEDIA[0]] = add_after(
        base[MEDIA[0]], "#define V4L2_PIX_FMT_NV12_16L16 v4l2_fourcc('H', 'M', '1', '2')",
        "#define V4L2_PIX_FMT_NV12_COL128 v4l2_fourcc('N', 'C', '1', '2') /* 12  Y/CbCr 4:2:0 128 pixel wide column */\n"
        "#define V4L2_PIX_FMT_NV12_10_COL128 v4l2_fourcc('N', 'C', '3', '0')\n")
    new[MEDIA[1]] = add_after(
        base[MEDIA[1]], 'case V4L2_PIX_FMT_NV12_16L16:',
        '\tcase V4L2_PIX_FMT_NV12_COL128: descr = "Y/CbCr 4:2:0 (128b cols)"; break;\n'
        '\tcase V4L2_PIX_FMT_NV12_10_COL128: descr = "10-bit Y/CbCr 4:2:0 (128b cols)"; break;\n')
    # the camera's grey-world white balance (bcm2835-camera's controls.c)
    new[MEDIA[2]] = add_after(base[MEDIA[2]], 'V4L2_WHITE_BALANCE_SHADE\t\t= 9,', '\tV4L2_WHITE_BALANCE_GREYWORLD\t\t= 10,\n')
    q = base[MEDIA[3]]
    assert q.count('\t\t"Shade",\n\t\tNULL,') == 1
    new[MEDIA[3]] = q.replace('\t\t"Shade",\n\t\tNULL,', '\t\t"Shade",\n\t\t"Greyworld",\n\t\tNULL,')
    # videobuf2: a buffer exported as a dma_buf without a file descriptor (the codec's to vc-sm-cma), the Pi
    # kernel's vb2_core_expbuf split in two
    mc, mh = base[VB2C], base[VB2H]
    new[VB2C] = mc.replace(span(mc, 'int vb2_core_expbuf(struct vb2_queue *q', 'EXPORT_SYMBOL_GPL(vb2_core_expbuf);'),
                           span(read(VB2C), 'int vb2_core_expbuf_dmabuf(struct vb2_queue *q',
                                'EXPORT_SYMBOL_GPL(vb2_core_expbuf);'))
    anchor = '/**\n * vb2_core_expbuf() -'
    assert mh.count(anchor) == 1
    new[VB2H] = mh.replace(anchor, span(read(VB2H), '/**\n * vb2_core_expbuf_dmabuf()',
                                        'struct dma_buf **dmabuf);\n') + '\n' + anchor)
    # (the header is in the patches' hash, the kernel tree's name: change it only with the patch)
    out = ['# rpi-vc04-services.patch - the Raspberry Pi kernel\'s VideoCore services on mainline (X18d2, D37: the one\n',
           '# exception to the kernel\'s own drivers, D1): drivers/staging/vc04_services as raspberrypi/linux rpi-6.18.y\n',
           "# has it at %s (bcm2835-audio mainline's) -- VCHIQ and MMAL as it keeps them, bcm2835-codec (the video engine as\n" % RPI_SHA,
           '# a V4L2 memory-to-memory device: H.264 decode and encode, JPEG, resize), vc-sm-cma (its buffers from CMA,\n',
           '# dma-buf), bcm2835-isp (its uapi not taken: off in the configuration) -- and the VideoCore\'s 128-column\n',
           '# NV12 in videodev2.h and v4l2-ioctl.c, the camera\'s grey-world white balance in v4l2-controls.h, and\n',
           '# videobuf2\'s vb2_core_expbuf_dmabuf (a buffer as a dma_buf, for vc-sm-cma).  GPL-2.0.\n',
           '# Applied on arm only (patches\\linux-arm).  Written by a script from the pinned files, not by hand.\n']
    files = 0
    for n in sorted(new):
        a, b = base.get(n), new[n]
        if a == b:
            continue
        al, bl = (a.splitlines(True) if a is not None else []), b.splitlines(True)
        for l in (al, bl):
            if l and not l[-1].endswith('\n'):
                l[-1] += '\n'
        out += difflib.unified_diff(al, bl, 'a/' + n if a is not None else '/dev/null', 'b/' + n, n=3)
        files += 1
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, 'w', encoding='utf-8', newline='\n').write(''.join(out))
    print('rpivc04: %d files, %d lines -> %s' % (files, len(out), os.path.relpath(OUT, REPO)))


if __name__ == '__main__':
    if sys.argv[1:] == ['fetch']:
        walk(SUB.rstrip('/'))
        get(VB2C)
        get(VB2H)
    make()
