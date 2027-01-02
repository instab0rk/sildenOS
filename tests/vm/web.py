#!/usr/bin/env python3
"""The browser in the running system, with a web server of its own: style sheets, pictures, web fonts and Brotli, many files at once over
connections that are kept, tapping links and buttons, filling in forms, lists, highlighting and copying, searching, scrolling, back."""
import http.server, threading, re, io, functools
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
W, H = 28700, 28700 * 1080 // 1920; Z = 20 / 18
def at(x, y): return ((10 + x * Z) / 1920 * W, (60 + y * Z) / 1080 * H)            # CSS pixels in the page -> 1/100 mm on the glass
class Rec:
    def __init__(s, t=2500): s.t = t; s.l = []
    def move(s, a, b, ms):
        n = max(1, ms // 10)
        for i in range(n + 1): s.l.append(f'{s.t} s {int(a[0]+(b[0]-a[0])*i/n)},{int(a[1]+(b[1]-a[1])*i/n)}'); s.t += 10
        return s
    def up(s, wait=200): s.l.append(f'{s.t} s'); s.t += wait; return s
    def tap(s, p, wait=700): return s.move(p, p, 60).up(wait)
def pic(c, w=300, h=200, f='PNG'): b = io.BytesIO(); Image.new('RGB', (w, h), c).save(b, f); return b.getvalue()
try: import brotli
except ImportError: brotli = None
CSS = b'''*{box-sizing:border-box}body{margin:0;font:16px/20px Arial;color:#000;background:#fff}.p{position:absolute}#late{top:3000px}
@media(min-width:1200px){#wide{background:#00c800}}''' + b'/*' + b' filler' * 6000 + b'*/'
A = b'''<!doctype html><title>Page A</title><link rel=stylesheet href=s.css><link rel=stylesheet href=s2.css><body style="height:4000px">
<a class=p href="b.html" style="left:20px;top:20px;width:200px;height:40px;background:#c80000;display:block"></a>
<div class=p id=wide style="left:300px;top:20px;width:100px;height:40px"></div>
<img class=p src=blue.png style="left:500px;top:20px;width:100px;height:40px"><img class=p src=jpg.jpg style="left:700px;top:20px;width:100px;height:40px"><img class=p src=webp.webp style="left:900px;top:20px;width:100px;height:40px">
<div class=p style="left:20px;top:100px;width:500px">Selected words are copied from here</div>
<form action=send style="position:absolute;left:20px;top:200px"><input name=t style="position:absolute;left:0;top:0;width:200px;height:30px"><input type=checkbox name=c style="position:absolute;left:300px;top:0;width:30px;height:30px;margin:0">
<select name=s style="position:absolute;left:400px;top:0;width:200px;height:30px"><option value=1>one<option value=2>two<option value=3>three</select><button name=go value=yes style="position:absolute;left:700px;top:0;width:100px;height:30px">Go</button></form>
<img class=p id=late src=late.png style="left:20px;width:100px;height:100px">''' + b''.join(b'<img class=p src=many%d.png style="left:%dpx;top:500px;width:20px;height:20px">' % (i, i * 24) for i in range(40)) + b'<p class=p style="top:3500px">needle in the haystack</p>'
B_ = b'<!doctype html><title>Page B</title><body style="margin:0;background:#c800c8"><h1>Page B</h1><a href="a.html#x">back to a</a><p>Set-Cookie works'
class S(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'; seen = []; conns = set(); busy = 0; most = 0; lock = threading.Lock()
    def log_message(s, *a): pass
    def do_GET(s):
        p = s.path.split('?')[0]
        with S.lock: S.seen.append(s.path); S.conns.add(s.client_address); S.busy += 1; S.most = max(S.most, S.busy)
        if p.startswith('/many'): time.sleep(.15)
        r = {'/a.html': (A, 'text/html'), '/b.html': (B_, 'text/html'), '/s.css': (CSS, 'text/css'), '/s2.css': (b'@import "s3.css";#wide{color:red}', 'text/css'), '/s3.css': (b'body{outline:0}', 'text/css'), '/blue.png': (pic('#0000c8'), 'image/png'), '/late.png': (pic('#c8c800'), 'image/png'),
             '/jpg.jpg': (pic('#00c8c8', f='JPEG'), 'image/jpeg'), '/webp.webp': (pic('#808000', f='WEBP'), 'image/webp'), '/send': (b'<title>Sent</title><body style="background:#c86400">sent', 'text/html')}.get(p)
        if p.startswith('/many'): r = (pic((int(p[5:-4]) * 6, 100, 0), 20, 20), 'image/png')
        b, t = r or (b'no', 'text/plain'); s.send_response(200 if r else 404); s.send_header('Content-Type', t)
        if t == 'text/css' and brotli and 'br' in s.headers.get('Accept-Encoding', ''): b = brotli.compress(b); s.send_header('Content-Encoding', 'br'); S.br = 1
        s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
        with S.lock: S.busy -= 1
class Sv(http.server.ThreadingHTTPServer): request_queue_size = 64; daemon_threads = True
def write(name, rec): (B/'fin').mkdir(exist_ok=True); (B/'fin'/name).write_text('\n'.join(rec.l) + '\n')
if __name__ == '__main__':
    threading.Thread(target=Sv(('0.0.0.0', 8099), S).serve_forever, daemon=True).start()
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
    write('link', Rec().tap(at(100, 40))); write('form', Rec().tap(at(100, 215)).tap(at(335, 215)).tap(at(500, 215))); write('go', Rec().tap(at(770, 215)))
    write('sel', Rec().move(at(50, 110), at(50, 110), 700).move(at(50, 110), at(190, 110), 300).up()); write('swipe', Rec().move(at(800, 800), at(800, 300), 300).move(at(800, 300), at(800, 300), 200).up())
    write('flick', Rec().move(at(800, 800), at(800, 500), 90).up())
    class Two(Rec):                                                    # two fingers on the touchpad, x and y in mm
        def go(s, a, b, ms):
            n = max(1, ms // 8)
            for i in range(n + 1): s.l.append(f'{s.t} p ' + ' '.join(f'{int((p[0]+(q[0]-p[0])*i/n)*100)},{int((p[1]+(q[1]-p[1])*i/n)*100)}' for p, q in zip(a, b))); s.t += 8
            return s
        def up(s, wait=200): s.l.append(f'{s.t} p'); s.t += wait; return s
    write('pin', Two().go([(45, 35), (60, 30)], [(30, 40), (75, 25)], 500).up()); write('pout', Two().go([(30, 40), (75, 25)], [(45, 35), (60, 30)], 500).up()); write('two', Two().go([(45, 50), (65, 50)], [(45, 20), (65, 20)], 400).go([(45, 20), (65, 20)], [(45, 20), (65, 20)], 150).up())
    off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1); subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
    v = VM('usb', '--full', '--net', 'card'); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 30); time.sleep(4); v.run('keymap us', '$ '); v.run('firewall allow tcp 8000-9000', 'is open now'); v.wait('$ ')
    def grab(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
    def px(im, x, y): return '%02x%02x%02x' % im.getpixel((int(10 + x * Z), int(60 + y * Z)))
    def near(a, b): return all(abs(int(a[i:i+2], 16) - int(b[i:i+2], 16)) < 6 for i in (0, 2, 4))
    def play(n, wait=2.0): v.key('f1'); time.sleep(.3); v.run(f'mouse play /home/fin/{n}', '$ '); v.key('f5'); time.sleep(2.5 + wait)
    v.run('web http://10.0.2.2:8099/a.html'); time.sleep(6); v.full(); time.sleep(.5); im = grab('web_a'); assert px(im, 100, 40) == 'c80000', px(im, 100, 40); ok('a page with style sheets'); assert px(im, 350, 40) == '00c800'; ok('the wide window counts (@media)')
    assert px(im, 550, 40) == '0000c8' and near(px(im, 750, 40), '00c8c8') and near(px(im, 950, 40), '808000'), (px(im, 750, 40), px(im, 950, 40)); ok('PNG, JPEG and WebP pictures'); assert px(im, 10 * 24 + 10, 510) == '3c6400', px(im, 250, 510)
    assert not brotli or getattr(S, 'br', 0); ok('Brotli'); n = len([x for x in S.seen if 'many' in x]); print('      ', len(S.seen), 'files,', len(S.conns), 'connections, up to', S.most, 'at once'); assert n == 40 and len(S.conns) <= 6 and 4 <= S.most <= 6, S.most; ok('40 small pictures over 6 connections'); assert '/late.png' not in S.seen; ok('a picture far below is not fetched yet')
    play('swipe', 1.5); im = grab('web_sw'); y = next((y for y in range(0, 60) if px(im, 100, y) == 'c80000'), -1); assert y == -1; v.key('end'); time.sleep(3); assert '/late.png' in S.seen; ok('scrolling with a finger, End, and the far picture comes'); v.key('home'); time.sleep(2); im = grab('web_home'); assert px(im, 100, 40) == 'c80000'
    play('flick', 2.5); im = grab('web_fl'); assert px(im, 100, 40) != 'c80000'; ok('it glides on after a flick'); v.key('home'); time.sleep(2)
    play('sel', 1.5); v.shot('web_sel'); v.key('ctrl', 'c'); time.sleep(.4); v.key('f1'); time.sleep(.3); v.type('echo '); v.key('ctrl', 'v'); m = len(v.text()); v.key('ret'); time.sleep(1); t = v.text()[-300:]; assert 'Selected words are' in t, t; ok('words highlighted with a finger, copied, pasted into the terminal'); v.key('f5')
    v.key('esc'); time.sleep(.3); play('form', 3); v.shot('web_form'); v.key('down'); v.key('down'); v.key('ret'); time.sleep(.5); v.shot('web_form2'); play('go', 1.5); assert S.seen[-1].startswith('/send') and 'c=on' in S.seen[-1] and 's=3' in S.seen[-1] and 'go=yes' in S.seen[-1], S.seen[-1]; ok('a field, a box to tick, a list, and the button: ' + S.seen[-1])
    v.key('backspace'); time.sleep(3); assert px(grab('web_back'), 100, 40) == 'c80000'; ok('back'); play('link', 1.5); assert S.seen[-1] == '/b.html', S.seen[-3:]; im = grab('web_b'); assert px(im, 600, 400) == 'c800c8'; ok('a tap on a link')
    v.key('alt', 'left'); time.sleep(2.5); assert px(grab('web_b2'), 100, 40) == 'c80000'; v.key('alt', 'right'); time.sleep(2.5); assert px(grab('web_b3'), 600, 400) == 'c800c8'; ok('Alt+left, Alt+right'); v.key('backspace'); time.sleep(2.5)
    v.type('/needle'); time.sleep(.6); im = grab('web_find'); assert any(near('%02x%02x%02x' % im.getpixel((x, y)), 'b4d5fe') for y in range(90, 1000, 6) for x in range(10, 200, 3)); ok('searching jumps to the words and highlights them'); v.key('esc')
    v.key('home'); time.sleep(1); v.key('f1'); rel = lambda x, y: (v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': a, 'value': n}} for a, n in (('x', x), ('y', y))]), time.sleep(.05)); [rel(-200, -200) for _ in range(12)]; [rel(20, 30) for _ in range(8)]; time.sleep(.3)
    def wide(im): return sum(px(im, x, 55) == 'c80000' for x in range(0, 1600, 2)) * 2           # how wide the red link is
    play('two', 1.5); im = grab('web_two'); assert px(im, 100, 40) != 'c80000'; ok('two fingers on the touchpad scroll'); v.key('home'); time.sleep(1.5); w0 = wide(grab('web_w0'))
    v.key('f1'); v.run('mouse play /home/fin/pin', '$ '); v.key('f5'); time.sleep(2.62); v.shot('web_pinching'); time.sleep(3); v.shot('web_pinched'); v.key('home'); time.sleep(1.5); w1 = wide(grab('web_w1')); assert w1 > w0 * 1.7, (w0, w1); ok(f'two fingers apart: the page is {w1/w0:.1f} times as large')
    play('pout', 3); v.key('home'); time.sleep(1.5); w2 = wide(grab('web_w2')); assert w2 < w1 / 1.7, (w1, w2); ok('and together: small again')
    v.key('ctrl', 'equal'); time.sleep(2.5); v.shot('web_big'); v.key('ctrl', '0'); time.sleep(2); v.key('home'); time.sleep(1); assert abs(wide(grab('web_100')) - 200) < 6; ok('Ctrl and + and 0: only the page'); n = len(S.seen); v.key('r'); time.sleep(3); assert '/s.css' in S.seen[n:]; ok('loading again asks for everything')
    v.key('f1'); v.run('echo still here', 'still here'); assert 'CRASH' not in v.text(), v.text()[-800:]; v.quit(); print('ALL PASSED')
