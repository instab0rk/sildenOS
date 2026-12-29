#!/usr/bin/env python3
"""The first minute after the start, while Firefox starts behind the desktop: how long a key takes to be answered, and what kept the main core (the command lag).
Needs build/disk_ff.img: a copy of the disk that firefox.py leaves."""
import re
from vm import *
from ffdisk import disk, put, clean, ok
subprocess.run(['cp', '--sparse=always', str(B/'disk_ff.img'), str(B/'disk.img')], check=True)
for f in ('kernel.efi', 'meta.txt'): put('/system/snap/fresh/' + f, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + f], capture_output=True, check=True).stdout)
subprocess.run(['mdel', '-i', disk(), '::/system/linux/starting'], capture_output=True); put('/system/browser.cfg', b'web=firefox\nstart=on\nwait=0\nshare=home\nhow=vm\n')
v = VM('disk', '--mem', '4500', '--kbd', 'ps2', '--smp', '4,cores=2,threads=2'); v.wait('READY', 250); t0 = time.time(); v.wait('$ '); v.run('keymap us', '$ '); lag = []; n = 0
while time.time() - t0 < 62: v.mark = len(v.text()); n += 1; v.type(f'echo {n}'); a = time.time(); v.key('ret'); v.wait('$ ', 40); lag.append(time.time() - a); time.sleep(.7)
lag.sort(); print(f'       {len(lag)} commands: half of them answered within {lag[len(lag)//2]:.2f} s, the slowest took {lag[-1]:.2f} s'); m = len(v.text()); v.run('lag', 'longest just now'); time.sleep(1); print(clean(v.text()[m:]))
print('\n'.join(l for l in clean(v.text()).split('\n') if 'disk of Linux' in l or 'a picture' in l or l.startswith('slow'))); v.quit()
