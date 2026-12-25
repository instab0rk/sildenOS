"""A pretended home network for QEMU: frames over a UDP socket, everything in it answers from here. Used by tests/vm/programs.py."""
import socket, struct, threading, time
mac = lambda s: bytes(int(x, 16) for x in s.split(':')); ip4 = lambda s: bytes(int(x) for x in s.split('.')); ips = lambda b: '.'.join(map(str, b))
def csum(b):
    b += b'\0' * (len(b) & 1); s = sum(struct.unpack(f'>{len(b)//2}H', b))
    while s >> 16: s = (s & 0xffff) + (s >> 16)
    return ~s & 0xffff
def dname(n): return b''.join(bytes([len(p.encode())]) + p.encode() for p in n.split('.') if p) + b'\0'
def rr(n, t, d, ttl=300): return dname(n) + struct.pack('>HHIH', t, 1, ttl, len(d)) + d
class Lan:
    PC = '192.168.1.50'; GW = '192.168.1.1'
    HOSTS = {GW: dict(mac='28:87:BA:11:22:33', ports=[53, 80], name='router.lan'), '192.168.1.20': dict(mac='00:0E:58:AA:00:20', ports=[1400], mdns=('_sonos._tcp', 'Stua')), '192.168.1.21': dict(mac='30:05:5C:AA:00:21', ports=[80, 631, 9100], mdns=('_ipp._tcp', 'Brother HL-L2350')),
             '192.168.1.30': dict(mac='00:11:32:AA:00:30', ports=[22, 445, 5000], netbios='DISKSTATION'), '192.168.1.40': dict(mac='DE:AD:BE:EF:00:40', ports=[62078], name='iPhone-til-Kari.lan'), '192.168.1.66': dict(mac='44:19:B6:AA:00:66', ports=[23, 80, 554])}
    HOPS = [GW, '10.20.0.1', '100.72.3.1', '193.156.90.1', '1.1.1.1']
    def __init__(s, port): s.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.s.bind(('127.0.0.1', port)); s.to = ('127.0.0.1', port + 1); s.args = ['-netdev', f'dgram,id=lan0,local.type=inet,local.host=127.0.0.1,local.port={port+1},remote.type=inet,remote.host=127.0.0.1,remote.port={port}', '-device', 'virtio-net-pci,netdev=lan0,mac=3C:9C:0F:12:34:56']; s.gone = set(); s.internet = True; s.log = []; s.spoof = None; s.pc = b'\xff' * 6; threading.Thread(target=s.run, daemon=True).start()
    def mac_of(s, ip): return mac(s.spoof) if ip == s.GW and s.spoof else mac(s.HOSTS[ip]['mac'])
    def out(s, srcmac, src, proto, p, dst=None): d = ip4(dst or s.PC); h = struct.pack('>BBHHHBBH4s4s', 0x45, 0, 20 + len(p), 7, 0, 64, proto, 0, ip4(src), d); h = h[:10] + struct.pack('>H', csum(h)) + h[12:]; s.s.sendto((s.pc if dst is None else b'\xff' * 6) + srcmac + b'\x08\0' + h + p, s.to)
    def udp(s, sm, src, sp, dp, d, dst=None): u = struct.pack('>HHHH', sp, dp, 8 + len(d), 0) + d; c = csum(ip4(src) + ip4(dst or s.PC) + struct.pack('>HH', 17, len(u)) + u); s.out(sm, src, 17, u[:6] + struct.pack('>H', c or 0xffff) + u[8:], dst)
    def dns(s, q, server):
        i = 12; parts = []
        while q[i]: parts.append(q[i+1:i+1+q[i]].decode()); i += 1 + q[i]
        n = '.'.join(parts); t = struct.unpack('>H', q[i+1:i+3])[0]; qs = q[12:i+5]; a = []; rc = 0; s.log.append((server, n, t))
        if t == 12 and n.endswith('in-addr.arpa'):
            ip = '.'.join(reversed(n.split('.')[:4])); nm = s.HOSTS.get(ip, {}).get('name') or {'193.156.90.1': 'core1.osl.example.net'}.get(ip); a = [rr(n, 12, dname(nm))] if nm else []; rc = 0 if nm else 3
        elif n == 'one.one.one.one' and t == 1: a = [rr(n, 1, ip4('1.1.1.1'))]
        elif n == 'example.com': a = {1: [rr(n, 1, ip4('93.184.215.14'))], 15: [rr(n, 15, b'\0\x0a' + dname('mail.example.com'))], 16: [rr(n, 16, b'\x0bv=spf1 -all')]}.get(t, [])
        elif n in ('router.lan', 'example.org'): a = [rr(n, 1, ip4('192.168.1.1'))]
        else: rc = 3
        return q[:2] + bytes([0x81, 0x80 | rc]) + struct.pack('>HHHH', 1, len(a), 0, 0) + qs + b''.join(a)
    def run(s):
        while True:
            f = s.s.recv(4000); typ = f[12:14]
            if typ == b'\x08\x06' and f[21] == 1:
                want = ips(f[38:42]); s.pc = f[6:12]
                if want in s.HOSTS and want not in s.gone: m = s.mac_of(want); s.s.sendto(f[6:12] + m + b'\x08\x06' + b'\0\1\x08\0\6\4\0\2' + m + ip4(want) + f[22:28] + f[28:32], s.to)
                continue
            if typ != b'\x08\0': s.log.append(('frame', typ.hex(), len(f))); continue
            ip = f[14:]; pr = ip[9]; ttl = ip[8]; src, dst = ips(ip[12:16]), ips(ip[16:20]); p = ip[20:struct.unpack('>H', ip[2:4])[0]]; gm = s.mac_of(s.GW); s.pc = f[6:12]
            if pr == 17 and p[2:4] == b'\0\x43':
                t = p[8+242]; r = b'\2\1\6\0' + p[12:16] + b'\0' * 8 + ip4(s.PC) + b'\0' * 8 + p[36:42] + b'\0' * 202 + b'\x63\x82\x53\x63' + bytes([53, 1, 2 if t == 1 else 5, 54, 4]) + ip4(s.GW) + b'\1\4\xff\xff\xff\0\3\4' + ip4(s.GW) + b'\6\4' + ip4(s.GW) + b'\x33\4\0\1\0\0\xff'; s.udp(gm, s.GW, 67, 68, r, '255.255.255.255'); continue
            if dst.startswith('224.') or dst.startswith('239.'):
                if p[2:4] == struct.pack('>H', 5353):
                    for h, d in s.HOSTS.items():
                        if 'mdns' in d and dname(d['mdns'][0] + '.local')[:-7] in p: ty, nm = d['mdns']; s.udp(mac(d['mac']), h, 5353, struct.unpack('>H', p[:2])[0], b'\0\0\x84\0\0\0\0\1\0\0\0\0' + rr(ty + '.local', 12, dname('x')[:0] + bytes([len(nm)]) + nm.encode() + dname(ty + '.local')))
                else: s.udp(gm, s.GW, 1900, struct.unpack('>H', p[:2])[0], b'HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nLOCATION: http://192.168.1.1:5000/x.xml\r\n\r\n')
                continue
            far = not dst.startswith('192.168.1.'); sm = gm if far else (s.mac_of(dst) if dst in s.HOSTS else gm)
            if (not far and (dst not in s.HOSTS or dst in s.gone)) or (far and not s.internet and ttl > 1): continue
            if far and ttl < len(s.HOPS): time.sleep(.002 * ttl); s.out(gm, s.HOPS[ttl-1], 1, (lambda b: b[:2] + struct.pack('>H', csum(b)) + b[4:])(b'\x0b\0\0\0\0\0\0\0' + ip[:28])); continue
            if pr == 1 and p[0] == 8: b = b'\0\0\0\0' + p[4:]; time.sleep(.008 if far else 0); s.out(sm, dst, 1, b[:2] + struct.pack('>H', csum(b)) + b[4:]); continue
            if pr == 17:
                sp, dp = struct.unpack('>HH', p[:4]); d = p[8:]
                if dp == 53 and dst in (s.GW, '1.1.1.1', '8.8.8.8'): s.udp(sm, dst, 53, sp, s.dns(d, dst))
                elif dp == 137 and 'netbios' in s.HOSTS.get(dst, {}): n = s.HOSTS[dst]['netbios']; s.udp(sm, dst, 137, sp, d[:2] + b'\x84\0\0\0\0\1\0\0\0\0' + d[12:46] + b'\0\x21\0\1\0\0\0\0\0\x41' + b'\2' + b'WORKGROUP      \0\x80\0' + n.ljust(15).encode() + b'\0\4\0' + b'\0' * 20)
                elif dp == 123: s.udp(sm, dst, 123, sp, b'\x24\2' + b'\0' * 38 + struct.pack('>I', int(time.time()) + 2208988800) + b'\0' * 4)
                continue
            if pr == 6 and p[13] & 2:
                dp = struct.unpack('>H', p[2:4])[0]; opn = dp in s.HOSTS.get(dst, {}).get('ports', []); seq = struct.unpack('>I', p[4:8])[0]; s.log.append(('syn', dst, dp))
                if dst == '192.168.1.40' and not opn: continue                                    # a phone says nothing
                t = p[2:4] + p[:2] + struct.pack('>II', 1000 if opn else 0, seq + 1) + bytes([0x50, 0x12 if opn else 0x14]) + b'\x20\0\0\0\0\0'; c = csum(ip4(dst) + ip4(s.PC) + struct.pack('>HH', 6, 20) + t); s.out(sm, dst, 6, t[:16] + struct.pack('>H', c) + t[18:])
