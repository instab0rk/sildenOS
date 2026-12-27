#!/usr/bin/env python3
"""A sound chip by Realtek stays off until somebody says "sound on": nothing gets out, whatever is played, and "sound facts" only reads. Needs a QEMU whose
codec says that it is an ALC257: in hw/audio/hda-codec.c, answer AC_PAR_VENDOR_ID with the number in the variable QEMU_HDA_ID.    QEMU_HDA_ID=10ec0257 tests/vm/soundoff.py"""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def out(): d = W.read_bytes()[44:] if W.exists() else b''; return len(d), any(d)
W = B/'off.wav'; W.unlink(missing_ok=True); VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
def clean(): return re.sub('\x01.', '', v.text())
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
v.run('sound', 'without playing anything'); assert 'switched off, because' in clean(); v.run('volume', 'There is no sound'); v.run('sound jingle on', '$ '); v.run('sound test', '$ '); v.run('sound test chip', '$ '); v.run('sound fix', '$ '); time.sleep(4)
v.run('sound facts', 'Nothing was played', 30); time.sleep(1); t = clean(); print('\n'.join('       ' + l[:170] for l in t[t.rindex('revision')-30:].split('\n')[:20])); v.shot('soundfacts'); assert '10ec0257' in t; time.sleep(2); n = out(); print('      ', n); assert not n[1] and n[0] < 9600; ok('nothing gets out: volume, jingle, tests, fix, facts')
v.run('sound on', 'Sound is on', 30); v.run('sound test chip', '3 s', 30); time.sleep(2); n = out(); assert n[1] and n[0] > 400000, n; ok('sound on: it plays'); v.run('sound off', 'stay off'); time.sleep(1); n = out(); v.run('sound test chip', 'There is no sound', 30); time.sleep(4); assert out()[0] - n[0] < 9600; ok('sound off: quiet again'); v.quit(); print('ALL PASSED')
