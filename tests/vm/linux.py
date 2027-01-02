#!/usr/bin/env python3
"""The small Linux beside sildenOS: starts, all cores work, timers and memory are right, Ctrl+C stops it, everything belongs to
sildenOS again afterwards; and what is said on a PC that cannot do it. Needs QEMU 9.2 or newer (older ones mix up memory
when a core starts) or KVM with nested virtualization.   linux.py long: 20 times"""
import re, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
def start(*o): subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', *o); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); return v
def out(v, cmd, w='$ ', t=60): m = len(v.text()); v.run(cmd, w, t); time.sleep(.5); return clean(v.text()[m:])
def good(t, n): assert 'Hello from Linux' in t and 'properly' in t and 'all correct' in t and 'correct while' in t and re.search(rf'cores +{n}\n', t) and 'CRASH' not in t and 'Kernel panic' not in t, t
v = start('--cpu', 'max,-svm'); t = out(v, 'linux test', '$ '); assert 'no virtualization' in t, t; v.quit(); ok('a processor without it')
v = start('--cpu', 'max,vendor=GenuineIntel'); t = out(v, 'linux test', '$ '); assert 'AMD' in t, t; v.quit(); ok('an Intel processor')
v = start(); t = out(v, 'linux'); assert 'can run Linux' in t, t
t = out(v, 'linux test', 'came back', 120); good(t, 2); print(t); v.shot('linux'); ok('Linux on two cores')
time.sleep(1); t = out(v, 'cores test', 'all threads', 200); v.wait('$ '); time.sleep(3); t = clean(v.text()); t = t[t.rindex('The same calc'):]; assert 'WRONG' not in t and t.count('times as fast') == 2, t; ok('all threads belong to sildenOS again')
for i in range(20 if 'long' in sys.argv else 2): t = out(v, 'linux test all', 'core 1 ', 120); good(t, 2); time.sleep(.5)
ok('again and again, with everything that Linux writes')
m = len(v.text()); v.run('linux test all'); v.wait('Hello', 60); time.sleep(.5); v.key('ctrl', 'c'); v.wait('stopped with Ctrl', 10); v.wait('$ '); ok('Ctrl+C')
t = out(v, 'linux test cores=1', 'core 0 ', 120); good(t, 1); ok('one core'); time.sleep(1)
t = out(v, 'linux test cores=3', 'core 2 ', 200); good(t, 3); ok('three cores'); time.sleep(1)
t = out(v, 'linux test mb=4000', 'came back', 120); good(t, 2); ok('a limit above what the PC has: it only takes what it needs')
v.run('cores off', 'switched off'); t = out(v, 'linux test', '$ '); assert 'cores all' in t, t; v.run('cores all', 'shows what'); t = out(v, 'linux test', 'came back', 120); good(t, 2); ok('cores off and on')
m = len(v.text()); v.run('reboot'); v.wait('READY', 120); ok('restarts'); v.quit()
print('ALL PASSED')
