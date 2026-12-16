# grow0.py - gate grow0 (X28d): GemX-Data grown to the disk's end -- a Pi's card, or a disk written from an image
# smaller than it
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\grow0.py [DISK]
#
# DISK (default the base0 disk) copied and made GROW larger (as qemu-img resize: the image's end, zeros), so its
# GPT's backup is no longer at the disk's end and GemX-Data, its last partition, stops short.  The gate person (an
# admin) asks admind, which runs /System/libexec/sysinstall as root:
#   1. SYSTEM space: Data's size now and what it can be (sysinstall grow -n), the disk's new room seen;
#      a file put on Data; SYSTEM grow: the GPT's backup moved, Data's entry widened, BLKPG, the mounted ext4
#      grown on line -- df's /var that much larger, the file still there; SYSTEM grow again: nothing to do (0);
#      SYSTEM space: nothing left to grow
#   2. powered off, the image read here: the primary and backup GPT headers and their entries (CRCs), the backup
#      at the image's last sector, Data's end the same in both, on a 1 MiB boundary, the partitions before it
#      unchanged
#   3. started again: INIT's e2fsck -p clean on the larger Data, /var's size kept, the file still there
import os, re, shutil, struct, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import mkdisk  # noqa: E402

GROW = 2048 * mkdisk.MB     # what the disk is made larger by
PW = mkdisk.GATE_PASSWORD
MB = mkdisk.MB

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('grow0: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def put_file(local, remote):
    import subprocess
    with open(local, 'rb') as f:
        r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                            '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                            'gate@127.0.0.1', 'cat > %s' % remote], stdin=f, capture_output=True)
    return r.returncode == 0


def admin(action, timeout=300):
    """one request to admind as the gate person: (admind's code, its answer)"""
    r, out = base0.ssh("echo '%s' | ~/admintest gate %s; echo \"rc=$?\"" % (PW, action), timeout=timeout)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def space():
    """SYSTEM space's (now, then) in bytes, or None"""
    code, out = admin('SYSTEM space')
    m = re.search(r'^data\t(\d+)\t(\d+)$', out, re.M)
    return (int(m.group(1)), int(m.group(2))) if code == 0 and m else None


def var_mb():
    """/var's size in MB (df -k), or 0"""
    code, out = base0.ssh('df -k /var')
    m = re.search(r'^\S+\s+(\d+)\s+\d+\s+\d+\s+\d+%\s+/var$', out, re.M)
    return int(m.group(1)) // 1024 if code == 0 and m else 0


def gpt(path, lba, ss=512):
    """the GPT header at lba and its entries, both CRCs checked: (header fields, [(start, end, name)]) or None"""
    with open(path, 'rb') as f:
        f.seek(lba * ss)
        h = f.read(ss)
        if h[:8] != b'EFI PART':
            return None
        hs, crc = struct.unpack_from('<II', h, 12)
        if zlib.crc32(h[:16] + b'\0\0\0\0' + h[20:hs]) & 0xffffffff != crc:
            return None
        cur, back, first, last = struct.unpack_from('<QQQQ', h, 24)
        elba, count, esize, ecrc = struct.unpack_from('<QIII', h, 72)
        f.seek(elba * ss)
        ent = f.read(count * esize)
        if zlib.crc32(ent) & 0xffffffff != ecrc:
            return None
    parts = []
    for k in range(count):
        e = ent[k * esize:(k + 1) * esize]
        if e[:16] != bytes(16):
            parts.append((struct.unpack_from('<Q', e, 32)[0], struct.unpack_from('<Q', e, 40)[0],
                          e[56:128].decode('utf-16-le').rstrip('\0')))
    return {'current': cur, 'backup': back, 'last_usable': last}, parts


def boot(disk, n):
    m = base0.Machine(disk, 60 + n, vga='none', kernel=os.path.join(base0.OUT, 'KERNELA.IMG') if base0.DIRECT else None)
    up = m.wait_for(r'^GemX INIT: ready$', 180) and base0.ssh_ready()
    return m, up


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('grow0: no %s (py -I tools\\mkdisk.py base0)' % src)
    out = os.path.join(os.path.dirname(base0.OUT), 'grow0')
    os.makedirs(out, exist_ok=True)
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(out, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'grow.img')
    shutil.copyfile(src, disk)
    small = os.path.getsize(disk)
    before = gpt(disk, 1)
    # the room the disk already had after Data (base0's 32-bit ARM disk is 8 GB, its partitions end near 5.4 GB; on the
    # PC none): Data grows by it and GROW together, less the backup table's 33 sectors
    od = before and [x for x in before[1] if x[2] == 'GemX-Data']
    spare = max(0, small - (od[0][1] + 1 + 33) * 512) if od else 0
    grows = GROW + spare
    with open(disk, 'r+b') as f:                # (qemu-img resize's: the raw image longer, zeros at its end)
        f.truncate(small + GROW)
    if not base0.DIRECT:
        shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = None
    try:
        # ---- 1. grown on line ----
        m, up = boot(disk, 1)
        check('1: INIT ready, SSH', up, m.text()[-300:])
        ok = put_file(admintest, 'admintest') and base0.ssh('chmod 755 ~/admintest')[0] == 0
        check('1: admintest put on the machine', ok)
        s = space()
        check('1: SYSTEM space: Data can grow by the disk\'s new room (%s, %d MB of it before)' % (
                  s and '%d MB -> %d MB' % (s[0] // MB, s[1] // MB), spare // MB),
              s and grows - 2 * MB <= s[1] - s[0] <= grows, admin('SYSTEM space')[1])
        mb0 = var_mb()
        code, _ = base0.ssh('echo grow0 > ~/grow0.txt && sync')
        check('1: a file on Data (~/grow0.txt)', code == 0)
        code, out1 = admin('SYSTEM grow')
        check('1: SYSTEM grow: the GPT written and read back, ext4 grown', code == 0 and
              re.search(r'the GPT written and read back', out1) and re.search(r"Data's ext4 from \d+ MB to \d+ MB", out1), out1)
        mb1 = var_mb()
        check('1: /var %d MB -> %d MB (by about %d MB)' % (mb0, mb1, grows // MB),
              mb0 and grows // MB * 9 // 10 <= mb1 - mb0 <= grows // MB + 8, base0.ssh('df -k /var')[1])   # (ext4's own: inode tables)
        code, out = base0.ssh('cat ~/grow0.txt')
        check('1: the file kept', code == 0 and out.strip() == 'grow0', out)
        code, out2 = admin('SYSTEM grow')
        check('1: SYSTEM grow again: nothing to do (0)', code == 0 and 'already reaches the disk\'s end' in out2, out2)
        s2 = space()
        check('1: SYSTEM space: nothing left to grow', s2 and s2[0] == s2[1] and s2[0] == s[1], str(s2))
        base0.ssh('poweroff')
        check('1: powered off', m.ended(90))
        m.kill()
        # ---- 2. the table, read here ----
        last = (small + GROW) // 512 - 1
        p, b = gpt(disk, 1), gpt(disk, last)
        check('2: the primary GPT and its entries (CRCs)', p is not None)
        check('2: the backup GPT at the disk\'s last sector (CRCs)', b is not None and p is not None and
              p[0]['backup'] == last and b[0]['current'] == last, str(p and p[0]))
        if p and b and before:
            pd = [x for x in p[1] if x[2] == 'GemX-Data']
            bd = [x for x in b[1] if x[2] == 'GemX-Data']
            od = [x for x in before[1] if x[2] == 'GemX-Data']
            check('2: GemX-Data\'s end the same in both, on a 1 MiB boundary, past its old end',
                  pd and bd and pd == bd and (pd[0][1] + 1) % 2048 == 0 and od and pd[0][1] > od[0][1] and
                  pd[0][0] == od[0][0], '%s %s %s' % (pd, bd, od))
            check('2: the partitions before it unchanged',
                  [x for x in p[1] if x[2] != 'GemX-Data'] == [x for x in before[1] if x[2] != 'GemX-Data'])
        else:
            check('2: GemX-Data in both tables', False, str(before and before[1]))
        # ---- 3. started again ----
        m, up = boot(disk, 2)
        check('3: INIT ready, SSH', up, m.text()[-300:])
        check('3: INIT\'s e2fsck -p clean on the larger Data',
              re.search(r'^GemX INIT: Data: e2fsck -p /dev/%s5: 0$' % base0.DISK, m.text(), re.M),
              '\n'.join(re.findall(r'^GemX INIT: Data.*$', m.text(), re.M)))
        mb2 = var_mb()
        check('3: /var\'s size kept (%d MB)' % mb2, mb2 == mb1)
        code, out = base0.ssh('cat ~/grow0.txt')
        check('3: the file kept', code == 0 and out.strip() == 'grow0', out)
        base0.ssh('poweroff')
        m.ended(90)
    finally:
        if m:
            m.kill()
    print('grow0: %s (%d of %d checks)' % ('PASSED' if all(checks) else 'FAILED', sum(checks), len(checks)))
    sys.exit(0 if all(checks) else 1)


if __name__ == '__main__':
    main(sys.argv[1:])
