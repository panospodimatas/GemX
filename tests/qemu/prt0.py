# prt0.py - gate prt0 (X9c): printing -- the NetBSD edition's prt0 (the bare-metal edition's PRT gate) on GemX
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\prt0.py [DISK]
#
# tests/qemu/ippsim.py's printers on the host (10.0.2.2 to QEMU's guest): an IPP Everywhere printer (8631),
# the same in TLS (8632), an Apple-raster one (/ipp/urf), raw ports for PCL (9100) and ESC/P 2 (9101), a
# DNS-SD responder answering unicast (15353).  A copy of the base0 disk boots; as the gate person (an admin:
# the machine's printers, /var/db/gem/printers, are the admins' to set -- wheel's; the print queue,
# /var/spool/gem, the person at the screen's), over SSH:
#   P1  tests/gem/prntest, without GEM: PRINTERS.INF written and read, the driver's information, the same
#       pages four ways -- the queue (PWG raster, A4), /tmp/prt/OUT.PDF, Laser in landscape, Letter at 600 dpi;
#   PRINTD.PRG /FIND (DNS-SD), /QUERY over IPP and over TLS (ipps://, the system's OpenSSL), /ADD Air (URF);
#   P2  a page each queued to Air and to Dot (ESC/P 2 on 9101); PRINTD /ONCE sends the five jobs; /LIST empty.
# Then what the host's printers received, decoded (tests/qemu/pwg.py): PWG raster over IPP, its pages' sizes
# and colours, Letter's two copies and both sides; URF to Air; PCL on 9100; ESC/P 2 on 9101 -- and the PDF.
# Last, the VDI starting PRINTD.PRG itself: prntest P4 queues a page to Air with no server running, sent by
# the PRINTD the VDI started.  The pages are kept as PNGs in out\prt0\sim.
import json, os, re, shutil, subprocess, sys, time, zlib
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import ippsim  # noqa: E402
import pwg  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'prt0')
PRINTD = '/System/GEM/libexec/PRINTD.PRG'
PRNTEST = '~/prntest'

res = []


def check(ok, what, detail=''):
    ok = bool(ok)
    res.append(ok)
    print('prt0: %-100s %s%s' % (what, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-1200:]) if detail and not ok else ''))
    sys.stdout.flush()


def ssh_args():
    return [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'), '-o', 'StrictHostKeyChecking=accept-new',
            '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1']


def put(local, remote):
    with open(local, 'rb') as f:
        return subprocess.run(ssh_args() + ['cat > %s && chmod 755 %s' % (remote, remote)], stdin=f,
                              capture_output=True).returncode == 0


def get(remote):
    return subprocess.run(ssh_args() + ['cat %s' % remote], capture_output=True).stdout


# ---- the NetBSD edition's prt0: what the host's printers received ----
def pdf_facts(data):
    """(pages, [media boxes], fonts embedded): cairo keeps its objects in object streams"""
    parts = [data]
    for m in re.finditer(rb'stream\r?\n', data):
        try:
            parts.append(zlib.decompressobj().decompress(data[m.end():m.end() + (4 << 20)]))
        except zlib.error:
            pass
    data = b'\n'.join(parts)
    count = [int(x) for x in re.findall(rb'/Type\s*/Pages\b[^>]*?/Count\s+(\d+)', data, re.S)] or \
        [int(x) for x in re.findall(rb'/Count\s+(\d+)', data)]
    boxes = [tuple(float(v) for v in m) for m in
             re.findall(rb'/MediaBox\s*\[\s*([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s*\]', data)]
    return (max(count) if count else 0), boxes, len(re.findall(rb'/FontFile[23]?\b', data))


def near(c, want, tol=24):
    return all(abs(a - b) <= tol for a, b in zip(c, want))


def ink(page, x0, y0, n=24):
    dark = sum(sum(px) / len(px) < 128 for px in (pwg.pixel(page, x, y) for y in range(y0, y0 + n)
                                                   for x in range(x0, x0 + n)))
    return dark / (n * n)


def check_sim(sim):
    sim = Path(sim)
    jobs = []
    for t in sorted(sim.glob('ipp-*.txt'), key=lambda f: int(f.stem.split('-')[1])):
        a = json.loads(t.read_text(encoding='utf-8'))
        jobs.append((a, next((f for f in sim.glob(t.stem + '.*') if f.suffix != '.txt'), None)))
    fmts = [a.get('document-format') for a, _ in jobs]
    check(fmts.count('image/pwg-raster') == 2 and fmts.count('image/urf') == 2,
          'IPP jobs: two PWG rasters (Office), two URF (Air: from P2 and P4)', str(fmts))
    for a, d in jobs:
        if a.get('document-format') != 'image/pwg-raster':
            continue
        ps = pwg.pages(d.read_bytes())
        for n, pg in enumerate(ps[:2], 1):
            pwg.png(sim / f'{d.stem}-{n}.png', pg[1], pg[2], pg[3], pg[4], scale=2 if pg[0]['hdpi'] == 300 else 4)
        if a.get('copies') == 2:
            check(len(ps) == 1 and ps[0][0]['hdpi'] == 600 and ps[0][1:3] == (5100, 6600) and
                  a.get('sides') == 'two-sided-long-edge' and a.get('media') == 'na_letter_8.5x11in' and
                  near(pwg.pixel(ps[0], 1000, 1040), (255, 0, 0)),
                  'PWG raster over IPP: Letter at 600 dpi, two copies, both sides, the red bar red', str(a))
        else:
            check(len(ps) == 2 and all(p[0]['hdpi'] == 300 and p[1:3] == (2480, 3508) for p in ps) and
                  near(pwg.pixel(ps[0], 500, 520), (255, 0, 0)) and near(pwg.pixel(ps[0], 1050, 525), (0, 0, 255)),
                  'PWG raster over IPP: two A4 pages at 300 dpi, the red bar and the blue circle',
                  str([p[1:3] for p in ps]))
    for a, d in jobs:
        if a.get('document-format') == 'image/urf':
            ps = pwg.urf_pages(d.read_bytes())
            pwg.png(sim / f'{d.stem}-1.png', ps[0][1], ps[0][2], ps[0][3], ps[0][4], scale=2)
            check(near(pwg.pixel(ps[0], 500, 520), (255, 0, 0)) and a.get('path') == '/ipp/urf',
                  'URF to Air (the raster made Apple\'s), the red bar red', str(pwg.pixel(ps[0], 500, 520)))
    raw = sorted(sim.glob('raw-9100-*.bin'))
    ps = pwg.pcl_pages(raw[0].read_bytes()) if len(raw) == 1 else []
    for k, pg in enumerate(ps, 1):
        pwg.png(sim / f'{raw[0].stem}-{k}.png', pg[1], pg[2], pg[3], pg[4], scale=2)
    check(len(ps) == 2 and ps[0][1] == 2480 and 0.6 < ink(ps[0], 508, 2996) < 0.95,
          'PCL on 9100 (Laser, landscape, grey): two pages, the grey bar inked', '%d streams, %d pages' %
          (len(raw), len(ps)))
    raw = sorted(sim.glob('raw-9101-*.bin'))
    ps = pwg.escp_pages(raw[0].read_bytes()) if len(raw) == 1 else []
    if ps:
        pwg.png(sim / f'{raw[0].stem}-1.png', ps[0][1], ps[0][2], ps[0][3], ps[0][4], scale=2)
    px = [pwg.pixel(ps[0], x, y) for x in range(490, 510) for y in range(510, 530)] if ps else []
    cyan, magenta = sum(1 for c in px if c[0] < 128), sum(1 for c in px if c[1] < 128)
    check(len(ps) == 1 and ps[0][2] >= 600 and magenta > 200 and cyan < 100,
          'ESC/P 2 on 9101 (Dot): a page, the red bar magenta and yellow dots', '%d pages, magenta %d, cyan %d' %
          (len(ps), magenta, cyan))


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('prt0: no %s (py -I tools\\mkdisk.py base0)' % src)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    sim_dir = os.path.join(OUT, 'sim')
    os.makedirs(sim_dir)
    gout = os.path.join(gemx.OUT, 'gem')
    prntest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'prntest.c')], os.path.join(OUT, 'prntest'),
                           ['-L' + gout, '-Wl,-rpath-link,' + gout, '-lvdi', '-ltos'], flags=gemx.gem_flags())
    sim = ippsim.start(Path(sim_dir))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 80)

    def user(cmd, name, timeout=300):
        r, out = base0.ssh(cmd, timeout=timeout)
        open(os.path.join(OUT, name + '.out'), 'w', encoding='utf-8').write(out)
        return out

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 180) and base0.ssh_ready()
        check(up and put(prntest, 'prntest'), 'INIT ready, SSH; prntest copied')
        out = user('ls -ld /var/db/gem/printers /var/spool/gem', 'dirs')
        check(re.search(r'^drwxrwsr-x\s+\d+\s+root\s+wheel\s.*/var/db/gem/printers', out, re.M) and
              re.search(r'^drwx------\s+\d+\s+gate\s.*/var/spool/gem', out, re.M),
              "the printers the admins' (root:wheel 2775: new files wheel's), the queue the person at the screen's (700)", out)
        out = user(PRNTEST, 'p1')
        check('PRNTEST done, 0' in out, 'P1: prntest without GEM -- PRINTERS.INF, the driver\'s information, the '
              'queue, PDF file, landscape, Letter', out)
        out = user('%s /FIND 10.0.2.2:15353' % PRINTD, 'find')
        check('Office Sim|ipp://10.0.2.2:8631' in out and 'Old Laser|socket://10.0.2.2:9100' in out,
              'PRINTD /FIND: Office Sim and Old Laser by DNS-SD', out)
        q1 = user('%s /QUERY ipp://10.0.2.2:8631/ipp/print' % PRINTD, 'q1')
        check('pwg' in q1 and 'duplex = 1' in q1 and 'na_letter' in q1, 'PRINTD /QUERY: Get-Printer-Attributes '
              'over IPP', q1)
        q2 = user('%s /QUERY ipps://10.0.2.2:8632/ipp/print' % PRINTD, 'q2')
        check(q1 and q2 == q1, 'PRINTD /QUERY ipps://: the same in TLS (the system\'s OpenSSL)', q2)
        out = user('%s /ADD Air ipp://10.0.2.2:8631/ipp/urf' % PRINTD, 'add')
        check('added Air' in out and 'urf' in out, 'PRINTD /ADD Air: URF alone', out)
        out = user(PRNTEST + ' P2', 'p2')
        check('PRNTEST done, 0' in out, 'P2: Dot added, a page each queued to Air and Dot', out)
        out = user('%s /ONCE' % PRINTD, 'once')
        check('PRINTD: 5 jobs sent' in out, 'PRINTD /ONCE: five jobs sent', out)
        out = user('%s /LIST' % PRINTD, 'list')
        check('PRINTD: 0 jobs' in out, 'PRINTD /LIST: the queue empty', out)
        d = get('/tmp/prt/OUT.PDF')
        open(os.path.join(OUT, 'OUT.PDF'), 'wb').write(d)
        n, boxes, fonts = pdf_facts(d)
        check(d.startswith(b'%PDF-') and n == 2 and fonts >= 2 and boxes and abs(boxes[0][2] - 595.2) < 1.5,
              '/tmp/prt/OUT.PDF: two A4 pages, their fonts embedded', '%d pages, %d fonts, %s' % (n, fonts, boxes[:1]))
        # the VDI starting PRINTD itself: no server, a page queued -- sent by the one it started
        before = len(list(Path(sim_dir).glob('ipp-*.txt')))
        out = user(PRNTEST + ' P4; sleep 1; ls /var/spool/gem', 'p4')
        for _ in range(40 * base0.SLOW):
            if len(list(Path(sim_dir).glob('ipp-*.txt'))) > before:
                break
            time.sleep(1)
        r, ps = base0.ssh("cat /proc/[0-9]*/comm 2>/dev/null | grep -c '^PRINTD.PRG$'", timeout=30)
        check(len(list(Path(sim_dir).glob('ipp-*.txt'))) > before and ps.strip() not in ('', '0'),
              'a job with no server running: the VDI started PRINTD.PRG, which sent it', out + ps)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
        sim.stop()
    try:
        check_sim(sim_dir)
    except Exception as e:                          # noqa: BLE001
        check(False, 'the printers\' pages decoded', repr(e))
    print('prt0: %d of %d checks passed' % (sum(res), len(res)))
    if not all(res):
        sys.exit(1)
    print('prt0: PASSED (pages in %s)' % sim_dir)


if __name__ == '__main__':
    main(sys.argv[1:])
