#!/usr/bin/env python3
"""Steam in the WEB tab, in the Linux of src/kernel/vm.c. Needs KVM with virtualization inside, linux/kernel-steam and linux/steam.img (linux/steam.sh).
SIZE=60G tests/vm/steam.py [again [image]] [game] [proton] [real <seconds>]       without "real" only what it needs is tried: windows, drawing, 32-bit programs, containers. "real" fetches Steam from Valve, "game" leaves the first part out"""
from ffdisk import *
from PIL import Image
K = ROOT/'linux/kernel-steam'; I = ROOT/'linux/steam.img'
def look(v, n): v.shot(n); return len(set(Image.open(B/(n + '.png')).convert('RGB').resize((160, 100)).getdata()))
if 'again' not in sys.argv: prepare('none'); put('/system/linux/linux.cfg', b'')
if 'again' not in sys.argv or 'image' in sys.argv:
    for f, n in ((K, 'kernel'), (I, 'steam.img')): subprocess.run(['mcopy', '-o', '-i', disk(), str(f), '::/system/linux/st_' + n], check=True)
def bring(v): v.run('mkdir /home/.steam', '$ '); [(v.run(f'cp /system/linux/st_{n} /home/.steam/{n}', '$ ', 200), v.run(f'rm /system/linux/st_{n}', '$ ')) for n in ('kernel', 'steam.img')]; ok('its files are in /home/.steam')
v = VM('disk', '--mem', '7000', '--kbd', 'ps2', '--res', '1920x1200'); v.wait('READY', 250); v.wait('$ '); v.run('keymap us', '$ ')
if 'again' not in sys.argv or 'image' in sys.argv: bring(v)
if 'game' not in sys.argv:
    v.run('steam test')
    try: v.wait('containers work', 150); v.wait('vm: Linux has', 60)
    finally: t = clean(v.text()); print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'test: ' in l or 'vm: ' in l or 'steam' in l.lower() or 'PANIC' in l or 'CRASH' in l), flush=True); look(v, 'st_test')
    assert 'llvmpipe' in t and 'ld.so' in t and 'vkcube: 0' in t; ok('windows, drawing, 32-bit programs, containers'); time.sleep(3)
    v.key('f1'); time.sleep(1); m = len(v.text()); v.run('steam report', '$ '); assert 'not running' in v.text()[m:]; ok('it has ended, and the tab is free')
# a game gets the entire screen and its window fills it; afterwards everything is as before
def corner(v, n): v.shot(n); i = Image.open(B/(n + '.png')).convert('RGB'); return i, len(set(i.crop((0, 6, i.width, 20)).getdata()))
v.run('steam game'); v.wait('steam: game 77', 90); v.wait('window of the game: ', 40); time.sleep(5); i, top = corner(v, 'st_game'); v.wait('LINUX test: display', 30); time.sleep(1); v.key('ctrl', 'q'); v.wait('test: the game has ended', 15); v.wait('steam: game 0', 20); assert v.text().count('steam: game 77') == 1; time.sleep(3); j, bar = corner(v, 'st_after')
t = clean(v.text()); size = re.findall(r'test: +0x\w+ (?!.*xterm|.*wlroots).*?\s(\d+)x(\d+)\+', t)[-1]; print('       window', size, 'colours in the first line', top, 'and afterwards', bar, *[l[:160] for l in t.split('\n') if 'its screen is' in l or 'window of the game' in l], sep='\n       ')
assert int(size[0]) > 1900 and int(size[1]) > 1150 and top < 4 < bar; ok('a game has the entire screen; Ctrl+Q ends it, and Steam is there as before')
assert '*WEB' in [l for l in t.split('\n') if 'windows: ' in l][-1] and 'switched itself off' not in t[t.rindex('steam: game 0'):]
v.wait('test: it hangs', 40); v.key('meta_l', 'q'); time.sleep(6); v.shot('st_hang'); assert 'second game has ended' not in v.text(); v.key('ctrl', 'q'); v.wait('test: the second game has ended', 15); ok('one that hangs: the second time ends it'); v.wait('switched itself off', 60); time.sleep(2); v.key('f1'); time.sleep(1)
if 'proton' in sys.argv:                                                # Windows programs, 64 bits and 32, and Direct3D 11 through Vulkan
    v.run('steam proton'); t0 = time.time()
    try: v.wait('proton done', 420)
    finally: look(v, 'st_proton'); print('\n'.join('       ' + l[:220] for l in clean(v.text()).split('\n') if 'test: ' in l), f'{int(time.time() - t0)} s', flush=True)
    assert clean(v.text()).count(', right') == 2; ok('Proton: 64 and 32 bits draw with Direct3D 11'); v.wait('switched itself off', 60); time.sleep(2); v.key('f1'); time.sleep(1)
if 'real' in sys.argv:
    n = int(sys.argv[sys.argv.index('real') + 1]); t0 = time.time(); v.run('steam'); k = 0
    while time.time() - t0 < n: time.sleep(20); print(f'       {int(time.time() - t0)} s: {look(v, f"st_{k}")} colours', flush=True); k += 1
    v.key('f1'); time.sleep(1); v.run('steam report', '$ ', 30); time.sleep(3); m = len(v.text()); v.run('steam close'); v.wait('vm: Linux has', 60); print('\n'.join('       ' + l[:220] for l in clean(v.text()).split('\n')[-60:]), flush=True)
v.quit(); print('ALL PASSED')
