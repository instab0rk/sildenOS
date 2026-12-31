#!/usr/bin/env python3
"""Keys that come faster than the main core gets round to them (it may be busy with the disk for a moment) go where they belong: F1 and then a word is for the terminal, although Firefox was in
front when the word was typed. Needs the disk that tests/vm/foxdirect.py leaves, and root for port 80.   tests/vm/keyorder.py"""
import http.server, threading, urllib.parse
from vm import *
from ffdisk import clean, put, disk, ok
got = []; PAGE = b'<!doctype html><title>Keys</title><body style="background:#04c"><input id=i autofocus><script>i.oninput=()=>fetch("/typed?"+encodeURIComponent(i.value))</script>'
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s): got.append(s.path); s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(PAGE))); s.end_headers(); s.wfile.write(PAGE)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
def burst(s):
    """all at once: "f1" is pressed and let go, "+shift" only pressed, "-shift" only let go. No more than 16 bytes, which is what a keyboard keeps"""
    v.cmd('input-send-event', events=[{'type': 'key', 'data': {'down': d, 'key': {'type': 'qcode', 'data': k.lstrip('+-')}}} for k in s.split() for d in ([True] if k[0] == '+' else [False] if k[0] == '-' else [True, False])])
def typed(): t = [urllib.parse.unquote(g[7:]) for g in got if g.startswith('/typed?')]; return t[-1] if t else ''
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return ok(what)
        time.sleep(.5)
    v.shot('timeout'); print(clean(v.text())[-1500:]); print('in the page:', repr(typed())); v.quit(); raise SystemExit('FAILED: ' + what)
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 200); v.wait('NET online', 60); v.run('keymap us', '$ ')
def page(n): v.key('f1'); time.sleep(1); v.run(f'web http://10.0.2.2/{n}'); until(lambda: '/' + n in got, 90, f'the page is there ({n})'); time.sleep(6); got.clear()
v.key('f5'); time.sleep(1); v.key('ret'); until(lambda: 'firefox: a picture' in v.text(), 120, 'Firefox is there'); time.sleep(15); page('a')
for i in range(4):                                                      # Firefox' own welcome covers everything the first time: Continue, then the second page
    v.type('q'); time.sleep(3)
    if typed(): break
    v.key('ret'); time.sleep(3); v.key('alt', '2'); time.sleep(3)
until(typed, 5, 'typing arrives in it'); v.key('ctrl', 'a'); time.sleep(.3); v.key('backspace'); time.sleep(1); got.clear()
for i in range(3):
    v.key('f5'); time.sleep(1); m = len(clean(v.text())); burst('f1 e c h o'); time.sleep(1); v.type(f' whole{i}\n'); until(lambda: f'whole{i}' in clean(v.text())[m:], 10, 'F1 and a word at once: the terminal gets the word'); t = clean(v.text())[m:]; assert 'unknown command' not in t and not typed(), (t[-300:], typed())
v.key('f1'); time.sleep(1); burst('f5 h e i'); until(lambda: typed() == 'hei', 10, 'F5 and a word at once: Firefox gets the word')
burst('f5 +shift a -shift b +shift c'); time.sleep(.5); v.type('d'); time.sleep(.3); burst('-shift'); v.type('e'); until(lambda: typed() == 'heiAbCDe', 10, 'Shift is as it was when each letter was pressed')
v.key('caps_lock'); burst('f5 x +shift y -shift'); time.sleep(.5); v.type('z'); until(lambda: typed() == 'heiAbCDeXyZ', 10, 'and so is Caps Lock'); v.key('caps_lock')
v.key('f1'); time.sleep(1); v.run('browser close'); until(lambda: 'firefox: ended' in clean(v.text()), 40, 'Firefox is closed'); time.sleep(2); page('again'); v.type('hello'); until(lambda: typed() == 'hello', 10, 'started with web <address>, the page has the keyboard at once')
v.quit(); print('ALL PASSED')
