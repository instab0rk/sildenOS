#!/usr/bin/env python3
"""Quick settings, the calendar and reminders, the wallpaper and the trash.   tests/vm/daily.py [trash | calendar | look]"""
import re, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(.5)
def out(c): m = len(v.text()); v.type(c + '\n'); time.sleep(.3); time.sleep(1); return v.text()[m:]
def keys(*k):
    m = len(v.text())
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.2)
    time.sleep(.6); return v.text()[m:]
def has(t, *w):
    for x in w: assert x in t, (x, t[-600:])
part = sys.argv[1] if len(sys.argv) > 1 else ''
if part in ('', 'trash'):
    out('echo one > /home/a.txt'); out('mkdir /home/d'); out('echo two > /home/d/b.txt'); has(out('rm /home/a.txt /home/d'), 'trash: /home/a.txt', 'trash: /home/d'); t = out('trash'); has(t, '/home/a.txt', '/home/d/'); ok('rm goes to the trash')
    has(out('trash back a.txt'), 'Back again: /home/a.txt'); out('rm /home/a.txt'); out('echo new > /home/a.txt'); has(out('trash back a.txt'), '/home/a-2.txt'); has(out('cat /home/a-2.txt'), 'one'); has(out('trash back'), '/home/d'); has(out('cat /home/d/b.txt'), 'two'); has(out('trash'), 'is empty'); ok('and back, also when the name is taken')
    out('rm -f /home/a.txt'); has(out('trash'), 'is empty'); ok('rm -f: for good')
    v.key('f2'); time.sleep(.8); keys('h'); r = keys('delete'); has(r, 'trash: /home/'); v.shot('da_files'); has(keys(('ctrl', 'z')), 'trash: back to'); keys('delete'); keys('b'); v.shot('da_bin'); has(keys('ret'), 'trash: back to'); keys('esc'); keys('delete', 'b', 'e'); v.shot('da_empty'); keys('y'); v.shot('da_emptied'); keys('esc'); v.key('f1'); has(out('trash'), 'is empty'); ok('FILES: Del, Ctrl+Z, the trash, empty')
if part in ('', 'calendar'):
    has(out('remind'), 'No reminders'); has(out('remind 24.12 every year presents'), '12-24 09:00 every year presents'); has(out('remind in 1 minute tea is ready'), 'tea is ready'); has(out('remind friday 9:00 every week meeting'), 'Friday'); has(out('remind tomorrow 8:15 call home'), '08:15 call home'); has(out('remind blah'), 'I will remind') ; has(out('remind 31.2 x'), 'When, and what'); has(out('remind'), 'presents', 'meeting', 'call home'); ok('remind')
    keys(('meta_l', 'c')); v.shot('da_cal'); keys('right', 'tab', 'n'); v.type('18:30 dinner with everybody'); time.sleep(.4); v.shot('da_calnew'); has(keys('ret'), 'reminder: 18:30 dinner'); v.shot('da_cal2'); keys('pgdn', 'pgdn', 'down'); v.shot('da_cal3'); keys('home', 'esc'); has(out('cat /home/reminders.txt'), '18:30 dinner with everybody'); ok('the calendar')
    v.wait('notify: ', 90); time.sleep(1); v.shot('da_toast'); assert 'tea is ready' in v.text(); ok('the reminder comes')
if part in ('', 'look'):
    has(v.text(), 'wallpaper: sunset, '); v.shot('da_sunset'); ok('there from the start')
    for n in ('highway', 'city', 'peaks', 'ocean', 'pyramid', 'planet', 'tunnel', 'circuit', 'dunes', 'contours', 'stars'):
        m = len(v.text()); v.key('meta_l', 'shift', 'w'); time.sleep(3); r = v.text()[m:]; has(r, f'wallpaper: {n}, '); print('      ', re.search(r'wallpaper: .*', r)[0]); out('ls /src'); v.shot('da_' + n)
    keys(('meta_l', 'ret')); out('ls /'); time.sleep(.5); v.shot('da_tiles'); out('theme nord'); time.sleep(3); v.shot('da_light'); out('theme silden'); out('mkdir /home/pictures/wallpapers'); out('screenshot /home/pictures/wallpapers/mine.png'); time.sleep(1); m = len(v.text()); keys(('meta_l', 'shift', 'w')); time.sleep(3); has(v.text()[m:], 'wallpaper: /home/pictures/wallpapers/mine.png, '); out('clear'); time.sleep(.5); v.shot('da_mine'); has(out('wallpaper nothing.png'), 'no such picture'); out('wallpaper off'); ok('the wallpapers')
    keys(('meta_l', 'a')); v.shot('da_quick'); has(keys('right'), 'settings: '); keys('down', 'right'); time.sleep(2); v.shot('da_quick2'); keys('up', 'up', 'up'); v.shot('da_quick3'); keys('esc'); keys(('meta_l', 'a'), ('meta_l', 'a')); v.shot('da_quick4'); ok('quick settings')
    print(out('brightness')[-200:])
print('ALL PASSED')
