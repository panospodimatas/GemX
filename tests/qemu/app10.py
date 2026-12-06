# app10.py - gate app10 (X11f4): Archives -- archives expanded, items compressed, by libarchive; bsdtar
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app10.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard:
#   - /Applications/Archives.gbx: its program, .inf (its types: zip, tar.gz ...) and icon; bsdtar there;
#   - archives made here (bsdtar) and on the build machine (Python's tarfile and gzip): a .tar.gz whose one top
#     folder's name is taken beside it, a .zip of two files, a .tar with "../evil.txt" and "/tmp/abs.txt" in it,
#     a file compressed alone (notes.txt.gz);
#   - Archives under GEM.PRG /X with the four (the Desktop's way): "proj 2" (the one folder, its name taken),
#     "pair" (a folder named after it), "evil" holding good.txt alone -- nothing outside it, the two refused said in
#     a message (answered) --, notes.txt; it ends by itself;
#   - ARCHIVES -z with a folder and a file: Archive.zip beside them, bsdtar reads both back.
import gzip, io, os, re, shutil, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import pim0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app10')
GEM = '/System/GEM/libexec/GEM.PRG'
PRG = '/Applications/Archives.gbx/Archives.prg'
HOME = '/home/gate'
LF = chr(10)

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app10: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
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


def evil_tar():
    b = io.BytesIO()
    with tarfile.open(fileobj=b, mode='w') as t:
        for name, data in (('good.txt', b'good' + LF.encode()), ('../evil.txt', b'evil' + LF.encode()),
                           ('/tmp/abs.txt', b'abs' + LF.encode())):
            ti = tarfile.TarInfo(name)
            ti.size = len(data)
            ti.mode = 0o4755 if name == 'good.txt' else 0o644      # (a set-user-ID bit: not kept)
            t.addfile(ti, io.BytesIO(data))
    return b.getvalue()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app10: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 121, gem=True)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/Archives.gbx; ls $B $B/RESOURCE; grep ^types $B/Archives.inf; bsdtar --version',
                           timeout=30)
        check('/Applications/Archives.gbx: its program, .inf (zip, tar.gz ...) and icon; bsdtar (libarchive 3.8.10)',
              r == 0 and 'Archives.prg' in out and 'Archives.ico' in out and '*.zip,*.tar,*.tgz' in out
              and 'libarchive 3.8.10' in out, out)

        r, out = base0.ssh("cd ~ && mkdir -p proj/sub /tmp/z && echo alpha > proj/a.txt && echo beta > proj/sub/b.txt && "
                           "bsdtar -czf proj.tar.gz proj && echo one > /tmp/z/one.txt && echo two > /tmp/z/two.txt && "
                           "(cd /tmp/z && bsdtar --format zip -cf ~/pair.zip one.txt two.txt) && ls", timeout=60)
        ok = pim0.put(evil_tar(), HOME + '/evil.tar') and pim0.put(gzip.compress(('the notes' + LF).encode()),
                                                                    HOME + '/notes.txt.gz')
        check('archives made: proj.tar.gz (proj beside it), pair.zip, evil.tar, notes.txt.gz',
              ok and 'proj.tar.gz' in out and 'pair.zip' in out, out)

        prg = base0.app_prg('Archives')            # (AXAPPS: a build since the disk)
        if os.environ.get('APP10_PRG'):           # (a build tried without a new disk)
            pim0.put(open(os.environ['APP10_PRG'], 'rb').read(), '/tmp/Archives.prg', '755')
            prg = '/tmp/Archives.prg'
        log = '/tmp/arc.out'
        base0.ssh('cd /tmp; (AXTRACE=1 NAPPGUI_TRACE=1 %s /X %s +%s/proj.tar.gz +%s/pair.zip +%s/notes.txt.gz +%s/evil.tar > %s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (GEM, prg, HOME, HOME, HOME, HOME, log), timeout=30)
        text = wait_log(log, r'^ARCHIVES: (expanded|not expanded) %s/evil.tar' % HOME, 60)
        time.sleep(2 * base0.SLOW)
        m.keys('ret')                               # (the message: OK)
        text = wait_log(log, r'^GEM: ended', 30)
        r, out = base0.ssh("cd ~ && ls -1 && echo --- && cat 'proj 2/a.txt' 'proj 2/sub/b.txt' pair/one.txt pair/two.txt "
                           "notes.txt evil/good.txt && ls -l evil/good.txt && ls evil; ls ~/evil.txt /tmp/abs.txt 2>&1",
                           timeout=30)
        check('proj.tar.gz: its one folder as "proj 2" (proj taken); pair.zip: a folder "pair"; notes.txt.gz: notes.txt',
              all(re.search(r'^ARCHIVES: expanded %s/%s into %s/%s, \d+ entries$' % (HOME, re.escape(a), HOME, re.escape(d)),
                            text, re.M) for a, d in (('proj.tar.gz', 'proj 2'), ('pair.zip', 'pair'),
                                                     ('notes.txt.gz', 'notes.txt')))
              and all(w in out for w in ('alpha', 'beta', 'one', 'two', 'the notes')), text[-600:] + out)
        check('evil.tar: good.txt alone in "evil" (its set-user-ID bit gone), ../evil.txt and /tmp/abs.txt refused',
              re.search(r'^ARCHIVES: 2 entries not taken \(outside the folder\)$', text, re.M) and 'good' in out
              and re.search(r'^-rwxr-xr-x ', out, re.M) and 'No such file' in out and out.count('No such file') == 2,
              text[-500:] + out)
        check('Archives ended by itself once all were done', re.search(r'^ARCHIVES: ended$', text, re.M) and
              re.search(r'^GEM: ended', text, re.M), text[-300:])

        log = '/tmp/arc2.out'
        base0.ssh('cd /tmp; (AXTRACE=1 NAPPGUI_TRACE=1 %s /X %s +-z +%s/proj +%s/notes.txt > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, prg, HOME, HOME, log), timeout=30)
        text = wait_log(log, r'^GEM: ended', 60)
        r, out = base0.ssh('bsdtar -tf ~/Archive.zip | sort', timeout=30)
        check('ARCHIVES -z: Archive.zip beside them, bsdtar reads both back',
              re.search(r'^ARCHIVES: compressed 2 items into %s/Archive\.zip$' % HOME, text, re.M)
              and 'proj/a.txt' in out and 'proj/sub/b.txt' in out and 'notes.txt' in out, text[-400:] + out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app10: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app10: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
