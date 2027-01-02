#!/usr/bin/env python3
"""SETTINGS in the SYSTEM tab: every setting is changed with its command, saved, and shown as it is.   tests/vm/settings.py"""
import re
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(4)
def out(cmd): m = len(v.text()); v.run(cmd, '$ '); time.sleep(.3); return re.sub('\x01.', '', v.text()[m:])
def keys(*k):
    m = len(v.text())
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.12)
    time.sleep(.5); e = time.time() + 2.5                       # taking the keyboard over takes a moment
    while 'settings: ' not in v.text()[m:] and time.time() < e: time.sleep(.1)
    time.sleep(.1); return re.findall(r'settings: (.+)', v.text()[m:])
def is_(got, *want): assert got == list(want), (got, want); print('  ok  ', '; '.join(want), flush=True)
def rel(dx, dy):
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': x, 'value': n}} for x, n in (('x', a), ('y', b))]); dx -= a; dy -= b; time.sleep(.03)
def arrow():                                                    # only on the overview: the values in SETTINGS have the same color
    v.shot('set_arrow'); p = Image.open(B/'set_arrow.png').convert('RGB').load(); xs = [(x, y) for y in range(0, 1040) for x in range(0, 1920) if p[x, y] == (0xff, 0x6a, 0x1a)]; return min(xs, key=lambda q: q[0] + q[1]) if len(xs) > 60 else None
def click(col, row, *first):                                    # goes there on the overview, then to SETTINGS with keys, then clicks
    for _ in range(14):
        rel(1, 1); rel(-1, -1); time.sleep(.25); a = arrow(); assert a, 'no arrow'; dx, dy = col * 10 + 5 - a[0], row * 20 + 10 - a[1]
        if abs(dx) <= 4 and abs(dy) <= 7: break
        rel(dx if abs(dx) > 40 else int(dx / 1.4) or (dx > 0) - (dx < 0), dy if abs(dy) > 40 else int(dy / 1.4) or (dy > 0) - (dy < 0))
    else: raise SystemExit(f'could not reach {col},{row}')
    r = keys(*first); m = len(v.text())
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': d, 'button': 'left'}}]); time.sleep(.15)
    time.sleep(.5); return re.findall(r'settings: (.+)', v.text()[m:])
v.key('f7'); v.full(); v.shot('set_over'); is_(click(16, 3)); r = keys('tab', 'tab', 'down'); is_(keys('right'), 'mouse speed 11: 0'); is_(keys('left'), 'mouse speed 10: 0')
v.key('esc'); is_(click(81, 6, 'ret'), 'mouse speed 11: 0'); v.key('esc'); is_(click(55, 6, 'ret'), 'mouse speed 10: 0'); v.key('esc'); is_(click(8, 8, 'ret')); is_(keys('down', 'right'), 'keyboard firmware: 0'); is_(keys('right'), 'keyboard own: 0'); ok('clicks: the page, a group, the arrows beside a value')
keys('tab', 'tab', 'tab', 'tab', 'tab', 'tab', 'tab'); time.sleep(.3); v.key('esc'); v.key('ret'); time.sleep(.6); v.shot('set_look')
r = keys('right'); assert re.fullmatch(r'theme \w+: 0', r[0]), r; theme = r[0].split()[1][:-1]; ok('another theme: ' + theme)
is_(keys('down', 'down', 'right', 'right'), 'font 14: 0', 'font 16: 0'); is_(keys('left', 'left'), 'font 14: 0', 'font auto: 0')
keys('tab', 'down', 'down', 'down', 'down', 'right'); v.shot('set_res'); m = len(v.text()); v.key('ret'); time.sleep(2); v.shot('set_keep'); time.sleep(10); assert 'settings: resolution' not in v.text()[m:]; v.shot('set_back'); ok('a new resolution goes back by itself')
keys('right'); v.key('ret'); time.sleep(1); r = keys('y'); assert re.match(r'resolution \d+x\d+', r[0]), r; res = r[0].split()[1]; ok('and stays with Y: ' + res)
is_(keys('tab', 'down', 'right', 'right', 'right', 'left'), *[f'mouse speed {n}: 0' for n in (11, 12, 13, 12)]); v.shot('set_mouse')
is_(keys('down', 'right', 'left', 'down', 'right', 'down', 'right', 'down', 'spc'), 'mouse follow on: 0', 'mouse follow off: 0', 'mouse scroll classic: 0', 'mouse scroll 11: 0', 'mouse gestures off: 0')
v.key('esc'); v.key('f1'); t = out('settings power'); time.sleep(.5); v.shot('set_power'); is_(keys('right', 'down', 'right', 'down', 'right', 'down', 'right', 'left'), 'power quiet: 0', 'fan max: 0', 'lid nothing: 0', 'cores cores: 0', 'cores all: 0')
keys('tab'); v.shot('set_net'); is_(keys('right')); v.shot('set_nowifi'); is_(keys('down', 'down', 'ret'), 'bluetooth window: 0'); v.shot('set_bt'); is_(keys('esc')); is_(keys('down', 'down', 'down', 'right', 'right', 'down', 'right'), 'firewall off: 0', 'firewall on: 0', 'update notify off: 0')
keys('tab'); v.shot('set_web'); is_(keys('up'),); keys('tab'); is_(keys('down', 'down', 'down', 'right'), 'js off: 0'); keys('tab'); v.shot('set_lock'); keys('tab'); v.shot('set_start'); r = keys('right'); assert re.match(r'programs boot ".+" (on|off): 0', r[0]), r; ok(r[0])
v.key('f1'); out('settings lock'); keys('down', 'down', 'ret'); v.shot('set_form'); [(v.type(x), v.key('tab'), time.sleep(.2)) for x in ('tester', 'secret12')]; v.type('secret12'); m = len(v.text()); v.key('ret'); time.sleep(3); assert 'settings: user new: 0' in v.text()[m:]; v.shot('set_user'); is_(keys('up', 'up', 'right'), 'lock after 1: 0'); is_(keys('left'), 'lock after off: 0'); keys('down', 'ret'); time.sleep(1); v.shot('set_locked'); v.type('secret12\n'); time.sleep(3); v.shot('set_open')
v.key('f1'); assert 'tester' in out('user'); out('settings start'); ok('a password, and locking')
m = len(v.text()); v.key('f1'); time.sleep(.3); v.key('meta_l', 'spc'); time.sleep(.5); v.type('settin'); time.sleep(.7); v.shot('set_search'); v.key('ret'); time.sleep(.6); assert 'opens SETTINGS' in v.text()[m:]; r = keys('right'); assert r and r[0].startswith('programs boot'), r; ok('found with the search')
v.key('f1'); assert 'usage: settings' in out('settings nonsense'); ok('settings nonsense: says what there is')
m = len(v.text()); v.run('reboot'); t = time.time()
while 'LOGIN locked' not in v.text()[m:]: assert time.time() - t < 120, 'no login'; time.sleep(.3)
time.sleep(1); v.type('secret12\n'); v.wait('READY', 120); time.sleep(5); v.key('f1'); c = out('cat /system/settings.cfg'); assert f'theme={theme}' in c and f'resolution={res}' in c, c
c = out('cat /system/mouse.cfg'); assert 'speed=12' in c and 'scroll=classic' in c and 'scrollspeed=11' in c and 'gestures=off' in c, c; assert 'mode         quiet' in out('power') or 'quiet' in out('cat /system/power.cfg'); assert 'max' in out('cat /system/fan.cfg') and 'nothing' in out('cat /system/lid.cfg'); ok('all of it is still there after a restart')
v.quit(); print('ALL PASSED')
