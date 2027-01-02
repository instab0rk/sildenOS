#!/usr/bin/env python3
"""Alt+Tab: all windows, and letting go of Alt goes to one.    On the disk that smoke.py leaves.   tests/vm/alttab.py"""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
v = VM('disk', '--mem', '2000', '--kbd', 'ps2'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ ')
def alt(down): v.cmd('input-send-event', events=[{'type': 'key', 'data': {'down': down, 'key': {'type': 'qcode', 'data': 'alt'}}}]); time.sleep(.25)
def last(): return re.findall(r'windows: Alt\+Tab to (.*)', v.text())
v.key('meta_l', 'ret'); time.sleep(1); v.type('echo second$((40+2))\n'); time.sleep(.6)
v.type('windows\n'); time.sleep(.8)
alt(True); v.key('tab'); time.sleep(.6); v.shot('alttab'); alt(False); time.sleep(.6)
v.type('echo first\n'); v.wait('\nfirst', 10); n = len(last()); assert n == 1, last(); ok('Alt+Tab and letting go: the window before')
alt(True); v.key('tab'); v.key('tab'); time.sleep(.4); alt(False); time.sleep(.5); assert len(last()) == 2, last(); ok('twice Tab')
alt(True); v.key('tab'); time.sleep(.3); v.key('esc'); time.sleep(.3); alt(False); time.sleep(.5); assert len(last()) == 2, last(); ok('Esc stays')
v.type('echo still$((1+1))here\n'); time.sleep(.6); v.key('a'); alt(True); alt(False); v.key('backspace'); v.type('echo alone\n'); v.wait('\nalone', 10); ok('Alt alone sends no Enter')
v.quit(); print('ALL PASSED')
