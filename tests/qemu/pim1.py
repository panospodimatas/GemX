# pim1.py - gate pim1 (X11d4): libpim's CalDAV and CardDAV sync (pimsync) against tests/qemu/davsim.py
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\pim1.py [DISK]          (PIM1_LOCAL=1: this build's libpim and pimsync put in /tmp and used)
#
# A copy of the base0 disk boots (no display).  On the host a CalDAV/CardDAV server (davsim: Basic
# authentication, a well-known redirect, a principal, the home sets, a calendar home with an inbox beside the
# calendar) holds two events and two cards.  As the gate person, over SSH (pimsync, and tests/pim/pimt to look):
#   - the accounts, the server named by its host alone: the collections found (.well-known, principal, home set);
#     the first sync gets both events and both cards;
#   - an event and a card added here, a card deleted here: sent (If-None-Match *), deleted there (If-Match);
#   - an event changed on the server, one deleted there: got, deleted here;
#   - a card changed on both sides: the server's kept, the person's beside it (an item NAME.vcf.conflict in pim.db);
#   - reminders (X11e) in the calendar's collection, the calendar's account theirs: the server's to-do got
#     (the events passed over, as the calendar passes over the to-do); one added here and the server's
#     done here: both sent, its alarm kept;
#   - a sync with nothing changed changes nothing (the cards' ETags, which PUT did not answer, read again);
#   - a wrong password: refused, nothing touched.
import os, re, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import davsim  # noqa: E402
import pim0  # noqa: E402
import gemx, pim  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'pim1')
USER, PASSWORD = 'gemx', 'app-specific-2026'
DB = pim0.DB                                # (X25a: the items in pim.db; before it a folder a kind)


def names(kind):
    """the shell's command listing KIND's items' names"""
    return 'sqlite3 %s "SELECT name FROM item WHERE kind = \'%s\' ORDER BY name"' % (DB, kind)
CRLF = chr(13) + chr(10)


def ics(uid, summary, start, end, extra=''):
    return ('BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//davsim//EN\r\nBEGIN:VEVENT\r\nUID:%s\r\nSUMMARY:%s\r\n'
            'DTSTART:%s\r\nDTEND:%s\r\nDTSTAMP:20261101T000000Z\r\n%sEND:VEVENT\r\nEND:VCALENDAR\r\n'
            % (uid, summary, start, end, extra)).encode()


def vcf(uid, given, family, email, note=''):
    return ('BEGIN:VCARD\r\nVERSION:3.0\r\nUID:%s\r\nFN:%s %s\r\nN:%s;%s;;;\r\nEMAIL;TYPE=INTERNET:%s\r\n%s'
            'END:VCARD\r\n' % (uid, given, family, family, given, email, ('NOTE:%s\r\n' % note) if note else '')).encode()


checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('pim1: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-900:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('pim1: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    pim.lib()
    pimt = gemx.program([os.path.join(REPO, 'tests', 'pim', 'pimt.c')], os.path.join(OUT, 'pimt'),
                        ['-L' + pim.LIB, '-lpim'], flags=['-I' + os.path.join(REPO, 'lib', 'pim')])
    local = os.environ.get('PIM1_LOCAL')
    sim = davsim.Sim(USER, PASSWORD).start()
    sim.items[davsim.CAL]['team.ics'] = ics('team@davsim', 'Team meeting', '20261118T080000Z', '20261118T090000Z')
    sim.items[davsim.CAL]['holiday.ics'] = ics('holiday@davsim', 'Holiday', '20261124', '20261125').replace(
        b'DTSTART:20261124', b'DTSTART;VALUE=DATE:20261124').replace(b'DTEND:20261125', b'DTEND;VALUE=DATE:20261125')
    sim.items[davsim.CAL]['call.ics'] = CRLF.join([
        'BEGIN:VCALENDAR', 'VERSION:2.0', 'PRODID:-//davsim//EN', 'BEGIN:VTODO', 'UID:call@davsim',
        'SUMMARY:Call the plumber', 'DUE;VALUE=DATE:20261120', 'STATUS:NEEDS-ACTION', 'DTSTAMP:20261101T000000Z',
        'BEGIN:VALARM', 'ACTION:DISPLAY', 'DESCRIPTION:Plumber', 'TRIGGER:-PT1H', 'END:VALARM',
        'END:VTODO', 'END:VCALENDAR', '']).encode()
    sim.items[davsim.BOOK]['alice.vcf'] = vcf('alice@davsim', 'Alice', 'Archer', 'alice@example.org')
    sim.items[davsim.BOOK]['bob.vcf'] = vcf('bob@davsim', 'Bob', 'Baker', 'bob@example.org')
    host = 'http://%s:%d' % (davsim.GUEST_HOST, sim.port)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 117)
    env = 'export TZ=UTC; '
    sync = 'pimsync'
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        ok = pim0.put(open(pimt, 'rb').read(), 'pimt', '755')
        if local:
            base0.ssh('mkdir -p /tmp/lib', timeout=30)
            ok = ok and pim0.put(open(os.path.join(pim.LIB, 'libpim.so.0'), 'rb').read(), '/tmp/lib/libpim.so.0')
            ok = ok and pim0.put(open(os.path.join(pim.LIB, 'pimsync'), 'rb').read(), '/tmp/pimsync', '755')
            env += 'export LD_LIBRARY_PATH=/tmp/lib; '
            sync = '/tmp/pimsync'
        r, out = base0.ssh('%s%s account calendar 2>&1; ls -l /System/bin/pimsync' % (env, sync), timeout=30)
        check('pimt (and pimsync) there; no account yet', ok and 'no calendar account' in out, out)

        def run(cmd, timeout=120):
            return base0.ssh(env + cmd, timeout=timeout)

        r, out = run("printf '%%s\\n' '%s' | %s account calendar %s %s && printf '%%s\\n' '%s' | %s account contacts %s %s && "
                     "ls -l ~/.config/gemx/pim/*.inf" % (PASSWORD, sync, host, USER, PASSWORD, sync, host, USER))
        check('the accounts written (0600), the server named by its host alone',
              r == 0 and out.count('-rw------- ') == 2, out)

        r, out = run('%s; ~/pimt events 2026-11-01 2026-12-01; ~/pimt contacts; ~/pimt todos; %s' % (sync, names('calendar')))
        log = sim.text()
        check('the first sync: the collections found (.well-known, principal, home set), 2 events and 2 cards got',
              re.search(r'calendar: got 2, sent 0, deleted here 0, there 0, conflicts 0 \(http://\S+/dav/calendars/gemx/home/\)', out)
              and re.search(r'contacts: got 2, sent 0, deleted here 0, there 0, conflicts 0 \(http://\S+/dav/addressbooks/gemx/main/\)', out)
              and '2026-11-18 08:00-09:00 Team meeting' in out and '2026-11-24 all-day Holiday' in out
              and 'Alice Archer|' in out and 'Bob Baker|' in out
              and re.search(r'reminders: got 1, sent 0, deleted here 0, there 0, conflicts 0 \(http://\S+/dav/calendars/gemx/home/\)', out)
              and '[ ] Call the plumber|2026-11-20|0' in out and 'call@davsim' not in out.split('[ ]')[-1]
              and 'PROPFIND /.well-known/caldav 301' in log and 'PROPFIND /dav/principals/gemx/ 0' in log
              and 'PROPFIND /dav/calendars/gemx/ 1' in log, out + '\n' + log[-600:])

        r, out = run('~/pimt add-event Lunch "2026-11-19 12:00" "2026-11-19 13:00" > /dev/null && '
                     '~/pimt add-contact Carol Cooper carol@example.org "+30 210 000 0000" > /dev/null && '
                     'sqlite3 %s "DELETE FROM item WHERE kind = \'contacts\' AND name = \'bob@davsim.vcf\'" && %s'
                     % (DB, sync))
        cal_new = [n for n in sim.items[davsim.CAL] if n not in ('team.ics', 'holiday.ics', 'call.ics')]
        card_new = [n for n in sim.items[davsim.BOOK] if n != 'alice.vcf']
        check('an event and a card added here, a card deleted here: sent, deleted there',
              'calendar: got 0, sent 1, deleted here 0, there 0' in out and 'contacts: got 0, sent 1, deleted here 0, there 1' in out
              and len(cal_new) == 1 and b'SUMMARY:Lunch' in sim.items[davsim.CAL][cal_new[0]]
              and 'bob.vcf' not in sim.items[davsim.BOOK] and len(card_new) == 1
              and b'FN:Carol Cooper' in sim.items[davsim.BOOK][card_new[0]]
              and re.search(r'PUT /dav/calendars/gemx/home/\S+\.ics 201 if-none-match', sim.text())
              and 'DELETE /dav/addressbooks/gemx/main/bob.vcf 204' in sim.text(), out + '\n' + sim.text()[-500:])

        sim.items[davsim.CAL]['team.ics'] = ics('team@davsim', 'Team meeting (room 2)', '20261118T080000Z', '20261118T090000Z')
        del sim.items[davsim.CAL]['holiday.ics']
        r, out = run('%s calendar; ~/pimt events 2026-11-01 2026-12-01' % sync)
        check('an event changed on the server, one deleted there: got, deleted here',
              'calendar: got 1, sent 0, deleted here 1, there 0, conflicts 0' in out and 'Team meeting (room 2)' in out
              and 'Holiday' not in out and 'Lunch' in out, out)

        sim.items[davsim.BOOK]['alice.vcf'] = vcf('alice@davsim', 'Alice', 'Archer', 'alice@example.org', 'from the server')
        r, card = run(pim0.item('contacts', 'alice@davsim.vcf'))
        CR, LF = chr(13), chr(10)
        card = card.replace(CR, '').replace('END:VCARD', 'NOTE:from here' + LF + 'END:VCARD')
        pim0.put(card.replace(LF, CR + LF).encode(), '/tmp/alice.vcf', '600')
        r, out = run("sqlite3 %s \"UPDATE item SET text = CAST(readfile('/tmp/alice.vcf') AS TEXT) WHERE kind = 'contacts' "
                     "AND name = 'alice@davsim.vcf'\"; %s contacts; %s; %s | grep -c 'from here'; %s | grep -c 'from the server'"
                     % (DB, sync, names('contacts'), pim0.item('contacts', 'alice@davsim.vcf.conflict'),
                        pim0.item('contacts', 'alice@davsim.vcf')))
        check("a card changed on both sides: the server's kept, the person's beside it (.conflict)",
              'contacts: got 1, sent 0, deleted here 0, there 0, conflicts 1' in out and 'alice@davsim.vcf.conflict' in out
              and re.findall(r'^\s*(\d+)\s*$', out, re.M)[-2:] == ['1', '1'], out)

        r, out = run('U=$(~/pimt add-todo "Buy paint" "2026-11-21 10:00" 1) && ~/pimt done-todo call@davsim && '
                     '%s reminders; ~/pimt todos; %s' % (sync, names('calendar')))
        new = [d for n, d in sim.items[davsim.CAL].items() if b'SUMMARY:Buy paint' in d]
        call = sim.items[davsim.CAL].get('call.ics', b'')
        check('a reminder added here, the server\'s done here: both sent (its alarm kept), the calendar without them',
              'reminders: got 0, sent 2, deleted here 0, there 0, conflicts 0' in out and len(new) == 1
              and b'BEGIN:VTODO' in new[0] and b'PRIORITY:1' in new[0] and b'STATUS:COMPLETED' in call
              and b'BEGIN:VALARM' in call and '[ ] Buy paint|2026-11-21 10:00|1' in out
              and '[x] Call the plumber' in out and 'call@davsim' not in out, out)

        run(sync)                                   # (each kind's look at the others' last changes)
        n0 = len(sim.log)
        r, out = run(sync)
        writes = [l for l in sim.log[n0:] if l.split()[0] in ('PUT', 'DELETE', 'GET')]
        check('a sync with nothing changed changes nothing (the ETags PUT did not say, read again)',
              'calendar: got 0, sent 0, deleted here 0, there 0, conflicts 0' in out and
              'contacts: got 0, sent 0, deleted here 0, there 0, conflicts 0' in out and
              'reminders: got 0, sent 0, deleted here 0, there 0, conflicts 0' in out and not writes,
              out + '\n' + '\n'.join(writes))

        r, out = run("%s; printf 'wrong\\n' | %s account calendar %s %s >/dev/null && %s calendar; echo rc=$?; "
                     "%s" % (pim0.count('calendar'), sync, host, USER, sync, pim0.count('calendar')))
        counts = re.findall(r'^\s*(\d+)\s*$', out, re.M)
        check('a wrong password: refused (exit 1), nothing touched',
              'refused the name or password (401)' in out and 'rc=1' in out and len(counts) == 2 and counts[0] == counts[1],
              out)
        open(os.path.join(OUT, 'davsim.log'), 'w', encoding='utf-8').write(sim.text())
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
        sim.stop()
    print('pim1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('pim1: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
