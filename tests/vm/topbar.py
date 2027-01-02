#!/usr/bin/env python3
"""The top bar: right-click or click on a part opens its menu, and the power window.   tests/vm/topbar.py"""
import re, sys
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); v.run('clear', '$ '); time.sleep(1)
def ev(*e): v.cmd('input-send-event', events=list(e))
def rel(dx, dy):
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); ev(*[{'type': 'rel', 'data': {'axis': x, 'value': n}} for x, n in (('x', a), ('y', b))]); dx -= a; dy -= b; time.sleep(.02)
def arrow(): v.shot('tb_arrow'); p = Image.open(B/'tb_arrow.png').convert('RGB').load(); xs = [(x, y) for y in range(0, 1040) for x in range(0, 1920) if p[x, y] == (0xff, 0x6a, 0x1a) and not (y < 20 and 1620 <= x < 1630)]; return min(xs, key=lambda q: q[0] + q[1]) if len(xs) > 60 else None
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
to(191 - 1, 0); is_(btn('left'), 'the power window'); v.shot('tb_power'); is_(keys('right', 'right', 'esc')); is_(btn('right'), 'the power window'); is_(keys('l', 'esc'))
to(167, 0); r = btn(); assert re.match(r'\w+day \d+ \w+ 20\d\d', r[0]), r; ok('clock: ' + r[0]); v.shot('tb_clock'); is_(btn())                                 # again: closes it
to(145, 0); r = btn(); assert r[0].startswith('Processor'), r; v.shot('tb_load'); is_(keys('down', 'down', 'ret'), 'picks Speed: quiet and cool', 'power quiet: 0'); btn(); v.shot('tb_load2'); is_(keys('esc'))
to(138, 0); is_(btn(), 'Bluetooth'); v.shot('tb_bt'); to(145, 11.2); m = len(v.text()); btn('left'); time.sleep(3); v.shot('tb_bt2'); assert 'no Bluetooth chip found' in v.text()[m:]; ok('looking for devices, with the mouse: this PC has no chip, and it says so'); keys('up', 'ret'); time.sleep(1); v.shot('tb_bt3'); is_(keys('esc')); to(131, 0); is_(btn(), 'CABLE'); v.shot('tb_net'); is_(keys('down', 'ret'), 'picks Firewall', 'firewall off: 0'); btn(); is_(keys('down', 'ret'), 'picks Firewall', 'firewall on: 0')
btn(); m = len(v.text()); keys('ret'); time.sleep(1); assert 'gateway' in v.text()[m:]; ok('details, in the terminal'); btn(); is_(keys('up', 'down', 'down', 'down', 'down', 'ret'), 'picks Network settings ...'); time.sleep(.4); v.shot('tb_settings'); v.key('f1')
to(60, 0); is_(btn(), 'New terminal'); v.shot('tb_bar'); to(62, 5); btn('left'); time.sleep(.3); v.shot('tb_picked')
to(60, 0); btn(); to(100, 30); is_(btn('left')); v.key('f1'); ok('a click beside it closes it'); v.key('f3'); time.sleep(.4); to(60, 0); btn(); v.shot('tb_edit'); is_(keys('esc'))
v.key('f1'); is_(keys(('meta_l', 'p')), 'the power window'); is_(keys('esc')); v.key('meta_l', 'spc'); time.sleep(.4); v.type('sleep'); time.sleep(.6); v.shot('tb_search'); is_(keys('ret'), 'the power window'); keys('esc')
v.run("echo hei > /home/a.txt", '$ '); v.run('edit /home/a.txt'); time.sleep(1); v.type('xyz'); keys(('meta_l', 'p')); is_(keys('r')); v.shot('tb_unsaved'); is_(keys('esc')); ok('unsaved changes: asks again'); v.key("ctrl", "s"); time.sleep(1); v.shot("tb_saved"); v.key("f1")
m = len(v.text()); is_(keys(('meta_l', 'p'), 'r')[:2], 'the power window', 'RESTART'); time.sleep(3); v.skip = False; v.wait('READY', 120) if 'READY' not in v.text()[m:] else None; time.sleep(4); ok('restart')
v.key('meta_l', 'p'); time.sleep(.5); v.key('s'); time.sleep(12); assert v.p.poll() is not None, 'still on after sleep'; ok('sleep switches it off')
print('ALL PASSED')
