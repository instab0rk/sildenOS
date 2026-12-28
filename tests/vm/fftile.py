#!/usr/bin/env python3
"""Firefox as a tile beside a terminal: it takes on the size of its tile (vm_size_tick in vmdev.c), and keys, clicks and Start with a mouse button go where they should.
fftile.py <folder with pub/firefox/releases/162.0/... from Mozilla>. "again" uses the disk from last time, "have" the Firefox on it as well. Needs root for port 80."""
import http.server, os, re, sys, threading, urllib.parse
from vm import *
import ffdisk
MOZ = sys.argv[1]; V = '162.0'; got = []; size = []
def ok(s): print('  ok  ', s, flush=True)
PAGE = b'''<!doctype html><title>T</title><body style="background:#04c;color:#fff"><input id=i autofocus style="font:30px sans-serif;width:90%"><script>let q=0,w='';i.oninput=e=>q=1;setInterval(()=>{i.focus();if(q)q=0,fetch('/k?'+encodeURIComponent(i.value));let n=innerWidth+'x'+innerHeight;if(n!=w)fetch('/size?'+(w=n))},200)</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_HEAD(s): s.do_GET()
    def do_GET(s):
        p = urllib.parse.unquote(s.path); f = MOZ + p; b = PAGE
        if p == '/get': s.send_response(302); s.send_header('Location', f'/pub/firefox/releases/{V}/linux-x86_64/en-US/firefox-{V}.tar.xz'); s.end_headers(); return
        if p.startswith('/k?'): got.append(p[3:])
        elif p.startswith('/size?'): size.append(int(p[6:].split('x')[0]))
        elif p.startswith('/pub') and '..' not in p:
            if os.path.isdir(f): b = ''.join(f'<a href="{x}/">{x}/</a>\n' for x in os.listdir(f)).encode()
            elif os.path.exists(f): b = open(f, 'rb').read()
            else: s.send_response(404); s.end_headers(); return
        s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.command == 'HEAD' or s.wfile.write(b)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
ffdisk.prepare('x'); ffdisk.put('/system/linux/linux.cfg', b'append=from=http://10.0.2.2/get sums=http://10.0.2.2/pub/firefox/releases\n')
if 'have' not in sys.argv: v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); v.run('browser install'); v.wait(f'@firefox {V}', 300); time.sleep(20); v.quit(); ok('installed Firefox')
v = VM('disk', '--mem', '4500', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 150); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(4); v.run('web http://10.0.2.2/page', '$ ')
def until(f, t=15):
    e = time.time() + t
    while time.time() < e and not f(): time.sleep(.2)
    return f()
def now(settle=.8): time.sleep(settle); return re.findall(r'windows: (.*)', re.sub('\x01.', '', v.text()))[-1]
def typed(t): got.clear(); v.type(t); assert until(lambda: got and got[-1].endswith(t), 6), got
def ev(*e): v.cmd('input-send-event', events=list(e)); time.sleep(.03)
def rel(dx, dy): ev({'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}})
def btn(b, d): ev({'type':'btn','data':{'down':d,'button':b}})
def meta(d): ev({'type':'key','data':{'down':d,'key':{'type':'qcode','data':'meta_l'}}})
assert until(lambda: size, 130); time.sleep(6); assert '*WEB 96,1 96x52' in now() and until(lambda: 850 < size[-1] < 940), (now(), size); ok('beside the terminal, as wide as its tile')
v.key('ret'); time.sleep(2)                                                     # its welcome, the first time
v.key('meta_l', 'd'); assert '*terminal' in now(); v.run('echo typed in the terminal', 'typed in the terminal'); v.key('meta_l', 'right'); now(); typed('again'); v.key('meta_l', 'left'); assert '*terminal' in now(); ok('the keys go to one or the other')
for _ in range(16): rel(-120, -120)
for _ in range(240): rel(8, 3)
btn('left', True); btn('left', False); assert '*WEB' in now(); typed('x'); ok('a click in it gives it the keys')
meta(True); btn('right', True); [rel(-10, 0) for _ in range(25)]; btn('right', False); meta(False); a = now(); assert until(lambda: 1000 < size[-1] < 1300), (a, size); v.shot('ft_wide'); typed('y'); ok('Start and the right button over the page: wider, and the page with it')
v.key('meta_l', 'f'); assert until(lambda: size[-1] > 1800), size; v.key('meta_l', 'f'); assert until(lambda: size[-1] < 1300), size; ok('Start+F')
v.key('meta_l', 'shift', '2'); assert 'WEB' not in now(); v.key('meta_l', '2'); assert now().startswith('2: *WEB') and until(lambda: size[-1] > 1800), size; time.sleep(1); typed('z'); v.shot('ft_ws2'); ok('on workspace 2')
v.key('meta_l', 'q'); assert 'WEB' not in now(); v.key('meta_l', 'b'); assert '*WEB' in now(); time.sleep(1); typed('w'); ok('put away, and back')
v.key('meta_l', 'd'); v.run('echo alive', 'alive'); v.quit(); print('ALL PASSED')
