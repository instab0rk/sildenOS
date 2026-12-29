#!/usr/bin/env python3
"""An installation from before 1.82, whose Firefox lived in a virtual machine: opening it brings program and profile over, without the internet. Needs the disk that firefox.py leaves, as build/disk.img.    tests/vm/foxmove.py"""
import re
from vm import *
from ffdisk import put, ok, clean
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
put('/system/linux/linux.cfg', b''); put('/system/linux/firefox.txt', b'162.0'); put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nshare=home\n'); subprocess.run(['mcopy', '-o', '-i', __import__('ffdisk').disk(), str(ROOT/'linux/system.img'), '::/system/linux/system.img'], check=True)
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 150); v.run('keymap us', '$ '); m = len(v.text()); v.key('f5'); time.sleep(1); v.shot('fm1'); v.key('ret'); t0 = time.time(); shown = 0
while 'firefox: a picture' not in v.text()[m:]:
    time.sleep(1); t = v.text()[m:]
    if time.time() - t0 > 15 and not shown: shown = 1; v.shot('fm2')
    if 'firefox: ended' in t or time.time() - t0 > 500: v.shot('fm3'); print(clean(v.text())[-2500:]); v.quit(); raise SystemExit('it did not come')
print('       %.0f s until its first picture' % (time.time() - t0)); assert 'its profile came along' in v.text(), clean(v.text())[-2500:]; ok('Firefox and its profile are out of the virtual machine'); time.sleep(15); v.shot('fm4')
v.key('f1'); time.sleep(1); v.run('browser', '$ '); v.run('ls /home/.firefox', '$ '); print(clean(v.text())[-900:]); assert 'as a program of sildenOS' in v.text(); v.run('browser close', 'firefox: ended', 40); time.sleep(4); v.run('browser tidy', 'is gone', 20); ok('browser tidy removes the old disk'); v.quit(); print('ALL PASSED')
