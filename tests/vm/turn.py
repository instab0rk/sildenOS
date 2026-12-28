#!/usr/bin/env python3
"""The laptop's screen upside down (Start+T, monitor turn): the same picture, point by point; fingers land where they touch; it stays after a restart; also when the firmware does the drawing.   tests/vm/turn.py"""
import re
from vm import *
from PIL import Image, ImageChops
def ok(s): print('  ok  ', s, flush=True)
W, H = 28700, 28700 * 1080 // 1920
def grab(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
def differ(a, b, box=(0, 40, 1920, 1040)):                             # without the clock and the status line
    d = ImageChops.difference(a.crop(box), b.crop(box)).convert('L').point(lambda p: 255 if p > 8 else 0); return d.histogram()[255], d.getbbox()
def tap(x, y): (B/'fin').mkdir(exist_ok=True); return '\n'.join([f'{600 + i * 10} s {int(x / 1920 * W)},{int(y / 1080 * H)}' for i in range(7)] + ['670 s']) + '\n'
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); (B/'fin').mkdir(exist_ok=True); (B/'fin'/'tabturn').write_text(tap(1920 - 1865, 1080 - 10))
subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True); off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1)
subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(3); v.run('clear', '$ '); v.run('cat /src/kernel/efi.h', '$ '); time.sleep(4)
def turned(more=0): v.key('meta_l', 't'); time.sleep(1.5 + more)
def pair():                                                          # the usual way up or turned, and the other way round. Again when the cursor blinked in between
    for i in range(8):
        a = grab('tu_a'); turned(i * .13); b = grab('tu_b'); u = differ(a, b); t = differ(a, b.rotate(180)); assert u[0] > 5000, ('it did not turn', u)
        turned(i * .13); c = grab('tu_c')
        d = differ(a, c); x = d[1] or (0, 0, 0, 0); assert x[2] - x[0] <= 10 and x[3] - x[1] <= 20, ('back again it is another picture', d)      # at most the cursor, one letter large
        if t[0] == 0: return
        assert t[0] in (0, 200), t; print('       the cursor blinked, again'); y = t[1]
        if i > 4 and y[2] - y[0] == 10 and y[3] - y[1] == 20: return             # every time it blinked just then: one whole letter is the cursor, and nothing else differs
    raise AssertionError(t)
def same(name): pair(); ok(name)
same('Start+T: the same picture upside down, point by point, and back')
v.run('video safe', '$ '); time.sleep(1); same('also when the firmware draws'); v.run('video fast', '$ ')
v.run('monitor turn on', 'upside down'); v.wait('$ '); v.run('echo turned', 'turned'); m = len(v.text()); v.run('mouse play /home/fin/tabturn', '$ '); time.sleep(2); grab('tu_tab'); assert 'menu: quick settings' in v.text()[m:], v.text()[m:]; ok('a finger on the button of quick settings, where it is now, opens them'); v.key('esc')
v.key('f1'); time.sleep(.5); m = len(v.text()); v.run('reboot'); time.sleep(3); v.mark = m; time.sleep(6); grab('tu_start'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); m = len(v.text()); v.run('monitor turn', 'usual way up'); ok('it stays after a restart'); v.quit(); print('ALL PASSED')
