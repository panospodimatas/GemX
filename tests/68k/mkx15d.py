"""mkx15d.py OUTDIR -- X15d's material: a free game and a free demo, fetched once (their hashes pinned) and kept in
OUTDIR\\dl, then laid out for the gate atari1 (D32). Nothing of theirs goes into GemX's own tree.
SPDX-License-Identifier: GPL-2.0-or-later

FROG/FROG.PRG   Frank the Frog, Chris Collins' (geekychris/atari_st_games, MIT): any ST; the YM2149's music,
                Space starts, Esc ends -- run from C: through ATARIRUN.PRG (--auto, --auto-quit)
SILLY.ST        a 720 KB floppy whose AUTO folder holds Diego Parrilla's "AtariST Silly Demo" (GPL-3.0, an STE's,
                some 3 MB of memory): booted from A: by ATARIRUN.PRG, as a demo's disk boots
"""
import hashlib
import io
import os
import pathlib
import sys
import urllib.request
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from mkx15 import floppy  # noqa: E402

FETCH = {
    'frank_the_frog-atari.zip': (
        'https://github.com/geekychris/atari_st_games/releases/download/games-2026-10-30/frank_the_frog-atari.zip',
        'd3ab9243c29f43f88fbfe249a3ebe73722e5d913a4eb8ebb8ee8808262f3b616'),
    'SILYDEMO.TOS': (
        'https://github.com/diegoparrilla/atarist-silly-demo/releases/download/v0.0.4/SILYDEMO.TOS',
        '310881962bf1ff05679786ef182d1d4b140a9fe5a6b7bb0ff0765ff3cb2a687b'),
}


def fetched(dl, name):
    url, sha = FETCH[name]
    p = dl / name
    if not p.exists():
        dl.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=120) as r:
            data = r.read()
        p.with_suffix('.part').write_bytes(data)
        os.replace(p.with_suffix('.part'), p)
    data = p.read_bytes()
    if hashlib.sha256(data).hexdigest() != sha:
        sys.exit('mkx15d: %s is not the one pinned (sha256)' % name)
    return data


if __name__ == '__main__':
    out = pathlib.Path(sys.argv[1])
    dl = out / 'dl'
    (out / 'FROG').mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(io.BytesIO(fetched(dl, 'frank_the_frog-atari.zip'))) as z:
        for f in ('FROG/FROG.PRG', 'FROG/READ_ME.TXT'):
            (out / f).write_bytes(z.read(f))
    demo = fetched(dl, 'SILYDEMO.TOS')
    (out / 'SILLY.ST').write_bytes(floppy([('AUTO/SILYDEMO.PRG', demo),
                                           ('README.TXT', b'AtariST Silly Demo, Diego Parrilla (GPL-3.0): '
                                            b'github.com/diegoparrilla/atarist-silly-demo\r\n')]))
    print('mkx15d: FROG\\FROG.PRG, SILLY.ST in %s' % out)
