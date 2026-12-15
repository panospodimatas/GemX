# firmware.py - every firmware file Linux loads, for /System/Drivers/Firmware (D8, X16)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\firmware.py         unpack the pinned linux-firmware, make the folder, print its size
#
# linux-firmware's own list, WHENCE, names what is installed: each File: (and RawFile:) line a file,
# each Link: line a name for another file (copy-firmware.sh's rules).  Every file is stored zstd-
# compressed as NAME.zst -- the kernel unpacks it (FW_LOADER_COMPRESS_ZSTD) -- and every link is a
# symlink to the target's .zst, made by mke2fs's spec (tools/mkdisk.py).  WHENCE and the licence
# files go in uncompressed beside them: the firmware is closed but redistributable, under those terms.
# The folder is made once in D:\claudelocal\gemx\obj\firmware\DATE (case-sensitive: some names differ
# only in case, and /System/Drivers/Firmware keeps exact names) and copied into each slot.
#
# X28b: the 32-bit Pis' release image (tools/mkdisk.py rpi) holds only what a Pi 1, 2 or 3 can load (pi_names):
# they have no PCI, so their devices are the board's (Broadcom's and Cypress's Wi-Fi and Bluetooth) and what
# is plugged into USB or SDIO -- the firmware the modules with such aliases name (modinfo's firmware= lines,
# their wildcards), and the modules those depend on (a chip's module beside its USB one: rtw88, mt76); some 24 MB
# of 850, so the image fits a 4 GB card.  The gates' disks keep all of it (drv0: e100 on QEMU's PCI).
import fnmatch, os, posixpath, re, shutil, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch, hostw, kernel  # noqa: E402

OBJ = os.path.join(hostw.GEMX, 'obj', 'firmware')


def die(msg):
    sys.exit('firmware: ' + msg)


def tarball():
    return [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'firmware'][0]


def unquote(s):
    """a WHENCE name: quoted, or with the shell's escaped spaces (the Raspberry Pi's "Raspberry\\ Pi")"""
    s = s.strip()
    if len(s) > 1 and s[0] == '"' and s[-1] == '"':
        return s[1:-1].replace('\\"', '"')
    return s.replace('\\ ', ' ')


def whence(text):
    """(files, links): WHENCE's File:/RawFile: paths and Link: (name, target) pairs, target as written
    (relative to the link's folder)."""
    files, links = [], []
    for line in text.splitlines():
        m = re.match(r'(Raw)?File:\s*(.+)$', line)
        if m:
            files.append(unquote(m.group(2)))
            continue
        m = re.match(r'Link:\s*(.+?)\s*->\s*(.+)$', line)
        if m:
            links.append((unquote(m.group(1)), unquote(m.group(2))))
    return files, links


def build():
    """The folder (made once per release): returns (folder, links as (name, target.zst))."""
    from compression import zstd
    tb = tarball()
    ver = os.path.basename(tb)[:-len('.tar.xz')]
    dest = os.path.join(OBJ, ver)
    stamp = os.path.join(dest, '.gemx-done')
    with tarfile.open(tb) as t:
        top = t.getmembers()[0].name.split('/')[0]
        text = t.extractfile(top + '/WHENCE').read().decode('utf-8', 'replace')
        files, links = whence(text)
        if not os.path.exists(stamp):
            if os.path.isdir(dest):
                hostw.rmtree(dest)
            kernel.case_sensitive(dest)
            members = {m.name[len(top) + 1:]: m for m in t.getmembers() if m.isfile()}
            missing = [f for f in files if f not in members]
            if missing:
                die('WHENCE names files the release lacks: ' + ', '.join(missing[:10]))
            import concurrent.futures

            def pack(item):
                out, data = item
                open(out, 'wb').write(zstd.compress(data, level=19))

            want = set(files)
            batch, done = [], 0
            with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as ex:
                for m in t:                 # the archive's order: one pass through the xz stream
                    f = m.name[len(top) + 1:]
                    if not m.isfile() or f not in want:
                        continue
                    out = os.path.join(dest, *f.split('/')) + '.zst'
                    os.makedirs(os.path.dirname(out), exist_ok=True)
                    batch.append((out, t.extractfile(m).read()))
                    if len(batch) >= 64 or sum(len(d) for _, d in batch) > 256 << 20:
                        list(ex.map(pack, batch))
                        done += len(batch)
                        batch = []
                        print('firmware: %d of %d files' % (done, len(files)))
                list(ex.map(pack, batch))
            open(stamp, 'w').close()
        # the terms, as they are: WHENCE (which file is under which), LICENSE and the LICENSES folder
        if not os.path.exists(os.path.join(dest, 'LICENSES')):
            for m in t.getmembers():
                name = m.name[len(top) + 1:]
                if m.isfile() and (name in ('WHENCE', 'LICENSE') or name.startswith('LICENSES/')):
                    out = os.path.join(dest, *name.split('/'))
                    os.makedirs(os.path.dirname(out), exist_ok=True)
                    open(out, 'wb').write(t.extractfile(m).read())
    out_links = []
    for name, target in links:
        # a link's target relative to its folder, as copy-firmware.sh makes it; to the .zst
        full = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))
        rel = posixpath.relpath(full, posixpath.dirname(name) or '.')
        if full in files:
            out_links.append((name + '.zst', rel + '.zst'))
        elif any(f.startswith(full + '/') for f in files):
            out_links.append((name, rel))   # a folder (NVIDIA's: nvidia/ad103 -> ad102, the GSP's)
    return dest, out_links


# a Pi 1, 2 or 3's buses: USB and SDIO, and the board's own devices (their device trees' compatible strings)
PI_BUSES = ('usb', 'sdio')
PI_BOARD = ('brcm,bcm2', 'raspberrypi')
PI_ALWAYS = ('brcm/', 'cypress/', 'regulatory.db')      # (the boards' Wi-Fi and Bluetooth; the radio rules)


def pi_names(mods):
    """The firmware a Pi 1, 2 or 3 can load, from the modules in mods (modules.dep, NAME.ko.zst): the names (as
    in /System/Drivers/Firmware, without .zst) of the files and links to keep"""
    from compression import zstd
    src, links = build()
    names = set()
    for root, dirs, files in os.walk(src):
        for n in files:
            if n.endswith('.zst'):
                names.add(os.path.relpath(os.path.join(root, n), src).replace(os.sep, '/')[:-4])
    link_names = {n[:-4]: posixpath.normpath(posixpath.join(posixpath.dirname(n), t))[:-4]
                  for n, t in links if n.endswith('.zst')}
    base = lambda s: os.path.basename(s).split('.ko')[0]
    dep = {}
    for line in open(os.path.join(mods, 'modules.dep'), encoding='utf-8'):
        a, _, b = line.partition(':')
        dep[base(a)] = [base(x) for x in b.split()]
    named, todo = {}, []
    for f in os.listdir(mods):
        if not f.endswith('.ko.zst'):
            continue
        info = re.findall(rb'(alias|firmware)=([^\x00]+)', zstd.decompress(open(os.path.join(mods, f), 'rb').read()))
        aliases = [v.decode('latin-1') for k, v in info if k == b'alias']
        named[base(f)] = [v.decode('latin-1') for k, v in info if k == b'firmware']
        if any(a.split(':')[0] in PI_BUSES for a in aliases) or any(b in a for a in aliases for b in PI_BOARD):
            todo.append(base(f))
    seen = set()
    while todo:                             # the Pi's modules and every module they depend on
        m = todo.pop()
        if m not in seen:
            seen.add(m)
            todo += dep.get(m, [])
    pats = {p for m in seen for p in named.get(m, [])}
    every = names | set(link_names)
    keep = {n for n in every if n.startswith(PI_ALWAYS)}
    for p in pats:
        keep |= {n for n in every if n == p or fnmatch.fnmatchcase(n, p)} if any(c in p for c in '*?[') else \
            ({p} & every)
    keep |= {link_names[n] for n in keep if n in link_names}    # a link kept: its file too
    return keep


def stage(slot_stage, spec, only=None):
    """Copy the folder into a slot's stage (System/Drivers/Firmware) and add the links to its spec; with only (a
    set of pi_names' names) just those files and links, the terms (WHENCE, the licences) always."""
    src, links = build()
    dst = os.path.join(slot_stage, 'System', 'Drivers', 'Firmware')
    for root, dirs, files in os.walk(src):
        rel = os.path.relpath(root, src)
        d = os.path.join(dst, rel) if rel != '.' else dst
        os.makedirs(d, exist_ok=True)
        # copied, never hard-linked: mke2fs -d tells hard links apart by st_ino, which Windows' stat
        # gives as 0 -- every linked file became one inode in the slot (X16's drv0: all 4676 files
        # e100's first one, so e100 could not come up)
        for n in files:
            if n == '.gemx-done':
                continue
            name = posixpath.join(rel.replace(os.sep, '/'), n) if rel != '.' else n
            if only is not None and n.endswith('.zst') and name[:-4] not in only:
                continue
            shutil.copyfile(os.path.join(root, n), os.path.join(d, n))
    if only is not None:                    # (the folders a Pi has nothing in)
        for root, dirs, files in os.walk(dst, topdown=False):
            if root != dst and not os.listdir(root):
                os.rmdir(root)
        links = [(n, t) for n, t in links if (n[:-4] if n.endswith('.zst') else n) in only]
    esc = lambda s: s.replace(' ', '\\040')
    for name, target in links:
        parent = os.path.join(dst, *posixpath.dirname(name).split('/')) if '/' in name else dst
        os.makedirs(parent, exist_ok=True)
        spec.append('l %s %s' % (esc('/System/Drivers/Firmware/' + name), esc(target)))
    return len(links)


def main():
    src, links = build()
    n = size = 0
    for root, dirs, files in os.walk(src):
        for f in files:
            n += 1
            size += os.path.getsize(os.path.join(root, f))
    print('firmware: %s: %d files, %d links, %d MB zstd-compressed' % (os.path.basename(src), n, len(links), size >> 20))


if __name__ == '__main__':
    main()
