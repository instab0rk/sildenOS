#!/usr/bin/env python3
"""JavaScript in the running system: the engine as TinyCC built it, against the answers that Chrome gives (tests/data/js/*.txt); clicking,
typing, pictures, fetch with its rules between sites, cookies, storage, modules, history, a script without an end, a broken one."""
import http.server, threading, json, re, sys, urllib.parse
from pathlib import Path
from vm import *
from web import Rec, at, pic, Sv, ok
from PIL import Image
D = ROOT/'tests/data/js'; EXTRA = Path(sys.argv[1]) if len(sys.argv) > 1 else None
APP = b'''<!doctype html><title>App</title><style>*{box-sizing:border-box}body{margin:0;font:16px/20px Arial;color:#000;background:#fff}.p{position:absolute}#hov:hover{color:red}</style>
<button class=p id=b style="left:20px;top:20px;width:200px;height:40px;background:#c80000;border:0">0</button><input class=p id=i style="left:20px;top:100px;width:200px;height:30px"><input class=p id=c type=checkbox style="left:300px;top:100px;width:30px;height:30px;margin:0"><select class=p id=s style="left:400px;top:100px;width:200px;height:30px"><option>one<option>two<option>three</select>
<form id=f class=p style="left:700px;top:100px"><input name=q id=q style="position:absolute;left:0;top:0;width:150px;height:30px"><button id=go style="position:absolute;left:170px;top:0;width:60px;height:30px">Go</button></form><a class=p id=a href="other.html" style="left:20px;top:160px;width:100px;height:30px;background:#0000c8"></a><div class=p id=m style="left:300px;top:20px;width:100px;height:40px;background:#808000"></div>
<div class=p id=far style="top:3000px;height:200px;width:100px;background:#ccc"></div>
<script>const L=(...a)=>navigator.sendBeacon('/log',a.join(' '));let n=0;b.onclick=()=>{b.textContent=++n;b.style.background='#00c800';L('click',n)};i.oninput=()=>L('input',i.value);i.onchange=()=>L('change',i.value);c.onchange=()=>L('box',c.checked);s.onchange=()=>L('list',s.value);f.onsubmit=e=>{e.preventDefault();L('submit',q.value);history.pushState({q:q.value},'','?q='+q.value);document.title='Found '+q.value};onpopstate=e=>L('popstate',JSON.stringify(e.state),location.search);m.onmouseenter=()=>{m.style.background='#ff8000';L('enter')};m.onmouseleave=()=>L('leave');
new IntersectionObserver(l=>{if(l[0].isIntersecting){far.innerHTML='<img src=late.png width=100 height=100>';L('seen')}}).observe(far);addEventListener('load',()=>L('load',document.images.length));const p=new Image();p.onload=()=>{document.body.append(p);p.className='p';p.style.cssText='left:500px;top:20px';L('picture',p.naturalWidth)};p.src='blue.png';</script>
<script type=module>import{x}from'./mod.js';import d from'./data.json' with {type:'json'};import('./dyn.js').then(m=>L('dynamic',m.default));L('module',x,d.a,import.meta.url.split('/').pop())</script>
<script>(async()=>{const r=await fetch('/api',{method:'POST',headers:{'Content-Type':'application/json','X-My':'1'},body:JSON.stringify({a:'\\u00e6'})});const j=await r.json();L('fetch',r.status,j.got,j.my,r.headers.get('x-extra'));
for(const [w,u,o] of [['open','http://10.0.2.2:8098/open',{}],['shut','http://10.0.2.2:8098/shut',{}],['preflight','http://10.0.2.2:8098/pre',{method:'PUT',body:'x',headers:{'X-A':'1'}}],['nopreflight','http://10.0.2.2:8098/nopre',{method:'DELETE'}],['cookie','http://10.0.2.2:8098/cred',{credentials:'include'}]])await fetch(u,o).then(async r=>L(w,'read',await r.text()),e=>L(w,'refused'));
document.cookie='js=1; path=/';L('cookies',document.cookie);localStorage.setItem('k',(+localStorage.k||0)+1);L('store',localStorage.k);const t=Date.now();L('clock',new Date(t).getFullYear(),new Date().getTimezoneOffset(),Math.abs(performance.now())<1e9);const ab=new AbortController();setTimeout(()=>ab.abort(),100);await fetch('/slow',{signal:ab.signal}).catch(e=>L('abort',e.name));L('done')})()</script>'''
class S(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'; seen = []; log = []; heads = {}
    def log_message(s, *a): pass
    def out(s, b, t='text/html', st=200, **h):
        s.send_response(st); s.send_header('Content-Type', t); s.send_header('Content-Length', str(len(b)))
        for k, v in h.items(): [s.send_header(k.replace('_', '-'), x) for x in (v if isinstance(v, list) else [v])]
        s.end_headers(); s.command != 'HEAD' and s.wfile.write(b)
    def any(s):
        p = urllib.parse.unquote(s.path.split('?')[0]); n = int(s.headers.get('Content-Length') or 0); body = s.rfile.read(n); port = s.server.server_address[1]; S.seen.append((s.command, port, s.path)); S.heads[(s.command, p)] = dict(s.headers)
        if p == '/log': S.log.append(body.decode()); return s.out(b'', 'text/plain')
        if port == 8098:
            me = s.headers.get('Origin', '')
            if p == '/steal': return s.out(b'<title>Stolen</title>x')
            if p == '/setc': return s.out(b'<title>Set</title>ok', 'text/html', Set_Cookie='bank=secret; Path=/')
            if p == '/open': return s.out(b'open', 'text/plain', Access_Control_Allow_Origin='*')
            if p == '/shut': return s.out(b'secret', 'text/plain')
            if p == '/pre': return s.out(b'' if s.command == 'OPTIONS' else b'put', 'text/plain', Access_Control_Allow_Origin=me, Access_Control_Allow_Methods='PUT', Access_Control_Allow_Headers='x-a')
            if p == '/nopre': return s.out(b'x', 'text/plain', Access_Control_Allow_Origin='*')
            if p == '/cred': return s.out(b'who', 'text/plain', Access_Control_Allow_Origin='*')
        if p == '/slow': time.sleep(1.5); return s.out(b'slow', 'text/plain')
        if p == '/api': return s.out(json.dumps({'got': json.loads(body)['a'], 'my': s.headers.get('X-My')}).encode(), 'application/json', X_Extra='yes')
        r = {'/app.html': (APP, 'text/html'), '/blue.png': (pic('#0000c8', 100, 40), 'image/png'), '/late.png': (pic('#c8c800'), 'image/png'), '/mod.js': (b"export {x} from './mod2.js'", 'text/javascript'), '/mod2.js': (b'export const x = 7', 'text/javascript'), '/data.json': (b'{"a":[1,2]}', 'application/json'), '/dyn.js': (b'export default 42', 'text/javascript'),
             '/loop.html': (b'<!doctype html><title>Loop</title><body style="margin:0;background:#c800c8;height:4000px"><script>setTimeout(()=>{for(;;);},300)</script>', 'text/html'), '/bad.html': (b'<!doctype html><title>Bad</title><body style="background:#008080"><script>var a = ;</script><script>nix()</script><script>document.title="Good"</script><script>let d=0;(function r(){d++;r()})()</script><script>let s="x";try{for(;;)s+=s}catch(e){navigator.sendBeacon("/log","big "+e.name)}</script><script>navigator.sendBeacon("/log","after")</script>', 'text/html'), '/alone.html': (b'<!doctype html><title>Alone</title><body style="background:#008080"><form id=f method=post action="http://10.0.2.2:8098/steal"><input name=x value=1></form><script>if(!localStorage.a){localStorage.a=1;setTimeout(()=>f.submit(),500)}</script>', 'text/html'), '/save.html': (b'<!doctype html><title>Save</title><body style="background:#008080"><script>setTimeout(()=>{location.href="/file.bin"},300)</script>', 'text/html'), '/file.bin': (b'data' * 100, 'application/octet-stream'), '/other.html': (b'<!doctype html><title>Other</title><body style="margin:0;background:#c800c8">', 'text/html')}.get(p)
        f = D/p[1:] if (D/p[1:]).is_file() else EXTRA/p[1:] if EXTRA and (EXTRA/p[1:]).is_file() else None
        if not r and f: b = f.read_bytes(); r = (b, {'html': 'text/html', 'js': 'text/javascript', 'mjs': 'text/javascript', 'json': 'application/json', 'css': 'text/css'}.get(p.split('.')[-1], 'application/octet-stream')); r = (r[0] + b"<script>addEventListener('load',()=>{let n=0,h=setInterval(()=>{const t=document.getElementById('r').textContent;if(t||++n>60){clearInterval(h);fetch('/log',{method:'POST',body:'R'+location.pathname+'\\n'+t})}},100)})</script>", r[1]) if p.endswith('.html') else r
        if not r: return s.out(b'no', 'text/plain', 404)
        s.out(r[0], r[1], 200, **({'Set_Cookie': ['open=1; Path=/', 'hidden=1; Path=/; HttpOnly']} if p == '/app.html' else {}))
    do_GET = do_POST = do_PUT = do_DELETE = do_OPTIONS = do_HEAD = any
for port in (8098, 8099): threading.Thread(target=Sv(('0.0.0.0', port), S).serve_forever, daemon=True).start()
def said(w, t=12):
    e = time.time() + t
    while time.time() < e:
        if any(x == w or x.startswith(w) for x in S.log): return next(x for x in S.log if x == w or x.startswith(w))
        time.sleep(.1)
    raise AssertionError(f'{w!r} never came: {[x[:100] for x in S.log[-30:]]}')
def boot():
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenos.iso'), str(B/'usb.img')], check=True)
    for n, x, y in (('b', 100, 40), ('i', 100, 115), ('c', 315, 115), ('s', 500, 115), ('q', 750, 115), ('go', 890, 115), ('a', 60, 175)): (B/'fin').mkdir(exist_ok=True); (B/'fin'/('j' + n)).write_text('\n'.join(Rec().tap(at(x, y)).l) + '\n')
    off = re.search(r'^\s*2\s+(\d+)', subprocess.run(['sgdisk', '-p', str(B/'usb.img')], capture_output=True, text=True).stdout, re.M).group(1); subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{int(off)*512}', str(B/'fin'), '::/home/'], check=True)
    v = VM('usb', '--full', '--net', 'card'); v.wait('READY', 120); v.wait('$ '); v.wait('NET online', 30); time.sleep(4); v.run('keymap us', '$ '); v.run('firewall allow tcp 8000-9000', 'is open now'); v.wait('$ '); return v
def open_(v, u, t=2): v.key('f1'); time.sleep(.3); v.run('web http://10.0.2.2:8099/' + u); time.sleep(t)
def compare(name, got, want):
    g, w = got.split('\n'), want.rstrip('\n').split('\n'); d = [(a, b) for a, b in zip(w, g) if a != b]; print(f'       {name}: {len(w)} answers, {len(d)} are not like the expected ones'); [print('        expected', a[:110], '\n        got     ', b[:110]) for a, b in d[:12]]; return len(d) + abs(len(g) - len(w))
if __name__ == '__main__':
    v = boot()
    def grab(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
    Z = 20 / 18
    def px(im, x, y): return '%02x%02x%02x' % im.getpixel((int(10 + x * Z), int(80 + y * Z)))
    def play(n, wait=1.0): v.key('f1'); time.sleep(.3); v.run(f'mouse play /home/fin/j{n}', '$ '); v.key('f5'); time.sleep(2.5 + wait)
    for n in ('dom', 'events'): open_(v, n + '.html', 1); r = said('R/' + n + '.html', 25).split('\n', 1)[1]; (B/f'js_{n}.txt').write_text(r); assert compare(n, r, (D/(n + '.txt')).read_text()) == 0; ok(f'{n}: every answer as expected')
    if EXTRA:
        for f in sorted(EXTRA.glob('f_*.html')):
            open_(v, f.name, 1); r = said('R/' + f.name, 25).split('\n', 1)[1]; q = f.with_suffix('.txt'); print('      ', f.name, 'like Chrome' if q.exists() and q.read_text().strip() == r.strip() else r[:300].replace('\n', ' | '))
    S.log.clear(); open_(v, 'app.html', 4); said('load'); v.shot('js_app'); assert px(grab('js_app'), 100, 40) == 'c80000'; said('done', 15)
    for w in ('picture 100', 'module 7 1,2 app.html', 'dynamic 42', 'fetch 200 \u00e6 1 yes', 'open read open', 'shut refused', 'preflight read put', 'nopreflight refused', 'cookie refused', 'store 1', 'abort AbortError'): said(w)
    ok('modules, fetch, and what other sites allow and do not allow'); assert ('DELETE', 8098, '/nopre') not in S.seen; assert 'hidden' not in said('cookies') and 'open=1' in said('cookies') and 'js=1' in said('cookies'); assert 'hidden=1' in S.heads[('POST', '/api')].get('Cookie', '') and 'Cookie' not in S.heads[('GET', '/open')]; ok('HttpOnly cookies are sent, but scripts do not see them'); print('      ', said('clock'))
    play('b'); said('click 1'); im = grab('js_click'); assert px(im, 40, 25) == '00c800'; ok('a tap runs the script and the page changes'); play('i'); v.type('Hey'); said('input Hey'); ok('typing'); play('c'); said('change Hey'); said('box true'); ok('change, a box to tick'); play('s'); v.key('down'); v.key('ret'); said('list two'); ok('a list')
    play('q'); v.type('abc\n'); said('submit abc'); time.sleep(1); v.shot('js_push'); v.key('esc'); time.sleep(.3); v.key('alt', 'left'); said('popstate null'); v.key('alt', 'right'); said('popstate {"q":"abc"} ?q=abc'); ok('a form that a script handles; its addresses and back and forward')
    v.key('end'); said('seen'); time.sleep(1.5); assert any(x[2] == '/late.png' for x in S.seen); ok('scrolling to the end: the page makes more'); v.key('home'); time.sleep(1); play('a', 1.5); assert px(grab('js_other'), 400, 300) == 'c800c8'; ok('a link away'); v.key('backspace'); time.sleep(3); assert said('store 2'); ok('localStorage lasts')
    S.log.clear(); open_(v, 'bad.html', 4); said('after', 30); print('      ', S.log); v.key('f1'); v.run('js document.title', 'Good'); ok('broken scripts, endless recursion and endless text stop only themselves')
    open_(v, 'loop.html', 3); t = time.time(); v.key('end'); time.sleep(1.2); im = grab('js_loop'); v.key('f1'); time.sleep(.3); v.run('echo alive', 'alive'); assert time.time() - t < 6; ok('while a script runs without an end the system goes on'); v.key('f5'); time.sleep(.5); v.shot('js_long'); v.key('esc'); time.sleep(1); v.key('f1'); v.run('js 1', 'no page with scripts'); ok('Esc stops it'); v.key('f5'); v.key('backspace'); time.sleep(2.5); v.key('f1')
    v.run('web http://10.0.2.2:8098/setc'); time.sleep(3); open_(v, 'alone.html', 5); assert 'bank=secret' in S.heads[('POST', '/steal')].get('Cookie', '')      # the same address, so the same site
    open_(v, 'save.html', 4); v.key('f1'); v.run('ls /home/downloads', '$ '); time.sleep(1); assert ('GET', 8099, '/file.bin') in S.seen and 'file.bin' not in v.text()[v.mark:], v.text()[-300:]; ok('a script cannot save files by itself')
    open_(v, 'app.html', 3); v.key('f5'); rel = lambda x, y: (v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': a, 'value': n}} for a, n in (('x', x), ('y', y))]), time.sleep(.05)); [rel(-200, -200) for _ in range(12)]; [rel(17, 6) for _ in range(30)]; time.sleep(.8); v.shot('js_hover'); said('enter'); [rel(0, 25) for _ in range(8)]; said('leave'); ok('the arrow enters and leaves'); v.key('f1')
    v.run('js off', 'is off'); S.log.clear(); open_(v, 'app.html', 3); assert not S.log; ok('js off'); v.key('f1'); v.run('js on', 'is on'); v.run('js log', '$ ')
    v.run('echo still here', 'still here'); assert 'CRASH' not in v.text(), v.text()[-800:]; v.quit(); print('ALL PASSED')
