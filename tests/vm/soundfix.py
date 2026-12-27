#!/usr/bin/env python3
"""sound fix: silence and a tone in one way after the other, until somebody says that it is clean; that way stays after a restart. And the start: the login
page and the terminal come when the PC has calmed down, or at once with a key.    tests/vm/soundfix.py"""
import wave, re
import numpy as np
from vm import *
def ok(s): print('  ok  ', s, flush=True)
W = B/'fix.wav'; VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); m = re.search(r'start: (\w.*)', v.text()); print('      ', m[1]); assert m[1].startswith('calm'); ok('the start waits until the PC is calm'); v.run('keymap us', '$ ')
def ask(q, k): v.wait(q, 30); time.sleep(3); v.key(k)
v.type('sound fix\n'); ask('noise? y/n', 'y'); ask('nothing: 0)?', '0'); ask('noise? y/n', 'n'); ask('nothing: 0)?', 'n'); ask('noise? y/n', 'n'); ask('nothing: 0)?', 'c'); v.wait('this way stays', 30); time.sleep(1)
t = re.sub('\x01.', '', v.text()); print('\n'.join('       ' + l[:220] for l in t[t.rindex('revision')-40:].split('\n')[:12])); assert re.search(r'answers +Onc, way 3', t); ok('three ways, and the third one is kept'); v.shot('soundfix')
v.run('sound fix', 'noise? y/n', 30); time.sleep(1); v.key('esc'); v.wait('$ ', 20); time.sleep(1); assert 'way 3' in re.sub('\x01.', '', v.text())[-600:]; ok('Esc changes nothing'); v.run('sound test chip', '3 s', 30); v.run('cat /silden/sound.cfg', 'care', 20); assert 'way=2' in v.text(); v.quit()
d = W.read_bytes()[44:]; x = np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)[:, 0]; f = np.abs(np.fft.rfft(x[:len(x)//48000*48000])); peak = f[100:].argmax()+100; hz = peak * 48000 / (len(x)//48000*48000); print(f'       {len(x)/48000:.1f} s, loudest at {hz:.0f} Hz, {np.abs(x).max()}'); assert abs(hz - 439.5) < 3 and 4500 < np.abs(x).max() < 5500; ok('the tone is the right one'); print('ALL PASSED')
