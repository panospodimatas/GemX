#!/usr/bin/env python3
"""mkupdate.py - a GemX update file: a slot's image and its two kernels, signed (X8c; the NetBSD edition's N11)

    py -I tools/mkupdate.py SLOT.ext4 A.EFI B.EFI OUT.UPD --version V [--key KEY.pem]
    py -I tools/mkupdate.py genkey KEY.pem          a new key; its public half KEY.pub

The machine's updater (/System/libexec/update, init/update.c) writes the image into the slot that is not
running, and that slot's kernel into the EFI partition (EFI/GEMX/KERNELA.EFI or KERNELB.EFI), and makes the firmware
try it once (BootNext); INIT confirms it (BootOrder).  A slot's kernel carries the slot's dm-verity table
in its built-in command line (the partition by its name, GemX-A or GemX-B, and the image's root hash),
so an update brings one kernel for each slot and the updater writes the one for the slot it fills.  The
file:

    GemX update 1
    version = V                 the system's, as its /System/GEM/share/SystemVersion says
    size = N                    the slot's image (ext4 and its hash tree), bytes, a multiple of 4096
    sha256 = HEX                the image's
    kernel.a = N HEX            the kernel for GemX-A: its size and SHA-256
    kernel.b = N HEX            the kernel for GemX-B
    signer = BASE64             the key's DER (SubjectPublicKeyInfo)
    signature = BASE64          ECDSA P-256 over SHA-256, DER, of the lines above it
    (an empty line)
    the image, kernel A and kernel B, one after the other, gzip

The signer must be one of the machine's trusted keys: GemX's in /System/GEM/share/keys, or, with the
developer setting, the person's own in /var/db/gem/keys (init/sysseal.h).  --key is by default the gates'
system key, claudelocal\\gemx\\keys\\system-gate.pem, made at its first use and never in the repository
(tools/mkdisk.py puts its public half into every slot it makes, GEMX.PEM).

SPDX-License-Identifier: GPL-2.0-or-later
"""
import base64
import hashlib
import os
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import p256  # noqa: E402

SYSTEM_KEY = os.path.join('D:\\claudelocal', 'gemx', 'keys', 'system-gate.pem')
MB = 1 << 20


def system_key():
    """the gates' system key, made the first time (its public half beside it, .pub): its path"""
    if not os.path.exists(SYSTEM_KEY):
        os.makedirs(os.path.dirname(SYSTEM_KEY), exist_ok=True)
        pem = p256.generate_pem()
        with open(SYSTEM_KEY, 'w', newline='\n') as f:
            f.write(pem)
        with open(os.path.splitext(SYSTEM_KEY)[0] + '.pub', 'w', newline='\n') as f:
            f.write(p256.public_pem(p256.load_private(pem)))
    return SYSTEM_KEY


def public_pem(key_path=None):
    """the key's public half, a PUBLIC KEY PEM (for the slot's /System/GEM/share/keys)"""
    return p256.public_pem(p256.load_private(open(key_path or system_key()).read()))


def file_sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while True:
            b = f.read(MB)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def make(image, kernel_a, kernel_b, out, version, key_path=None):
    size = os.path.getsize(image)
    if size % 4096:
        sys.exit('mkupdate: %s is not a whole number of 4 KiB blocks' % image)
    key = p256.load_private(open(key_path or system_key()).read())
    head = ('GemX update 1\nversion = %s\nsize = %d\nsha256 = %s\nkernel.a = %d %s\nkernel.b = %d %s\n'
            % (version, size, file_sha(image), os.path.getsize(kernel_a), file_sha(kernel_a),
               os.path.getsize(kernel_b), file_sha(kernel_b)))
    head += 'signer = %s\n' % base64.b64encode(p256.public_der(p256.public_pem(key))).decode()
    sig = p256.sign(key, head.encode())
    head += 'signature = %s\n\n' % base64.b64encode(sig).decode()
    z = zlib.compressobj(6, zlib.DEFLATED, 16 + zlib.MAX_WBITS)       # gzip
    with open(out + '.new', 'wb') as o:
        o.write(head.encode())
        for part in (image, kernel_a, kernel_b):
            with open(part, 'rb') as f:
                while True:
                    b = f.read(MB)
                    if not b:
                        break
                    o.write(z.compress(b))
        o.write(z.flush())
    os.replace(out + '.new', out)
    print('mkupdate: %s: GemX %s, %d MB system, %d MB packed' % (out, version, size // MB,
                                                                   os.path.getsize(out) // MB))
    return out


def main(argv):
    if len(argv) == 2 and argv[0] == 'genkey':
        pem = p256.generate_pem()
        open(argv[1], 'w', newline='\n').write(pem)
        open(os.path.splitext(argv[1])[0] + '.pub', 'w', newline='\n').write(p256.public_pem(p256.load_private(pem)))
        return
    args, version, key = [], None, None
    it = iter(argv)
    for a in it:
        if a == '--version':
            version = next(it)
        elif a == '--key':
            key = next(it)
        else:
            args.append(a)
    if len(args) != 4 or not version:
        sys.exit(__doc__)
    make(*args, version=version, key_path=key)


if __name__ == '__main__':
    main(sys.argv[1:])
