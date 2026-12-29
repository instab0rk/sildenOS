#!/usr/bin/env python3
"""Clicks: in the login form, on the buttons of the WEB tab, and inside Firefox, with a mouse, with taps on the touchpad and on the screen; then a restart
with a password, typed quickly and slowly. Run it after tests/vm/firefox.py, which leaves a disk with Firefox on it. Both were written for a
stand-in: a new Firefox covers the page with its welcome, and they stop there. Clicks in the real one: tests/vm/ffvideo.py. Needs root for port 80."""
import http.server, threading, re
from vm import *
import numpy as np
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
got = []; ARROW = np.array((255, 106, 26))
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s): got.append(s.path); b = b'''<!doctype html><title>T</title><body style="margin:0;background:#0044cc"><div style="position:absolute;left:300px;top:200px;width:300px;height:200px;background:#cc0000"></div><script>
let n=0;for(const t of ['mousedown','mouseup','click','dblclick','contextmenu'])addEventListener(t,e=>{fetch('/ev/'+t+'/'+e.clientX+'/'+e.clientY+'/'+e.button+'/'+(n++));if(t=='contextmenu')e.preventDefault()})</script>'''; s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def move(dx, dy):
    while dx or dy: a = max(-40, min(40, dx)); b = max(-40, min(40, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': a}}, {'type': 'rel', 'data': {'axis': 'y', 'value': b}}]); dx -= a; dy -= b; time.sleep(.02)
def arrow():                                                          # letters have the colour too, but no spot of 4 x 4
    m = abs(shot('arrow') - ARROW).sum(2) < 12; k = m[:-3, :-3].copy()
    for i in range(16): k &= m[i // 4:m.shape[0] - 3 + i // 4, i % 4:m.shape[1] - 3 + i % 4]
    ys, xs = np.where(k)
    if not len(xs): return None
    y, x = int(ys.min()), int(xs[ys.argmin()]); ys, xs = np.where(m[max(0, y - 12):y + 12, max(0, x - 12):x + 12]); return int(xs.min()) + max(0, x - 12), int(ys.min()) + max(0, y - 12)
def goto(x, y):                                                       # the arrow's speed is sildenOS' business: look where it is, and go on
    move(3, 3)
    for _ in range(12):
        time.sleep(.25); p = arrow(); assert p, 'no arrow'
        if abs(p[0] - x) < 8 and abs(p[1] - y) < 8: return
        move(int((x - p[0]) * .8) or 1, int((y - p[1]) * .8) or 1)
    raise SystemExit(f'the arrow does not get to {x},{y}: {p}')
def press(button='left', hold=.08):
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': button, 'down': d}}]); time.sleep(hold)
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.5)
    shot('timeout'); print(clean(v.text())[-2500:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
def fresh(cfg, user=None):
    subprocess.run(['mdel', '-i', disk(), '::/system/linux/starting'], capture_output=True)      # a test that was stopped may have left it
    for f in ('kernel.efi', 'meta.txt'): put('/system/snap/fresh/' + f, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + f], capture_output=True, check=True).stdout)
    subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/kernel'), str(ROOT/'linux/system.img'), '::/system/linux/'], check=True); subprocess.run(['mdel', '-i', disk(), '::/system/user.cfg'], capture_output=True); put('/system/browser.cfg', cfg)
def play(n, lines): put('/system/' + n, '\n'.join(lines).encode() + b'\n')
def start(): return VM('disk', '--mem', '4500', '--kbd', 'ps2', '--smp', '8,cores=4,threads=2')
def term(line, t=20): v.key('f1'); time.sleep(.6); m = len(v.text()); v.run(line, '$ ', t); time.sleep(.3); return clean(v.text()[m:])
play('ptap', ['3000 p 5000,3000', '3040 p 5000,3000', '3080 p']); play('ptap2', ['3000 p 4000,3000 6000,3000', '3040 p 4000,3000 6000,3000', '3080 p']); play('stap', ['3000 s 20000,9000', '3040 s 20000,9000', '3080 s'])
fresh(b'web=firefox\nstart=off\nwait=150\nshare=home\nhow=vm\n'); v = start(); v.wait('READY', 250); v.wait('$ '); time.sleep(5); v.run('keymap us', '$ '); v.run('clear'); v.key('f5'); time.sleep(1); goto(1440, 450); press()
until(lambda: '@up' in v.text(), 60, 'a click on the button starts Firefox'); ok('a click on OPEN FIREFOX')
term('web http://10.0.2.2/a', 20); until(lambda: '/a' in got, 200, 'the page'); until(lambda: (abs(shot('ck3') - [0xcc, 0, 0]).sum(2) < 12).mean() > .01, 60, 'the red box'); a = shot('ck3'); ys, xs = np.where(abs(a - [0xcc, 0, 0]).sum(2) < 12); bx, by = int(xs.min()), int(ys.min()); time.sleep(10)
def clicks(what, f, kind='click', x=None): got.clear(); f(); until(lambda: any(g.startswith(f'/ev/{kind}/') for g in got), 25, what); g = [g for g in got if g.startswith(f'/ev/{kind}/')][0].split('/'); ok(f'{what}: at {g[3]},{g[4]}'); return int(g[3]), int(g[4])
goto(bx + 100, by + 100); x, y = clicks('a mouse click', press); assert abs(x - 400) < 14 and abs(y - 300) < 14, (x, y); clicks('the right button', lambda: press('right'), 'contextmenu')
def tap(n): v.key('f1'); time.sleep(.6); v.run('mouse play /system/' + n); time.sleep(.3); v.key('f5')
clicks('a tap on the touchpad', lambda: tap('ptap')); clicks('a tap with two fingers', lambda: tap('ptap2'), 'contextmenu'); clicks('a tap on the screen', lambda: tap('stap')); t = term('mouse'); assert re.search(r'to Firefox (\d+) messages, \1 taken', t), t[-600:]
v.skip = False; v.run('user new', 'LOGIN form'); time.sleep(.5); v.type('Silden\nhemmelig\nhemmelig\n'); v.wait('LOGIN ok', 60); time.sleep(1); term('lock after 1'); v.key('f5'); goto(bx + 100, by + 100); m = len(v.text())
for _ in range(9): press(); time.sleep(10)
assert 'LOGIN locked' not in v.text()[m:]; v.wait('LOGIN locked', 90); v.type('hemmelig\n'); time.sleep(4); ok('using Firefox keeps the PC from locking; without use it locks'); term('lock after 10'); v.run('browser close'); v.wait('is installed, closed', 150); v.run('browser boot on', '$ '); v.run('reboot'); v.wait('LOGIN locked', 200)
# Firefox is ready before the password is
time.sleep(95); v.type('hemmelig\n'); v.wait('READY', 30); ok('Firefox was ready before the password: the desktop comes at once'); v.key('f5'); time.sleep(4); goto(bx + 100, by + 100); clicks('a click after that', press); v.run('sleep') if 0 else None; v.quit()
# the PC stops while Firefox starts
v = start(); v.wait('@up', 200); v.quit(); v = start(); v.wait('LOGIN locked', 200); time.sleep(1); v.type('hemmelig\n'); v.wait('READY', 60); time.sleep(1); t = clean(v.text()); assert 'the last start did not end' in t and '@up' not in t; shot('ck_skip'); t = term('log last LINUX'); assert 'LINUX' in t, t; ok('a start that did not end: the next one goes without Firefox, and log last tells')
v.key('f5'); time.sleep(1); v.key('ret'); until(lambda: '@firefox' in v.text(), 90, 'F5 opens it'); v.quit(); subprocess.run(['mdel', '-i', disk(), '::/system/user.cfg'], capture_output=True); print('ALL PASSED')
