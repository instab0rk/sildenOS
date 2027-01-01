#!/usr/bin/env python3
"""steam install when the firmware does not write as it should (seen on a Gigabyte board: "the disk is full", with 32 GB free): once more in small pieces, and when that does not help on /home. The release is a small made-up one,
so nothing is started. Needs root for port 80.   SIZE=60G tests/vm/steamput.py"""
import http.server, threading, hashlib, random, shutil, tempfile, atexit
from ffdisk import *
T = pathlib.Path(tempfile.mkdtemp(prefix='silden-put.')); atexit.register(lambda: shutil.rmtree(T)); V = re.search(r'OS_VERSION "([^"]+)"', (ROOT/'src/kernel/kernel.h').read_text())[1]
sha = lambda d: hashlib.sha256(d).hexdigest(); img = random.Random(1).randbytes((9 << 20) + 777); parts = [img[:5 << 20], img[5 << 20:]]; F = T/'releases/download'/('v' + V); F.mkdir(parents=True)
for i, d in enumerate(parts): (F/f's.{i}').write_bytes(d)
(F/'update.txt').write_text(f'version={V}\ndate=2026-01-01\npack=p 5 {"0" * 64}\nsteam={sha(img)}\n' + ''.join(f'steampart=s.{i} {len(d)} {sha(d)}\n' for i, d in enumerate(parts)))
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(s, *a): super().__init__(*a, directory=str(T))
    def log_message(s, *a): pass
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 200); time.sleep(1); v.quit(); ok('installed')
subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/system/linux'], capture_output=True); put('/system/linux/kernel-steam', b'only a name'); get = lambda p: subprocess.run(['mtype', '-i', disk(), '::' + p], capture_output=True).stdout
[subprocess.run(['mdel', '-i', disk(), '::/system/linux/' + n], capture_output=True) for n in ('steam.img', 'steam.id')]
def start(refuse): put('/system/update.cfg', f'from=http://10.0.2.2/releases\nnotify=off\nlast=0\nrefuse={refuse}\n'.encode()); v = VM('disk'); v.wait('READY', 300); v.wait('NET online', 120); v.wait('$ ', 60); return v
def say(v, c, t=300): m = len(v.text()); v.run(c); v.mark = m + len(c); v.wait('$ ', t); time.sleep(1); return clean(v.text()[m:])
v = start('6,1'); t = say(v, 'steam old install'); assert 'Steam is ready to start' in t and 'error 7, try 1' in t and '/home' not in t, t; t = say(v, 'steam old install'); assert 'up to date' in t, t; v.quit(); assert get('/system/linux/steam.img') == img and get('/system/linux/steam.id').decode() == sha(img); ok('refused once: once more in small pieces, and every byte is right')
subprocess.run(['mdel', '-i', disk(), '::/system/linux/steam.img'], check=True); v = start('6,3'); t = say(v, 'steam old install'); assert 'could not write to the disk at 6 MB (error 7), so it is put on /home' in t and 'Steam is ready to start' in t and 'the disk is full' not in t, t; ok('refused for good: it says why, and /home takes it')
t = say(v, 'steam old install'); assert 'up to date' in t, t; t = say(v, 'ls /home/.steam'); assert 'linux.img' in t and 'linux.new' not in t, t; t = say(v, 'ls /system/linux'); assert 'steam.new' not in t and 'steam.img' not in t, t; t = say(v, 'gpu check'); assert "yes " in [l for l in t.split('\n') if "Steam's Linux" in l][0], t; ok('it counts as installed, and nothing is left of the first try')
v.quit(); assert stdfs('cat', '/home/.steam/linux.img') == img; ok('every byte is right there too'); v = start('0,0'); v.run('steam old remove', 'virtual PC? (y/n) '); t = say(v, 'y'); assert 'Steam is removed' in t, t; t = say(v, 'ls /home/.steam'); assert 'linux.i' not in t, t; ok('steam remove takes it away'); v.quit(); print('ALL PASSED')
