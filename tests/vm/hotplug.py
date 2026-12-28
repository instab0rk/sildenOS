#!/usr/bin/env python3
"""A monitor that sildenOS lights itself, plugged in and out. Needs a build of its own, from a copy of the project (pretend_monitor.py).
tests/vm/hotplug.py plug | only (built with 0) | boot | same | rate (with 8) | crash (with 8, and monitor_light() made to crash)"""
import re
from vm import *
from PIL import Image
part = sys.argv[1]
def ok(s): print('  ok  ', s, flush=True)
def boot(fresh=0, wait='READY'):
    global v
    if fresh: subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
    v = VM('usb', '--full', '--kbd', 'ps2', '--res', '1920x1200'); v.wait(wait, 100); 
    if wait == 'READY': v.wait('$ '); v.run('keymap us', '$ ')
def said(c, w=1): m = len(v.text()); v.type(c + '\n'); time.sleep(w); return v.text()[m:]
def shot(n): v.cmd('screendump', filename=str(B/f'{n}.png'), format='png'); time.sleep(.3); return sum(p > 60 for p in Image.open(B/f'{n}.png').convert('L').resize((320, 200)).tobytes())
if part == 'plug':
    boot(1); t = said('monitor beside above'); assert 'only one screen now' in t, t; t = said('plug 8', 5); assert 'lit by itself, beside' in t and 'beside each other, 1920x1200 and 1920x1080' in t, t; ok('plugged in: lit, above the laptop')
    t = said('plug x x', 3); assert 'left out' in t; assert 'alive' in said('echo alive'); t = said('monitor'); assert 'could not be written' in t and 'above' in t, t; ok('a page gone: it goes on')
    t = said('monitor main monitor', 2); t = said('plug 0', 5); assert 'unplugged' in t, t; assert shot('own_un') > 100; t = said('monitor'); assert t.count('made for') == 1, t; ok('unplugged')
    t = said('plug 8', 6); assert 'lit by itself' in t; assert 'the main screen is the monitor' in said('monitor'), t; ok('again, with the same places'); v.quit()
if part == 'only':      # only the monitor: pulled out, nothing may stay dark; and locked meanwhile
    boot(1); said('monitor only'); t = said('plug 8', 5); assert 'lit by itself, only' in t, t; t = said('plug 0', 5); assert 'unplugged' in t; assert 'alive' in said('echo alive'); assert shot('own_only') > 100; ok('only the monitor, then pulled out')
    said('monitor auto off'); t = said('plug 8', 5); assert 'lit by' not in t, t; t = said('monitor find', 5); assert 'The monitor is on' in t, t; said('plug 0', 5); said('monitor auto on'); ok('not by itself when switched off')
    assert 'lit by itself' in said('plug 8', 5); v.run('settings lock', '$ '); [v.key(k) for k in ('down', 'down', 'ret')]; time.sleep(.5); [(v.type(x), v.key('tab'), time.sleep(.2)) for x in ('tester', 'secret12')]; v.type('secret12'); v.key('ret'); time.sleep(3)
    v.key('meta_l', 'd'); said('plug 0', 0); v.key('meta_l', 'l'); time.sleep(5); assert 'unplugged' in v.text(); assert shot('own_lock') > 20; v.type('secret12\n'); time.sleep(3); assert 'alive' in said('echo alive'); ok('gone while locked'); v.quit()
if part == 'boot':      # built with the monitor there from the start
    boot(1); t = v.text(); assert 'lit by itself, both' in t and t.index('lit by itself') < t.index('READY'); ok('lit before the login page'); said('monitor beside left', 2); said('monitor main monitor', 2)
    m = len(v.text()); v.type('reboot\n'); time.sleep(4); v.wait('READY', 60); v.wait('$ '); t = v.text()[m:]; assert 'lit by itself, beside' in t, t; t = said('monitor'); assert 'to the left of the laptop; the main screen is the monitor' in t, t; ok('after a restart: the same places'); shot('own_boot')
    v.quit()
if part == 'same':      # built with the monitor there: the window for the screens, from beside each other to the same picture and back
    boot(1); said('monitor beside above', 3)
    for k in range(3):
        v.key('meta_l', 'shift', 'm'); time.sleep(1); [(v.key(x), time.sleep(.2)) for x in ('tab', 'right', 'ret')]; time.sleep(2); v.key('ret'); time.sleep(1); v.key('esc'); time.sleep(.5); shot('own_same%d' % k); t = v.text(); assert 'stopped after' not in t and 'EXCEPTION' not in t and 'firmware sets' not in t, t[-600:]
        t = said('monitor'); assert '1920x1200, shows 1920x1200' in t, t; said('monitor ' + ('beside', 'only', 'main monitor')[k], 2); said('monitor beside', 2)
        if k: v.key('meta_l', 'tab'); time.sleep(.5)
    v.key('meta_l', 'd'); time.sleep(.5); assert 'alive' in said('echo alive'); ok('the same on both, and back, without the firmware'); v.quit()
if part == 'rate':      # built with the monitor there: another rate and size, by command and in the window, also after a restart
    boot(1); said('monitor beside left', 3); t = said('monitor size', 2); assert '1920x1080@60,50' in t and '1280x720@60' in t, t; t = said('monitor size 2 1920x1080@50', 5); assert '50.0 pictures a second' in t and 'EXCEPTION' not in t and 'left out' not in t, t; ok('50 pictures a second')
    v.key('meta_l', 'shift', 'm'); time.sleep(1); [v.key('tab') for _ in range(9)]; shot('own_rate0'); m = len(v.text()); v.key('right'); v.key('tab'); shot('own_rate1'); v.key('ret'); time.sleep(3); t = v.text()[m:]; shot('own_rate2'); assert '1280x720' in t or '1920x1080, 60' in t, t; time.sleep(12); v.key('esc'); time.sleep(4); t = said('monitor size', 4); assert '50.0 pictures' in t and 'to the left' in said('monitor'), t; ok('another one in the window goes back by itself')
    m = len(v.text()); v.type('reboot\n'); time.sleep(4); v.wait('READY', 60); v.wait('$ '); time.sleep(4); t = said('monitor size', 4); assert '50.0 pictures' in t and 'to the left' in said('monitor'), t; ok('after a restart: the same rate'); v.quit()
if part == 'crash':     # it stops while the monitor is lit
    boot(1, 'PANIC'); [v.wait('monitor: the PC stopped', 80)]; v.wait('READY', 60); v.wait('$ '); assert 'made for' in said('monitor'); t = said('type /system/monitor-auto.cfg'); print(t[-200:]); ok('dark the next time')
    m = len(v.text()); v.type('reboot\n'); v.wait('PANIC', 60); v.wait('stays dark', 80); time.sleep(8); t = said('monitor auto'); assert 'stays dark' in t, t; ok('tried once more, then left alone'); v.quit()
