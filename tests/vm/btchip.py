"""A Bluetooth chip for the emulator, as MediaTek's MT7921 looks on USB, with a few devices around it: spoken to over QEMU's usb-redir (usbredir protocol 0.6).
What it does is written from the standard and with another library for the sums, so it does not repeat what src/kernel/ has wrong."""
import math, os, queue, random, socket, struct, subprocess, threading, time
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.cmac import CMAC
from cryptography.hazmat.primitives.asymmetric import ec
def E(k, d): c = Cipher(algorithms.AES(k[::-1]), modes.ECB()).encryptor(); return c.update(d[::-1])[::-1]
def cmac(k, m): c = CMAC(algorithms.AES(k)); c.update(m); return c.finalize()
xor = lambda a, b: bytes(x ^ y for x, y in zip(a, b)); W = lambda *a: struct.pack('<%dH' % len(a), *a)
KEYS = bytes.fromhex('05010906a101850105071900' '2aff0019e029e71500250175019508810295017508810195067508150026ff0005071900' '2aff008100' '05081901290595057501910295017503' '9101c0' '050c0901a1018502150026ff0319002aff03751095018100c0'.replace(' ', '')) if 0 else \
    bytes([5,1,9,6,0xA1,1,0x85,1,5,7,0x19,0xE0,0x29,0xE7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,0x95,6,0x75,8,0x15,0,0x26,0xFF,0,5,7,0x19,0,0x2A,0xFF,0,0x81,0,5,8,0x19,1,0x29,5,0x95,5,0x75,1,0x91,2,0x95,1,0x75,3,0x91,1,0xC0,5,0x0C,9,1,0xA1,1,0x85,2,0x15,0,0x26,0xFF,3,0x19,0,0x2A,0xFF,3,0x75,16,0x95,1,0x81,0,0xC0])
MOUSE = bytes([5,1,9,2,0xA1,1,0x85,3,9,1,0xA1,0,5,9,0x19,1,0x29,5,0x15,0,0x25,1,0x95,5,0x75,1,0x81,2,0x95,1,0x75,3,0x81,1,5,1,9,0x30,9,0x31,0x16,1,0xF8,0x26,0xFF,7,0x75,12,0x95,2,0x81,6,9,0x38,0x15,0x81,0x25,0x7F,0x75,8,0x95,1,0x81,6,0xC0,0xC0])
class Dev:
    """le: Low Energy. io: what it has for pairing (2: keys to type on, 3: nothing). sc: the newer pairing"""
    def __init__(s, name, addr, le, keys, sc=0, rpa=0, mtu=185, old=0): s.name = name; s.addr = bytes.fromhex(addr)[::-1]; s.le = le; s.keys = keys; s.io = 2 if keys else 3; s.sc = sc; s.map = KEYS if keys else MOUSE; s.seen = True; s.ltk = None; s.key = None; s.h = None; s.enc = False; s.irk = os.urandom(16) if rpa else None; s.air = s.addr; s.wrong = False; s.old = old; s.typed = None; s.cccd = {}; s.leds = None; s.log = []; s.ch = {}; s.buf = b''; s.mtu = 23; s.mymtu = mtu
    def hide(s):                                                      # another address for each appearance, as phones have
        if s.irk: r = os.urandom(2) + bytes([0x40 | os.urandom(1)[0] & 0x3F]); s.air = E(s.irk, r + bytes(13))[:3] + r
class Chip:
    def __init__(s, path, devs, loaded=False, vid=0x0E8D, pid=0x7961, acl=1021, leacl=251):
        s.devs = devs; s.vid = vid; s.pid = pid; s.me = bytes.fromhex('0c0b0a030201'); s.wmt = b''; s.fw = loaded; s.on = loaded or vid != 0x0E8D; s.sent = 0; s.sect = 0; s.errors = []; s.scan = 0; s.acl = acl; s.leacl = leacl; s.lk = threading.RLock(); s.q = {0x81: queue.Queue(), 0x82: queue.Queue()}; s.want = {}; s.conf = 0; s.parts = {}; s.ops = []; s.commands = 0; s.busy = {}; s.nak = 0; s.held = []; s.lazy = 0; s.ready = 0; s.deaf = False; s.tardy = s.bulks = 0; s.behind = {}; s.forget = False; s.alt = 0; s.six = True; s.sco = None; s.isoin = s.isoout = False; s.air = b''; s.lose = 0; s.dry = False; s.why_not = 0; s.links = []; s.oseq = 0; s.opart = b''; s.speaks = None
        s.srv = socket.socket(socket.AF_UNIX); s.srv.bind(path); s.srv.listen(1); threading.Thread(target=s.serve, daemon=True).start()
    def err(s, t): s.errors.append(t); print('  chip:', t, flush=True)
    # ---- usbredir ----
    def out(s, typ, id, body, data=b''):
        with s.lk: s.c.sendall(struct.pack('<IIQ' if s.w64 else '<III', typ, len(body) + len(data), id) + body + data)
    def rd(s, n):
        b = b''
        while len(b) < n:
            k = s.c.recv(n - len(b))
            if not k: raise EOFError
            b += k
        return b
    def serve(s):
        while True:
            s.c, _ = s.srv.accept(); s.w64 = 0; s.q = {0x81: queue.Queue(), 0x82: queue.Queue()}; s.listen = set(); s.pend = {}; s.rest = b''
            try: s.talk()
            except (EOFError, OSError): pass
    def usb(s):                                                       # its speed, the kinds of its ends and how much they take at once (0 to 15 out, 16 to 31 in), its class
        ty = [255] * 32; mx = [0] * 32; ty[0] = ty[16] = 0; ty[17] = 3; ty[2] = ty[18] = 2; mx[0] = mx[16] = 64; mx[17] = 16; mx[2] = mx[18] = 64; ty[3] = ty[19] = 1 if s.alt else 255; mx[3] = mx[19] = s.MAX[s.alt]; return 1, ty, mx, (0xE0, 1, 1)
    MAX = [0, 9, 17, 25, 33, 49, 63]                                  # the settings of interface 1: how much of a voice each takes per millisecond
    def ends(s):
        fast, ty, mx, cl = s.usb(); iv = [0] * 32; inf = [0] * 32; iv[17] = iv[3] = iv[19] = 1; inf[3] = inf[19] = 1; two = 2 if len(s.MAX) > 1 else 1
        s.out(4, 0, struct.pack('<I32B32B32B32B', two, *(list(range(two)) + [0] * (32 - two)), *([cl[0]] * two + [0] * (32 - two)), *([cl[1]] * two + [0] * (32 - two)), *([cl[2]] * two + [0] * (32 - two)))); s.out(5, 0, bytes(ty) + bytes(iv) + bytes(inf) + struct.pack('<32H', *mx)); return fast, cl
    def talk(s):
        caps = 1 << 1 | 1 << 4 | 1 << 5 | 1 << 6                               # device version, packet sizes, 64 bits ids, 32 bits lengths
        s.out(0, 0, b'paper chip'.ljust(64, b'\0') + struct.pack('<I', caps))
        t, l, i = struct.unpack('<III', s.rd(12)); theirs = struct.unpack('<I', s.rd(l)[64:68])[0]; s.w64 = theirs >> 5 & 1
        s.alt = 0; s.isoin = s.isoout = False; fast, cl = s.ends(); s.out(1, 0, struct.pack('<BBBBHHH', fast, *cl, s.vid, s.pid, 0x100))
        while True:
            t, l = struct.unpack('<II', s.rd(8)); i = struct.unpack('<Q' if s.w64 else '<I', s.rd(8 if s.w64 else 4))[0]; b = s.rd(l)
            if t == 3:
                s.conf = 0; s.pend = {}; s.alt = 0; s.isoin = s.isoout = False
                if s.forget: s.fw = s.on = s.forget = False; s.sent = 0      # as after the power was off
            elif t == 6: s.conf = b[0]; s.out(8, i, bytes([0, b[0]]))
            elif t == 7: s.out(8, i, bytes([0, s.conf]))
            elif t == 9:
                if b[0] == 1: s.alt = b[1]; s.isoin = s.isoout = False; s.opart = b''; s.ends()
                s.out(11, i, bytes([0, b[0], b[1]]))
            elif t == 10: s.out(11, i, bytes([0, b[0], s.alt if b[0] else 0]))
            elif t == 12: s.stream(b[0], True); s.out(14, i, bytes([0, b[0]]))      # voices: something every millisecond, both ways
            elif t == 13: s.stream(b[0], False); s.out(14, i, bytes([0, b[0]]))
            elif t == 102: s.voice(b[4:])
            elif t == 15:                                             # events, as long as QEMU listens
                s.listen.add(b[0]); s.out(17, i, bytes([0, b[0]])); s.flush()
            elif t == 16: s.listen.discard(b[0]); s.out(17, i, bytes([0, b[0]]))
            elif t == 21:                                             # not wanted any more. That is answered too: QEMU takes the place in the ring for a number, and it comes again
                with s.lk:
                    s.behind.pop(i, 0) and s.out(101, i, struct.pack('<BBHIH', 2, 1, 0, 0, 0))
                    for e, l in s.pend.items(): [s.out(101, i, struct.pack('<BBHIH', e, 1, 0, 0, 0)) for x in l if x[0] == i]
                    [s.out(100, i, x[1][:3] + b'\1' + x[1][4:8] + b'\0\0') for x in s.held if x[0] == i]; s.pend = {e: [x for x in l if x[0] != i] for e, l in s.pend.items()}; s.held = [x for x in s.held if x[0] != i]
            elif t == 100: s.patient(i, b)
            elif t == 101: s.bulk(i, b)
    def flush(s):
        with s.lk:
            while 0x81 in s.listen and not s.q[0x81].empty(): s.out(103, 0, struct.pack('<BBH', 0x81, 0, len(d := s.q[0x81].get())), d)
            while s.pend.get(0x82) and (s.rest or not s.q[0x82].empty()): i, n = s.pend[0x82].pop(0); d = s.rest or s.q[0x82].get(); s.rest = d[n:]; d = d[:n]; s.out(101, i, struct.pack('<BBHIH', 0x82, 0, len(d) & 0xffff, 0, len(d) >> 16), d)
    def patient(s, i, b):                                             # busy: {bytes of the program that are there: seconds of silence}, for a chip that does not answer at all for a while. The PC may give up meanwhile
        for at in [k for k in s.busy if s.sent >= k]: s.nak = time.time() + s.busy.pop(at); s.later(s.nak - time.time() + .01, s.awake)
        with s.lk:
            if time.time() < s.nak: s.held.append((i, b)); return
        s.control(i, b)
    def awake(s):
        with s.lk: h, s.held = s.held, []
        for i, b in h: s.control(i, b)
    def control(s, i, b):
        ep, req, rt, st, val, idx, ln = struct.unpack('<BBBBHHH', b[:10]); d = b[10:]; r = None
        if rt == 0x80 and req == 6:
            if val >> 8 == 1: r = struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x200, 0xE0, 1, 1, 64, s.vid, s.pid, 0x100, 0, 0, 0, 1)
            elif val >> 8 == 2: x = bytes([9, 4, 0, 0, 3, 0xE0, 1, 1, 0, 7, 5, 0x81, 3, 16, 0, 1, 7, 5, 2, 2, 64, 0, 0, 7, 5, 0x82, 2, 64, 0, 0, 9, 4, 1, 0, 0, 0xE0, 1, 1, 0]); x += b''.join(bytes([9, 4, 1, a, 2, 0xE0, 1, 1, 0, 7, 5, 3, 1, m, 0, 1, 7, 5, 0x83, 1, m, 0, 1]) for a, m in enumerate(s.MAX) if a and (a < 6 or s.six)); r = struct.pack('<BBHBBBBB', 9, 2, 9 + len(x), 2, 1, 0, 0xE0, 50) + x
        elif rt == 0x80 and req == 0: r = b'\1\0'
        elif rt == 0x20: s.command(d); r = b''
        elif rt == 0xC0 and req == 0x63: r = struct.pack('<I', {0x70010200: 0x7961, 0x80021004: 1, 0x70010020: 0, 0x80000008: 0}.get(val << 16 | idx, 0))
        elif rt == 0xC0 and req == 1 and val == 48: r, s.wmt = (s.wmt, b'') if time.time() >= s.ready else (b'', s.wmt)
        elif rt == 0x5E and req == 2: r = b''
        elif rt in (0, 1, 2): r = b''
        if s.vid != 0x0E8D and rt in (0xC0, 0x5E): r = None
        if r is None: s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, 4, val, idx, 0)); return
        r = r[:ln]; s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, 0, val, idx, len(r) if rt & 0x80 else ln), r if rt & 0x80 else b'')
    def bulk(s, i, b):
        ep, st, ln, stream, hi = struct.unpack('<BBHIH', b[:10])
        if ep & 0x80:
            with s.lk: s.pend.setdefault(ep, []).append((i, ln))
            s.flush(); return
        s.bulks += 1; r = (101, i, struct.pack('<BBHIH', ep, 0, ln, stream, hi)); (s.behind.update({i: r}), s.later(.07, lambda: s.behind.pop(i, 0) and s.out(*r))) if s.tardy and s.bulks % s.tardy == 0 else s.out(*r); s.data(b[10:])      # tardy: every so many packets it takes one, but says so only after 70 ms
    # ---- the loader ----
    def loader(s, d):
        dirn, op, l, flag = struct.unpack('<BBHB', d[:5]); d = d[5:]; ans = 0
        if dirn != 1 or l != len(d) + 1: s.err('bad loader command')
        if op == 1:
            if flag == 0:
                if len(d) != 53 or d[0]: s.err('bad description of a part')
                s.sect = struct.unpack('<I', d[5:9])[0]; s.got = 0; ans = 2 if s.fw else 0
            else: s.got += len(d); s.sent += len(d); s.wrongpart = (flag == 3) != (s.got == s.sect) or (flag == 1) != (s.got == len(d)); ans = 0; (s.err('parts of the program out of order') if s.wrongpart else None)
        elif op == 6: s.on = True; ans = 0
        s.wmt = bytes([0xE4, 7, 2, op, 3, 0, ans, 0, 0]); s.ready = time.time() + s.lazy
    # ---- HCI ----
    def ev(s, code, d):
        d = bytes([code, len(d)]) + d
        for k in range(0, len(d), 16): s.q[0x81].put(d[k:k + 16])
        s.flush()
    def done(s, op, d=b'\0'): s.ev(0x0E, b'\1' + W(op) + d)
    def status(s, op, st=0): s.ev(0x0F, bytes([st, 1]) + W(op))
    def le(s, sub, d): s.ev(0x3E, bytes([sub]) + d)
    def at(s, a, le): return next((d for d in s.devs if d.le == le and (d.air == a or d.addr == a)), None)
    def byh(s, h): return next((d for d in s.devs if d.h == h), None)
    def later(s, t, f): threading.Timer(t, f).start()
    def command(s, b):
        op, n = struct.unpack('<HB', b[:3]); p = b[3:]; s.commands += 1; s.ops.append(op)
        if n != len(p): s.err('command %04x has the wrong length' % op)
        if op == 0xFC6F: s.loader(p); return
        if not s.on: s.err('command %04x before the program is there' % op); return
        if op == 0x1009: s.done(op, b'\0' + s.me)
        elif op == 0x0C03:
            for d in s.devs: d.h = None
            s.scan = 0; s.done(op)
        elif op == 0x1005: s.done(op, b'\0' + struct.pack('<HBHH', s.acl, 64, 8, 8))
        elif op == 0x2002: s.done(op, b'\0' + struct.pack('<HB', s.leacl, 4))
        elif op == 0x200B: s.active = p[0]; s.done(op)
        elif op == 0x200C: s.scan = p[0]; s.done(op); s.later(.05, s.advertise)
        elif op == 0x0401:
            s.status(op)
            def found():
                for d in s.devs:
                    if not d.le and d.seen: e = bytes([len(d.name) + 1, 9]) + d.name.encode() if not d.old else b''; s.ev(0x2F, b'\1' + d.addr + b'\1\0' + (b'\x18\4\x24' if d.snd else bytes([0x40 if d.keys else 0x80, 0x25, 0])) + W(0x1234) + b'\xC8' + e.ljust(240, b'\0'))
            s.later(.3, found)
        elif op == 0x0402: s.done(op)
        elif op == 0x0419: d = s.at(p[:6], 0); s.status(op); s.ev(7, b'\0' + p[:6] + d.name.encode().ljust(248, b'\0'))
        elif op == 0x0405:
            d = s.at(p[:6], 0); s.status(op); ok = d and d.seen
            if ok: d.reset(0x20 + s.devs.index(d))
            s.later(.1, lambda: s.ev(3, (b'\0' + W(d.h) if ok else b'\4\0\0') + p[:6] + b'\1\0'))
        elif op == 0x0409:
            d = s.at(p[:6], 0); s.status(op); d.reset(0x20 + s.devs.index(d)); s.ev(3, b'\0' + W(d.h) + p[:6] + b'\1\0'); d.came = True
            s.lcap(d, 1, bytes([2, 1]) + W(4, 0x11, 0x70)) if d.early else None
        elif op == 0x040A: s.status(op); s.at(p[:6], 0).turned = p[6]
        elif op == 0x0406 and s.sco and struct.unpack('<H', p[:2])[0] == s.sco: s.status(op); s.unlink(0x16)
        elif op == 0x0428: s.link(op, p)
        elif op == 0x0406: s.status(op); d = s.byh(struct.unpack('<H', p[:2])[0]); s.cut(d, 0x16) if d else None
        elif op == 0x0411: d = s.byh(struct.unpack('<H', p[:2])[0]); s.status(op, 0 if d else 2); s.ev(0x17, d.addr) if d else s.err('asks one that is gone')
        elif op == 0x040B:
            d = s.at(p[:6], 0); s.done(op, b'\0' + p[:6]); good = d.key == p[6:22]; d.authed = good; s.ev(6, bytes([0 if good else 6]) + W(d.h))
        elif op == 0x040C:
            d = s.at(p[:6], 0); s.done(op, b'\0' + p[:6]); s.ev(0x16, d.addr) if d.old else s.ev(0x31, d.addr)
        elif op == 0x042B:
            d = s.at(p[:6], 0); s.done(op, b'\0' + p[:6]); s.ev(0x32, d.addr + bytes([d.io, 0, 4 | d.keys])); d.pass_ = 104729
            if d.keys and p[8] & 1: s.ev(0x3B, d.addr + struct.pack('<I', d.pass_)); d.wait = lambda t: s.paired(d, t == d.pass_)
            else: s.ev(0x33, d.addr + struct.pack('<I', 5))
        elif op == 0x042C: d = s.at(p[:6], 0); s.done(op, b'\0' + p[:6]); s.paired(d, True)
        elif op == 0x040D: d = s.at(p[:6], 0); s.done(op, b'\0' + p[:6]); d.pin = p[7:7 + p[6]].decode(); (setattr(d, 'wait', lambda t: s.paired(d, t == int(d.pin))) if d.keys else s.paired(d, d.pin == '0000'))
        elif op == 0x0413: s.status(op); d = s.byh(struct.unpack('<H', p[:2])[0]); d.enc = d.authed; s.ev(8, bytes([0 if d.enc else 6]) + W(d.h) + b'\1'); d.leads and d.enc and threading.Thread(target=d.lead, args=(s,), daemon=True).start()
        elif op == 0x200D:
            t, a = p[5], p[6:12]; s.status(op); d = s.at(a, 1)
            if s.scan: s.err('connecting while scanning')
            if not d or not d.seen: s.waiting = True; return
            if d.h is not None: s.err('connected already')
            d.reset(0x40 + s.devs.index(d)); d.air_used = d.air; s.later(.05, lambda: s.le(1, b'\0' + W(d.h) + b'\0' + bytes([d.kind()]) + d.air + W(12, 0, 400) + b'\0'))
        elif op == 0x200E: s.done(op); s.le(1, b'\2' + bytes(17))
        elif op == 0x2013: s.status(op); d = s.byh(struct.unpack('<H', p[:2])[0]); s.le(3, b'\0' + W(d.h) + p[4:10])
        elif op == 0x2019:
            h, r, e, k = struct.unpack('<H8sH16s', p); d = s.byh(h); s.status(op)
            if d.stk: good = k == d.stk and not e
            else: good = d.ltk and k == d.ltk and (d.sc or (r == d.rnd and e == d.ediv))
            if d.wrong: good = False
            d.enc = bool(good); s.ev(8, bytes([0 if good else 6]) + W(h) + bytes([1 if good else 0]))
            if good and d.stk: s.give_keys(d)
        else: s.done(op, b'\0' + bytes(8))
    def paired(s, d, good):
        d.authed = good
        if good: d.key = os.urandom(16); s.ev(0x36, b'\0' + d.addr); s.ev(0x18, d.addr + d.key + b'\5')
        s.ev(6, bytes([0 if good else 5]) + W(d.h))
    def advertise(s):
        while s.scan:
            for d in s.devs:
                if d.le and d.seen and d.h is None: a = b'\2\1\5\3\3\x12\x18\3\x19' + W(0x3C1 if d.keys else 0x3C2); a += bytes([len(d.name) + 1, 9]) + d.name.encode(); s.le(2, b'\1\0' + bytes([d.kind()]) + d.air + bytes([len(a)]) + a + b'\xC0')
            time.sleep(.15)
    def cut(s, d, why): h = d.h; s.sco and d is s.speaks and s.unlink(why); d.h = None; d.enc = False; d.stk = None; s.ev(5, b'\0' + W(h) + bytes([why]))
    # ---- a link for voices: SCO and eSCO, over the isochronous pipes. What is in the air is 60 bytes every 7.5 ms (mSBC), or samples of 16 bits at 8 kHz ----
    def link(s, op, p):
        h, tx, rx, late, voice, again, typ = struct.unpack('<HIIHHBH', p); d = s.byh(h); wide = voice & 3 == 3; s.status(op); s.links.append((wide, typ, late, again))
        if tx != 8000 or rx != 8000 or voice not in (0x60, 0x63): s.err('a strange link: ' + p.hex())
        bad = s.why_not(wide, typ) if callable(s.why_not) else s.why_not
        if wide != (d.codec == 2): s.err('a link for another codec than was agreed on')
        if bad: s.later(.05, lambda: s.ev(0x2C, bytes([bad, 0, 0]) + d.addr + bytes(8))); return
        s.speaks = d; s.wide = wide; s.sco = 0x81; s.air = b''; s.heard_ = b''; s.oseq = 0; s.t0 = None; s.count = [0] * 6; s.later(.1, lambda: s.ev(0x2C, b'\0' + W(s.sco) + d.addr + b'\2\x0c\2' + W(60, 60) + b'\3'))
    def unlink(s, why): h, s.sco = s.sco, None; s.ev(5, b'\0' + W(h) + bytes([why]))
    def stream(s, ep, on):
        if ep & 0x80:
            s.isoin = on
            if on: threading.Thread(target=s.speak, args=(s.alt,), daemon=True).start()
        else: s.isoout = on
    def speak(s, alt):                                                # in: a packet for each millisecond. The rate is that of a clock of its own, a little faster or slower than the PC's
        t = time.time(); n = 0; part = b''; most = s.MAX[alt]; size = 60 if alt == 6 else 48 if alt == 2 else 24; due = 0.
        while s.isoin and s.alt == alt:
            n += 1; due += 16 if alt == 2 else 8; now = time.time()
            if t + n * .001 > now + .002: time.sleep(t + n * .001 - now)
            if s.sco and not part and due >= size and not s.dry:
                due -= size; x, bad = s.speaks.says(s, size); s.count[0] += 1; part = struct.pack('<HB', s.sco | bad << 12, size) + x
            x, part = part[:most], part[most:]
            try: s.out(102, 0, struct.pack('<BBH', 0x83, 0, len(x)), x)
            except OSError: return
    def voice(s, x):                                                  # out: put together again
        s.count = getattr(s, 'count', [0] * 6); s.count[2] += 1
        if not x: s.count[3] += 1; return
        s.opart += x
        while len(s.opart) >= 3:
            h, n = struct.unpack('<HB', s.opart[:3])
            if s.sco and (h != s.sco or n not in (24, 48, 60)): s.err('voices out of step: ' + s.opart[:8].hex()); s.opart = b''; return
            if len(s.opart) < 3 + n: return
            s.count[4] += 1; s.heard_ += s.opart[3:3 + n] if s.sco else b''; s.opart = s.opart[3 + n:]
    # ---- what the devices say ----
    def lcap(s, d, cid, m):
        m = W(len(m), cid) + m; most = s.leacl if d.le else s.acl; h = d.h
        for k in range(0, len(m), most): c = m[k:k + most]; s.q[0x82].put(W(h | (0x1000 if k else 0x2000), len(c)) + c)
        s.flush()
    def data(s, b):
        h, n = struct.unpack('<HH', b[:4]); d = s.byh(h & 0xfff); m = b[4:]
        if n != len(m) or n > (s.leacl if d and d.le else s.acl): s.err('a packet has the wrong length')
        if not d: return
        s.ev(0x13, b'\1' + W(h & 0xfff, 1)); d.buf = m if h >> 12 & 3 != 1 else d.buf + m; l, cid = struct.unpack('<HH', d.buf[:4])
        if len(d.buf) < l + 4: return
        m = d.buf[4:]; (s.smp if cid == 6 else s.att if cid == 4 else s.sig if cid == 1 else s.chan)(d, *((m,) if cid in (1, 4, 6) else (cid, m)))
    def smp(s, d, m):
        say = lambda x: s.lcap(d, 6, x); c = m[0]; ia, ra = s.me, d.air_used; A = ia + b'\0'; B = ra + bytes([d.kind()])
        if c == 1: time.sleep(d.slow); d.preq = m; d.pres = bytes([2, d.io, 0, 1 | (4 if d.keys else 0) | (8 if d.sc else 0), 16, 0, 3 if d.irk or not d.sc else 1]); d.step = 0; d.pin_ = threading.Event(); d.typed = None; say(d.pres); return
        def tk(): return struct.pack('<I', d.typed or 0) + bytes(12)
        def f4(u, v, x, z): return cmac(x[::-1], u[::-1] + v[::-1] + bytes([z]))[::-1]
        def c1(r): p1 = bytes([0, d.kind()]) + d.preq + d.pres; return E(tk(), xor(E(tk(), xor(r, p1)), ra + ia + bytes(4)))
        if c == 5: d.log.append('refused %d' % m[1]); return
        if d.sc:
            if c == 12:
                d.priv = ec.generate_private_key(ec.SECP256R1()); n = d.priv.public_key().public_numbers(); d.pub = n.x.to_bytes(32, 'little') + n.y.to_bytes(32, 'little'); d.peer = m[1:]
                q = ec.EllipticCurvePublicNumbers(int.from_bytes(m[1:33], 'little'), int.from_bytes(m[33:65], 'little'), ec.SECP256R1()).public_key(); d.dh = d.priv.exchange(ec.ECDH(), q)[::-1]; say(b'\x0c' + d.pub); d.nb = os.urandom(16)
                if not d.keys: say(b'\3' + f4(d.pub[:32], d.peer[:32], d.nb, 0))
            elif c == 3:
                d.ca = m[1:]
                def go(): d.pin_.wait(30); d.nb = os.urandom(16); say(b'\3' + f4(d.pub[:32], d.peer[:32], d.nb, 0x80 | (d.typed or 0) >> d.step & 1))
                threading.Thread(target=go, daemon=True).start()
            elif c == 4:
                d.na = m[1:]
                if d.keys and f4(d.peer[:32], d.pub[:32], d.na, 0x80 | d.typed >> d.step & 1) != d.ca: say(b'\5\4'); return
                say(b'\4' + d.nb); d.step += 1
            elif c == 13:
                t = cmac(bytes.fromhex('6C888391AAF5A53860370BDB5A6083BE'), d.dh[::-1]); f5 = lambda k: cmac(t, bytes([k]) + b'btle' + d.na[::-1] + d.nb[::-1] + A[::-1] + B[::-1] + b'\1\0'); mac = f5(0); r = tk()[::-1]
                f6 = lambda n1, n2, io, a, b: cmac(mac, n1[::-1] + n2[::-1] + r + io[::-1] + a[::-1] + b[::-1])[::-1]
                if m[1:] != f6(d.na, d.nb, d.preq[1:4], A, B): say(b'\5\x0b'); s.err('the check of the key is wrong'); return
                d.stk = d.ltk = f5(1)[::-1]; say(b'\x0d' + f6(d.nb, d.na, d.pres[1:4], B, A))
        elif c == 3:
            d.ca = m[1:]
            def go():
                if d.keys: d.pin_.wait(30)
                d.nb = os.urandom(16); say(b'\3' + c1(d.nb))
            threading.Thread(target=go, daemon=True).start()
        elif c == 4:
            if c1(m[1:]) != d.ca: say(b'\5\4'); return
            say(b'\4' + d.nb); d.stk = E(tk(), m[1:9] + d.nb[:8]); d.ltk = None
    def give_keys(s, d):
        d.stk = None
        if not d.sc: d.ltk = os.urandom(16); d.rnd = os.urandom(8); d.ediv = 0x1234; s.lcap(d, 6, b'\6' + d.ltk); s.lcap(d, 6, b'\7' + W(d.ediv) + d.rnd)
        if d.pres[6] & 2: s.lcap(d, 6, b'\x08' + (d.irk or bytes(16))); s.lcap(d, 6, b'\x09' + bytes([d.idkind()]) + d.addr)
    def att(s, d, m):
        say = lambda x: s.lcap(d, 4, x[:d.mtu]); c = m[0]; u = lambda k: struct.unpack('<H', m[k:k + 2])[0]; no = lambda e=0x0A: say(bytes([1, c]) + (m[1:3] if len(m) > 2 else b'\0\0') + bytes([e]))
        reps = [(1, 1), (2, 1), (1, 2)] if d.keys else [(3, 1)]; T = {}      # number: kind, value
        def add(k, v): T[len(T) + 1] = (k, v)
        add(0x2800, W(0x1800)); add(0x2803, b'\2' + W(3, 0x2A00)); add(0x2A00, d.name.encode()); add(0x2800, W(0x1812)); add(0x2803, b'\4' + W(6, 0x2A4E)); add(0x2A4E, b'\1'); add(0x2803, b'\2' + W(8, 0x2A4B)); add(0x2A4B, d.map); d.rep = {}
        for i, t in reps:
            add(0x2803, b'\x12' + W(len(T) + 2, 0x2A4D)); add(0x2A4D, b'\0' * 8); d.rep[(i, t)] = len(T)
            if t == 1: add(0x2902, b'\0\0')
            add(0x2908, bytes([i, t]))
        end = len(T); add(0x2800, W(0x180F)); add(0x2803, b'\2' + W(end + 3, 0x2A19)); add(0x2A19, b'\x50')
        if c == 2: say(b'\3' + W(d.mymtu)); d.mtu = min(d.mymtu, u(1)); return
        if not d.enc and c in (10, 12, 0x12): no(0x0F); s.err('asked for something before the line was encrypted'); return
        if c == 6: r = [h for h in range(u(1), min(u(3), len(T)) + 1) if T[h] == (u(5), m[7:])]; say(b'\7' + W(r[0], end)) if r else no()
        elif c == 8:
            r = [h for h in range(u(1), min(u(3), len(T)) + 1) if T[h][0] == u(5)]
            if not r: no(); return
            o = b''
            for h in r:
                if len(o) + 9 <= d.mtu: o += W(h) + T[h][1]
            say(b'\x09\x07' + o)
        elif c == 4: r = [h for h in range(u(1), min(u(3), len(T)) + 1)][:(d.mtu - 2) // 4]; say(b'\5\1' + b''.join(W(h, T[h][0]) for h in r)) if r else no()
        elif c in (10, 12): v = T[u(1)][1]; o = u(3) if c == 12 else 0; say(bytes([c + 1]) + v[o:]) if o <= len(v) else no(7)
        elif c == 0x12: d.cccd[u(1)] = u(3); say(b'\x13')
        elif c == 0x52: (setattr(d, 'leds', m[3]) if u(1) == d.rep.get((1, 2)) else None)
        elif c == 3: d.log.append('mtu')
        elif c & 1 == 0: no(6)
    def report(s, d, i, r):
        if d.le:
            if d.cccd.get(d.rep[(i, 1)] + 1) != 1: s.err('nobody switched report %d on' % i)
            s.lcap(d, 4, b'\x1b' + W(d.rep[(i, 1)]) + r)
        else: s.lcap(d, d.ch[0x13][0], b'\xA1' + bytes([i]) + r)
    def sig(s, d, m):
        c, i, l = struct.unpack('<BBH', m[:4]); p = m[4:4 + l]; say = lambda c, i, x: s.lcap(d, 1, bytes([c, i]) + W(len(x)) + x)
        if c == 2:
            psm, cid = struct.unpack('<HH', p); mine = 0x50 + psm
            if d.snd: d.asked(s, psm, cid, i); return
            if psm != 1 and not d.enc: s.err('channel %x before the line was encrypted' % psm)
            d.ch[psm] = [cid, mine, 0]; say(3, i, W(mine, cid, 0, 0)); say(4, 9, W(cid, 0) + b'\1\2' + W(672))
        elif c == 3:
            dst, src, r, _ = struct.unpack('<HHHH', p)
            if r == 1: return
            if not d.enc and not r: s.err('let in before the line was encrypted')
            if r: d.log.append('channel refused'); return
            psm = d.mine.pop(src) if d.snd else {0x70: 0x11, 0x71: 0x13}[src]; d.ch[psm] = [dst, src, 0]; say(4, 9, W(dst, 0) + b'\1\2' + W(d.most))
        elif c == 4: x = next(v for v in d.ch.values() if v[1] == struct.unpack('<H', p[:2])[0]); say(5, i, W(x[0], 0, 0)); x[2] |= 1; s.more(d, x)
        elif c == 5: x = next(v for v in d.ch.values() if v[1] == struct.unpack('<H', p[:2])[0]); x[2] |= 2; s.more(d, x)
        elif c == 6: say(7, i, p); [d.ch.pop(k) for k in list(d.ch) if d.ch[k][1] == struct.unpack('<H', p[:2])[0]]
    def more(s, d, x):
        if d.came and x[2] == 3 and x[1] == 0x70: s.lcap(d, 1, bytes([2, 2]) + W(4, 0x13, 0x71))
    def chan(s, d, cid, m):
        if d.snd: d.heard(cid, m); return
        if 1 in d.ch and d.ch[1][1] == cid:                           # what it is, in small pieces
            inner = b'\x08\x22\x25' + bytes([len(d.map)]) + d.map; one = b'\x35' + bytes([len(inner)]) + inner; val = b'\x09\x02\x06' + b'\x35' + bytes([len(one)]) + one; r = b'\x35' + bytes([len(val)]) + val; r = b'\x35' + bytes([len(r)]) + r
            cs = m[17:]; o = cs[1] if cs[0] else 0; part = r[o:o + 48]; rest = bytes([1, o + 48]) if o + 48 < len(r) else b'\0'; b = struct.pack('>H', len(part)) + part + rest; s.lcap(d, d.ch[1][0], b'\7' + m[1:3] + struct.pack('>H', len(b)) + b)
def reset(d, h): d.h = h; d.enc = False; d.authed = False; d.stk = None; d.ch = {}; d.buf = b''; d.came = False; d.mtu = 23; d.early = getattr(d, 'early', False)
Dev.reset = reset; Dev.snd = Dev.leads = False; Dev.most = 672; Dev.came = Dev.authed = Dev.early = False; Dev.slow = 0; Dev.turned = None; Dev.stk = None; Dev.wait = None; Dev.kind = lambda d: 1 if d.irk or d.addr[5] >> 6 == 3 else 0; Dev.idkind = lambda d: 1 if d.addr[5] >> 6 == 3 else 0

def msbc_of(hz, level):                                               # 2.7 s of a tone, which can go round: 360 frames of 120 samples
    pcm = b''.join(struct.pack('<h', int(level * math.sin(2 * math.pi * hz * i / 16000))) for i in range(48000)); r = subprocess.run(['ffmpeg', '-v', 'error', '-f', 's16le', '-ar', '16000', '-ac', '1', '-i', '-', '-c:a', 'sbc', '-msbc', '1', '-f', 'sbc', '-'], input=pcm, capture_output=True, check=True).stdout; assert r[0] == 0xAD and len(r) % 57 == 0; return r[57 * 20:57 * 380]
class Phones(Dev):
    """Headphones: AVDTP's other side. They have AAC at the first place and SBC at the second, as Apple's do. leads: they do all the asking when they come back"""
    snd = True
    def __init__(s, name, addr, rates=0x30, mtu=895, pool=53, wheel=None): super().__init__(name, addr, 0, 0); s.moods = []; s.asks = []; s.vol = wheel; s.vols = []; s.tell = None; s.answers = queue.Queue(); s.rates = rates; s.most = mtu; s.pool = pool; s.clear()
    def clear(s): s.mine = {}; s.state = 'idle'; s.conf = None; s.packets = []; s.sbc = b''; s.ans = queue.Queue(); s.found = None; s.starts = s.stops = 0; s.n = 0
    def reset(s, h): Dev.reset(s, h); s.mine = {}; s.state = 'idle'; s.ans = queue.Queue(); s.last = None
    def caps(s, k): return b'\1\0\7\x08\0\2\x80\1\x04\x83\xe8\0' if k == 1 else b'\1\0\7\6\0\0' + bytes([s.rates | 0x0F, 0xFF, 2, s.pool]) + b'\x08\0'
    def asked(s, c, psm, cid, i):
        s.chip = c; say = lambda code, i, x: c.lcap(s, 1, bytes([code, i]) + W(len(x)) + x)
        if not s.enc: c.err('a channel for sound before the line was encrypted')
        if psm == 0x17 and s.vol is not None and 'remote' not in s.ch: s.ch['remote'] = [cid, 0x62, 0]; say(3, i, W(0x62, cid, 0, 0)); say(4, 9, W(cid, 0) + b'\1\2' + W(s.most)); return
        if s.hf and psm in (1, 3): k = {1: 'list', 3: 'line'}[psm]; s.ch[k] = [cid, 0x65 + psm, 0]; say(3, i, W(s.ch[k][1], cid, 0, 0)); say(4, 9, W(cid, 0) + b'\1\2' + W(s.most)); s.rf = {}; return
        if psm != 0x19: say(3, i, W(0, cid, 2, 0)); return
        how = s.moods.pop(0) if s.moods and 'sig' not in s.ch else None; s.asks.append(how)
        if how == 'silent': return
        if isinstance(how, int): say(3, i, W(0, cid, how, 0)); return
        if how == 'hangup': c.cut(s, 0x13); return
        if how == 'wait': say(3, i, W(0x60, cid, 1, 2)); threading.Timer(6, lambda: (s.ch.__setitem__('sig', [cid, 0x60, 0]), say(3, i, W(0x60, cid, 0, 0)), say(4, 9, W(cid, 0) + b'\1\2' + W(s.most)))).start(); return
        if how == 'cross': say(3, i, W(0x6F, cid, 1, 0)); s.opens(0x19, 0x60, 'sig'); threading.Timer(1, lambda: say(3, i, W(0, cid, 4, 0))).start(); return      # they have asked at the same moment
        k = 'sig' if 'sig' not in s.ch else 'media'
        if k == 'media' and s.state != 'open': c.err('the way for the sound before it was agreed on')
        s.ch[k] = [cid, 0x60 if k == 'sig' else 0x61, 0]; say(3, i, W(s.ch[k][1], cid, 0, 0)); say(4, 9, W(cid, 0) + b'\1\2' + W(s.most))
    def opens(s, psm, src, name): s.mine[src] = name; s.chip.lcap(s, 1, bytes([2, 1]) + W(4, psm, src))
    def ready(s, k, t=5):
        e = time.time() + t
        while time.time() < e:
            if s.ch.get(k, [0, 0, 0])[2] == 3: return True
            time.sleep(.02)
        s.chip.err('no channel: ' + k); return False
    def ask(s, id, d=b''):
        s.n = (s.n + 1) & 15; s.chip.lcap(s, s.ch['sig'][0], bytes([s.n << 4, id]) + d); r = s.ans.get(timeout=5)
        if r[0] != (s.n << 4 | 2) or r[1] != id: s.chip.err('refused: %d %s' % (id, r.hex()))
        return r[2:]
    def lead(s, c):
        s.chip = c; s.opens(1, 0x72, 'sdp')
        if not s.ready('sdp'): return
        q = b'\x35\3\x19\x11\x0a' + struct.pack('>H', 200) + b'\x35\5\x0a\0\0\xff\xff' + b'\0'; c.lcap(s, s.ch['sdp'][0], b'\6\0\7' + struct.pack('>H', len(q)) + q); s.opens(0x17, 0x73, 'remote'); s.opens(0x19, 0x70, 'sig')
        if not s.ready('sig'): return
        r = s.ask(1); assert len(r) == 2 and not r[1] & 8, r; seid = r[0] & 0xFC; cap = s.ask(2, bytes([seid])); i = cap.index(b'\7\6'); s.their = cap[i + 4:i + 8]
        s.conf = bytes([0x21 & s.their[0] | 1, 0x15, 2, 40]); s.ask(3, bytes([seid, 2 << 2]) + b'\1\0\7\6\0\0' + s.conf); s.state = 'configured'; s.ask(6, bytes([seid])); s.state = 'open'; s.opens(0x19, 0x71, 'media'); s.ready('media')
    def heard(s, cid, m):
        k = next(k for k, v in s.ch.items() if v[1] == cid); c = s.chip
        if k == 'sdp': s.found = m; return
        if k == 'media': return s.sound(m)
        if k == 'list': return s.listed(m)
        if k == 'line': return s.line(m)
        if k == 'remote': return s.remote(m)
        if m[0] & 3: s.ans.put(m); return
        say = lambda x=b'', bad=0: c.lcap(s, s.ch['sig'][0], bytes([m[0] & 0xF0 | (3 if bad else 2), m[1]]) + x); id = m[1]; d = m[2:]
        if id == 1: say(bytes([1 << 2, 8, 2 << 2, 8]))
        elif id in (2, 12): say(s.caps(d[0] >> 2))
        elif id == 3:
            i = d.index(b'\7\6'); s.conf = d[i + 4:i + 8]; one = lambda x: x and not x & (x - 1)
            if d[0] >> 2 != 2 or not all(map(one, (s.conf[0] & 0xF0, s.conf[0] & 15, s.conf[1] & 0xF0, s.conf[1] & 12, s.conf[1] & 3))) or not s.conf[0] & 0xF0 & s.rates or s.conf[3] > s.pool: c.err('not a choice: ' + d.hex()); say(b'\7\xC3', 1); return
            s.state = 'configured'; say()
        elif id == 6: s.state = 'open'; say() if s.conf else c.err('opened too early')
        elif id == 7 and getattr(s, 'refuse', 0): s.refuse -= 1; s.refused = getattr(s, 'refused', 0) + 1; say(b'\x31', 1)
        elif id == 7 and getattr(s, 'slow', 0): threading.Timer(s.slow, lambda: (setattr(s, 'state', 'plays'), setattr(s, 'starts', s.starts + 1), setattr(s, 'last', None), say())).start(); s.slow = 0
        elif id == 10: s.state = 'idle'; s.conf = None; s.renewed = True; say()
        elif id == 7: (c.err('started while ' + s.state) if s.state != 'open' or s.ch.get('media', [0, 0, 0])[2] != 3 else None); s.state = 'plays'; s.starts += 1; s.last = None; say()
        elif id == 9: s.state = 'open'; s.stops += 1; say()
        else: c.err('asked for %d' % id)
    # ---- the microphone: Hands-Free Profile, from the headset's side. hf: it has one; codecs it knows; feat; mood: what goes wrong on purpose ----
    hf = False; codec = 1
    def handsfree(s, codecs=(1, 2), feat=0x9C, chan=7, apple=True, mood=()): s.hf = True; s.codecs = codecs; s.feat = feat; s.chan = chan; s.apple = apple; s.mood = list(mood); s.lines = []; s.said = []; s.rf = {}; s.call = 0; s.tone = 1000; s.pos = 0; s.level = 9000; s.speech = {}
    def listed(s, m):                                                 # what it has: 0x111E, version 1.7, on line number chan; in pieces
        u = lambda x: b'\x19' + struct.pack('>H', x); q = lambda *a: b'\x35' + bytes([len(b''.join(a))]) + b''.join(a); n = lambda x: b'\x09' + struct.pack('>H', x)
        if 'garbage' in s.mood: r = os.urandom(200); r = b'\x35\xc8' + r
        else: r = q(q(n(4), q(q(u(0x100)), q(u(3), b'\x08' + bytes([s.chan]))), n(9), q(q(u(0x111E), n(0x107))), n(0x311), n(0x3f))) if s.chan else q()
        i = m.index(b'\x09\x03\x11') + 3; cs = m[i:]; o = cs[1] if cs[0] else 0; part = r[o:o + 30]; rest = bytes([1, o + 30]) if o + 30 < len(r) else b'\0'; b = struct.pack('>H', len(part)) + part + rest; s.chip.lcap(s, s.ch['list'][0], b'\7' + m[1:3] + struct.pack('>H', len(b)) + b)
    @staticmethod
    def fcs(b):
        c = 0xFF
        for x in b:
            c ^= x
            for _ in range(8): c = c >> 1 ^ 0xE0 if c & 1 else c >> 1
        return 0xFF - c
    def rfout(s, dlci, cr, ctl, d=b'', credits=None):
        h = bytes([dlci << 2 | cr << 1 | 1, ctl | (0x10 if credits is not None else 0), len(d) << 1 | 1]) if len(d) < 128 else bytes([dlci << 2 | cr << 1 | 1, ctl, len(d) << 1 & 255, len(d) >> 7]); s.chip.lcap(s, s.ch['line'][0], h + (bytes([credits]) if credits is not None else b'') + d + bytes([s.fcs(h[:2] if ctl == 0xEF else h[:3])]))
    def line(s, m):                                                   # RFCOMM (07.10): it answers, or (came) has asked itself
        a, c = m[0], m[1]; dlci = a >> 2; first = 0 if s.rf.get('led') else 1      # who opened it: the PC
        n = m[2] >> 1 if m[2] & 1 else m[2] >> 1 | m[3] << 7; k = 3 if m[2] & 1 else 4; ctl = c & ~0x10
        if m[-1] != s.fcs(m[:2] if ctl == 0xEF else m[:3]): s.chip.err('RFCOMM: a wrong sum ' + m.hex())
        if ctl == 0xEF and c & 0x10 and dlci: s.rf['credit'] = s.rf.get('credit', 0) + m[k]; k += 1
        d = m[k:-1]
        if len(d) != n: s.chip.err('RFCOMM: a wrong length ' + m.hex())
        cr = a >> 1 & 1; asks = cr == first if ctl != 0xEF else True
        if ctl == 0xEF and cr != first: s.chip.err('RFCOMM: the direction is wrong ' + m.hex())
        mine = 1 - first
        if ctl == 0x2F: s.rf['dlci'] = dlci if dlci else None; s.rfout(dlci, first, 0x73) if not (dlci and 'refuse line' in s.mood) else s.rfout(dlci, first, 0x1F); (threading.Thread(target=s.hello, daemon=True).start() if dlci and not first == 0 and 'refuse line' not in s.mood else None)
        elif ctl == 0x63: s.rf['ua'] = s.rf.get('ua', 0) + 1
        elif ctl == 0x43: s.rfout(dlci, first, 0x73)
        elif dlci == 0 and d:
            t = d[0] >> 2; order = d[0] >> 1 & 1; v = d[2:]
            if t == 0x20 and order: s.rfout(0, mine, 0xEF, bytes([0x81, 0x11, v[0], 0xE0, v[2], 0]) + v[4:6] + bytes([0, 7])); s.rf['credit'] = v[7]
            elif t == 0x20: s.rf['pn'] = 1; s.rf['credit'] = v[7]
            elif t == 0x38 and order: s.rfout(0, mine, 0xEF, bytes([0xE1, 5]) + v); s.rfout(0, mine, 0xEF, bytes([0xE3, 5, (s.rf.get('dlci') or 0) << 2 | 3, 0x8D]))
        elif d:
            s.rfgot = getattr(s, 'rfgot', 0) + 1
            if s.rfgot % 4 == 0: s.rfout(s.rf['dlci'], mine, 0xEF, b'', 4)
            s.rf['text'] = s.rf.get('text', b'') + d
            while s.rf['text'].count(b'\r\n') >= 2:
                _, x, s.rf['text'] = s.rf['text'].split(b'\r\n', 2); s.told(x.decode())
    def say(s, t): s.said.append(t); s.rfout(s.rf['dlci'], 0 if not s.rf.get('led') else 1, 0xEF, t.encode() + b'\r')
    def told(s, t):
        s.lines.append(t); s.replies.put(t) if t in ('OK', 'ERROR') else None
        if t.startswith('+BRSF:'): s.agfeat = int(t[6:])
        elif t.startswith('+CIEV: 2,'): s.call = int(t[9:])
        elif t.startswith('+BCS:'):
            n = int(t[5:]); s.codec = n if n in s.codecs else 1
            if 'no codec' in s.mood: return
            threading.Thread(target=s.after, args=('AT+BCS=%d' % n if n in s.codecs else 'AT+BAC=1',), daemon=True).start()
        elif t.startswith('+VGS:'): s.vgs = int(t[5:])
    one = threading.Lock()                                            # an order only when the last one has its answer (HFP 1.8, 4.34)
    def after(s, t):
        try: s.does(t, None)
        except (queue.Empty, KeyError, OSError): pass                  # the line has gone meanwhile
    def does(s, t, want='OK'):
        with s.one:
            while not s.replies.empty(): s.replies.get()
            s.say(t); r = s.replies.get(timeout=6)
        if want and r != want: s.chip.err('%s: %s' % (t, r))
        return r
    replies = None
    def hello(s):                                                     # the service level connection (HFP 1.8, 4.2.1)
        s.replies = queue.Queue(); time.sleep(.2); c = s.chip
        try:
            if 'garbage' in s.mood:
                for x in (b'\r\r\nAT+', b'\xff\xfe\0AT+BRSF', b'=' * 300, b'\r', b'AT+BAC=,,,9999999999999,-1,2,\r', b'AT+BCS=\r', b'AT+CMER=,,,,,,\r', b'AT+IPHONEACCEV=9,,,,1\r', b'AT+XAPL=\r', b'AT+VGS=-7\rAT+VGS=999\r', b'AT%s%n%x\r'): s.rfout(s.rf['dlci'], 0, 0xEF, x[:120])
                bad = bytes([s.rf['dlci'] << 2 | 1, 0xEF, 0xF1]) + b'short'; c.lcap(s, s.ch['line'][0], bad); c.lcap(s, s.ch['line'][0], b'\3'); s.rfout(0, 0, 0xEF, b'\x83\xff'); s.rfout(0, 0, 0xEF, b'\x93\x03\0'); s.rfout(0, 0, 0xEF, b'\xC7\x01'); time.sleep(1.5)
            s.does('AT+BRSF=%d' % s.feat)
            if s.feat & 0x80: s.does('AT+BAC=' + ','.join(map(str, s.codecs)))
            s.does('AT+CIND=?'); s.does('AT+CIND?'); s.does('AT+CMER=3,0,0,1')
            if s.apple: s.does('AT+XAPL=ABCD-1234-0100,10'); s.does('AT+IPHONEACCEV=2,1,7,2,0')
            s.does('AT+VGS=9'); s.does('AT+BIA=0,1,0,0,0,0,0'); s.does('AT+BVRA=1', 'ERROR'); s.does('ATD5551234;', 'ERROR')
        except (queue.Empty, KeyError, OSError) as e: c.err('no answer to the headset: %r %s' % (e, s.said[-1:]))
    def comes(s, chan):                                                # it opens the line by itself, to our number chan
        s.opens(3, 0x74, 'line'); assert s.ready('line'); s.rf = {'led': 1, 'dlci': chan << 1}; s.rfout(0, 1, 0x3F); time.sleep(.3); s.rfout(0, 1, 0xEF, bytes([0x83, 0x11, chan << 1, 0xF0, 7, 0, 127, 0, 0, 7])); time.sleep(.3); s.rfout(chan << 1, 1, 0x3F); time.sleep(.4); s.hello()
    def says(s, c, size):                                             # what its microphone hears: a tone. Lost: marked so, or marked good and empty, or the packet is gone
        lost = c.lose and random.random() < c.lose
        if c.wide:
            if s.tone not in s.speech: s.speech[s.tone] = msbc_of(s.tone, s.level)
            if len(c.air) < size:
                f = s.speech[s.tone]; i = s.pos % (len(f) // 57); s.pos += 1; x = bytes([1, (0x08, 0x38, 0xC8, 0xF8)[c.oseq & 3]]) + f[i * 57:i * 57 + 57] + b'\0'; c.oseq += 1; c.air += x
            x, c.air = c.air[:size], c.air[size:]
        else: x = b''.join(struct.pack('<h', int(s.level * math.sin(2 * math.pi * s.tone * (s.pos + i) / 8000))) for i in range(size // 2)); s.pos += size // 2
        return (bytes(size), random.choice((0, 1, 3))) if lost else (x, 0)
    # AVRCP: the wheel and the buttons. vol: 0 to 127, or None for headphones that leave the volume to the other side
    def av(s, answer, label, ctype, d): s.chip.lcap(s, s.ch['remote'][0], bytes([label << 4 | answer << 1, 0x11, 0x0E, ctype]) + d)
    def vendor(s, answer, label, ctype, pdu, d): s.av(answer, label, ctype, b'\x48\0\0\x19\x58' + bytes([pdu, 0]) + struct.pack('>H', len(d)) + d)
    def remote(s, m):
        if m[1:3] != b'\x11\x0e' or m[0] & 0x0D: s.chip.err('not AVRCP: ' + m.hex()); return
        l = m[0] >> 4; t = m[3]
        if m[0] & 2: s.answers.put((l, t, m[4:])); return
        if m[4:9] != b'\x48\0\0\x19\x58' or len(m) != 13 + (m[11] << 8 | m[12]): s.chip.err('a strange command: ' + m.hex()); return
        pdu = m[9]; d = m[13:]
        if s.vol is None: s.vendor(1, l, 8, pdu, d)
        elif pdu == 0x31 and t == 3 and d[0] == 0x0D: s.tell = l; s.vendor(1, l, 0x0F, pdu, bytes([0x0D, s.vol]))
        elif pdu == 0x50 and t == 0 and len(d) == 1 and d[0] < 128: s.vol = d[0]; s.vols.append(d[0]); s.vendor(1, l, 9, pdu, d)
        else: s.chip.err('asked for %02x' % pdu)
    def turn(s, v): l, s.tell = s.tell, None; assert l is not None, 'nobody wants to know'; s.vol = v; s.vendor(1, l, 0x0D, 0x31, bytes([0x0D, v]))
    def tells(s, label, ctype, d):                                    # a question from them: the answer
        while not s.answers.empty(): s.answers.get()
        s.av(0, label, ctype, d); r = s.answers.get(timeout=5); assert r[0] == label, r; return r[1], r[2]
    def press(s, key): return [s.tells(5, 0, bytes([0x48, 0x7C, key | up, 0]))[0] for up in (0, 0x80)]
    def sound(s, m):
        c = s.chip; v, p, seq, ts, src, n = struct.unpack('>BBHIIB', m[:13]); f = m[13:]
        if s.state != 'plays': c.err('sound while ' + s.state)
        if v != 0x80 or p != 0x60 or len(m) > s.most or n > 15 or not n or len(f) % n: c.err('a bad packet of sound')
        if f[0] != 0x9C or f[2] > s.conf[3] or f[1] >> 6 != (3 if s.conf[0] & 0x10 else 2): c.err('not in the way that was agreed on')
        if s.last and (seq, ts) != ((s.last[0] + 1) & 0xffff, (s.last[1] + s.last[2] * 128) & 0xffffffff): c.err('numbers out of order')
        s.last = (seq, ts, n); s.packets.append((time.time(), n)); s.sbc += f
