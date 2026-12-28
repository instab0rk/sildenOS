#!/usr/bin/env python3
"""Going from one workspace to another: Start+Ctrl+Shift+arrows, the keys for keyboards without Start, the numbers in the top bar; the pictures slide. What is on them: tiles.py."""
import re, sys
from PIL import Image, ImageChops
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb', '--full', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
clean = lambda s: re.sub('\x01.', '', s)
def go(*k): m = len(v.text()); v.key(*k); time.sleep(.6); return ''.join(re.findall(r'workspace: (\d)', clean(v.text()[m:]))[-1:])
S = ('meta_l', 'ctrl', 'shift')
assert go(*S, 'right') == '2' and go(*S, 'right') == '1' and go(*S, 'left') == '2'; v.shot('ws_empty'); ok('one in use and an empty one')
v.key('f2'); time.sleep(.5); assert [go(*S, 'right') for _ in range(3)] == ['3', '1', '2']; ok('a program there: one more')
assert [go('ctrl', 'pgdn'), go('ctrl', 'pgdn'), go('ctrl', 'pgup'), go('ctrl', 'shift', 'right'), go('ctrl', 'shift', 'left')] == ['3', '1', '3', '1', '3']; ok('without the Start key')
assert [go(*S, 'down'), go(*S, 'up'), go('meta_l', '7'), go('meta_l', '1')] == ['1', '3', '7', '1']; ok('up and down, and by number')
m = len(v.text()); v.run('video', 'video fast'); t = clean(v.text()[m:]); n = re.search(r'workspaces +(\d+) pictures, ([\d.]+) ms', t); assert n and int(n[1]) >= 2, t; print(n[0]); ok('the pictures slide')
def pic(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB').crop((0, 20, 1920, 1060))
a = pic('ws_a'); go('meta_l', '2'); b = pic('ws_b'); go('meta_l', '1'); c = pic('ws_c'); assert ImageChops.difference(a, b).getbbox() and not ImageChops.difference(a, c).getbbox(); ok('afterwards the screen is exactly as before')
def rel(dx, dy): v.cmd('input-send-event', events=[{'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}}]); time.sleep(.03)
for _ in range(16): rel(-120, -120)
top = Image.open(B/'ws_c.png').convert('RGB').crop((0, 0, 700, 20)); xs = [x for x in range(10, 700, 10) if sum(top.getpixel((x+1, 3))) > 500]; at = max(xs) + 25      # the bright number is this one, the next one is beside it
for _ in range(at // 3): rel(4, 0)
rel(0, 6); m = len(v.text()); [v.cmd('input-send-event', events=[{'type':'btn','data':{'down':d,'button':'left'}}]) or time.sleep(.05) for d in (True, False)]; time.sleep(.7); v.shot('ws_bar'); assert 'workspace: 2' in clean(v.text()[m:]), (xs, at); ok('a click on a number in the top bar')
v.key('meta_l', '1'); time.sleep(.4); v.run('echo fine', 'fine'); v.quit(); print('ALL PASSED')
