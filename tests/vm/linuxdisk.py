#!/usr/bin/env python3
"""The disk of the Linux behind the WEB tab (src/kernel/vmdev.c): a program writes there as Firefox does, large pieces and small ones all over, many of which have to be
on the disk for certain; after a restart, and after pulling the plug, everything is there and right. Needs what film.py needs.    tests/vm/linuxdisk.py"""
from ffdisk import *
import shutil
D = B/'lindisk'; shutil.rmtree(D, ignore_errors=True); D.mkdir(); img = B/'lindisk.img'; shutil.copy(ROOT/'linux/system.img', img)
(D/'disktest').write_text(r'''#!/bin/bash
cd $HOME; say() { echo "disktest: $*"; }; ms() { echo $((${EPOCHREALTIME/./} / 1000)); }
if [ -e sums ]; then sha256sum -c --quiet sums && say "all $(wc -l < sums) files are right"; [ -e plug ] && sha256sum -c --quiet plug && say "what was certain before the plug was pulled is right"; fi
if [ ! -e sums ]; then
  t=$(ms); for i in 1 2 3; do head -c 40000000 /dev/urandom > big$i; done; sync; say "120 MB took $(($(ms) - t)) ms"
  t=$(ms); for i in $(seq 60); do dd if=/dev/urandom of=big$((i % 3 + 1)) bs=4096 count=1 seek=$((RANDOM % 9000)) conv=notrunc,fsync 2>/dev/null; done; say "60 small writes, each for certain, took $(($(ms) - t)) ms"
  t=$(ms); mkdir -p many; for i in $(seq 400); do echo "$i $RANDOM" > many/$i; done; sync; say "400 small files took $(($(ms) - t)) ms"
  sha256sum big* many/* > sums; sync; say "written"
else
  head -c 20000000 /dev/urandom > last; sync last; sha256sum last > plug; sync; say "now pull the plug"; head -c 90000000 /dev/urandom > lost; sleep 60
fi
''')
(D/'disktest').chmod(0o755); subprocess.run(['mksquashfs', str(D), str(img), '-no-recovery', '-keep-as-directory', '-no-xattrs', '-quiet', '-no-progress'], check=True); prepare('/lindisk/disktest', img)
def go(until, t=200):
    v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.key('f5'); time.sleep(1); v.key('ret')
    try: v.wait(until, t)
    finally: s = clean(v.text()); print('\n'.join('       ' + l[:200] for l in s.split('\n') if 'disktest' in l or 'slow:' in l or 'vm: ' in l or 'disk of Linux' in l or 'EXT4' in l or 'I/O error' in l), flush=True)
    assert 'are lost' not in s and 'I/O error' not in s and 'EXT4-fs error' not in s, s[-3000:]; return v, s
v, s = go('disktest: written'); v.wait('vm: Linux has', 40); time.sleep(1); v.quit(); ok('written')
v, s = go('now pull the plug'); assert 'all 403 files are right' in s; ok('after a restart everything is there'); v.quit()
v, s = go('now pull the plug'); assert 'all 403 files are right' in s and 'plug was pulled is right' in s; v.quit(); ok('and after the plug was pulled')
print('ALL PASSED')
