#!/usr/bin/env python3
"""Smooth scrolling: with a finger resting in the middle of a line the text stands between two lines, moved by some pixels and
otherwise the same; when the finger is lifted it goes on to a whole line. Terminal, FILES, EDITOR, WEB; both ends; the wheel."""
import re, numpy as np
from vm import *
from PIL import Image
import atexit; atexit.register(lambda: subprocess.run(['pkill', '-9', '-f', 'qemu-system']))
def ok(s): print('  ok  ', s, flush=True)
W, H = 28700, 28700 * 1080 // 1920; U = W / 1920
def rec(name, px, hold=2500, dev='s', x=60, y0=600, ms=600):               # one finger (screen) from y0 by px pixels, then resting
    l = []; t = 1500; n = ms // 10
    for i in range(n + hold // 10): l.append(f'{t} {dev} {int((x + .5) * 10 * U)},{int((y0 + px * min(i, n) / n) * U)}'); t += 10
    l.append(f'{t} {dev}'); (B/'fin').mkdir(exist_ok=True); (B/'fin'/name).write_text('\n'.join(l) + '\n')
rec('down63', 63); rec('up53', -53); rec('up5000', -520, 100, y0=900, ms=200); rec('down5000', 520, 100, y0=300, ms=200); rec('up900', -900, 100, y0=1000, ms=300)
l = []; t = 300
for i in range(300): l.append(f'{t} p 4500,{2000 + i * 8} 6500,{2000 + i * 8}'); t += 10
l.append(f'{t} p'); (B/'fin'/'slow').write_text('\n'.join(l) + '\n')
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenos.iso'), str(B/'usb.img')], check=True)
off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1)
subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); time.sleep(5); v.run('keymap us', '$ '); v.run('theme amber', '$ ')
def grab(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int).max(2) > 110         # letters, without the scan lines' shade
def shift(a, b, box, most=170):                                       # how far b is moved against a, and how many pixels differ then
    x0, y0, x1, y1 = box; A, C = a[y0:y1, x0:x1], b[y0:y1, x0:x1]; h = y1 - y0; best = (10**9, 0)
    for d in range(-most, most + 1):
        n = (A[max(0, -d):h - max(0, d)] ^ C[max(0, d):h - max(0, -d)]).sum() / (h - abs(d)) * h
        if n < best[0]: best = (n, d)
    return best[1], best[0], A.sum()
def play(n): v.run(f'mouse play /home/fin/{n}', '$ ')
TERM = (10, 100, 1540, 1040)
def tab(key): v.key(key); time.sleep(1.2)
for i in range(3): v.run('cat /src/kernel/pointer.c', '$ ', 60)
def ride(name, box, file, lo, hi, key=None, end=False):            # starts the fingers in the terminal, goes to the tab, takes pictures before, while resting, after
    v.type(f'mouse play /home/fin/{file}\n'); time.sleep(.1)
    if key: v.key(key)
    time.sleep(.6); a = grab('s0_' + name); time.sleep(2.0); b = grab('s1_' + name); time.sleep(2.2); c = grab('s2_' + name)
    d, n, all_ = shift(a, b, box); e, m, _ = shift(a, c, box); print(f'       {name}: moved {d} pixels ({n:.0f} of {all_} differ), at rest {e} ({m:.0f})', flush=True)
    assert lo <= d <= hi and n < all_ * .03 + 60, (d, n, all_); assert (e % 20 == 0 or name == 'web') and abs(e - d) <= 10 and m < all_ * .03 + 60, (e, m)
    if key: v.key('f1'); time.sleep(.6)
def play(n, wait): v.type(f'mouse play /home/fin/{n}\n'); time.sleep(1.5 + wait)
for i in range(3): v.run('cat /src/kernel/pointer.c', '$ ', 60)
ride('terminal', (10, 100, 1540, 1040), 'down63', 41, 55); ok('terminal: the text follows by pixels, the line at the edge comes in bit by bit; lifted, it goes on to a whole line')
play('up5000', 3); a = grab('e0'); play('up5000', 1); d, n, all_ = shift(a, grab('e1'), (10, 100, 1540, 900)); assert d % 20 == 0 and n < all_ * .03 + 60, (d, n); ok('the end: it stops there')
v.type('edit /src/kernel/pointer.c\n'); time.sleep(1.5); v.key('f1'); time.sleep(.5); ride('editor', (300, 100, 1880, 960), 'up53', -45, -31, 'f3'); ok('editor')
v.type('files /src/vendor/bearssl\n'); time.sleep(1.5); v.key('f1'); time.sleep(.5); ride('files', (30, 100, 700, 900), 'up53', -45, -31, 'f2'); ok('FILES')
v.type('mkdir /home/t; for x in 1; do\n') if 0 else None
v.type('cat /src/live/web.wren > /home/page.txt\n'); time.sleep(1); v.type('web /home/page.txt\n'); time.sleep(3); v.key('f1'); time.sleep(.5); ride('web', (30, 130, 1540, 1000), 'up53', -45, -31, 'f5'); ok('WEB')
v.run('mouse play /home/fin/slow', '$ ')
frames = []
time.sleep(.8)
for i in range(8): frames.append(grab(f'm{i}')); time.sleep(.12)
steps = [shift(a, b, (10, 100, 1540, 1040))[0] for a, b in zip(frames, frames[1:])]; print('       two fingers, slowly:', steps); assert sum(1 for s in steps if s % 20) >= 4; ok('two fingers on the touchpad: in between the lines all the way')
time.sleep(3); v.key('f1'); a = grab('w0')
for i in range(2): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': x, 'button': 'wheel-up'}} for x in (True, False)])
time.sleep(1.5); d = shift(a, grab('w1'), (10, 100, 1540, 1040))[0]; assert d == 120, d; ok('two notches of the wheel: six lines, on a whole line')
v.run('video', 'video fast'); t = v.text(); print('      ', re.findall(r'scrolling.*', t)[-1]); assert 'CRASH' not in t
v.quit(); print('ALL PASSED')
