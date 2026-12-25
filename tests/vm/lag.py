#!/usr/bin/env python3
"""The main core must not wait for the laptop's slow answers. With a lid switch that takes 60 ms (tests/data/acpi/slow.asl), a
program looks for keys as often as it can and notes the longest pause, with the helper threads and without."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--acpi', str(ROOT/'tests/data/acpi/slow.aml')); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); v.wait('tick:', 60); time.sleep(2)
for i, l in enumerate(['#include "silden.h"', 'int main(int c, char **v) { u64 t0 = ticks_ms(), a = t0, t; int n = 0, slow = 0, most = 0; while (a - t0 < 10000) { getkey(3); t = ticks_ms(); if (t - a > 40) slow++; if ((int)(t - a) > most) most = (int)(t - a); a = t; n++; } printf("rounds %d slow %d most %d ms end\\n", n, slow, most); return 0; }']):
    v.run(f"echo '{l}' {'>>' if i else '>'} /home/lag.c", '$ ')
def measure(): m = len(v.text()); v.run('run /home/lag.c', ' end', 60); r = re.search(r'rounds (\d+) slow (\d+) most (\d+)', v.text()[m:]); print('       rounds, pauses over 40 ms, longest:', r.groups(), flush=True); return [int(x) for x in r.groups()]
a = measure(); v.run('temp', '$ '); v.run('cores off', '$ '); time.sleep(3); b = measure()
assert b[1] >= 8, b; assert a[1] <= 3, a; ok('without helpers the lid holds everything up every second; with them it does not')
v.quit(); print('ALL PASSED')
