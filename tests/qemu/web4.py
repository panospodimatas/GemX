# web4.py - gate web4 (X10e): printing and the clipboard in NetsurfWPE (the NetBSD edition's N12b6 gate on GemX)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web4.py [DISK]
#
# A copy of the base0 disk boots with a display.  Over SSH, as the gate person, under GEM.PRG /X, NetsurfWPE with
# tests/web/print.html:
#   - copy: a click on the page selects its text "Hello from WebKit 7", Ctrl+C (NetSurf's Copy, WebKit's editing
#     command): WebKit's clipboard is GTK's, whose text GDK writes to GEM's scrap folder (SCRAP.TXT);
#   - paste: another program's copy (SCRAP.TXT written anew), a click in the page's field, Ctrl+V: WebKit pastes it
#     (wpe-display-gtk.c's clipboard, told the scrap is newer) and the page's title shows it;
#   - print: Ctrl+P, NetSurf's Print: GTK's print operation is GEM's -- the AES's print dialog (screenshot), Return
#     its Print button, "PDF file" when no printer is set up -- and WebKit lays the page out for print
#     (webkit_web_view_get_print_page): three pages (CSS page breaks), the print-only block (red) on the first and
#     not the screen-only one (blue), in ~/Documents/TITLE.pdf; the pages' images taken out of the PDF as PNGs.
# Screenshots and pages in out\web4.
import os, re, shutil, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'web4')
GEM = '/System/GEM/libexec/GEM.PRG'
WEB = '/home/gate/web'
SCRAP = '/home/gate/.local/share/gemx/clipboard/SCRAP.TXT'
DOCS = '/home/gate/Documents'
BLUE, GOLD, RED = (0, 0, 255), (255, 215, 0), (255, 0, 0)

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web4: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def get(remote):
    return subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                           '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                           '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                           'gate@127.0.0.1', "cat '%s'" % remote], capture_output=True).stdout


def near(a, b, tol=40):
    return all(abs(x - y) < tol for x, y in zip(a, b))


def pdf_pages(data):
    """the PDF's pages' media boxes (cairo's /Type /Page objects, also those in object streams)"""
    parts = [data]
    for m in re.finditer(rb'stream\r?\n', data):
        try:
            parts.append(zlib.decompressobj().decompress(data[m.end():m.end() + (8 << 20)]))
        except zlib.error:
            pass
    text = b'\n'.join(parts)
    pages = re.findall(rb'/Type\s*/Page\b(?!s)[^>]*?/MediaBox\s*\[\s*([\d.\s]+)\]', text)
    if not pages:
        pages = re.findall(rb'/MediaBox\s*\[\s*([\d.\s]+)\][^>]*?/Type\s*/Page\b(?!s)', text)
    return [tuple(float(v) for v in p.split()) for p in pages]


def pdf_images(data):
    """the PDF's images, in order, as RGB: (width, height, rows of RGB bytes) -- cairo keeps a page without
    colour as grey (/DeviceGray)"""
    out = []
    for m in re.finditer(rb'<<(.{0,600}?)>>\s*stream\r?\n', data, re.S):
        d = m.group(1)
        if b'/Image' not in d or b'/FlateDecode' not in d or not (b'/DeviceRGB' in d or b'/DeviceGray' in d):
            continue
        w = int(re.search(rb'/Width\s+(\d+)', d).group(1))
        h = int(re.search(rb'/Height\s+(\d+)', d).group(1))
        n = 3 if b'/DeviceRGB' in d else 1
        try:
            raw = zlib.decompressobj().decompress(data[m.end():m.end() + w * h * n + (1 << 20)])
        except zlib.error:
            continue
        if len(raw) < w * h * n:
            continue
        out.append((w, h, raw if n == 3 else bytes(b for g in raw[:w * h] for b in (g, g, g))))
    return out


def write_png(path, w, h, rgb):
    def chunk(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    rows = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
                           chunk(b'IDAT', zlib.compress(rows, 6)) + chunk(b'IEND', b''))


def count_colour(w, h, rgb, colour, step=4):
    n = 0
    for y in range(0, h, step):
        row = y * w * 3
        for x in range(0, w, step):
            if near(rgb[row + x * 3:row + x * 3 + 3], colour):
                n += 1
    return n


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('web4: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 104, gem=True)
    log = '/tmp/nswpe.out'

    def wait_for(pattern, secs=180):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, 'nswpe.out.log'), 'w', encoding='utf-8').write(text)
        return text

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        return base0.ppm(p)

    def find(colour, name):
        w, h, at = shot(name)
        pts = [(x, y) for y in range(40, h - 40, 3) for x in range(0, 720, 3) if near(at(x, y), colour, 24)]
        if not pts:
            return None
        return sum(p[0] for p in pts) // len(pts), sum(p[1] for p in pts) // len(pts)

    def click(at):
        m.pointer(at[0], at[1], click='left')
        time.sleep(1)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s' % WEB, timeout=30)
        ok = gem0a.put(os.path.join(REPO, 'tests', 'web', 'print.html'), 'web/print.html')
        check('INIT ready, SSH; print.html in ~/web', up and ok)
        base0.ssh('rm -f %s %s/*.pdf %s/*.PDF; cd /tmp; (env NSWPE_TRACE=1 %s /X /System/bin/netsurf-wpe +--window_x=0 '
                  '+--window_y=40 +--window_width=720 +--window_height=600 +file://%s/print.html > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (SCRAP, DOCS, DOCS, GEM, WEB, log), timeout=30)
        text = wait_for(r'^NSWPE title Print test')
        check('NetsurfWPE: print.html loaded', re.search(r'^NSWPE title Print test$', text, re.M), text[-600:])
        time.sleep(6 * base0.SLOW)
        blue = find(BLUE, 'page')
        if blue:
            click(blue)                     # the view focused; the page selects its text at a click
        m.keys('ctrl', 'c')
        scrap = ''
        for _ in range(20 * base0.SLOW):
            scrap = base0.ssh('cat %s 2>/dev/null' % SCRAP, timeout=30)[1]
            if 'Hello' in scrap:
                break
            time.sleep(1)
        check("copy: WebKit's selection in GEM's scrap folder, SCRAP.TXT",
              blue and scrap.strip() == 'Hello from WebKit 7', 'blue %s, scrap %r' % (blue, scrap[:80]))
        time.sleep(1.5)                     # SCRAP.TXT's time another second
        base0.ssh("printf 'from GEM scrap 42' > %s.NEW && mv %s.NEW %s" % (SCRAP, SCRAP, SCRAP), timeout=30)
        gold = find(GOLD, 'field')
        if gold:
            click(gold)
        m.keys('ctrl', 'v')
        text = wait_for(r'^NSWPE title PASTED:', secs=30)
        check("paste: another program's copy (the scrap) pasted into the page's field",
              re.search(r'^NSWPE title PASTED:from GEM scrap 42$', text, re.M), 'gold %s; %s' % (gold, text[-300:]))
        if blue:
            click(blue)
        m.keys('ctrl', 'p')
        wait_for(r'^GTKPRINT|^NSWPE print', secs=8)
        time.sleep(4 * base0.SLOW)
        shot('print-dialog')
        m.keys('ret')
        text = wait_for(r'^NSWPE print (done|cancelled|failed)', secs=120)
        check('Ctrl+P: GEM\'s print dialog, its Print: "PDF file" (no printer set up)',
              re.search(r'^GTKPRINT: dialog print, printer 0', text, re.M) and
              re.search(r'^GTKPRINT: printing on a PDF file', text, re.M), text[-500:])
        mp = re.search(r'^NSWPE print (\d+) pages of (\d+)x(\d+) at (\d+) dpi', text, re.M)
        check("WebKit's print layout: three pages (the page breaks), printed%s" %
              (' (%sx%s CSS px at %s dpi)' % mp.group(2, 3, 4) if mp else ''),
              mp and mp.group(1) == '3' and re.search(r'^NSWPE print done', text, re.M), text[-500:])
        name = base0.ssh("ls -t %s | grep -i '\\.pdf$' | head -1" % DOCS, timeout=30)[1].strip()
        data = get('%s/%s' % (DOCS, name)) if name else b''
        open(os.path.join(OUT, 'PRINT.PDF'), 'wb').write(data)
        pages = pdf_pages(data)
        sizes = set((round(p[2]), round(p[3])) for p in pages if len(p) == 4)
        check('the PDF, named after the page (%s): three pages, A4 or Letter (%d bytes)' % (name, len(data)),
              len(pages) == 3 and sizes <= {(595, 842), (612, 792)} and name.startswith('PASTED'), 'pages %r' % pages[:4])
        imgs = pdf_images(data)
        for k, (w, h, rgb) in enumerate(imgs[:3]):
            write_png(os.path.join(OUT, 'page%d.png' % (k + 1)), w, h, rgb)
        if imgs:
            w, h, rgb = imgs[0]
            red, blue_n = count_colour(w, h, rgb, RED), count_colour(w, h, rgb, BLUE)
            dark = count_colour(w, h, rgb, (0, 0, 0), step=2)
        else:
            w = h = red = blue_n = dark = 0
        check("page 1 printed as print media: the print-only block (%d red), not the screen's (%d blue), its text "
              "(%d dark; %dx%d)" % (red, blue_n, dark, w, h), len(imgs) == 3 and red > 1000 and blue_n == 0 and dark > 500)
        out = base0.ssh("cat /proc/[0-9]*/comm 2>/dev/null | grep -c '^netsurf-wpe$'", timeout=30)[1]
        check('NetsurfWPE still running after printing', out.strip() not in ('', '0'), out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('web4: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('web4: PASSED (screenshots and pages in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
