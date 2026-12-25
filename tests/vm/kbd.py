#!/usr/bin/env python3
# The built-in keyboard read by SildenOS itself (a laptop has a PS/2 keyboard, not USB): the whole Norwegian layout.
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ ')
assert 'keyboard: own driver' in v.text(), re.findall('keyboard: .*', v.text()); ok('PS/2 keyboard taken over from the firmware')
v.run('keymap us', '$ '); v.run('echo still typing', 'still typing'); v.wait('$ '); ok('typing through the own driver')
v.run('echo "int main(){ for(;;); }" > /home/loop.c', '$ '); v.run('run /home/loop.c'); time.sleep(3); v.key('ctrl', 'c'); v.wait('stopped', 20); v.wait('$ '); ok('Ctrl+C stops an endless loop')
v.run('keymap no', '$ '); m0 = len(v.text())
v.type('echo '); v.key('backslash')                                   # the key next to Enter: '
for k in [['less'], ['shift', 'less'], ['alt_r', 'less'], ['shift', '2'], ['alt_r', '2'], ['bracket_left'], ['semicolon'], ['apostrophe'],
          ['shift', 'bracket_left'], ['alt_r', 'e'], ['shift', 'backslash'], ['minus'], ['alt_r', '7'], ['alt_r', '0'], ['grave_accent'], ['shift', 'grave_accent']]:
    v.key(*k)
v.key('backslash'); v.key('ret'); time.sleep(1); v.wait('$ ')
want = '<>|"@åøæÅ€*+{}|§'
assert want in v.text()[m0:], v.text()[m0:][-300:]; ok('< > | and the other Norwegian keys: ' + want)
v.type('echo '); v.mark = len(v.text()); v.key('caps_lock'); v.type('abc'); v.key('bracket_left'); v.key('caps_lock'); v.key('ret'); v.wait('ABCÅ'); v.wait('$ '); ok('Caps Lock')
v.key('up'); v.key('up'); v.key('down'); v.key('ret'); v.wait('ABCÅ'); v.wait('$ '); ok('arrows recall history')
v.key('meta_l', 'shift', 'right'); time.sleep(1); v.shot('k_files'); v.key('f1'); time.sleep(.5)
v.run('keyboard', 'own driver'); v.wait('$ '); v.run('keyboard firmware', 'firmware driver'); v.wait('$ ')
v.run('echo via firmware', 'via firmware'); v.wait('$ '); v.run('keyboard own', 'own driver'); v.wait('$ '); v.run('echo back again', 'back again'); v.wait('$ '); ok('keyboard firmware / own switches at once')
v.run('reboot'); v.wait('READY', 120); v.wait('$ '); assert re.findall('keyboard: .*', v.text())[-1].startswith('keyboard: own'); v.run('echo after restart', 'after restart'); ok('still works after a restart')
v.quit(); print('ALL PASSED')
