#!/usr/bin/env python3
"""One long tone and nothing else: is all of it clean? Best with a sound chip that does not count properly, as in some laptops: put -DAUDIO_ODD into the
first line with flags in src/build.lst and build. 1.40 fails that in every single piece.    tests/vm/tone.py"""
import subprocess, wave, re, http.server, threading
import numpy as np
from vm import *
W = B/'tone.wav'; VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
t = np.arange(48000*12)/48000
with wave.open(str(B/'t.wav'), 'wb') as f: f.setnchannels(1); f.setsampwidth(2); f.setframerate(48000); f.writeframes((np.sin(2*np.pi*500*t)*12000).astype('<i2').tobytes())
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s): d = (B/'t.wav').read_bytes(); s.send_response(200); s.send_header('Content-Length', len(d)); s.end_headers(); s.wfile.write(d)
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 60); v.run('keymap us', '$ '); v.run('volume 100', 'Volume 100')
v.run(f'firewall allow tcp {srv.server_port}', '$ '); v.run(f'get http://10.0.2.2:{srv.server_port}/t.wav /home/t.wav', '$ ', 30); time.sleep(2); v.run('play /home/t.wav', 'Playing'); time.sleep(15)
m = len(v.text()); v.run('sound', 'volume'); time.sleep(.5); print('      ', re.search(r'so far +(.*)', re.sub('\x01.', '', v.text()[m:]))[1]); v.quit()
d = W.read_bytes()[44:]; x = np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)[:, 0]/32768; on = np.flatnonzero(np.abs(x) > .05); x = x[on[0]:on[-1]]; m = 2400; q = np.arange(m)/48000; A = np.c_[np.sin(2*np.pi*500*q), np.cos(2*np.pi*500*q), np.ones(m)]; o = []
for i in range(4800, len(x)-4800-m, m): z = x[i:i+m]; e = z - A@np.linalg.lstsq(A, z, rcond=None)[0]; o.append(np.sqrt((e**2).mean()/max((z**2).mean(), 1e-9)))
o = np.array(o); print(f'       {len(x)/48000:.1f} s; pieces of 50 ms that are not clean: {(o > .02).sum()} of {len(o)}; worst {o.max()*100:.1f} %'); assert (o > .02).sum() == 0 and 11.8 < len(x)/48000 < 12.2; print('ALL PASSED')
