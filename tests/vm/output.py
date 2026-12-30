#!/usr/bin/env python3
"""Where the sound comes out: two sound chips at two files, changed while it plays, and still so after a restart; what is switched off in DEVICES is never used.
"pair" is for a build with -DAUDIO_PAIR in src/build.lst: one chip with speakers and a socket for headphones, of which QEMU only has the first; the log says which connector is on.
   python3 tests/vm/output.py [pair]"""
import re
import numpy as np
from vm import *
def ok(s): print('  ok  ', s, flush=True)
pair = 'pair' in sys.argv; F = [B/'out1.wav', B/'out2.wav']; [f.unlink(missing_ok=True) for f in F]
VM.more = [x for i, f in enumerate(F[:1 if pair else 2]) for x in ('-audiodev', f'wav,id=a{i},path={f},out.frequency=48000', '-device', f'intel-hda,id=h{i},addr=0x1{i}', '-device', f'hda-output,audiodev=a{i},bus=h{i}.0')]
def said(c, w='$ ', t=40): n = len(v.text()); v.run(c); time.sleep(.6); v.mark = n + len(c); v.wait(w, t); time.sleep(.3); return re.sub('\x01.', '', v.text()[n:])
def size(i): return F[i].stat().st_size if F[i].exists() else 0
def loud(i, a): d = F[i].read_bytes()[max(a, 44):] if F[i].exists() else b''; x = np.frombuffer(d[:len(d)//2*2], '<i2'); return int(np.abs(x.astype(int)).max(initial=0))
def goes(s=1.5): time.sleep(1.5); a = [size(0), size(1)]; time.sleep(s); return [loud(i, a[i]) > 500 for i in range(2)]
def to(t): return [l for l in t.split('\n') if 'the sound goes here' in l]
import http.server, threading, wave, struct, math
w = wave.open(str(B/'long.wav'), 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(8000); w.writeframes(bytes(128 + int(45 * math.sin(i * .25 * math.pi)) for i in range(8000)) * 120); w.close(); data = (B/'long.wav').read_bytes()
class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(s): s.send_response(200); s.send_header('Content-Length', len(data)); s.end_headers(); s.wfile.write(data)
    def log_message(s, *a): pass
web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web); threading.Thread(target=web.serve_forever, daemon=True).start()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 60); v.run('keymap us', '$ '); said(f'firewall allow tcp {web.server_port}'); said(f'get http://10.0.2.2:{web.server_port}/long.wav /home/long.wav'); time.sleep(1); said('volume 70')
if pair:
    def on(): t = v.text(); return dict(re.findall(r'connector (\w\w) (on|off)', t[max(0, t.rfind('sound: connector', 0, t.rfind('sound: connector')) - 200):]))
    t = said('sound output'); print(t); assert re.search('1 +speakers +the sound goes here', t) and re.search('2 +headphones', t), t; s = on(); a = next(k for k in s if k != '99'); assert s == {a: 'on', '99': 'on'}, s; ok('two ways out: the speakers are heard')
    said('play /home/long.wav'); time.sleep(1); n = len(v.text()); said('cp /src/build.lst /plugged'); time.sleep(4); s = on(); print('      ', s); assert s == {a: 'off', '99': 'on'}, s; assert 'headphones' in to(said('sound output'))[0]; ok('something in the socket: the speakers are quiet by themselves')
    said('sound output speakers'); time.sleep(1); assert on() == {a: 'on', '99': 'off'}, on(); assert goes()[0]; ok('chosen: the speakers all the same, while it plays'); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); said('play /home/long.wav'); time.sleep(3); assert on() == {a: 'on', '99': 'off'}, on(); assert 'speakers' in to(said('sound output'))[0]; ok('still so after a restart')
    said('sound output auto'); time.sleep(2.5); assert on() == {a: 'off', '99': 'on'}, on(); ok('auto: the headphones again')
    t = said('devices'); m = re.search(r'(\d+)  headphones', t)[1]; said('devices off ' + m); time.sleep(2.5); assert on() == {a: 'on', '99': 'off'}, on(); assert goes()[0]; ok('the socket is switched off: the speakers, whatever is plugged in'); said('devices on ' + m); time.sleep(2.5); assert on() == {a: 'off', '99': 'on'}, on(); ok('and on again')
    said('rm /plugged'); time.sleep(4); assert on() == {a: 'on', '99': 'on'}, on(); ok('pulled out: the speakers'); v.quit(); print('ALL PASSED'); raise SystemExit
t = said('sound output'); print(t); assert re.search('1 +line out +the sound goes here', t) and re.search(r'2 +line out 2 *\n', t), t; ok('two sound chips are found')
said('play /home/long.wav'); g = goes(); assert g == [True, False], g; ok('it plays at the first'); t = said('sound output 2'); assert 'line out 2' in to(t)[0], t; g = goes(); assert g == [False, True], g; p = said('play'); print('      ', [l for l in p.split('\n') if ':' in l][:2]); ok('changed while it plays: it goes on at the second')
v.key('meta_l', 'a'); time.sleep(.8); v.shot('out_quick'); v.key('down'); v.key('down'); v.key('left'); time.sleep(1); v.shot('out_quick2'); v.key('esc'); t = said('sound output'); assert 'line out ' in to(t)[0] and '2' not in to(t)[0][2:], t; g = goes(); assert g == [True, False], g; ok('quick settings: back to the first')
said('sound output line out 2'); assert goes() == [False, True]; ok('by its name'); assert 'no such way out' in said('sound output 9')
v.run('reboot'); v.wait('READY', 150); v.wait('$ '); said('play /home/long.wav'); g = goes(); assert g == [False, True], g; ok('still so after a restart'); t = said('sound')
t = said('devices'); print(t); m = re.search(r'(\d+)  line out 2', t)[1]; t = said('devices off ' + m); assert 'is switched off' in t, t; g = goes(); assert g == [True, False], g; ok('switched off in DEVICES: it goes on at the other one'); assert 'switched off' in said('sound output 2'); m1 = re.search(r'(\d+)  line out  ', said('devices'))[1]; said('devices off ' + m1); g = goes(); assert g == [False, False], g; ok('both off: nothing is heard')
said('devices on ' + m1); assert goes()[0]; v.run('reboot'); v.wait('READY', 150); v.wait('$ '); said('play /home/long.wav'); g = goes(); assert g == [True, False], g; assert re.search('line out 2 .*switched off', said('sound output')); ok('off after a restart, too'); said('devices on ' + m); said('sound output auto'); assert goes() == [True, False]; ok('on again, and auto')
v.quit(); print('ALL PASSED')
