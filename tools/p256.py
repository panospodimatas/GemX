#!/usr/bin/env python3
"""GemX -- ECDSA P-256 in Python: the bare-metal edition's (its tools/p256.py, for its
release manifests), here for application bundles' signatures (tools/mkgbx.py,
C12) and C9g's updates.

In place of the OpenSSL command line the WSL build used: `openssl dgst
-sha256 -sign KEY -sigopt nonce-type:1` (RFC 6979's deterministic k, so
the same key and bytes give the same signature, OpenSSL's or this), `openssl
pkey -pubin -outform DER`, and `openssl ecparam -name prime256v1 -genkey
-noout` (a key for the gates; os.urandom).  On the machine that keeps the
release key, never on the board; not hardened against timing, which
signing a release on one's own machine does not need.

    key = load_private(pem)            SEC 1 "EC PRIVATE KEY" or PKCS #8 "PRIVATE KEY"
    sig = sign(key, data)              DER ECDSA-Sig-Value, SHA-256, RFC 6979
    verify(public_point(key), data, sig)
    pem = generate_pem()               a new SEC 1 key
    der = public_der(pem)              a "PUBLIC KEY" PEM's SubjectPublicKeyInfo

    py tools/p256.py genkey OUT.pem
    py tools/p256.py sign KEY.pem FILE > SIG

SPDX-License-Identifier: GPL-2.0-or-later
"""
import base64
import hashlib
import hmac
import os
import sys

P = 0xffffffff00000001000000000000000000000000ffffffffffffffffffffffff
A = P - 3
B = 0x5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b
N = 0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551
G = (0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
     0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5)
OID_EC = bytes.fromhex('06072a8648ce3d0201')           # id-ecPublicKey
OID_P256 = bytes.fromhex('06082a8648ce3d030107')       # prime256v1


# --- the curve, in Jacobian coordinates -------------------------------------------

def _double(p):
    x, y, z = p
    if not y:
        return (0, 1, 0)
    ysq = y * y % P
    s = 4 * x * ysq % P
    m = (3 * (x - z * z) * (x + z * z)) % P              # a = -3
    nx = (m * m - 2 * s) % P
    return (nx, (m * (s - nx) - 8 * ysq * ysq) % P, 2 * y * z % P)


def _add(p, q):
    if not p[2]:
        return q
    if not q[2]:
        return p
    z1z1, z2z2 = p[2] * p[2] % P, q[2] * q[2] % P
    u1, u2 = p[0] * z2z2 % P, q[0] * z1z1 % P
    s1, s2 = p[1] * q[2] * z2z2 % P, q[1] * p[2] * z1z1 % P
    if u1 == u2:
        return _double(p) if s1 == s2 else (0, 1, 0)
    h, r = (u2 - u1) % P, (s2 - s1) % P
    hh = h * h % P
    hhh = h * hh % P
    v = u1 * hh % P
    nx = (r * r - hhh - 2 * v) % P
    return (nx, (r * (v - nx) - s1 * hhh) % P, h * p[2] * q[2] % P)


def mul(k, pt=G):
    r, q = (0, 1, 0), (pt[0], pt[1], 1)
    while k:
        if k & 1:
            r = _add(r, q)
        q = _double(q)
        k >>= 1
    if not r[2]:
        return None
    zi = pow(r[2], -1, P)
    return (r[0] * zi * zi % P, r[1] * zi * zi * zi % P)


def on_curve(pt):
    x, y = pt
    return (y * y - x * x * x - A * x - B) % P == 0


# --- DER, just what keys and signatures need --------------------------------------

def _len(n):
    if n < 0x80:
        return bytes([n])
    b = n.to_bytes((n.bit_length() + 7) // 8, 'big')
    return bytes([0x80 | len(b)]) + b


def _tlv(tag, body):
    return bytes([tag]) + _len(len(body)) + body


def _int(v):
    b = v.to_bytes((v.bit_length() + 8) // 8 or 1, 'big')
    return _tlv(0x02, b)


def _parse(der, at=0):
    """(tag, body, next)"""
    tag, n = der[at], der[at + 1]
    at += 2
    if n & 0x80:
        k = n & 0x7f
        n = int.from_bytes(der[at:at + k], 'big')
        at += k
    return tag, der[at:at + n], at + n


def _seq(der):
    out, at = [], 0
    while at < len(der):
        tag, body, at = _parse(der, at)
        out.append((tag, body))
    return out


def _pem(text, label):
    t = text.decode() if isinstance(text, bytes) else text
    begin, end = f'-----BEGIN {label}-----', f'-----END {label}-----'
    if begin not in t:
        return None
    return base64.b64decode(''.join(t.split(begin, 1)[1].split(end, 1)[0].split()))


def load_private(pem):
    """The private scalar of a SEC 1 or PKCS #8 P-256 key."""
    der = _pem(pem, 'EC PRIVATE KEY')
    if der is None:
        p8 = _pem(pem, 'PRIVATE KEY')
        if p8 is None:
            raise ValueError('no EC PRIVATE KEY or PRIVATE KEY in the PEM')
        _, body, _ = _parse(p8)
        items = _seq(body)
        if OID_P256 not in items[1][1] or OID_EC not in items[1][1]:
            raise ValueError('not a P-256 key')
        der = items[2][1]
    _, body, _ = _parse(der)
    items = _seq(body)
    d = int.from_bytes(items[1][1], 'big')
    for tag, b in items[2:]:
        if tag == 0xa0 and OID_P256 not in b:
            raise ValueError('not a P-256 key')
    if not 1 <= d < N:
        raise ValueError('a private key out of range')
    return d


def public_point(d):
    return mul(d)


def generate_pem():
    """A new key, as `openssl ecparam -name prime256v1 -genkey -noout` writes it."""
    while True:
        d = int.from_bytes(os.urandom(32), 'big')
        if 1 <= d < N:
            break
    x, y = mul(d)
    pub = b'\x04' + x.to_bytes(32, 'big') + y.to_bytes(32, 'big')
    der = _tlv(0x30, _int(1) + _tlv(0x04, d.to_bytes(32, 'big')) + _tlv(0xa0, OID_P256) +
               _tlv(0xa1, _tlv(0x03, b'\0' + pub)))
    b64 = base64.b64encode(der).decode()
    return ('-----BEGIN EC PRIVATE KEY-----\n' + '\n'.join(b64[i:i + 64] for i in range(0, len(b64), 64)) +
            '\n-----END EC PRIVATE KEY-----\n')


def _pem_wrap(der, label):
    b64 = base64.b64encode(der).decode()
    return (f'-----BEGIN {label}-----\n' + '\n'.join(b64[i:i + 64] for i in range(0, len(b64), 64)) +
            f'\n-----END {label}-----\n')


def public_pem(d):
    """`openssl ec -pubout`: the public half of private scalar d, a
    SubjectPublicKeyInfo as a PUBLIC KEY PEM."""
    x, y = mul(d)
    spki = _tlv(0x30, _tlv(0x30, OID_EC + OID_P256) +
                _tlv(0x03, b'\0\x04' + x.to_bytes(32, 'big') + y.to_bytes(32, 'big')))
    return _pem_wrap(spki, 'PUBLIC KEY')


def public_der(pem):
    """`openssl pkey -pubin -outform DER`: a PUBLIC KEY PEM's DER."""
    der = _pem(pem, 'PUBLIC KEY')
    if der is None:
        raise ValueError('no PUBLIC KEY in the PEM')
    return der


# --- ECDSA ----------------------------------------------------------------------

def _rfc6979_k(d, h1):
    """RFC 6979 3.2 with HMAC-SHA-256, qlen = hlen = 256."""
    x = d.to_bytes(32, 'big')
    h = (int.from_bytes(h1, 'big') % N).to_bytes(32, 'big')
    v, k = b'\x01' * 32, b'\x00' * 32
    k = hmac.new(k, v + b'\x00' + x + h, hashlib.sha256).digest()
    v = hmac.new(k, v, hashlib.sha256).digest()
    k = hmac.new(k, v + b'\x01' + x + h, hashlib.sha256).digest()
    v = hmac.new(k, v, hashlib.sha256).digest()
    while True:
        v = hmac.new(k, v, hashlib.sha256).digest()
        t = int.from_bytes(v, 'big')
        if 1 <= t < N:
            yield t
        k = hmac.new(k, v + b'\x00', hashlib.sha256).digest()
        v = hmac.new(k, v, hashlib.sha256).digest()


def sign_rs(d, data):
    h1 = hashlib.sha256(data).digest()
    e = int.from_bytes(h1, 'big')
    for k in _rfc6979_k(d, h1):
        r = mul(k)[0] % N
        if not r:
            continue
        s = pow(k, -1, N) * (e + r * d) % N
        if s:
            return r, s


def sign(d, data):
    r, s = sign_rs(d, data)
    return _tlv(0x30, _int(r) + _int(s))


def verify(q, data, sig):
    _, body, _ = _parse(sig)
    (_, rb), (_, sb) = _seq(body)
    r, s = int.from_bytes(rb, 'big'), int.from_bytes(sb, 'big')
    if not (1 <= r < N and 1 <= s < N) or not on_curve(q):
        return False
    e = int.from_bytes(hashlib.sha256(data).digest(), 'big')
    w = pow(s, -1, N)
    a, b = mul(e * w % N), mul(r * w % N, q)
    pt = _add((a[0], a[1], 1), (b[0], b[1], 1))
    if not pt[2]:
        return False
    zi = pow(pt[2], -1, P)
    return pt[0] * zi * zi % P % N == r


def selftest():
    """RFC 6979 A.2.5, P-256 with SHA-256, the message "sample"."""
    d = 0xc9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721
    r, s = sign_rs(d, b'sample')
    assert r == 0xefd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716, hex(r)
    assert s == 0xf7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8, hex(s)
    assert verify(public_point(d), b'sample', sign(d, b'sample'))
    assert not verify(public_point(d), b'samplf', sign(d, b'sample'))
    k = generate_pem()
    assert verify(public_point(load_private(k)), b'x', sign(load_private(k), b'x'))


def main():
    a = sys.argv[1:]
    if a == ['selftest']:
        selftest()
        print('p256: RFC 6979 A.2.5 and a fresh key: ok')
    elif len(a) == 2 and a[0] == 'genkey':
        with open(a[1], 'w', newline='\n') as f:
            f.write(generate_pem())
    elif len(a) == 3 and a[0] == 'sign':
        with open(a[1]) as f:
            d = load_private(f.read())
        with open(a[2], 'rb') as f:
            sys.stdout.buffer.write(sign(d, f.read()))
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
