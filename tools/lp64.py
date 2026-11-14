# lp64.py - give Linux host-tool sources LP64 semantics on Windows' LLP64 (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\lp64.py FILE...     print the rewritten files (for checking by eye)
#
# Linux host tools (objtool above all) assume long is 64 bits: addresses, offsets and bitmaps
# live in unsigned long.  Windows' long is 32 bits, and clang has no switch to change that.
# So the sources are copied and rewritten before they are compiled; the system headers are not
# touched.  Outside string literals and comments:
#   long -> long long (long long and long double stay), __SIZEOF_LONG__ -> __SIZEOF_LONG_LONG__
#   1UL, 0x10L, 5LU ... -> 1ULL, 0x10LL, 5LLU (not floating literals)
#   __builtin_ctzl/clzl/popcountl/ffsl/parityl/clrsbl -> the ...ll forms
#   strtoul, strtol, atol, labs -> strtoull, strtoll, atoll, llabs
#   ULONG_MAX, LONG_MAX, LONG_MIN -> ULLONG_MAX, LLONG_MAX, LLONG_MIN
# Inside string literals, printf conversions with one l (%lx, %-8lu, %*ld ...) get a second l.
import re, sys

_LEX = re.compile(r'''
    (?P<comment>/\*.*?\*/|//[^\n]*)
  | (?P<string>(?:u8|[uUL])?"(?:\\.|[^"\\\n])*")
  | (?P<char>(?:u8|[uUL])?'(?:\\.|[^'\\\n])*')
  | (?P<code>[^/"']+|/)
''', re.S | re.X)

_LONG = re.compile(r'\blong\b(?!\s+(?:long|double)\b)')
_LONGLONG_FIX = re.compile(r'\blong\s+long\s+long\b')
_LIT = re.compile(r'(?<![.\w])(0[xX][0-9a-fA-F]+|\d+)([uU]?)([lL])(?![lL])([uU]?)(?!\w)')
_BUILTIN = re.compile(r'\b(__builtin_(?:clz|ctz|popcount|ffs|parity|clrsb))l\b')
_FUNCS = {'strtoul': 'strtoull', 'strtol': 'strtoll', 'atol': 'atoll', 'labs': 'llabs',
          'ULONG_MAX': 'ULLONG_MAX', 'LONG_MAX': 'LLONG_MAX', 'LONG_MIN': 'LLONG_MIN',
          '__SIZEOF_LONG__': '__SIZEOF_LONG_LONG__'}
_FUNC = re.compile(r'\b(' + '|'.join(_FUNCS) + r')\b')
_FMT = re.compile(r"(%[-+ #0']*(?:\d+|\*)?(?:\.(?:\d+|\*))?)l([diouxXn])")


def _code(s):
    # "long long" must survive: protect it, rewrite lone longs, restore
    s = re.sub(r'\blong(\s+)long\b', lambda m: '\0LL' + m.group(1) + '\0', s)
    s = _LONG.sub('long long', s)
    s = s.replace('\0LL', 'long').replace('\0', 'long')
    s = _LIT.sub(lambda m: m.group(1) + m.group(2) + m.group(3) * 2 + m.group(4), s)
    s = _BUILTIN.sub(r'\1ll', s)
    s = _FUNC.sub(lambda m: _FUNCS[m.group(1)], s)
    return s


def rewrite(text):
    out = []
    for m in _LEX.finditer(text):
        kind = m.lastgroup
        t = m.group(kind)
        if kind == 'code':
            out.append(_code(t))
        elif kind == 'string':
            out.append(_FMT.sub(r'\1ll\2', t))
        else:
            out.append(t)
    return ''.join(out)


def _selftest():
    cases = [
        ('unsigned long x;', 'unsigned long long x;'),
        ('long long y; long double z; long w;', 'long long y; long double z; long long w;'),
        ('a = 1UL << 40; b = 0x10L; c = 5LU; d = 2ULL; e = 1.0L;',
         'a = 1ULL << 40; b = 0x10LL; c = 5LLU; d = 2ULL; e = 1.0L;'),
        ('printf("%lx %-8lu %llx %ld%%", a);', 'printf("%llx %-8llu %llx %lld%%", a);'),
        ('n = __builtin_ctzl(v) + __builtin_popcountll(v);', 'n = __builtin_ctzll(v) + __builtin_popcountll(v);'),
        ('v = strtoul(s, 0, 0); m = ULONG_MAX; /* unsigned long */', 'v = strtoull(s, 0, 0); m = ULLONG_MAX; /* unsigned long */'),
        ("c = 'l'; s = \"long\";", "c = 'l'; s = \"long\";"),
        ('#if BITS_PER_LONG != __CHAR_BIT__ * __SIZEOF_LONG__', '#if BITS_PER_LONG != __CHAR_BIT__ * __SIZEOF_LONG_LONG__'),
        ('static inline long long f(long a, unsigned long long b)', 'static inline long long f(long long a, unsigned long long b)'),
    ]
    bad = 0
    for src, want in cases:
        got = rewrite(src)
        if got != want:
            print('lp64: %r\n   -> %r\n want %r' % (src, got, want))
            bad += 1
    return bad


if __name__ == '__main__':
    if len(sys.argv) == 1:
        n = _selftest()
        print('lp64: self-test %s' % ('passed' if n == 0 else 'FAILED (%d)' % n))
        sys.exit(1 if n else 0)
    for p in sys.argv[1:]:
        sys.stdout.write(rewrite(open(p, encoding='utf-8', errors='surrogateescape').read()))
