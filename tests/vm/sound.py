"""Sound: what QEMU's sound chip gets is written to a WAV file, and looked at. ffmpeg makes the files to play.
   python3 tests/vm/sound.py"""
import subprocess, wave, re
import numpy as np
from vm import *
W = B/'heard.wav'; VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda,id=h0,addr=0x10', '-device', 'intel-hda,id=h1,addr=0x11', '-device', 'hda-output,audiodev=a,bus=h1.0']   # the first controller has nothing: laptops have one for HDMI
def ok(t): print('  ok  ', t, flush=True)
def peak(x, n=65536): x = x[:n]*np.hanning(min(n, len(x))); f = np.abs(np.fft.rfft(x)); return np.argmax(f)*48000/len(x)
def make(n, *a): subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', *a, str(B/n)], check=True); return (B/n).read_bytes()
import http.server, threading, functools
files = {'/t.mp3': make('t.mp3', '-f', 'lavfi', '-i', 'sine=1000:r=44100:d=30', '-ac', '2', '-b:a', '128k'), '/w.wav': make('w.wav', '-f', 'lavfi', '-i', 'sine=500:r=22050:d=4', '-ac', '1')}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s): d = files[s.path]; s.send_response(200); s.send_header('Content-Length', len(d)); s.end_headers(); s.wfile.write(d)
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); port = srv.server_port; threading.Thread(target=srv.serve_forever, daemon=True).start()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 60); v.run('keymap us', '$ ')
def out(c, w='$ ', t=30): m = len(v.text()); v.run(c, w, t); time.sleep(.3); return re.sub('\x01.', '', v.text()[m:])
t = out('sound', 'volume'); assert 'converter' in t and 'plays a tone' in out('sound', 'plays a tone'), t; ok('the chip answers, and there is a way to a connector')
out('volume 60', 'Volume 60'); out('sound blips on')
out(f'firewall allow tcp {port}')
for n in ('t.mp3', 'w.wav'): out(f'get http://10.0.2.2:{port}/{n} /home/{n}'); time.sleep(1)
def heard():                                                       # all of it, two channels, -1 to 1
    d = W.read_bytes()[44:]; return np.frombuffer(d[:len(d)//4*4], '<i2').reshape(-1, 2)/32768
time.sleep(3); a = len(heard()); t = out('play /home/t.mp3', 'Playing'); time.sleep(5); x = heard()[a:]; loud = np.abs(x[:, 0]) > .01; i = np.argmax(loud); y = x[i+9600:i+9600+144000, 0]
f = peak(y); assert abs(f-1000) < 3, f; e = np.sqrt((y[:len(y)//480*480].reshape(-1, 480)**2).mean(1)); assert e.min() > .8*e.max(), (e.min(), e.max(), 'gaps'); ok(f'an MP3 of 1000 Hz is heard as {f:.0f} Hz, for three seconds without a gap')
was = e.mean(); t = out('volume 30', 'Volume 30'); time.sleep(1.5); y = heard()[-24000:, 0]; k = np.sqrt((y**2).mean())/was; assert .2 < k < .3, k; ok(f'half the volume at once: {k:.2f} of it')
v.shot('snd_play'); out('play pause'); time.sleep(1.5); a = len(heard()); time.sleep(1); assert np.abs(heard()[a:]).max(initial=0) < .001; assert 'paused' in out('play', 'paused'); out('play pause'); time.sleep(1.5); assert np.abs(heard()[-9600:]).max() > .003; ok('paused, and on again')
v.key('volumeup'); time.sleep(.4); v.shot('snd_volume'); assert 'Volume 35' in out('volume', 'Volume'); v.key('audiomute'); time.sleep(1.2); assert 'muted' in out('volume', 'muted'); assert np.abs(heard()[-4800:]).max() < .001; v.key('audiomute'); time.sleep(.5); ok('the keys for the volume, and for silence')
v.wait('t.mp3 has ended', 45); ok('it ends by itself')
out('volume 100', 'Volume'); time.sleep(2.5); a = len(heard()); out('play /home/w.wav', 'Playing'); time.sleep(3); x = heard()[a:, 0]; i = np.argmax(np.abs(x) > .01); f = peak(x[i+4800:i+4800+65536]); assert abs(f-500) < 3, f; out('play stop'); ok('a WAV file, one channel of 22050 Hz')
time.sleep(3); a = len(heard()); out('notify hello'); time.sleep(1.5); assert np.abs(heard()[a:]).max() > .05; out('sound blips off'); time.sleep(3); a = len(heard()); out('notify quiet'); time.sleep(1.5); assert np.abs(heard()[a:]).max(initial=0) < .001; out('sound blips on'); ok('a message makes a tone, unless you switch that off')
time.sleep(3); a = len(heard()); out('sound test', '$ ', 30); time.sleep(1.5); x = heard()[a:]; l, r = np.abs(x[:, 0]) > .05, np.abs(x[:, 1]) > .05; assert l.any() and r.any() and not (l & r).any() and np.argmax(l) < np.argmax(r); ok('the test: left first, then right')
time.sleep(3); a = len(heard()); out('sound jingle', '$ '); time.sleep(6.5); x = heard()[a:]; z = np.flatnonzero(np.abs(x).max(1) > .004); assert 3.5 < (z[-1]-z[0])/48000 < 4.6, (z[-1]-z[0])/48000; assert .3 < np.abs(x).max() < .75, np.abs(x).max(); ok(f'the jingle: {(z[-1]-z[0])/48000:.1f} seconds')
t = out('sound', 'so far'); assert ' 0 holes' in t, t; print('      ', re.search(r'so far +(.*)', t)[1]); t = out('sound test chip', 'after 3 s', 15); print('      ', re.search(r'chip +(asked.*)', t)[1]); ok('no holes, and the chip alone')
assert 'only WAV' in out('play /src/kernel/audio.c', 'only WAV'); assert 'no such file' in out('play /home/none.mp3', 'no such file')
v.key('meta_l', 'a'); time.sleep(.8); v.shot('snd_quick'); v.key('esc'); v.run('settings sound'); time.sleep(1); v.shot('snd_settings'); v.key('f1'); time.sleep(.5)
t = out('hardware', 'PS/2', 60); assert 'QEMU' in t or 'codec' in t or 'line out' in t, t; assert 'converter' in out('sound', 'converter'); out('play /home/w.wav', 'Playing'); time.sleep(1.5); assert np.abs(heard()[-9600:]).max() > .003; ok('hardware looks at the chip, and it still plays after that')
v.run('reboot', 'READY', 120); time.sleep(2); v.wait('$ '); assert 'Volume 100' in out('volume', 'Volume'); ok('the volume is kept')
time.sleep(3); a = len(heard()); time.sleep(1); assert np.abs(heard()[a:]).max(initial=0) < .001; out('sound jingle on', 'when it starts'); time.sleep(7)
v.run('reboot', 'READY', 120); time.sleep(8); x = np.abs(heard()[-48000*12:]).max(1); assert (x > .05).sum() > 48000, (x > .05).sum(); assert 'Volume 100' in out('volume', 'Volume'); ok('a start with the jingle, once somebody asked for it'); v.quit()
print('ALL PASSED')
