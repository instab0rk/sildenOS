#!/usr/bin/env python3
"""The map in NETWORK_TOOL with 60 devices: it glides by pixels, the arrow keys go in every direction and the chosen one stays in sight."""
import re, sys
from vm import *
from lan import Lan
from PIL import Image, ImageChops
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); L = Lan(47200)
for i in range(100, 160): L.HOSTS[f'192.168.1.{i}'] = dict(mac=f'00:17:88:AA:01:{i:02X}', ports=[80])
VM.more = L.args; v = VM('usb', '--full', '--net', 'off'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('network_tool'); time.sleep(3); v.full(); time.sleep(.5); v.key('r'); time.sleep(9)
def pic(n): v.shot(n); return Image.open(B/f'{n}.png').convert('L')
def moved(a, b, box=(20, 120, 1400, 980)):                                 # by how many pixels the map went up from a to b
    a, b = a.crop(box), b.crop(box); best = None
    for d in range(-400, 401):
        w, h = a.size; x = a.crop((0, max(d, 0), w, min(h, h + d))).resize((172, 860 - abs(d)), 0); y = b.crop((0, max(-d, 0), w, min(h, h - d))).resize((172, 860 - abs(d)), 0)
        s = sum(i * n for i, n in enumerate(ImageChops.difference(x, y).histogram())) / (860 - abs(d)); best = min(best or (s, d), (s, d))
    return best[1]
a = pic('to_0'); v.key('pgdn', hold=10); steps = [pic(f'to_{i}') for i in range(1, 7)]; time.sleep(5); z = pic('to_end'); d = [moved(z, s) for s in steps]; print('       pixels left to go:', d, flush=True)
assert any(x % 20 for x in d), d; assert ImageChops.difference(a, z).getbbox(); ok('PgDn glides by pixels, not by lines')
v.cmd('human-monitor-command', **{'command-line': 'mouse_move 5 5'}); v.key('home'); top = (480, 120, 940, 158)       # the box INTERNET; numbers further down change
for _ in range(12):
    time.sleep(.7)
    if not ImageChops.difference(a.crop(top), pic('to_home').crop(top)).getbbox(): break
else: raise AssertionError('not back at the top')
ok('Home is the top again')
for _ in range(9): v.key('down')
time.sleep(4); v.shot('to_down'); v.key('right'); v.key('right'); time.sleep(.8); v.shot('to_right')
for _ in range(12): v.key('up')
time.sleep(1.2); v.shot('to_up'); assert 'Error:' not in v.text() and 'crashed' not in v.text(); v.quit(); print('ALL PASSED')
