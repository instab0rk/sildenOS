#!/usr/bin/env python3
"""Text is marked in the search window, and programs that start with the PC.    On the disk that smoke.py leaves.   tests/vm/marking.py"""
import re
from vm import *
from ffdisk import disk, put
def ok(s): print('  ok  ', s, flush=True)
put('/system/startup.cfg', b'steam=on\ndiscord=on\n'); v = VM('disk', '--mem', '2000', '--kbd', 'ps2'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(16); c = lambda: re.sub('\x01.', '', v.text())
assert 'starts with the PC' not in c(), c()[-500:]; ok('not installed: nothing is started')
v.run('steam boot', 'Steam starts with the PC'); v.run('programs boot discord off', 'Discord does not start with the PC'); v.run('cat /system/startup.cfg', 'discord=off'); ok('the commands')
v.key('meta_l', 'spc'); time.sleep(1); v.type('settings power'); v.key('ctrl', 'shift', 'left'); time.sleep(.5); v.shot('mark'); v.type('sound'); time.sleep(.6); v.shot('mark2'); v.key('ctrl', 'a'); v.key('ctrl', 'c'); v.key('esc'); time.sleep(.4); v.type('echo '); v.key('ctrl', 'v'); v.type('\n'); v.wait('\nsettings sound', 10); ok('marked in the search window, copied, and pasted in the terminal'); v.quit(); print('ALL PASSED')
