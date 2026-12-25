#!/usr/bin/env python3
"""An access point written independently in Python runs the WPA2 4-way handshake and a group key update
against the station code in src/kernel/wpa.c, for both PSK (key version 2) and PSK-SHA256 (version 3)."""
import hashlib, hmac, os, struct, subprocess, sys
from cryptography.hazmat.primitives.keywrap import aes_key_wrap
from cryptography.hazmat.primitives import cmac
from cryptography.hazmat.primitives.ciphers import algorithms
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
B = ROOT + '/src/vendor/bearssl'
subprocess.run(['gcc', '-O1', '-DWPA_HOST_TEST', '-I' + B, '-o', '/tmp/wpa_hs', ROOT + '/tests/host/wpa_handshake.c', ROOT + '/src/kernel/wpa.c'] +
               [B + '/' + f for f in ('sha1.c', 'sha2small.c', 'hmac.c', 'dec32be.c', 'enc32be.c')], check=True)
bad = 0
def ok(c, s):
    global bad
    print(('  ok   ' if c else 'FAIL   ') + s); bad += not c

def prf(k, label, data, n):
    out = b''; i = 0
    while len(out) < n: out += hmac.new(k, label + b'\0' + data + bytes([i]), hashlib.sha1).digest(); i += 1
    return out[:n]
def kdf256(k, label, data, bits):
    out = b''; i = 1
    while len(out) < bits // 8: out += hmac.new(k, struct.pack('<H', i) + label + data + struct.pack('<H', bits), hashlib.sha256).digest(); i += 1
    return out[:bits // 8]
def mic(ver, kck, frame):
    if ver == 3: c = cmac.CMAC(algorithms.AES(kck)); c.update(frame); return c.finalize()
    return hmac.new(kck, frame, hashlib.sha1).digest()[:16]
def key_frame(ver, info, replay, nonce, data, kck=None):
    body = bytes([2]) + struct.pack('>HH', info | ver, 16) + struct.pack('>Q', replay) + nonce + bytes(16 + 8 + 8) + bytes(16) + struct.pack('>H', len(data)) + data
    f = bytes([2, 3]) + struct.pack('>H', len(body)) + body
    if kck: f = f[:81] + mic(ver, kck, f) + f[97:]
    return f
def parse(f): return dict(info=struct.unpack('>H', f[5:7])[0], replay=f[9:17], nonce=f[17:49], mic=f[81:97], data=f[99:99 + struct.unpack('>H', f[97:99])[0]])
def check_mic(ver, kck, f): z = f[:81] + bytes(16) + f[97:]; return mic(ver, kck, z) == f[81:97]

p = subprocess.Popen(['/tmp/wpa_hs'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
def talk(s): p.stdin.write(s + '\n'); p.stdin.flush(); return p.stdout.readline().split()
def rx(frame):
    r = talk('rx %s %s' % (frame.hex(), os.urandom(32).hex()))
    d = dict(zip(r[0::2], r[1::2])); d['msg'] = ' '.join(r[r.index('msg') + 1:]); return d

for akm, ver in ((2, 2), (6, 3)):
    print('AKM %d (key descriptor version %d):' % (akm, ver))
    pmk = hashlib.pbkdf2_hmac('sha1', b'correct horse battery', b'HomeNet', 4096, 32)
    aa, spa = bytes.fromhex('a4b1c2d3e4f5'), bytes.fromhex('00e04c112233')
    ie = bytes([48, 20, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, 4, 1, 0, 0, 0x0f, 0xac, akm, 0, 0])
    talk('init %s %s %s %s %d' % (pmk.hex(), aa.hex(), spa.hex(), ie.hex(), akm))
    anonce = os.urandom(32)
    r = rx(key_frame(ver, 0x008a, 1, anonce, bytes([0xdd, 20, 0, 0x0f, 0xac, 4]) + os.urandom(16)))
    ok(r['ret'] == '3' and r['out'] != '-', 'message 1 answered: ' + r['msg'])
    m2 = bytes.fromhex(r['out']); q = parse(m2); snonce = q['nonce']
    data = min(aa, spa) + max(aa, spa) + min(anonce, snonce) + max(anonce, snonce)
    ptk = kdf256(pmk, b'Pairwise key expansion', data, 384) if akm == 6 else prf(pmk, b'Pairwise key expansion', data, 48)
    kck, kek, tk = ptk[:16], ptk[16:32], ptk[32:48]
    ok(check_mic(ver, kck, m2), 'message 2 MIC is right')
    ok(q['info'] == 0x0108 | ver and q['replay'] == struct.pack('>Q', 1), 'message 2 key info %04x, replay counter echoed' % q['info'])
    ok(q['data'] == ie, 'message 2 carries the RSN element from the association')
    gtk = os.urandom(16)
    kd = ie + bytes([0xdd, 22, 0, 0x0f, 0xac, 1, 1, 0]) + gtk
    kd += bytes([0xdd]) + bytes((8 - (len(kd) + 1) % 8) % 8) if len(kd) % 8 else b''
    m3 = key_frame(ver, 0x13ca, 2, anonce, aes_key_wrap(kek, kd), kck)
    r = rx(m3)
    ok(r['ret'] == '1', 'message 3 accepted: ' + r['msg'])
    ok(r['tk'] == tk.hex(), 'pairwise key (TK) matches the access point\'s')
    ok(r['gtk'] == gtk.hex() and r['id'] == '1', 'group key and its index match')
    m4 = bytes.fromhex(r['out']); q = parse(m4)
    ok(check_mic(ver, kck, m4) and q['info'] == 0x0308 | ver and q['replay'] == struct.pack('>Q', 2) and not q['data'], 'message 4 right (key info %04x)' % q['info'])
    r = rx(m3); ok(r['ret'] == '0' and 'replay' in r['msg'], 'replayed message 3 ignored')
    gtk2 = os.urandom(16); kd = bytes([0xdd, 22, 0, 0x0f, 0xac, 1, 2, 0]) + gtk2; kd += bytes([0xdd]) + bytes((8 - (len(kd) + 1) % 8) % 8) if len(kd) % 8 else b''
    r = rx(key_frame(ver, 0x1382, 3, bytes(32), aes_key_wrap(kek, kd), kck))
    ok(r['ret'] == '2' and r['gtk'] == gtk2.hex() and r['id'] == '2', 'group key update installs key 2: ' + r['msg'])
    g2 = bytes.fromhex(r['out']); q = parse(g2)
    ok(check_mic(ver, kck, g2) and q['info'] == 0x0300 | ver, 'group update answer right (key info %04x)' % q['info'])
    # wrong password: message 3 signed with another key
    talk('init %s %s %s %s %d' % (hashlib.pbkdf2_hmac('sha1', b'wrong password!', b'HomeNet', 4096, 32).hex(), aa.hex(), spa.hex(), ie.hex(), akm))
    rx(key_frame(ver, 0x008a, 1, anonce, b''))
    r = rx(m3); ok(r['ret'] == '0' and r['bad'] == '1', 'wrong password noticed: ' + r['msg'])
p.stdin.close(); p.wait()
print('ALL PASSED' if not bad else 'FAILED'); sys.exit(bad != 0)
