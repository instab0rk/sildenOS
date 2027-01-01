#!/usr/bin/env python3
"""Every window of a program is one of sildenOS' own (wl.c: views; linux.c, tiles.c). A small script pretends to be Steam and opens three windows for X11, as the real one does with its friends and the
news. Each has to get a frame with its title, its size, its keys and its clicks; Start+Q closes one of them; and when the first one goes, another takes its place. Needs linux/games.img."""
import re
from vm import *
from ffdisk import put, ok, clean
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--net', 'off'); v.wait('READY fresh', 200); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 300); time.sleep(1); v.quit(); ok('installed')
put('/system/linux/games.img', (ROOT/'linux/games.img').read_bytes())
W = r'''#!/bin/bash
w() { xev -name "$1" -geometry "$3" -event keyboard -event button 2>&1 | sed -u -n "s/.*(keysym 0x[0-9a-f]*, \(.*\)).*/$2 key \1/p; s/.*button \([0-9]\), same_screen.*/$2 button \1/p"; echo "$2 is closed"; }
case $1 in -shutdown) pkill xev; exit;; esac
w Steam ONE 800x500 & sleep 6; w "Friends List" TWO 300x600 & sleep 2; w "Steam - News" THREE 500x400 & wait
'''
put('/system/steam.sh', W.encode())
v = VM('disk', '--mem', '4400', '--net', 'off'); v.wait('READY', 200); v.run('keymap us', '$ ')
S = '/home/.games/steam/.local/share/Steam/steamrt64'; d = ''
for p in S.split('/')[2:]: d += '/' + p; v.run('mkdir /home' + d, '$ ')
v.run(f'cp /system/steam.sh {S}/steam', '$ '); v.run(f"lx bash -c 'chmod +x {S}/steam; echo it is there'", '\nit is there', 200); time.sleep(2)
m = len(clean(v.text()))
def now(): return clean(v.text())[m:]
def until(w, t=60, n=1):
    e = time.time() + t
    while time.time() < e:
        if now().count(w) >= n: return
        time.sleep(.5)
    v.shot('timeout'); print(now()[-4000:]); v.quit(); raise SystemExit('TIMEOUT: ' + w)
def tiles(): return re.findall(r'windows: (.*)', now())[-1]
v.run('steam', None); until('steam: a picture', 200); until('window 2: Friends List', 120); until('window 3: Steam - News', 60); time.sleep(4); v.shot('pw3'); t = tiles(); print('      ', t); assert all(x in t for x in ('STEAM ', 'STEAM 2', 'STEAM 3')), t; ok('three windows, each one of sildenOS: build/pw3.png')
def at(x): return [int(n) for n in re.search(r'\*?' + x + r' (-?\d+),(-?\d+) (\d+)x(\d+)', tiles()).groups()]
def key(k, name): global m; m = len(clean(v.text())); v.key(k); until(f'{name} key {k}', 30); assert now().count(f' key {k}') <= 2, now()
star = lambda: re.search(r'\*(\S+(?: \d(?= ))?)', tiles())[1]
m0 = m; print('       the keys are with', star()); first = star(); names = {'STEAM': 'ONE', 'STEAM 2': 'TWO', 'STEAM 3': 'THREE'}; order = ['a', 'b', 'c']; before = tiles()
key('a', names[first]); ok('keys go to the newest one')
for d, k in (('left', 'b'), ('right', 'c'), ('up', 'd')):
    v.key('meta_l', d); time.sleep(1.5); m = m0; now_ = star(); print('       Start+' + d, '->', now_); key(k, names[now_])
ok('Start and an arrow: the keys go to that window')
def rel(x, y): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': x}}, {'type': 'rel', 'data': {'axis': 'y', 'value': y}}]); time.sleep(.012)
def click(px, py):                                                       # slowly, so that it is not accelerated
    for _ in range(14): rel(-120, -120)
    x = y = 0
    while x + 3 <= px or y + 3 <= py: a, b = x + 3 <= px, y + 3 <= py; rel(4 * a, 4 * b); x += 3 * a; y += 3 * b
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': d, 'button': 'left'}}]); time.sleep(.15)
m = m0
for n_ in ('STEAM', 'STEAM 3', 'STEAM 2'): m = m0; x, y, w, h = at(n_ if n_ != 'STEAM' else 'STEAM(?= -?\\d+,)'); m = len(clean(v.text())); click(x * 10 + w * 5, y * 20 + h * 10); until(names[n_] + ' button 1', 20); m = m0; assert star() == n_, tiles()
ok('a click goes to the window under it, and gives it the keys')
v.cmd('set_link', name='n0', up=False); time.sleep(28); m = m0; assert 'steam: ended' not in now(), now()[-2000:]; ok('without a network it goes on')
m = m0; who = star(); m = len(clean(v.text())); v.key('meta_l', 'q'); until(names[who] + ' is closed', 30); until('has gone' if who != 'STEAM' else 'is the first one now', 30); time.sleep(2); v.shot('pw2'); m = m0; t = tiles(); print('      ', t); assert t.count('STEAM') == 2, t; ok('Start+Q closes only the one with the keys')
# the first one goes: the other takes its place, and its keys still arrive
m = len(clean(v.text())); v.key('meta_l', '1') ; time.sleep(1); m = m0
if 'ONE is closed' not in now(): v.run('', None); m = len(clean(v.text())); v.key('meta_l', 'ret'); time.sleep(2); v.run("lx pkill -f 'name Steam -geometry'", None); until('ONE is closed', 60); until('is the first one now', 30); time.sleep(2); m = m0; t = tiles(); print('      ', t); assert t.count('STEAM') == 1 and 'STEAM ' in t, t
v.shot('pw1'); ok('when the first one goes, the other takes its place')
v.run('steam close', None); until('steam: ended (0)', 60); time.sleep(2); t = tiles(); assert 'STEAM' not in t, t; ok('steam close: all of them go'); v.quit(); print('ALL PASSED')
