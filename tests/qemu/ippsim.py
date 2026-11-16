"""OpenTOS -- the print gates' printers, on the host (design.md D117).
SPDX-License-Identifier: GPL-2.0-or-later

Printers QEMU's guest reaches at 10.0.2.2 (its user network's host):
  127.0.0.1:8631  an IPP Everywhere printer: /ipp/print takes PDF, PWG raster and URF ("Office Sim");
  127.0.0.1:8632  the same in TLS (ipps://), its certificate its own (openssl makes it, if there is one);
                  /ipp/urf Apple's URF alone ("Air Sim", an AirPrint printer); Get-Printer-Attributes,
                  Print-Job, Get-Job-Attributes, Validate-Job
  127.0.0.1:9100  a raw port (PCL), 9101 another (ESC/P 2): what comes, kept
  127.0.0.1:15353 a DNS-SD responder answering unicast queries (QEMU carries no multicast): Office Sim
                  (_ipp._tcp) and Old Laser (_pdl-datastream._tcp) at 10.0.2.2
Every job kept in OUT: ipp-<n>.<pdf|pwg|urf> and ipp-<n>.txt (its attributes), raw-<port>-<n>.bin.

    py tests\\prt\\ippsim.py OUT        (until Ctrl+C)
or start(out) from a gate: its servers on threads, stop() to end them.
"""
import http.server
import json
import shutil
import socket
import ssl
import subprocess
import socketserver
import struct
import sys
import threading
from pathlib import Path

IPP_PORT, IPPS_PORT, RAW_PORTS, MDNS_PORT = 8631, 8632, (9100, 9101), 15353
GUEST_HOST = '10.0.2.2'


# ---- IPP ------------------------------------------------------------------------------------------

def parse_ipp(b):
    """(version, op, request id, {group: [(name, tag, value)]}, document)"""
    ver, op, rid = b[0:2], struct.unpack('>H', b[2:4])[0], struct.unpack('>I', b[4:8])[0]
    at, groups, cur, name = 8, {}, None, ''
    while at < len(b):
        tag = b[at]
        at += 1
        if tag == 3:
            break
        if tag < 0x10:
            cur = groups.setdefault(tag, [])
            continue
        nl = struct.unpack('>H', b[at:at + 2])[0]
        at += 2
        if nl:
            name = b[at:at + nl].decode()
        at += nl
        vl = struct.unpack('>H', b[at:at + 2])[0]
        at += 2
        v = b[at:at + vl]
        at += vl
        if tag in (0x21, 0x23) and vl == 4:
            v = struct.unpack('>i', v)[0]
        elif tag == 0x22:
            v = bool(v[0])
        else:
            v = v.decode('utf-8', 'replace')
        cur.append((name, tag, v))
    return ver, op, rid, groups, b[at:]


def enc_attr(tag, name, value):
    if isinstance(value, int) and not isinstance(value, bool) and tag in (0x21, 0x23):
        v = struct.pack('>i', value)
    elif tag == 0x22:
        v = bytes([1 if value else 0])
    elif tag == 0x32:
        v = struct.pack('>iiB', value, value, 3)
    else:
        v = value.encode()
    n = name.encode()
    return bytes([tag]) + struct.pack('>H', len(n)) + n + struct.pack('>H', len(v)) + v


def enc_multi(tag, name, values):
    out = b''
    for k, v in enumerate(values):
        out += enc_attr(tag, name if k == 0 else '', v)
    return out


def answer(status, rid, groups):
    out = b'\x02\x00' + struct.pack('>HI', status, rid)
    out += b'\x01' + enc_attr(0x47, 'attributes-charset', 'utf-8') + enc_attr(0x48, 'attributes-natural-language', 'en')
    for tag, body in groups:
        out += bytes([tag]) + body
    return out + b'\x03'


PRINTERS = {
    '/ipp/print': {'make': 'OpenTOS Office Sim', 'formats': ['application/pdf', 'image/pwg-raster', 'image/urf'],
                   'res': [300, 600], 'color': True, 'duplex': True},
    '/ipp/urf': {'make': 'OpenTOS Air Sim', 'formats': ['image/urf', 'image/jpeg'],
                 'res': [300], 'color': True, 'duplex': False},
}


class Sim:
    def __init__(self, out):
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.jobs = 0
        self.lock = threading.Lock()
        self.servers = []
        self.log = []

    def note(self, s):
        with self.lock:
            self.log.append(s)
            with open(self.out / 'sim.log', 'a', encoding='utf-8') as f:
                f.write(s + '\n')

    def ipp(self, path, body):
        ver, op, rid, groups, doc = parse_ipp(body)
        p = PRINTERS.get(path)
        if not p:
            return 404, b''
        ops = {a[0]: a[2] for a in groups.get(1, [])}
        if ops.get('attributes-charset') != 'utf-8' or 'printer-uri' not in ops:
            return 200, answer(0x0400, rid, [])
        if op == 0x000B:                                # Get-Printer-Attributes
            body = (enc_attr(0x41, 'printer-make-and-model', p['make']) +
                    enc_multi(0x49, 'document-format-supported', p['formats']) +
                    enc_multi(0x32, 'printer-resolution-supported', p['res']) +
                    enc_multi(0x32, 'pwg-raster-document-resolution-supported', p['res']) +
                    enc_attr(0x22, 'color-supported', p['color']) +
                    enc_multi(0x44, 'sides-supported', ['one-sided'] + (['two-sided-long-edge', 'two-sided-short-edge']
                                                                        if p['duplex'] else [])) +
                    enc_multi(0x44, 'media-supported', ['iso_a4_210x297mm', 'na_letter_8.5x11in', 'iso_a5_148x210mm']) +
                    enc_attr(0x44, 'media-default', 'iso_a4_210x297mm') +
                    enc_attr(0x23, 'printer-state', 3) +
                    enc_multi(0x44, 'urf-supported', ['V1.4', 'W8', 'SRGB24', 'RS300', 'DM1']))
            self.note(f'IPP {path}: Get-Printer-Attributes')
            return 200, answer(0, rid, [(4, body)])
        if op == 0x0002:                                # Print-Job
            fmt = ops.get('document-format', '')
            if fmt not in p['formats']:
                self.note(f'IPP {path}: Print-Job refused: {fmt}')
                return 200, answer(0x040A, rid, [])     # client-error-document-format-not-supported
            with self.lock:
                self.jobs += 1
                n = self.jobs
            ext = {'application/pdf': 'pdf', 'image/pwg-raster': 'pwg', 'image/urf': 'urf'}.get(fmt, 'bin')
            (self.out / f'ipp-{n}.{ext}').write_bytes(doc)
            attrs = {a[0]: a[2] for g in groups.values() for a in g}
            attrs['path'] = path
            (self.out / f'ipp-{n}.txt').write_text(json.dumps(attrs, indent=1), encoding='utf-8')
            self.note(f'IPP {path}: Print-Job {n}: {fmt}, {len(doc)} bytes, {json.dumps(attrs)}')
            return 200, answer(0, rid, [(2, enc_attr(0x21, 'job-id', n) + enc_attr(0x23, 'job-state', 5))])
        if op == 0x0009:                                # Get-Job-Attributes: printed
            return 200, answer(0, rid, [(2, enc_attr(0x23, 'job-state', 9))])
        if op == 0x0004:                                # Validate-Job
            return 200, answer(0, rid, [])
        return 200, answer(0x0501, rid, [])             # server-error-operation-not-supported

    def start(self):
        sim = self

        class H(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def do_POST(self):
                n = int(self.headers.get('Content-Length', '0'))
                body = self.rfile.read(n)
                code, out = sim.ipp(self.path, body)
                self.send_response(code)
                self.send_header('Content-Type', 'application/ipp')
                self.send_header('Content-Length', str(len(out)))
                self.end_headers()
                self.wfile.write(out)

            def log_message(self, *a):
                pass

        hs = http.server.ThreadingHTTPServer(('127.0.0.1', IPP_PORT), H)
        self.servers.append(hs)
        threading.Thread(target=hs.serve_forever, daemon=True).start()
        # ipps://: a certificate of its own (openssl's), as a printer makes for itself
        openssl = shutil.which('openssl') or r'C:\Program Files\Git\usr\bin\openssl.exe'
        key, crt = self.out / 'sim-key.pem', self.out / 'sim-crt.pem'
        try:
            subprocess.run([openssl, 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1',
                            '-nodes', '-keyout', str(key), '-out', str(crt), '-days', '2', '-subj', '/CN=officesim.local'],
                           check=True, capture_output=True, timeout=60)
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.load_cert_chain(str(crt), str(key))
            ts = http.server.ThreadingHTTPServer(('127.0.0.1', IPPS_PORT), H)
            ts.socket = ctx.wrap_socket(ts.socket, server_side=True)
            self.servers.append(ts)
            threading.Thread(target=ts.serve_forever, daemon=True).start()
        except (OSError, subprocess.SubprocessError, ssl.SSLError) as e:
            self.note(f'no ipps: {e}')
        for port in RAW_PORTS:
            class R(socketserver.BaseRequestHandler):
                def handle(self, port=port):
                    data = b''
                    while True:
                        k = self.request.recv(65536)
                        if not k:
                            break
                        data += k
                    with sim.lock:
                        sim.jobs += 1
                        n = sim.jobs
                    (sim.out / f'raw-{port}-{n}.bin').write_bytes(data)
                    sim.note(f'raw {port}: {len(data)} bytes ({n})')
            rs = socketserver.ThreadingTCPServer(('127.0.0.1', port), R)
            rs.daemon_threads = True
            self.servers.append(rs)
            threading.Thread(target=rs.serve_forever, daemon=True).start()
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind(('127.0.0.1', MDNS_PORT))
        self.udp.settimeout(0.5)
        self.running = True
        threading.Thread(target=self.mdns, daemon=True).start()
        return self

    def stop(self):
        self.running = False
        for s in self.servers:
            s.shutdown()
            s.server_close()
        self.udp.close()

    # ---- DNS-SD ------------------------------------------------------------------------------

    def mdns(self):
        def name(n):
            return b''.join(bytes([len(p)]) + p for p in (x.encode() for x in n.split('.'))) + b'\0'

        def rr(n, t, data):
            return name(n) + struct.pack('>HHIH', t, 0x8001, 120, len(data)) + data

        def txt(items):
            return b''.join(bytes([len(i.encode())]) + i.encode() for i in items)

        a = socket.inet_aton(GUEST_HOST)
        recs = [
            rr('_ipp._tcp.local', 12, name('Office Sim._ipp._tcp.local')),
            rr('Office Sim._ipp._tcp.local', 33, struct.pack('>HHH', 0, 0, IPP_PORT) + name('officesim.local')),
            rr('Office Sim._ipp._tcp.local', 16, txt(['txtvers=1', 'rp=ipp/print', 'ty=OpenTOS Office Sim',
                                                       'pdl=application/pdf,image/pwg-raster,image/urf',
                                                       'Color=T', 'Duplex=T', 'URF=V1.4,W8,SRGB24,RS300'])),
            rr('officesim.local', 1, a),
            rr('_pdl-datastream._tcp.local', 12, name('Old Laser._pdl-datastream._tcp.local')),
            rr('Old Laser._pdl-datastream._tcp.local', 33, struct.pack('>HHH', 0, 0, RAW_PORTS[0]) + name('oldlaser.local')),
            rr('Old Laser._pdl-datastream._tcp.local', 16, txt(['txtvers=1', 'ty=OpenTOS Old Laser',
                                                                  'pdl=application/vnd.hp-PCL'])),
            rr('oldlaser.local', 1, a),
        ]
        while self.running:
            try:
                q, src = self.udp.recvfrom(2048)
            except (socket.timeout, OSError):
                continue
            if len(q) < 12:
                continue
            qd = struct.unpack('>H', q[4:6])[0]
            at = 12
            for _ in range(qd):                     # the questions, echoed (legacy unicast)
                while q[at]:
                    at += q[at] + 1
                at += 5
            head = q[0:2] + struct.pack('>HHHHH', 0x8400, qd, len(recs), 0, 0)
            self.udp.sendto(head + q[12:at] + b''.join(recs), src)
            self.note(f'mDNS: a query from {src}, {len(recs)} records')


def start(out):
    return Sim(out).start()


if __name__ == '__main__':
    s = start(sys.argv[1] if len(sys.argv) > 1 else 'ippsim-out')
    print('printers on 127.0.0.1: IPP 8631, raw 9100 and 9101, DNS-SD 15353; Ctrl+C to end')
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        s.stop()
