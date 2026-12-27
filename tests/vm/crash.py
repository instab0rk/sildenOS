#!/usr/bin/env python3
"""What a crash leaves behind: who called, a warning when the processor ran where no program is, and "log crash" after a start that did not end properly.   tests/vm/crash.py"""
from vm import *
import re
def ok(s): print('  ok  ', s, flush=True)
def out(c, end='$ ', s=30): m = len(v.text()); v.run(c); v.mark = m + len(c); v.wait(end, s); time.sleep(.5); return re.sub('\x01.', '', v.text()[m:])
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); assert 'did not end properly' not in v.text(); ok('the first start says nothing'); v.run('keymap us', '$ ')
v.run('echo "int main(){ unsigned char *p = malloc(64); p[0] = 0x0f; p[1] = 0x0b; ((void (*)(void))p)(); return 0; }" > /home/wild.c', '$ '); t = out('run /home/wild.c', 'restart the PC'); assert 'CRASH in wild.c' in t and 'no program is' in t, t; ok('running where no program is: says that memory may be damaged')
v.run('echo "int main(){ long long a = 0xdead000000000000ULL; *(int*)a = 1; }" > /home/bad.c', '$ '); t = out('run /home/bad.c', 'CRASH in bad.c'); time.sleep(1); t = re.sub('\x01.', '', v.text()[v.text().rfind('CRASH in bad.c'):]); assert 'from' in t and 'sildenOS+' in t and 'no program is' not in t, t; print('      ', *t.split('\n')[:4], sep='\n       '); ok('an ordinary crash says who called')
time.sleep(4); m = len(v.text()); v.run('reboot'); time.sleep(3); v.mark = m; v.wait('READY', 120); v.wait('$ '); assert 'did not end properly' not in v.text()[m:]; ok('a proper restart: nothing to say')
time.sleep(1); m = len(v.text()); v.run('echo the last words', '$ '); out('run /home/bad.c', 'CRASH in bad.c'); time.sleep(5); m = len(v.text()); v.cmd('system_reset'); time.sleep(3); v.mark = m; v.wait('did not end properly', 120); v.wait('$ '); ok('cut off: the next start says so')
t = out('log crash bad.c') + out('log crash EXCEPTION') + out('log crash crash'); assert 'EXCEPTION 13' in t and 'crash at' in t, t; ok('and log crash shows it')
time.sleep(1); m = len(v.text()); v.run('reboot'); time.sleep(3); v.mark = m; v.wait('READY', 120); assert 'did not end properly' not in v.text()[m:]; ok('only once'); v.quit(); print('ALL PASSED')
