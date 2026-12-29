#!/usr/bin/env python3
"""Firefox inside its own small Linux ("browser how vm"). The WEB tab: installing Firefox with the button, from a stand-in for Mozilla's server; starting it behind the splash screen; pages, links from the
terminal, files that stay; closing. Needs root for port 80, QEMU as tests/linux_tab.py says, and a folder with pub/firefox/releases/<v>/linux-x86_64/en-US/firefox-<v>.tar.xz
and SHA256SUMS.    tests/vm/firefox.py <folder> [steps]"""
import re, sys, http.server, threading, functools
from vm import *
import numpy as np
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
PAGE = b'<!doctype html><title>Test</title><style>body{font:20px sans-serif;background:#0044cc;color:#fff}</style><h1>Hello from the test page</h1><input autofocus oninput="fetch(\'/typed?\'+encodeURIComponent(value))"><p id=p></p><div style="height:3000px"></div><script>p.textContent=navigator.userAgent;onscroll=()=>fetch("/scroll?"+scrollY)</script>'
got = []
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_HEAD(s): s.do(True)
    def do_GET(s): s.do(False)
    def do(s, head):
        got.append(s.path)
        if s.path == '/get': s.send_response(302); s.send_header('Location', '/pub/firefox/releases/' + V + '/linux-x86_64/en-US/firefox-' + V + '.tar.xz'); s.end_headers(); return
        if s.path.startswith('/pub'): return super().do_HEAD() if head else super().do_GET()
        b = PAGE; s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); head or s.wfile.write(b)
V = sorted(p.name for p in (pathlib.Path(sys.argv[1])/'pub/firefox/releases').iterdir())[-1]
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), functools.partial(H, directory=sys.argv[1])).serve_forever, daemon=True).start()
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def blue(a): return (abs(a - [0, 0x44, 0xcc]).sum(2) < 12).mean()
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(1)
    shot('timeout'); print('\n'.join(l[:200] for l in clean(v.text()).split('\n') if 'CRITICAL' not in l and 'WARNING' not in l)[-3000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit()
(B/'l.cfg').write_text('append=from=http://10.0.2.2/get sums=http://10.0.2.2/pub/firefox/releases\n'); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'l.cfg'), '::/system/linux/linux.cfg'], check=True); (B/'b.cfg').write_text('how=vm\n'); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'b.cfg'), '::/system/browser.cfg'], check=True)
O = ['--mem', '4500', '--kbd', 'ps2']
v = VM('disk', *O); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); v.key('f5'); time.sleep(2); shot('ff1')
v.key('ret'); until(lambda: '@progress 4 ' in v.text(), 90, 'the download starts'); time.sleep(3); shot('ff2'); until(lambda: f'@firefox {V}' in v.text() or '@failed' in v.text(), 400, 'installed'); assert '@failed' not in v.text() and 'checksum right' in v.text(), clean(v.text())[-2000:]; ok(f'the button fetches, checks and unpacks Firefox {V}')
until(lambda: shot('ff3')[60:1040, 10:1900].std() > 3 and 'ready after' in v.text() and '00' not in v.text()[-1:], 60, 'a picture'); time.sleep(45); shot('ff3')
def past(): v.key('ret'); time.sleep(1); v.key('alt', '2'); time.sleep(1)                # Firefox' own welcome covers everything the first time: Continue, then the second page
v.key('f1'); time.sleep(1); v.run('web http://10.0.2.2/page', '$ '); until(lambda: blue(shot('ff4')) > .3 or past(), 90, 'the page from the terminal'); ok('web <address> opens the page in Firefox'); print('      ', re.findall(r'GET|/page', ' '.join(got))[:1])
time.sleep(3); v.type('Hei 123'); until(lambda: any('Hei%20123' in g for g in got), 20, 'typing'); ok('typing arrives')
def qk(k, d): v.cmd('input-send-event', events=[{'type': 'key', 'data': {'down': d, 'key': {'type': 'qcode', 'data': k}}}]); time.sleep(.25)
qk('ctrl', True); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': 3000}}, {'type': 'rel', 'data': {'axis': 'y', 'value': -3000}}]); time.sleep(.6)
for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'left', 'down': d}}]); time.sleep(.2)
time.sleep(1.5); shot('ff_ctrl'); qk('ctrl', False); v.key('esc'); time.sleep(1); [(v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': -40}}, {'type': 'rel', 'data': {'axis': 'y', 'value': 20}}]), time.sleep(.03)) for i in range(20)]; v.type('xyz'); until(lambda: any('xyz' in g for g in got), 15, 'Ctrl was let go while a window was in front'); ok('Ctrl, let go while a window of sildenOS is in front, does not hang')
for i in range(3): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'y', 'value': 40}}]); time.sleep(.1)
for i in range(5):
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'wheel-down', 'down': d}}]); time.sleep(.1)
until(lambda: any('/scroll?' in g for g in got), 30, 'scrolling'); ok('the wheel scrolls'); v.key('f1'); time.sleep(1); v.run('linux status', 'ready for', 30); time.sleep(.5); print('      ', re.search(r'.*of at most.*', clean(v.text())).group(0)); v.wait('$ ')
v.run('browser boot on', '$ '); [v.run(f"echo '{l}' {'>>' if i else '>'} /system/browser.cfg", '$ ') for i, l in enumerate(('start=on', 'wait=150', 'how=vm'))]; m = len(v.text()); v.run('reboot'); v.wait('READY', 200); t = clean(v.text()[m:]); print('      ', re.findall(r'firefox: .*', t)); assert 'Exception Type' not in t and 'firefox: a picture' in t, t[-3000:]; ok('after a restart Firefox is ready behind the splash screen'); v.wait('$ '); time.sleep(2); a = shot('ff5')
v.key('f5'); until(lambda: blue(shot('ff6')) > .3, 60, 'the pages of last time'); ok('with the pages of last time')
m = len(v.text()); v.key('ctrl', 'q'); time.sleep(3); shot('ff7'); until(lambda: 'switched itself off' in v.text()[m:], 40, 'closing'); time.sleep(5); shot('ff8'); ok('closing Firefox switches Linux off'); v.key('ret'); time.sleep(1); until(lambda: '@firefox' in v.text()[m:], 60, 'opening again'); ok('Enter opens it again')
v.quit(); print('ALL PASSED')
