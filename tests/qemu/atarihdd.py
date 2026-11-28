# atarihdd.py - an Atari hard disk's files on GemX's C: (D31): a test disk with them in the gate person's ~/Atari
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\atarihdd.py FOLDER [DISK]
#
# FOLDER is an Atari C: drive as an emulator keeps it on Windows (Hatari's GEMDOS drive, say); DISK a base0 disk
# (out\base0\disk.img when not given).  The disk is copied to out\atari\disk.img and booted on its own SSH port and
# in its own folder (out\atari: firmware variables, serial log, the gate's key), so it runs beside a gate; FOLDER's
# tree goes to /home/gate/Atari as one tar stream -- names as they are (the home folds case), programs (.PRG .TOS
# .TTP .APP .ACC .GTP) executable, the rest 0644 -- and is counted back.  out\atari\disk.img keeps it for the
# programs' tests (atari1).  The files are the person's, not the project's: nothing of them goes into the tree.
import io, os, shutil, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402

PROGRAMS = ('.prg', '.tos', '.ttp', '.app', '.acc', '.gtp')
ATARI = '/home/gate/Atari'
OUT = os.path.join(os.path.dirname(base0.OUT), 'atari')


def tar_of(folder):
    """FOLDER's tree as a tar (bytes), and how many files and folders"""
    buf = io.BytesIO()
    files = dirs = 0
    with tarfile.open(fileobj=buf, mode='w', format=tarfile.PAX_FORMAT) as t:
        for root, ds, fs in os.walk(folder):
            ds.sort()
            for d in ds:
                p = os.path.join(root, d)
                ti = t.gettarinfo(p, os.path.relpath(p, folder).replace(os.sep, '/'))
                ti.mode, ti.uid, ti.gid, ti.uname, ti.gname = 0o755, 1000, 1000, 'gate', 'gate'
                t.addfile(ti)
                dirs += 1
            for n in sorted(fs):
                p = os.path.join(root, n)
                ti = t.gettarinfo(p, os.path.relpath(p, folder).replace(os.sep, '/'))
                ti.mode = 0o755 if os.path.splitext(n)[1].lower() in PROGRAMS else 0o644
                ti.uid, ti.gid, ti.uname, ti.gname = 1000, 1000, 'gate', 'gate'
                with open(p, 'rb') as f:
                    t.addfile(ti, f)
                files += 1
    return buf.getvalue(), files, dirs


def main(argv):
    if not argv or not os.path.isdir(argv[0]):
        sys.exit('atarihdd: FOLDER [DISK]: an Atari C: folder to put on GemX')
    folder = argv[0]
    src = argv[1] if len(argv) > 1 else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('atarihdd: no %s (py -I tools\\mkdisk.py base0)' % src)
    data, files, dirs = tar_of(folder)
    print('atarihdd: %s: %d files, %d folders, %.1f MB' % (folder, files, dirs, len(data) / 1e6))
    os.makedirs(OUT, exist_ok=True)
    shutil.copy(os.path.join(base0.OUT, 'gate_key'), os.path.join(OUT, 'gate_key'))
    shutil.copy(base0.VARS, os.path.join(OUT, 'efivars.fd'))
    for n in ('known_hosts',):
        if os.path.exists(os.path.join(OUT, n)):
            os.remove(os.path.join(OUT, n))
    disk = os.path.join(OUT, 'disk.img')
    shutil.copyfile(src, disk)
    base0.OUT, base0.PORT = OUT, base0.PORT + 5      # (beside a gate: its own folder and port; +5, never another arch's +10)
    m = base0.Machine(disk, 1)
    try:
        if not (m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()):
            sys.exit('atarihdd: GemX did not come up')
        args = [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
                '-o', 'UserKnownHostsFile=' + os.path.join(OUT, 'known_hosts').replace(os.sep, '/'),
                '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                'gate@127.0.0.1', 'mkdir -p %s && bsdtar -xpf - -C %s && echo extracted' % (ATARI, ATARI)]
        import subprocess
        r = subprocess.run(args, input=data, capture_output=True, timeout=600)
        out = (r.stdout + r.stderr).decode('utf-8', 'replace')
        if r.returncode or 'extracted' not in out:
            sys.exit('atarihdd: the copy failed: ' + out[-800:])
        r, out = base0.ssh('cd %s && echo "$(find . -type f | wc -l) $(find . -mindepth 1 -type d | wc -l) '
                           '$(du -sk . | cut -f1)"; ls -p' % (ATARI, ), timeout=120)
        got = out.split('\n')[0].split()
        print('atarihdd: on C: (%s): %s files, %s folders, %s KB' % (ATARI, *got[:3]))
        print('atarihdd: C:\\ holds: ' + ' '.join(out.split('\n')[1:]))
        ok = len(got) >= 2 and int(got[0]) >= files and int(got[1]) >= dirs
        base0.ssh('sync; poweroff')
        m.ended(60)
    finally:
        m.kill()
    if not ok:
        sys.exit('atarihdd: FAILED: %d files and %d folders sent' % (files, dirs))
    print('atarihdd: done: %s (C: with the folder\'s files)' % disk)


if __name__ == '__main__':
    main(sys.argv[1:])
