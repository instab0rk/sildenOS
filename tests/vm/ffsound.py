#!/usr/bin/env python3
"""Sound from the Linux behind the WEB tab: linux/system/soundtest plays tones there instead of Firefox, and what the emulator's sound chip gets is looked at.
Needs linux/system.img (linux/base.sh) and QEMU as tests/vm/linux.py says.    tests/vm/ffsound.py"""
import re, sys
import numpy as np
from vm import *
W = B/'ffheard.wav'; clean = lambda s: re.sub('\x01.|\x1b\\[[0-9;]*m', '', s)
def ok(s): print('  ok  ', s, flush=True)
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
if 'again' not in sys.argv:
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): ')
    nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit(); ok('installed')
else:                                                               # the disk from last time, with what has been built since
    subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/kernel'), str(ROOT/'linux/system.img'), '::/silden/linux/'], check=True); [put('/silden/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/silden/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
put('/silden/browser.cfg', b'web=firefox\nboot=off\nwait=0\nshare=home\n'); put('/silden/linux/linux.cfg', b'append=app=/silden/soundtest\n')
VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.run('volume 100', 'Volume'); v.key('f5'); time.sleep(1); v.key('ret')
try: v.wait('soundtest: end', 240); time.sleep(4)
finally: t = clean(v.text()); print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'soundtest' in l or 'pulse' in l or 'ALSA' in l or 'DBG' in l or 'SildenOS' in l and 'LINUX' in l or 'sound:' in l or 'snd' in l.lower())); v.shot('ffsound'); v.quit()
assert 'server sildenos' in t, 'no PulseAudio with our card'; ok('PulseAudio plays to the card')
ms = int(re.search(r'played (\d+) ms, 0', t)[1]); assert 5200 < ms < 9000, ms; ok(f'6 seconds took {ms/1000:.1f} s: the clock is right'); assert 'SUSPENDED' in t; ok('nothing runs while nothing plays')
d = W.read_bytes()[44:]; x = np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)[:, 0]/32768; n = 480; e = np.sqrt((x[:len(x)//n*n].reshape(-1, n)**2).mean(1)); on = e > .05; k = np.flatnonzero(np.diff(np.r_[0, on.astype(int), 0])); parts = [(a, b) for a, b in zip(k[::2], k[1::2])]; print('       parts (s):', [(round(a/100, 2), round(b/100, 2)) for a, b in parts])
def hz(a, b): y = x[a*n:b*n]; y = y*np.hanning(len(y)); return np.argmax(np.abs(np.fft.rfft(y)))*48000/len(y)
long = [(a, b, hz(a, b)) for a, b in parts if b - a > 100]; f = sorted({round(h/10)*10 for _, _, h in long}); assert f == [500, 1000], long; ok('both tones are heard, at the right pitch')
gaps = len(parts) - 2; print(f'       interruptions: {gaps}'); assert gaps <= (0 if 'strict' in sys.argv else 3), parts; print('ALL PASSED')
