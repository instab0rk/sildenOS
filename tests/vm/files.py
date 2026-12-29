#!/usr/bin/env python3
"""The folder that Linux shares with sildenOS: the same work there and in a normal file system must give the same (linux/system/filetest).
Run it after tests/vm/firefox.py, which leaves an installed disk.    tests/vm/files.py"""
import re, sys
from vm import *
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/kernel'), str(ROOT/'linux/system.img'), '::/system/linux/'], check=True); [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
subprocess.run(['mdeltree', '-i', disk(), '::/home/programs/built-in', '::/home/programs/SILDSCOPE'], capture_output=True)      # filetest expects only NETWORK_TOOL there
put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nshare=home\nhow=vm\n'); put('/system/linux/linux.cfg', b'append=app=/silden/filetest\n')
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.key('f5'); time.sleep(1); v.key('ret')
try: v.wait('FILETEST END', 400)
finally:
    t = re.sub('\x01.|\x1b\\[[0-9;]*m', '', v.text()); i = t.find('LINUX @up'); print('\n'.join(l[6:206] for l in t[i:].split('\n') if l.startswith('LINUX') and 'Crash' not in l)); put_ = time.sleep(4); v.quit(); put('/system/linux/linux.cfg', b'\n')
# with /home on STDfs the programs that come with sildenOS could not be taken away above: then all three must still be there, as they were
bad = re.findall(r'FILETEST BAD (.*)', t); kept = [l.split()[-1] for l in t[t.find('FILETEST BAD programs'):].split('\n') if ' silden silden ' in l]
assert 'FILETEST END' in t and (not bad and t.count('FILETEST ok') == 8 or bad == ['programs'] and kept == ['NETWORK_TOOL', 'SILDSCOPE', 'built-in'] and t.count('FILETEST ok') == 7), (bad, kept); print('ALL PASSED')
