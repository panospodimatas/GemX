# app2.py - gate app2 (X11b): Numbers -- Gnumeric 1.12.61 on goffice 0.10.61 (the NetBSD edition's N17b1 gate on GemX)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app2.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH:
#   - /Applications/Numbers.gbx: Numbers.prg a link to /System/bin/gnumeric, its .inf and icon;
#   - ssconvert's exporters: Excel (xlsx), ODF (ods), PDF, CSV -- the plugins loaded;
#   - a CSV with formulas (SUM, PMT of fn-financial, CONCATENATE of fn-string) made .xlsx, the .xlsx made .ods,
#     the .ods made CSV again, recalculated: 2000, -536.82, GemX; the formulas themselves kept through xlsx and
#     ods (the .ods as Gnumeric's uncompressed XML); the .ods as PDF (goffice and cairo);
#   - the program under GEM.PRG /X: the .ods made a .gnumeric opened in Numbers' window (screenshot), a formula
#     typed after the last cell (Ctrl+End, Down, "=b5/0.5", Return), Ctrl+S saves it (read back by ssconvert:
#     4000), Ctrl+Q ends it and GEM.PRG /X with it.
# Screenshots in out\app2.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app2')
GEM = '/System/GEM/libexec/GEM.PRG'
DIR = '/home/gate/Documents/numbers'
CSV = (b'Item,Amount\nRent,1200\nFood,450.5\nCar,349.5\nTotal,=SUM(B2:B4)\n'
       b'Payment,"=ROUND(PMT(0.05/12,360,100000),2)"\nName,"=CONCATENATE(""Gem"",""-X"")"\n')
WANT = ['Item,Amount', 'Rent,1200', 'Food,450.5', 'Car,349.5', 'Total,2000', 'Payment,-536.82', 'Name,GemX']
KEYS = {'=': 'equal', '/': 'slash', '.': 'dot'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app2: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def ssh_args():
    return [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'), '-o', 'StrictHostKeyChecking=accept-new',
            '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1']


def put(data, remote):
    return subprocess.run(ssh_args() + ["cat > '%s'" % remote], input=data, capture_output=True).returncode == 0


def get(remote):
    return subprocess.run(ssh_args() + ["cat '%s'" % remote], capture_output=True).stdout


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app2: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 110, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        w, h, px = base0.ppm(p)
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/Numbers.gbx; ls -l $B/Numbers.prg; cat $B/Numbers.inf; ls $B/RESOURCE',
                           timeout=30)
        check('/Applications/Numbers.gbx: Numbers.prg (Gnumeric), its .inf and icon',
              r == 0 and '-> /System/bin/gnumeric' in out and 'name = Numbers' in out and 'gnumeric.ico' in out, out[-300:])

        r, out = base0.ssh('ssconvert --list-exporters 2>&1', timeout=60)
        ids = re.findall(r'^(Gnumeric_\S+)', out, re.M)
        need = ['Gnumeric_Excel:xlsx', 'Gnumeric_OpenCalc:odf', 'Gnumeric_pdf:pdf_assistant', 'Gnumeric_stf:stf_csv']
        check('ssconvert: %d exporters, among them xlsx, ods, PDF and CSV' % len(ids), all(n in ids for n in need),
              out[-600:])

        base0.ssh('mkdir -p %s; rm -f %s/*' % (DIR, DIR), timeout=30)
        put(CSV, DIR + '/a.csv')
        r, out = base0.ssh('cd %s; ssconvert a.csv a.xlsx && ssconvert a.xlsx a.ods && ssconvert --recalc a.ods b.csv && '
                           'cat b.csv' % DIR, timeout=180)
        lines = [l.strip() for l in out.strip().split('\n')]
        check('CSV -> xlsx -> ods -> CSV, recalculated: SUM 2000, PMT -536.82, CONCATENATE GemX',
              r == 0 and lines[-len(WANT):] == WANT, out[-500:])

        r, out = base0.ssh('cd %s; ssconvert -T Gnumeric_XmlIO:sax:0 a.ods a.xml' % DIR, timeout=120)
        xml = get(DIR + '/a.xml').decode('utf-8', 'replace')
        open(os.path.join(OUT, 'a.xml'), 'w', encoding='utf-8').write(xml)
        found = ' | '.join(re.findall(r'>(=[^<]*)<', xml))
        low = found.lower()
        check("the formulas kept through xlsx and ods (Gnumeric's XML)",
              r == 0 and '=sum(b2:b4)' in low and re.search(r'pmt\(0\.050*\d*/12,360,100000\)', low) and 'concat(' in low,
              found[-500:])

        r, out = base0.ssh('cd %s; ssconvert a.ods a.pdf && head -c 5 a.pdf; echo; ls -l a.pdf' % DIR, timeout=120)
        check('the .ods as PDF (goffice, cairo)', r == 0 and out.startswith('%PDF-'), out[-300:])

        base0.ssh('cd %s; ssconvert a.ods c.gnumeric' % DIR, timeout=120)
        log = '/tmp/numbers.out'
        base0.ssh('cd /tmp; (%s /X /System/bin/gnumeric +%s/c.gnumeric > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, DIR, log), timeout=30)
        n = 0
        for _ in range(60 * base0.SLOW):
            time.sleep(2 * base0.SLOW)
            n = shot('numbers')
            if n > 40:
                break
        time.sleep(5 * base0.SLOW)
        n = shot('numbers')
        check("Numbers' window drawn on the display (%d colours)" % n, n > 40)
        m.keys('ctrl', 'end')
        time.sleep(0.5)
        m.keys('down')
        time.sleep(0.5)
        for ch in '=b5/0.5':
            m.keys(KEYS.get(ch, ch))
            time.sleep(0.15)
        m.keys('ret')
        time.sleep(1)
        shot('numbers-typed')
        m.keys('ctrl', 's')
        out = ''
        for _ in range(30 * base0.SLOW):
            time.sleep(1)
            r, out = base0.ssh('cd %s; ssconvert c.gnumeric d.csv 2>&1; cat d.csv' % DIR, timeout=60)
            if re.search(r'^,4000$', out, re.M):
                break
        check('a formula typed into a cell (=B5/0.5), Ctrl+S saved: 4000 read back', re.search(r'^,4000$', out, re.M),
              out[-400:])
        m.keys('ctrl', 'q')
        text = ''
        for _ in range(40 * base0.SLOW):
            time.sleep(1)
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(r'^GEM: ended', text, re.M):
                break
        open(os.path.join(OUT, 'numbers.out.log'), 'w', encoding='utf-8').write(text)
        check('Ctrl+Q: Numbers ended, GEM.PRG /X with it', re.search(r'^GEM: ended$', text, re.M), text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app2: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app2: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
