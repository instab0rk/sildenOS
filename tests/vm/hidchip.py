"""A receiver of a mouse or game controller for the emulator (usb-redir, see btchip.py): it says that it is a keyboard with the simple report, and then sends reports with a number in front all the same.
obeys: what it answers when it is asked which reports it sends: 0 the simple ones (although it does not), 1 its own, None: it does not answer"""
import struct, queue
from btchip import Chip
# number 8 (in the simple report that would be the Start key): 63 bytes that mean something only to its maker; 6: keys, as eight modifiers, one byte and six keys; 3: the volume
MAP = bytes([6,0,0xFF,9,1,0xA1,1,0x85,8,0x15,0,0x26,0xFF,0,0x75,8,0x95,63,9,1,0x81,2,0xC0, 5,1,9,6,0xA1,1,0x85,6,5,7,0x19,0xE0,0x29,0xE7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,1,0x75,8,0x81,1,0x95,6,0x75,8,0x15,0,0x26,0xFF,0,5,7,0x19,0,0x2A,0xFF,0,0x81,0,0xC0,
    5,0x0C,9,1,0xA1,1,0x85,3,0x15,0,0x26,0xFF,3,0x19,0,0x2A,0xFF,3,0x75,16,0x95,1,0x81,0,0xC0])
class Receiver(Chip):
    def __init__(s, path, obeys=None): s.obeys = obeys; super().__init__(path, [], vid=0x1234, pid=0x5678)
    def usb(s): ty = [255] * 32; mx = [0] * 32; ty[0] = ty[16] = 0; ty[17] = 3; mx[0] = mx[16] = mx[17] = 64; return 1, ty, mx, (3, 1, 1)
    def send(s, *b): s.q[0x81].put(bytes(b)); s.flush()
    def control(s, i, b):
        ep, req, rt, st, val, idx, ln = struct.unpack('<BBBBHHH', b[:10]); r = None; ok = 0
        if rt == 0x80 and req == 6 and val >> 8 == 1: r = struct.pack('<BBHBBBBHHHBBBB', 18, 1, 0x200, 0, 0, 0, 64, s.vid, s.pid, 0x100, 0, 1, 0, 1)
        elif rt == 0x80 and req == 6 and val >> 8 == 2: x = bytes([9,4,0,0,1,3,1,1,0, 9,0x21,0x11,1,0,1,0x22,len(MAP),0, 7,5,0x81,3,64,0,8]); r = struct.pack('<BBHBBBBB', 9, 2, 9 + len(x), 1, 1, 0, 0x80, 50) + x
        elif rt == 0x80 and req == 6 and val >> 8 == 3: t = 'Paper receiver'.encode('utf-16-le') if val & 255 else b'\x09\x04'; r = bytes([len(t) + 2, 3]) + t
        elif rt == 0x81 and req == 6 and val >> 8 == 0x22: r = MAP
        elif rt == 0x80 and req == 0: r = b'\1\0'
        elif rt == 0xA1 and req == 3 and s.obeys is not None: r = bytes([s.obeys])
        elif rt & 0x80: ok = 4
        r = (r or b'')[:ln]; s.out(100, i, struct.pack('<BBBBHHH', ep, req, rt, ok, val, idx, len(r) if rt & 0x80 else ln), r if rt & 0x80 else b'')
