#!/usr/bin/env python3
"""Uses a PC with sildenOS from another one, for tests on real hardware. There: "testlink on" shows its address and a code. Here:
   tools/testlink.py pair 192.168.1.20 ABCDE-FGHJK-LMNPQ-RSTUV      remembers both (~/.config/sildenOS-testlink.json, only for you)
   tools/testlink.py status                 version, snapshot, locked or not
   tools/testlink.py run "browser report"   types a command, waits until it has ended and prints what it wrote     [--wait 60] [--until TEXT]
   tools/testlink.py keys "hello{enter}{logo+f}"     types; names of keys in {}, with ctrl+ alt+ shift+ logo+ before them
   tools/testlink.py click 400 300 [2]      left (or right, 2) button there, in pixels of the picture;   move 400 300;   wheel 400 300 -3
   tools/testlink.py shot [file.png]        a picture of its screen
   tools/testlink.py log                    what the log still has
   tools/testlink.py get /home/a.txt b.txt      tools/testlink.py put b.txt /home/a.txt
   tools/testlink.py update file.pack       installs a build (tools/release.py --pack makes it) and restarts
   tools/testlink.py unlock | restart
Needs python3-cryptography. How it works: src/kernel/testlink.c"""
import hashlib, hmac, json, os, pathlib, re, socket, struct, sys, time
from concurrent.futures import ThreadPoolExecutor
from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
PORT = 4747; CFG = pathlib.Path(os.environ.get('TESTLINK_CONFIG') or pathlib.Path.home()/'.config/sildenOS-testlink.json')
NAMES = 'none up down right left home end ins del pgup pgdn f1 f2 f3 f4 f5 f6 f7 f8 f9 f10 f11 f12 esc'.split()          # the order of K_NONE ... K_ESC in silden.h
CHARS = {'enter': '\n', 'tab': '\t', 'backspace': '\b', 'space': ' '}
class Refused(Exception): pass
def mac(k, *d): return hmac.new(k, b''.join(d), hashlib.sha256).digest()
def plain(code): return re.sub(r'[^A-Z0-9]', '', code.upper())
class Link:
    def __init__(s, at, code, port=PORT, wait=8):
        code = plain(code); assert len(code) == 20, 'the code has 20 letters and digits'
        k = mac(bytes(32), b'sildenOS testlink 1', code.encode()); me = X25519PrivateKey.generate(); pub = me.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
        s.c = socket.create_connection((at, port), wait); s.c.settimeout(20); s.c.sendall(b'SLDNLNK1' + pub + mac(k, b'hello', pub)); r = s.read(64); its = r[:32]
        if not hmac.compare_digest(r[32:], mac(k, b'answer', pub, its)): raise ConnectionError('that is not the PC with this code')
        p = mac(k, b'keys', me.exchange(X25519PublicKey.from_public_bytes(its)), pub, its); s.out, s.inn = ChaCha20Poly1305(mac(p, b'there')), ChaCha20Poly1305(mac(p, b'here')); s.no = s.ni = 0; s.at = None; s.seen = ''; s.mark = 0
    def read(s, n):
        b = bytearray()
        while len(b) < n:
            d = s.c.recv(min(n - len(b), 1 << 20))
            if not d: raise ConnectionError('it hung up: a wrong code, or the link was ended')
            b += d
        return bytes(b)
    def ask(s, op, d=b'', wait=60):
        s.c.settimeout(wait); h = struct.pack('<I', len(d) + 1); s.c.sendall(h + s.out.encrypt(struct.pack('<Q4x', s.no), op.encode() + d, h)); s.no += 1
        h = s.read(4); n = struct.unpack('<I', h)[0]; assert 0 < n < 64 << 20; r = s.inn.decrypt(struct.pack('<Q4x', s.ni), s.read(n + 16), h); s.ni += 1
        if r[0]: raise Refused(r[1:].decode('utf8', 'replace'))
        return r[1:]
    def status(s): return dict(l.split('=', 1) for l in s.ask('Q').decode().splitlines())
    def key(s, *k):                                                 # ('ctrl', 'a'), ('logo', 'enter')
        *mods, last = k; m = sum({'shift': 1, 'ctrl': 2, 'alt': 4, 'logo': 8}[x] for x in mods); last = CHARS.get(last, last)
        s.ask('K', struct.pack('<IBB', 0, NAMES.index(last), m) if last in NAMES[1:] else struct.pack('<IBB', ord(last), 0, m))
    def type(s, t):
        for i in range(0, len(t), 200): s.ask('K', b''.join(struct.pack('<IBB', ord(c), 0, 0) for c in t[i:i+200])); s.settle()
    def settle(s, t=20):                                            # until it has taken the keys
        e = time.time() + t
        while int(s.status()['keys']) and time.time() < e: time.sleep(.03)
    def keys(s, t):
        for a, b in re.findall(r'\{([^{}]+)\}|([^{]+)', t):
            if a: s.key(*(a.split('+') if a != '+' else a)); s.settle(); time.sleep(.05)
            else: s.type(b)
    def move(s, x, y, b=0, wheel=0): s.ask('M', struct.pack('<HHBb', x, y, b, wheel))
    def click(s, x, y, b=1): s.move(x, y); time.sleep(.05); s.move(x, y, b); time.sleep(.06); s.move(x, y)
    def shot(s, f): pathlib.Path(f).write_bytes(s.ask('S', wait=120)); return f
    def text(s):                                                    # all of the log that was seen, without the seconds in front of the lines
        r = s.ask('L', struct.pack('<I', s.at or 0)); end, start = struct.unpack('<II', r[:8])
        if s.at is not None and start != s.at: s.seen += '\n[a part of the log is gone]\n'
        s.at = end; s.seen += r[8:].decode('utf8', 'replace'); return re.sub(r'(?m)^ *\d+\.\d ', '', s.seen)
    def wait(s, w, t=60):
        e = time.time() + t
        while True:
            x = s.text(); i = x.find(w, s.mark)
            if i >= 0: s.mark = i + len(w); return x
            if time.time() > e: raise TimeoutError(f'{w!r} did not come in {t} s. The end of the log:\n' + x[-1500:])
            time.sleep(.15)
    def run(s, line, w='$ ', t=60):                                 # what it wrote, without colours
        s.mark = len(s.text()); a = s.mark; s.type(line + '\n'); s.wait(line[-20:] + '\n', t); s.wait(w, t); return re.sub('\x01.', '', s.text()[a:])
    def get(s, name):
        b = bytearray()
        while True:
            d = s.ask('G', struct.pack('<I', len(b)) + name.encode() + b'\0'); b += d
            if len(d) < 1 << 20: return bytes(b)
    def put(s, name, d, say=lambda n: None):
        assert d, 'an empty file'; n = name.encode() + b'\0'
        for i in range(0, len(d), 1 << 20): s.ask('P', struct.pack('<I', i) + n + d[i:i + (1 << 20)]); say(min(len(d), i + (1 << 20)))
        s.ask('P', struct.pack('<I', len(d)) + n, 600)
    def restart(s):                                                 # it goes off in the middle of the answer
        try: s.ask('R', wait=5)
        except (OSError, InvalidTag): pass
def there(at):
    try: socket.create_connection((at, PORT), .7).close(); return True
    except OSError: return False
def connect(wait=0):
    """the paired PC; when it has another address by now, the network around the old one is searched"""
    if not CFG.exists(): sys.exit('Nothing is paired yet: testlink.py pair <address> <code>')
    c = json.loads(CFG.read_text()); e = time.time() + wait
    while True:
        try: return Link(c['at'], c['code'], wait=3)
        except (OSError, InvalidTag) as x: why = x
        if time.time() > e: break
        time.sleep(1)
    net = c['at'].rsplit('.', 1)[0]
    with ThreadPoolExecutor(64) as p: near = [a for a, ok in zip([f'{net}.{i}' for i in range(1, 255)], p.map(there, [f'{net}.{i}' for i in range(1, 255)])) if ok and a != c['at']]
    for a in near:
        try: l = Link(a, c['code']); c['at'] = a; save(c); print(f'(it is at {a} now)', file=sys.stderr); return l
        except (OSError, InvalidTag): pass
    sys.exit(f"{c['at']} does not answer: {why}. Is it on, on the same network, and does testlink there say that the link is on?")
def save(c): CFG.parent.mkdir(parents=True, exist_ok=True); CFG.touch(0o600); CFG.chmod(0o600); CFG.write_text(json.dumps(c))
def main(a):
    def opt(n, d): return (a.pop(a.index(n) + 1), a.remove(n))[0] if n in a else d
    wait, until = float(opt('--wait', 60)), opt('--until', '$ '); op = a.pop(0) if a else ''
    if op == 'pair' and len(a) == 2: Link(a[0], a[1]).status(); save({'at': a[0], 'code': plain(a[1])}); print('Paired.'); op = 'status'; a = []
    if op not in ('status', 'run', 'keys', 'click', 'move', 'wheel', 'shot', 'log', 'get', 'put', 'update', 'unlock', 'restart'): sys.exit(__doc__)
    l = connect()
    if op == 'status': [print(f'{k:10}{v}') for k, v in l.status().items()]
    elif op == 'run': print(l.run(' '.join(a), until, wait))
    elif op == 'keys': l.keys(' '.join(a))
    elif op == 'click': l.click(*map(int, a))
    elif op == 'move': l.move(*map(int, a))
    elif op == 'wheel': l.move(int(a[0]), int(a[1]), 0, int(a[2]))
    elif op == 'shot': print(l.shot(a[0] if a else 'shot.png'))
    elif op == 'log': print(l.text())
    elif op == 'get': pathlib.Path(a[1]).write_bytes(l.get(a[0]))
    elif op == 'put': l.put(a[1], pathlib.Path(a[0]).read_bytes())
    elif op == 'unlock': l.ask('U')
    elif op == 'restart': l.restart()
    elif op == 'update':
        l.put('/home/test.pack', pathlib.Path(a[0]).read_bytes()); print('copied'); l.run('update file /home/test.pack', '(y/n) ', 60); t = l.run('y', '$ ', 600); print(t); l.run('rm -f /home/test.pack')
        if 'is ready as snapshot' in t: l.restart(); time.sleep(5); l = connect(240); print('It runs again: version', l.status()['version'])
if __name__ == '__main__':
    try: main(sys.argv[1:])
    except (Refused, TimeoutError, ConnectionError) as x: sys.exit(f'{type(x).__name__}: {x}')
