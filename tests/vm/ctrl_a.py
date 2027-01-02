#!/usr/bin/env python3
"""Ctrl+A: the line being typed in the terminal (without the prompt), everything in the editor."""
import re, sys
from PIL import Image
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); clean = lambda s: re.sub('\x01.', '', s)
def lines(): m = len(v.text()); v.key('ret'); time.sleep(.7); return clean(v.text()[m:]).splitlines()
def lit(n):                                                        # cells with a bright background: the empty first pixel column of each cell
    v.shot(n); im = Image.open(B/f'{n}.png').convert('L'); return sum(im.getpixel((x*10, y*20+1)) > 90 for y in range(1, 53) for x in range(1, 191))
b = lit('ca_0'); v.type('echo first words'); v.key('ctrl', 'a'); time.sleep(.4); n = lit('ca_1') - b; assert 14 <= n <= 17, n; ok('the typed line is highlighted, the prompt is not')
v.type('echo new'); r = lines(); assert 'new' in r and not any('first' in l for l in r), r; ok('what is typed takes its place')
v.type('echo gone'); v.key('ctrl', 'a'); v.key('backspace'); v.type('echo kept'); r = lines(); assert 'kept' in r, r; ok('Backspace deletes it')
v.type('echo copied'); v.key('ctrl', 'a'); v.key('ctrl', 'c'); v.key('end'); v.type(' and '); v.key('ctrl', 'v'); r = lines(); assert 'copied and echo copied' in r, r; ok('Ctrl+C copies it, and it stays')
v.type('echo cut'); v.key('ctrl', 'a'); v.key('ctrl', 'x'); v.type('echo '); v.key('ctrl', 'v'); r = lines(); assert 'echo cut' in r, r; ok('Ctrl+X cuts it')
v.type('echo over'); v.key('ctrl', 'a'); v.key('ctrl', 'v'); r = lines(); assert 'cut' in r, r; ok('Ctrl+V takes its place')
v.type('echo undo'); v.key('ctrl', 'a'); v.type('x'); v.key('ctrl', 'z'); r = lines(); assert 'undo' in r, r; ok('Ctrl+Z brings it back')
v.type('cho left'); v.key('ctrl', 'a'); v.key('left'); v.type('e'); r = lines(); assert 'left' in r, r; ok('the left arrow goes to its start')
w = 'echo ' + 'w' * 230; v.type(w); time.sleep(.5); b = lit('ca_2'); v.key('ctrl', 'a'); time.sleep(.4); n = lit('ca_3') - b; assert 233 <= n <= 237, n; v.key('backspace'); v.type('echo short'); r = lines(); assert 'short' in r, r; ok('a line longer than the screen')
v.key('ctrl', 'a'); v.type('echo empty'); r = lines(); assert 'empty' in r, r; ok('nothing typed: nothing happens')
v.type('echo stays'); v.key('ctrl', 'a'); v.key('meta_l', 'ret'); time.sleep(.5); v.key('meta_l', 'left'); time.sleep(.3); v.type('!'); r = lines(); assert 'stays!' in r, r; v.key('meta_l', 'right'); time.sleep(.2); v.key('meta_l', 'q'); time.sleep(.3); ok('another terminal in between: not highlighted any more')
v.run("echo 'one' > /home/a.txt", '$ '); v.run("echo 'two' >> /home/a.txt", '$ '); v.type('edit /home/a.txt\n'); time.sleep(1); v.key('ctrl', 'a'); time.sleep(.3); v.shot('ca_ed'); v.key('ctrl', 'c'); v.key('meta_l', 'd'); time.sleep(.5)
v.type('echo '); v.key('ctrl', 'v'); m = len(v.text()); v.key('ret'); time.sleep(.7); assert 'one; two' in clean(v.text()[m:]), v.text()[m:]; ok('the editor: everything')
v.run('echo fine', 'fine'); v.quit(); print('ALL PASSED')
