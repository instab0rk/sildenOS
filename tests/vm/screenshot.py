#!/usr/bin/env python3
"""Pictures of the screen: all of it, a file of your choice, a part.   tests/vm/screenshot.py"""
import re, sys
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(1)
src = (ROOT/'tests/vm/topbar.py').read_text(); exec('def ev(' + src.split('def ev(')[1].split('def btn(')[0])           # the pointer: ev(), rel(), arrow(), to()
def click(b='left'):
    for d in (True, False): ev({'type': 'btn', 'data': {'down': d, 'button': b}}); time.sleep(.12)
    time.sleep(.6)
def out(cmd, w='$ '): m = len(v.text()); v.run(cmd, w); w != '$ ' and v.wait('$ '); time.sleep(.3); return re.sub('\x01.', '', v.text()[m:])
def px(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
def fetch(path):
    """a file from the stick, once the machine is off"""
    off = subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout; off = int(re.search(r'First sector: (\d+)', off)[1]) * 512
    o = B/Path(path).name; subprocess.run(['mcopy', '-o', '-i', f'{B/"usb.img"}@@{off}', '::' + path, str(o)], check=True); return Image.open(o).convert('RGB')
from pathlib import Path

def shot(f): m = len(v.text()); f(); v.wait('screenshot: /', 30); time.sleep(.6); r = re.search(r'screenshot: (\S+), (\d+) x (\d+), (\d+) ms', v.text()[m:]); return r[1], int(r[2]), int(r[3]), int(r[4])
v.key('f3'); time.sleep(1); v.key('f1'); time.sleep(1); whole = px('nt_screen'); full = shot(lambda: v.key('print')); print('      ', full); v.shot('nt_saved'); ok('Print Screen')
time.sleep(8); byname = shot(lambda: v.run('screenshot /home/x.png')); assert byname[0] == '/home/x.png'; time.sleep(8); again = shot(lambda: v.key('meta_l', 's')); assert again[0] != full[0]; time.sleep(8)
to(3, 1); m = len(v.text()); v.key('shift', 'print'); v.wait('screenshot: a part'); time.sleep(.6); v.shot('nt_area0')
def frame(): ev({'type': 'btn', 'data': {'down': True, 'button': 'left'}}); time.sleep(.2); rel(300, 180); time.sleep(.4); v.shot('nt_area1'); ev({'type': 'btn', 'data': {'down': False, 'button': 'left'}})
part = shot(frame); print('      ', part); assert 200 < part[1] < 900 and 100 < part[2] < 600; ok('a frame around a part'); v.shot('nt_part')
v.key('meta_l', 'shift', 's'); v.wait('screenshot: a part'); time.sleep(.3); n = v.text().count('screenshot: /'); v.key('esc'); time.sleep(.5); assert v.text().count('screenshot: /') == n; assert 'hei' in out('echo hei'); ok('Esc: none, and everything goes on')
v.run('poweroff now'); v.p.wait(30)
i = fetch(full[0]); assert i.size == (full[1], full[2]); w = whole.crop((0, 40, i.size[0], i.size[1] - 40)); j = i.crop((0, 40, i.size[0], i.size[1] - 40)); same = sum(x == y for x, y in zip(w.get_flattened_data(), j.get_flattened_data())) / (w.size[0] * w.size[1]); print('       the same as the screen:', round(same, 4)); assert same > .995; ok('the picture is what was on the screen')
p = fetch(part[0]); assert p.size == (part[1], part[2]) and len(p.getcolors(1 << 24)) > 3; ok('the part'); print('ALL PASSED')
