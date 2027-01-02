#!/usr/bin/env python3
"""While the PC is locked, programs go on: one for Linux counts seconds into a file.    On the disk that smoke.py leaves.   tests/vm/lockwork.py"""
import re
from vm import *
from ffdisk import disk
def ok(s): print('  ok  ', s, flush=True)
D = B/'lockwork'; D.mkdir(exist_ok=True); (D/'c.c').write_text('#include <stdio.h>\n#include <unistd.h>\nint main(void) { int i; for (i = 1; i < 200; i++) { FILE *f = fopen("/home/n.txt", "w"); fprintf(f, "count %d.\\n", i); fclose(f); sleep(1); } }\n')
subprocess.run(['gcc', '-O1', '-static', '-o', str(D/'count'), str(D/'c.c')], check=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/system/t'], capture_output=True); subprocess.run(['mcopy', '-o', '-i', disk(), str(D/'count'), '::/system/t/'], check=True)
v = VM('disk', '--mem', '2000', '--kbd', 'ps2'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); v.run('cp /system/t/count /home/count', '$ ')
v.run('settings lock', '$ '); [v.key(k) for k in ('down', 'down', 'ret')]; time.sleep(.5); [(v.type(x), v.key('tab'), time.sleep(.2)) for x in ('tester', 'secret12')]; v.type('secret12'); v.key('ret'); time.sleep(3); v.key('f1'); time.sleep(.5)
n = lambda: int(re.findall(r'count (\d+)', v.text())[-1])
v.run('run /home/count'); time.sleep(3); v.key('meta_l', 'ret'); time.sleep(1.5); v.run('cat /home/n.txt', 'count '); time.sleep(.5); a = n(); ok(f'it counts: {a}')
t = time.time(); v.key('meta_l', 'l'); v.wait('LOGIN locked', 10); time.sleep(25); v.type('secret12\n'); v.wait('LOGIN ok', 30); time.sleep(.5); v.run('cat /home/n.txt', 'count '); time.sleep(.5); b = n(); s = time.time() - t
print(f'       {b - a} seconds were counted in {s:.0f}'); assert b - a >= s - 5, (a, b, s); ok('it went on while the PC was locked'); v.quit(); print('ALL PASSED')
