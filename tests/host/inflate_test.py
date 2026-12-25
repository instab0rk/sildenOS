#!/usr/bin/env python3
"""The gzip/deflate unpacker (src/kernel/inflate.c) against Python's zlib: every compression level, gzip, zlib and raw
deflate, stored and fixed and dynamic blocks, empty and large inputs, and damaged data."""
import gzip, zlib, os, random, subprocess, sys, tempfile, pathlib
root = pathlib.Path(__file__).resolve().parent.parent.parent; t = pathlib.Path(tempfile.mkdtemp()); exe = t / 'inf'
subprocess.run(['gcc', '-O1', '-w', '-o', str(exe), str(root / 'tests/host/inflate_test.c')], check=True)
random.seed(7); words = [''.join(random.choice('abcdefghijklmnopqrstuvwxyz') for _ in range(random.randint(2, 9))) for _ in range(500)]
html = ('<p>' + ' '.join(random.choice(words) for _ in range(300000)) + '</p>').encode()
cases = {'empty': b'', 'one byte': b'x', 'short text': b'Hello, Hello, Hello SildenOS!\n' * 3, 'web page (2 MB)': html,
         'random bytes': os.urandom(300000), 'long runs': b'\0' * 1000000 + b'ab' * 50000, 'utf-8': ('æøå €' * 20000).encode()}
fails = 0
def check(name, packed, plain, damaged=False):
    global fails
    (t / 'a').write_bytes(packed); (t / 'b').write_bytes(plain)
    r = subprocess.run([str(exe), str(t / 'a'), str(t / 'b')] + (['bad'] if damaged else []), capture_output=True, text=True)
    if r.returncode: fails += 1; print('  FAIL ', name, r.stdout.strip())
    return not r.returncode
n = 0
for name, data in cases.items():
    ok = True
    for lvl in (0, 1, 6, 9):
        ok &= check(f'{name} gzip {lvl}', gzip.compress(data, lvl), data)
        ok &= check(f'{name} zlib {lvl}', zlib.compress(data, lvl), data)
        c = zlib.compressobj(lvl, zlib.DEFLATED, -15); ok &= check(f'{name} raw {lvl}', c.compress(data) + c.flush(), data)
        n += 3
    if ok: print('  ok   ', name, '(gzip, zlib and raw deflate at levels 0, 1, 6, 9)')
c = zlib.compressobj(6, zlib.DEFLATED, -15, 9, zlib.Z_FIXED); data = cases['web page (2 MB)']
if check('fixed codes only', c.compress(data) + c.flush(), data): print('  ok    fixed Huffman codes only')
g = bytearray(gzip.compress(html, 6)); g[len(g) // 2] ^= 0x55
if check('damaged', bytes(g[:len(g) // 2 + 40]), html, damaged=True): print('  ok    a damaged, cut-off stream is refused')
print('ALL PASSED' if not fails else f'{fails} FAILED'); sys.exit(1 if fails else 0)
