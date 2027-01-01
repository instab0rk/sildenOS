#!/usr/bin/env python3
"""Apple's Norwegian keyboard: keymap no-mac, in the terminal.    tests/vm/keymac.py"""
import re
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--kbd', 'ps2'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keyboard own', '$ '); v.run('keymap no-mac', '$ ')
def types(*keys):
    n = len(v.text()); v.type('echo '); v.key('shift', '2'); [v.key(*k.split('+')) for k in keys]; v.key('shift', '2'); v.key('ret'); time.sleep(.8); t = re.sub('\x01.|\x1b\\[[0-9;]*m', '', v.text()[n:]); return t
bad = 0
for keys, want in (('grave_accent shift+grave_accent less shift+less', "<>'§"), ('alt+7 alt+shift+7 alt+8 alt+shift+8 alt_r+9 alt_r+shift+9', '|\\[{]}'), ('backslash shift+backslash alt+backslash', "@*'"), ('bracket_left semicolon apostrophe shift+semicolon', 'åøæØ'), ('minus shift+minus alt+4 shift+7', '+?€/'), ('bracket_right shift+bracket_right', '¨^'), ('slash shift+slash shift+comma shift+dot', '-_;:')):
    t = types(*keys.split()); good = want in t; bad += not good; print('  ok  ' if good else ' WRONG', keys, '->', repr(t), want)
v.shot('keymac'); v.quit(); print('ALL PASSED' if not bad else 'FAILED')
