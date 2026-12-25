#!/usr/bin/env python3
"""The ISO started as a disc, as Ventoy does it: the small system in it has no Linux, but install and upgrade must still bring it to the disk.
An argument: an older ISO to install first (default: this one)."""
import re, sys, hashlib
from vm import *
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def rd(p): return subprocess.run(['mtype', '-i', disk(), '::' + p], capture_output=True).stdout
def same(): return [n for n in ('system.img', 'kernel', 'test.img') if hashlib.md5(rd('/silden/linux/' + n)).digest() != hashlib.md5((ROOT/'linux'/n).read_bytes()).digest()]
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('cd'); v.wait('READY fresh', 200); v.wait('$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 300); time.sleep(1); m = v.text().find('1/5'); print(clean(v.text()[m:])[:900]); v.quit()
assert not same(), ('missing or different after install:', same()); ok('install from a disc brings Linux as well')
subprocess.run(['mdel', '-i', disk(), '::/silden/linux/system.img', '::/silden/linux/kernel'], check=True)
v = VM('disk'); v.wait('READY fresh', 120); v.wait('$ '); time.sleep(1); v.run('keymap us', '$ '); v.run('browser firefox', '$ '); time.sleep(.5); t = clean(v.text()); assert 'type upgrade' in t; v.shot('disc_missing'); v.quit(); ok('without it, SildenOS says what to do')
v = VM('cd'); v.wait('READY fresh', 200); v.wait('$ '); v.run('upgrade', '(y/n) '); v.type('y\n'); v.wait('Done.', 300); time.sleep(1); print(clean(v.text())[-700:]); v.quit(); assert not same(), same(); ok('upgrade from a disc repairs it')
v = VM('disk', '--mem', '4500'); v.wait('READY update1', 120); v.wait('$ '); time.sleep(1); v.key('f5'); time.sleep(2); v.shot('disc_f5'); v.key('f1'); time.sleep(.5); m = len(v.text()); v.run('browser', '$ '); time.sleep(.5); assert 'tab is Firefox' in clean(v.text()[m:]), clean(v.text()[m:]); v.quit(); ok('the WEB tab is Firefox again'); print('ALL PASSED')
