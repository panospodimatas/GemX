# app5.py - gate app5 (X11d2; X22): Calendar, GemX's own (AESXCL on libpim)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app5.py [DISK]
#
# A copy of the base0 disk boots with a display; the machine's zone set to Europe/Athens through admind.  As the
# gate person, over SSH and at the keyboard:
#   - /Applications/Calendar.axf: Calendar.prg, its .inf and icon;
#   - Calendar under GEM.PRG /X with a .ics named (as the Desktop hands it a document; pim0's five events):
#     imported (its message answered), its menus in GEM's bar under its name; November 2026 shown (Page Up and
#     Page Down from the month it opens on), the 17th selected: New York's meeting at 16:00 (screenshot);
#   - the 19th: Ctrl+N, a title typed, Return: the event saved in the person's zone (its file's TZID);
#   - the 17th: Return edits its event, a new title, Return: saved in the file's own zone (Outlook's VTIMEZONE);
#   - the 19th: Delete, Return: the event gone; Ctrl+Q ends it and GEM.PRG /X with it;
#   - its sync (X11d4) with a CalDAV server on the host (tests/qemu/davsim.py, the account set by
#     /System/bin/pimsync): at its start the server's event got and the five imported sent; Ctrl+R after
#     the 19th's event was made sends it, after it was deleted deletes it there;
#   - X25b: started again with --show and an event's UID (Find everywhere's way): its day selected, it shown.
# Screenshots in out\app5.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import pim0  # noqa: E402
import davsim  # noqa: E402
import gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app5')
GEM = '/System/GEM/libexec/GEM.PRG'
CAL = '/Applications/Calendar.axf/Calendar.prg'
KIND = 'calendar'                           # (X25a: the events in pim.db, pim0.item and pim0.count)
LOG = 'calendar.out'
KEYS = {' ': 'spc', '(': ('shift', '9'), ')': ('shift', '0'), '-': 'minus'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app5: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def bar_titles(text):
    """the titles of the last menu bar an AESXCL program showed ("AESXCL: menu bar "Calendar" "File" ...")"""
    bars = re.findall(r'^AESXCL: menu bar(.*)$', text, re.M)
    return re.findall(r'"([^"]*)"', bars[-1]) if bars else []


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
        sys.exit('app5: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    import mkdisk
    pim0.PW = mkdisk.GATE_PASSWORD
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    sim = davsim.Sim('gemx', 'cal-2026').start()
    CRLF = chr(13) + chr(10)
    sim.items[davsim.CAL]['board.ics'] = CRLF.join([
        'BEGIN:VCALENDAR', 'VERSION:2.0', 'PRODID:-//davsim//EN', 'BEGIN:VEVENT', 'UID:board@davsim',
        'SUMMARY:Board meeting', 'DTSTART:20261120T100000Z', 'DTEND:20261120T110000Z', 'DTSTAMP:20261101T000000Z',
        'END:VEVENT', 'END:VCALENDAR', '']).encode()
    m = base0.Machine(disk, 115, gem=True)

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
        r, out = base0.ssh('B=/Applications/Calendar.axf; ls $B; cat $B/Calendar.inf; ls $B/RESOURCE', timeout=30)
        check('/Applications/Calendar.axf: Calendar.prg, its .inf and icon',
              r == 0 and 'Calendar.prg' in out and 'name = Calendar' in out and 'Calendar.ico' in out, out[-300:])
        ok = pim0.put(open(admintest, 'rb').read(), 'admintest', '755')
        c, o = pim0.admin('WRITE TIMEZONE', 'Europe/Athens\n')
        check("the machine's zone Europe/Athens (admind)", ok and c == 0, o)
        pim0.put(pim0.ICS.encode(), '/tmp/cal.ics')
        r, out = base0.ssh("printf 'cal-2026\n' | /System/bin/pimsync account calendar http://%s:%d gemx"
                           % (davsim.GUEST_HOST, sim.port), timeout=30)
        check('the calendar account set (pimsync), a CalDAV server on the host', r == 0 and 'as gemx' in out, out)
        cal = base0.app_prg('Calendar')            # (AXAPPS: a build since the disk)
        if os.environ.get('APP5_PRG'):            # (a build of Calendar.prg tried without a new disk)
            pim0.put(open(os.environ['APP5_PRG'], 'rb').read(), '/tmp/Calendar.prg', '755')
            cal = '/tmp/Calendar.prg'
        env = ''
        if os.environ.get('APP5_LIB'):            # (a build of libaesxcl.so.0 with it)
            base0.ssh('mkdir -p /tmp/lib', timeout=30)
            pim0.put(open(os.environ['APP5_LIB'], 'rb').read(), '/tmp/lib/libaesxcl.so.0', '755')
            env = 'LD_LIBRARY_PATH=/tmp/lib '

        base0.ssh('cd /tmp; (%sAXTRACE=1 %s /X %s +/tmp/cal.ics > /tmp/%s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (env, GEM, cal, LOG), timeout=30)
        text = wait_log(r'^CALENDAR: imported', 90)
        rd = re.search(r'^CALENDAR: ready, zone (\S+), month (\d+)-(\d+)', text, re.M)
        check("Calendar ready in the machine's zone; the .ics named imported (5 events)",
              rd and rd.group(1) == 'Europe/Athens' and re.search(r'^CALENDAR: imported 5 from /tmp/cal.ics$', text, re.M),
              text[-600:])
        time.sleep(2 * base0.SLOW)
        shot('calendar-imported')
        key('ret')                                  # (the message: OK)
        time.sleep(1)
        text = wait_log(r'^AESXCL: menu bar .*"View"', 20)
        titles = bar_titles(text)          # (AESXCL's bar: its titles)
        check("its menus in GEM's bar under its name (%s)" % ', '.join(titles),
              titles[:1] == ['Calendar'] and all(t in titles for t in ('File', 'Edit', 'View')), text[-400:])

        # its sync at its start (maybe before the import: then Ctrl+R sends the imported)
        text = wait_log(r'^CALENDAR: synced', 60)
        if len(sim.items[davsim.CAL]) < 6:
            n0 = len(text)
            key(('ctrl', 'r'))
            text = wait_log(r'^CALENDAR: synced', 60, n0)
        r, out = base0.ssh('sqlite3 %s "SELECT name FROM item WHERE kind = \'calendar\'"' % pim0.DB, timeout=30)
        check("its sync at its start: the server's event got, the five imported sent",
              re.search(r'^CALENDAR: synced: got 1', text, re.M) and len(sim.items[davsim.CAL]) == 6
              and 'board@davsim.ics' in out, text[-500:] + out + ' '.join(sorted(sim.items[davsim.CAL])))

        # November 2026: Page Up / Page Down from the month it opened on; the 17th
        if rd:
            delta = (2026 * 12 + 11) - (int(rd.group(2)) * 12 + int(rd.group(3)))
            n0 = len(text)
            key('pgdn' if delta > 0 else 'pgup', abs(delta))
            if delta:
                text = wait_log(r'^CALENDAR: month 2026-11$', 20, n0)
        text = wait_log(r'^CALENDAR: day 2026-11-\d+', 20)
        days = re.findall(r'^CALENDAR: day 2026-11-(\d+)', text, re.M)
        d = int(days[-1]) if days else 17
        n0 = len(text)
        key('right' if d < 17 else 'left', abs(17 - d))
        text = wait_log(r'^CALENDAR: day 2026-11-17, ', 20, n0 if d != 17 else 0)
        time.sleep(1)
        n = shot('calendar-month')
        check("November 2026, the 17th: New York's meeting (%d colours)" % n,
              re.search(r'^CALENDAR: day 2026-11-17, 1 events: Budget call, New York$', text, re.M) and n > 30,
              text[-500:])

        # the 19th: Ctrl+N, a title, Return
        n0 = len(text)
        key('right', 2)
        wait_log(r'^CALENDAR: day 2026-11-19, 0 events', 20, n0)
        key(('ctrl', 'n'))
        time.sleep(2 * base0.SLOW)
        key(('ctrl', 'a'))
        typed('Dentist')
        time.sleep(0.5)
        shot('calendar-new')
        key('ret')
        text = wait_log(r'^CALENDAR: saved \S+ "Dentist"', 30, n0)
        sv = re.search(r'^CALENDAR: saved (\S+) "Dentist" 2026-11-19 09:00$', text[n0:], re.M)
        r, out = base0.ssh(pim0.item(KIND, '%s.ics' % sv.group(1)) if sv else 'false', timeout=30)
        check("the 19th: Ctrl+N, 'Dentist' typed, Return: saved at 09:00 in the person's zone",
              sv and 'SUMMARY:Dentist' in out and 'DTSTART;TZID=Europe/Athens:20261119T090000' in out,
              text[-400:] + out[-400:])
        n0 = len(text)
        key(('ctrl', 'r'))
        text = wait_log(r'^CALENDAR: synced', 60, n0)
        there = [n for n, d in sim.items[davsim.CAL].items() if b'SUMMARY:Dentist' in d]
        check('Ctrl+R: the event sent to the server', re.search(r'^CALENDAR: synced: got 0, sent 1,', text[n0:], re.M)
              and len(there) == 1, text[-300:])

        # the 17th: Return edits its event
        n0 = len(text)
        key('left', 2)
        wait_log(r'^CALENDAR: day 2026-11-17, 1 events', 20, n0)
        key('ret')
        time.sleep(2 * base0.SLOW)
        key(('ctrl', 'a'))
        typed('Budget call (moved)')
        key('ret')
        text = wait_log(r'^CALENDAR: saved ny-meeting@example.com', 30, n0)
        r, out = base0.ssh(pim0.item(KIND, 'ny-meeting@example.com.ics'), timeout=30)
        check("the 17th: Return, a new title, Return: saved in its file's own zone (Outlook's VTIMEZONE kept)",
              'SUMMARY:Budget call (moved)' in out and 'DTSTART;TZID=Eastern Standard Time:20261117T090000' in out
              and 'BEGIN:VTIMEZONE' in out and 'SEQUENCE:1' in out, text[-300:] + out[-600:])

        # the 19th: Delete, Return
        n0 = len(text)
        key('right', 2)
        wait_log(r'^CALENDAR: day 2026-11-19, 1 events: Dentist', 20, n0)
        key('delete')
        time.sleep(1.5)
        key('ret')
        text = wait_log(r'^CALENDAR: deleted', 20, n0)
        r, out = base0.ssh('%s; sqlite3 %s "SELECT count(*) FROM item WHERE kind = \'calendar\' AND text LIKE \'%%Dentist%%\'"'
                           % (pim0.count(KIND), pim0.DB), timeout=30)
        check('the 19th: Delete, Return: the event deleted (six left: five imported, one synced)',
              re.search(r'^CALENDAR: deleted ' + re.escape(sv.group(1) if sv else '-'), text, re.M) and
              re.findall(r'^\s*(\d+)\s*$', out, re.M) == ['6', '0'], text[-300:] + out)
        n0 = len(text)
        key(('ctrl', 'r'))
        text = wait_log(r'^CALENDAR: synced', 60, n0)
        there = [n for n, d in sim.items[davsim.CAL].items() if b'SUMMARY:Dentist' in d]
        check('Ctrl+R: deleted on the server too', re.search(r'there 1,', text[n0:]) and not there, text[-300:])

        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(r'^GEM: ended', 30, n0)
        check('Ctrl+Q: Calendar ended, GEM.PRG /X with it',
              re.search(r'^CALENDAR: ended$', text, re.M) and re.search(r'^GEM: ended$', text, re.M), text[-400:])

        # ---- X25b: --show UID ----
        base0.ssh('rm -f /tmp/%s; cd /tmp; (%sAXTRACE=1 %s /X %s +--show +conference@example.com > /tmp/%s 2>&1) '
                  '</dev/null >/dev/null 2>&1 &' % (LOG, env, GEM, cal, LOG), timeout=30)
        text = wait_log(r'^CALENDAR: showing "Conference"$', 60)
        after = text.split('CALENDAR: ready', 1)
        check('started with --show and an event\'s UID: its day (2026-11-20) selected, it shown',
              len(after) == 2 and re.search(r'^CALENDAR: day 2026-11-20, ', after[1], re.M) and
              re.search(r'^CALENDAR: showing "Conference"$', after[1], re.M), text[-400:])
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(r'^GEM: ended', 30, n0)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
        sim.stop()
        open(os.path.join(OUT, 'davsim.log'), 'w', encoding='utf-8').write(sim.text())
    print('app5: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app5: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
