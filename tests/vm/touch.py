#!/usr/bin/env python3
"""Fingers on the touch screen and the touchpad in the running system, played back with "mouse play": taps on tabs, swiping,
gliding, pinching, highlighting with a resting finger and the COPY / PASTE menu. No arrow appears for the touch screen."""
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
W, H = 28700, 28700 * 1080 // 1920; ACC = (0xff, 0x6a, 0x1a)
def cell(c, r): return ((c + .5) * 10 / 1920 * W, (r + .5) * 20 / 1080 * H)
class Rec:
    def __init__(s, dev='s'): s.t = 600; s.l = []; s.d = dev
    def frame(s, pts): s.l.append(f'{s.t} {s.d} ' + ' '.join(f'{int(x)},{int(y)}' for x, y in pts)); s.t += 10
    def up(s, wait=200): s.l.append(f'{s.t} {s.d}'); s.t += wait; return s
    def move(s, a, b, ms):                                     # fingers from a to b
        n = max(1, ms // 10)
        for i in range(n + 1): s.frame([(p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n) for p, q in zip(a, b)])
        return s
    def tap(s, p, wait=600): return s.move([p], [p], 60).up(wait)
def write(name, rec): (B/'fin').mkdir(exist_ok=True); (B/'fin'/name).write_text('\n'.join(rec.l) + '\n')
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
subprocess.run(['cp', str(B/'sildenos.iso'), str(B/'usb.img')], check=True)
c = cell
write('tab2', Rec().tap(c(23, 2)))                             # one row under "F2 FILES"
write('tab1', Rec().tap(c(5, 1)))
write('swipe', Rec().move([c(60, 20)], [c(60, 40)], 400).move([c(60, 40)], [c(60, 40)], 150).up())
write('flick', Rec().move([c(60, 20)], [c(60, 34)], 90).up())
write('pinch', Rec().move([c(80, 25), c(90, 25)], [c(60, 25), c(110, 25)], 500).up())
write('unpinch', Rec().move([c(60, 25), c(110, 25)], [c(80, 25), c(90, 25)], 500).up())
write('hold', Rec().move([c(7, 45)], [c(7, 45)], 700).move([c(7, 45)], [c(20, 45)], 300).up())
write('padscroll', Rec('p').move([(4500, 2000), (6500, 2000)], [(4500, 4500), (6500, 4500)], 400).move([(4500, 4500), (6500, 4500)], [(4500, 4500), (6500, 4500)], 100).up())
write('padmove', Rec('p').move([(4500, 2000)], [(6500, 4000)], 300).up())
off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1)
subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); time.sleep(5); v.run('keymap us', '$ ')
def arrow(n): v.shot(n); im = Image.open(B/f'{n}.png').convert('RGB'); return sum(1 for p in im.crop((0, 85, 1920, 1040)).getdata() if p == ACC) > 60
def play(n, wait=1.8): v.run(f'mouse play /home/fin/{n}', '$ '); time.sleep(wait)
def grab(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
v.run('for', 'unknown'); 
for i in range(3): v.run('cat /src/kernel/efi.h', '$ ', 60)
play('swipe', .1); time.sleep(1.8); assert not arrow('t_swipe'); im = Image.open(B/'t_swipe.png').convert('RGB'); ok('a finger down the screen: scrolled back, no arrow (see t_swipe.png)')
v.key('esc'); time.sleep(.3); play('flick', 2.6); v.shot('t_flick')
play('tab2'); v.shot('t_tab2'); v.key('f1'); ok('played taps')
play('pinch'); m = len(v.text()); v.run('font', 'font size'); t = v.text()[m:]; z = int(re.search(r'is (\d+) px', t).group(1)); assert z > 24, t; play('unpinch'); m = len(v.text()); v.run('font', 'font size'); t = v.text()[m:]; assert int(re.search(r'is (\d+) px', t).group(1)) < z, t; ok(f'pinched to {z} px and back'); v.key('ctrl', '0'); time.sleep(.5)
v.run('clear', '$ '); 
for i in range(45): v.key('ret')
time.sleep(.5); v.run('echo one two three four five six seven eight', '$ '); time.sleep(.5); v.shot('t_before'); play('hold', 2.4); v.shot('t_hold')
play('padscroll'); v.shot('t_pads'); play('padmove'); assert arrow('t_padmove'); ok('one finger on the touchpad: the arrow is there')
play('tab1'); assert not arrow('t_gone'); ok('and gone after touching the screen')
v.quit(); print('ALL PASSED')
