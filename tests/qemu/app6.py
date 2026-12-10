# app6.py - gate app6 (X11d3; X22): Contacts, GemX's own (AESXCL on libpim)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app6.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard and mouse:
#   - /Applications/Contacts.gbx: Contacts.prg, its .inf and icon;
#   - Contacts under GEM.PRG /X with a .vcf named (pim0's three cards: 2.1, 3.0, 4.0): imported (its message
#     answered), its menus in GEM's bar under its name;
#   - Ctrl+F, "love" typed: the list narrowed to Ada Lovelace, shown (screenshot);
#   - Ctrl+N, a first and a last name and an address typed, Ctrl+S: a vCard 4.0 saved;
#   - "hopper" searched: Grace Hopper shown; her job title clicked and typed, Ctrl+S: saved, her PHOTO, her
#     X- line and her full N (middle names) kept;
#   - Ctrl+D, Return: Ada deleted; Ctrl+Q ends it and GEM.PRG /X with it;
#   - X25b: started again with --show and a card's UID (Find everywhere's way): that card shown.
# Screenshots in out\app6.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import pim0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app6')
GEM = '/System/GEM/libexec/GEM.PRG'
PRG = '/Applications/Contacts.gbx/Contacts.prg'
KIND = 'contacts'                           # (X25a: the cards in pim.db, pim0.item and pim0.count)
LOG = 'contacts.out'
KEYS = {' ': 'spc', '@': ('shift', '2'), '.': 'dot', '-': 'minus'}
# the Job title field in Contacts' window: where AESXCL says it put it ("AESXCL: control ContactsForm.Title TEdit
# ... at X,Y WxH", the screen's), else APP6_TITLE's place
TITLE_AT = tuple(int(v) for v in os.environ.get('APP6_TITLE', '550,182').split(','))

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app6: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def bar_titles(text):
    """the titles of the last menu bar an AESXCL program showed ("AESXCL: menu bar "Contacts" "File" ...")"""
    bars = re.findall(r'^AESXCL: menu bar(.*)$', text, re.M)
    return re.findall(r'"([^"]*)"', bars[-1]) if bars else []


def control_at(text, name, default):
    """the middle of a control AESXCL placed ("AESXCL: control Form.Name TEdit "..." at X,Y WxH"), the last one"""
    at = re.findall(r'^AESXCL: control %s \S+ ".*" at (-?\d+),(-?\d+) (\d+)x(\d+)$' % re.escape(name), text, re.M)
    if not at:
        return default
    x, y, w, h = (int(v) for v in at[-1])
    return x + w // 2, y + h // 2


def wait_log(pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat /tmp/%s' % LOG, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, LOG + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app6: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 116, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        w, h, px = base0.ppm(p)
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    def key(k, n=1):
        for _ in range(n):
            m.keys(*(k if isinstance(k, tuple) else (k,)))
            time.sleep(0.25)

    def typed(text):
        for ch in text:
            k = KEYS.get(ch, ('shift', ch.lower()) if ch.isupper() else ch)
            m.keys(*(k if isinstance(k, tuple) else (k,)))
            time.sleep(0.1)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B=/Applications/Contacts.gbx; ls $B; cat $B/Contacts.inf; ls $B/RESOURCE', timeout=30)
        check('/Applications/Contacts.gbx: Contacts.prg, its .inf and icon',
              r == 0 and 'Contacts.prg' in out and 'name = Contacts' in out and 'Contacts.ico' in out, out[-300:])
        pim0.put(pim0.VCF.encode('utf-8'), '/tmp/cards.vcf')
        prg, env = base0.app_prg('Contacts'), ''  # (AXAPPS: a build since the disk)
        if os.environ.get('APP6_PRG'):            # (a build tried without a new disk)
            pim0.put(open(os.environ['APP6_PRG'], 'rb').read(), '/tmp/Contacts.prg', '755')
            prg = '/tmp/Contacts.prg'
        if os.environ.get('APP6_LIB'):
            base0.ssh('mkdir -p /tmp/lib', timeout=30)
            pim0.put(open(os.environ['APP6_LIB'], 'rb').read(), '/tmp/lib/libaesxcl.so.0', '755')
            env = 'LD_LIBRARY_PATH=/tmp/lib '

        base0.ssh('cd /tmp; (%sAXTRACE=1 %s /X %s +/tmp/cards.vcf > /tmp/%s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (env, GEM, prg, LOG), timeout=30)
        text = wait_log(r'^CONTACTS: imported', 90)
        check('Contacts ready; the .vcf named imported (3 cards)',
              re.search(r'^CONTACTS: ready, 0 contacts$', text, re.M) and
              re.search(r'^CONTACTS: imported 3 from /tmp/cards.vcf$', text, re.M), text[-600:])
        time.sleep(2 * base0.SLOW)
        key('ret')                                  # (the message: OK)
        text = wait_log(r'^AESXCL: menu bar .*"Edit"', 20)
        titles = bar_titles(text)          # (AESXCL's bar: its titles)
        check("its menus in GEM's bar under its name (%s)" % ', '.join(titles),
              titles[:1] == ['Contacts'] and all(t in titles for t in ('File', 'Edit')), text[-400:])

        n0 = len(text)
        key(('ctrl', 'f'))
        typed('love')
        # its last search (each letter one; "showing" already after the first): the list as it will stay
        wait_log(r'^CONTACTS: search "love": 1 shown$', 20, n0)
        text = wait_log(r'^CONTACTS: showing Ada Lovelace$', 20, n0)
        time.sleep(1 * base0.SLOW)
        n = shot('contacts-search')
        check('Ctrl+F, "love": one shown, Ada Lovelace (%d colours)' % n,
              re.search(r'^CONTACTS: search "love": 1 shown$', text[n0:], re.M) and
              re.search(r'^CONTACTS: showing Ada Lovelace$', text[n0:], re.M) and n > 30, text[-400:])

        n0 = len(text)
        key(('ctrl', 'n'))
        wait_log(r'^CONTACTS: new contact$', 20, n0)
        time.sleep(0.5)
        typed('Linus')
        key('tab')
        typed('Pauling')
        key('tab', 3)
        typed('linus@example.net')
        time.sleep(0.5)
        shot('contacts-new')
        key(('ctrl', 's'))
        text = wait_log(r'^CONTACTS: saved \S+ "Linus Pauling"$', 20, n0)
        sv = re.search(r'^CONTACTS: saved (\S+) "Linus Pauling"$', text[n0:], re.M)
        r, out = base0.ssh(pim0.item(KIND, '%s.vcf' % sv.group(1)) if sv else 'false', timeout=30)
        check('Ctrl+N, a name and an address typed, Ctrl+S: a vCard 4.0 saved',
              sv and 'VERSION:4.0' in out and 'FN:Linus Pauling' in out and 'N:Pauling;Linus;;;' in out and
              'EMAIL:linus@example.net' in out, text[-300:] + out[-400:])

        n0 = len(text)
        key(('ctrl', 'f'))
        key(('ctrl', 'a'))
        typed('hopper')
        wait_log(r'^CONTACTS: search "hopper": 1 shown$', 20, n0)
        text = wait_log(r'^CONTACTS: showing Grace Hopper$', 20, n0)
        time.sleep(1 * base0.SLOW)
        shot('contacts-grace')
        m.pointer(*control_at(text, 'ContactsForm.Title', TITLE_AT), click='left')
        time.sleep(0.5)
        key(('ctrl', 'a'))
        typed('Rear Admiral')
        key(('ctrl', 's'))
        text = wait_log(r'^CONTACTS: saved \S+ "Grace Hopper"$', 20, n0)
        r, out = base0.ssh(pim0.item(KIND, '4fbe8971-0bc3-424c-9c26-36c3e1eff6b1.vcf'), timeout=30)
        check('Grace Hopper found, her job title typed, Ctrl+S: saved, her PHOTO, X- line and full N kept',
              re.search(r'^CONTACTS: saved 4fbe8971-0bc3-424c-9c26-36c3e1eff6b1 "Grace Hopper"$', text[n0:], re.M) and
              'TITLE:Rear Admiral' in out and 'PHOTO:data:image/png' in out and 'X-GEMX-TEST:kept' in out and
              'N:Hopper;Grace;Brewster Murray;Rear Admiral;' in out, text[-300:] + out[-600:])

        n0 = len(text)
        key(('ctrl', 'f'))
        key(('ctrl', 'a'))
        typed('love')
        wait_log(r'^CONTACTS: search "love": 1 shown$', 20, n0)
        wait_log(r'^CONTACTS: showing Ada Lovelace$', 20, n0)
        time.sleep(1 * base0.SLOW)
        key(('ctrl', 'd'))
        time.sleep(1.5)
        key('ret')
        text = wait_log(r'^CONTACTS: deleted', 20, n0)
        r, out = base0.ssh('%s; sqlite3 %s "SELECT count(*) FROM item WHERE kind = \'contacts\' AND text LIKE \'%%Lovelace%%\'"'
                           % (pim0.count(KIND), pim0.DB), timeout=30)
        check('Ctrl+D, Return: Ada deleted (three cards left)',
              re.search(r'^CONTACTS: deleted ', text[n0:], re.M) and re.findall(r'^\s*(\d+)\s*$', out, re.M) == ['3', '0'],
              text[-300:] + out)

        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(r'^GEM: ended', 30, n0)
        check('Ctrl+Q: Contacts ended, GEM.PRG /X with it',
              re.search(r'^CONTACTS: ended$', text, re.M) and re.search(r'^GEM: ended$', text, re.M), text[-400:])

        # ---- X25b: --show UID ----
        r, uid = base0.ssh('sqlite3 %s "SELECT uid FROM doc WHERE kind = \'contacts\' AND detail = \'giorgos@example.gr\'"'
                           % pim0.DB, timeout=30)
        base0.ssh('rm -f /tmp/%s; cd /tmp; (%sAXTRACE=1 %s /X %s +--show +%s > /tmp/%s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (LOG, env, GEM, prg, uid.strip(), LOG), timeout=30)
        text = wait_log(r'^CONTACTS: showing Γιώργος Παπαδόπουλος$', 60)     # (the cards' last: not the first shown)
        after = text.split('CONTACTS: ready', 1)
        check('started with --show and a card\'s UID (%s): that card shown' % uid.strip(),
              r == 0 and uid.strip() and len(after) == 2 and
              re.search(r'^CONTACTS: showing Γιώργος Παπαδόπουλος$', after[1], re.M), text[-400:])
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(r'^GEM: ended', 30, n0)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app6: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app6: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
