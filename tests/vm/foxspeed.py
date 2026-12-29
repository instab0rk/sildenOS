#!/usr/bin/env python3
"""How fast Firefox is as a program of sildenOS, and where the time goes: 80 pictures one after another, 80 at once, one of 20 MB, and a video in 720p with sound. It prints numbers and
only fails when something does not come at all: an emulated processor is many times slower than a real one, so what counts is the difference between two versions.
tests/vm/foxspeed.py <folder with the program firefox> [again] [small]
small: only a video of 320 x 180, which an emulated processor can show in time, so that it says how evenly the pictures come"""
import re, sys, http.server, threading, urllib.parse, os, io
from vm import *
import numpy as np; from PIL import Image
import ffdisk; from ffdisk import disk, put, ok, clean
FF = pathlib.Path(sys.argv[1]).resolve(); got = []; W = B/'foxspeed.wav'
small = 'small' in sys.argv; V = B/('v180.webm' if small else 'v720.webm')
if not V.exists(): subprocess.run(f'ffmpeg -y -loglevel error -f lavfi -i testsrc2=s={"320x180" if small else "1280x720"}:r=30:d=60 -f lavfi -i sine=500:r=48000:d=60 -c:v libvpx-vp9 -deadline realtime -cpu-used 8 -tile-columns 2 -b:v 1500k -c:a libopus'.split() + [str(V)], check=True)
rng = np.random.default_rng(1); pics = []
for i in range(8): b = io.BytesIO(); Image.fromarray(rng.integers(0, 255, (40, 60, 3), dtype=np.uint8)).resize((640, 420)).save(b, 'JPEG', quality=88); pics.append(b.getvalue())
big = os.urandom(20 << 20)
PAGE = b'''<!doctype html><title>Speed</title><body style="background:#04c"><div id=d></div><video id=v src=/v720.webm preload=none></video><script>
const say=x=>fetch('/say?'+encodeURIComponent(x)), now=()=>performance.now(), pic=n=>new Promise((y,f)=>{const i=new Image();i.width=80;i.onload=y;i.onerror=f;i.src='/p'+n;d.append(i)});
const run={a:async()=>{let t=now();for(let i=0;i<80;i++)await fetch('/n'+i).then(r=>r.text());say('small one after another: '+Math.round(now()-t)+' ms');t=now();for(let i=0;i<40;i++)await pic(i);say('40 pictures one after another: '+Math.round(now()-t)+' ms');{const e=performance.getEntriesByType('resource'),m=(l,f)=>{const v=l.map(f).sort((a,b)=>a-b);return Math.round(v[v.length>>1])+'/'+Math.round(v[v.length*.9|0])},q=(w,l)=>say(w+' (middle/slow): before asking '+m(l,x=>x.requestStart-x.startTime)+', answer '+m(l,x=>x.responseStart-x.requestStart)+', rest of it '+m(l,x=>x.responseEnd-x.responseStart)+', all '+m(l,x=>x.duration)+', from one to the next '+m(l.slice(1),(x,i)=>x.startTime-l[i].startTime)+' ms');q('small',e.filter(x=>/\\/n\\d/.test(x.name)));q('pictures',e.filter(x=>/\\/p\\d/.test(x.name)))}t=now();await Promise.all([...Array(80).keys()].map(i=>pic(100+i)));say('80 pictures at once: '+Math.round(now()-t)+' ms');t=now();await fetch('/big').then(r=>r.arrayBuffer());say('20 MB: '+Math.round(now()-t)+' ms');say('done')},
 p:()=>{v.scrollIntoView();v.play().then(()=>say('plays'),e=>say('no '+e));setInterval(()=>{const q=v.getVideoPlaybackQuality();say(`t=${v.currentTime.toFixed(2)} at=${(now()/1000).toFixed(2)} shown=${q.totalVideoFrames-q.droppedVideoFrames} dropped=${q.droppedVideoFrames}`)},1000)}};
onkeydown=e=>run[e.key]&&run[e.key](); say('page')</script>'''
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s):
        if s.path.startswith('/say?'): got.append(urllib.parse.unquote(s.path[5:])); s.send_response(204); s.end_headers(); return
        p = s.path; b, c = (pics[int(p[2:]) % 8], 'image/jpeg') if re.match(r'/p\d', p) else (b'x', 'text/plain') if p[:2] == '/n' else (big, 'application/octet-stream') if p == '/big' else (V.read_bytes(), 'video/webm') if p == '/v720.webm' else (PAGE, 'text/html')
        s.send_response(200); s.send_header('Content-Type', c); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
srv = http.server.ThreadingHTTPServer(('0.0.0.0', 80), H); threading.Thread(target=srv.serve_forever, daemon=True).start()
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.2)
    v.shot('foxspeed_late'); print(got[-5:], '\n'.join(l[:200] for l in clean(v.text()).split('\n'))[-3000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
ffdisk.prepare('')
if 'again' not in sys.argv: subprocess.run(f'mmd -i {disk()} ::/home/.firefox ::/home/.firefox/profile; mcopy -s -Q -i {disk()} {FF} ::/home/.firefox/app', shell=True, check=True)
put('/home/.firefox/profile/user.js', b'user_pref("browser.preonboarding.enabled", false); user_pref("termsofuse.bypassNotification", true); user_pref("browser.aboutwelcome.enabled", false); user_pref("media.autoplay.default", 0);\n'); put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nhow=direct\n'); put('/system/linux/linux.cfg', b'')
VM.more = ['-audiodev', f'wav,id=a,path={W},out.frequency=48000', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
v = VM('disk', '--mem', '4500', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 200); v.wait('NET online', 60); v.wait('$ '); v.run('volume 60', 'Volume'); t0 = time.time(); v.run('web http://10.0.2.2/page', '$ ')
until(lambda: 'page' in got, 300, 'the page'); print(f'       the page is there after {time.time() - t0:.0f} s'); time.sleep(8); v.full(); time.sleep(4)
def report(what):
    v.key('f1'); time.sleep(1); n = len(v.text()); v.run('browser report', 'speed', 30); time.sleep(3); print(f'  -- {what}'); print('\n'.join('       ' + l[:900] for l in clean(v.text()[n:]).split('\n') if l.startswith(('firefox:', 'Programs, ', 'Longest ', "Firefox's cores")) or 'after the one before' in l or 'sound:' in l or 'longest' in l), flush=True); v.key('f5'); time.sleep(3)
report('before')
if not small: v.type('a'); until(lambda: 'done' in got, 400, 'the pictures'); print('\n'.join('       ' + g for g in got if ' ms' in g), flush=True); report('after the pictures')
m = len(got); v.type('p'); until(lambda: 'plays' in got[m:], 90, 'it plays'); time.sleep(32); r = [tuple(float(x) for x in re.findall(r'=([\d.]+)', g)[:4]) for g in got[m:] if g.startswith('t=')]; r = [x for x in r if x[0] > 0]; v.shot('foxspeed'); report('after the video'); v.quit()
print(f'       video: speed {(r[-1][0]-r[1][0])/(r[-1][1]-r[1][1]):.2f}, longest standstill {max(b[1]-a[1]-(b[0]-a[0]) for a, b in zip(r[1:], r[2:])):.1f} s, {(r[-1][2]-r[1][2])/(r[-1][1]-r[1][1]):.1f} pictures/s, {r[-1][3]:.0f} dropped'); print('ALL PASSED')
