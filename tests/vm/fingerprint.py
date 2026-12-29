#!/usr/bin/env python3
"""The fingerprint reader (src/kernel/fingerprint.c), with one made of Python. Needs a QEMU with usb-redir, and a build with -DBT_OWN=16 in src/build.lst (see bluetooth.py).   tests/vm/fingerprint.py"""
import re, sys
from vm import *
from btchip import Chip, Dev
from fpchip import Reader
import numpy as np
sys.path.insert(0, str(ROOT/'tests/host')); import fpmatch_test as F
def ok(s): print('  ok  ', s, flush=True)
def said(cmd, end='$ ', t=60): n = len(v.text()); v.run(cmd); time.sleep(.6); v.mark = n + len(cmd); v.wait(end, t); return re.sub('\x01.', '', v.text()[n:])
def until(f, what, t=30):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.1)
    v.shot('timeout'); print(v.text()[-3000:]); v.quit(); raise SystemExit('waited for: ' + what)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); a, b = str(B/'bt.sock'), str(B/'fp.sock'); [pathlib.Path(p).unlink(missing_ok=True) for p in (a, b)]
K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); c = Chip(a, [K]); f = Reader(b)
VM.more = ['-device', 'qemu-xhci,id=x2,addr=0x10', '-chardev', f'socket,id=fp,path={b}', '-device', 'usb-redir,chardev=fp,bus=x2.0', '-chardev', f'socket,id=bt,path={a}', '-device', 'usb-redir,chardev=bt,bus=x2.0']
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 150); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ ')
t = said('fingerprint report'); assert 'level     1f' in t or 'level     20' in t, t; assert t.count('picture   ') == 5 and 'a finger' not in t, t; assert not f.errors, f.errors; ok('the reader is started, finds its level and gives pictures')
t = said('bluetooth report'); assert '0e8d:7961' in t and 'address   01:02' in t, t; t = said('fingerprint report'); assert t.count('picture   ') == 5 and f.frames >= 16 and not f.errors, (t, f.errors); ok('Bluetooth at the same controller, both at once')
said('bluetooth off'); t = said('fingerprint report'); assert t.count('picture   ') == 5, t; said('bluetooth on'); time.sleep(3); t = said('bluetooth report'); assert 'address   01:02' in t, t; ok('Bluetooth off and on again, the reader does not notice')
rg = np.random.default_rng(5); fld = F.field(rg); mine = F.grow(fld, rg); twin = F.grow(fld, rg)
def lay(fin, t=1.2): f.finger = [int(q) - 94 for q in (F.press(fin, rg, .6).astype(int) - F.PAT).round().astype(int).flatten()]; time.sleep(t); f.finger = None; time.sleep(.35)
v.run('user new'); time.sleep(1); [(v.type(x), v.key('ret'), time.sleep(.3)) for x in ('kari', 'fjord7', 'fjord7')]; v.wait('Welcome', 60); v.wait('$ ')
v.run('fingerprint add Thumb'); time.sleep(1.5); v.shot('fp_confirm'); v.type('fjord7'); v.key('ret'); v.wait('12 times', 60)
time.sleep(.5); v.shot('fp_add')
time.sleep(2.5); v.shot('fp_alive'); assert (B/'fp_add.png').read_bytes() != (B/'fp_alive.png').read_bytes(), 'the clock stands still while it waits for a finger'
for k in range(30):
    n = len(v.text()); lay(mine); time.sleep(.6)
    if 'is kept' in v.text(): break
v.wait('Thumb is kept', 10); v.wait('$ '); assert 'Thumb' in said('fingerprint'); t = said('cat /system/fingers')[:300]; assert 'only the fingerprint reader' in t, t; ok(f'a finger is added in {k + 1} touches, after the password, and the file is sealed')
v.run('fingerprint test', 'ends it'); 
def seen(fin):
    n = len(v.text()); lay(fin); until(lambda: 'edge' in v.text()[n:], 'a result'); time.sleep(.5)
n = len(v.text()); [seen(mine) for _ in range(5)]; m = len(v.text()); [seen(twin) for _ in range(4)]; v.key('esc'); v.wait(' of 9 known'); time.sleep(1); t = re.sub('\x01.', '', v.text()[n:m]); u = re.sub('\x01.', '', v.text()[m:]); print(t, u)
assert 5 - t.count('unknown') >= 3 and u.count('unknown') == 4, t + u; ok('its own touches are known, those of a finger with the same pattern are not')
def locked(): return v.text().rfind('LOGIN locked') > max(v.text().rfind('LOGIN ok'), v.text().rfind('LOGIN left'))
def lock(): v.run('lock'); until(locked, 'the lock'); time.sleep(2)
lock(); v.shot('fp_lock'); lay(twin, 3); assert locked(); v.shot('fp_wrong'); assert 'not known' in v.text()[-600:]
for _ in range(4):
    if locked(): lay(mine, 3)
until(lambda: not locked(), 'the finger opens the lock', 5); ok('the lock: a stranger stays out, the finger opens it')
lock()
for _ in range(5): n = len(v.text()); lay(twin, 2.5); until(lambda: 'not known' in v.text()[n:], 'a refusal'); time.sleep(.5)
lay(mine, 3); assert locked(), 'after five strangers'; v.type('fjord7'); v.key('ret'); until(lambda: not locked(), 'the password'); ok('after five strangers only the password opens it')
f.mute = True; t = said('fingerprint report'); assert 'no picture comes' in t or 'does not answer' in t, t; ok('a reader that says nothing any more holds nobody up'); f.mute = False
v.run('reboot'); v.wait('LOGIN locked', 150); time.sleep(3); lay(mine, 3); lay(mine, 3); assert locked(), 'a finger opened it right after the start'; v.type('fjord7'); v.key('ret'); until(lambda: not locked(), 'the password'); time.sleep(3); lock()
for _ in range(5):
    if locked(): lay(mine, 3)
assert not locked(); ok('after a start the password comes first, then the finger does'); assert 'gone' in said('fingerprint remove 1') and 'No finger' in said('fingerprint'); assert not f.errors, f.errors; v.quit(); print('ALL PASSED')
