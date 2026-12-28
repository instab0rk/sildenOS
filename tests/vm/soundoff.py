#!/usr/bin/env python3
"""A sound chip by Realtek plays from the start. After "sound off" nothing gets out, whatever is played, "sound facts" only reads, and "sound on" plays a quarter of
a second of silence and of a tone, and asks. Needs a QEMU whose codec says that it is an ALC257: in hw/audio/hda-codec.c, answer AC_PAR_VENDOR_ID with the number
in the variable QEMU_HDA_ID.    QEMU_HDA_ID=10ec0257 tests/vm/soundoff.py
"bad" is for a build with -DAUDIO_BADMEM in src/build.lst: the chip gets at the wrong memory, and then nothing may be played at all."""
import re, sys
import numpy as np
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def out(): d = W.read_bytes()[44:] if W.exists() else b''; return np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)[:, 0]
bad = 'bad' in sys.argv; W = B/'off.wav'; W.unlink(missing_ok=True); VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
def clean(): return re.sub('\x01.', '', v.text())
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')

if not bad: v.run('sound test chip', '3 s', 30); time.sleep(1); assert np.abs(out()).max() > 1000; ok('a new installation: it plays'); v.run('sound on', 'Sound is on'); v.run('sound off', 'stay off'); time.sleep(1); v.quit(); W.unlink(missing_ok=True); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run('sound', 'without playing anything'); assert ('cannot read' if bad else 'it was switched off') in clean(); v.run('volume', 'There is no sound'); v.run('sound jingle on', '$ '); v.run('sound test', '$ '); v.run('sound test chip', '$ '); time.sleep(3)
v.run('sound facts', 'Nothing was played', 30); time.sleep(1); t = clean(); print('\n'.join('       ' + l[:170] for l in t[t.rindex('revision')-30:].split('\n')[:20])); v.shot('soundfacts'); assert '10ec0257' in t and ('chip cannot read it' if bad else 'chip can read and write it') in t; assert not out().any(); ok('nothing gets out: volume, jingle, tests, facts')
v.run('sound on', 'of silence.', 30); v.key('ret')
if bad: v.wait('Sound stays off', 20); time.sleep(3); assert not len(out()); ok('the wrong memory: it is never switched on'); v.quit(); print('ALL PASSED'); raise SystemExit
v.wait('Was there noise?', 20); time.sleep(2); n = len(out()); print('       silence:', n, 'frames'); assert 3000 < n < 24000 and not out().any(); v.key('n'); v.wait('quiet tone.', 20); v.key('ret'); v.wait('Was it a clean tone?', 20); time.sleep(2); x = out()[n:]; print('       tone:', len(x), 'frames, up to', np.abs(x).max()); assert 3000 < len(x) < 24000 and 2300 < np.abs(x).max() < 2600; v.shot('soundtry'); v.key('n'); v.wait('Then it stays off', 20); n = len(out()); v.run('sound test chip', 'There is no sound', 30); time.sleep(3); assert len(out()) == n; ok('two tries, a quarter of a second each; "no" keeps it off')
v.run('sound on', 'of silence.', 30); v.key('ret'); v.wait('Was there noise?', 20); v.key('n'); v.wait('quiet tone.', 20); v.key('ret'); v.wait('Was it a clean tone?', 20); v.key('y'); v.wait('Sound is on', 20); v.run('sound test chip', '3 s', 30); time.sleep(1); assert len(out()) > n + 130000; ok('"yes": it plays'); v.run('sound off', 'stay off'); time.sleep(1); n = len(out()); v.run('sound test chip', 'There is no sound', 30); time.sleep(3); assert len(out()) - n < 5000; ok('sound off: quiet again'); v.quit(); print('ALL PASSED')
