"""mailsim.py - a mail server for the gates: IMAP4rev1, SMTP and a web server that only watches (X11c; the NetBSD edition's N17c)

SPDX-License-Identifier: GPL-2.0-or-later

QEMU's guest reaches these at 10.0.2.2 (its user network's host), each on a port of 127.0.0.1 here:
  - IMAP4rev1 (RFC 3501) as far as Claws Mail's libetpan asks: LOGIN, LIST/LSUB, STATUS, SELECT/EXAMINE,
    UID SEARCH, FETCH and UID FETCH (UID, FLAGS, RFC822.SIZE, INTERNALDATE, BODY[...] and BODY.PEEK[...] --
    HEADER, HEADER.FIELDS, the whole message), UID STORE, EXPUNGE, APPEND, UID COPY, CREATE, NOOP, IDLE;
    one user, folders in memory;
  - SMTP (RFC 5321): EHLO/HELO, MAIL, RCPT, DATA, RSET, NOOP, QUIT, no authentication; a message to the user's
    address is put in INBOX too;
  - HTTP: every request written down and answered 404 -- a gate's message names an image there, and remote
    content off means no request ever comes.
Everything said is written to a log (Sim.log) for the gate to read.
"""
import email.utils, http.server, re, socket, socketserver, threading, time

GUEST_HOST = '10.0.2.2'
FLAGS = r'\Answered \Flagged \Deleted \Seen \Draft'


def crlf(data):
    """a message with CRLF line ends"""
    return re.sub(rb'\r?\n', b'\r\n', data)


class Folder:
    def __init__(self, name):
        self.name = name
        self.validity = int(time.time()) & 0x7fffffff
        self.next = 1
        self.msgs = []                 # dicts: uid, flags (set), data (bytes), date (str)

    def add(self, data, flags=(), date=None):
        m = dict(uid=self.next, flags=set(flags), data=crlf(data),
                 date=date or email.utils.formatdate(localtime=False).replace(',', ''))
        self.next += 1
        self.msgs.append(m)
        return m


class Sim:
    def __init__(self, user, password, address):
        self.user, self.password, self.address = user, password, address
        self.folders = {'INBOX': Folder('INBOX')}
        self.lock = threading.RLock()
        self.log = []                  # (kind, text)
        self.sent = []                 # SMTP: (from, [to], data)
        self.http = []                 # paths asked for
        self.servers = []

    def note(self, kind, text):
        with self.lock:
            self.log.append((kind, text))

    def text(self):
        with self.lock:
            return '\n'.join('%s %s' % kv for kv in self.log)

    def start(self):
        sim = self

        class Imap(socketserver.StreamRequestHandler):
            def handle(self):
                ImapSession(sim, self.rfile, self.wfile).run()

        class Smtp(socketserver.StreamRequestHandler):
            def handle(self):
                smtp_session(sim, self.rfile, self.wfile)

        class Web(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                sim.note('http', self.path)
                with sim.lock:
                    sim.http.append(self.path)
                self.send_error(404)

            def log_message(self, *a):
                pass

        class TS(socketserver.ThreadingTCPServer):
            daemon_threads = True
            allow_reuse_address = True

        for handler, attr in ((Imap, 'imap_port'), (Smtp, 'smtp_port')):
            s = TS(('127.0.0.1', 0), handler)
            setattr(self, attr, s.server_address[1])
            self.servers.append(s)
        hs = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web)
        hs.daemon_threads = True
        self.http_port = hs.server_address[1]
        self.servers.append(hs)
        for s in self.servers:
            threading.Thread(target=s.serve_forever, daemon=True).start()
        return self

    def stop(self):
        for s in self.servers:
            s.shutdown()
            s.server_close()


# ---- IMAP ---------------------------------------------------------------------------------------------------

class Literal(bytes):
    pass


def tokens(line):
    """IMAP's words: atoms (a [...] section kept with its atom), "quoted", literals (Literal), ( lists )"""
    out, stack, i = [], [], 0
    cur = out
    while i < len(line):
        c = line[i:i + 1]
        if c == b' ':
            i += 1
        elif c == b'(':
            stack.append(cur)
            cur.append([])
            cur = cur[-1]
            i += 1
        elif c == b')':
            cur = stack.pop()
            i += 1
        elif c == b'"':
            j, s = i + 1, b''
            while line[j:j + 1] != b'"':
                if line[j:j + 1] == b'\\':
                    j += 1
                s += line[j:j + 1]
                j += 1
            cur.append(s.decode('utf-8', 'replace'))
            i = j + 1
        else:
            j, depth = i, 0
            while j < len(line):
                ch = line[j:j + 1]
                if ch == b'[':
                    depth += 1
                elif ch == b']':
                    depth -= 1
                elif depth == 0 and ch in (b' ', b'(', b')'):
                    break
                j += 1
            cur.append(line[i:j].decode('utf-8', 'replace'))
            i = j
    return out


def seqset(text, top):
    """numbers of an IMAP sequence set (1,3:5,7:*), * as top"""
    out = set()
    for part in text.split(','):
        a, _, b = part.partition(':')
        a = top if a == '*' else int(a)
        b = a if not b else (top if b == '*' else int(b))
        lo, hi = min(a, b), max(a, b)
        out.update(range(lo, hi + 1))
    return out


def quote(s):
    return '"%s"' % s.replace('\\', '\\\\').replace('"', '\\"')


def split_message(data):
    k = data.find(b'\r\n\r\n')
    return (data[:k + 4], data[k + 4:]) if k >= 0 else (data + b'\r\n', b'')


def header_fields(head, names, negate=False):
    want = {n.lower() for n in names}
    out, keep = [], False
    for line in head.split(b'\r\n'):
        if not line:
            continue
        if line[:1] in (b' ', b'\t'):
            if keep:
                out.append(line)
            continue
        name = line.split(b':', 1)[0].decode('latin-1').strip().lower()
        keep = (name in want) != negate
        if keep:
            out.append(line)
    return b'\r\n'.join(out) + (b'\r\n' if out else b'') + b'\r\n'


class ImapSession:
    def __init__(self, sim, rfile, wfile):
        self.sim, self.r, self.w = sim, rfile, wfile
        self.auth = False
        self.sel = None
        self.readonly = False

    def send(self, data):
        if isinstance(data, str):
            data = data.encode('utf-8')
        self.w.write(data if data.endswith(b'\r\n') else data + b'\r\n')
        self.w.flush()

    def read_command(self):
        """a command's line, literals inline (Literal); None at the end"""
        parts = []
        while True:
            line = self.r.readline()
            if not line:
                return None
            line = line.rstrip(b'\r\n')
            m = re.search(rb'\{(\d+)(\+?)\}$', line)
            if not m:
                parts.append(line)
                return parts
            parts.append(line[:m.start()])
            if not m.group(2):
                self.send('+ Ready for literal data')
            parts.append(Literal(self.r.read(int(m.group(1)))))

    def run(self):
        self.send('* OK [CAPABILITY IMAP4rev1 IDLE] GemX mailsim ready')
        while True:
            parts = self.read_command()
            if parts is None:
                return
            words = []
            for p in parts:
                words += [p] if isinstance(p, Literal) else tokens(p)
            if len(words) < 2:
                self.send('* BAD no command')
                continue
            tag, cmd, args = words[0], words[1].upper(), words[2:]
            shown = ' '.join(a if isinstance(a, str) else ('{literal %d}' % len(a) if isinstance(a, Literal) else '(...)')
                             for a in [cmd] + args)
            self.sim.note('imap', shown if cmd != 'LOGIN' else 'LOGIN %s' % (args[0] if args else ''))
            try:
                with self.sim.lock:
                    done = getattr(self, 'c_' + cmd.replace(' ', '_'), None)
                    if cmd == 'UID' and args:
                        done = getattr(self, 'u_' + args[0].upper(), None)
                        args = args[1:]
                    if done is None:
                        self.send('%s BAD unknown command %s' % (tag, cmd))
                        continue
                    if cmd not in ('CAPABILITY', 'NOOP', 'LOGOUT', 'LOGIN', 'AUTHENTICATE', 'STARTTLS', 'ID') and not self.auth:
                        self.send('%s NO not logged in' % tag)
                        continue
                    end = done(tag, args)
                if end == 'bye':
                    return
            except (ValueError, IndexError, KeyError) as e:
                self.send('%s BAD %s' % (tag, e))

    # -- the commands: each answers with its tag's line (or returns 'bye')
    def c_CAPABILITY(self, tag, a):
        self.send('* CAPABILITY IMAP4rev1 IDLE')
        self.send('%s OK CAPABILITY completed' % tag)

    def c_NOOP(self, tag, a):
        self.exists_update()
        self.send('%s OK NOOP completed' % tag)

    c_CHECK = c_NOOP

    def c_ID(self, tag, a):
        self.send('* ID NIL')
        self.send('%s OK ID completed' % tag)

    def c_LOGOUT(self, tag, a):
        self.send('* BYE logging out')
        self.send('%s OK LOGOUT completed' % tag)
        return 'bye'

    def c_STARTTLS(self, tag, a):
        self.send('%s NO no TLS here' % tag)

    def c_AUTHENTICATE(self, tag, a):
        self.send('%s NO use LOGIN' % tag)

    def c_LOGIN(self, tag, a):
        user, pw = str(a[0]), (a[1].decode() if isinstance(a[1], bytes) else a[1])
        if user == self.sim.user and pw == self.sim.password:
            self.auth = True
            self.sim.note('imap', 'login ok')
            self.send('%s OK [CAPABILITY IMAP4rev1 IDLE] LOGIN completed' % tag)
        else:
            self.sim.note('imap', 'login refused')
            self.send('%s NO [AUTHENTICATIONFAILED] wrong user or password' % tag)

    def c_LIST(self, tag, a):
        pattern = a[1] if len(a) > 1 else '*'
        if pattern == '':
            self.send('* %s (\\Noselect) "/" ""' % self.c_name())
        else:
            rx = re.compile('^' + re.escape(pattern).replace(r'\*', '.*').replace('%', '[^/]*') + '$', re.I)
            for name in sorted(self.sim.folders, key=lambda n: (n != 'INBOX', n)):
                if rx.match(name):
                    self.send('* %s (\\HasNoChildren) "/" %s' % (self.c_name(), quote(name)))
        self.send('%s OK %s completed' % (tag, self.c_name()))

    def c_name(self):
        return self._listing

    _listing = 'LIST'

    def c_LSUB(self, tag, a):
        self._listing = 'LSUB'
        try:
            self.c_LIST(tag, a)
        finally:
            self._listing = 'LIST'

    def folder(self, name):
        name = 'INBOX' if name.upper() == 'INBOX' else name
        f = self.sim.folders.get(name)
        if f is None:
            raise KeyError('no folder %s' % name)
        return f

    def c_STATUS(self, tag, a):
        f = self.folder(a[0])
        vals = {'MESSAGES': len(f.msgs), 'RECENT': 0, 'UIDNEXT': f.next, 'UIDVALIDITY': f.validity,
                'UNSEEN': sum(1 for m in f.msgs if '\\Seen' not in m['flags'])}
        items = ' '.join('%s %d' % (k.upper(), vals[k.upper()]) for k in a[1] if k.upper() in vals)
        self.send('* STATUS %s (%s)' % (quote(f.name), items))
        self.send('%s OK STATUS completed' % tag)

    def c_SELECT(self, tag, a, readonly=False):
        f = self.folder(a[0])
        self.sel, self.readonly = f, readonly
        self.known = len(f.msgs)
        self.send('* FLAGS (%s)' % FLAGS)
        self.send('* OK [PERMANENTFLAGS (%s \\*)] flags permitted' % FLAGS)
        self.send('* %d EXISTS' % len(f.msgs))
        self.send('* 0 RECENT')
        self.send('* OK [UIDVALIDITY %d] UIDs valid' % f.validity)
        self.send('* OK [UIDNEXT %d] predicted next UID' % f.next)
        self.send('%s OK [%s] %s completed' % (tag, 'READ-ONLY' if readonly else 'READ-WRITE',
                                               'EXAMINE' if readonly else 'SELECT'))

    def c_EXAMINE(self, tag, a):
        self.c_SELECT(tag, a, readonly=True)

    def c_CLOSE(self, tag, a):
        if self.sel and not self.readonly:
            self.sel.msgs = [m for m in self.sel.msgs if '\\Deleted' not in m['flags']]
        self.sel = None
        self.send('%s OK CLOSE completed' % tag)

    def c_UNSELECT(self, tag, a):
        self.sel = None
        self.send('%s OK UNSELECT completed' % tag)

    def c_CREATE(self, tag, a):
        name = str(a[0]).rstrip('/')
        self.sim.folders.setdefault(name, Folder(name))
        self.send('%s OK CREATE completed' % tag)

    def c_SUBSCRIBE(self, tag, a):
        self.send('%s OK completed' % tag)

    c_UNSUBSCRIBE = c_SUBSCRIBE

    def c_DELETE(self, tag, a):
        self.sim.folders.pop(str(a[0]), None)
        self.send('%s OK DELETE completed' % tag)

    def c_APPEND(self, tag, a):
        f = self.folder(a[0])
        data = [x for x in a if isinstance(x, Literal)][0]
        flags = next((x for x in a[1:] if isinstance(x, list)), [])
        m = f.add(bytes(data), flags)
        self.sim.note('imap', 'appended to %s: %d bytes' % (f.name, len(data)))
        self.send('%s OK [APPENDUID %d %d] APPEND completed' % (tag, f.validity, m['uid']))

    def exists_update(self):
        if self.sel is not None and len(self.sel.msgs) != getattr(self, 'known', 0):
            self.known = len(self.sel.msgs)
            self.send('* %d EXISTS' % self.known)

    def chosen(self, text, uid):
        msgs = self.sel.msgs
        if uid:
            top = msgs[-1]['uid'] if msgs else 0
            want = seqset(text, top)
            return [(i + 1, m) for i, m in enumerate(msgs) if m['uid'] in want]
        want = seqset(text, len(msgs))
        return [(i + 1, m) for i, m in enumerate(msgs) if i + 1 in want]

    def c_FETCH(self, tag, a, uid=False):
        items = a[1] if isinstance(a[1], list) else [a[1]]
        names = []
        for it in items:
            u = it.upper()
            if u == 'ALL':
                names += ['FLAGS', 'INTERNALDATE', 'RFC822.SIZE']
            elif u in ('FAST', 'FULL'):
                names += ['FLAGS', 'INTERNALDATE', 'RFC822.SIZE']
            else:
                names.append(it)
        if uid and 'UID' not in [n.upper() for n in names]:
            names.insert(0, 'UID')
        for seq, m in self.chosen(a[0], uid):
            parts, lits = [], []
            for n in names:
                u = n.upper()
                if u == 'UID':
                    parts.append(b'UID %d' % m['uid'])
                elif u == 'FLAGS':
                    parts.append(('FLAGS (%s)' % ' '.join(sorted(m['flags']))).encode())
                elif u == 'RFC822.SIZE':
                    parts.append(b'RFC822.SIZE %d' % len(m['data']))
                elif u == 'INTERNALDATE':
                    t = email.utils.parsedate_tz(m['date'])
                    parts.append(('INTERNALDATE "%s"' % time.strftime('%d-%b-%Y %H:%M:%S +0000',
                                                                        time.gmtime(email.utils.mktime_tz(t)))).encode())
                elif u.startswith(('BODY[', 'BODY.PEEK[', 'RFC822')):
                    head, body = split_message(m['data'])
                    sec = n[n.index('[') + 1:n.rindex(']')] if '[' in n else ''
                    su = sec.upper()
                    if u == 'RFC822.HEADER':
                        data, label = head, 'RFC822.HEADER'
                    elif u == 'RFC822.TEXT':
                        data, label = body, 'RFC822.TEXT'
                    elif u == 'RFC822':
                        data, label = m['data'], 'RFC822'
                    elif su == '':
                        data, label = m['data'], 'BODY[]'
                    elif su == 'HEADER':
                        data, label = head, 'BODY[HEADER]'
                    elif su == 'TEXT':
                        data, label = body, 'BODY[TEXT]'
                    elif su.startswith('HEADER.FIELDS'):
                        fields = re.findall(r'[^\s()]+', sec[sec.index('(') + 1:])
                        data = header_fields(head, fields, su.startswith('HEADER.FIELDS.NOT'))
                        label = 'BODY[%s]' % sec
                    else:
                        data, label = m['data'], 'BODY[%s]' % sec
                    if not u.startswith('BODY.PEEK') and u != 'RFC822.HEADER' and not self.readonly:
                        if '\\Seen' not in m['flags']:
                            m['flags'].add('\\Seen')
                            if 'FLAGS' not in [x.upper() for x in names]:
                                parts.append(('FLAGS (%s)' % ' '.join(sorted(m['flags']))).encode())
                    parts.append(label.encode() + b' {%d}\r\n' % len(data) + data)
            self.w.write(b'* %d FETCH (' % seq + b' '.join(parts) + b')\r\n')
        self.w.flush()
        self.send('%s OK %sFETCH completed' % (tag, 'UID ' if uid else ''))

    def u_FETCH(self, tag, a):
        self.c_FETCH(tag, a, uid=True)

    def c_STORE(self, tag, a, uid=False):
        how, flags = a[1].upper(), a[2] if isinstance(a[2], list) else a[2:]
        silent = how.endswith('.SILENT')
        for seq, m in self.chosen(a[0], uid):
            if how.startswith('+'):
                m['flags'] |= set(flags)
            elif how.startswith('-'):
                m['flags'] -= set(flags)
            else:
                m['flags'] = set(flags)
            if not silent:
                self.send('* %d FETCH (%sFLAGS (%s))' % (seq, 'UID %d ' % m['uid'] if uid else '',
                                                         ' '.join(sorted(m['flags']))))
        self.sim.note('imap', 'flags: %s' % ', '.join('%d %s' % (m['uid'], ' '.join(sorted(m['flags'])))
                                                      for m in self.sel.msgs))
        self.send('%s OK STORE completed' % tag)

    def u_STORE(self, tag, a):
        self.c_STORE(tag, a, uid=True)

    def c_SEARCH(self, tag, a, uid=False):
        if a and a[0].upper() == 'CHARSET':
            a = a[2:]
        out = []
        for seq, m in enumerate(self.sel.msgs, 1):
            ok, k = True, 0
            while k < len(a):
                key = a[k].upper() if isinstance(a[k], str) else ''
                k += 1
                if key == 'UID':
                    ok &= m['uid'] in seqset(a[k], self.sel.msgs[-1]['uid'] if self.sel.msgs else 0)
                    k += 1
                elif key in ('SEEN', 'UNSEEN', 'DELETED', 'UNDELETED', 'FLAGGED', 'UNFLAGGED', 'ANSWERED',
                             'UNANSWERED', 'DRAFT', 'UNDRAFT'):
                    flag = '\\' + key.replace('UN', '', 1).capitalize() if key.startswith('UN') else '\\' + key.capitalize()
                    ok &= (flag in m['flags']) != key.startswith('UN')
                elif key == 'NEW':
                    ok &= '\\Seen' not in m['flags']
                elif re.match(r'^[\d*:,]+$', key):
                    ok &= seq in seqset(key, len(self.sel.msgs))
            if ok:
                out.append(m['uid'] if uid else seq)
        self.send('* SEARCH' + ''.join(' %d' % x for x in out))
        self.send('%s OK SEARCH completed' % tag)

    def u_SEARCH(self, tag, a):
        self.c_SEARCH(tag, a, uid=True)

    def c_COPY(self, tag, a, uid=False):
        dest = self.folder(a[1])
        olds, news = [], []
        for seq, m in self.chosen(a[0], uid):
            n = dest.add(m['data'], m['flags'] - {'\\Deleted'}, m['date'])
            olds.append(m['uid'])
            news.append(n['uid'])
        code = ('[COPYUID %d %s %s] ' % (dest.validity, ','.join(map(str, olds)), ','.join(map(str, news)))
                if olds else '')
        self.send('%s OK %sCOPY completed' % (tag, code))

    def u_COPY(self, tag, a):
        self.c_COPY(tag, a, uid=True)

    def c_EXPUNGE(self, tag, a, only=None):
        msgs = self.sel.msgs
        for i in range(len(msgs), 0, -1):
            m = msgs[i - 1]
            if '\\Deleted' in m['flags'] and (only is None or m['uid'] in only):
                del msgs[i - 1]
                self.send('* %d EXPUNGE' % i)
        self.known = len(msgs)
        self.send('%s OK EXPUNGE completed' % tag)

    def u_EXPUNGE(self, tag, a):
        top = self.sel.msgs[-1]['uid'] if self.sel.msgs else 0
        self.c_EXPUNGE(tag, a, only=seqset(a[0], top))

    def c_IDLE(self, tag, a):
        self.send('+ idling')
        self.sim.lock.release()
        try:
            while True:
                line = self.r.readline()
                if not line or line.strip().upper() == b'DONE':
                    break
        finally:
            self.sim.lock.acquire()
        self.exists_update()
        self.send('%s OK IDLE terminated' % tag)


# ---- SMTP ---------------------------------------------------------------------------------------------------

def smtp_session(sim, r, w):
    def send(text):
        w.write(text.encode() + b'\r\n')
        w.flush()

    send('220 mailsim.gemx.test ESMTP GemX mailsim')
    frm, to = None, []
    while True:
        line = r.readline()
        if not line:
            return
        cmd = line.decode('utf-8', 'replace').strip()
        up = cmd.upper()
        sim.note('smtp', cmd)
        if up.startswith('EHLO'):
            w.write(b'250-mailsim.gemx.test\r\n250-8BITMIME\r\n250 SIZE 10485760\r\n')
            w.flush()
        elif up.startswith('HELO'):
            send('250 mailsim.gemx.test')
        elif up.startswith('MAIL FROM:'):
            frm, to = cmd[10:].strip().split()[0].strip('<>'), []
            send('250 OK')
        elif up.startswith('RCPT TO:'):
            to.append(cmd[8:].strip().split()[0].strip('<>'))
            send('250 OK')
        elif up == 'DATA':
            if frm is None or not to:
                send('503 MAIL and RCPT first')
                continue
            send('354 end with <CRLF>.<CRLF>')
            lines = []
            while True:
                l = r.readline()
                if not l or l.rstrip(b'\r\n') == b'.':
                    break
                lines.append(l[1:] if l.startswith(b'..') else l)
            data = b''.join(lines)
            with sim.lock:
                sim.sent.append((frm, list(to), data))
                if any(t.lower() == sim.address.lower() for t in to):
                    sim.folders['INBOX'].add(data)
            sim.note('smtp', 'message from %s to %s, %d bytes' % (frm, ', '.join(to), len(data)))
            send('250 OK queued')
            frm, to = None, []
        elif up == 'RSET':
            frm, to = None, []
            send('250 OK')
        elif up == 'NOOP':
            send('250 OK')
        elif up == 'QUIT':
            send('221 bye')
            return
        else:
            send('502 not implemented')


if __name__ == '__main__':
    # a check by hand: py -I tests\qemu\mailsim.py, then an IMAP client at the ports printed
    s = Sim('user', 'secret', 'user@gemx.test').start()
    s.folders['INBOX'].add(b'From: a@b\nTo: user@gemx.test\nSubject: hello\n\nhi\n')
    print('imap %d smtp %d http %d' % (s.imap_port, s.smtp_port, s.http_port))
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
