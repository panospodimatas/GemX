# fetch.py - the build's downloads, as tools/pins.txt names them
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\fetch.py [PATTERN]
#       every pinned file (or those whose URL contains PATTERN, or whose folder is PATTERN)
#       not yet in D:\claudelocal\gemx\dl is downloaded; every one, new or old, has
#       its checksum checked.  A file whose checksum differs is removed and the run fails.
#       A pin whose checksum is sha512:PENDING prints the file's SHA-512 to record (first use).
import hashlib, os, sys, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
DL = os.path.join('D:\\claudelocal', 'gemx', 'dl')


def pins():
    for line in open(os.path.join(HERE, 'pins.txt'), encoding='utf-8'):
        line = line.strip()
        if line and not line.startswith('#'):
            folder, url, sum_ = line.split()
            algo, hexd = sum_.split(':', 1)
            yield folder, url, algo, hexd


def digest(path, algo):
    h = hashlib.new(algo)
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def path_of(folder, url):
    return os.path.join(DL, *folder.split('/'), url.rsplit('/', 1)[1])


def fetch(pattern=''):
    bad = 0
    for folder, url, algo, hexd in pins():
        if pattern not in url and pattern != folder:
            continue
        path = path_of(folder, url)
        name = os.path.basename(path)
        new = ''
        if not os.path.exists(path):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            tmp = path + '.part'
            req = urllib.request.Request(url, headers={'User-Agent': 'gemx-fetch'})
            with urllib.request.urlopen(req) as r, open(tmp, 'wb') as f:
                for block in iter(lambda: r.read(1 << 20), b''):
                    f.write(block)
            os.replace(tmp, path)
            new = ' (downloaded)'
        got = digest(path, algo)
        if hexd == 'PENDING':
            print('fetch: %s %s:%s (record this in pins.txt)%s' % (name, algo, got, new))
        elif got != hexd:
            os.remove(path)
            print('fetch: %s BAD %s, removed' % (name, algo.upper()))
            bad += 1
        else:
            print('fetch: %s ok%s' % (name, new))
    if bad:
        sys.exit(1)


if __name__ == '__main__':
    fetch(sys.argv[1] if len(sys.argv) > 1 else '')
