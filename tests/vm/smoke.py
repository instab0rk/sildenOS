#!/usr/bin/env python3
"""A quick look before and after a release: the stick starts, installs, and the installed system starts.
   tests/vm/smoke.py            tests/vm/smoke.py online   then also asks the real GitHub: this must be the newest version there"""
import re
from vm import *
V = re.search(r'OS_VERSION "([^"]+)"', (ROOT/'src/kernel/kernel.h').read_text())[1]
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb'); v.wait('READY fresh', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120); v.run('install', 'cancel): ', 120); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE', 60); time.sleep(1); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 900); v.wait('$ '); v.quit(); print('  ok   installed', flush=True)
v = VM('disk', '--mem', '2000'); v.wait('SildenOS ' + V, 300); v.wait('READY fresh', 300); v.wait('NET online', 120); v.run('keymap us', '$ ', 120); print(f'  ok   {V} runs', flush=True)
if 'online' in sys.argv:
    for _ in range(6):                                                  # GitHub may need a moment until the release is the latest one
        m = len(v.text()); v.run('update', 'This is version'); v.wait('$ ', 200); t = v.text()[m:]; print(t[-600:], flush=True)
        if 'You have the newest version' in t: break
        time.sleep(20)
    else: raise SystemExit('the release is not seen as the newest')
    v.run('get https://github.com/instab0rk/sildenOS/releases/latest/download/SHA256SUMS /home/sums.txt', 'bytes', 200); v.wait('$ '); v.run('cat /home/sums.txt', f'sildenos-{V}.pack', 60); print('  ok   and GitHub has it, seen from inside', flush=True)
v.quit(); print('ALL PASSED')
