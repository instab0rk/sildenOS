"""Keyboards of any kind for the emulator, over QEMU's usb-redir (see btchip.py): how many parts they have, which of them types and in what way, how fast the plug is, and one that needs a while before it answers.
Board(vm, name, port, parts): parts is a list of BOOT (the simple report), OWN (keys in a way of its own, no simple one), MOUSE, BOTH (keys and movements in one part), VOLUME, MAKER (something only its maker knows).
asleep: so many questions are refused at first; shy: so many times it does not give its description. type_(s): letters as somebody would type them, on the first part that has keys. out(): pulled out"""
import pathlib, struct, time
from btchip import Chip
K8 = bytes([5,1,9,6,0xA1,1,5,7,0x19,0xE0,0x29,0xE7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,0x95,5,0x75,1,5,8,0x19,1,0x29,5,0x91,2,0x95,1,0x75,3,0x91,1,0x95,6,0x75,8,0x15,0,0x25,0x65,5,7,0x19,0,0x29,0x65,0x81,0,0xC0])
KN = lambda i: bytes([5,1,9,6,0xA1,1,0x85,i,5,7,0x19,0xE0,0x29,0xE7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x19,0,0x29,0x67,0x95,104,0x81,2,0xC0])      # a bit for each key
M3 = lambda i: bytes([5,1,9,2,0xA1,1] + ([0x85,i] if i else []) + [9,1,0xA1,0,5,9,0x19,1,0x29,3,0x15,0,0x25,1,0x95,3,0x75,1,0x81,2,0x95,1,0x75,5,0x81,1,5,1,9,0x30,9,0x31,9,0x38,0x15,0x81,0x25,0x7F,0x75,8,0x95,3,0x81,6,0xC0,0xC0])
VOL = bytes([5,0x0C,9,1,0xA1,1,0x15,0,0x26,0xFF,3,0x19,0,0x2A,0xFF,3,0x75,16,0x95,1,0x81,0,0xC0]); MK = bytes([6,0,0xFF,9,1,0xA1,1,0x15,0,0x26,0xFF,0,0x75,8,0x95,64,9,1,0x81,2,0xC0])
BOOT, OWN, MOUSE, BOTH, VOLUME, MAKER = (3,1,1,K8), (3,0,0,KN(4)), (3,1,2,M3(0)), (3,0,0,M3(1)+KN(2)), (3,0,0,VOL), (3,0,0,MK); COMBO = (3,1,1,KN(2)+M3(1))
U = {c: 4 + i for i, c in enumerate('abcdefghijklmnopqrstuvwxyz1234567890')} | {'\n': 0x28, ' ': 0x2C, '-': 0x2D, '.': 0x37, '/': 0x38}
class Board(Chip):
    n = 0
    def __init__(s, v, name, port, parts, speed=1, vid=0x1234, pid=None, asleep=0, bus='usb-bus.0', shy=0):
        Board.n += 1; s.v = v; s.name = name; s.kinds = parts; s.speed = speed; s.asleep = asleep; s.shy = shy; s.id = f'b{Board.n}'; s.asked = 0; s.proto = {}; s.leds = []; s.born = time.time()
        p = pathlib.Path(v.sock).parent/f'{s.id}.sock'; p.unlink(missing_ok=True); super().__init__(str(p), [], vid=vid, pid=pid or 0x5000 + Board.n); s.path = p; s.port = port
        r = v.cmd('chardev-add', id='c' + s.id, backend={'type': 'socket', 'data': {'addr': {'type': 'unix', 'data': {'path': str(p)}}, 'server': False}}); assert 'return' in r, r
        r = v.cmd('device_add', driver='usb-redir', id=s.id, bus=bus, chardev='c' + s.id, **({'port': port} if port else {})); assert 'return' in r, r
    def usb(s):
        ty = [255] * 32; mx = [0] * 32; ty[0] = ty[16] = 0; mx[0] = mx[16] = 8 if s.speed == 0 else 64
        for i in range(len(s.kinds)): ty[17 + i] = 3; mx[17 + i] = 8 if s.speed == 0 else 64
        return s.speed, ty, mx, (0, 0, 0)
    def flush(s): pass
    def send(s, i, *b):                                                   # nobody listens: then it is lost, as on a real one
        with s.lk:
            if 0x81 + i in getattr(s, 'listen', ()): Chip.out(s, 103, 0, struct.pack('<BBH', 0x81 + i, 0, len(b)), bytes(b))
    def keys(s, mod, *k, part=None):                                      # these are down now
        for i, (c, u, p, m) in enumerate(s.kinds):
            if (part is None and (m[:4] == K8[:4] and m[4] == 0xA1 or b'\x05\x07' in m)) or i == part: break
        m = s.kinds[i][3]
        if m is K8: s.send(i, mod, 0, *(list(k) + [0] * 6)[:6])
        elif s.kinds[i] is COMBO and s.proto.get(i) == 0: s.send(i, mod, 0, *(list(k) + [0] * 6)[:6])
        else: b = [0] * 13; [b.__setitem__(x >> 3, b[x >> 3] | 1 << (x & 7)) for x in k]; s.send(i, m[m.index(0x85, m.index(6)) + 1], mod, *b)
    def type_(s, t, gap=.05):
        for c in t: s.keys(2 if c.isupper() else 0, U[c.lower()]); time.sleep(gap); s.keys(0); time.sleep(gap)
    def pull(s): r = s.v.cmd('device_del', id=s.id); time.sleep(.3); s.v.cmd('chardev-remove', id='c' + s.id); return r
    def control(s, i, b):
        ep, req, rt, st, val, idx, ln = struct.unpack('<BBBBHHH', b[:10]); r = None; ok = 0; n = len(s.kinds); s.asked += 1
        if s.asked <= s.asleep: s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, 4, val, idx, 0)); return
        if rt == 0x80 and req == 6 and val >> 8 == 1: r = struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x200, 0, 0, 0, 8 if s.speed == 0 else 64, s.vid, s.pid, 0x100, 0, 1, 0, 1)
        elif rt == 0x80 and req == 6 and val >> 8 == 2:
            x = b''.join(bytes([9,4,j,0,1,c,u,p,0, 9,0x21,0x11,1,0,1,0x22,len(m) & 255,len(m) >> 8, 7,5,0x81 + j,3,8 if s.speed == 0 else 64,0,8 if s.speed < 2 else 4]) for j, (c,u,p,m) in enumerate(s.kinds)); r = struct.pack('<BBHBBBBB', 9, 2, 9 + len(x), n, 1, 0, 0xA0, 50) + x
        elif rt == 0x80 and req == 6 and val >> 8 == 3: t = s.name.encode('utf-16-le') if val & 255 else b'\x09\x04'; r = bytes([len(t) + 2, 3]) + t
        elif rt == 0x81 and req == 6 and val >> 8 == 0x22 and idx < n and s.shy: s.shy -= 1; ok = 4
        elif rt == 0x81 and req == 6 and val >> 8 == 0x22 and idx < n: r = s.kinds[idx][3]
        elif rt == 0x80 and req == 0: r = b'\1\0'
        elif rt == 0x21 and req == 11 and idx < n: s.proto[idx] = val
        elif rt == 0x21 and req == 9: s.leds.append(b[10:])
        elif rt == 0xA1 and req == 3 and idx < n: r = bytes([s.proto.get(idx, 1)])
        elif rt & 0x80: ok = 4
        r = (r or b'')[:ln]; s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, ok, val, idx, len(r) if rt & 0x80 else ln), r if rt & 0x80 else b'')
