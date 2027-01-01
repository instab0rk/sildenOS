#!/usr/bin/env python3
"""The window that has the keys comes first (ready_() and next_() in src/kernel/lx.c): a program with many busy threads in one terminal, and one thread that counts in another, which is in front. It has to get most of a
processor thread, much less when its terminal is not in front, and the others must not stand still meanwhile. Needs gcc.    tests/vm/lxfirst.py"""
from vm import *
from ffdisk import disk, prepare, put, ok, clean
import re
prepare('none'); D = B/'lxf'; D.mkdir(exist_ok=True)
(D/'f.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
static volatile long n[64]; static volatile int end; static void *go(void *x) { long i = (long)x; while (!end) { volatile int k; for (k = 0; k < 10000; k++); n[i]++; } return 0; }
int main(int c, char **v) { int i, t = atoi(v[1]), s = atoi(v[2]); pthread_t p[64]; long sum = 0, was = 0; for (i = 0; i < t; i++) pthread_create(&p[i], 0, go, (void *)(long)i);
    for (i = 0; i < s; i++) { int k; sleep(1); for (sum = k = 0; k < t; k++) sum += n[k]; if (t > 1) { FILE *f = fopen("/home/many.txt", "a"); fprintf(f, "%ld\n", sum - was); fclose(f); was = sum; } }
    end = 1; printf("%s counted %ld\n", t > 1 ? "many" : "one", sum / s); return 0; }
''')
subprocess.run(['gcc', '-O1', '-static', '-pthread', '-o', str(D/'f'), str(D/'f.c')], check=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/programs'], capture_output=True); put('/programs/f', (D/'f').read_bytes())
v = VM('disk', '--mem', '2000', '--kbd', 'ps2'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def one(s=8): m = len(v.text()); v.type(f'lx /programs/f 1 {s}\n'); return m
def res(m, t=90):
    e = time.time() + t
    while time.time() < e:
        r = re.search(r'one counted (\d+)', clean(v.text()[m:]))
        if r: return int(r[1])
        time.sleep(.3)
    raise AssertionError(clean(v.text()[m:])[-2000:])
alone = res(one()); print('       alone', alone); time.sleep(2)
v.type('lx /programs/f 40 75\n'); time.sleep(6); v.key('meta_l', 'ret'); time.sleep(3); front = res(one()); print('       in front of 40 busy ones', front)
m = one(14); time.sleep(1); v.key('meta_l', 'left'); time.sleep(.5); behind = res(m); print('       behind, with the 40 in front', behind)
time.sleep(1); v.key('meta_l', 'right'); time.sleep(1); many = [int(x) for x in re.findall(r'(?m)^(\d{2,})\s*$', clean(v.run('cat /home/many.txt', '$ ') or v.text()))]
print('       the 40, second by second', many); assert front > alone * .55, (front, alone); ok('the window that has the keys gets most of what it can use'); assert behind < front * .7, (behind, front); ok('and less when another one has them')
assert many and min(many[2:-1] or [0]) > max(many) * .1; ok('the others never stand still'); v.quit(); print('ALL PASSED')
