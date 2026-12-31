#!/usr/bin/env python3
"""What sildenOS hears: a tone goes into the microphone of QEMU's sound chip (ALSA with a file in place of a microphone) and is recorded; the right pitch, no gaps, off when nothing listens, the switch in devices.   tests/vm/mic.py [raw: needs -DMIC_RAW in src/build.lst]"""
import subprocess, wave, os, re, sys
import numpy as np
from vm import *
from tonemic import source, speed, jumps
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 6 if SLOW else t
def ok(t): print('  ok  ', t, flush=True)
VM.more = source(B)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', T(120)); v.wait('$ ', T(30)); v.run('keymap us', '$ ')
def out(c, w='$ ', t=30): m = len(v.text()); v.run(c, w, T(t)); time.sleep(1); return re.sub('\x01.', '', v.text()[m:])
t = out('sound input'); assert re.search(r'1 +(line in|microphone).*', t), t; print('      ', *[l for l in t.split('\n') if 'line in' in l or 'mic' in l]); 
t = out('devices'); assert 'SOUND IN' in t, t
t = out('sound input 1'); assert 'this one is used' in t, t; ok('it is listed and can be chosen')
v.run('record /home/r.wav 5', 'listens for'); time.sleep(1.5); v.shot('mic'); v.wait('s in /home/r.wav', T(30)); t = re.sub('\x01.', '', v.text())[-900:]; print('      ', re.search(r'[\d.]+ s in .*', t)[0]); time.sleep(1)
v.quit(); time.sleep(1)
off = int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512
subprocess.run(['mcopy', '-o', '-i', f"{B/'usb.img'}@@{off}", '::/home/r.wav', str(B/'r.wav')], check=True)
w = wave.open(str(B/'r.wav')); y = np.frombuffer(w.readframes(w.getnframes()), '<i2') / 32768; assert w.getframerate() == 48000 and w.getnchannels() == 1 and len(y) >= 48000 * 4.9, (w.getparams())
raw = 'raw' in sys.argv; z = y[4800:]; f = np.argmax(np.abs(np.fft.rfft(z[:65536] * np.hanning(65536)))) * 48000 / 65536; e = np.sqrt((z[:len(z)//480*480].reshape(-1, 480)**2).mean(1)); print(f'       {f:.0f} Hz, loudness {e.min():.3f} to {e.max():.3f}')
print(f'       {jumps(z)} jumps'); assert abs(f - 1000) < 5 and e.min() > .8 * e.max() and not jumps(z); speed(v.text()); ok('five seconds of the tone, at the right speed')
if raw:
    raw_, t_ = [np.frombuffer(subprocess.run(['mtype', '-i', f"{B/'usb.img'}@@{off}", '::/home/' + n], capture_output=True, check=True).stdout, '<i2').astype(int) for n in ('raw.pcm', 'ring.pcm')]; rr = np.tile(raw_[::2], 2)
    best = max(int((rr[x:x + 12000] == t_).sum()) for x in range(16384))
    j = int((np.abs(np.diff(t_)) > 600).sum()); print(f'       {best} of 12000 samples are the same as in the chip\'s memory; {j} jumps are in both'); assert best == 12000; ok('nothing is lost or changed between the chip and the file')
t = re.sub('\x01.', '', v.text()); assert 'mic: off' in t; ok('the microphone is off again'); print('ALL PASSED')
