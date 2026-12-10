# upd0.py - gate upd0 (X8c): signed A/B updates -- a system written into the other slot, tried once
# (BootNext), confirmed (BootOrder) or rolled back; tampered and older files refused (the NetBSD edition's N11 gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\upd0.py [DISK]
#
# DISK (default the base0 disk, GemX 0.8.0 in both slots) and V2.UPD, made here by tools\mkdisk.py update
# (the same system as GemX 0.8.1, signed with the gates' system key, claudelocal\gemx\keys\system-gate.pem,
# whose public half every slot has as /System/GEM/share/keys/GEMX.PEM).  From V2.UPD's header four small
# files are made: OTHER.UPD (signed by a key the machine does not trust), SIGNED.UPD (its version changed
# after signing), SAME.UPD (signed, but GemX 0.8.0: not newer), BIG.UPD (signed, a system larger than the
# slot).  They go to /tmp over SSH; V2.UPD itself is on a USB stick (tools/fat.py's FAT, UPDATES), which
# MEDIAD mounts on /Media/UPDATES at every start -- as a person brings an update, and so the machine needs no
# more memory than any other gate's (the updater reads the file where it is; /tmp is tmpfs, half the memory,
# and base0's Data too small for 1.2 GB).  The gate person (an admin) asks admind's UPDATE, which runs
# /System/libexec/update as root.  The machine is started seven times (QEMU ends at each restart; the
# firmware's variables, efivars.fd, are kept between them):
#   1. slot A, GemX 0.8.0: the updater made the boot entries Boot0A00 and Boot0B00 and put A first; the
#      refusals -- OTHER.UPD not trusted (13), SIGNED.UPD's signature (14), SAME.UPD not newer (19),
#      BIG.UPD larger than the slot (16), V2.UPD with a byte of its packed system changed (15) -- nothing
#      on trial; V2.UPD installed into B, BootNext B, a trial
#   2. slot B (the kernel's command line), GemX 0.8.1, the trial confirmed at once (GEM off): B first in
#      BootOrder; update rollback puts A first
#   3. slot A, GemX 0.8.0 again; GEM on (GEM.OFF away through admind) and V2.UPD installed into B again
#   4. slot B on trial with GEM on: confirmed once GEM.PRG takes connections; update rollback, A first
#   5. slot A: V2.UPD into B a third time; after it, a byte of B's first block changed in the disk image
#   6. slot B on trial cannot start: dm-verity refuses the damaged block, the root cannot be mounted, the
#      kernel panics and restarts the machine (panic=10)
#   7. slot A (BootNext spent, A still first): the updater says B's trial failed, marks B failed; a
#      rollback onto it refused (18).  (GEM.PRG never taking connections ends a trial the same way, by
#      the updater's restart after 120 s: GEM.PRG comes up even with no display, so no gate makes it.)
import base64, os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import fat  # noqa: E402
import gemx  # noqa: E402
import mkdisk  # noqa: E402
import mkupdate  # noqa: E402
import p256  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'upd0')
STICK = os.path.join(OUT, 'stick.img')
MEM = '1G'                  # the machine's memory: V2.UPD is on the stick, not in /tmp (see boot())
UPD = '/Media/UPDATES/V2.UPD'   # V2.UPD on the stick, as MEDIAD mounts it
PW = mkdisk.GATE_PASSWORD
OLD, NEW = mkdisk.SYSTEM_VERSION, mkdisk.UPDATE_VERSION

checks = []
GATE = 'upd0'               # (X24e, bios2.py: 'bios2', under SeaBIOS; X24d, mac1.py: 'mac1', a Mac's firmware)
BIOS = False
MAC = False                 # (the updater keeps the boot block, the firmware starts the removable path: gemxboot reads it)


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('%s: %-100s %s%s' % (GATE, name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def header_fields(path):
    """an update file's header lines, unsigned, as (name, value) pairs, and where its stream starts"""
    data = open(path, 'rb').read(8192)
    end = data.index(b'\n\n')
    lines = data[:end].decode().split('\n')
    return [tuple(l.split(' = ', 1)) for l in lines[1:]], end + 2


def resigned(fields, key_pem, change=None):
    """the header of fields (without signer and signature) signed with key_pem; change: (name, value) put in
    after signing"""
    head = 'GemX update 1\n' + ''.join('%s = %s\n' % (n, v) for n, v in fields if n not in ('signer', 'signature'))
    key = p256.load_private(key_pem)
    head += 'signer = %s\n' % base64.b64encode(p256.public_der(p256.public_pem(key))).decode()
    sig = p256.sign(key, head.encode())
    if change:
        head = re.sub(r'^%s = .*$' % change[0], '%s = %s' % change, head, flags=re.M)
    return (head + 'signature = %s\n\n' % base64.b64encode(sig).decode()).encode()


def small_files(v2):
    """OTHER.UPD, SIGNED.UPD, SAME.UPD, BIG.UPD: headers alone (each refused before its stream is read)"""
    fields, _ = header_fields(v2)
    gate = open(mkupdate.system_key()).read()
    other = p256.generate_pem()
    big = [(n, str((int(v) + 64 * mkdisk.MB * 32) // 4096 * 4096) if n == 'size' else v) for n, v in fields]
    old = [(n, OLD if n == 'version' else v) for n, v in fields]
    return {'OTHER.UPD': resigned(fields, other), 'SIGNED.UPD': resigned(fields, gate, ('version', '9.9.9')),
            'SAME.UPD': resigned(old, gate), 'BIG.UPD': resigned(big, gate)}


def damage(disk, label):
    """a byte of partition label's first block (ext4's superblock) changed in the disk image: where, or 0"""
    with open(disk, 'r+b') as f:
        f.seek(512)
        hdr = f.read(92)
        if hdr[:8] != b'EFI PART':
            return 0
        lba, count, size = (int.from_bytes(hdr[72:80], 'little'), int.from_bytes(hdr[80:84], 'little'),
                            int.from_bytes(hdr[84:88], 'little'))
        for i in range(count):
            f.seek(lba * 512 + i * size)
            e = f.read(size)
            if e[56:128].decode('utf-16-le').rstrip('\0') == label:
                where = int.from_bytes(e[32:40], 'little') * 512 + 1024 + 56   # the superblock's magic
                f.seek(where)
                b = f.read(1)
                f.seek(where)
                f.write(bytes([b[0] ^ 0xff]))
                return where
    return 0


def put_file(local, remote):
    import subprocess
    with open(local, 'rb') as f:
        r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                            '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                            'gate@127.0.0.1', 'cat > %s' % remote], stdin=f, capture_output=True)
    return r.returncode == 0


def admin(action, timeout=600):
    """one request to admind as the gate person: (admind's code, its answer)"""
    r, out = base0.ssh("echo '%s' | ~/admintest gate %s; echo \"rc=$?\"" % (PW, action), timeout=timeout)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def stick():
    """the stick with V2.UPD (the whole system with every driver and the firmware, X16: 1.2 GB packed) on xHCI: in
    every start, step 6's too -- without the controller the disk takes its PCI slot, and OVMF's own entry for the
    disk (all a Mac's firmware has to go by: mac1) names the slot, so OVMF would drop it and start its shell"""
    return ['-device', 'qemu-xhci,id=xhci', '-drive', 'if=none,id=upd,format=raw,file=' + STICK,
            '-device', 'usb-storage,drive=upd,bus=xhci.0,removable=on']


def boot(disk, n, gem_display=True):
    # MEDIAD's mount waited for, the stick being there before INIT
    m = base0.Machine(disk, 40 + n, vga='std' if gem_display else 'none', mem=MEM, extra=stick())
    up = m.wait_for(r'^GemX INIT: ready$', 180) and base0.ssh_ready()
    t = time.time() + 40
    while up and base0.ssh('test -f ' + UPD)[0] != 0 and time.time() < t:
        time.sleep(2)
    return m, up


def said(m, pat):
    return re.search(pat, m.text(), re.M)


def main(argv):
    if base0.ARCH == 'arm':
        # the Pis have no UEFI: their trial start is the firmware's tryboot (D36), which QEMU does not run (it starts
        # slot A's kernel itself) -- tried on the boards, X18g
        print('upd0: SKIPPED on 32-bit ARM: the trial start is the Pi firmware\'s tryboot, tried on the boards (X18g)')
        return
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('upd0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    v2 = os.path.join(OUT, 'V2.UPD')
    if not os.path.exists(v2) or os.path.getmtime(v2) < os.path.getmtime(src):
        mkdisk.update(v2)
    # the stick: made again each time (the gate changes one of V2.UPD's bytes on it and back)
    fat.make(STICK, (os.path.getsize(v2) >> 20) + 160, 'UPDATES', {'V2.UPD': v2})
    small = small_files(v2)
    for name, data in small.items():
        open(os.path.join(OUT, name), 'wb').write(data)
    _, stream = header_fields(v2)
    flip_at = stream + (os.path.getsize(v2) - stream) // 2
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = None
    try:
        # ---- 1. slot A ----
        m, up = boot(disk, 1)
        check('1: INIT ready, SSH', up, m.text()[-300:])
        check('1: slot A, GemX %s; the updater made the boot entries and put A first%s'
              % (OLD, ' (a BIOS: the boot block)' if BIOS else ' (a Mac: the boot block)' if MAC else ''),
              said(m, r'^GemX UPDATE: running GemX-A, GemX %s$' % re.escape(OLD)) and
              (said(m, r'^GemX UPDATE: the boot block: made, GemX-A first$') if BIOS or MAC else
               said(m, r'^GemX UPDATE: boot entry Boot0A00: GemX A') and said(m, r'^GemX UPDATE: boot entry Boot0B00')),
              '\n'.join(re.findall(r'^GemX UPDATE: .*$', m.text(), re.M)))
        ok = put_file(admintest, 'admintest') and base0.ssh('chmod 755 ~/admintest')[0] == 0
        for name in small:
            ok &= put_file(os.path.join(OUT, name), '/tmp/' + name)
        r, out = base0.ssh('wc -c < ' + UPD)
        ok &= r == 0 and out.strip() == str(os.path.getsize(v2))
        check('1: admintest and the update files in /tmp, V2.UPD (%d MB) on the stick in /Media/UPDATES'
              % (os.path.getsize(v2) >> 20), ok, out)
        code, out = admin('UPDATE status')
        check('1: update status: running GemX-A, the firmware starts GemX-A',
              code == 0 and 'running: GemX-A' in out and 'the firmware starts: GemX-A' in out and
              ('boot: a BIOS, GemX\'s boot block' if BIOS else 'boot: a Mac\'s firmware, GemX\'s boot block' if MAC else
               'boot: UEFI\'s boot entries') in out, out)
        if MAC:
            r, out = base0.ssh('sysinfo -s', timeout=30)
            check('1: System Info: the Mac by its name, Mac mini (Late 2014), and its model identifier',
                  r == 0 and 'Computer: Apple Mac mini (Late 2014)' in out and 'Model: Macmini7,1' in out, out)
        for name, want, what in (('OTHER.UPD', 13, 'signed by a key that is not trusted'),
                                 ('SIGNED.UPD', 14, 'its signature does not match'),
                                 ('SAME.UPD', 19, 'is not newer than the running'),
                                 ('BIG.UPD', 16, 'does not fit GemX-B')):
            code, out = admin('UPDATE install /tmp/' + name)
            check('1: %s refused (%d): %s' % (name, want, what), code == want and what in out, out)
        flip = "dd if=/Media/UPDATES/V2.UPD bs=1 skip=%d count=1 2>/dev/null | od -An -tu1" % flip_at
        r, b = base0.ssh(flip, timeout=30)
        byte = int(b.split()[0]) if b.split() else 0
        base0.ssh("printf \"$(printf '\\\\%%03o' %d)\" | dd of=/Media/UPDATES/V2.UPD bs=1 seek=%d count=1 conv=notrunc 2>/dev/null"
                  % (byte ^ 0x55, flip_at), timeout=30)
        code, out = admin('UPDATE install ' + UPD)
        check('1: V2.UPD with a byte of its packed system changed: refused (15), nothing written',
              code == 15 and 'does not match the signed checksums' in out and 'writing' not in out, out)
        base0.ssh("printf \"$(printf '\\\\%%03o' %d)\" | dd of=/Media/UPDATES/V2.UPD bs=1 seek=%d count=1 conv=notrunc 2>/dev/null"
                  % (byte, flip_at), timeout=30)
        code, out = admin('UPDATE install ' + UPD)
        check('1: V2.UPD installed into GemX-B, tried at the next start',
              code == 0 and 'GemX %s is in GemX-B: it is tried at the next start' % NEW in out,
              'code %d: %s' % (code, out))
        code, out = admin('UPDATE status')
        check('1: update status: next start only GemX-B, a trial', 'next start only: GemX-B' in out and
              'trial: GemX-B, GemX %s, from GemX-A' % NEW in out, out)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 2. slot B on trial: confirmed ----
        m, up = boot(disk, 2)
        r, out = base0.ssh('cat /proc/cmdline; cat /System/GEM/share/SystemVersion', timeout=30)
        check('2: slot B started (its kernel, its verity table), GemX %s' % NEW,
              up and 'PARTLABEL=GemX-B' in out and NEW in out, out)
        check('2: the trial confirmed at once (GEM off)',
              said(m, r'^GemX UPDATE: GemX-B confirmed: GemX %s$' % re.escape(NEW)),
              '\n'.join(re.findall(r'^GemX UPDATE: .*$', m.text(), re.M)))
        code, out = admin('UPDATE status')
        check('2: update status: running GemX-B, the firmware starts GemX-B, no trial',
              'running: GemX-B' in out and 'the firmware starts: GemX-B' in out and 'trial:' not in out, out)
        code, out = admin('UPDATE rollback')
        check('2: update rollback: GemX-A first again', code == 0 and 'GemX-A is started from now on' in out, out)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 3. slot A again; GEM on; V2.UPD into B again ----
        m, up = boot(disk, 3)
        r, out = base0.ssh('cat /proc/cmdline; cat /System/GEM/share/SystemVersion', timeout=30)
        check('3: slot A again, GemX %s' % OLD, up and 'PARTLABEL=GemX-A' in out and OLD in out, out)
        code, out = admin('DELETE GEM.OFF')
        code2, out2 = admin('UPDATE install ' + UPD)
        check('3: GEM on (GEM.OFF away); V2.UPD into GemX-B again, a trial', code == 0 and code2 == 0, out + out2)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 4. slot B on trial, GEM on: confirmed when GEM.PRG takes connections; rollback ----
        m, up = boot(disk, 4)
        waited = m.wait_for(r'^GemX UPDATE: GemX-B confirmed: GemX %s$' % re.escape(NEW), 180)
        check('4: slot B on trial with GEM on: confirmed once GEM.PRG took connections',
              up and said(m, r'^GemX UPDATE: GemX-B on trial: confirmed once GEM\.PRG takes connections$') and waited,
              '\n'.join(re.findall(r'^GemX (?:UPDATE|SESSION): .*$', m.text(), re.M)))
        code, out = admin('UPDATE rollback')
        check('4: update rollback: GemX-A first again', code == 0 and 'GemX-A is started from now on' in out, out)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 5. slot A: V2.UPD into B a third time; then B's system damaged on the disk ----
        m, up = boot(disk, 5)
        r, out = base0.ssh('cat /proc/cmdline', timeout=30)
        code, out2 = admin('UPDATE install ' + UPD)
        check('5: slot A; V2.UPD into GemX-B again, a trial', up and 'PARTLABEL=GemX-A' in out and code == 0,
              out + out2)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()
        where = damage(disk, 'GemX-B')
        check("5: GemX-B's first block damaged on the disk (byte %d): its verity hash no longer matches" % where,
              where > 0)

        # ---- 6. slot B on trial cannot start: its root unreadable, the kernel restarts the machine ----
        m = base0.Machine(disk, 46, mem=MEM, extra=stick())
        # (OVMF names the entry it starts; GemX's BIOS loader writes to the screen only: there the panic itself
        # says it -- slot A's root is whole and never panics -- and step 7 the updater's "B's trial failed")
        tried = True if BIOS or MAC else m.wait_for(r'Boot0B00 "GemX B"', 60)   # (a Mac: gemxboot by the block)
        panicked = m.wait_for(r'Kernel panic', 120)
        check('6: the firmware started GemX-B (%s); its root unreadable (verity), the kernel panicked'
              % ('the boot block\'s slot once' if BIOS or MAC else 'BootNext'),
              tried and panicked and 'PARTLABEL=GemX-B' in m.text(), m.text()[-800:])
        check('6: the machine restarted by itself (panic=10; QEMU ended)', m.ended(60))
        m.kill()

        # ---- 7. slot A: B's trial failed, no rollback onto it ----
        m, up = boot(disk, 7)
        r, out = base0.ssh('cat /proc/cmdline', timeout=30)
        check('7: slot A started (BootNext spent; A first in BootOrder)', up and 'PARTLABEL=GemX-A' in out, out)
        check("7: the updater said B's trial failed",
              said(m, r"^GemX UPDATE: GemX-B's trial failed: GemX-A was started instead$"),
              '\n'.join(re.findall(r'^GemX UPDATE: .*$', m.text(), re.M)))
        code, out = admin('UPDATE status')
        check('7: update status: GemX-B marked failed', "its trial failed" in out, out)
        code, out = admin('UPDATE rollback')
        check("7: a rollback onto GemX-B refused (18)", code == 18 and "failed its trial" in out, out)
        base0.ssh('poweroff')
        m.ended(90)
    finally:
        if m:
            m.kill()
    print('%s: %d of %d checks passed' % (GATE, sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('%s: PASSED' % GATE)


if __name__ == '__main__':
    main(sys.argv[1:])
