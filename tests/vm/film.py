#!/usr/bin/env python3
"""How evenly pictures come from the Linux behind the WEB tab to the screen: film.c plays there instead of Firefox, as fast as it is let and like films with 30
and 24 pictures a second. Needs what ffsound.py needs, and libwayland-dev, wayland-protocols, squashfs-tools.    tests/vm/film.py [again] [look]"""
from ffdisk import *
import shutil
D = B/'film'; shutil.rmtree(D, ignore_errors=True); D.mkdir(); X = '/usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml'; img = B/'film.img'; shutil.copy(ROOT/'linux/system.img', img)
for a in (['wayland-scanner', 'client-header', X, D/'xdg-shell.h'], ['wayland-scanner', 'private-code', X, D/'xdg-shell.c'], ['gcc', '-O2', '-w', f'-I{D}', '-o', D/'film', ROOT/'tests/vm/film.c', D/'xdg-shell.c', '-lwayland-client']): subprocess.run([str(q) for q in a], check=True)
(D/'filmtest').write_text('#!/bin/bash\nfor i in 0 30 24; do /film/film $i 8; done\necho "film: all"\n'); (D/'filmtest').chmod(0o755); (D/'xdg-shell.c').unlink(); (D/'xdg-shell.h').unlink()
subprocess.run(['mksquashfs', str(D), str(img), '-no-recovery', '-keep-as-directory', '-no-xattrs', '-quiet', '-no-progress'], check=True)
prepare('/film/filmtest', img)
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.key('f5'); time.sleep(1); v.key('ret')
try: v.wait('film: all', 240); v.wait('vm: Linux has', 30); time.sleep(.5)
finally: t = clean(v.text()); print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'wanted' in l or 'pictures:' in l)); v.quit()
r = {int(m[0]): (float(m[1]), int(m[2]), int(m[3])) for m in re.findall(r'film: \S+ (\d+) wanted, ([\d.]+) a second, longest pause (\d+) ms, (\d+) late', t)}
if 'look' not in sys.argv:
    assert 52 < r[0][0] < 63, r; ok(f'as fast as it is let: {r[0][0]} a second, as many as are shown, {r[0][2]} late')
    for n in (30, 24): assert abs(r[n][0] - n) < 1.5, r; ok(f'{n} a second arrive: {r[n][0]}, {r[n][2]} late')
print('ALL PASSED')
