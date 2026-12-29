#!/usr/bin/env python3
"""How long Firefox takes to start, step by step ("browser report"), the first time after the computer was switched on and the times after that. build/disk.img must have Firefox on it
(foxdirect.py leaves it there); the kernel comes from build/esp.img.    tests/vm/foxstart.py [how many times]"""
import re, sys
from vm import *
from ffdisk import put, clean
for n in ('kernel.efi', 'meta.txt'): put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout)
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); took = []; asked = []
for i in range(int(sys.argv[1]) if len(sys.argv) > 1 else 3):
    m = len(v.text()); i or v.key('f5'); time.sleep(.5); v.key('ret'); e = time.time() + 150
    while 'ms after the start' not in v.text()[m:]: assert time.time() < e, clean(v.text())[-2500:]; time.sleep(.5)
    time.sleep(2); x = clean(v.text()[m:]); asked += [int(re.findall(r'for memory, asked (\d+) times', x)[-1])]; took += [int(re.findall(r'a picture (\d+) ms', x)[-1])]
    for w in (r'The start took.*', r'Programs, in the last.*', r'Longest wait for a turn.*', r'firefox: \d+ turns.*', r'firefox: the lock.*', r'firefox: page faults:.*'): print('      ', (re.findall(w, x) or ['-'])[0][:700], flush=True)
    m = len(v.text()); v.key('ctrl', 'q'); e = time.time() + 60
    while 'firefox: ended' not in v.text()[m:]: assert time.time() < e, clean(v.text())[-2500:]; time.sleep(.3)
    time.sleep(3)
print('  ok   started in', took, 'ms'); v.quit(); assert max(asked) < 25, ('the firmware is asked for memory too often', asked); print('  ok   the firmware was asked for memory', asked, 'times'); print('ALL PASSED')
# Later starts look slower in the emulator without KVM: it has to throw away what it translated when memory that held a program is used again. A real processor does not
