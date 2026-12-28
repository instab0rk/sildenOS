#!/usr/bin/env python3
"""A dock with a network port is unplugged while the port is in use, and plugged in again. The firmware takes its driver away at that moment, so sildenOS must have let go of it.
Needs a build with -DNET_TESTPULL in src/build.lst"""
import re, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 40)
for i in range(3):
    m = v.mark = len(v.text()); v.wait('PULL out', 30); time.sleep(3); t = v.text()[m:]; print('      ', re.findall('PULL.*|NET.*', t)); assert re.search(r'PULL out: \w+, 0 left', t), 'the firmware could not take it away'; assert 'NET unplugged' in t; ok('unplugged: let go of')
    v.mark = m; v.wait('PULL back', 30); v.mark = len(v.text()) - 20; v.wait('NET online', 40); ok('plugged in again: online')
assert 'PANIC' not in v.text() and 'EXCEPTION' not in v.text(); v.quit(); print('ALL PASSED')
