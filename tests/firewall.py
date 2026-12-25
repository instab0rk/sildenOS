#!/usr/bin/env python3
"""The firewall seen from outside: this computer is SildenOS' only neighbour on a real (virtual) cable. It scans, pings and
tries to trick it, and records every packet that leaves it. Needs root (a tap interface, ports 53, 67 and 80)."""
import atexit, fcntl, http.server, re, struct, sys, threading
import vm; from vm import *
def ok(s): print('  ok  ', s, flush=True)
ME, IT, ip = '10.0.5.1', '10.0.5.15', socket.inet_aton
f = os.open('/dev/net/tun', os.O_RDWR); fcntl.ioctl(f, 0x400454ca, struct.pack('16sH22s', b'tap0', 0x1002, b'')); fcntl.ioctl(f, 0x400454cb, 1)
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); sa = lambda a: struct.pack('16sHH4s8s', b'tap0', 2, 0, ip(a), b'')
fcntl.ioctl(s, 0x8916, sa(ME)); fcntl.ioctl(s, 0x891c, sa('255.255.255.0')); fcntl.ioctl(s, 0x8914, struct.pack('16sH22s', b'tap0', 0x43, b'')); os.close(f)
d = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); d.setsockopt(1, 2, 1); d.setsockopt(1, 6, 1); d.setsockopt(1, 25, b'tap0'); d.bind(('0.0.0.0', 67)); last = [b'']
def answer(q, kind, addr, dns): r = bytearray(240); r[0:3] = b'\2\1\6'; r[4:8] = q[4:8]; r[16:20] = ip(addr); r[28:44] = q[28:44]; r[236:240] = b'\x63\x82\x53\x63'; return bytes(r + bytes([53, 1, kind, 54, 4]) + ip(ME) + bytes([51, 4, 0, 1, 0, 0, 1, 4]) + ip('255.255.255.0') + bytes([3, 4]) + ip(ME) + bytes([6, 4]) + ip(dns) + b'\xff')
def dhcp():
    while 1:
        q, _ = d.recvfrom(2000); last[0] = q; i = q.find(b'\x35\x01', 240); d.sendto(answer(q, 2 if q[i+2] == 1 else 5, IT, ME), ('255.255.255.255', 68))
def dns():
    n = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); n.bind((ME, 53))
    while 1:
        q, a = n.recvfrom(1500); i = q.index(0, 12) + 5; n.sendto(q[:2] + b'\x81\x80\0\1\0\1\0\0\0\0' + q[12:i] + b'\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4' + ip(ME), a)
hits = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s): hits.append((s.server.server_address[1], s.path)); b = b'<title>x</title><p>HELLO'; s.send_response(200); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
for p in (80, 8099): threading.Thread(target=http.server.ThreadingHTTPServer((ME, p), H).serve_forever, daemon=True).start()
raw = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(3)); raw.bind(('tap0', 0)); out = []; mac = [b'']
def sniff():
    while 1:
        b, a = raw.recvfrom(2000)
        if a[2] == 4: continue                                         # our own
        t = b[12:14].hex(); mac[0] = b[6:12]
        if t != '0800': out.append((t,)); continue
        out.append(({1: 'icmp', 6: 'tcp', 17: 'udp'}.get(b[23], b[23]), socket.inet_ntoa(b[30:34]), *(struct.unpack('>HH', b[34:38]) if b[23] in (6, 17) else (b[34], b[35]))))
for t in (dhcp, dns, sniff): threading.Thread(target=t, daemon=True).start()
def csum(b): x = sum(struct.unpack(f'>{len(b)//2}H', b)); x = (x & 65535) + (x >> 16); return ~(x + (x >> 16)) & 65535
def send(proto, src, body): h = struct.pack('>BBHHHBBH', 0x45, 0, 20 + len(body), 1, 0, 64, proto, 0) + ip(src) + ip(IT); h = h[:10] + struct.pack('>H', csum(h)) + h[12:]; raw.send(mac[0] + b'\2\0\0\0\0\x66' + b'\x08\0' + h + body)
def pinged(n=4):                                                         # how many of n pings SildenOS answers
    got = 0
    for i in range(n): b = b'\x08\0\0\0' + struct.pack('>HH', 7, i) + b'x' * 24; k = out.count(('icmp', ME, 0, 0)); send(1, ME, b[:2] + struct.pack('>H', csum(b)) + b[4:]); time.sleep(.4); got += out.count(('icmp', ME, 0, 0)) > k
    return got
def tcp(src, sp, dp, fl): b = struct.pack('>HHIIBBHHH', sp, dp, 1000, 0, 0x50, fl, 1024, 0, 0); c = csum(ip(src) + ip(IT) + struct.pack('>HH', 6, 20) + b); send(6, src, b[:16] + struct.pack('>H', c) + b[18:])
def udp(src, sp, dp, body): body += b'\0' * (len(body) & 1); send(17, src, struct.pack('>HHHH', sp, dp, 8 + len(body), 0) + body)
P = subprocess.Popen
def popen(a, *x, **k):
    if '--' in a: i = a.index('--') + 1; a = a[:i] + ['-netdev', 'tap,id=t0,ifname=tap0,script=no,downscript=no', '-device', 'virtio-net-pci,netdev=t0'] + a[i:]
    return P(a, *x, **k)
P([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL).wait(); vm.subprocess.Popen = popen
def start(): v = VM('usb', '--full', '--net', 'none'); atexit.register(v.p.kill); v.wait('READY', 120); v.wait('NET online ' + IT, 40); time.sleep(3); v.run('keymap us', '$ '); return v
def since(v): x = v.text()[v.mark:]; return x
v = start(); ok('gets an address')
v.run('get http://web.test/a', 'bytes'); v.wait('$ '); assert hits == [(80, '/a')], hits; ok('web page by name, port 80')
time.sleep(1); out.clear(); v.run(f'get http://{ME}:8099/no', 'the firewall blocks port 8099'); v.wait('$ '); time.sleep(2); assert not [o for o in out if o[0] == 'tcp'], out; ok('port 8099: refused with an explanation, and not one packet left')
v.run(f'ping {ME}', '4 of 4 answered', 20); v.wait('$ '); assert pinged() == 4; ok('ping, out and in')
time.sleep(1.5); out.clear()
for port in range(1, 65536):
    tcp(ME, 40000, port, 2)
    if port % 40 == 0: time.sleep(.012)
time.sleep(3); assert not [o for o in out if o[0] != '0806'], out[:5]; v.run('firewall', 'Blocked: '); time.sleep(1); n = int(re.findall(r'Blocked: (\d+) in', v.text())[-1]); assert n > 60000, n; v.wait('$ '); ok(f'a scan of all 65535 TCP ports: {n} arrived, none got any answer')
for fl in (0, 1, 0x10, 0x12, 0x29, 4, 0x3f, 3, 6): [tcp(ME, 443, p, fl) for p in (22, 80, 443, 33000)]
for p in (53, 68, 123, 137, 161, 1900, 5353, 20000, 33434): udp(ME, 5000, p, b'hello there'); udp(ME, 53, p, b'hello there')
send(1, ME, b'\5\1' + struct.pack('>H', csum(b'\5\1\0\0' + ip('10.0.5.66') + bytes(28))) + ip('10.0.5.66') + bytes(28)); send(47, ME, bytes(20)); tcp('127.0.0.1', 443, 80, 0x12); tcp(IT, 443, 80, 0x12)
time.sleep(2); assert not [o for o in out if o[0] != '0806'], out[:5]; ok('odd TCP packets, UDP, redirects and false senders: silence')
time.sleep(12); udp(ME, 67, 68, answer(last[0], 5, '10.0.5.77', '10.0.5.66')); time.sleep(1.5); v.run('net', 'traffic'); x = v.text(); x = x[x.rfind('address '):]; assert '10.0.5.77' not in x and '10.0.5.66' not in x and IT in x, x; v.wait('$ '); ok('an address (and name server) nobody asked for is not taken')
echo = b'\x08\0\0\0\0\1\0\1' + bytes(24); echo = echo[:2] + struct.pack('>H', csum(echo)) + echo[4:]; time.sleep(1.2); out.clear(); [send(1, ME, echo) for _ in range(300)]; time.sleep(2); n = len([o for o in out if o[0] == 'icmp']); assert 15 <= n <= 60, n; ok(f'a flood of 300 pings gets {n} answers')
v.run('get http://web.test/b', 'bytes'); v.wait('$ '); ok('packets with the router\'s address from another machine do not lead our traffic there')
for _ in range(20): raw.send(mac[0] + b'\2\0\0\0\0\x66' + bytes.fromhex('08060001080006040002') + b'\2\0\0\0\0\x66' + ip(ME) + mac[0] + ip(IT)); time.sleep(.02)
time.sleep(.5); v.run('get http://web.test/c', 'bytes'); v.wait('$ '); v.run('firewall', 'claims to be the router'); v.wait('$ '); ok('nor does somebody who claims to be the router (ARP)')
v.run('firewall', 'Blocked: '); time.sleep(1); x = v.text()[v.mark:]; assert 'tried to connect to us' in x or 'too many pings' in x, x; v.wait('$ '); v.shot('fw_status')
v.run('firewall allow tcp 8099', 'is open now'); v.wait('$ '); v.run(f'get http://{ME}:8099/yes', 'bytes'); v.wait('$ '); assert hits[-1] == (8099, '/yes'); v.run('firewall block icmp', 'is closed now'); v.wait('$ '); v.run(f'ping {ME}', 'the firewall blocks ping'); v.wait('$ ')
assert pinged(2) == 0; ok('opening a port and closing ping, both at once in effect')
v.run('firewall off', 'is off'); v.wait('$ '); time.sleep(1.2); v.shot('fw_off'); v.run('poweroff'); v.p.wait(30); v = start()
v.run(f'get http://{ME}:8099/again', 'bytes'); v.wait('$ '); assert pinged(1) == 0; v.run(f'get http://{ME}:8098/no', 'the firewall blocks'); v.wait('$ '); ok('after a restart: the list is kept, and the firewall is on again')
v.run('firewall reset', 'standard list'); v.wait('$ '); v.run(f'get http://{ME}:8099/x', 'the firewall blocks'); v.wait('$ '); ok('reset')
kinds = {o[0] for o in out}; assert kinds <= {'0806', 'icmp', 'tcp', 'udp'}, kinds; v.quit(); print('ALL PASSED')
