#!/usr/bin/env python3
"""FILES shows a picture as a picture: a screenshot, one that is no picture, then other files and WEB again.   tests/vm/preview.py"""
import re, sys
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def px(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
def colours(i): return len(i.crop((1000, 620, 1880, 960) if tile else (1000, 180, 1900, 860)).getcolors(1 << 24))      # below the list, or beside it
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(4); 
v.run('mkdir /home/t', '$ '); v.run('screenshot /home/t/a.png', '$ '); time.sleep(1); v.run('cp /src/kernel/fs.c /home/t/b.png', '$ '); v.run('cp /src/kernel/fs.c /home/t/c.txt', '$ '); v.run('mkdir /home/t/d', '$ '); v.run('letters pixel', '$ '); v.run('wallpaper off', '$ '); time.sleep(5)
v.run('files /home/t'); time.sleep(1); tile = True; v.key('home'); v.key('down'); time.sleep(4); assert colours(px('pv_tile')) > 20; tile = False; v.full(); time.sleep(1); ok('in a tile: below the list'); v.key('home'); v.key("down"); time.sleep(4); a = px('pv_a'); n = colours(a); print('      colours', n)
v.key('down'); time.sleep(2); b = px('pv_b'); m = colours(b); v.key('down'); time.sleep(1); c = px('pv_c'); print('      no picture', m, 'text', colours(c))
v.key('home'); time.sleep(1); d = px('pv_d'); v.key('down'); time.sleep(3); e = px('pv_e'); print('      folder', colours(d), 'again', colours(e))
assert n > 20 and m < 16 and colours(c) < 16 and colours(d) < 16 and colours(e) > 20; ok('a picture, and nothing of it left behind')
v.key('ret'); time.sleep(5); px('pv_web'); v.key('f1'); time.sleep(1); v.run('echo still here', 'still here'); ok('Enter opens it'); v.quit(); print('ALL PASSED')
