# app4.py - gate app4 (X11c): Claws Mail 4.3.1 on GnuTLS and libetpan (the NetBSD edition's N17c gate on GemX)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app4.py [DISK]
#
# A copy of the base0 disk boots with a display.  Here a mail server (tests\qemu\mailsim.py: IMAP, SMTP and a web
# server that only watches) at 10.0.2.2, its INBOX holding a plain message and an HTML one (bold words, a table,
# an image on the watching web server).  As the gate person, over SSH:
#   - /Applications/Claws Mail.axf: Claws Mail.prg a link to /System/bin/claws-mail, its .inf and icon;
#   - claws-mail --version: 4.3.1; the litehtml viewer plugin; GnuTLS's library;
#   - an account written as the wizard would leave it (~/.claws-mail: accountrc, passwordstorerc, folderlist.xml),
#     then the program under GEM.PRG /X: it logs in over IMAP and makes its folders there; INBOX clicked open
#     (screenshot), the HTML message clicked and shown by the litehtml viewer (screenshot; Claws' --debug trace:
#     the plugin loaded) -- its image never asked for (remote content off);
#   - a mailto: link given to the running program (claws-mail --compose) fills the compose window; Ctrl+Enter
#     sends it by SMTP to the person's own address: the server has it;
#   - Ctrl+Q ends it and GEM.PRG /X with it.
# Screenshots in out\app4.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import mailsim  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app4')
GEM = '/System/GEM/libexec/GEM.PRG'
USER, PASSWORD, ADDRESS = 'gemx', 'mail-2026', 'gemx@gemx.test'
SUBJECT = 'gemx mail 2026'
BODY = 'sent from gemx'
# where GEM puts Claws' windows on a fresh disk (1024x768): the account's INBOX in the folder list, the message
# list's rows, the first two (override: APP4_INBOX=x,y APP4_ROWS=x,y1,y2)
INBOX_AT = tuple(int(v) for v in os.environ.get('APP4_INBOX', '120,273').split(','))
ROWS = [int(v) for v in os.environ.get('APP4_ROWS', '480,141,160').split(',')]

PLAIN = (b'From: GemX Project <project@gemx.test>\nTo: %s\nSubject: Welcome to Mail\n'
         b'Date: Mon, 16 Nov 2026 09:00:00 +0000\nMessage-ID: <welcome@gemx.test>\n'
         b'Content-Type: text/plain; charset=UTF-8\n\nWelcome to GemX Mail.\nClaws Mail reads this over IMAP.\n')


def html_message(port):
    return (b'From: Reports <reports@gemx.test>\nTo: %s\nSubject: Quarterly figures\n'
            b'Date: Mon, 16 Nov 2026 10:00:00 +0000\nMessage-ID: <figures@gemx.test>\nMIME-Version: 1.0\n'
            b'Content-Type: text/html; charset=UTF-8\n\n'
            b'<html><body><h2>Quarterly figures</h2><p>Mail shows <b>bold words</b> and a table:</p>\n'
            b'<table border="1"><tr><td>Rent</td><td>1200</td></tr><tr><td>Food</td><td>450</td></tr></table>\n'
            b'<p><img src="http://%s:%d/tracker.png" width="40" height="40"></p></body></html>\n'
            % (ADDRESS.encode(), mailsim.GUEST_HOST.encode(), port))


# config_version: Claws 4.3.1's (CLAWS_CONFIG_VERSION); without it the account is migrated from version 0, where
# protocol 1 was APOP -- the IMAP account would become a POP3 one
ACCOUNTRC = '''[Account: 1]
config_version=5
account_name=GemX
is_default=1
name=GemX Person
address={address}
protocol=1
receive_server={host}
smtp_server={host}
user_id={user}
use_smtp_auth=0
set_imapport=1
imap_port={imap}
set_smtpport=1
smtp_port={smtp}
ssl_imap=0
ssl_smtp=0
imap_auth_method=0
imap_use_trash=0
imap_subsonly=0
set_sent_folder=0
save_message=1
'''
PASSWORDSTORERC = '[account:1]\nrecv {password}\n'
FOLDERLIST = '''<?xml version="1.0" encoding="UTF-8"?>
<folderlist>
    <folder type="mh" name="Mailbox" path="Mail" collapsed="0">
        <folderitem type="inbox" name="inbox" path="inbox" />
        <folderitem type="outbox" name="sent" path="sent" />
        <folderitem type="queue" name="queue" path="queue" />
        <folderitem type="draft" name="draft" path="draft" />
        <folderitem type="trash" name="trash" path="trash" />
    </folder>
</folderlist>
'''

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app4: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def put(data, remote):
    args = [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'), '-o', 'StrictHostKeyChecking=accept-new',
            '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1', "cat > '%s'" % remote]
    return subprocess.run(args, input=data, capture_output=True).returncode == 0


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app4: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    sim = mailsim.Sim(USER, PASSWORD, ADDRESS).start()
    sim.folders['INBOX'].add(PLAIN % ADDRESS.encode())
    sim.folders['INBOX'].add(html_message(sim.http_port))
    m = base0.Machine(disk, 112, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        w, h, px = base0.ppm(p)
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    def wait_log(pattern, seconds):
        for _ in range(seconds * base0.SLOW):
            if re.search(pattern, sim.text(), re.M):
                return True
            time.sleep(1)
        return False

    log = '/tmp/mail.out'
    rc_dir = '/home/gate/.claws-mail'
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('B="/Applications/Claws Mail.axf"; ls -l "$B/Claws Mail.prg"; cat "$B/Claws Mail.inf"; ls "$B/RESOURCE"', timeout=30)
        check('/Applications/Claws Mail.axf: Claws Mail.prg, its .inf and icon',
              r == 0 and '-> /System/bin/claws-mail' in out and 'name = Claws Mail' in out and 'claws.ico' in out, out[-300:])

        r, out = base0.ssh('claws-mail --version 2>&1; ls /System/lib/claws-mail/plugins; ls /System/lib/libgnutls*',
                           timeout=60)
        check('claws-mail --version 4.3.1; the litehtml viewer; GnuTLS',
              r == 0 and '4.3.1' in out and 'litehtml_viewer.so' in out and 'libgnutls' in out, out[-400:])

        # the account, as Claws' own wizard would leave it: IMAP and SMTP at the gate's server, no TLS, the
        # password in its store (Claws takes a plain one as it is)
        base0.ssh('rm -rf %s ~/Mail; mkdir -p %s' % (rc_dir, rc_dir), timeout=30)
        fill = dict(address=ADDRESS, host=mailsim.GUEST_HOST, user=USER, imap=sim.imap_port, smtp=sim.smtp_port,
                    password=PASSWORD)
        put(ACCOUNTRC.format(**fill).encode(), rc_dir + '/accountrc')
        put(PASSWORDSTORERC.format(**fill).encode(), rc_dir + '/passwordstorerc')
        put(FOLDERLIST.encode(), rc_dir + '/folderlist.xml')
        base0.ssh('chmod 600 %s/passwordstorerc' % rc_dir, timeout=30)

        # Claws' own trace (+--debug): its plugins' loading, and a failed run's reading
        base0.ssh('cd /tmp; (%s /X /System/bin/claws-mail +--debug > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, log),
                  timeout=30)
        ok = wait_log(r'^imap login ok', 120)
        check('Claws Mail logged in over IMAP', ok, sim.text()[-600:])
        # INBOX opened from the folder list (the account's tree, under the local Mailbox's)
        wait_log(r'^imap SUBSCRIBE Drafts', 60)
        time.sleep(3 * base0.SLOW)
        shot('mail-start')
        m.pointer(*INBOX_AT, click='left')
        ok = wait_log(r'^imap UID FETCH .*HEADER', 90) or wait_log(r'^imap UID FETCH 1:\* ', 5)
        n = 0
        for _ in range(30 * base0.SLOW):
            time.sleep(2 * base0.SLOW)
            n = shot('mail-inbox')
            if n > 30:
                break
        check("INBOX listed in Claws Mail's window (%d colours)" % n, ok and n > 30, sim.text()[-600:])
        # the HTML message (UID 2), clicked, shown by the litehtml viewer: the first row or the second, as the list
        # is sorted (by date, oldest first on a fresh disk)
        ok = False
        for y in ROWS[1:]:
            m.pointer(ROWS[0], y, click='left')
            time.sleep(1)
            ok = wait_log(r'^imap UID FETCH 2 ', 20)
            if ok:
                break
        time.sleep(4 * base0.SLOW)
        shot('mail-html')
        check('the HTML message fetched and shown', ok, sim.text()[-600:])
        r, out = base0.ssh('grep -a "(from file .*litehtml_viewer.so) loaded" %s' % log, timeout=30)
        check('the litehtml viewer plugin loaded in Claws Mail', r == 0 and 'litehtml_viewer.so' in out, out[-300:])
        check("remote content off: the message's image never asked for", not sim.http, ' '.join(sim.http))

        # a message to the person's own address: a mailto: link given to the running program (claws-mail --compose,
        # as a link elsewhere opens it) fills To, Subject and the body; sent (Ctrl+Enter)
        base0.ssh('claws-mail --compose "mailto:%s?subject=%s&body=%s"' % (
            ADDRESS, SUBJECT.replace(' ', '%20'), BODY.replace(' ', '%20')), timeout=30)
        time.sleep(9 * base0.SLOW)
        shot('mail-compose')
        m.keys('ctrl', 'ret')
        ok = wait_log(r'^smtp message from %s to %s,' % (re.escape(ADDRESS), re.escape(ADDRESS)), 60)
        sent = sim.sent[-1][2] if sim.sent else b''
        check('the message sent by SMTP: the server has it',
              ok and SUBJECT.encode() in sent and BODY.encode() in sent, sim.text()[-600:])

        # Ctrl+Q once the compose window has gone (sent); again if the first came while it was closing
        time.sleep(3 * base0.SLOW)
        shot('mail-sent')
        text = ''
        for attempt in range(2):
            m.keys('ctrl', 'q')
            for _ in range(20 * base0.SLOW):
                time.sleep(1)
                text = base0.ssh('cat %s' % log, timeout=30)[1]
                if re.search(r'^GEM: ended', text, re.M):
                    break
            if re.search(r'^GEM: ended', text, re.M):
                break
            shot('mail-quit')
        check('Ctrl+Q: Claws Mail ended, GEM.PRG /X with it', re.search(r'^GEM: ended$', text, re.M), text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        try:                                # what the program left, for a failed run's reading
            open(os.path.join(OUT, 'mailsim.log'), 'w', encoding='utf-8').write(sim.text())
            r, out = base0.ssh('ls -la %s; cat %s/folderlist.xml; grep -A3 Plugins_ %s/clawsrc; cat %s'
                               % (rc_dir, rc_dir, rc_dir, log), timeout=30)
            open(os.path.join(OUT, 'claws.txt'), 'w', encoding='utf-8').write(out)
        except Exception:
            pass
        m.kill()
        sim.stop()
    print('app4: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app4: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
