#!/usr/bin/env python3
"""The menu of the right mouse button in FILES, with a USB drive: unpack, copy and paste, pack, undo, eject.   tests/vm/filemenu.py"""
import re, sys, zipfile
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
img = B/'fm.img'; img.unlink(missing_ok=True); f = open(img, 'wb'); f.truncate(100 << 20); f.close(); subprocess.run(['mkfs.vfat', '-F32', '-n', 'STICK', str(img)], check=True, capture_output=True)
with zipfile.ZipFile(B/'a.zip', 'w', zipfile.ZIP_DEFLATED) as z: z.writestr('one.txt', 'one\n' * 900); z.writestr('sub/two.txt', 'two')
(B/'b.txt').write_text('bee'); [subprocess.run(['mcopy', '-i', str(img), str(B/n), '::' + n], check=True) for n in ('a.zip', 'b.txt')]
VM.more = ['-device', 'qemu-xhci,id=x9', '-blockdev', f'driver=raw,node-name=s,file.driver=file,file.filename={img}', '-device', 'usb-storage,bus=x9.0,drive=s,id=us']
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.mark = 0; v.wait('drives: STICK', 20); time.sleep(3); v.run('keymap us', '$ '); time.sleep(1)
def ev(*e): v.cmd('input-send-event', events=list(e))
def rel(dx, dy):
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); ev(*[{'type': 'rel', 'data': {'axis': x, 'value': n}} for x, n in (('x', a), ('y', b))]); dx -= a; dy -= b; time.sleep(.02)
def arrow(): v.shot('fm_arrow'); p = Image.open(B/'fm_arrow.png').convert('RGB').load(); xs = [(x, y) for y in range(60, 1000) for x in range(0, 1920) if p[x, y] == (0xff, 0x6a, 0x1a) and not (y < 20 and 1620 <= x < 1630)]; return min(xs, key=lambda q: q[0] + q[1]) if len(xs) > 60 else None
def to(col, row):
    rel(1, 1); rel(-1, -1)
    for _ in range(20):
        time.sleep(.2); a = arrow()
        if not a: rel(-40, 3); continue
        dx, dy = col * 10 + 5 - a[0], row * 20 + 8 - a[1]
        if abs(dx) <= 4 and abs(dy) <= 7: return
        rel(dx if abs(dx) > 40 else int(dx / 1.4) or (dx > 0) - (dx < 0), dy if abs(dy) > 40 else int(dy / 1.4) or (dy > 0) - (dy < 0))
    raise SystemExit(f'could not reach {col},{row}: {a}')
def btn(b='right'):
    m = len(v.text())
    for d in (True, False): ev({'type': 'btn', 'data': {'down': d, 'button': b}}); time.sleep(.12)
    time.sleep(.5); return re.findall(r'(?:menu|settings): (.+)', v.text()[m:])
def keys(*k):
    m = len(v.text())
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.15)
    time.sleep(.5); return re.findall(r'(?:menu|settings): (.+)', v.text()[m:])
def is_(got, *want): assert got == list(want), (got, want); print('  ok  ', '; '.join(want), flush=True)
def choose(steps, name):
    m = len(v.text())
    for _ in range(steps): v.key('down'); time.sleep(.05)
    v.key('ret'); time.sleep(.6); got = re.findall(r'menu: picks (.+)', v.text()[m:]); assert got == [name], (got, name); ok(name)
def ls(p, *want):
    v.key('f1'); time.sleep(.4); v.run('ls ' + p, '$ '); time.sleep(.3); t = v.text()[v.text().rfind('ls ' + p):]; assert all(w in t for w in want), (want, t); return t
v.run('files /usb/STICK'); time.sleep(1.5); v.full(); v.shot('fm_1')
to(20, 4); is_(btn(), 'a.zip'); v.shot('fm_menu'); choose(0, 'Unpack into a folder'); v.wait('jobs: Unpacked into /usb/STICK/a', 10); ls('/usb/STICK/a', 'one.txt', 'sub/'); v.key('f2'); time.sleep(3); v.shot('fm_done')
to(20, 4); is_(btn(), 'a'); choose(1, 'Copy'); v.key('h'); time.sleep(1); to(20, 40); is_(btn(), 'Paste'); choose(0, 'Paste'); v.wait('jobs: Copied a', 10); ls('/home/a/sub', 'two.txt'); v.key('f2'); time.sleep(3); v.key('ctrl', 'z'); time.sleep(1); assert 'one.txt' not in ls('/home/a'); ok('and taken back')
v.key('f2'); time.sleep(.5); v.key('u'); time.sleep(1); to(20, 6); is_(btn(), 'b.txt'); choose(5, 'Rename ...'); v.key('backspace'); v.key('m'); v.key('ret'); time.sleep(1); ls('/usb/STICK', 'b.txm'); v.key('f2'); time.sleep(.5); is_(keys('home', 'm'), 'a'); choose(3, 'Pack as a zip file'); v.wait('jobs: Packed into /usb/STICK/a-2.zip', 10); time.sleep(2)
to(20, 40); is_(btn(), 'Paste'); is_(btn('left')); is_(btn()[:1], 'Paste'); keys('esc'); m = len(v.text()); is_(btn(), 'Paste'); choose(3, 'Eject STICK'); v.wait('drives: STICK ejected', 5); time.sleep(1); v.shot('fm_out'); v.cmd('device_del', id='us'); time.sleep(2)
r = subprocess.run(['fsck.vfat', '-n', str(img)], capture_output=True, text=True); assert r.returncode == 0, r.stdout; l = subprocess.run(['mdir', '-/', '-b', '-i', str(img), '::'], capture_output=True, text=True).stdout; assert '::/a-2.zip' in l and '::/b.txm' in l, l; ok('fsck finds nothing')
(B/'back.zip').unlink(missing_ok=True); subprocess.run(['mcopy', '-i', str(img), '::a-2.zip', str(B/'back.zip')], check=True); z = zipfile.ZipFile(B/'back.zip'); assert z.testzip() is None and z.read('a/sub/two.txt') == b'two'; v.quit(); print('ALL PASSED')
