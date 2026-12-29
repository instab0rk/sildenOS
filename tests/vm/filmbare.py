#!/usr/bin/env python3
"""How evenly pictures come from a Linux program to the screen, without a virtual machine: film.c takes the place of Firefox. It has next to nothing to compute, so what is late is
sildenOS's doing. As fast as it is let, like films with 30 and 24 pictures a second, and with one and two others that compute all the time.    tests/vm/filmbare.py [look]"""
from ffdisk import *
import ffdisk, shutil
D = B/'filmb'; shutil.rmtree(D, ignore_errors=True); (D/'app').mkdir(parents=True); X = '/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml'
for a in (['wayland-scanner', 'client-header', X, D/'xdg-shell.h'], ['wayland-scanner', 'private-code', X, D/'xdg-shell.c'], ['gcc', '-O2', '-w', f'-I{D}', '-o', D/'app/film', ROOT/'tests/vm/film.c', D/'xdg-shell.c', '-lwayland-client']): subprocess.run([str(q) for q in a], check=True)
(D/'app/firefox').write_text('#!/bin/bash\nf=/home/.firefox/app/film\nfor i in 0 30 24; do $f $i 6; done\necho busy 1; while :; do :; done & $f 30 6\necho busy 2; while :; do :; done & $f 30 6\nkill %1 %2\necho "film: all"\nsleep 60\n'); (D/'app/libxul.so').write_text('no'); (D/'app/application.ini').write_text('[App]\nVersion=1.0\n'); (D/'app/defaults/pref').mkdir(parents=True)
ffdisk.prepare(''); subprocess.run(f'mmd -i {disk()} ::/home/.firefox ::/home/.firefox/profile; mcopy -s -Q -i {disk()} {D/"app"} ::/home/.firefox/app', shell=True, check=True)
put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nhow=direct\n'); put('/system/linux/linux.cfg', b'')
v = VM('disk', '--mem', '3000', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.key('f5'); time.sleep(1); v.key('ret'); r = []
try:
    v.wait('film: all', 150); v.key('f1'); time.sleep(1); v.run('browser report', 'speed', 30); time.sleep(3)
finally: t = clean(v.text()); print('\n'.join('       ' + l[:420] for l in t.split('\n') if 'wanted' in l or 'busy ' in l or 'after the one' in l or l.startswith(('Longest', 'Firefox'))) or t[-3000:]); v.quit()
r = [(int(a), float(b), int(c), int(d)) for a, b, c, d in re.findall(r'film: \S+ (\d+) wanted, ([\d.]+) a second, longest pause (\d+) ms, (\d+) late', t)]; assert len(r) == 5, r
if 'look' not in sys.argv:
    assert 52 < r[0][1] < 63, r; ok(f'as fast as it is let: {r[0][1]} a second, {r[0][3]} late')
    for i, what in ((1, ''), (2, ''), (3, ', beside one that computes'), (4, ', beside two')): assert abs(r[i][1] - r[i][0]) < 1.5, r; ok(f'{r[i][0]} a second arrive{what}: {r[i][1]}, {r[i][3]} late, longest pause {r[i][2]} ms')
print('ALL PASSED')
