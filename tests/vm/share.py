#!/usr/bin/env python3
"""What Firefox and sildenOS have in common: downloads land in /home/downloads, files from /home can be opened and uploaded, and the clipboard goes both
ways. Run it right after tests/vm/firefox.py, which leaves a disk with Firefox on it. Needs root for port 80.    tests/vm/share.py
With /home on STDfs: SIZE=40G for both of them."""
import re, sys, random, http.server, threading, os, urllib.parse
from vm import *
import numpy as np
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
BIG = random.Random(1).randbytes(23_456_789); TXT = 'Blåbær og rømme\nto linjer – "sitat" €\n'.encode(); posted = {}; got = []
PAGE = '''<!doctype html><meta charset=utf-8><title>Test</title><style>body{font:20px sans-serif;background:#0044cc;color:#fff}</style><h1>Page</h1><textarea id=t autofocus rows=4 cols=40>%s</textarea><p><input type=file id=f></p>
<script>t.oninput=()=>fetch('/typed',{method:'POST',body:t.value});f.onchange=()=>fetch('/upload?'+encodeURIComponent(f.files[0].name),{method:'POST',body:f.files[0]});t.focus();</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def out(s, b, t='text/html; charset=utf-8', **h): s.send_response(200); s.send_header('Content-Type', t); s.send_header('Content-Length', str(len(b))); [s.send_header(k.replace('_', '-'), x) for k, x in h.items()]; s.end_headers(); s.wfile.write(b)
    def do_GET(s):
        got.append(s.path); p = s.path.split('?')[0]
        if p == '/big': return s.out(BIG, 'application/octet-stream', Content_Disposition='attachment; filename="big.bin"')
        if p == '/txt': return s.out(TXT, 'application/octet-stream', Content_Disposition="attachment; filename*=UTF-8''bl%C3%A5b%C3%A6r.txt")
        s.out((PAGE % ('' if p == '/empty' else 'Blåbær &amp; rømme\nlinje to €')).encode())
    def do_POST(s): posted[urllib.parse.unquote(s.path)] = s.rfile.read(int(s.headers['Content-Length'])); s.out(b'')
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
LOOK = B/'stdfs_look'; subprocess.run(['gcc', '-DSTDFS_TEST', '-I', str(ROOT/'tests/host'), '-O1', '-w', '-o', str(LOOK), str(ROOT/'tests/host/stdfs_look.c')], check=True); ST = subprocess.run([str(LOOK), str(B/'disk.img'), 'ls'], capture_output=True).returncode == 0; H_ = '/system/t' if ST else '/home'
def read(p): return subprocess.run([str(LOOK), str(B/'disk.img'), 'cat', p], capture_output=True, check=True).stdout if ST and p.startswith('/home') else subprocess.run(['mtype', '-i', disk(), '::' + p], capture_output=True).stdout
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True, env={**os.environ, 'LC_ALL': 'C.UTF-8'})
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def blue(a): return (abs(a - [0, 0x44, 0xcc]).sum(2) < 12).mean()
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.5)
    shot('timeout'); print('\n'.join(l[:200] for l in clean(v.text()).split('\n') if 'CRITICAL' not in l)[-3000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
def term(line, t=20): v.key('f1'); time.sleep(.6); m = len(v.text()); v.run(line, '$ ', t); time.sleep(.3); return clean(v.text()[m:])
def page(p): g = len(got); term('web http://10.0.2.2/' + p); until(lambda: any(x == '/' + p for x in got[g:]), 90, p); until(lambda: blue(shot("sh_" + p)) > .12, 40, p + ' on the screen'); time.sleep(2)
subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/kernel'), str(ROOT/'linux/system.img'), '::/system/linux/'], check=True); [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
put('/system/browser.cfg', b'web=firefox\nstart=on\nwait=150\nshare=home\nhow=vm\n'); subprocess.run(['mdel', '-i', disk(), '::/home/downloads/*'], capture_output=True, input=b''); subprocess.run(['mmd', '-i', disk(), '::/system/t'], capture_output=True, input=b''); put(H_ + '/send meg.txt', TXT); put(H_ + '/two.txt', 'første linje\nandre linje\n'.encode())
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); time.sleep(1); v.run('keymap us', '$ ')
if ST: ok('/home is on STDfs'); [v.run(c, '$ ') for c in ('rm /home/downloads', 'cp "/system/t/send meg.txt" "/home/send meg.txt"', 'cp /system/t/two.txt /home/two.txt')]
print('      ', re.findall(r'firefox: .*', clean(v.text())))
# downloads
page('first'); term('web http://10.0.2.2/txt'); until(lambda: 'blåbær.txt' in term('ls /home/downloads'), 60, 'the small download'); t = term('cat /home/downloads/blåbær.txt'.replace('å', '?').replace('æ', '?')) ; ok('a download is in /home/downloads, with æ and å in its name')
s = time.time(); term('web http://10.0.2.2/big'); until(lambda: 'big.bin' in (t := term('ls /home/downloads')) and 'part' not in t, 120, 'the big download'); print(f'       23 MB after {time.time() - s:.0f} s')
v.key('f5'); time.sleep(1); shot('sh_dl')
# clipboard, Firefox -> sildenOS
page('first'); v.key('f5'); time.sleep(1); v.key('ctrl', 'a'); v.key('ctrl', 'c'); time.sleep(2); v.key('f1'); time.sleep(.5); v.run('edit /home/pasted.txt'); time.sleep(1); v.key('ctrl', 'v'); time.sleep(.4); v.key('ctrl', 's'); time.sleep(1); shot('sh_ed'); t = term('cat /home/pasted.txt').replace('\r', ''); assert 'Blåbær & rømme\nlinje to €' in t, repr(t); ok('copied in Firefox, pasted in the editor, two lines with æ, ø, å and €')
# sildenOS -> Firefox
v.run('edit /home/two.txt'); time.sleep(1); v.key('ctrl', 'a'); v.key('ctrl', 'c'); time.sleep(.5); page('empty'); v.key('f5'); time.sleep(1); time.sleep(4); v.key('ctrl', 'v'); until(lambda: '/typed' in posted, 20, 'the pasted text')
if not posted['/typed']: print('       (empty the first time: the emulated PC was too slow for Firefox, which waits half a second)'); time.sleep(3); v.key('ctrl', 'v'); time.sleep(4)
assert posted['/typed'].decode().rstrip('\n') == 'første linje\nandre linje', posted; ok('copied in the editor, pasted in Firefox'); shot('sh_paste')
v.key('ctrl', 'a'); v.type('second'); v.key('ctrl', 'a'); v.key('ctrl', 'x'); time.sleep(2); v.key('f1'); time.sleep(.5); m = len(v.text()); v.type('echo ['); v.key('ctrl', 'v'); v.type(']\n'); time.sleep(1); assert '[second]' in clean(v.text()[m:]), clean(v.text()[m:]); ok('and back again')
# upload, with the file window
v.key('f5'); time.sleep(.6); v.key('tab'); time.sleep(.3); v.key('spc'); time.sleep(6); shot('sh_pick'); v.type('/home/silden/sildenOS/send meg.txt'); time.sleep(1.5); shot('sh_pick2'); v.key('ret'); until(lambda: '/upload?send meg.txt' in posted, 30, 'the upload'); assert posted['/upload?send meg.txt'] == TXT; ok('a file from /home was uploaded')
# files from sildenOS in Firefox; what sildenOS changes is seen at once
term("echo '<body style=background:#008844>' > /home/x.html"); term('web file:///home/silden/sildenOS/x.html'); until(lambda: (abs(shot('sh_x') - [0, 0x88, 0x44]).sum(2) < 12).mean() > .12, 40, 'a page from /home'); ok('a page made in the terminal opens in Firefox')
t = clean(v.text()); assert 'CRITICAL ERROR' not in t; v.key('f1'); time.sleep(.5); m = len(v.text()); v.run('browser close'); until(lambda: 'is installed, closed' in v.text()[m:], 120, 'closing'); assert 'the program ended (0)' in v.text()[m:]; v.quit()
b = read('/home/downloads/big.bin'); n = next((i for i in range(0, len(BIG), 512) if b[i:i+512] != BIG[i:i+512]), None); assert b == BIG, (len(b), n, BIG.find(b[n:n+16])); assert read('/home/downloads/blåbær.txt') == TXT; ok('the downloads are right, byte for byte')
if ST: c = subprocess.run([str(LOOK), str(B/'disk.img'), 'check'], capture_output=True, text=True); assert c.returncode == 0, c.stdout; ok('STDfs is ' + c.stdout.strip())
print('ALL PASSED')
