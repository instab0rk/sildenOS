#!/usr/bin/env python3
"""Discord in a tab of its own, beside Firefox (src/kernel/linux.c, fox.c, wl.c), with a stand-in for its page: the page fills the tab, typing goes to the one that has the keys, both can be seen and
heard at once, the number in the title becomes a message, a link's second tab can be left again, it stays signed in, and neither program sees the other one's folder. Needs root for port 80, and
the disk that foxdirect.py leaves behind.    tests/vm/discord.py [real: only open Discord's own page and take pictures; needs the internet]"""
import re, sys, http.server, threading
from vm import *
import numpy as np
from PIL import Image
from ffdisk import put, ok, clean
got = []; count = ['0']; ME = b'me%d' % time.time()      # another name each time: the disk remembers the one from the last run
JS = b'''<script>const say=(s)=>fetch('/'+W+'/'+s);let n=0;onload=()=>{say('start?'+(localStorage.me||'nobody'));localStorage.me='ME';const a=new AudioContext(),o=a.createOscillator(),g=a.createGain();g.gain.value=.01;o.connect(g);g.connect(a.destination);o.start();
setInterval(async()=>{say('sound?'+a.state+'-'+(a.currentTime>n?'goes':'stands'));n=a.currentTime;const c=await(await fetch('/count')).text();if(W=='chat')document.title=(c=='0'?'':'('+c+') ')+'Discord | Test'},1000)}</script>'''.replace(b"'ME'", b"'" + ME + b"'")
def page(who, color, more=b''): return b'<!doctype html><title>Discord</title><script>const W="' + who + b'"</script><style>body{margin:0;height:100vh;background:' + color + b'}</style><input autofocus oninput="say(\'typed?\'+encodeURIComponent(value))">' + more + JS
P = {'/chat': page(b'chat', b'#6622bb', b'<a id=a href=/other target=_blank style="position:fixed;left:0;top:50%;width:100%;height:20%;background:#6622bb"></a>'), '/fox': page(b'fox', b'#0044cc'), '/other': b'<!doctype html><title>Other</title><body style="background:#118833">'}
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        got.append(s.path); b = count[0].encode() if s.path == '/count' else P.get(s.path, b''); s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
real = 'real' in sys.argv
if not real: threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def part(a, c): return (abs(a - c).sum(2) < 12).mean()
CHAT, FOX, OTHER = [0x66, 0x22, 0xbb], [0, 0x44, 0xcc], [0x11, 0x88, 0x33]
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.5)
    shot('timeout'); print(clean(v.text())[-3500:]); print(got[-12:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
def since(m, s): return s in v.text()[m:]
def boot(cfg):
    global v
    put('/system/linux/linux.cfg', cfg); v = VM('disk', '--mem', '6000', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ ')
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
if real:
    boot(b''); m = len(v.text()); t = time.time(); v.type('discord\n'); until(lambda: since(m, 'discord: a picture'), 90, 'a picture'); print('       a picture after %.1f s' % (time.time() - t))
    for i in range(4): time.sleep(8); shot(f'real{i}')
    print(clean(v.text())[-1500:]); v.quit(); raise SystemExit
boot(b'discord=http://10.0.2.2/chat\n'); m = len(v.text()); v.type('discord\n'); until(lambda: since(m, 'discord: a picture'), 90, 'a picture'); print('      ', re.findall('discord: a picture.*', v.text())[-1])
def full(n): a = shot(n); return part(a, CHAT) > .4 and part(a[45:60, 1300:1900], CHAT) > .95      # it is beside a terminal; at the top too, where a browser has its bars
until(lambda: full('dc1'), 30, 'the page fills the tab'); ok('the page fills its tab, with nothing of a browser around it'); until(lambda: any('/chat/start?' in g for g in got), 20, 'the page runs'); assert not any(ME.decode() in g for g in got)
time.sleep(1); v.type('hei'); until(lambda: '/chat/typed?hei' in got, 20, 'typing'); ok('typing arrives')
v.key('f1'); time.sleep(1); m = len(v.text()); count[0] = '2'; until(lambda: since(m, 'notify: Discord: 2 messages for you'), 30, 'a message'); shot('dc2'); ok('messages are told while somebody works elsewhere')
m = len(v.text()); v.run('web http://10.0.2.2/fox', '$ '); until(lambda: since(m, 'firefox: a picture'), 90, 'Firefox beside it'); until(lambda: any(g.startswith('/fox/start') for g in got) or v.key('ret'), 60, 'its page')
def both(): a = shot('dc3'); return part(a, CHAT) > .15 and part(a, FOX) > .15
if not both(): v.key('meta_l', 'd'); time.sleep(1); shot('dc3a')
until(both, 30, 'both at once'); ok('both can be seen at once')
got.clear(); v.type('fox'); until(lambda: any('/fox/typed?' in g and g.endswith('fox') for g in got), 20, 'typing to Firefox'); assert not any('/chat/typed' in g for g in got), got; ok('the keys go only to the one that has them')
until(lambda: '/chat/sound?running-goes' in got and '/fox/sound?running-goes' in got, 20, 'sound'); ok('both make sound at once')
v.key('f1'); time.sleep(1); m = len(v.text()); v.run('plist', '$ '); assert 'Firefox and Discord' in v.text()[m:]; m = len(v.text()); v.type('browser close\n'); until(lambda: since(m, 'firefox: ended'), 40, 'closing Firefox'); got.clear(); until(lambda: '/chat/sound?running-goes' in got, 20, 'Discord goes on'); ok('Firefox can go without Discord')
v.type('discord\n'); time.sleep(2); a = shot('dc4'); ys, xs = np.where(abs(a - CHAT).sum(2) < 12); print('       it is at', xs.min(), ys.min(), xs.max(), ys.max())
x, y = int((xs.min() + xs.max()) / 2), int(ys.min() + (ys.max() - ys.min()) * .6)
for i in range(60): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': -60}}, {'type': 'rel', 'data': {'axis': 'y', 'value': -60}}])
time.sleep(.5)
for i in range(max(x, y) // 8): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': 8 if i * 8 < x else 0}}, {'type': 'rel', 'data': {'axis': 'y', 'value': 8 if i * 8 < y else 0}}]); time.sleep(.01)
time.sleep(.5)
for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'left', 'down': d}}]); time.sleep(.1)
until(lambda: part(shot('dc5'), OTHER) > .35, 20, 'a link opens a second tab'); v.key('ctrl', 'w'); until(lambda: full('dc6'), 20, 'and back'); ok('a link opens a second tab, and closing it leads back')
v.key('f1'); time.sleep(1); m = len(v.text()); v.type('discord close\n'); until(lambda: since(m, 'discord: ended'), 40, 'closing'); time.sleep(3); got.clear(); m = len(v.text()); v.type('discord\n'); until(lambda: since(m, 'discord: a picture'), 60, 'again'); print('      ', re.findall('discord: a picture.*', v.text())[-1])
until(lambda: any(g.startswith('/chat/start') for g in got), 30, 'its page again'); assert '/chat/start?' + ME.decode() in got, got; ok('it stays signed in'); until(lambda: '/chat/sound?running-goes' in got, 20, 'sound again'); ok('and is heard again'); v.quit()
for n, w in enumerate(('file:///home/.Firefox/profile/', 'file:///home/.firefox/app/')):
    boot(b'discord=' + w.encode() + b'\n'); m = len(v.text()); v.type('discord\n'); until(lambda: since(m, 'discord: a picture'), 60, w); time.sleep(6); shot(f'dc{7 + n}'); v.quit()
print('ALL PASSED (dc7 has to say that the file is not found, dc8 shows a list)')
