#!/usr/bin/env python3
"""The matcher of the fingerprint reader (src/kernel/fpmatch.c) with fingers made here: ridges grown out of noise along a pattern (loop, whorl, arch), pressed at other places, angles and pressures.
The worst strangers are twins: the same pattern, other noise, so the ridges run the same way and only their endings and forks differ.   tests/host/fpmatch_test.py [seed]     Needs gcc and numpy"""
import ctypes, os, pathlib, subprocess, sys, tempfile, time
from multiprocessing import Pool
import numpy as np
R = pathlib.Path(__file__).resolve().parents[2]; W, H, N = 70, 57, 3990; CW, CH = 180, 200; SO = pathlib.Path(tempfile.gettempdir())/f'fpmatch{os.getuid()}.so'
class Hit(ctypes.Structure): _fields_ = [(n, ctypes.c_int) for n in 'same over edge bits rank dx dy turn'.split()]
def field(rg):
    y, x = np.mgrid[0:CH, 0:CW].astype(float); k = rg.integers(3); t = np.full((CH, CW), rg.uniform(-.3, .3)); z = lambda cx, cy: np.arctan2(y - cy, x - cx)
    cx, cy = 90 + rg.uniform(-15, 15), 85 + rg.uniform(-15, 15)
    if k == 0: t += .5 * (z(cx, cy) - z(cx + rg.choice([-1, 1]) * rg.uniform(60, 90), cy + rg.uniform(70, 100)))
    elif k == 1: d = rg.uniform(10, 25); t += .5 * (z(cx, cy - d) + z(cx, cy + d) - z(cx - 85, cy + 90) - z(cx + 85, cy + 90))
    else: t += .9 * np.sin((x - 90) / 45) * np.exp(-((y - 110) / 70) ** 2)
    return t, rg.uniform(5.1, 6.4)
def grow(fld, rg):
    t, per = fld; f = np.fft; fy, fx = np.meshgrid(f.fftfreq(CH), f.fftfreq(CW), indexing='ij'); K = 24; a = rg.normal(size=(CH, CW)); G = []
    for k in range(K): th = np.pi * k / K + np.pi / 2; u = fx * np.cos(th) + fy * np.sin(th); v = -fx * np.sin(th) + fy * np.cos(th); s = 1 / (2 * np.pi * per * .42); G.append(np.exp(-((np.abs(u) - 1 / per) ** 2 + v ** 2) / (2 * s * s)))
    ix = np.round(((t % np.pi) / np.pi) * K).astype(int) % K
    for _ in range(14): A = f.fft2(a); r = np.stack([f.ifft2(A * g).real for g in G]); a = np.tanh(3 * np.take_along_axis(r, ix[None], 0)[0] / (r.std() + 1e-9))
    return a
def press(fin, rg, spread=1.):
    ang = np.radians(rg.normal(0, 6 * spread)); cx, cy = 90 + rg.normal(0, 13 * spread), 95 + rg.normal(0, 11 * spread); y, x = np.mgrid[0:H, 0:W].astype(float); x -= W / 2; y -= H / 2
    p = rg.uniform(0, 6.28, 4); e = rg.uniform(.3, 1.1); st = rg.normal(1, .012); X = (x * np.cos(ang) - y * np.sin(ang)) * st + cx + e * np.sin(y / 17 + p[0]) + e * np.sin(x / 23 + p[1]); Y = (x * np.sin(ang) + y * np.cos(ang)) * st + cy + e * np.sin(x / 19 + p[2]) + e * np.sin(y / 21 + p[3])
    X = np.clip(X, 0, CW - 1.01); Y = np.clip(Y, 0, CH - 1.01); i, j = Y.astype(int), X.astype(int); u, v = Y - i, X - j; a = (fin[i, j] * (1 - u) + fin[i + 1, j] * u) * (1 - v) + (fin[i, j + 1] * (1 - u) + fin[i + 1, j + 1] * u) * v
    a = np.tanh(2 * (a + rg.normal(0, .25))); dry = rg.normal(size=(H // 8 + 2, W // 8 + 2)); dry = np.kron(dry, np.ones((8, 8)))[:H, :W]; a = a * np.clip(1 + .3 * dry, .15, 1.6)
    return np.clip(94 + 26 * a * rg.uniform(.6, 1.1) + 12 * np.sin(x / 40 + p[0]) + PAT + rg.normal(0, 5, (H, W)), 0, 255).astype(np.uint8)
PAT = np.random.default_rng(1).normal(0, 11, (H, W)); FLAT = np.clip(94 + PAT, 0, 255).astype(np.uint8)
def lib(): L = ctypes.CDLL(str(SO)); return L
def prep(L, raw): o = (ctypes.c_byte * N)(); c = L.fp_prepare(raw.tobytes(), FLAT.tobytes(), o); return o, c
NV, NP = 12, 8
def person(seed):
    """one finger: its kept views, its own presses again, those of its twin, those of three others"""
    L = lib(); rg = np.random.default_rng(seed); fld = field(rg); me = grow(fld, rg); twin = grow(fld, rg); oth = grow(field(rg), rg); keep = [prep(L, press(me, rg))[0] for _ in range(NV)]; out = []
    for kind, fin in (('own', me), ('twin', twin), ('other', oth)):
        for _ in range(NP):
            g, c = prep(L, press(fin, rg)); L.fp_probe(g); r = []
            for k in keep: h = Hit(); L.fp_compare(k, ctypes.byref(h)); r.append((h.rank, h.edge, h.same, h.over, h.bits))
            out.append((kind, c, r))
    return out
if __name__ == '__main__':
    subprocess.run(['gcc', '-O1', '-w', '-DFP_HOST', '-shared', '-fPIC', '-o', str(SO), str(R/'src/kernel/fpmatch.c'), '-lm'], check=True); s0 = int(sys.argv[1]) if len(sys.argv) > 1 else 100; t = time.time(); n = int(os.environ.get('FINGERS', 12))
    with Pool(int(os.environ.get('CORES', min(4, os.cpu_count())))) as p: res = [x for r in p.map(person, range(s0, s0 + n), 1) for x in r]
    import pickle; pickle.dump(res, open(os.environ.get('OUT', '/dev/null'), 'wb')); TAKE = int(__import__('re').search(r'TAKE = (\d+)', (R/'src/kernel/fingerprint.c').read_text())[1])
    m = {k: [max(q[0] + q[1] // 5 for q in r) for kk, c, r in res if kk == k] for k in ('own', 'twin', 'other')}; got = {k: sum(v >= TAKE for v in l) for k, l in m.items()}; a = len(m['own']); print(f"{len(res)} presses, {time.time() - t:.0f} s. From {TAKE} on: own {got['own']} of {a}, twins {got['twin']} (best {max(m['twin'])}), others {got['other']} (best {max(m['other'])})")
    assert got['own'] > a * .93 and got['twin'] <= a * .025 and not got['other'], 'worse than it was'; print('ALL PASSED')
