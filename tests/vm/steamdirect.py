#!/usr/bin/env python3
"""Steam without a virtual machine (steam direct: src/kernel/linux.c, fox.c, linux/games.sh): installed from a server here that has Valve's list and its first two parts, then Steam's own window about its
update, through labwc and Xwayland. The virtual PC has no internet, so that Steam's servers are not reached: the rest is seen with tests/host/lx_host. Needs linux/games.img, and much time.
   tests/vm/steamdirect.py <folder>        with steam_client_steamrt64 and the two files steam_steamrt_steamrt64.zip.*, sdl3_steamrt_steamrt64.zip.* from Valve, which are never put into the repository"""
import functools, http.server, re, sys, threading
folder = sys.argv.pop(1)
from vm import *
from ffdisk import disk, put, ok, clean
import numpy as np
from PIL import Image
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(s, *a): print('       asked for', s.path, flush=True)
srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(H, directory=folder)); threading.Thread(target=srv.serve_forever, daemon=True).start()
(B/'fwd.py').write_text('''import os, socket, sys, threading
s = socket.create_connection(('127.0.0.1', int(sys.argv[1])))
def up():
    while (d := os.read(0, 65536)): s.sendall(d)
threading.Thread(target=up, daemon=True).start()
while (d := s.recv(65536)):
    while d: d = d[os.write(1, d):]
os._exit(0)
''')      # one for each connection: QEMU itself would make a single one for all of them
VM.more = [*VM.more, '-netdev', f'user,id=n9,restrict=on,guestfwd=tcp:10.0.2.100:80-cmd:python3 {B}/fwd.py {srv.server_port}', '-device', 'virtio-net-pci,netdev=n9']; t0 = time.time()
def said(w): return w in clean(v.text())[m:]
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(1)
    v.shot('timeout'); print(clean(v.text())[-4000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); m = 0; v = VM('usb', '--net', 'off'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit(); ok('sildenOS is installed')
v = VM('disk', '--mem', '4400', '--net', 'off'); v.wait('READY', 120); v.run('keymap us', '$ '); m = len(clean(v.text())); v.run('steam direct'); time.sleep(3); assert said('games.img is not on this disk'); ok('without games.img it says so'); v.run('shutdown', None); time.sleep(8); v.quit()
subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux/games.img'), '::/system/linux/games.img'], check=True); put('/system/linux/linux.cfg', b'steam_from=http://10.0.2.100\n')
v = VM('disk', '--mem', '4400', '--net', 'off'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); m = len(clean(v.text())); v.run('steam direct', None)
def shots():
    v.shot('sd1'); a = np.asarray(Image.open(B/'sd1.png').convert('RGB')).astype(int)
    if (abs(a - (0x38, 0x37, 0x35)).max(2) < 8).sum() > 20000 and not seen: seen.append(1); (B/'sd1.png').replace(B/'steam-window.png'); ok("Steam's own window after %.0f s: build/steam-window.png" % (time.time() - t0))
    return said('steam: ended')
seen = []; until(shots, 330, 'Steam says that there is no internet'); assert said('Startup - Steam Client launched') and said('Steam needs to be online to update') and said('steam: ended (0)'), clean(v.text())[-3000:]; ok('installed and started; without internet it ends by itself, after %.0f s' % (time.time() - t0))
if not seen: print('       its window was not caught in a picture')
m = len(clean(v.text())); v.run('steam direct', None); until(lambda: said('Verifying installation'), 100, 'the second start'); assert not said('asked for'); v.key('f1'); time.sleep(1); v.run('steam close', None); until(lambda: said('steam: ended'), 40, 'closing'); ok('steam close closes it')
time.sleep(2); m = len(clean(v.text())); v.run('steam report', None); time.sleep(2); assert said('not running'), clean(v.text())[m:]; v.quit(); srv.shutdown(); print('ALL PASSED')
