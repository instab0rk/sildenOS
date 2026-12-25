#!/usr/bin/env python3
"""Workspaces: Start+Shift+arrows go through the terminals, the browser and what was opened, in that order; Start+Q takes one out; the pictures slide."""
import re, sys
from PIL import Image, ImageChops
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
clean = lambda s: re.sub('\x01.', '', s)
def go(k):                                                         # one step; the name of the tab, from the log line below
    m = len(v.text()); v.key('meta_l', 'shift', k); time.sleep(.5); return re.findall(r'workspace: (\S+)', clean(v.text()[m:]))[-1:]
def walk(k, n): return [x for _ in range(n) for x in go(k)]
assert walk('right', 2) == ['WEB', 'TERMINAL']; ok('at first: the terminals and the browser')
v.key('f3'); time.sleep(.6); v.key('f1'); time.sleep(.5); v.key('f2'); time.sleep(.6); v.key('f1'); time.sleep(.5)
v.run('network_tool'); time.sleep(3); v.key('meta_l', 'd'); time.sleep(.6)
r = walk('right', 5); print(r); assert r[0] == 'WEB' and r[3:] == ['NETWORK_TOOL', 'TERMINAL'] and len(set(r)) == 5, r; ok('then what was opened, in that order')
l = walk('left', 5); assert l == r[3::-1] + ['TERMINAL'], l; ok('and the other way round')
assert walk('down', 1) + walk('up', 1) == ['WEB', 'TERMINAL']; ok('up and down do the same')
walk('left', 1); v.key('meta_l', 'q'); time.sleep(1); assert walk('right', 4) == r[:3] + ['TERMINAL']; ok('Start+Q takes a program out')
walk('left', 1); v.key('meta_l', 'q'); time.sleep(.6); assert walk('right', 3) == r[:2] + ['TERMINAL']; ok('and a part of the system')
m = len(v.text()); v.run('video', 'video fast'); t = clean(v.text()[m:]); n = re.search(r'workspaces +(\d+) pictures, ([\d.]+) ms', t); assert n and int(n[1]) >= 2, t; print(n[0]); ok('the pictures slide')
def pic(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB').crop((0, 20, 1920, 1060))
v.key('meta_l', 'd'); time.sleep(.6); a = pic('ws_a'); v.key('f2'); time.sleep(.7); b = pic('ws_b'); v.key('meta_l', 'd'); time.sleep(.7); c = pic('ws_c'); assert ImageChops.difference(a, b).getbbox() and not ImageChops.difference(a, c).getbbox(); ok('afterwards the screen is exactly as before')
v.run('echo fine', 'fine'); v.quit(); print('ALL PASSED')
