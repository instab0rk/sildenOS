#!/usr/bin/env python3
"""Types commands into the disk that another test left, and prints what comes back, for trying something out.    tests/vm/say.py "tools" "git --version" ...    LOG=1: also the log's end; MEM=8000"""
import re, sys
from ffdisk import *
def done(x): return re.search(r'root@\S+ \[\w+\]\$ ', clean(x))      # the prompt is back; the log may write behind it
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
if (ROOT/'linux/tools.img').exists(): subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/tools.img'), '::/system/linux/tools.img'], check=True)
v = VM('disk', '--mem', os.environ.get('MEM', '4000')); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
for c in sys.argv[1:]:
    a = time.time(); m = len(v.text()); v.type(c + '\n'); time.sleep(.5)
    while time.time() - a < float(os.environ.get('T', 120)) and not done(v.text()[m:]): time.sleep(.2)
    print(clean(v.text()[m:]), f'\n== {time.time() - a:.1f} s', flush=True)
v.shot('say'); v.quit()
