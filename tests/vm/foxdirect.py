#!/usr/bin/env python3
"""Firefox without a virtual machine (src/kernel/fox.c, lx.c, lxsock.c, wl.c): installed with the button from a stand-in for Mozilla's server; pages, typing, the wheel, the clipboard, closing,
opening again. Needs root for port 80, and the folder that firefox.py describes.    tests/vm/foxdirect.py <folder> [again: on the disk from last time] [look: only start it and take pictures] [steam: and Steam's test game beside it, needs linux/steam.img]"""
import re, sys, http.server, threading, functools
from vm import *
import numpy as np
from PIL import Image
from ffdisk import disk, put, ok, clean
PAGE = b'<!doctype html><title>Test</title><style>body{font:20px sans-serif;background:#0044cc;color:#fff}</style><h1>Hello from the test page</h1><input autofocus oninput="fetch(\'/typed?\'+encodeURIComponent(value))"><p id=p></p><div style="height:3000px"></div><script>p.textContent=navigator.userAgent;onscroll=()=>fetch("/scroll?"+scrollY);onresize=()=>fetch("/wide?"+innerWidth)</script>'
got = []; F = sys.argv[1]; V = sorted(p.name for p in (pathlib.Path(F)/'pub/firefox/releases').iterdir())[-1]
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_HEAD(s): s.do(True)
    def do_GET(s): s.do(False)
    def do(s, head):
        got.append(s.path)
        if s.path == '/get': s.send_response(302); s.send_header('Location', '/pub/firefox/releases/' + V + '/linux-x86_64/en-US/firefox-' + V + '.tar.xz'); s.end_headers(); return
        if s.path.startswith('/pub'): return super().do_HEAD() if head else super().do_GET()
        b = PAGE; s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); head or s.wfile.write(b)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), functools.partial(H, directory=F)).serve_forever, daemon=True).start()
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def blue(a): return (abs(a - [0, 0x44, 0xcc]).sum(2) < 12).mean()
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(1)
    shot('timeout'); print(clean(v.text())[-4000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
if 'again' not in sys.argv:
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit()
else: [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
put('/system/linux/linux.cfg', b'append=from=http://10.0.2.2/get sums=http://10.0.2.2/pub/firefox/releases\n')
if 'steam' in sys.argv: [subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux'/n), '::/system/linux/' + n], check=True) for n in ('kernel-steam', 'steam.img')]
v = VM('disk', '--mem', '7500' if 'steam' in sys.argv else '4500', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap no-mac' if 'mac' in sys.argv else 'keymap us', '$ '); m = len(v.text()); v.key('f5'); time.sleep(1); shot('fd1'); t0 = time.time(); v.key('ret')
if 'again' not in sys.argv:
    until(lambda: '@progress 4 ' in v.text() or 'downloading' in v.text() or '@failed' in v.text() or got, 60, 'the download starts'); time.sleep(3); shot('fd2')
    until(lambda: 'checksum right' in v.text() or 'failed' in v.text()[m:], 300, 'downloaded'); print('       downloaded and checked after %.0f s' % (time.time() - t0)); t0 = time.time()
if 'look' in sys.argv:
    for i in range(6): time.sleep(10); shot(f'look{i}')
    print(clean(v.text())[-3000:]); v.quit(); raise SystemExit
until(lambda: 'firefox: a picture' in v.text()[m:] or 'firefox: ended' in v.text()[m:], 200, 'a picture'); assert 'firefox: ended' not in v.text()[m:], clean(v.text())[-3000:]; print('      ', re.findall('firefox: a picture.*', v.text())[-1]); ok(f'Firefox {V} runs without a virtual machine'); time.sleep(12); shot('fd3')
if 'mac' in sys.argv: v.key('f1'); time.sleep(1); v.run('keymap us', '$ ')      # Firefox keeps the one it began with
def past(): v.key('f5'); time.sleep(.5); v.key('ret'); time.sleep(2); v.key(*(('ctrl', 'pgdn') if 'mac' in sys.argv else ('alt', '2'))); time.sleep(2)      # Firefox' own welcome covers everything the first time: Continue, then the second page
v.key('f1'); time.sleep(1); v.run('web http://10.0.2.2/page', '$ '); until(lambda: blue(shot('fd4')) > .3 or past(), 90, 'the page from the terminal'); ok('web <address> opens the page')
v.key('f1'); time.sleep(1); [(v.run('web http://10.0.2.2/quick%d' % i), time.sleep(.7), v.key('f1'), time.sleep(.5)) for i in range(3)]; until(lambda: all(any('/quick%d' % i in g for g in got) for i in range(3)), 60, 'three addresses one right after the other'); ok('addresses that come quickly are all opened'); v.run('web http://10.0.2.2/page', '$ '); time.sleep(6)
time.sleep(2); v.type('Hei 123'); until(lambda: any('Hei%20123' in g for g in got), 30, 'typing'); ok('typing arrives')
if 'mac' in sys.argv: [v.key(*k.split('+')) for k in 'alt+8 alt_r+shift+7 grave_accent less alt+4'.split()]; until(lambda: any("%5B%5C%3C%27%E2%82%AC" in g for g in got), 20, "Apple's keys"); ok("Apple's Norwegian keys in Firefox, with both Options"); [v.key('backspace') for i in range(5)]
v.key('ctrl', 'a'); time.sleep(.5); v.key('ctrl', 'c'); time.sleep(1)
for i in range(10): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': 50}}]); time.sleep(.05)
for i in range(5):
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'button': 'wheel-down', 'down': d}}]); time.sleep(.1)
until(lambda: any('/scroll?' in g for g in got), 30, 'scrolling'); ok('the wheel scrolls'); shot('fd5')
def send(*e): v.cmd('input-send-event', events=list(e))
def hold(on): send({'type': 'key', 'data': {'down': on, 'key': {'type': 'qcode', 'data': 'meta_l'}}}); send({'type': 'btn', 'data': {'down': on, 'button': 'right'}})
def pull(x, n):
    for _ in range(n): send({'type': 'rel', 'data': {'axis': 'x', 'value': x}}); time.sleep(.04)
wide = lambda: [int(g.split('?')[1]) for g in got if g.startswith('/wide?')]      # Start and the right button: Firefox follows while the button is still down
k0 = len(wide()); hold(True); pull(-8, 20); shot('fr1'); pull(-8, 20); until(lambda: len(wide()) > k0, 40, 'Firefox follows the mouse'); w1 = wide()[-1]; pull(-8, 30); shot('fr2'); until(lambda: wide()[-1] > w1, 40, 'and goes on following'); shot('fr3'); w1 = wide()[-1]; pull(8, 40); shot('fr4'); until(lambda: wide()[-1] < w1, 40, 'and back'); hold(False); time.sleep(4); shot('fr5'); print('       widths:', wide()[k0:]); ok('it takes on its new size while the mouse still holds its edge')
if 'steam' in sys.argv:                                                 # both at once, each in its window
    m = len(v.text()); f = lambda w: w in clean(v.text()[m:]); win = lambda: [l for l in clean(v.text()).split('\n') if 'windows: ' in l][-1]
    v.key('f1'); time.sleep(1); v.run('steam old game'); until(lambda: f('firefox: a picture'), 90, 'Steam is there'); time.sleep(1); a = shot('fs1'); print('      ', win()); assert ' WEB' in win() and '*STEAM' in win() and blue(a) > .1, blue(a); ok('Steam opens beside Firefox')
    until(lambda: f('steam: game 77') and f('window of the game: '), 90, 'a game'); time.sleep(5); assert blue(shot('fs2')) < .01; v.key('meta_l', 'q'); until(lambda: f('steam: game 0'), 20, 'the game ends'); time.sleep(2); assert blue(shot('fs3')) > .1 and not f('firefox: ended'); ok('a game has the whole screen, Start+Q ends only that, and Firefox is still there')
    until(lambda: f('test: it hangs'), 60, 'the second game'); time.sleep(3); k = len(got); v.key('meta_l', 'f'); time.sleep(2); v.key('f5'); time.sleep(1); assert '*WEB' in win(), win(); v.key('ctrl', 'l'); time.sleep(.5); v.type('10.0.2.2/both\n'); until(lambda: any('/both' in g for g in got[k:]), 30, 'a page while Steam runs'); time.sleep(2); v.type('Zwei'); until(lambda: any('typed?Zwei' in g for g in got[k:]), 30, 'typing while Steam runs'); ok('keys go to the one in front')
    v.key('f6'); time.sleep(1); print('      ', win()); assert '*STEAM' in win(); v.key('meta_l', 'f'); time.sleep(2); [(v.key('meta_l', 'q'), time.sleep(6)) for i in (0, 1)]; until(lambda: f('second game has ended'), 20, 'the hanging one ends'); v.key('f1'); time.sleep(1); v.run('steam close'); until(lambda: f('vm: Linux has'), 60, 'Steam closes'); time.sleep(3); shot('fs4'); assert 'STEAM' not in win() and not f('firefox: ended'); v.key('f5'); time.sleep(1); k = len(got); v.key('ctrl', 'l'); time.sleep(.5); v.type('10.0.2.2/after\n'); until(lambda: any('/after' in g for g in got[k:]), 30, 'Firefox after Steam'); ok('Steam closes, Firefox goes on')
    time.sleep(2); v.type('Hei 123'); time.sleep(1); v.key('ctrl', 'a'); time.sleep(.3); v.key('ctrl', 'c'); time.sleep(1)
v.key('f1'); time.sleep(1); v.type('echo '); v.key('ctrl', 'v'); time.sleep(.5); v.type('\n'); time.sleep(2); print('       clipboard:', 'Hei 123' in clean(v.text())[-300:]); v.run('browser report', 'photo of this', 40); print(clean(v.text())[-3500:])
m = len(v.text()); f = lambda w: w in clean(v.text()[m:]); win = lambda: [l for l in clean(v.text()).split('\n') if 'windows: ' in l][-1]
v.key('f5'); time.sleep(1); v.key('ctrl', 'n'); until(lambda: re.search(r'\*WEB 2\b', win()), 60, 'a second window'); time.sleep(5); shot('fd2w'); print('      ', win()); assert re.search(r' WEB(?= -?\d)', win()), win(); ok('Ctrl+N: a second window of its own')
v.key('meta_l', 'q'); until(lambda: 'WEB 2' not in win(), 30, 'the second window closes'); time.sleep(2); assert not f('firefox: ended') and ' WEB' in win().replace('*', ' '), win(); ok('Start+Q closes only that one')
m = len(v.text()); v.key('f5'); time.sleep(1); v.key('ctrl', 'q'); time.sleep(5); assert 'firefox: ended' not in v.text()[m:]; ok('Ctrl+Q does not'); v.key('f1'); time.sleep(1); v.run('browser close'); until(lambda: 'firefox: ended' in v.text()[m:], 40, 'closing'); print('      ', re.findall('firefox: ended.*', v.text()[m:])); time.sleep(2); shot('fd6'); v.key('f5'); time.sleep(1); ok('browser close closes it')
v.key('ret'); until(lambda: 'firefox: a picture' in v.text()[m:], 90, 'opening again'); print('      ', re.findall('firefox: a picture.*', v.text())[-1]); ok('and Enter opens it again'); v.quit(); print('ALL PASSED')
