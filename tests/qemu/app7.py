# app7.py - gate app7 (X11e; X22): Reminders (libpim's to-dos) and Notes (Markdown in ~/Documents/Notes), on AESXCL
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app7.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard:
#   - /Applications/Reminders.gbx and Notes.gbx: their programs, .inf files and icons;
#   - Reminders under GEM.PRG /X with three to-dos in the folder of before pim.db (one late, one done; read in at
#     its first start, X25a): the two to do listed, the
#     late one first (screenshot); Ctrl+N, a title typed, Ctrl+S: a VTODO saved; Ctrl+K: done (STATUS:COMPLETED),
#     gone from the list, the late one shown; Ctrl+D, Return: that one deleted; Ctrl+Q;
#   - Notes under GEM.PRG /X with a note in ~/Documents/Notes and a .txt named: the .txt copied in under its
#     first line's name; Ctrl+N, two lines typed: saved by itself once the typing rests, named after its first
#     line (screenshot); Ctrl+F, a word in the other note searched: it alone shown; Ctrl+D, Return: deleted;
#     Ctrl+Q;
#   - Find everywhere (X25b): in Notes the search field's words and Return open pimui's Find window (a reminder
#     done found, screenshot), Open starts Reminders with it shown (--show, the done ones shown with it); Find.gbx
#     (the Desktop's File > Find everywhere) started with a word of a note: Open starts Notes with that note
#     shown, Escape ends Find.
#   - the links (X25c): there, Ctrl+L, the note's Links window; Insert, Find to link, "taxes", Return: the reminder
#     linked (screenshot, pim.db's link row); Return opens it in Reminders, whose Ctrl+L shows the same link from
#     the other side; Delete unlinks it.
# Screenshots in out\app7.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import pim0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app7')
GEM = '/System/GEM/libexec/GEM.PRG'
# the folder reminders were files in before pim.db (X25a): three put there, read in at Reminders' first start
TODO_DIR = '/home/gate/.local/share/gemx/pim/reminders'
NOTE_DIR = '/home/gate/Documents/Notes'
KEYS = {' ': 'spc', '-': 'minus', '.': 'dot'}
CRLF = chr(13) + chr(10)
LF = chr(10)


def vtodo(uid, summary, extra):
    return CRLF.join(['BEGIN:VCALENDAR', 'VERSION:2.0', 'PRODID:-//app7//EN', 'BEGIN:VTODO', 'UID:' + uid,
                      'SUMMARY:' + summary, 'DTSTAMP:20261101T000000Z'] + extra + ['END:VTODO', 'END:VCALENDAR', '']).encode()


checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app7: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def bar_titles(text):
    """the titles of the last menu bar an AESXCL program showed ("AESXCL: menu bar "Notes" "File" ...")"""
    bars = re.findall(r'^AESXCL: menu bar(.*)$', text, re.M)
    return re.findall(r'"([^"]*)"', bars[-1]) if bars else []


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat /tmp/%s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, log + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app7: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 118, gem=True)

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
            k = 'ret' if ch == LF else KEYS.get(ch, ('shift', ch.lower()) if ch.isupper() else ch)
            m.keys(*(k if isinstance(k, tuple) else (k,)))
            time.sleep(0.1)

    def start(prg, log, args=''):
        base0.ssh('cd /tmp; (AXTRACE=1 %s /X %s%s > /tmp/%s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, prg, args, log), timeout=30)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('for a in Reminders Notes; do B=/Applications/$a.gbx; ls $B; cat $B/$a.inf; ls $B/RESOURCE; done',
                           timeout=30)
        check('/Applications/Reminders.gbx and Notes.gbx: their programs, .inf files and icons',
              r == 0 and all(w in out for w in ('Reminders.prg', 'name = Reminders', 'Reminders.ico', 'Notes.prg',
                                                 'name = Notes', 'Notes.ico')), out[-400:])
        rem, notes = base0.app_prg('Reminders'), base0.app_prg('Notes')     # (AXAPPS: builds since the disk)
        find = base0.app_prg('Find')
        r, out = base0.ssh('B=/Applications/Find.gbx; ls $B; cat $B/Find.inf; ls $B/RESOURCE $B/lang/pimui', timeout=30)
        check('/Applications/Find.gbx (X25b): its program, .inf, icon and pimui\'s words',
              r == 0 and all(w in out for w in ('Find.prg', 'name = Find', 'Find.ico', 'strings.msg')), out[-400:])

        # ---- Reminders ----
        base0.ssh('mkdir -p %s' % TODO_DIR, timeout=30)
        pim0.put(vtodo('late@app7', 'Call the plumber', ['DUE;VALUE=DATE:20200101', 'STATUS:NEEDS-ACTION']),
                 TODO_DIR + '/late@app7.ics', '600')
        pim0.put(vtodo('paint@app7', 'Buy paint', ['PRIORITY:5']), TODO_DIR + '/paint@app7.ics', '600')
        pim0.put(vtodo('taxes@app7', 'File taxes', ['STATUS:COMPLETED', 'COMPLETED:20261001T090000Z']),
                 TODO_DIR + '/taxes@app7.ics', '600')
        log = 'reminders.out'
        start(rem, log)
        wait_log(log, r'^AESXCL: menu bar .*"Edit"', 60)
        # (its "ready" may come just after the bar: under TCG emulating 32-bit ARM it did, X18)
        text = wait_log(log, r'^REMINDERS: ready, ', 30)
        titles = bar_titles(text)          # (AESXCL's bar: its titles)
        time.sleep(1)
        n = shot('reminders')
        check("Reminders: three read (the folder of before read into pim.db), the late one shown first; its menus "
              "under its name (%s; %d colours)"
              % (', '.join(titles), n),
              re.search(r'^REMINDERS: ready, 3 reminders$', text, re.M) and
              re.search(r'^REMINDERS: showing "Call the plumber"$', text, re.M) and titles[:1] == ['Reminders']
              and n > 30, text[-500:])
        n0 = len(text)
        key(('ctrl', 'n'))
        wait_log(log, r'^REMINDERS: new reminder$', 20, n0)
        time.sleep(0.5)
        typed('Water the plants')
        key(('ctrl', 's'))
        text = wait_log(log, r'^REMINDERS: saved \S+ "Water the plants"$', 20, n0)
        sv = re.search(r'^REMINDERS: saved (\S+) "Water the plants"$', text[n0:], re.M)
        r, out = base0.ssh(pim0.item('reminders', '%s.ics' % sv.group(1)) if sv else 'false', timeout=30)
        check('Ctrl+N, a title, Ctrl+S: a VTODO saved (to do)',
              sv and 'BEGIN:VTODO' in out and 'SUMMARY:Water the plants' in out and 'STATUS:NEEDS-ACTION' in out,
              text[-300:] + out[-300:])
        n0 = len(text)
        key(('ctrl', 'k'))
        text = wait_log(log, r'^REMINDERS: done ', 20, n0)
        r, out = base0.ssh(pim0.item('reminders', '%s.ics' % sv.group(1)) if sv else 'false', timeout=30)
        check('Ctrl+K: done (STATUS:COMPLETED, COMPLETED)', 'STATUS:COMPLETED' in out and 'COMPLETED:' in out,
              text[-300:] + out[-300:])
        n0 = len(text)
        key(('ctrl', 'd'))
        # the question's window up before Return (under TCG emulating 32-bit ARM it came after 1.5 s, X18)
        wait_log(log, r'^AESXCL: form AskForm "Reminders" at ', 20, n0)
        time.sleep(1)
        key('ret')
        text = wait_log(log, r'^REMINDERS: deleted', 20, n0)
        r, out = base0.ssh('sqlite3 %s "SELECT name FROM item WHERE kind = \'reminders\'"' % pim0.DB, timeout=30)
        check('done, it leaves the list (the done ones hidden): the late one shown; Ctrl+D, Return: deleted',
              re.search(r'^REMINDERS: deleted late@app7$', text[n0:], re.M) and sorted(out.split()) ==
              sorted(['paint@app7.ics', 'taxes@app7.ics', '%s.ics' % (sv.group(1) if sv else '-')]), text[-300:] + out)
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('Ctrl+Q: Reminders ended', re.search(r'^REMINDERS: ended$', text, re.M) and
              re.search(r'^GEM: ended$', text, re.M), text[-300:])

        # ---- Notes ----
        base0.ssh('mkdir -p %s' % NOTE_DIR, timeout=30)
        pim0.put(('# Shopping' + LF + '- bread' + LF + '- olive oil' + LF).encode(), NOTE_DIR + '/Shopping.md')
        pim0.put(('Ideas for 2027' + LF + 'A garden in Kifisia.' + LF).encode(), '/tmp/ideas.txt')
        log = 'notes.out'
        start(notes, log, ' +/tmp/ideas.txt')
        text = wait_log(log, r'^NOTES: showing "Ideas for 2027"$', 60)    # after its copy
        r, out = base0.ssh('ls %s' % NOTE_DIR, timeout=30)
        check('Notes: the .txt named copied in under its first line, shown',
              re.search(r'^NOTES: ready, 1 notes in /home/gate/Documents/Notes$', text, re.M) and
              re.search(r'^NOTES: copied /tmp/ideas.txt as Ideas for 2027\.md$', text, re.M) and
              re.search(r'^NOTES: showing "Ideas for 2027"$', text, re.M) and 'Ideas for 2027.md' in out, text[-500:] + out)
        n0 = len(text)
        key(('ctrl', 'n'))
        wait_log(log, r'^NOTES: new note$', 20, n0)
        time.sleep(0.5)
        typed('Meeting notes' + LF + '- agenda')
        text = wait_log(log, r'^NOTES: saved Meeting notes\.md$', 30, n0)
        time.sleep(1)
        shot('notes')
        r, out = base0.ssh("cat '%s/Meeting notes.md'" % NOTE_DIR, timeout=30)
        check('Ctrl+N, two lines typed: saved by itself, named after its first line',
              re.search(r'^NOTES: saved Meeting notes\.md$', text[n0:], re.M) and out.startswith('Meeting notes')
              and '- agenda' in out, text[-300:] + out)
        n0 = len(text)
        key(('ctrl', 'f'))
        typed('bread')
        text = wait_log(log, r'^NOTES: search "bread": \d+ shown$', 20, n0)
        key('tab')
        key('down')
        text = wait_log(log, r'^NOTES: showing "Shopping"$', 10, n0)
        check('Ctrl+F, "bread": the note with it alone shown',
              re.search(r'^NOTES: search "bread": 1 shown$', text[n0:], re.M), text[-300:])
        n0 = len(text)
        key(('ctrl', 'd'))
        wait_log(log, r'^AESXCL: form AskForm "Notes" at ', 20, n0)    # (the question's form, as above)
        time.sleep(1)
        key('ret')
        text = wait_log(log, r'^NOTES: deleted', 20, n0)
        r, out = base0.ssh('ls %s' % NOTE_DIR, timeout=30)
        check('Ctrl+D, Return: the note shown deleted',
              re.search(r'^NOTES: deleted ', text[n0:], re.M) and len(out.split(LF)) == 2, text[-300:] + out)
        # ---- Find everywhere (X25b) ----
        n0 = len(text)
        key(('ctrl', 'f'))
        key('end')
        key('backspace', 6)
        typed('taxes')
        key('ret')
        text = wait_log(log, r'^NOTES: hit 1 ', 20, n0)
        time.sleep(1.5)
        shot('find')
        check("Notes: the search field's words, Return: Find everywhere (pimui's window), the reminder done found",
              re.search(r'^NOTES: find window$', text[n0:], re.M) and
              re.search(r'^NOTES: find "taxes": 1 found$', text[n0:], re.M) and
              re.search(r'^NOTES: hit 1 reminders File taxes\|\|taxes@app7$', text[n0:], re.M), text[-500:])
        n0 = len(text)
        key('ret')
        text = wait_log(log, r'^REMINDERS: showing "File taxes"$', 60, n0)
        check('Open: Reminders started with it shown (--show; the done ones shown with it)',
              re.search(r'^NOTES: chosen reminders taxes@app7$', text[n0:], re.M) and
              re.search(r'^REMINDERS: ready, ', text[n0:], re.M) and
              re.search(r'^REMINDERS: showing "File taxes"$', text[n0:], re.M), text[-500:])
        n0 = len(text)
        time.sleep(1)
        key(('ctrl', 'q'))
        text = wait_log(log, r'^REMINDERS: ended$', 30, n0)
        time.sleep(1)
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('Ctrl+Q: Notes ended', re.search(r'^NOTES: ended$', text, re.M) and re.search(r'^GEM: ended$', text, re.M),
              text[-300:])
        # ---- the Desktop's Find (Find.gbx, X25b) ----
        log = 'find.out'
        start(find, log, ' +kifisia')
        text = wait_log(log, r'^FIND: hit 1 ', 60)
        check('Find.gbx with a word of a note: that note found',
              re.search(r'^FIND: find "kifisia": 1 found$', text, re.M) and
              re.search(r'^FIND: hit 1 notes Ideas for 2027\|A garden in Kifisia\.\|Ideas for 2027\.md$', text, re.M),
              text[-500:])
        n0 = len(text)
        time.sleep(1)
        key('ret')
        text = wait_log(log, r'^NOTES: showing "Ideas for 2027"$', 60, n0)
        after = text[n0:].split('NOTES: ready', 1)
        check('Open: Notes started with that note shown (--show "Ideas for 2027.md", a name with blanks)',
              re.search(r'^FIND: chosen notes Ideas for 2027\.md$', text[n0:], re.M) and len(after) == 2 and
              re.search(r'^NOTES: showing "Ideas for 2027"$', after[1], re.M), text[-500:])
        # ---- the links (X25c): the note linked with a reminder, the link opened ----
        n0 = len(text)
        time.sleep(1)
        key(('ctrl', 'l'))
        text = wait_log(log, r'^NOTES: links window$', 20, n0)
        time.sleep(1)
        key('insert')
        text = wait_log(log, r'^NOTES: find window$', 20, n0)
        time.sleep(1)
        typed('taxes')
        text = wait_log(log, r'^NOTES: hit 1 reminders File taxes', 20, n0)
        time.sleep(1)
        key('ret')
        text = wait_log(log, r'^NOTES: link 1 ', 20, n0)
        time.sleep(1.5)
        shot('links')
        r, out = base0.ssh('sqlite3 %s "SELECT a_kind, a_uid, b_kind, b_uid FROM link"' % pim0.DB, timeout=30)
        check("Ctrl+L: the note's Links, none; Insert: Find (to link), \"taxes\", Return: the reminder linked",
              re.search(r'^NOTES: links of notes Ideas for 2027\.md: 0$', text[n0:], re.M) and
              re.search(r'^NOTES: linked reminders taxes@app7$', text[n0:], re.M) and
              re.search(r'^NOTES: link 1 reminders File taxes\|\|taxes@app7$', text[n0:], re.M) and
              out.strip() == 'notes|Ideas for 2027.md|reminders|taxes@app7', text[-600:] + out)
        n0 = len(text)
        key('ret')
        text = wait_log(log, r'^REMINDERS: showing "File taxes"$', 60, n0)
        check('Open (Return): the linked reminder shown in Reminders',
              re.search(r'^NOTES: chosen reminders taxes@app7$', text[n0:], re.M) and
              re.search(r'^REMINDERS: showing "File taxes"$', text[n0:], re.M), text[-500:])
        n0 = len(text)
        time.sleep(1)
        key(('ctrl', 'l'))
        text = wait_log(log, r'^REMINDERS: links window$', 20, n0)
        time.sleep(1)
        key('delete')
        text = wait_log(log, r'^REMINDERS: links of reminders taxes@app7: 0$', 20, n0)
        time.sleep(1)
        key('esc')
        text = wait_log(log, r'^REMINDERS: links closed$', 20, n0)
        r, out = base0.ssh('sqlite3 %s "SELECT count(*) FROM link"' % pim0.DB, timeout=30)
        check("Reminders' Ctrl+L: the same link from the other side; Delete: unlinked; Escape",
              re.search(r'^REMINDERS: link 1 notes Ideas for 2027\|A garden in Kifisia\.\|Ideas for 2027\.md$',
                        text[n0:], re.M) and
              re.search(r'^REMINDERS: unlinked notes Ideas for 2027\.md$', text[n0:], re.M) and out.strip() == '0',
              text[-600:] + out)
        n0 = len(text)
        time.sleep(1)
        key(('ctrl', 'q'))
        wait_log(log, r'^REMINDERS: ended$', 30, n0)
        time.sleep(1)
        n0 = len(text)
        key(('ctrl', 'q'))
        wait_log(log, r'^NOTES: ended$', 30, n0)
        time.sleep(1)
        key('esc')
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('Notes ended; Escape: Find ended', re.search(r'^FIND: find closed$', text[n0:], re.M) and
              re.search(r'^FIND: ended$', text[n0:], re.M), text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app7: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app7: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
