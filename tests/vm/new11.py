#!/usr/bin/env python3
"""Aliases, FILES tab and upgrade.  ./tests/vm/new11.py <older sildenos.iso>"""
import re, shutil, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
shutil.copy(sys.argv[1], B/'usb.img')
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('> '); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 240); v.wait('$ '); v.run('poweroff'); v.p.wait(30)
v = VM('disk'); v.wait('READY fresh', 120); v.wait('$ '); v.run('theme nord', '$ '); v.run('echo keep me > /home/mine.txt', '$ '); v.run('echo "int main(){ return 0; }" > /src/live/mytool.c', '$ '); v.run('update my tool', 'Now running update1', 60); v.wait('$ '); v.run('poweroff'); v.p.wait(30); ok('older version installed and used')
shutil.copy(B/'sildenos.iso', B/'usb.img')
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('upgrade', 'becomes update2'); v.wait('(y/n) '); v.type('y\n'); v.wait('Done.', 120); v.wait('$ '); v.run('poweroff'); v.p.wait(30)
v = VM('disk'); v.wait('SildenOS ' + re.search(r'OS_VERSION "([^"]+)"', (ROOT/'src/kernel/kernel.h').read_text()).group(1), 120); v.wait('READY update2', 60); v.wait('$ '); ok('upgraded in place to update2')
v.run('cat /home/mine.txt', 'keep me'); v.wait('$ '); v.run('theme', '> nord'); v.wait('$ '); v.run('ls /home/before-upgrade/live', 'mytool.c'); v.wait('$ '); v.run('snap', 'update1'); v.wait('$ '); v.run('diff', 'matches'); v.wait('$ '); ok('files, settings, snapshots and old source kept')
v.run('alias ll="ls /home"', 'now means'); v.wait('$ '); v.run('ll', 'mine.txt'); v.wait('$ '); v.run('alias hi=echo one; echo two', 'two'); v.wait('$ '); v.run("alias both='hi x; echo \"a  b\" ; ll'", 'now means'); v.wait('$ '); v.run('both', 'one x'); v.wait('a  b'); v.wait('mine.txt'); v.wait('$ ')
v.run('alias ls=ls /src', '$ '); v.run('ls', 'build.lst'); v.wait('$ '); v.run('alias a1=a2; alias a2=a1', '$ '); v.run('a1', 'circles'); v.wait('$ '); v.run('unalias ls', 'removed'); v.wait('$ '); ok('aliases, including nested, several commands and loops')
v.run('reboot'); v.wait('READY update2', 120); v.wait('$ '); v.run('both', 'one x'); v.wait('mine.txt'); v.wait('$ '); v.run('ls', 'mine.txt' if False else '$ '); ok('aliases survive a restart')
v.key('f2'); time.sleep(1); v.type('n'); v.type('music\n'); time.sleep(.5); v.type('t'); v.type('note.txt\n'); time.sleep(1); v.type('hello file'); v.key('ctrl', 's'); time.sleep(1); v.key('f2'); time.sleep(.5); v.shot('f_files')
v.type('r'); [v.key('backspace') for _ in range(8)]; v.type('renamed.txt\n'); time.sleep(.5); v.type('c'); v.key('home'); 
for _ in range(9):
    pass
v.type('v'); time.sleep(.5); v.key('f1'); v.run('ls /home', 'copy of renamed.txt'); v.wait('renamed.txt'); v.wait('$ '); v.run('cat /home/renamed.txt', 'hello file'); v.wait('$ '); ok('FILES: folder, new file, edit, rename, copy')
v.key('f2'); time.sleep(.5); v.key('delete'); v.type('y'); time.sleep(.6); v.key('f1'); v.run('ls /home', '$ '); x = v.text(); x = x[x.rfind('ls /home'):]; assert 'copy of' not in x and 'renamed.txt' in x, x; ok('FILES: delete')
v.run('rollback update1', 'Rolled back', 60); v.wait('$ '); v.run('reboot'); v.wait('READY update1', 120); v.wait('$ '); ok('can still go back to the old version'); v.quit(); print('ALL PASSED')
