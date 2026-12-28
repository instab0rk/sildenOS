#!/usr/bin/env python3
"""Second test: SATA disk, CD mode, themes, resolutions, Norwegian keyboard, broken interface, hanging kernel."""
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
def shot(v, n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('cd', '--sata'); v.wait('READY fresh', 120); assert 'ro=1' in v.text() and 'sildenOS installer' in v.text(); v.wait('$ '); ok('starts from CD, read-only, as the installer')
v.run('hello', 'unknown command'); v.wait('$ '); v.run('net', '$ '); assert 'online' not in v.text()[v.mark:]; ok('the installer runs nothing else: no live programs, no network')
v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+SATA', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('> '); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 240); ok('installs from CD to a SATA disk'); v.wait('$ '); v.run('poweroff'); v.p.wait(30)

v = VM('disk', '--sata'); v.wait('READY fresh', 120); v.wait('$ '); ok('starts from the SATA disk')
assert 'sildenOS installer' not in v.text(); v.run('matrix'); time.sleep(3); v.shot('x_matrix'); v.key('spc'); v.wait('$ '); v.run('hello', 'running inside'); v.wait('$ '); ok('the installed system runs everything: live programs')
# Norwegian layout is the default: US keys ; ' [ and AltGr combinations
v.run('keymap no', '$ '); v.type('echo '); v.key('semicolon'); v.key('apostrophe'); v.key('bracket_left'); v.type(' '); v.key('alt_r', '7'); v.key('alt_r', '0'); v.key('shift', '7'); v.type('\n'); time.sleep(1); im = shot(v, 'x_no'); ok('Norwegian keys typed (see x_no.png)')
v.run('keymap us', '$ '); v.run('wallpaper off', '$ ')
back = {'green': (2,11,5), 'nord': (0x2e,0x34,0x40), 'paper': (0xf4,0xf1,0xea), 'synthwave': (0x12,6,0x2a)}
for t, c in back.items():
    v.run(f'theme {t}', '$ '); time.sleep(1); im = shot(v, f'x_{t}'); assert im.getpixel((900, 900 // 20 * 20)) == c, (t, im.getpixel((900, 900)))
ok('themes switch live')
for r in ('2560x1440', '3840x2160', '1280x720'):
    v.run(f'res {r}', 'Keep this', 60); v.type('y'); v.wait('Saved: ' + r, 60); v.wait('$ ', 60); w = shot(v, f'x_{r}').size; assert '%dx%d' % w == r, w
ok('resolutions up to 3840x2160 switch live')
v.run('res 1920x1080', 'Keep this', 60); time.sleep(11); v.wait('Went back to 1280x720', 60); v.wait('$ '); ok('an unconfirmed resolution goes back by itself')
v.run('res 1920x1080 keep', '$ '); v.run('theme amber', '$ ')
# break the live interface
v.run('edit /src/live/ui.wren', '$ '); time.sleep(.6); v.key('ctrl', 'f'); v.type('var rows = Screen.rows\n'); v.key('end'); v.type('\nFiber.abort("boom")'); v.key('ctrl', 's'); time.sleep(3); v.shot('x_uicrash'); v.key('f1'); v.run('echo survived', 'survived'); v.wait('$ '); ok('a crashing interface falls back to the built-in one')
v.key('f3'); v.key('ctrl', 'z'); 
for _ in range(20): v.key('ctrl', 'z')
v.key('ctrl', 's'); time.sleep(2); v.key('f1'); v.run('diff', 'matches'); v.wait('$ '); ok('undo restores the file exactly')
# a live module that hangs while starting
v.run('echo "void init(void){ for(;;); }" > /src/live/hang.c', '$ '); v.run('cp /src /system/snap/fresh/src2', '$ ')
v.run('edit /src/kernel/main.c', '$ '); time.sleep(.6); v.key('ctrl', 'f'); v.type('screen_init\n'); v.key('home'); v.type('for(;;); '); v.key('ctrl', 's'); time.sleep(2); v.key('f1'); v.run('rm /src/live/hang.c', '$ ')
v.run('build hangs', 'update1 is ready', 120); v.wait('$ '); t = time.time(); v.run('reboot'); v.wait('READY fresh', 280); ok(f'a kernel that hangs at start is reset and rolled back ({int(time.time()-t)} s)'); v.shot('x_after')
v.quit(); print('ALL PASSED')
