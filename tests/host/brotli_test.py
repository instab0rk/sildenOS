#!/usr/bin/env python3
"""src/web/brotli.c against the real one (pip install brotli): files packed in every way, unpacked and compared."""
import brotli, glob, os, random, subprocess, sys, tempfile
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../..'); T = tempfile.mkdtemp(); a = []; i = 0
subprocess.run(f'gcc -std=gnu11 -g -O1 -w -fsanitize=address,undefined -fno-sanitize=shift -DWEB_HOST -DDICT=\'"{R}/assets/fonts/brotli.dict"\' -o {T}/t {R}/tests/host/brotli_test.c -lm', shell=True, check=True)
for f in glob.glob(R + '/src/**/*.c', recursive=True)[:40] + glob.glob(R + '/assets/fonts/*Sans-R*') + [R + '/README.md']:
    d = open(f, 'rb').read()
    for q, m, w in ((1, 0, 22), (5, 1, 18), (11, 1, 22), (9, 0, 16), (11, 2, 24), (0, 0, 22)):
        if len(d) > 600000 and q > 9: continue
        p = f'{T}/{i}'; i += 1; open(p, 'wb').write(brotli.compress(d, quality=q, mode=m, lgwin=w)); a += [p, f]
for n in (0, 1, 5, 70000):
    d = bytes(random.getrandbits(8) for _ in range(n)); p = f'{T}/r{n}'; open(p, 'wb').write(d); open(p + 'c', 'wb').write(brotli.compress(d)); a += [p + 'c', p]
r = subprocess.run([T + '/t'] + a, capture_output=True, text=True, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0'}); print(r.stdout[-500:], r.stderr[-500:]); sys.exit(r.returncode)
