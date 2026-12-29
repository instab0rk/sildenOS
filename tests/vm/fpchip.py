"""A fingerprint reader for the emulator, as the EgisTec EH576 looks on USB (1c7a:0576), with a pattern of its own in every picture: spoken to over QEMU's usb-redir, see btchip.py. finger: what lies on it, 57 rows of 70 numbers around 0, or None."""
import random, struct
from btchip import Chip
N = 3990
class Reader(Chip):
    def __init__(s, path): s.r = [0] * 256; s.r[0] = 0xAA; s.r[1] = 0x55; s.up = None; s.ready = False; s.finger = None; s.mute = False; s.frames = 0; s.noise = random.Random(7); s.pat = [s.noise.gauss(0, 11) for k in range(N)]; super().__init__(path, [], vid=0x1C7A, pid=0x0576)
    def usb(s): ty = [255] * 32; mx = [0] * 32; ty[0] = ty[16] = 0; ty[1] = ty[18] = 2; mx[0] = mx[16] = 64; mx[1] = mx[18] = 512; return 2, ty, mx, (0xFF, 0, 0)
    def control(s, i, b):
        ep, req, rt, st, val, idx, ln = struct.unpack('<BBBBHHH', b[:10]); r = None
        if rt == 0x80 and req == 6 and val >> 8 == 1: r = struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x200, 0xFF, 0, 0, 64, s.vid, s.pid, 0x1072, 0, 0, 0, 1)
        elif rt == 0x80 and req == 6 and val >> 8 == 2: x = bytes([9, 4, 0, 0, 2, 0xFF, 0, 0, 0, 7, 5, 1, 2, 0, 2, 0, 7, 5, 0x82, 2, 0, 2, 0]); r = struct.pack('<BBHBBBBB', 9, 2, 9 + len(x), 1, 1, 0, 0xE0, 50) + x
        elif rt == 0x21: s.err('the way back into its other mode was taken')
        elif rt in (0, 1, 2): r = b''
        if r is None: s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, 4, val, idx, 0)); return
        r = r[:ln]; s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, 0, val, idx, len(r) if rt & 0x80 else ln), r if rt & 0x80 else b'')
    def say(s, d): s.mute or (s.q[0x82].put(d), s.flush())
    def data(s, d):
        if s.up is not None:
            s.up += len(d)
            if s.up > N: s.err('too much data')
            if s.up >= N: s.up = None; s.ready = True; s.say(b'SIGE\x0f\x96\1')
            return
        if d[:4] != b'EGIS' or len(d) < 7: s.err('not an order: ' + d[:16].hex()); return
        c, a, b = d[4:7]
        if c == 0x60: s.say(bytes([*b'SIGE', a, s.r[a], 1]))
        elif c in (0x61, 0x62): s.r[a] = b; s.say(bytes([*b'SIGE', a, b, 1]))
        elif c == 0x63:
            if len(d) != 7 + b: s.err('a block of another length than it says')
            s.r[a:a + b] = d[7:]; s.say(bytes([*b'SIGE', a, b, 1]))
        elif c == 0x73: s.up = 0
        elif c == 0x64:
            if not s.ready: s.err('a picture before it was started')
            s.frames += 1; base = max(-60, min(255, (s.r[0x0F] - 0x20) * 20 + 94)); f = s.finger; s.say(bytes(max(0, min(255, int(base + (f[k] if f is not None else 0) + s.pat[k] + s.noise.gauss(0, 3)))) for k in range(N)))
        else: s.err('an unknown order: ' + d[:16].hex())
