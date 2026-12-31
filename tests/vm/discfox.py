#!/usr/bin/env python3
"""Firefox and Discord at once, each in its own window, and one goes on when the other is closed. On the disk that tests/vm/discord.py leaves; Firefox comes from a stand-in for Mozilla's server.
Needs root for port 80, or another one.   tests/vm/discfox.py <folder as for foxdirect.py> [again: Firefox is there already] [port=<another than 80>] [proxy=<port>]"""
import re, sys, http.server, threading, functools
from vm import *
from ffdisk import disk, put, ok, clean
opt = dict(a.split('=', 1) for a in sys.argv[2:] if '=' in a); got = []; F = sys.argv[1]; V = sorted(p.name for p in (pathlib.Path(F)/'pub/firefox/releases').iterdir())[-1]; t0 = time.time(); P = opt.get('port', '80'); AT = 'http://10.0.2.2' + (':' + P if P != '80' else '')
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_HEAD(s): s.do(True)
    def do_GET(s): s.do(False)
    def do(s, head):
        got.append(s.path)
        if s.path == '/get': s.send_response(302); s.send_header('Location', '/pub/firefox/releases/' + V + '/linux-x86_64/en-US/firefox-' + V + '.tar.xz'); s.end_headers(); return
        if s.path.startswith('/pub'): return super().do_HEAD() if head else super().do_GET()
        b = b'<!doctype html><body style="background:#04c;color:#fff"><h1>Firefox ' + s.path.encode() + b'</h1>'; s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); head or s.wfile.write(b)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', int(P)), functools.partial(H, directory=F)).serve_forever, daemon=True).start()
def said(w): return w in clean(v.text())[m:]
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): ok('%s (%d s)' % (what, time.time() - t0)); return
        time.sleep(1)
    v.shot('timeout'); print(clean(v.text())[-4000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
def run(s): v.key('f1'); time.sleep(1); v.run(s); time.sleep(1)
def mark(): global m; m = len(clean(v.text()))
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
put('/system/linux/linux.cfg', ('append=from=%s/get sums=%s/pub/firefox/releases\n' % (AT, AT) + ('discord=--proxy-server=http://10.0.2.2:%s\n' % opt['proxy'] if 'proxy' in opt else '')).encode())
v = VM('disk', '--mem', '4400', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); [v.run('firewall allow tcp ' + p, '$ ') for p in (P, opt.get('proxy', P)) if p != '80']; mark(); v.key('f5'); time.sleep(1); v.key('ret')
until(lambda: said('firefox: a picture'), 330, 'Firefox is there'); run('discord'); until(lambda: said('discord: a picture'), 200, 'Discord too'); time.sleep(5); v.shot('df1')
run(f'web {AT}/one'); until(lambda: '/one' in got, 200, 'Firefox opens a page beside Discord'); time.sleep(4); v.shot('df2')
run('browser close'); until(lambda: said('firefox: ended'), 40, 'Firefox is closed'); time.sleep(3); assert not said('discord: ended'); v.shot('df3'); run('discord report'); time.sleep(3)
mark(); run(f'web {AT}/two'); until(lambda: '/two' in got, 200, 'Firefox again, Discord went on'); assert not said('discord: ended'); time.sleep(3); v.shot('df4')
mark(); run('discord close'); until(lambda: said('discord: ended'), 40, 'Discord is closed'); assert not said('firefox: ended'); run(f'web {AT}/three'); until(lambda: '/three' in got, 150, 'and Firefox goes on'); v.shot('df5'); v.quit(); print('ALL PASSED')
