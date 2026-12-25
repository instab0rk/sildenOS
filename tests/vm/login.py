#!/usr/bin/env python3
"""User and password: chosen at the first start, asked for at every start, after sleep and lock; wrong ones, changing, by itself, forgotten."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
def cfg(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return subprocess.run(['mtype', '-i', f"{B/'disk.img'}@@{int(o[1])*512}", '::/silden/user.cfg'], capture_output=True, text=True).stdout
def start(): v = VM('disk'); v.skip = False; return v
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap no', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot', 120); assert True; time.sleep(1); v.quit()
v = start(); v.wait('LOGIN form 1', 120); time.sleep(1); v.shot('login_new'); v.type('Silden'); v.key('ret'); v.type('abc'); v.key('tab'); v.type('abc'); v.key('ret'); time.sleep(.6); v.shot('login_short'); assert 'LOGIN ok' not in v.text()
v.key('ctrl', 'u'); v.key('f2'); v.key('ctrl', 'u'); v.type('hemmelig1;'); v.key('ret'); v.type('hemmelig2'); v.key('ret'); time.sleep(.6); assert 'LOGIN ok' not in v.text(); v.type('hemmelig1;'); v.key('ret'); v.wait('LOGIN ok', 40); v.wait('Silden@sildenOS', 60); time.sleep(1); v.shot('login_in'); ok('the first start asks for a name and a password, twice')
v.key('f12'); m = len(v.text()); v.run('lock', 'LOGIN locked'); time.sleep(.8); v.shot('login_lock'); v.key('f3'); v.key('f12'); v.key('ctrl', 'c'); v.type('reboot\n'); time.sleep(3); assert v.text()[m:].count('wrong password') == 1; v.type('hemmelig1;'); v.key('ret'); v.wait('LOGIN ok', 30); time.sleep(.5); t = clean(v.text()[m:]); assert 'reboot' not in t, t; ok('lock: other keys, tabs and commands do nothing; the password opens it')
v.run('lock', 'LOGIN locked'); 
for i in range(4): v.type(f'no{i}\n'); time.sleep(1.5)
time.sleep(.5); v.shot('login_wait'); n = v.text().count('wrong password'); v.type('hemmelig1;\n'); time.sleep(1); assert v.text().count('LOGIN ok') == 2; time.sleep(8); v.key('ctrl', 'u'); v.type('hemmelig1;\n'); v.wait('LOGIN ok', 30); ok(f'wrong passwords make it wait ({n} counted)')
v.key('meta_l', 'l'); v.wait('LOGIN locked', 5); v.type('hemmelig1;\n'); v.wait('LOGIN ok', 30); ok('Start+L')
v.run('lock after 1', '$ '); v.wait('LOGIN locked', 75); v.type('hemmelig1;\n'); v.wait('LOGIN ok', 30); v.run('lock after 10', '$ '); ok('locks by itself')
v.run('user password', 'LOGIN form'); time.sleep(.5); v.type('hemmelig1;\n'); v.type('nytt passord 2\n'); v.type('nytt passord 2\n'); v.wait('was changed', 30); v.run('sleep'); time.sleep(6); v.p.poll() is None and v.quit(); c = cfg(); assert 'name=Silden' in c and 'passord' not in c and int(re.search(r'iter=(\d+)', c).group(1)) >= 20000, c; ok('changed; the file has only a hash: ' + re.search(r'iter=\d+', c).group(0))
v = start(); v.wait('LOGIN locked', 120); time.sleep(1); assert 'READY' not in v.text() and 'Welcome back' not in v.text()[-50:]; v.type('hemmelig1;\n'); time.sleep(4); assert 'LOGIN ok' not in v.text(); v.type('nytt passord 2\n'); v.wait('READY', 60); ok('asked for at the start, also after sleep; the old one is refused'); v.quit()
v = start(); v.wait('starting graphics', 60)
for _ in range(12): v.key('s'); time.sleep(.25)
v.wait('LOGIN locked', 60); assert 'live=' not in v.text(); time.sleep(.5); v.key('ctrl', 'u'); v.type('nytt passord 2\n'); v.wait('Safe mode', 30) if 'Safe mode' not in v.text() else None; v.wait('Silden@sildenOS', 30); v.quit(); ok('safe mode asks for it as well')
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('forgot', '(y/n) '); assert 'Silden' in clean(v.text()); v.type('y\n'); v.wait('Done.', 20); v.quit(); assert cfg() == ''
v = start(); v.wait('LOGIN form 1', 120); time.sleep(.5); v.key('esc'); v.wait('root@sildenOS', 60); v.run('user', 'no user yet', 10); v.quit(); ok('forgotten: the USB stick removes it, the next start asks for a new one; Esc goes on without')
print('ALL PASSED')
