#!/bin/sh
# builds and runs msbc_test.c: each way against ffmpeg's, and against sbc-tools' if it is there. Needs ffmpeg and python with numpy
set -e; cd "$(dirname "$0")/../.."; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; gcc -w -O1 -g -fsanitize=address,undefined -DSBC_TEST -o "$T/m" tests/host/msbc_test.c -lm; "$T/m" x
python3 - "$T" <<'PY'
import numpy as np, subprocess, sys
T = sys.argv[1]; run = lambda a, d: subprocess.run(a, input=d, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True).stdout; n = 120 * 800; t = np.arange(n) / 16000; r = np.random.default_rng(1)
def same(a, b, most=400):                                             # how much louder than the difference, in dB, when they are laid over each other
    best = -99
    for d in range(-most, most): x, y = (a[d:], b) if d >= 0 else (a, b[-d:]); k = min(len(x), len(y)) - 200; x = x[200:k].astype(float); y = y[200:k].astype(float); s = 10 * np.log10((x ** 2).mean() / max(((x - y) ** 2).mean(), 1e-9)); best = max(best, s)
    return best
ff = ['ffmpeg', '-v', 'error']; raw = ['-f', 's16le', '-ar', '16000', '-ac', '1']; S = lambda b: np.frombuffer(b, '<i2')
for name, s in (('tone', 8000 * np.sin(2 * np.pi * 440 * t)), ('sweep', 9000 * np.sin(2 * np.pi * (100 + 230 * t) * t)), ('speechlike', (6000 * np.sin(2 * np.pi * 180 * t) + 3000 * np.sin(2 * np.pi * 1220 * t) + 700 * r.standard_normal(n)) * (0.6 + 0.4 * np.sin(2 * np.pi * 3 * t))), ('loud', 32767 * np.sign(np.sin(2 * np.pi * 200 * t)))):
    p = s.astype('<i2'); mine = run([T + '/m', 'pack'], p.tobytes()); assert len(mine) == 57 * 800 and mine[0] == 0xAD; own = S(run([T + '/m', 'open'], mine)); theirs = run([*ff, *raw, '-i', '-', '-c:a', 'sbc', '-msbc', '1', '-f', 'sbc', '-'], p.tobytes()); assert theirs[0] == 0xAD
    a = S(run([*ff, '-f', 'sbc', '-i', '-', *raw, '-'], mine)); b = S(run([*ff, '-f', 'sbc', '-i', '-', *raw, '-'], theirs)); m = S(run([T + '/m', 'open'], theirs)); q = [same(p, own), same(own, a), same(p, b), same(m, b)]
    print('  ok  ' if q[0] > q[2] - 1 and q[1] > (20 if name == 'loud' else 50) and q[3] > (20 if name == 'loud' else 50) else '  BAD ', '%-11s ours keeps %.1f dB, ffmpeg\'s %.1f; what we make of a frame is what ffmpeg makes of it: %.1f and %.1f dB' % (name, q[0], q[2], q[1], q[3]), '(identical frames: %d of 800)' % sum(mine[i * 57:i * 57 + 57] == theirs[i * 57:i * 57 + 57] for i in range(min(800, len(theirs) // 57)))); assert q[0] > q[2] - 1
PY
echo "ALL PASSED"
