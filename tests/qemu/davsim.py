"""davsim.py - a CalDAV and CardDAV server for the gates (X11d4): what libpim's sync asks, and no more

SPDX-License-Identifier: GPL-2.0-or-later

QEMU's guest reaches it at 10.0.2.2 (its user network's host), on a port of 127.0.0.1 here.  One person (Basic
authentication), as iCloud and the like lay it out:
  /.well-known/caldav, /.well-known/carddav    301 to the principal
  /dav/principals/NAME/                        current-user-principal, calendar-home-set, addressbook-home-set
  /dav/calendars/NAME/                         the calendar home: an "inbox" (no calendar) and "home" (VEVENT, VTODO)
  /dav/calendars/NAME/home/ITEM.ics            the events
  /dav/addressbooks/NAME/                      the address book home: "main"
  /dav/addressbooks/NAME/main/ITEM.vcf         the cards
PROPFIND (Depth 0 and 1), GET, PUT (If-Match and If-None-Match: 412 when they do not hold; a card's PUT answers
no ETag, as some servers do), DELETE (If-Match).  ETags are the contents' SHA-1.  Every request is written down
(Sim.log) for the gate to read.
"""
import base64, hashlib, http.server, socketserver, threading
from xml.sax.saxutils import escape

GUEST_HOST = '10.0.2.2'
CAL, BOOK = 'calendars', 'addressbooks'


class Sim:
    def __init__(self, user, password):
        self.user, self.password = user, password
        self.items = {CAL: {}, BOOK: {}}        # name -> bytes
        self.log = []
        self.lock = threading.Lock()
        self.server = None
        self.port = 0

    def coll(self, kind):
        return '/dav/%s/%s/%s/' % (kind, self.user, 'home' if kind == CAL else 'main')

    @staticmethod
    def etag(data):
        return '"%s"' % hashlib.sha1(data).hexdigest()

    def text(self):
        with self.lock:
            return '\n'.join(self.log)

    def start(self):
        sim = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *a):
                pass

            def note(self, what):
                with sim.lock:
                    sim.log.append(what)

            def reply(self, code, body=b'', ctype=None, headers=()):
                self.send_response(code)
                if ctype:
                    self.send_header('Content-Type', ctype)
                for k, v in headers:
                    self.send_header(k, v)
                self.send_header('Content-Length', str(len(body)))
                self.end_headers()
                if body and self.command != 'HEAD':
                    self.wfile.write(body)

            def body(self):
                n = int(self.headers.get('Content-Length') or 0)
                return self.rfile.read(n) if n else b''

            def authorised(self):
                want = 'Basic ' + base64.b64encode(('%s:%s' % (sim.user, sim.password)).encode()).decode()
                if self.headers.get('Authorization') == want:
                    return True
                self.body()
                self.note('%s %s 401' % (self.command, self.path))
                self.reply(401, b'', headers=[('WWW-Authenticate', 'Basic realm="davsim"')])
                return False

            def where(self):
                """(kind, name): a collection's (name None) or an item's; (None, None) elsewhere"""
                for kind in (CAL, BOOK):
                    c = sim.coll(kind)
                    if self.path == c or self.path == c[:-1]:
                        return kind, None
                    if self.path.startswith(c) and '/' not in self.path[len(c):]:
                        return kind, self.path[len(c):]
                return None, None

            def multistatus(self, responses):
                x = ['<?xml version="1.0" encoding="utf-8"?>',
                     '<d:multistatus xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav" '
                     'xmlns:a="urn:ietf:params:xml:ns:carddav">']
                for href, props in responses:
                    x.append('<d:response><d:href>%s</d:href><d:propstat><d:prop>%s</d:prop>'
                             '<d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response>' % (escape(href), props))
                x.append('</d:multistatus>')
                self.reply(207, '\n'.join(x).encode(), 'application/xml; charset=utf-8')

            def do_PROPFIND(self):
                if self.path.startswith('/.well-known/'):
                    return self.well_known()
                if not self.authorised():
                    return
                self.body()
                depth = self.headers.get('Depth', '1')
                self.note('PROPFIND %s %s' % (self.path, depth))
                u = sim.user
                principal = '/dav/principals/%s/' % u
                homes = ('<c:calendar-home-set><d:href>/dav/calendars/%s/</d:href></c:calendar-home-set>'
                         '<a:addressbook-home-set><d:href>/dav/addressbooks/%s/</d:href></a:addressbook-home-set>' % (u, u))
                cup = '<d:current-user-principal><d:href>%s</d:href></d:current-user-principal>' % principal
                if self.path in (principal, principal[:-1]):
                    return self.multistatus([(principal, '<d:resourcetype><d:collection/><d:principal/></d:resourcetype>'
                                              + cup + homes)])
                if self.path in ('/', '/dav/'):
                    return self.multistatus([(self.path, '<d:resourcetype><d:collection/></d:resourcetype>' + cup)])
                if self.path.rstrip('/') == '/dav/calendars/%s' % u:
                    r = [('/dav/calendars/%s/' % u, '<d:resourcetype><d:collection/></d:resourcetype>' + cup)]
                    if depth != '0':
                        r.append(('/dav/calendars/%s/inbox/' % u, '<d:resourcetype><d:collection/><c:schedule-inbox/>'
                                  '</d:resourcetype><d:displayname>Inbox</d:displayname>'))
                        r.append((sim.coll(CAL), '<d:resourcetype><d:collection/><c:calendar/></d:resourcetype>'
                                  '<d:displayname>Home</d:displayname><c:supported-calendar-component-set>'
                                  '<c:comp name="VEVENT"/><c:comp name="VTODO"/></c:supported-calendar-component-set>'))
                    return self.multistatus(r)
                if self.path.rstrip('/') == '/dav/addressbooks/%s' % u:
                    r = [('/dav/addressbooks/%s/' % u, '<d:resourcetype><d:collection/></d:resourcetype>' + cup)]
                    if depth != '0':
                        r.append((sim.coll(BOOK), '<d:resourcetype><d:collection/><a:addressbook/></d:resourcetype>'
                                  '<d:displayname>Contacts</d:displayname>'))
                    return self.multistatus(r)
                kind, name = self.where()
                if kind and name is None:
                    rt = '<c:calendar/>' if kind == CAL else '<a:addressbook/>'
                    r = [(sim.coll(kind), '<d:resourcetype><d:collection/>%s</d:resourcetype>' % rt)]
                    if depth != '0':
                        with sim.lock:
                            for n, data in sorted(sim.items[kind].items()):
                                r.append((sim.coll(kind) + n, '<d:resourcetype/><d:getetag>%s</d:getetag>'
                                          % escape(Sim.etag(data))))
                    return self.multistatus(r)
                if kind:
                    with sim.lock:
                        data = sim.items[kind].get(name)
                    if data is None:
                        return self.reply(404)
                    return self.multistatus([(self.path, '<d:getetag>%s</d:getetag>' % escape(Sim.etag(data)))])
                self.reply(404)

            def do_GET(self):
                if self.path.startswith('/.well-known/'):
                    return self.well_known()
                if not self.authorised():
                    return
                kind, name = self.where()
                with sim.lock:
                    data = sim.items[kind].get(name) if kind and name else None
                self.note('GET %s %s' % (self.path, 200 if data is not None else 404))
                if data is None:
                    return self.reply(404)
                self.reply(200, data, 'text/calendar; charset=utf-8' if kind == CAL else 'text/vcard; charset=utf-8',
                           [('ETag', Sim.etag(data))])

            def well_known(self):
                self.body()
                self.note('%s %s 301' % (self.command, self.path))
                self.reply(301, b'', headers=[('Location', '/dav/principals/%s/' % sim.user)])

            def do_PUT(self):
                if not self.authorised():
                    return
                data = self.body()
                kind, name = self.where()
                if not kind or not name:
                    self.note('PUT %s 403' % self.path)
                    return self.reply(403)
                with sim.lock:
                    old = sim.items[kind].get(name)
                    im, inm = self.headers.get('If-Match'), self.headers.get('If-None-Match')
                    if (inm == '*' and old is not None) or (im and (old is None or Sim.etag(old) != im)):
                        code = 412
                    else:
                        sim.items[kind][name] = data
                        code = 201 if old is None else 204
                self.note('PUT %s %d%s%s' % (self.path, code, ' if-match' if im else '', ' if-none-match' if inm else ''))
                # (a card's PUT says no ETag: the client reads it again)
                self.reply(code, b'', headers=[('ETag', Sim.etag(data))] if code < 300 and kind == CAL else [])

            def do_DELETE(self):
                if not self.authorised():
                    return
                self.body()
                kind, name = self.where()
                with sim.lock:
                    old = sim.items[kind].get(name) if kind and name else None
                    im = self.headers.get('If-Match')
                    if old is None:
                        code = 404
                    elif im and Sim.etag(old) != im:
                        code = 412
                    else:
                        del sim.items[kind][name]
                        code = 204
                self.note('DELETE %s %d' % (self.path, code))
                self.reply(code)

            def do_PROPPATCH(self):
                self.body()
                self.reply(403)

            def do_REPORT(self):
                self.body()
                self.reply(403)

            def do_HEAD(self):
                self.do_GET()

        class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
            daemon_threads = True
            allow_reuse_address = True

        self.server = Server(('127.0.0.1', 0), Handler)
        self.port = self.server.server_address[1]
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        return self

    def stop(self):
        if self.server:
            self.server.shutdown()
            self.server.server_close()


if __name__ == '__main__':
    import time
    s = Sim('gemx', 'secret').start()
    print('davsim on 127.0.0.1:%d' % s.port)
    while True:
        time.sleep(60)
