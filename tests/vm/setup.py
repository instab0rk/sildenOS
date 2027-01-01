#!/usr/bin/env python3
"""The installer's menu (src/kernel/setup.c): install, upgrade, repair, and no system to play with.    tests/vm/setup.py"""
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb'); v.menus = 1 << 30; v.wait('SETUP menu', 300); time.sleep(1); v.shot('se_menu'); assert 'READY' in v.text(); ok('the stick starts with the menu')
v.key('u'); time.sleep(1); assert v.text().count('SETUP') == 1 and 'Found an installed' not in v.text(); ok('nothing to upgrade yet')
v.key('h'); v.wait('Enter: back', 90); v.key('ret'); v.wait('SETUP menu', 30); ok('hardware')
v.key('i'); v.wait('SETUP Which disk?', 30); time.sleep(1); v.shot('se_disks'); v.key('ret'); v.wait('type', 30); v.type('no\n'); v.wait('SETUP menu', 30); ok('another word than ERASE changes nothing')
v.key('i'); v.wait('SETUP Which disk?', 30); time.sleep(.5); v.key('ret'); v.wait('type', 30); v.type('ERASE\n'); v.wait('Installed and verified', 900); v.wait('SETUP done', 30); v.wait('SETUP menu', 30); time.sleep(1); v.shot('se_after'); ok('installed, and the menu is back by itself')
v.key('u'); v.wait('Continue?', 60); v.type('y\n'); v.wait('Done.', 600); v.wait('SETUP menu', 30); ok('upgraded')
v.key('r'); v.wait('Which one should start', 90); assert 'update1' in v.text(); v.type('1\n'); v.wait('Done.', 60); v.wait('Enter: back', 30); v.type('restart\n'); v.wait('READY', 300); ok('repaired, and an older snapshot chosen; restart typed there restarts'); v.quit()
v = VM('disk', '--mem', '2000'); v.wait('READY', 300); assert 'SETUP' not in v.text(); ok('the disk starts the system'); v.quit(); print('ALL PASSED')
