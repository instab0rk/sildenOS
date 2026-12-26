#!/usr/bin/env python3
"""The start: from the boot manager's splash screen straight to the finished interface, with no half-drawn screens in between; any
key opens the list of snapshots. Then a pinch: sizes between the font's own ones while the fingers are on the pad."""
import re, atexit, threading, numpy as np
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
def put(l, name): (B/'fin').mkdir(exist_ok=True); (B/'fin'/name).write_text('\n'.join(l) + '\n')
def pinch(name, a, b, hold=5000, end=True):
    l = []; t = 300
    for i in range(61): d = a + (b - a) * i / 60; l.append(f'{t} p {int(5000 - d / 2)},3000 {int(5000 + d / 2)},3000'); t += 10
    for i in range(hold // 10): l.append(f'{t} p {int(5000 - b / 2)},3000 {int(5000 + b / 2)},3000'); t += 10
    put(l + [f'{t} p'], name)
pinch('out', 2000, 2720); pinch('in', 3500, 2700)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1)
subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
def im(n): return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def lit(a): return a.max(2) > 60
def start(tag):
    v = VM('usb', '--full'); kinds = []; n = 0; e = time.time() + 120
    while time.time() < e:
        v.cmd('screendump', filename=str(B/f'b{tag}_{n:03d}.png'), format='png')
        try: a = im(f'b{tag}_{n:03d}')
        except Exception: continue
        if a.shape[1] != 1920: kinds.append('firmware'); continue
        top, mid = lit(a[25:40, :900]).mean(), lit(a[380:540, 600:1320]).mean(); full = top > .1 and lit(a[1040:1060]).mean() > .001 and lit(a[60:1040, 1905:1920]).any()
        kinds.append('interface' if full else 'splash' if mid > .05 and top < .01 else 'dark' if lit(a).mean() < .0005 else 'other'); n += 1
        if kinds.count('interface') > 3: break
    kinds = ['interface' if k == 'other' and i + 1 < len(kinds) and kinds[i + 1] == 'interface' and kinds[i - 1] == 'splash' else k for i, k in enumerate(kinds)]      # one picture taken in the middle of drawing
    out = [k for i, k in enumerate(kinds) if not i or kinds[i - 1] != k]; print('      ', tag, out, len(kinds)); return v, out
v, k = start('a'); v.wait('$ '); time.sleep(1); v.quit()
for key, want in (('spc', 'list'), ('s', 'safe')):
    v = VM('usb', '--full'); e = time.time() + 60
    while time.time() < e:                                             # until the splash screen is there
        v.cmd('screendump', filename=str(B/'key.png'), format='png')
        try: a = im('key')
        except Exception: continue
        if a.shape[1] == 1920 and lit(a[380:540, 600:1320]).mean() > .05 and lit(a[25:40, :900]).mean() < .01: break
    v.key(key); time.sleep(3 if key == 'spc' else 1); v.shot('key_' + want)
    if key == 'spc': a = im('key_list'); assert lit(a[300:800, 500:1500]).any() and 'kernel' not in v.text(); time.sleep(4); assert 'kernel' not in v.text(); v.key('ret'); v.wait('$ ', 60); assert 'Safe mode' not in v.text(); ok('any key at the splash screen: the list, which waits')
    else: v.wait('Safe mode', 60); v.wait('$ '); ok('S: safe mode')
    v.quit()
v, k = start('b'); assert k[-2:] == ['splash', 'interface'] and 'other' not in k[k.index('splash'):], k; ok('splash screen, then the interface, nothing in between'); v.wait('$ '); assert 'touchpad driver' not in v.text(); time.sleep(6); assert 'touchpad driver' in v.text();  v.run('keymap us', '$ ')
v.run('cat /src/kernel/efi.h', '$ '); a = im_ = None
def play(n):                                                           # the picture while the fingers rest, and the one after they let go: wait until each stands still, however slow this PC is
    a0 = pitch(im_shot('z0_' + n)); v.type(f'mouse play /home/fin/{n}\n'); got = []; e = time.time() + 20; last = a0; same = 0
    while time.time() < e and len(got) < 2:
        a = im_shot('z_' + n); p = pitch(a); same = same + 1 if abs(p - last) < .15 else 0; last = p
        if same >= 3 and abs(p - (got[-1][1] if got else a0)) > .3: got.append((a, p)); same = 0
        time.sleep(.1)
    assert len(got) == 2, (a0, [g[1] for g in got]); return got[0][0], got[1][0]
def im_shot(n): v.shot(n); return im(n)
def pitch(a):                                                          # the height of a line, from the picture: how far one has to move it until it fits again
    r = lit(a[200:900, 10:1100]).sum(1).astype(float); r -= r.mean(); f = np.correlate(r, r, 'full')[len(r) - 1:]; return 12 + int(np.argmax(f[12:60]))
def pitch(a):                                                          # to a tenth of a pixel, over ten lines
    r = lit(a[200:900, 10:1100]).sum(1).astype(float); r = np.interp(np.arange(0, 700, .1), np.arange(700), r - r.mean()); fit = lambda p: sum(float(r[:-p * k] @ r[p * k:]) / (len(r) - p * k) for k in (1, 2, 3, 5, 8)); best = max(range(140, 480), key=fit); half = max(range(best // 2 - 3, best // 2 + 4), key=fit); return (half if half >= 140 and fit(half) > .7 * fit(best) else best) / 10      # two lines fit nearly as well as one
m, e = play('out'); print('       while pinching', pitch(m), 'pixels a line, after', pitch(e)); assert 24.5 < pitch(m) < 26 and abs(pitch(e) - 24) < .2; ok('fingers apart: 25 pixels, a size that no font has; let go: 24')
t = v.text(); v.run('font', 'font size'); print('      ', re.findall(r'font size.*', v.text())[-1])
m, e = play('in'); print('       while pinching', pitch(m), 'pixels a line, after', pitch(e)); assert 18 <= pitch(m) < 20 and pitch(e) == 18          # the fingers go from 35 to 27 mm: 24 * 0.77 = 18.5
ok('together: smaller again')
v.run('video', 'video fast'); print('      ', re.findall(r'zooming.*', v.text())[-1]); assert 'CRASH' not in v.text(); v.quit()
print('ALL PASSED')
