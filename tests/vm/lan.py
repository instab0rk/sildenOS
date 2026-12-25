"""A pretended home network for QEMU: frames over a UDP socket, everything in it answers from here. Its devices tell what they are over mDNS, UPnP, SNMP and web
pages, and the router has let in one port. Used by tests/vm/programs.py."""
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
    HOSTS = {GW: dict(mac='28:87:BA:11:22:33', ports=[53, 80, 5000], name='router.lan'), '192.168.1.20': dict(mac='00:0E:58:AA:00:20', ports=[1400], mdns=('_sonos._tcp', 'Stua'), ssdp=('urn:schemas-upnp-org:device:ZonePlayer:1', ':1400/xml/device_description.xml', 'Linux UPnP/1.0 Sonos/79.1-52020 (ZPS18)')), '192.168.1.21': dict(mac='30:05:5C:AA:00:21', ports=[80, 631, 9100], mdns=('_ipp._tcp', 'Brother HL-L2350'), txt=[b'txtvers=1', b'ty=Brother HL-L2350DW series', b'note=Kontor'], snmp=['Brother NC-8900h, Firmware Ver.1.31', 8640000, 'Kari', 'BRW30055CAA0021', 'Kontor']),
             '192.168.1.30': dict(mac='00:11:32:AA:00:30', ports=[22, 445, 5000], netbios='DISKSTATION'), '192.168.1.40': dict(mac='DE:AD:BE:EF:00:40', ports=[62078], name='iPhone-til-Kari.lan'), '192.168.1.66': dict(mac='44:19:B6:AA:00:66', ports=[23, 80, 554])}
    PAGES = {('192.168.1.66', 80): b'<html><head><title>Hikvision  &amp; login</title></head></html>', ('192.168.1.21', 80): b'<title>Brother HL-L2350DW</title>',
             ('192.168.1.20', 1400): b'<root><device><deviceType>urn:schemas-upnp-org:device:ZonePlayer:1</deviceType><friendlyName>192.168.1.20 - Sonos One - RINCON</friendlyName><manufacturer>Sonos, Inc.</manufacturer><modelNumber>S18</modelNumber><modelName>Sonos One</modelName><softwareVersion>79.1-52020</softwareVersion></device></root>',
             (GW, 5000): b'<root><device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><friendlyName>Archer</friendlyName><manufacturer>TP-Link</manufacturer><modelName>Archer AX55</modelName><presentationURL>http://192.168.1.1/</presentationURL><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>/ctl/IPConn</controlURL></service></serviceList></device></root>'}
    ASKED = {b'GetExternalIPAddress': b'<NewExternalIPAddress>81.166.1.2</NewExternalIPAddress>', b'GetStatusInfo': b'<NewConnectionStatus>Connected</NewConnectionStatus><NewUptime>93600</NewUptime>', b'<NewPortMappingIndex>0<': b'<NewExternalPort>25565</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>25565</NewInternalPort><NewInternalClient>192.168.1.30</NewInternalClient><NewPortMappingDescription>Minecraft</NewPortMappingDescription>'}
    HOPS = [GW, '10.20.0.1', '100.72.3.1', '193.156.90.1', '1.1.1.1']
    def __init__(s, port): s.asked = set(); s.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.s.bind(('127.0.0.1', port)); s.to = ('127.0.0.1', port + 1); s.args = ['-netdev', f'dgram,id=lan0,local.type=inet,local.host=127.0.0.1,local.port={port+1},remote.type=inet,remote.host=127.0.0.1,remote.port={port}', '-device', 'virtio-net-pci,netdev=lan0,mac=3C:9C:0F:12:34:56']; s.gone = set(); s.internet = True; s.log = []; s.half = {}; s.spoof = None; s.pc = b'\xff' * 6; threading.Thread(target=s.run, daemon=True).start()
    def mac_of(s, ip): return mac(s.spoof) if ip == s.GW and s.spoof else mac(s.HOSTS[ip]['mac'])
    def out(s, srcmac, src, proto, p, dst=None): d = ip4(dst or s.PC); h = struct.pack('>BBHHHBBH4s4s', 0x45, 0, 20 + len(p), 7, 0, 64, proto, 0, ip4(src), d); h = h[:10] + struct.pack('>H', csum(h)) + h[12:]; s.s.sendto((s.pc if dst is None else b'\xff' * 6) + srcmac + b'\x08\0' + h + p, s.to)
    def udp(s, sm, src, sp, dp, d, dst=None): u = struct.pack('>HHHH', sp, dp, 8 + len(d), 0) + d; c = csum(ip4(src) + ip4(dst or s.PC) + struct.pack('>HH', 17, len(u)) + u); s.out(sm, src, 17, u[:6] + struct.pack('>H', c or 0xffff) + u[8:], dst)
    def tcp(s, sm, src, p, flags, seq, ack, data=b''):                                          # a piece of a conversation back to the PC
        t = p[2:4] + p[:2] + struct.pack('>II', seq & 0xffffffff, ack & 0xffffffff) + bytes([0x50, flags]) + b'\x20\0\0\0\0\0' + data; c = csum(ip4(src) + ip4(s.PC) + struct.pack('>HH', 6, len(t)) + t); s.out(sm, src, 6, t[:16] + struct.pack('>H', c) + t[18:])
    def web(s, sm, dst, p):                                                                      # one page for one question, then the end
        off = (p[12] >> 4) * 4; q = p[off:]; k = (dst, p[2:4], p[:2]); seq, ack = struct.unpack('>II', p[4:12])
        if p[13] & 4: s.half.pop(k, None); return
        if p[13] & 1 and not q: s.tcp(sm, dst, p, 0x10, ack, seq + 1); return
        if not q: return
        r = s.half[k] = s.half.get(k, b'') + q; s.tcp(sm, dst, p, 0x10, ack, seq + len(q)); h, _, b = r.partition(b'\r\n\r\n')
        if not _ or (b'Content-Length: ' in h and len(b) < int(h.split(b'Content-Length: ')[1].split(b'\r\n')[0])): return
        s.half.pop(k); s.log.append(('web', dst, h.split(b'\r\n')[0].decode())); page = s.PAGES.get((dst, struct.unpack('>H', p[2:4])[0]), b''); st = b'200 OK'
        if h.startswith(b'POST'): page = next((v for a, v in s.ASKED.items() if a in r), b''); st = b'200 OK' if page and h.count(b'Content-Type') == 1 else b'500 No'
        elif not page: st = b'404 No'
        a = b'HTTP/1.1 ' + st + b'\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: ' + str(len(page)).encode() + b'\r\n\r\n' + page
        for i in range(0, len(a), 1200): s.tcp(sm, dst, p, 0x18, ack + i, seq + len(q), a[i:i+1200])
        s.tcp(sm, dst, p, 0x11, ack + len(a), seq + len(q))
    def snmp(s, q, v):                                                                           # answers the five things of "system", nothing about tables
        ber = lambda t, b: bytes([t]) + (bytes([len(b)]) if len(b) < 128 else bytes([130, len(b) >> 8, len(b) & 255])) + b; i = q.index(b'public') + 6
        if q[i] != 160: return None
        num = q[i+2:i+6]; val = [ber(67, struct.pack('>I', x)) if isinstance(x, int) else ber(4, x.encode()) for x in v]; ids = [1, 3, 4, 5, 6]
        return ber(48, b'\2\1\1' + ber(4, b'public') + ber(162, num + b'\2\1\0\2\1\0' + ber(48, b''.join(ber(48, ber(6, b'\x2b\6\1\2\1\1' + bytes([n, 0])) + x) for n, x in zip(ids, val)))))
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
                want = ips(f[38:42]); s.pc = f[6:12]; s.asked.add(want)
                if want in s.HOSTS and want not in s.gone: m = s.mac_of(want); s.s.sendto(f[6:12] + m + b'\x08\x06' + b'\0\1\x08\0\6\4\0\2' + m + ip4(want) + f[22:28] + f[28:32], s.to)
                continue
            if typ != b'\x08\0': s.log.append(('frame', typ.hex(), len(f))); continue
            ip = f[14:]; pr = ip[9]; ttl = ip[8]; src, dst = ips(ip[12:16]), ips(ip[16:20]); p = ip[20:struct.unpack('>H', ip[2:4])[0]]; gm = s.mac_of(s.GW); s.pc = f[6:12]
            if pr == 17 and p[2:4] == b'\0\x43':
                t = p[8+242]; r = b'\2\1\6\0' + p[12:16] + b'\0' * 8 + ip4(s.PC) + b'\0' * 8 + p[36:42] + b'\0' * 202 + b'\x63\x82\x53\x63' + bytes([53, 1, 2 if t == 1 else 5, 54, 4]) + ip4(s.GW) + b'\1\4\xff\xff\xff\0\3\4' + ip4(s.GW) + b'\6\4' + ip4(s.GW) + b'\x33\4\0\1\0\0\xff'; s.udp(gm, s.GW, 67, 68, r, '255.255.255.255'); continue
            if dst.startswith('224.') or dst.startswith('239.'):
                if p[2:4] == struct.pack('>H', 5353):
                    for h, d in s.HOSTS.items():
                        if 'mdns' in d and dname(d['mdns'][0] + '.local')[:-7] in p: ty, nm = d['mdns']; s.udp(mac(d['mac']), h, 5353, struct.unpack('>H', p[:2])[0], b'\0\0\x84\0\0\0\0\1\0\0\0' + (b'\1' if 'txt' in d else b'\0') + rr(ty + '.local', 12, bytes([len(nm)]) + nm.encode() + dname(ty + '.local')) + (bytes([len(nm)]) + nm.encode() + rr(ty + '.local', 16, b''.join(bytes([len(x)]) + x for x in d['txt'])) if 'txt' in d else b''))
                else:
                    for h, d in s.HOSTS.items():
                        if 'ssdp' in d: st, at, sv = d['ssdp']; s.udp(mac(d['mac']), h, 1900, struct.unpack('>H', p[:2])[0], f'HTTP/1.1 200 OK\r\nST: {st}\r\nLOCATION: http://{h}{at}\r\nSERVER: {sv}\r\n\r\n'.encode())
                    s.udp(gm, s.GW, 1900, struct.unpack('>H', p[:2])[0], b'HTTP/1.1 200 OK\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\nLOCATION: http://192.168.1.1:5000/x.xml\r\n\r\n')
                continue
            far = not dst.startswith('192.168.1.'); sm = gm if far else (s.mac_of(dst) if dst in s.HOSTS else gm)
            if (not far and (dst not in s.HOSTS or dst in s.gone)) or (far and not s.internet and ttl > 1): continue
            if far and ttl < len(s.HOPS): time.sleep(.002 * ttl); s.out(gm, s.HOPS[ttl-1], 1, (lambda b: b[:2] + struct.pack('>H', csum(b)) + b[4:])(b'\x0b\0\0\0\0\0\0\0' + ip[:28])); continue
            if pr == 1 and p[0] == 8: b = b'\0\0\0\0' + p[4:]; time.sleep(.008 if far else 0); s.out(sm, dst, 1, b[:2] + struct.pack('>H', csum(b)) + b[4:]); continue
            if pr == 17:
                sp, dp = struct.unpack('>HH', p[:4]); d = p[8:]
                if dp == 53 and dst in (s.GW, '1.1.1.1', '8.8.8.8'): s.udp(sm, dst, 53, sp, s.dns(d, dst))
                elif dp == 137 and 'netbios' in s.HOSTS.get(dst, {}): n = s.HOSTS[dst]['netbios']; s.udp(sm, dst, 137, sp, d[:2] + b'\x84\0\0\0\0\1\0\0\0\0' + d[12:46] + b'\0\x21\0\1\0\0\0\0\0\x41' + b'\2' + b'WORKGROUP      \0\x80\0' + n.ljust(15).encode() + b'\0\4\0' + b'\0' * 20)
                elif dp == 161 and 'snmp' in s.HOSTS.get(dst, {}): a = s.snmp(d, s.HOSTS[dst]['snmp']); a and s.udp(sm, dst, 161, sp, a)
                elif dp == 123: s.udp(sm, dst, 123, sp, b'\x24\2' + b'\0' * 38 + struct.pack('>I', int(time.time()) + 2208988800) + b'\0' * 4)
                continue
            if pr == 6 and not p[13] & 2: s.web(sm, dst, p); continue
            if pr == 6:
                dp = struct.unpack('>H', p[2:4])[0]; opn = dp in s.HOSTS.get(dst, {}).get('ports', []); seq = struct.unpack('>I', p[4:8])[0]; s.log.append(('syn', dst, dp))
                if dst == '192.168.1.40' and not opn: continue                                    # a phone says nothing
                t = p[2:4] + p[:2] + struct.pack('>II', 1000 if opn else 0, seq + 1) + bytes([0x50, 0x12 if opn else 0x14]) + b'\x20\0\0\0\0\0'; c = csum(ip4(dst) + ip4(s.PC) + struct.pack('>HH', 6, 20) + t); s.out(sm, dst, 6, t[:16] + struct.pack('>H', c) + t[18:])
