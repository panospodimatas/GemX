# pim0.py - gate pim0 (X11d0, X11d1): time zones and libpim (Calendar's and Contacts' items)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\pim0.py [DISK]
#
# A copy of the base0 disk boots (no display).  As the gate person, over SSH:
#   - the zones: /System/share/zoneinfo (IANA's 2026f), /etc/localtime a link to admind's setting; none set, the
#     time is UTC; admind's TIMEZONE (as the Desktop's Settings would send it) Europe/Athens: date says EET, a
#     wrong name or a path refused; deleted, UTC again;
#   - libpim through tests/pim/pimt (each libpim call): a .ics as Outlook and the like write them imported --
#     a meeting in New York's time with its VTIMEZONE (16:00 in Athens), a weekly series across the end of
#     summer time (18:00 each week, before and after), a two-day all-day event with an alarm, a UTC time, a
#     daily series with an EXDATE; an event added in the person's zone, renamed (its alarm kept), deleted; the
#     calendar exported and imported into another folder alike;
#   - vCards: 2.1 (quoted-printable, Greek), 3.0 (folded lines, escaped commas, TYPE=WORK,VOICE, an address)
#     and 4.0 (TYPE="work,voice", a PHOTO kept, a birthday without a year) read; a contact added; all exported
#     as 4.0 and read back alike, the PHOTO line with them;
#   - pim.db (X25a): WAL, a row an item, no folders made; a home with the folders of before (a file an item, a
#     sync's .sync and .conflict) read in at the first start, the folders kept; another program's change seen
#     (PRAGMA data_version); two imports at once into a new pim.db, every card in it;
#   - the search (X25b): a word's start, any case, accents or none (Greek's too, a final s), every word wanted;
#     a contact, a reminder and a note found together, a title's match first; a note changed or removed, an
#     event deleted: out of it; a sync's conflict not in it; a version 1 pim.db indexed when opened.
#   - the links (X25c): a contact with a reminder, a note and an event, each side seeing the other, one row however
#     made, none with itself or with what is not there; unlinked; an event deleted, a note removed: their links gone.
#   - the backup and the repair (X25d): a backup made at the first open, not again that day unless forced, whole
#     (integrity_check), 0600, the newest seven kept; a pim.db damaged: set aside, the backup in its place, said on
#     stderr, the next open quiet; damaged with no backup: set aside, a new one made.
import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx, pim  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'pim0')
PW = None
DB = '~/.local/share/gemx/pim/pim.db'      # (X25a: libpim's items, the sqlite3 shell's to look into)


def item(kind, name, db=DB):
    """the shell's command printing KIND's item NAME's text (NAME may hold $U, the shell's)"""
    return 'sqlite3 %s "SELECT text FROM item WHERE kind = \'%s\' AND name = \'%s\'"' % (db, kind, name)


def count(kind, db=DB):
    return 'sqlite3 %s "SELECT count(*) FROM item WHERE kind = \'%s\'"' % (db, kind)


OLD_EVENT = '\r\n'.join(['BEGIN:VCALENDAR', 'VERSION:2.0', 'PRODID:-//GemX//libpim 1.0//EN', 'BEGIN:VEVENT',
                         'UID:old-event@gemx', 'DTSTAMP:20261101T000000Z', 'DTSTART:20261125T090000Z',
                         'DTEND:20261125T100000Z', 'SUMMARY:Old meeting', 'END:VEVENT', 'END:VCALENDAR', ''])
OLD_TODO = '\r\n'.join(['BEGIN:VCALENDAR', 'VERSION:2.0', 'PRODID:-//GemX//libpim 1.0//EN', 'BEGIN:VTODO',
                        'UID:old-todo@gemx', 'DTSTAMP:20261101T000000Z', 'SUMMARY:Old task', 'STATUS:NEEDS-ACTION',
                        'END:VTODO', 'END:VCALENDAR', ''])


def card(uid, given, family, extra=''):
    return '\r\n'.join(['BEGIN:VCARD', 'VERSION:4.0', 'UID:' + uid, 'FN:%s %s%s' % (given, family, extra),
                        'N:%s;%s;;;' % (family, given), 'END:VCARD', ''])

ICS = '''BEGIN:VCALENDAR
VERSION:2.0
PRODID:-//Microsoft Corporation//Outlook 16.0 MIMEDIR//EN
BEGIN:VTIMEZONE
TZID:Eastern Standard Time
BEGIN:STANDARD
DTSTART:16011104T020000
RRULE:FREQ=YEARLY;BYDAY=1SU;BYMONTH=11
TZOFFSETFROM:-0400
TZOFFSETTO:-0500
END:STANDARD
BEGIN:DAYLIGHT
DTSTART:16010311T020000
RRULE:FREQ=YEARLY;BYDAY=2SU;BYMONTH=3
TZOFFSETFROM:-0500
TZOFFSETTO:-0400
END:DAYLIGHT
END:VTIMEZONE
BEGIN:VEVENT
UID:ny-meeting@example.com
SUMMARY:Budget call\\, New York
LOCATION:Room 4
DTSTART;TZID=Eastern Standard Time:20261117T090000
DTEND;TZID=Eastern Standard Time:20261117T100000
DTSTAMP:20261101T120000Z
END:VEVENT
BEGIN:VEVENT
UID:weekly@example.com
SUMMARY:Choir
DTSTART;TZID=Europe/Athens:20261015T180000
DTEND;TZID=Europe/Athens:20261015T193000
RRULE:FREQ=WEEKLY;COUNT=4
DTSTAMP:20261001T120000Z
END:VEVENT
BEGIN:VEVENT
UID:conference@example.com
SUMMARY:Conference
DTSTART;VALUE=DATE:20261120
DTEND;VALUE=DATE:20261122
DTSTAMP:20261001T120000Z
BEGIN:VALARM
ACTION:DISPLAY
DESCRIPTION:Conference tomorrow
TRIGGER:-P1D
END:VALARM
END:VEVENT
BEGIN:VEVENT
UID:utc@example.com
SUMMARY:Server window
DTSTART:20261118T120000Z
DTEND:20261118T130000Z
DTSTAMP:20261001T120000Z
END:VEVENT
BEGIN:VEVENT
UID:daily@example.com
SUMMARY:Stand-up
DTSTART;TZID=Europe/Athens:20261123T080000
DTEND;TZID=Europe/Athens:20261123T081500
RRULE:FREQ=DAILY;COUNT=5
EXDATE;TZID=Europe/Athens:20261125T080000
DTSTAMP:20261001T120000Z
END:VEVENT
END:VCALENDAR
'''.replace('\n', '\r\n')

# what pimt events 2026-10-01 2026-12-01 must say in Athens
EXPECT_ATHENS = [
    '2026-10-15 18:00-19:30 Choir', '2026-10-22 18:00-19:30 Choir', '2026-10-29 18:00-19:30 Choir',
    '2026-11-05 18:00-19:30 Choir', '2026-11-17 16:00-17:00 Budget call, New York',
    '2026-11-18 14:00-15:00 Server window', '2026-11-20 all-day Conference', '2026-11-23 08:00-08:15 Stand-up',
    '2026-11-24 08:00-08:15 Stand-up', '2026-11-26 08:00-08:15 Stand-up', '2026-11-27 08:00-08:15 Stand-up']

VCF = '''BEGIN:VCARD
VERSION:2.1
N;CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE:=CE=A0=CE=B1=CF=80=CE=B1=CE=B4=CF=8C=CF=80=CE=BF=CF=85=CE=BB=CE=BF=CF=82;=CE=93=CE=B9=CF=8E=CF=81=CE=B3=CE=BF=CF=82
FN;CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE:=CE=93=CE=B9=CF=8E=CF=81=CE=B3=CE=BF=CF=82 =CE=A0=CE=B1=CF=80=CE=B1=
=CE=B4=CF=8C=CF=80=CE=BF=CF=85=CE=BB=CE=BF=CF=82
TEL;CELL;PREF:+30 690 000 0001
EMAIL;INTERNET:giorgos@example.gr
END:VCARD
BEGIN:VCARD
VERSION:3.0
N:Lovelace;Ada;;;
FN:Ada Lovelace
ORG:Analytical Engines\\, Ltd.
TITLE:Mathematician
EMAIL;TYPE=INTERNET,WORK:ada@example.org
TEL;TYPE=WORK,VOICE:+44 20 7946 0000
ADR;TYPE=WORK:;;12 St James\\'s Square;London;;SW1Y 4JH;United Kingdom
NOTE:Wrote the first program.\\nNotes on the engine
 , 1843.
END:VCARD
BEGIN:VCARD
VERSION:4.0
UID:urn:uuid:4fbe8971-0bc3-424c-9c26-36c3e1eff6b1
FN:Grace Hopper
N:Hopper;Grace;Brewster Murray;Rear Admiral;
TEL;TYPE="work,voice";VALUE=uri:tel:+1-202-555-0100
EMAIL;TYPE=work:grace@example.mil
BDAY:--1209
PHOTO:data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR4nGNgYGD4DwABBAEAwS2OUAAAAABJRU5ErkJggg==
X-GEMX-TEST:kept
END:VCARD
'''.replace('\n', '\r\n')

EXPECT_CONTACTS = [
    'Γιώργος Παπαδόπουλος|Γιώργος|Παπαδόπουλος|||=giorgos@example.gr|cell=+30 690 000 0001|||',
    'Grace Hopper|Grace|Hopper|||work=grace@example.mil|work,voice=+1-202-555-0100||--12-09|',
    'Ada Lovelace|Ada|Lovelace|Analytical Engines, Ltd.|Mathematician|work=ada@example.org|work,voice=+44 20 7946 0000|'
    "work=12 St James's Square/London//SW1Y 4JH/United Kingdom||Wrote the first program./Notes on the engine, 1843.",
    'Linus Pauling|Linus|Pauling|||=linus@example.net|cell=+1 555 0199|||']

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('pim0: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-900:]) if detail and not ok else ''))
    sys.stdout.flush()


def put(data, remote, mode='644'):
    args = [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'), '-o', 'StrictHostKeyChecking=accept-new',
            '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1', "cat > '%s' && chmod %s '%s'" % (remote, mode, remote)]
    return subprocess.run(args, input=data, capture_output=True).returncode == 0


def admin(action, data=''):
    """one request to admind as the gate person (the Desktop's way): (exit code, answer)"""
    body = PW + '\n' + data
    r, out = base0.ssh("printf '%%s' '%s' | ~/admintest gate %s; echo \"rc=$?\"" % (body.replace("'", "'\\''"), action),
                       timeout=90)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def lines(out):
    return [l for l in out.replace('\r', '').split('\n') if l.strip()]


def main(argv):
    global PW
    import mkdisk
    PW = mkdisk.GATE_PASSWORD
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('pim0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    pim.lib()
    pimt = gemx.program([os.path.join(REPO, 'tests', 'pim', 'pimt.c')], os.path.join(OUT, 'pimt'),
                        ['-L' + pim.LIB, '-lpim'],
                        flags=['-I' + os.path.join(REPO, 'lib', 'pim')])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 114)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        ok = put(open(admintest, 'rb').read(), 'admintest', '755') and put(open(pimt, 'rb').read(), 'pimt', '755')
        check('admintest and pimt put in the home', ok)

        # ---- the zones ----
        r, out = base0.ssh('head -1 /System/share/zoneinfo/tzdata.zi; ls /System/share/zoneinfo | wc -l; '
                           'readlink /etc/localtime /System/Settings/localtime; date +%Z; ~/pimt zone', timeout=30)
        check('zoneinfo 2026f; /etc/localtime -> /var/db/gem/localtime, unset: UTC',
              '2026f' in out and '/var/db/gem/localtime' in out and re.search(r'^UTC$', out, re.M), out)
        c1, o1 = admin('WRITE TIMEZONE', 'Europe/Athens\n')
        r, out = base0.ssh('readlink /var/db/gem/localtime; date +%Z; ~/pimt zone', timeout=30)
        check("admind's TIMEZONE Europe/Athens: date says EET, libpim's zone Europe/Athens",
              c1 == 0 and re.search(r'^EET$', out, re.M) and re.search(r'^Europe/Athens$', out, re.M), o1 + out)
        c2, o2 = admin('WRITE TIMEZONE', '../../etc/passwd\n')
        c3, o3 = admin('WRITE TIMEZONE', 'Mars/Olympus_Mons\n')
        check('a path or an unknown zone refused', c2 != 0 and c3 != 0 and "is no zone's name" in o2 and
              'is no time zone' in o3, o2 + o3)

        # ---- events ----
        put(ICS.encode(), '/tmp/cal.ics')
        r, out = base0.ssh('~/pimt import-ics /tmp/cal.ics; ' + count('calendar'), timeout=60)
        check('a .ics of five events imported, a row each', 'imported 5' in out and re.search(r'^\s*5\s*$', out, re.M), out)
        r, out = base0.ssh('~/pimt events 2026-10-01 2026-12-01', timeout=60)
        got = lines(out)
        check("the occurrences in Athens' time: New York's meeting at 16:00, the weekly series at 18:00 across "
              "summer time's end, the EXDATE skipped", got == EXPECT_ATHENS, '\n'.join(got))
        r, out = base0.ssh('~/pimt events 2026-11-21 2026-11-22', timeout=30)
        check("the two-day event on its second day too", lines(out) == ['2026-11-20 all-day Conference'], out)

        r, out = base0.ssh('U=$(~/pimt add-event Dentist "2026-11-19 10:30" "2026-11-19 11:15") && echo "uid $U" && '
                           + item('calendar', '$U.ics') + ' | grep -c "TZID=Europe/Athens" && '
                           '~/pimt events 2026-11-19 2026-11-20', timeout=60)
        check("an event added in the person's zone (TZID Europe/Athens, its VTIMEZONE)",
              '2026-11-19 10:30-11:15 Dentist' in out and re.search(r'^uid [0-9a-f-]{36}$', out, re.M), out)
        r, out = base0.ssh('U=$(~/pimt uid Conference) && ~/pimt rename-event $U "Conference (Athens)" && '
                           + item('calendar', '$U.ics') + ' | grep -c "BEGIN:VALARM" && '
                           + item('calendar', '$U.ics') + ' | grep "^SEQUENCE"; ~/pimt events 2026-11-20 2026-11-21',
                           timeout=60)
        check('an imported event renamed: its alarm kept, SEQUENCE 1',
              re.search(r'^1$', out, re.M) and 'SEQUENCE:1' in out and 'all-day Conference (Athens)' in out, out)
        r, out = base0.ssh('U=$(~/pimt uid Dentist) && ~/pimt delete-event $U && ~/pimt events 2026-11-19 2026-11-20 | '
                           'grep -c Dentist', timeout=60)
        check('the event deleted', re.search(r'^0$', out, re.M), out)

        r, out = base0.ssh('~/pimt export-ics /tmp/all.ics && grep -c "^BEGIN:VEVENT" /tmp/all.ics && '
                           'XDG_DATA_HOME=/tmp/other ~/pimt import-ics /tmp/all.ics && '
                           'XDG_DATA_HOME=/tmp/other ~/pimt events 2026-10-01 2026-12-01 > /tmp/b.txt && '
                           '~/pimt events 2026-10-01 2026-12-01 > /tmp/a.txt && cmp /tmp/a.txt /tmp/b.txt && echo same', timeout=90)
        check('the calendar exported (one .ics) and imported elsewhere: the same occurrences',
              'exported 5' in out and 'imported 5' in out and re.search(r'^same$', out, re.M), out)

        # ---- contacts ----
        put(VCF.encode('utf-8'), '/tmp/cards.vcf')
        r, out = base0.ssh('~/pimt import-vcf /tmp/cards.vcf && ~/pimt add-contact Linus Pauling linus@example.net '
                           '"+1 555 0199" > /dev/null && ~/pimt contacts', timeout=60)
        got = [l for l in lines(out) if '|' in l]
        check('vCards 2.1 (quoted-printable Greek), 3.0 (folded, escaped) and 4.0 read; one added; sorted by family name',
              'imported 3' in out and sorted(got) == sorted(EXPECT_CONTACTS) and
              [g.split('|')[2] for g in got] == ['Hopper', 'Lovelace', 'Pauling', 'Παπαδόπουλος'], chr(10).join(got))
        r, out = base0.ssh('~/pimt export-vcf /tmp/out.vcf; echo "v4 $(grep -c "^VERSION:4.0" /tmp/out.vcf)"; '
                           'echo "photo $(grep -c "^PHOTO:data:image/png" /tmp/out.vcf)"; '
                           'echo "x $(grep -c "^X-GEMX-TEST:kept" /tmp/out.vcf)"; '
                           'echo "long $(tr -d "\r" < /tmp/out.vcf | awk "length > 75" | wc -l)"; '
                           'XDG_DATA_HOME=/tmp/other ~/pimt import-vcf /tmp/out.vcf && '
                           'XDG_DATA_HOME=/tmp/other ~/pimt contacts > /tmp/d.txt && ~/pimt contacts > /tmp/c.txt && '
                           'cmp /tmp/c.txt /tmp/d.txt && echo same', timeout=60)
        check('exported as vCard 4.0 (folded at 75 octets), the PHOTO and X- lines kept; read back alike',
              all(w in out for w in ('exported 4', 'v4 4', 'photo 1', 'x 1', 'imported 4')) and
              re.search(r'^long\s+0$', out, re.M) and
              re.search(r'^same$', out, re.M), out)

        # ---- pim.db (X25a) ----
        r, out = base0.ssh('sqlite3 %s "PRAGMA journal_mode; SELECT kind || \' \' || count(*) FROM item GROUP BY kind"; '
                           'echo "mode $(stat -f %%Lp %s)"; echo "ls $(ls -A ~/.local/share/gemx/pim | tr "\\n" " ")"'
                           % (DB, DB), timeout=30)
        ls = (re.search(r'^ls (.*)$', out, re.M) or [None, ''])[1]
        check('pim.db: WAL, a row an item (5 events, 4 contacts), 0600; no folders made beside it',
              re.search(r'^wal$', out, re.M) and re.search(r'^calendar 5$', out, re.M) and
              re.search(r'^contacts 4$', out, re.M) and re.search(r'^mode 600$', out, re.M) and
              not re.search(r'\b(calendar|contacts|reminders)\b', ls), out)
        old = '/tmp/old/gemx/pim'
        ok = base0.ssh('mkdir -p %s/calendar %s/contacts %s/reminders' % (old, old, old))[0] == 0
        sync = ('collection\thttps://dav.example/book/\n'
                'https://dav.example/book/old.vcf\t"e1"\told-card@gemx.vcf\t0123456789abcdef\n')
        for data, path in ((OLD_EVENT, 'calendar/old-event@gemx.ics'), (OLD_TODO, 'reminders/old-todo@gemx.ics'),
                           (card('old-card@gemx', 'Old', 'Friend'), 'contacts/old-card@gemx.vcf'),
                           (card('old-card@gemx', 'Old', 'Friend', ' (mine)'), 'contacts/old-card@gemx.vcf.conflict'),
                           (sync, 'contacts/.sync')):
            ok = put(data.encode(), '%s/%s' % (old, path), '600') and ok
        r, out = base0.ssh('export XDG_DATA_HOME=/tmp/old; ~/pimt contacts; ~/pimt events 2026-11-25 2026-11-26; '
                           '~/pimt todos; sqlite3 %s/pim.db "SELECT \'item \' || kind || \' \' || name FROM item; '
                           'SELECT \'sync \' || kind || \' \' || collection FROM sync; '
                           'SELECT \'entry \' || href || \' \' || etag || \' \' || name || \' \' || hash FROM sync_item"; '
                           'echo "kept $(ls %s/contacts %s/calendar %s/reminders | grep -c @gemx)"' % (old, old, old, old),
                           timeout=60)
        check("a home of before: its files read into pim.db at the first start (a sync's conflict and state too, "
              "the conflict not shown), the folders kept",
              ok and re.search(r'^Old Friend\|Old\|Friend\|', out, re.M) and '(mine)' not in out.split('item ')[0] and
              'Old meeting' in out and re.search(r'^\[ \] Old task\|', out, re.M) and
              'item contacts old-card@gemx.vcf.conflict' in out and 'sync contacts https://dav.example/book/' in out and
              'entry https://dav.example/book/old.vcf "e1" old-card@gemx.vcf 0123456789abcdef' in out and
              re.search(r'^kept 4$', out, re.M), out)
        r, out = base0.ssh('~/pimt watch 30 > /tmp/w.txt & sleep 2; ~/pimt add-contact Alan Turing alan@example.org '
                           '"+44 20 0000 0000" > /dev/null; wait; cat /tmp/w.txt', timeout=60)
        check("another program's change seen (pim_version, PRAGMA data_version): the contacts read again",
              re.search(r'^version \d+$', out, re.M) and re.search(r'^changed: 5 contacts$', out, re.M), out)
        ok = put(''.join(card('par-a-%d@gemx' % k, 'A%d' % k, 'Writer') for k in range(40)).encode(), '/tmp/a.vcf') and \
            put(''.join(card('par-b-%d@gemx' % k, 'B%d' % k, 'Writer') for k in range(40)).encode(), '/tmp/b.vcf')
        r, out = base0.ssh('export XDG_DATA_HOME=/tmp/par; ~/pimt import-vcf /tmp/a.vcf > /tmp/ia.txt 2>&1 & '
                           '~/pimt import-vcf /tmp/b.vcf > /tmp/ib.txt 2>&1 & wait; cat /tmp/ia.txt /tmp/ib.txt; '
                           'echo "cards $(~/pimt contacts | grep -c Writer)"', timeout=90)
        check('two imports at once into a new pim.db (one waits for the other): every card in it',
              ok and out.count('imported 40') == 2 and re.search(r'^cards 80$', out, re.M), out)

        # ---- the search (X25b) ----
        note = '# Engines\n\nAda Lovelace on the Analytical Engine: the first program.\n'
        ok = base0.ssh('mkdir -p ~/Documents/Notes')[0] == 0 and \
            put(note.encode(), 'Documents/Notes/Engines.md') and \
            put(('#!/bin/sh\n'
                 'echo "== a"; ~/pimt search "παπαδοπ"\n'
                 'echo "== b"; ~/pimt search "ΠΑΠΑΔΌΠΟΥΛΟΣ γιωργος"\n'
                 'echo "== c"; ~/pimt search "Γιώργος Παπαδόπουλος"\n').encode('utf-8'), '/tmp/greek.sh', '755')
        r, out = base0.ssh('/tmp/greek.sh', timeout=60)
        part = lambda s, k: s.split('== %s\n' % k)[1].split('\n==')[0] if '== %s\n' % k in s else ''
        greek = 'contacts|Γιώργος Παπαδόπουλος|giorgos@example.gr|'
        check('a Greek name found by its start, in capitals, with or without its accents (a final s a sigma)',
              ok and all(part(out, k).startswith(greek) and len(lines(part(out, k))) == 1 for k in 'abc'), out)
        r, out = base0.ssh('~/pimt add-todo "Call Ada Lovelace" > /dev/null && echo "== a" && ~/pimt search lovelace && '
                           'echo "== b" && ~/pimt search "lond" && echo "== c" && ~/pimt search "ADA program" && '
                           'echo "== d" && ~/pimt search "ada choir"; echo "== e"', timeout=60)
        a = lines(part(out, 'a'))
        ada = [l for l in a if l.startswith('contacts|')][:1]
        check('a contact, a reminder and a note found together, the titles first; a word of an address; every word '
              'wanted', sorted(l.split('|')[0] for l in a[:2]) == ['contacts', 'reminders'] and len(a) == 3 and
              ada and ada[0].startswith('contacts|Ada Lovelace|Analytical Engines, Ltd.|') and
              a[2] == 'notes|Engines|Ada Lovelace on the Analytical Engine: the first program.|Engines.md' and
              lines(part(out, 'b')) == ada and
              sorted(l.split('|')[0] for l in lines(part(out, 'c'))) == ['contacts', 'notes'] and
              '== d\n== e' in out, out)
        r, out = base0.ssh('U=$(~/pimt add-event "Zebra crossing" "2026-12-01 09:00" "2026-12-01 09:30") && '
                           'echo "found $(~/pimt search zebra | grep -c "^calendar|Zebra crossing||$U$")" && '
                           '~/pimt delete-event $U && echo "after $(~/pimt search zebra | wc -l)" && '
                           'printf "# Engines\\n\\nNothing of hers.\\n" > ~/Documents/Notes/Engines.md && '
                           'echo "changed $(~/pimt search lovelace | grep -c ^notes)" && '
                           'echo "hers $(~/pimt search hers | grep -c "^notes|Engines|")" && '
                           'rm ~/Documents/Notes/Engines.md && echo "gone $(~/pimt search hers | wc -l)"', timeout=60)
        check('an event found, deleted: out of the search; a note changed, removed: the search in step',
              all(re.search(p, out, re.M) for p in (r'^found 1$', r'^after\s+0$', r'^changed 0$', r'^hers 1$',
                                                   r'^gone\s+0$')), out)
        r, out = base0.ssh('export XDG_DATA_HOME=/tmp/old; echo "friend $(~/pimt search friend | wc -l)"; '
                           'echo "mine $(~/pimt search mine | wc -l)"', timeout=30)
        check("a sync's conflict (an item beside its own) not in the search",
              re.search(r'^friend\s+1$', out, re.M) and re.search(r'^mine\s+0$', out, re.M), out)
        v1 = '/tmp/v1/gemx/pim'
        ok = put(card('v1-card@gemx', 'Vera', 'Oldversion').encode(), '/tmp/v1.vcf')
        r, out = base0.ssh('mkdir -p %s && sqlite3 %s/pim.db "CREATE TABLE item(id INTEGER PRIMARY KEY, kind TEXT NOT NULL, '
                           'name TEXT NOT NULL, text TEXT NOT NULL, changed INTEGER NOT NULL, UNIQUE(kind, name)); '
                           'CREATE TABLE sync(kind TEXT PRIMARY KEY, collection TEXT NOT NULL); '
                           'CREATE TABLE sync_item(kind TEXT NOT NULL, href TEXT NOT NULL, etag TEXT NOT NULL, '
                           'name TEXT NOT NULL, hash TEXT NOT NULL, PRIMARY KEY(kind, href)); '
                           'INSERT INTO item(kind, name, text, changed) VALUES(\'contacts\', \'v1-card@gemx.vcf\', '
                           'CAST(readfile(\'/tmp/v1.vcf\') AS TEXT), 0); PRAGMA user_version = 1" && '
                           'XDG_DATA_HOME=/tmp/v1 ~/pimt search oldvers; '
                           'echo "version $(sqlite3 %s/pim.db "PRAGMA user_version")"' % (v1, v1, v1), timeout=60)
        check('a version 1 pim.db (X25a) indexed when opened, version 3 after (X25c: the links)',
              ok and re.search(r'^contacts\|Vera Oldversion\|\|v1-card@gemx$', out, re.M) and
              re.search(r'^version 3$', out, re.M), out)

        # ---- the links (X25c) ----
        ok = put(r"""A=$(~/pimt search lovelace | grep "^contacts|Ada Lovelace|" | cut -d"|" -f4)
T=$(~/pimt add-todo "Buy the Engine book")
printf "# Garden\n\nRoses by the gate.\n" > ~/Documents/Notes/Garden.md
E=$(~/pimt add-event "Picnic with Ada" "2026-12-05 12:00" "2026-12-05 14:00")
rows() { echo "$1 $(sqlite3 ~/.local/share/gemx/pim/pim.db 'SELECT count(*) FROM link')"; }
rows before
~/pimt link contacts "$A" reminders "$T" && echo linked1
~/pimt link notes Garden.md contacts "$A" && echo linked2
~/pimt link calendar "$E" contacts "$A" && echo linked3
~/pimt link reminders "$T" contacts "$A" && echo again
~/pimt link contacts "$A" contacts "$A" || echo self
~/pimt link contacts "$A" notes Nothing.md || echo unknown
rows rows
echo "== a"; ~/pimt links contacts "$A"
echo "== b"; ~/pimt links reminders "$T"
echo "== c"; ~/pimt links notes Garden.md
echo "== x"
~/pimt unlink contacts "$A" reminders "$T" && echo unlinked
~/pimt unlink contacts "$A" reminders "$T" || echo "not twice"
echo "== d"; ~/pimt links contacts "$A"
echo "== x"
~/pimt delete-event "$E" && rm ~/Documents/Notes/Garden.md && echo gone
echo "== e"; ~/pimt links contacts "$A"
echo "== f"; ~/pimt links reminders "$T"
echo "== x"
rows after
""".encode(), '/tmp/links.sh', '755')
        r, out = base0.ssh('/tmp/links.sh', timeout=60)
        a, d = lines(part(out, 'a')), lines(part(out, 'd'))
        check('links: a contact with a reminder, a note and an event, seen from each side, once however made; not '
              'with itself or what is not there',
              ok and all(re.search(r'^%s$' % w, out, re.M) for w in ('before 0', 'linked1', 'linked2', 'linked3',
                                                                     'again', 'self', 'unknown', 'rows 3')) and
              [l.rsplit('|', 1)[0] for l in a] == ['reminders|Buy the Engine book|',
                                                   'notes|Garden|Roses by the gate.',
                                                   'calendar|Picnic with Ada|'] and
              lines(part(out, 'b'))[:1] == lines(part(out, 'c'))[:1] and
              lines(part(out, 'b'))[0].startswith('contacts|Ada Lovelace|Analytical Engines, Ltd.|') and
              len(lines(part(out, 'b'))) == 1 and len(lines(part(out, 'c'))) == 1, out)
        check('a link unlinked; an event deleted and a note removed: their links gone',
              re.search(r'^unlinked$', out, re.M) and re.search(r'^not twice$', out, re.M) and
              d == a[1:] and re.search(r'^gone$', out, re.M) and '== e\n== f\n== x' in out and
              re.search(r'^after 0$', out, re.M), out)

        # ---- the backup and the repair (X25d) ----
        ok = put(r"""export XDG_DATA_HOME=/tmp/rep; B=/tmp/rep/gemx/pim
rm -rf /tmp/rep
echo "today $(date +%F)"
~/pimt add-todo "Before the backup" > /dev/null
echo "auto $(ls $B/backup | grep -c '^pim-[0-9-]*\.db$')"
~/pimt backup; echo "again $?"
~/pimt backup force
echo "check $(sqlite3 $B/backup/pim-*.db 'PRAGMA integrity_check; SELECT count(*) FROM item; PRAGMA user_version' | tr '\n' ' ')"
echo "mode $(stat -f %Lp $B/backup/pim-*.db)"
for d in 01 02 03 04 05 06 07 08; do cp $B/backup/pim-$(date +%F).db $B/backup/pim-2026-01-$d.db; done
~/pimt backup force > /dev/null
echo "kept $(ls $B/backup | tr '\n' ' ')"
~/pimt add-todo "After the backup" > /dev/null
sqlite3 $B/pim.db "PRAGMA wal_checkpoint(TRUNCATE)" > /dev/null; ls $B | grep -c wal | sed "s/^/wal /"
printf 'This is not a database: its first hundred bytes written over, as a damage would.....................' 1<> $B/pim.db
echo "== a"; ~/pimt todos 2> /tmp/rep.err; echo "== b"; cat /tmp/rep.err; echo "== x"
echo "aside $(ls $B | grep -c '^pim\.db\.damaged-')"
echo "== d"; ~/pimt todos 2>&1; echo "== x"
rm -rf $B/backup
sqlite3 $B/pim.db "PRAGMA wal_checkpoint(TRUNCATE)" > /dev/null; ls $B | grep -c wal | sed "s/^/wal /"
printf 'Damaged again, and no backup this time...........................................................' 1<> $B/pim.db
echo "== f"; ~/pimt todos 2>&1; echo "== x"
echo "aside2 $(ls $B | grep -c '^pim\.db\.damaged-')"
echo "backups $(ls $B/backup | wc -l)"
""".encode(), '/tmp/backup.sh', '755')
        r, out = base0.ssh('/tmp/backup.sh', timeout=60)
        today = (re.search(r'^today (\S+)$', out, re.M) or [None, '?'])[1]
        kept = (re.search(r'^kept (.*)$', out, re.M) or [None, ''])[1].split()
        check('a backup at the first open, not due again that day, made when forced: whole, 0600, the newest seven kept',
              ok and all(re.search(p, out, re.M) for p in (r'^auto 1$', r'^not due$', r'^again 1$', r'^made$',
                                                           r'^check ok 1 3 $', r'^mode 600$')) and
              kept == ['pim-2026-01-0%d.db' % d for d in range(3, 9)] + ['pim-%s.db' % today], out)
        b = part(out, 'b')
        check('pim.db damaged: set aside, the backup put in its place (what came after it gone), said; then quiet',
              lines(part(out, 'a')) == ['[ ] Before the backup||0'] and
              re.search(r'^libpim: /tmp/rep/gemx/pim/pim\.db was damaged: kept as /tmp/rep/gemx/pim/pim\.db\.damaged-'
                        r'\d{8}-\d{6}; the backup /tmp/rep/gemx/pim/backup/pim-%s\.db put in its place$' % today,
                        b, re.M) and
              re.search(r'^aside 1$', out, re.M) and lines(part(out, 'd')) == ['[ ] Before the backup||0'], out)
        check('damaged with no backup: set aside, a new pim.db made (and backed up)',
              re.search(r'was damaged: kept as \S+; a new one made \(no backup\)$', part(out, 'f'), re.M) and
              not re.search(r'^\[', part(out, 'f'), re.M) and re.search(r'^aside2 2$', out, re.M) and
              re.search(r'^backups\s+1$', out, re.M), out)

        # ---- back to UTC ----
        c4, o4 = admin('DELETE TIMEZONE')
        r, out = base0.ssh('date +%Z; ~/pimt zone; ~/pimt events 2026-11-17 2026-11-18', timeout=30)
        check('the zone deleted: UTC, the New York meeting at 14:00',
              c4 == 0 and re.search(r'^UTC$', out, re.M) and '2026-11-17 14:00-15:00 Budget call, New York' in out, o4 + out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('pim0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('pim0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
