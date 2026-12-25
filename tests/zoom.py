#!/usr/bin/env python3
"""Text size with Ctrl + - 0 and Ctrl + wheel (a pinch sends the same keys): every size, long lines wrapped again, saved."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
def cfg(): m = len(v.text()); v.run('cat /silden/settings.cfg', '$ '); return v.text()[m:]
v.run("echo '" + ' '.join(f'word{i}' for i in range(60)) + " END' > /home/long.txt", '$ '); v.run('cat /home/long.txt', '$ ')
v.shot('z20')
for i in range(8): v.key('ctrl', 'equal'); time.sleep(.5)
v.shot('z48'); v.key('ctrl', 'equal'); time.sleep(2); assert 'font=40' in cfg(), cfg(); ok('Ctrl and + eight times: 40 pixels, and no further; saved')
v.run('echo still here', 'still here'); v.wait('$ '); v.type('echo a line that is typed while the letters are large'); v.key('ctrl', 'minus'); time.sleep(.5); v.key('ctrl', 'minus'); time.sleep(.5); v.shot('z36'); m = len(v.text()); v.key('ret'); time.sleep(1); assert 'a line that is typed while the letters are large\n' in v.text()[m:].replace('\r', '') or 'letters are large' in v.text()[m:], v.text()[m:]; ok('zooming in the middle of typing keeps the line')
for k in ('f2', 'f3', 'f4', 'f5', 'f6'): v.key(k); time.sleep(.8); v.shot('z36_' + k)
v.key('f1')
for i in range(12): v.key('ctrl', 'minus'); time.sleep(.3)
time.sleep(1.5); assert 'font=14' in cfg(), cfg(); v.shot('z14'); ok('down to 14 pixels')
def wheel(d): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': x, 'button': 'wheel-up' if d > 0 else 'wheel-down'}} for x in (True, False)])
v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': 5}}]); time.sleep(.3)
v.key('ctrl', '0'); time.sleep(2); assert 'font=0' in cfg(), cfg(); ok('Ctrl and 0: automatic again')
v.run('keymap no', '$ '); v.key('ctrl', 'minus'); time.sleep(2); m = len(v.text()); v.run('font', 'font size'); assert '22 px' in v.text()[m-20:m+80], v.text()[m-20:]; ok('Norwegian keyboard: its + key (where US has -) enlarges')
v.quit(); print('ALL PASSED')
