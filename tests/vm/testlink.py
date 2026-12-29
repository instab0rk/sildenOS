#!/usr/bin/env python3
"""The test link: off until it is asked for, closed to who does not know the code, and what tools/testlink.py can do with it: typing, pointing, pictures, files,
the login, a restart and a new build.   tests/vm/testlink.py       Needs python3-cryptography."""
import hashlib, random, re, shutil, socket, struct, sys, tempfile
from PIL import Image, ImageChops
from vm import *
sys.path.insert(0, str(ROOT/'tools')); import testlink; from testlink import Link, Refused
def ok(s): print('  ok  ', s, flush=True)
def fails(f, *kinds):
    try: f()
    except kinds as x: return x
    raise AssertionError('that should not have worked')
P = 14747; VM.more = ['-netdev', f'user,id=n0,hostfwd=tcp:127.0.0.1:{P}-:4747', '-device', 'virtio-net-pci,netdev=n0']; NO = (OSError, ConnectionError)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--net', 'off'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('testlink on', 'Not in safe mode'); v.wait('$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 400); v.wait('$ '); v.quit()
def start(): v = VM('disk', '--net', 'off', '--mem', '2000'); v.wait('READY', 120); v.wait('NET online', 60); return v
def code(): return re.findall(r'code +(?:\x01.)*([A-Z2-9]{5}(?:-[A-Z2-9]{5}){3})', v.text())[-1]
v = start(); v.run('keymap us', '$ '); fails(lambda: Link('127.0.0.1', 'A' * 20, P, 3), *NO); v.run('testlink', 'Nobody can reach'); v.wait('$ '); v.run('testlink new', 'It is off'); v.wait('$ '); ok('off at first: nobody gets an answer')
v.run('testlink on', 'It stays on after a restart'); v.wait('$ '); C = code(); L = Link('127.0.0.1', C, P); q = L.status(); assert q['locked'] == '0' and q['login'] == '0', q; ok('with the code: ' + ' '.join(q.values())); time.sleep(1); v.shot('tl_on')
for bad in ('A' * 20, C[:-1] + ('B' if C[-1] == 'A' else 'A')): fails(lambda: Link('127.0.0.1', bad, P), *NO)
v.wait('does not know the code'); ok('another code gets no answer')
# what a stranger can send: noise, a recorded greeting, and a right one followed by something forged
r = random.Random(3)
for i in range(30): c = socket.create_connection(('127.0.0.1', P)); c.settimeout(3); c.sendall((b'SLDNLNK1' if i & 1 else b'') + r.randbytes(r.choice((1, 64, 72, 5000)))); c.close()
sent = []
def spy(host, *a, **k):
    c = old(host, *a, **k); w = c.sendall
    class C:
        def __getattr__(s, n): return getattr(c, n)
        def sendall(s, d): sent.append(bytes(d)); w(d)
    return C()
old = socket.create_connection; socket.create_connection = spy; l2 = Link('127.0.0.1', C, P); l2.run('echo recorded'); socket.create_connection = old
c = old(('127.0.0.1', P)); c.settimeout(3); m = len(v.text()); c.sendall(b''.join(sent)); time.sleep(1.5); a = c.recv(9999); assert len(a) == 64, len(a); assert 'recorded' not in v.text()[m:]; ok('a recording played back does nothing')
l3 = Link('127.0.0.1', C, P); h = struct.pack('<I', 9); l3.c.sendall(h + bytes(25)); fails(lambda: l3.read(1), *NO); l3 = Link('127.0.0.1', C, P); l3.c.sendall(b'\xff\xff\xff\x7f'); fails(lambda: l3.read(1), *NO)
L = Link('127.0.0.1', C, P); L.status(); ok('noise and forged messages end only their own connection')
t = L.run('echo from afar'); assert 'from afar' in t, t; t0 = time.time(); [L.status() for _ in range(50)]; print('       50 questions: %.2f s' % (time.time() - t0)); t = L.run('ls /'); assert 'system' in t, t; ok('types a command and reads what it wrote')
v.cmd('screendump', filename=str(B/'tl_vm.png'), format='png'); t0 = time.time(); L.shot(B/'tl_link.png'); dt = time.time() - t0; a, b = Image.open(B/'tl_vm.png').convert('RGB'), Image.open(B/'tl_link.png').convert('RGB')
b = b.crop((0, 0, *map(min, a.size, b.size))); d = ImageChops.difference(a.crop((0, 0, *b.size)), b).convert('L').point(lambda x: 255 * (x > 30)); n = sum(1 for x in d.getdata() if x); assert n < 40000, n; ok(f'its picture is the picture on the screen ({b.size}, {dt:.1f} s, {n} pixels differ)')
L.keys('{logo+space}'); L.wait('', 1); time.sleep(1); L.shot(B/'tl_search.png'); L.keys('{esc}'); time.sleep(.5); w, h = map(int, L.status()['screen'].split('x')); L.click(w - 12, 8); time.sleep(1); L.shot(B/'tl_click.png'); L.keys('{esc}'); time.sleep(.5); ok('Start+Space, and a click on the power button')
D = r.randbytes(5 << 20) + b'end'; t0 = time.time(); L.put('/home/big.bin', D); t1 = time.time(); assert L.get('/home/big.bin') == D; ok(f'5 MB there in {t1 - t0:.1f} s and back in {time.time() - t1:.1f} s'); L.put('/home/one.txt', b'x'); assert L.get('/home/one.txt') == b'x'
x = fails(lambda: L.get('/home/none'), Refused); fails(lambda: L.ask('P', struct.pack('<I', 77) + b'/home/hole\0abc'), Refused); fails(lambda: L.ask('G', b'\0\0\0\0noslash\0'), Refused); fails(lambda: L.ask('G', b'\0\0\0\0/open'), Refused); fails(lambda: L.ask('?'), Refused); L.status(); ok(f'wrong questions get a sentence: {x}')
# a password: the link is no way round it
v.skip = False; v.run('user new'); v.wait('LOGIN form'); v.type('tester\n'); time.sleep(.3); v.type('geheim1\n'); time.sleep(.3); v.type('geheim1\n'); v.wait('LOGIN ok', 30); time.sleep(1); L.keys('{logo+l}'); v.wait('LOGIN locked'); time.sleep(.5)
assert L.status()['locked'] == '1'
for f in (lambda: L.get('/home/one.txt'), lambda: L.put('/home/one.txt', b'y'), L.text, lambda: L.ask('U'), lambda: L.ask('R')): fails(f, Refused)
L.shot(B/'tl_lock.png'); L.type('wrong\n'); v.wait('wrong password'); time.sleep(.3); L.type('geheim1\n'); v.wait('LOGIN ok'); assert L.get('/home/one.txt') == b'x'; ok('locked: only what somebody in front of it can do')
t = L.run('testlink on login'); assert 'without the password' in t and C in t, t; L.keys('{logo+l}'); v.wait('LOGIN locked'); L.ask('U'); v.wait('LOGIN ok'); ok('testlink on login: it may unlock')
# it is still there after a restart, and gives way to a new build
def again():
    e = time.time() + 150
    while time.time() < e:
        try: return Link('127.0.0.1', C, P, 3)
        except OSError: time.sleep(1)
    raise SystemExit('it did not come back\n' + v.text()[-1500:])
def back():
    global L; time.sleep(4); L = again(); e = time.time() + 60
    while L.status()['locked'] == '0' and time.time() < e: time.sleep(.5)
    L.ask('U'); time.sleep(2); assert L.status()['locked'] == '0'; return L.status()
L.restart(); q = back(); assert q['login'] == '1'; ok('after a restart it is on again, and the PC can be opened')
V = q['version']; a, b = V.split('.'); V1 = f'{a}.{int(b) + 1}'; T = pathlib.Path(tempfile.mkdtemp(prefix='silden-link.')); W = T/'w'; shutil.copytree(ROOT, W, symlinks=True, ignore=lambda d, n: [x for x in n if x in ('build', '.git', '__pycache__')]); (W/'build').mkdir(); shutil.copy(B/'tcc-host', W/'build/tcc-host')
for f in ('src/kernel/kernel.h', 'src/boot/loader.c', 'CHANGES.md'): (W/f).write_text((W/f).read_text().replace(V, V1))
subprocess.run(['./build.sh'], cwd=W, check=True, stdout=subprocess.DEVNULL); subprocess.run(['tools/release.py', '--pack', str(T/'p')], cwd=W, check=True)
t0 = time.time(); L.put('/home/test.pack', (T/'p').read_bytes()); print('       the pack is there after %.1f s' % (time.time() - t0)); L.put('/home/bad.pack', (T/'p').read_bytes()[:300000]); t = L.run('update file /home/bad.pack', '(y/n) '); t = L.run('y', '$ ', 200); assert 'Nothing was changed' in t, t; t = L.run('update file /home/none', '$ '); assert 'no file' in t, t
t = L.run('update file /home/test.pack', '(y/n) '); t = L.run('y', '$ ', 600); assert f'Version {V1} is ready as snapshot' in t, t; L.restart(); q = back(); assert q['version'] == V1, q; shutil.rmtree(T); ok(f'a build from here runs there: {V1}')
v.run('testlink new', 'It stays on'); v.wait('$ '); fails(L.status, *NO); fails(lambda: Link('127.0.0.1', C, P, 3), *NO); C2 = code(); assert C2 != C; L = Link('127.0.0.1', C2, P); L.status(); ok('testlink new: the old code is worth nothing')
v.run('testlink off', 'Nobody can reach'); v.wait('$ '); fails(L.status, *NO); fails(lambda: Link('127.0.0.1', C2, P, 3), *NO); v.run('ls /system', '$ '); assert 'testlink.key' not in v.text()[v.text().rfind('ls /system'):]; assert 'KERNEL PANIC' not in v.text(); ok('testlink off: nobody gets an answer'); v.quit(); print('ALL PASSED')
