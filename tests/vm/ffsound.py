#!/usr/bin/env python3
"""Sound from the Linux behind the WEB tab: linux/system/soundtest plays tones there instead of Firefox, and what the emulator's sound chip gets is looked at.
Needs linux/system.img (linux/base.sh) and QEMU as tests/vm/linux.py says.    tests/vm/ffsound.py"""
import re, sys
import numpy as np
from ffdisk import *
W = B/'ffheard.wav'; prepare('/silden/soundtest')
put('/home/stall.c', b'#include <libc.h>\nstatic unsigned long long now(void) { unsigned a, d; __asm__ volatile("rdtsc" : "=a"(a), "=d"(d)); return (unsigned long long)d << 32 | a; }\nint main(void) { unsigned long long t0 = ticks_ms(), a = now(), k; while (ticks_ms() - t0 < 100); k = now() - a; a = now(); while (now() - a < k * 7); printf("stalled\\n"); return 0; }\n')
VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.run('volume 100', 'Volume'); v.key('f5'); time.sleep(1); v.key('ret')
try:
    if 'stall' in sys.argv:                                         # the main core stands still for .8 s, again and again, while the tones play: nobody may hear that
        v.wait('soundtest: plays 1000', 240); v.key('f1'); time.sleep(.5); [(v.run('run /home/stall.c', 'stalled', 60), time.sleep(.5)) for i in range(3)]
    v.wait('soundtest: end', 240); time.sleep(4)
finally: t = clean(v.text()); print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'soundtest' in l or 'pulse' in l or 'ALSA' in l or 'DBG' in l or 'sildenOS' in l and 'LINUX' in l or 'sound:' in l or 'snd' in l.lower())); v.shot('ffsound'); v.quit()
assert 'server sildenOS' in t, 'no PulseAudio with our card'; ok('PulseAudio plays to the card')
ms = int(re.search(r'played (\d+) ms, 0', t)[1]); assert 5200 < ms < 9000, ms; ok(f'6 seconds took {ms/1000:.1f} s: the clock is right'); assert 'SUSPENDED' in t; ok('nothing runs while nothing plays')
d = W.read_bytes()[44:]; x = np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)[:, 0]/32768; n = 480; e = np.sqrt((x[:len(x)//n*n].reshape(-1, n)**2).mean(1)); on = e > .05; k = np.flatnonzero(np.diff(np.r_[0, on.astype(int), 0])); parts = [(a, b) for a, b in zip(k[::2], k[1::2])]; print('       parts (s):', [(round(a/100, 2), round(b/100, 2)) for a, b in parts])
def hz(a, b): y = x[a*n:b*n]; y = y*np.hanning(len(y)); return np.argmax(np.abs(np.fft.rfft(y)))*48000/len(y)
long = [(a, b, hz(a, b)) for a, b in parts if b - a > 100]; f = sorted({round(h/10)*10 for _, _, h in long}); assert f == [500, 1000], long; ok('both tones are heard, at the right pitch')
def dirt(a, b, f):                                                  # what is there besides the tone, for every 50 ms: noise, cracks, wrong pieces
    o = []; m = 2400; t = np.arange(m)/48000; A = np.c_[np.sin(2*np.pi*f*t), np.cos(2*np.pi*f*t), np.ones(m)]
    for i in range(a*n + 4800, b*n - 4800 - m, m): z = x[i:i+m]; e = z - A@np.linalg.lstsq(A, z, rcond=None)[0]; o.append(np.sqrt((e**2).mean()/(z**2).mean()))
    return max(o)
d = [round(float(dirt(a, b, round(h/10)*10)), 4) for a, b, h in long]; assert max(d) < .02, d; ok(f'they are clean: {max(d)*100:.2f} % of anything else')
s = [np.abs(np.diff(x[i*n-480:i*n+960])).max() for p in long for i in (p[:2] if p is long[-1] else p[:1])]; assert max(s) < .1, s; ok('no crack where they begin and end')      # not the end of the first: PulseAudio itself cuts that one, when it goes from 44100 to 48000
gaps = len(parts) - 2; print(f'       interruptions: {gaps}'); assert gaps <= (0 if 'strict' in sys.argv else 3), parts; print('ALL PASSED')
