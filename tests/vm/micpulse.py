#!/usr/bin/env python3
"""A program for Linux records, as Firefox and Discord do it: PulseAudio on sildenOS reads /dev/mic, and parec records a tone from it. The microphone is on only while parec runs.   tests/vm/micpulse.py"""
import subprocess, os, re, sys
import numpy as np
from vm import *
from tonemic import source, speed
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 6 if SLOW else t
def ok(t): print('  ok  ', t, flush=True)
VM.more = source(B)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
line = re.search(r'SOUND\[\] = "(.*?)\\n";', (ROOT/'src/kernel/fox.c').read_text())[1].replace('\\"', '"'); line = line[line.index('a=();'):].replace('exec pulseaudio', 'pulseaudio')      # exactly what Firefox and Discord get
(B/'pa.sh').write_text(f"""export HOME=/tmp XDG_RUNTIME_DIR=/tmp PULSE_RUNTIME_PATH=/tmp
{line} &
P=$!; sleep 4; pactl list short sources; echo "=QUIET="; sleep 2; echo "=RECORD="; timeout 6 parec -d sildenOSmic --format=s16le --rate=48000 --channels=1 --raw > /home/p.pcm; echo "=DONE="; sleep 2; ls -l /home/p.pcm; kill $P; echo "=END="
"""); subprocess.run(['mcopy', '-o', '-i', E, str(B/'pa.sh'), '::/home/pa.sh'], check=True)
v = VM('usb', '--full', '--kbd', 'ps2', '--mem', '3000', *(['--cpu', 'max'] if SLOW else [])); v.wait('READY', T(120)); v.wait('$ ', T(30)); v.run('keymap us', '$ '); v.run('sound input 1', '$ '); m = len(v.text())
v.run('lx bash /home/pa.sh', None)
try: v.wait('=END=', 150)
except BaseException as e: print('no end:', type(e))
t = re.sub('\x01.|\x1b\\[[0-9;]*m', '', v.text()[m:]); print('\n'.join('       ' + l[:170] for l in t.split('\n') if 'lag:' not in l and l.strip())); v.shot('micpulse'); time.sleep(1); v.quit(); time.sleep(1)
q, r = t.split('=RECORD=')[0], t.split('=RECORD=')[-1]; assert 'sildenOSmic' in q; ok('PulseAudio has the microphone'); assert 'listens' not in q; ok('it is off while nothing records'); assert 'line in listens' in r and 'mic: off' in r; ok('on while a program records, and off again')
y = np.frombuffer(subprocess.run(['mtype', '-i', E, '::/home/p.pcm'], capture_output=True, check=True).stdout, '<i2') / 32768; z = y[np.argmax(np.abs(y) > .03) + 2400:]; print(f'       {len(y) / 48000:.1f} s, {len(z) / 48000:.1f} of them the tone'); assert 65536 < len(z) and len(y) < 48000 * 8, 'too short or too long'
f = np.argmax(np.abs(np.fft.rfft(z[:65536] * np.hanning(65536)))) * 48000 / 65536; e = np.sqrt((z[:len(z)//480*480].reshape(-1, 480)**2).mean(1)); print(f'       {f:.0f} Hz, loudness {e.min():.3f} to {e.max():.3f}'); assert abs(f - 1000) < 5 and e.min() > .5 * e.max(); speed(t); ok('the tone arrives in the program'); print('ALL PASSED')
