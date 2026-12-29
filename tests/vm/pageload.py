"""Firefox opens a page, again and again, each time after a new start of the computer: does it always come?
tests/vm/pageload.py <rounds>   (with the disk that foxspeed.py or ffvideo.py has left)"""
import re, sys, http.server, threading, urllib.parse; sys.argv += ['again']
from vm import *
import ffdisk; from ffdisk import disk, put, clean
got = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s): got.append(s.path); b = b'<!doctype html><body style="background:#04c"><script>fetch("/say")</script>'; s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
for i in range(int(sys.argv[1])):
    subprocess.run(['mdeltree', '-i', disk(), '::/home/.firefox/profile'], capture_output=True); subprocess.run(['mmd', '-i', disk(), '::/home/.firefox/profile'])
    ffdisk.prepare(''); put('/home/.firefox/profile/user.js', b'user_pref("browser.preonboarding.enabled", false); user_pref("termsofuse.bypassNotification", true); user_pref("browser.aboutwelcome.enabled", false);\n'); put('/system/browser.cfg', b'web=firefox\nstart=off\nwait=0\nhow=direct\n'); put('/system/linux/linux.cfg', b'')
    got.clear(); v = VM('disk', '--mem', '4500', '--kbd', 'ps2'); v.wait('READY', 200); v.wait('NET online', 60); v.wait('$ '); t0 = time.time(); v.run('web http://10.0.2.2/page', '$ ')
    while '/say' not in got and time.time() - t0 < 230: time.sleep(.5)
    ok = '/say' in got; print(i, 'page after %.0f s' % (time.time() - t0) if ok else 'STUCK', got[:4], flush=True)
    if not ok: v.shot(f'stuck{i}'); m = len(v.text()); v.key('f1'); time.sleep(1); v.run('browser report', None); time.sleep(12); open(f'build/stuck{i}.txt', 'w').write(clean(v.text()))
    v.quit(); time.sleep(1)
