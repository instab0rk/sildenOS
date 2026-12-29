#!/usr/bin/env python3
"""The real Firefox behind the WEB tab: a video with sound plays without stopping, two fingers zoom the page (touchpad and screen), three go to the next
workspace, and clicks of a USB mouse and a tap land where the arrow is. Firefox runs in its mode for tests, which asks nothing at the start. Needs what ffsound.py needs, ffmpeg, squashfs-tools and an unpacked Firefox.
tests/vm/ffvideo.py <folder with the program firefox> [vm: in the Linux of a virtual machine]"""
import re, shutil, sys, http.server, threading, urllib.parse
from vm import *
import numpy as np; from PIL import Image
import ffdisk; from ffdisk import disk, put, ok, clean
FF = pathlib.Path(sys.argv[1]).resolve(); got = []; W = B/'ffvideo.wav'
if not (B/'v.webm').exists(): subprocess.run('ffmpeg -y -loglevel error -f lavfi -i testsrc2=s=640x360:r=30:d=60 -f lavfi -i sine=500:r=48000:d=60 -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -b:v 500k -c:a libopus'.split() + [str(B/'v.webm')], check=True)
PAGE = b'''<!doctype html><title>Video</title><body style="background:#04c"><video id=v src=/v.webm width=640></video><script>
const say=x=>fetch('/say?'+encodeURIComponent(x)); onkeydown=()=>(v.currentTime=0,v.play()).then(()=>say('plays'),e=>say('no '+e)); setInterval(()=>{const q=v.getVideoPlaybackQuality(); say(`t=${v.currentTime.toFixed(2)} at=${(performance.now()/1000).toFixed(2)} shown=${q.totalVideoFrames-q.droppedVideoFrames} dropped=${q.droppedVideoFrames} scale=${visualViewport.scale.toFixed(3)} dpr=${devicePixelRatio}`)},1000); addEventListener('wheel',e=>say(`wheel ${e.deltaY.toFixed(1)} meta ${e.metaKey} ctrl ${e.ctrlKey}`)); for(const t of ['click','contextmenu'])addEventListener(t,e=>{e.preventDefault();say(`${t} at ${e.clientX},${e.clientY}`)}); say('page')</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        if s.path.startswith('/say?'): got.append(urllib.parse.unquote(s.path[5:])); s.send_response(204); s.end_headers(); return
        b, c = ((B/'v.webm').read_bytes(), 'video/webm') if s.path == '/v.webm' else (PAGE, 'text/html'); s.send_response(200); s.send_header('Content-Type', c); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
srv = http.server.ThreadingHTTPServer(('0.0.0.0', 80), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.5)
    v.shot('ffvideo_late'); print(got[-5:], '\n'.join(l[:200] for l in clean(v.text()).split('\n'))[-3000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
DIRECT = 'vm' not in sys.argv
if DIRECT:                                                          # as a program of sildenOS: the unpacked Firefox goes where the button would put it
    ffdisk.prepare('')
    if 'again' not in sys.argv: subprocess.run(f'mmd -i {disk()} ::/home/.firefox ::/home/.firefox/profile; mcopy -s -Q -i {disk()} {FF} ::/home/.firefox/app', shell=True, check=True)
    put('/home/.firefox/profile/user.js', b'user_pref("browser.preonboarding.enabled", false); user_pref("termsofuse.bypassNotification", true); user_pref("browser.aboutwelcome.enabled", false); user_pref("media.autoplay.default", 0);\n'); put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nhow=direct\n'); put('/system/linux/linux.cfg', b'')
else:
    D = B/'fft'; shutil.rmtree(D, ignore_errors=True); (D/'fft').mkdir(parents=True); (D/'fft/go').write_text(f'#!/bin/bash\nuntil (exec 3<>/dev/tcp/10.0.2.2/80) 2>/dev/null; do sleep .5; done; exec /fft/{FF.name}/firefox --marionette --no-remote http://10.0.2.2/page\n'); (D/'fft/go').chmod(0o755)
    subprocess.run(['cp', '-r', str(FF), str(D/'fft')], check=True); shutil.copy(ROOT/'linux/system/autoconfig.js', D/'fft'/FF.name/'defaults/pref/sildenos.js'); shutil.copy(ROOT/'linux/system/firefox.cfg', D/'fft'/FF.name/'sildenos.cfg'); img = B/'fft.img'; shutil.copy(ROOT/'linux/system.img', img); subprocess.run(['mksquashfs', str(D/'fft'), str(img), '-no-recovery', '-keep-as-directory', '-no-xattrs', '-quiet', '-no-progress', '-comp', 'zstd', '-Xcompression-level', '1'], check=False)
    ffdisk.prepare('/fft/go', img); put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nshare=home\nhow=vm\n')
def fingers(name, kind, a, b, ms=600, n=2):                         # from a to b: positions in 1/100 mm
    o = []
    for t in range(0, ms, 12): k = t/ms; o.append(f'{3000+t} {kind} ' + ' '.join(f'{int(p[0]+(q[0]-p[0])*k)},{int(p[1]+(q[1]-p[1])*k)}' for p, q in zip(a, b)))
    put(f'/home/{name}.txt', '\n'.join(o + [f'{3000+ms} {kind}', '']).encode())
fingers('out', 'p', [(4500, 3500), (6000, 3000)], [(2500, 4500), (8000, 2000)]); fingers('in', 'p', [(2500, 4500), (8000, 2000)], [(4500, 3500), (6000, 3000)]); fingers('glass', 's', [(13000, 9000), (15000, 9000)], [(10000, 9000), (18000, 9000)])
put('/home/tap.txt', b'3000 p 5000,3000\n3040 p 5000,3000\n3080 p\n')
fingers('left', 'p', [(7000, 3000), (8500, 2800), (10000, 3000)], [(4000, 3000), (5500, 2800), (7000, 3000)], 300); fingers('right', 'p', [(4000, 3000), (5500, 2800), (7000, 3000)], [(7000, 3000), (8500, 2800), (10000, 3000)], 300)
VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
v = VM('disk', '--mem', '4500', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 200); v.wait('NET online', 60); v.wait('$ '); v.run('volume 60', 'Volume')
if DIRECT: v.run('web http://10.0.2.2/page', '$ ')
else: v.key('f5'); time.sleep(1); v.key('ret')
until(lambda: 'page' in got, 250, 'the page'); time.sleep(8); v.full(); time.sleep(4); ok('Firefox has the page')
def scale(): return float(re.findall(r'scale=([\d.]+)', ' '.join(got))[-1])
def play(n, tab=True): v.key('f1'); time.sleep(.8); v.run(f'mouse play /home/{n}.txt', '$ '); tab and v.key('f5'); time.sleep(6)
def arrow(): v.shot('ffvideo_arrow'); a = np.asarray(Image.open(B/'ffvideo_arrow.png').convert('RGB')).astype(int); a[125:500, :664] = 0; ys, xs = np.where(abs(a - (255, 106, 26)).sum(2) < 12); assert len(xs), 'no arrow'; return int(xs.min()), int(ys.min())      # not in the video: it has that colour too
def move(dx, dy):
    while dx or dy: a = max(-40, min(40, dx)); b = max(-40, min(40, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': a}}, {'type': 'rel', 'data': {'axis': 'y', 'value': b}}]); dx -= a; dy -= b; time.sleep(.02)
def goto(x, y):
    for _ in range(15):
        move(1, 0); time.sleep(.3); p = arrow()
        if abs(p[0] - x) < 8 and abs(p[1] - y) < 8: return p
        move(int((x - p[0]) * .7) or 1, int((y - p[1]) * .7) or 1)
    raise SystemExit(f'the arrow does not get to {x},{y}: {p}')
def click(kind, f):
    m = len(got); f(); until(lambda: any(g.startswith(kind) for g in got[m:]), 25, kind); return [int(float(x)) for x in [g for g in got[m:] if g.startswith(kind)][0].split(' at ')[1].split(',')]
def press(b):
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': b, 'down': d}}]); time.sleep(.08)
p = goto(1000, 700); a = click('click', lambda: press('left')); q = goto(1300, 850); b = click('click', lambda: press('left')); assert abs(b[0] - a[0] - q[0] + p[0]) < 6 and abs(b[1] - a[1] - q[1] + p[1]) < 6, (p, a, q, b); c = click('contextmenu', lambda: press('right')); d = click('click', lambda: play('tap')); assert abs(c[0] - b[0]) < 4 and abs(d[0] - b[0]) < 4 and abs(d[1] - b[1]) < 4, (b, c, d); ok(f'a USB mouse clicks left and right where the arrow is, and a tap too: {a} {b} {c} {d}')
# the fingers move three seconds after the command: time to go to the tab
s0 = scale(); play('out'); time.sleep(2); s1 = scale(); play('in'); time.sleep(2); s2 = scale(); v.shot('ffvideo_zoom'); play('glass'); time.sleep(2); s3 = scale(); print('       scale:', s0, s1, s2, s3, [g for g in got if g[:5] == 'wheel' and 'false ctrl' in g][:4], [g for g in got if g[:5] == 'wheel'][:3])
m = len(got); v.type('p'); until(lambda: 'plays' in got[m:], 60, 'it plays'); time.sleep(32); r = [tuple(float(x) for x in re.findall(r'=([\d.]+)', g)[:4]) for g in got[m:] if g.startswith('t=')]; r = [x for x in r if x[0] > 0]; print('       t, clock, shown, dropped:', r[0], r[len(r)//2], r[-1])
v.shot('ffvideo'); play('right'); time.sleep(1); w = re.findall(r'workspace: (\w+)', clean(v.text())); print('       workspaces:', w[-3:])
v.key('f1'); time.sleep(1); n = len(v.text()); v.run('browser report', 'speed', 30); time.sleep(3); print('\n'.join('       ' + l[:300] for l in clean(v.text()[n:]).split('\n') if 'sound:' in l or 'longest' in l or 'pictures' in l)); v.quit()
sp = (r[-1][0]-r[1][0])/(r[-1][1]-r[1][1]); stuck = max(b[1]-a[1]-(b[0]-a[0]) for a, b in zip(r[1:], r[2:])); print(f'       speed {sp:.2f}, longest standstill {stuck:.1f} s')
assert s1 > 1.6 and s2 < s1*.7 and s3 > s2*1.5, (s0, s1, s2, s3); ok('two fingers zoom, on the touchpad and on the screen')
assert sp > .7 and stuck < 2.5, r; ok('the video plays without stopping (an emulated processor cannot show every picture)'); assert w and w[-1] == '2', w; ok('three fingers go to another workspace'); print('ALL PASSED')
