#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
mkaxf.py - application bundles, NAME.axf (the NetBSD edition's name for them, kept; first the bare-metal edition's, its C12), and their signatures:
GemX's installer's (X8b; the NetBSD edition's N9b, gem/desktop/appinst).  No packages (the user, 2026-11-13): a bundle travels as a
folder, or in an ordinary archive.

A bundle is a folder NAME.axf (the type in any case) holding NAME.INF (what it is), NAME.PRG, RESOURCE/ (its
own files), LOCALE/ (its translations), LIBS/ (its own libraries) and SIGN/, the signature over every other
file.  NAME may be long, in mixed case, with spaces ("My big application.axf/My big application.prg").

    SIGN/MANIFEST       one line a file, sorted: its SHA-256 in hex, two spaces, its path in the
                        bundle ('/' between names, UTF-8), LF -- as sha256sum writes them
    SIGN/MANIFEST.SIG   ECDSA P-256 over MANIFEST (SHA-256), DER, as tools/p256.py signs
    SIGN/SIGNER.PEM     the signer's public key, a PUBLIC KEY PEM

appinst and the Desktop trust a bundle whose SIGNER.PEM is one of /System/GEM/share/keys/*.PEM or
~/.config/gemx/keys/*.PEM (the same key, compared as DER) and whose signature and files match.

    py -I tools/mkaxf.py sign BUNDLE.axf [--key KEY.pem]          SIGN/ written into the folder
    py -I tools/mkaxf.py verify BUNDLE.axf [--trust PUB.pem ...]
    py -I tools/mkaxf.py genkey KEY.pem                           a new key; its public half KEY.pub
    py -I tools/mkaxf.py pubkey KEY.pem                           the public half, as a PEM

--key is by default the gates' key, claudelocal\\gemx\\keys\\axf-gate.pem, made at its first use and never
in the repository (as the gates' SSH key): only the gates' disks trust it (their user's ~/.config/gemx/keys).
"""
import argparse
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import p256         # noqa: E402

TEST_KEY = os.path.join('D:\\claudelocal', 'gemx', 'keys', 'axf-gate.pem')
SIGN_FILES = ('SIGN/MANIFEST', 'SIGN/MANIFEST.SIG', 'SIGN/SIGNER.PEM')


def inf(id, name, version, icon=None, types=None, kind='gem', min_os=None, names=None, rights=None):
    """NAME.INF's text: UTF-8 key = value lines; names: {'el': 'Σημειωματάριο', ...} as name.LL;
    rights: the sandbox rights it asks for (H4), a comma list like 'net.client, files.user'"""
    lines = ['# %s, a GemX application bundle' % name, 'id = ' + id, 'name = ' + name]
    for ll, n in sorted((names or {}).items()):
        lines.append('name.%s = %s' % (ll.lower(), n))
    lines.append('version = ' + version)
    if icon:
        lines.append('icon = ' + icon)
    if types:
        lines.append('types = ' + types)
    lines.append('kind = ' + kind)
    if min_os:
        lines.append('min_os = ' + min_os)
    if rights:
        lines.append('rights = ' + rights)
    return ('\r\n'.join(lines) + '\r\n').encode('utf-8')


def read_dir(path):
    """{path in the bundle: bytes} of every file under path ('/' between names)"""
    files = {}
    for root, dirs, names in os.walk(path):
        dirs.sort()
        for n in sorted(names):
            full = os.path.join(root, n)
            rel = os.path.relpath(full, path).replace(os.sep, '/')
            with open(full, 'rb') as f:
                files[rel] = f.read()
    return files


def write_dir(files, path):
    for rel, data in sorted(files.items()):
        full = os.path.join(path, *rel.split('/'))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, 'wb') as f:
            f.write(data)


def signed_part(files):
    """the files the manifest covers: all but SIGN\\'s own"""
    return {r: d for r, d in files.items() if r.upper().split('/')[0] != 'SIGN'}


def manifest(files):
    return ''.join('%s  %s\n' % (hashlib.sha256(d).hexdigest(), r)
                   for r, d in sorted(signed_part(files).items())).encode('utf-8')


def listing(pairs):
    """O7b: (name, data) pairs as a manifest's lines, in their own order (a slot's DRIVERS\\MANIFEST)"""
    return ''.join('%s  %s\n' % (hashlib.sha256(d).hexdigest(), r) for r, d in pairs).encode('utf-8')


def sign(files, key_pem):
    """files with SIGN\\ (re)made by the key key_pem (an EC PRIVATE KEY or PRIVATE KEY PEM)"""
    d = p256.load_private(key_pem)
    out = signed_part(files)
    m = manifest(out)
    out['SIGN/MANIFEST'] = m
    out['SIGN/MANIFEST.SIG'] = p256.sign(d, m)
    out['SIGN/SIGNER.PEM'] = p256.public_pem(d).encode('ascii')
    return out


def verify(files, trusted=()):
    """'trusted', 'untrusted' (signed well by a key not among trusted, PUBLIC KEY PEMs),
    'unsigned' (no SIGN\\), or why it does not match"""
    up = {r.upper(): r for r in files}
    have = [f for f in SIGN_FILES if f in up]
    if not have:
        return 'unsigned'
    if len(have) != len(SIGN_FILES):
        return 'mismatch: SIGN\\ is not whole'
    m, sig, pem = (files[up[f]] for f in SIGN_FILES)
    der = p256.public_der(pem.decode('ascii'))
    q = _point(der)
    if not p256.verify(q, m, sig):
        return 'mismatch: MANIFEST.SIG is not MANIFEST\'s'
    listed = {}
    for line in m.decode('utf-8').splitlines():
        h, rel = line[:64], line[66:]
        listed[rel.upper()] = h
    part = signed_part(files)
    for r, d in part.items():
        if listed.pop(r.upper(), None) != hashlib.sha256(d).hexdigest():
            return 'mismatch: ' + r
    if listed:
        return 'mismatch: %s is missing' % sorted(listed)[0]
    return 'trusted' if any(p256.public_der(t) == der for t in trusted) else 'untrusted'


def _point(spki):
    """a P-256 SubjectPublicKeyInfo's point (x, y): its last 65 bytes, 04 x y"""
    if len(spki) < 65 or spki[-65] != 4:
        raise ValueError('not an uncompressed P-256 point')
    raw = spki[-64:]
    return int.from_bytes(raw[:32], 'big'), int.from_bytes(raw[32:], 'big')


def gate_key():
    """the gates' key, made the first time (its public half beside it, .pub): its path"""
    if not os.path.exists(TEST_KEY):
        os.makedirs(os.path.dirname(TEST_KEY), exist_ok=True)
        pem = p256.generate_pem()
        with open(TEST_KEY, 'w', newline='\n') as f:
            f.write(pem)
        with open(os.path.splitext(TEST_KEY)[0] + '.pub', 'w', newline='\n') as f:
            f.write(p256.public_pem(p256.load_private(pem)))
    return TEST_KEY


def load_key(path):
    with open(path or gate_key()) as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser(description='GemX application bundles, NAME.axf')
    sub = ap.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('sign')
    s.add_argument('bundle')
    s.add_argument('--key')
    s = sub.add_parser('verify')
    s.add_argument('source')
    s.add_argument('--trust', action='append', default=[])
    s = sub.add_parser('genkey')
    s.add_argument('key')
    s = sub.add_parser('pubkey')
    s.add_argument('key')
    a = ap.parse_args()
    if a.cmd == 'sign':
        files = sign(read_dir(a.bundle), load_key(a.key))
        write_dir({f: files[f] for f in SIGN_FILES}, a.bundle)
        print('mkaxf: %s signed, %d files' % (a.bundle, len(signed_part(files))))
    elif a.cmd == 'verify':
        files = read_dir(a.source)
        trusted = [open(t).read() for t in a.trust]
        r = verify(files, trusted)
        print('mkaxf: %s: %s' % (a.source, r))
        return 0 if r in ('trusted', 'untrusted', 'unsigned') else 1
    elif a.cmd == 'genkey':
        if os.path.exists(a.key):
            sys.exit('mkaxf: %s is there already' % a.key)
        pem = p256.generate_pem()
        with open(a.key, 'w', newline='\n') as f:
            f.write(pem)
        with open(os.path.splitext(a.key)[0] + '.pub', 'w', newline='\n') as f:
            f.write(p256.public_pem(p256.load_private(pem)))
    elif a.cmd == 'pubkey':
        sys.stdout.write(p256.public_pem(p256.load_private(load_key(a.key))))
    return 0


if __name__ == '__main__':
    sys.exit(main())
