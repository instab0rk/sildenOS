#!/usr/bin/env python3
"""A second screen: the same picture there; only there; a monitor that is smaller; and the firmware's graphics driver started again (monitor find). What cannot be tried here: plugging one in, and larger ones (tests/host/stretch_test.c)."""
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
def shot(n, dev=None): v.cmd('screendump', filename=str(B/f'{n}.png'), format='png', **({'device': dev} if dev else {})); time.sleep(.4); return Image.open(B/f'{n}.png').convert('RGB')
def lit(im, box=None): im = (im.crop(box) if box else im).convert('L').resize((320, 180)); return sum(p > 60 for p in im.getdata())
def like(a, b):                                                      # two pictures of the same: how much of a small copy of them differs
    a, b = (x.convert('L').resize((192, 108), Image.BOX) for x in (a, b)); return sum(abs(p - q) > 28 for p, q in zip(a.getdata(), b.getdata())) / (192 * 108)
def said(cmd): n = len(v.text()); v.run(cmd); time.sleep(1.5); return re.sub('\x01.|\x1b\\[[0-9;]*m', '', v.text()[n:])
def start(mem):
    global v
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); VM.more = ['-device', f'secondary-vga,id=mon,edid=on,vgamem_mb={mem}']; v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 150); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(1)
start(64); t = said('monitor'); print(t); assert len(re.findall('made for', t)) == 2, t; ok('two screens are found')
a, b = shot('mo_a'), shot('mo_b', 'mon'); print('      ', a.size, b.size); assert lit(a) > 100
assert like(a, b) < .04, like(a, b); ok(f'the same picture on both ({a.size[0]}x{a.size[1]} and {b.size[0]}x{b.size[1]}, {like(a, b) * 100:.1f} % differ)')
v.run('help', '$ '); time.sleep(1); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert like(a, b) < .04, like(a, b); ok('and what comes later')
t = said('monitor only'); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert lit(b) > 100 and lit(a) == 0, (b.size, lit(a), lit(b)); ok('only the monitor; the other one is dark')
v.run('reboot'); v.wait('READY', 150); v.wait('$ '); time.sleep(1); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert lit(b) > 100 and lit(a) == 0, (lit(a), lit(b)); ok('also after a restart')
v.key('meta_l', 'm'); time.sleep(1.5); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert lit(a) > 100 and lit(b) == 0, (lit(a), lit(b)); v.key('meta_l', 'm'); time.sleep(1.5); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert lit(a) > 100 and lit(b) > 100; ok('Start+M: only the first, then both')
v.mark = len(v.text()); v.type('monitor find\n'); time.sleep(1); v.type('y'); v.wait('screens now', 60); time.sleep(2); v.key('ret'); v.wait('$ '); a, b = shot('mo_a'), shot('mo_b', 'mon'); assert lit(a) > 100 and like(a, b) < .04, (lit(a), like(a, b)); ok("monitor find: the firmware's driver starts again, and both screens are back")
v.run('echo still here', 'still here'); v.quit()
start(4);      # not enough memory for the size of the first
t = said('monitor'); print(t); a, b = shot('mo_c'), shot('mo_d', 'mon'); assert like(a, b) < .12, like(a, b); ok('a monitor that is smaller: ' + str(b.size)); v.quit(); print('ALL PASSED')
