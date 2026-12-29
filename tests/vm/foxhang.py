#!/usr/bin/env python3
"""Firefox as a program of sildenOS, with other programs beside it: the main core asks how the programs are while they work, and must never wait for somebody who waits for it (up to 1.82 it stood still
40 s after the first picture). Needs the disk that tests/vm/ffvideo.py or foxdirect.py leaves.   tests/vm/foxhang.py [rounds]"""
import sys
from vm import *
from ffdisk import clean, put, disk
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
v = VM('disk', '--mem', '4500', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 200); v.wait('NET online', 60); v.wait('$ '); v.run('keymap us', '$ ')
def do(c, end, t=40):
    m = len(v.text()); v.type(c + '\n'); e = time.time() + t
    while end not in v.text()[m:]:
        if time.time() > e: v.shot('foxhang'); print(clean(v.text())[-2500:]); v.quit(); raise SystemExit(f'it stands still after {c}')
        time.sleep(.1)
# the programs are asked about from the first moment, when they use the disk the most
v.run('web about:blank', '$ '); v.key('f1'); time.sleep(1)
for i in range(int(sys.argv[1]) if len(sys.argv) > 1 else 40):
    do('browser report', 'A photo of this helps'); i % 4 == 0 and do('lx ls -R /usr/share/doc', 'ended with')
while '40 s; ' not in v.text(): time.sleep(1)
do('lx uname -a', 'ended with'); do('echo still here', 'here'); print('  ok   it never stood still', flush=True)
# closed at any moment: what it leaves behind is ended while it runs on other cores
for s in (0, 2, 5, 9, 14, 22, 3, 30):
    do('browser close', 'firefox: ended', 60); time.sleep(1); do('browser open', '$ '); v.key('f1'); time.sleep(s); print('  ok   closed, and opened for', s, 's', flush=True)
do('browser close', 'firefox: ended', 60); time.sleep(3); do('echo still here', 'here'); t = clean(v.text()); bad = [l for l in t.split('\n') if 'exception' in l or 'not given back' in l or 'crashed' in l]
v.quit(); assert not bad, bad[:5]; print('ALL PASSED')
