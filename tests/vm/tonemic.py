"""A microphone for QEMU's sound chip that hears 1000 Hz in real time: a small library stands before ALSA's read function and gives as many samples as time has passed. (With an endless file in its place the emulated chip
runs many times too fast, and a pipe gives rubbish.) Needs gcc"""
import os, subprocess, re
C = r'''
#include <math.h>
#include <time.h>
#include <errno.h>
long snd_pcm_readi(void *h, short *b, unsigned long n) { static double t0; static long done; struct timespec t; double now; long k, i; clock_gettime(CLOCK_MONOTONIC, &t); now = t.tv_sec + t.tv_nsec / 1e9;
    if (!t0 || now * 48000 - t0 * 48000 - done > 9600) t0 = now, done = 0; k = (long)((now - t0) * 48000) - done; if (k <= 0) return -EAGAIN; if (k > (long)n) k = n; for (i = 0; i < k; i++) b[i * 2] = b[i * 2 + 1] = (short)(sin((done + i) % 48 * 2 * M_PI / 48) * 3000); done += k; return k; }
long snd_pcm_avail_update(void *h) { return 480; }
'''
def source(B):
    (B/'tone.c').write_text(C); subprocess.run(['gcc', '-O1', '-shared', '-fPIC', '-o', str(B/'tone.so'), str(B/'tone.c'), '-lm'], check=True); os.environ['LD_PRELOAD'] = str(B/'tone.so')
    (B/'asound.conf').write_text('pcm.null { type null }\n'); os.environ['ALSA_CONFIG_PATH'] = str(B/'asound.conf')
    return ['-audiodev', 'alsa,id=a,in.dev=null,out.dev=null,in.frequency=48000,in.channels=2,in.format=s16,in.try-poll=off', '-device', 'intel-hda', '-device', 'hda-duplex,audiodev=a']
def speed(text):                                                    # what the driver itself counted: samples for each ms, gaps
    n, ms, holes, back = map(int, re.findall(r'mic: (\d+) samples in (\d+) ms, (\d+) gaps, (\d+) times', text)[-1]); print(f'       {n} samples in {ms} ms, {holes} gaps, {back} times back'); assert abs(n / ms - 48) < 3 and not back
def jumps(z): import numpy as np; return int((np.abs(np.diff(z)) > 1.6 * 2 * np.pi * 1000 / 48000 * np.abs(z).max()).sum())
