#!/usr/bin/env python3
"""Drawing on the screen (Start+Shift+D): pen, arrow, box, marker, undo, with the pointer and with a finger; the screenshot has the drawings but not the tools.   tests/vm/draw.py"""
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
src = (ROOT/'tests/vm/screenshot.py').read_text(); exec(src[src.index('def fetch('):src.index('from pathlib')].replace('Path(', 'pathlib.Path('))
W, H = 28700, 28700 * 1080 // 1920
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); (B/'fin').mkdir(exist_ok=True)
(B/'fin'/'curve').write_text('\n'.join(f'{5000 + i * 10} s {int((700 + i * 6) / 1920 * W)},{int((300 + (i - 30) ** 2 / 5) / 1080 * H)}' for i in range(61)) + '\n5620 s\n')
subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True); off = int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512
subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{off}', str(B/'fin'), '::/home/'], check=True)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(1)
src = (ROOT/'tests/vm/topbar.py').read_text(); exec('def ev(' + src.split('def ev(')[1].split('def btn(')[0])           # the pointer: ev(), rel(), arrow(), to()
def btn(d): ev({'type': 'btn', 'data': {'down': d, 'button': 'left'}}); time.sleep(.12)
def drag(*steps): btn(True); [(rel(*s), time.sleep(.1)) for s in steps]; btn(False); time.sleep(.3)
def px(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
def count(i, c, box=None): i = i.crop(box) if box else i; return sum(1 for p in i.get_flattened_data() if p == c)
near = lambda a, b: abs(a - b) < 60                                 # the pointer hides a little
RED, GREEN, BLUE, YELLOW = (0xff, 0x3b, 0x30), (0x34, 0xe0, 0x6a), (0x36, 0xc5, 0xff), (0xff, 0xe6, 0); ALL = (0, 40, 1920, 1050)
v.run('clear', '$ '); to(60, 15); before = px('dr_0'); base = count(before, RED, ALL)
v.key('meta_l', 'shift', 'd'); v.wait('draw: on the screen'); time.sleep(1); i = px('dr_1'); assert i.crop((0, 1060, 1920, 1080)).tobytes() != before.crop((0, 1060, 1920, 1080)).tobytes(); ok('the tools are in the bottom row')
drag((100, 60), (100, -60), (100, 60)); i = px('dr_2'); r1 = count(i, RED, ALL); assert r1 > base + 600, (r1, base); ok(f'the pen draws ({r1 - base} points)')
v.type('b4'); drag((150, 0), (0, 90), (50, 30)); g = count(px('dr_3'), GREEN, ALL); assert g > 1200, g; v.type('a5'); drag((-200, 80)); b = count(px('dr_4'), BLUE, ALL); assert b > 500, b; ok('a box and an arrow in other colors')
v.key('ctrl', 'z'); time.sleep(.5); i = px('dr_5'); assert count(i, BLUE, ALL) < 40 and near(count(i, GREEN, ALL), g) and near(count(i, RED, ALL), r1); ok('Ctrl+Z takes the last one back, and only that')
v.type('m3'); drag((-260, -20)); i = px('dr_6'); assert count(i, YELLOW, ALL) < 50 and i.crop((620, 400, 980, 440)).tobytes() != before.crop((620, 400, 980, 440)).tobytes(); ok('the marker lets what is under it through')
m = len(v.text()); v.key('meta_l', 'shift', 's'); v.wait('screenshot: a part'); time.sleep(.5); v.key('esc'); time.sleep(.5); assert near(count(px('dr_7'), GREEN, ALL), g) and 'draw: ' not in v.text()[m:]; ok('Esc in the frame goes back to the drawing')
def saved(): v.wait('screenshot: /', 30); time.sleep(.6); r = re.findall(r'screenshot: (\S+), (\d+) x (\d+), (\d+) ms', v.text()); return r[-1][0], int(r[-1][1]), int(r[-1][2])
v.key('meta_l', 'shift', 's'); v.wait('screenshot: a part'); time.sleep(.3); v.key('ret'); whole = saved(); print('      ', whole); time.sleep(1.5); i = px('dr_8'); assert count(i, GREEN, (0, 40, 1200, 1050)) < 100; ok('after the screenshot the drawings are gone')
# with a finger: from the moment it lands
time.sleep(8); v.run('mouse play /home/fin/curve', '$ '); v.key('meta_l', 'shift', 'd'); v.wait('draw: on the screen'); v.type('p1'); time.sleep(6.5); i = px('dr_9'); n = count(i, RED, (690, 290, 1080, 500)); assert n > 1200, n; ok(f'a finger draws ({n} points)')
m = len(v.text()); v.key('meta_l', 's'); part = saved(); time.sleep(8); assert 'echo' in (v.run('echo back', 'back'), v.text()[-300:])[1]
v.run('draw'); v.wait('draw: on the screen'); time.sleep(.5); v.key('esc'); v.wait('put away'); v.wait('$ '); ok('the command draw, and Esc'); t = v.text(); assert 'CRITICAL' not in t and 'CRASH' not in t; v.run('poweroff now'); v.p.wait(30)
f = fetch(whole[0]); assert f.size == (1920, 1080), f.size; assert near(count(f, GREEN, ALL), g) and near(count(f, RED, ALL), r1), (count(f, GREEN, ALL), g, count(f, RED, ALL), r1); assert f.crop((0, 1062, 1920, 1080)).tobytes() == before.crop((0, 1062, 1920, 1080)).tobytes() or count(f, BLUE, (0, 1060, 1920, 1080)) < 20; ok('the picture has the drawings, without the tools')
f = fetch(part[0]); assert near(count(f, RED, (690, 290, 1080, 500)), n); ok('the one with the finger as well'); print('ALL PASSED')
