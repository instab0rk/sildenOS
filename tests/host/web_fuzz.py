#!/usr/bin/env python3
"""Broken pages for the page engine: takes real pages, damages them, and expects an answer without a crash (web_host is built with the
compiler's address and overflow checks).   tests/host/web_fuzz.py page.html ... [rounds]"""
import random, subprocess, sys, os, tempfile, concurrent.futures as cf
args = sys.argv[1:]; rounds = int(args.pop()) if args and args[-1].isdigit() else 200
H = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'build', 'web_host'); T = tempfile.mkdtemp()
BITS = ['<div style="display:flex">', '<div style="display:grid;grid-template-columns:repeat(auto-fill,minmax(1px,1fr))">', '<table>', '<td colspan=999 rowspan=999>', '</table>', '<p>', '</div>', '<span style="float:left">', '<b style="position:absolute;left:50%">', '<li>', '<select><option>', '<svg><path d="M0 0L9 9z">', '<style>', '</style>', '<!--', '-->', '&#x1F600;', '<img src="data:image/png;base64,iVBORw0KGgo=">', 'style="width:calc(100% - (3px*', '{', '}', ';', '@media (min-width:1px){', 'var(--x,', '<details><summary>', '<input value="x"', '"', "'", '\0', '\xff', '<br>', '<textarea>', 'transform:translate(-50%,-50%);', 'width:-1e30px;', 'font-size:1e9px;', 'height:99999999px;', 'aspect-ratio:0/0;', 'flex:1e30 1e30 0;', 'margin:-1000px auto;', 'columns:3;', '<iframe>', 'z-index:-1;position:relative;', 'border-radius:50%/1e20px;', 'line-height:1e20;', 'grid-area:9999/-9999/span 9999/span 9999;']
def one(i):
    r = random.Random(i); f = r.choice(args); s = open(f, encoding='latin1').read()
    a = r.randrange(max(1, len(s) - 30000)); s = s[:3000] + s[a:a + r.randrange(200, 30000)] if r.random() < .7 else s
    for _ in range(r.randrange(1, 60)):
        p = r.randrange(len(s) + 1); k = r.random()
        if k < .55: s = s[:p] + r.choice(BITS) + s[p:]
        elif k < .75: s = s[:p] + s[p + r.randrange(1, 60):]
        elif k < .9: q = r.randrange(len(s) + 1); s = s[:p] + s[q:q + r.randrange(200)] + s[p:]
        else: s = s[:p] + chr(r.randrange(256)) + s[p + 1:]
    n = f'{T}/{i}.html'; open(n, 'w', encoding='latin1').write(s)
    try: x = subprocess.run([H, n, f'{T}/{i}.png', '900', '700', '1.3', str(i & 1), str(i >> 1 & 1)], capture_output=True, text=True, errors='replace', timeout=60, env={**os.environ, 'ASAN_OPTIONS': 'detect_leaks=0:allocator_may_return_null=1', 'NOPNG': '1'}); bad = x.returncode; e = x.stderr
    except subprocess.TimeoutExpired: bad, e = 'too slow', ''
    if not bad: os.unlink(n)
    return i, n, bad, '\n'.join([l for l in e.split('\n') if 'rror' in l or '#' in l][:7])
bad = 0
with cf.ThreadPoolExecutor(os.cpu_count()) as ex:
    for i, n, b, e in ex.map(one, range(int(os.environ.get('SEED', 0)), int(os.environ.get('SEED', 0)) + rounds)):
        if b: bad += 1; print('FAIL', i, n, b, e) if bad < 8 else 0
print(f'{rounds} broken pages, {bad} crashes'); sys.exit(bad > 0)
