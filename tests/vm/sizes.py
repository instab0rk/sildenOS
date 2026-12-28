#!/usr/bin/env python3
"""A desktop PC with two monitors: beside each other from the first start, the size of each chosen in the window for the screens and with "monitor size", also after a restart; and how much the PC works when nobody does anything.   tests/vm/sizes.py [beside|window|rest]"""
import re, sys
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
def shot(n, dev=None): v.cmd('screendump', filename=str(B/f'{n}.png'), format='png', **({'device': dev} if dev else {})); time.sleep(.4); return Image.open(B/f'{n}.png').convert('RGB')
def both(n): return shot(n + '_a'), shot(n + '_b', 'mon')
def lit(im): return sum(p > 60 for p in im.convert('L').resize((320, 180)).tobytes())
def said(cmd, w=2): m = len(v.text()); v.run(cmd); time.sleep(w); return re.sub('\x01.|\x1b\\[[0-9;]*m', '', v.text()[m:])
def log(f): m = len(v.text()); f(); time.sleep(1); return re.sub('\x01.', '', v.text()[m:])
def used(): return sum(int(x) for x in open(f'/proc/{qemu()}/stat').read().rsplit(')', 1)[1].split()[11:13]) / os.sysconf('SC_CLK_TCK')
def qemu():
    for p in subprocess.run(['pgrep', '-f', v.sock], capture_output=True, text=True).stdout.split():
        if 'qemu' in open(f'/proc/{p}/comm').read(): return p
(B/'chassis.bin').write_bytes(bytes([3, 22, 0, 3, 1, 3, 2, 0, 0, 3, 3, 3, 3, 0, 0, 0, 0, 0, 1, 0, 0, 0]) + b'Somebody\0one\0\0')      # SMBIOS, type 3: a desktop
def start(fresh=True):
    global v
    if fresh: subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
    VM.more = ['-device', 'secondary-vga,id=mon,edid=on,vgamem_mb=64', '-smbios', f'file={B}/chassis.bin', '-smbios', 'type=2,manufacturer=Gigabyte Technology Co. Ltd.,product=B650E']; v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 150); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(4)
def beside():
    start(); a, b = both('si_first'); assert 'beside each other' in v.text() and lit(a) > 100 and lit(b) > 100; ok('beside each other from the first start')
    t = said('monitor size', 4); print(t); assert len(re.findall('made for', t)) == 2 and 'sets the rate' in t
    t = said('monitor'); assert 'laptop' not in t.split('monitor window')[0], t
    t = said('monitor size 2 1280x1024', 3); a, b = both('si_two'); assert b.size == (1280, 1024) and a.size != b.size and lit(a) > 100 and lit(b) > 100, t; ok('the second one at 1280x1024, the first as it was')
    v.mark = len(v.text()); v.type('reboot\n'); v.wait('READY', 100); v.wait('$ '); time.sleep(3); a, b = both('si_again'); assert b.size == (1280, 1024) and lit(a) > 100 and lit(b) > 100, (a.size, b.size); ok('also after a restart'); v.quit()
def window():
    start(); v.key('meta_l', 'shift', 'm'); time.sleep(1); both('si_win'); [v.key('tab') for _ in range(8)]; both('si_sel'); v.key('right'); time.sleep(.5); both('si_pick')
    t = log(lambda: (v.key('tab'), v.key('ret'), time.sleep(2))); a, b = both('si_used'); assert re.search(r'screens: 0 to \d+x\d+', t), t; assert a.size != (1920, 1080), a.size; ok(f'chosen in the window: {a.size[0]}x{a.size[1]}'); time.sleep(12); a = shot('si_back'); assert a.size == (1920, 1080), a.size; ok('nobody said "keep": it goes back')
    v.key('esc'); v.quit()
def rest():
    start(); said('hardware', 4); assert 'board: sensor chip ffff' in v.text(), v.text()[-3000:]; ok('the board is asked for its chip, and there is none')
    v.run('clear'); time.sleep(20); c0, t0 = used(), time.time(); time.sleep(15); u = (used() - c0) / (time.time() - t0) * 100; print(f'       {u:.0f} % of one core of the host while nothing happens'); assert u < 60, u; ok('at rest it rests'); v.quit()
for f in (sys.argv[1:] or ['beside', 'window', 'rest']): globals()[f]()
print('ALL PASSED')
