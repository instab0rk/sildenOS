#!/usr/bin/env python3
""""update": from a stand-in for GitHub's releases, with its redirects. Builds two later versions of this source, the second with another Linux
image. Needs root for port 80 (plain http, because the pretend server has no certificate; the real one is only reached with https).   tests/vm/update.py"""
import http.server, threading, re, shutil, tempfile, hashlib
from vm import *
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s); T = pathlib.Path(tempfile.mkdtemp(prefix='silden-update.')); import atexit; atexit.register(lambda: shutil.rmtree(T))
V = re.search(r'OS_VERSION "([^"]+)"', (ROOT/'src/kernel/kernel.h').read_text())[1]; a, b = V.split('.'); V1, V2 = f'{a}.{int(b) + 1}', f'{a}.{int(b) + 2}'
def later(v, linux=False):
    W = T/('w' + v); shutil.copytree(ROOT, W, symlinks=True, ignore=lambda d, n: [x for x in n if x in ('build', '.git', '__pycache__')]); (W/'build').mkdir(); shutil.copy(B/'tcc-host', W/'build/tcc-host')
    for f in ('src/kernel/kernel.h', 'src/boot/loader.c'): (W/f).write_text((W/f).read_text().replace(V, v))
    (W/'CHANGES.md').write_text(f'# What is new\n\n## {v}\n- **First** thing of `{v}`.\n- Second thing,\n  on two lines.\n\n## {V}\n- old\n'); (W/'src/live/hello.txt').write_text(v); (W/'linux/gpu.img').write_bytes((ROOT/'linux/gpu.img').read_bytes() + b'\0' * int(v.split('.')[1])); p = W/'programs/NETWORK_TOOL/main.wren'; p.write_text('// from ' + v + '\n' + p.read_text())
    if linux: (W/'linux/steam.img').write_bytes((ROOT/'linux/steam.img').read_bytes() + b'\0' * 4096); (W/'linux/tools.img').write_bytes((ROOT/'linux/tools.img').read_bytes() + b'\0' * 4096); (W/'linux/system.img').write_bytes((ROOT/'linux/system.img').read_bytes() + b'\0' * 4096)
    subprocess.run(['./build.sh'], cwd=W, check=True, stdout=subprocess.DEVNULL); subprocess.run(['tools/release.py', str(T/'rel'/('v' + v))], cwd=W, check=True, stdout=subprocess.DEVNULL)
later(V1); later(V2, True); ok(f'{V1} and {V2} built')
latest = None; bad = cut = ''; got = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        got.append(s.path); m = re.match(r'/releases/latest/download/(.+)', s.path); to = None
        if m and latest: to = f'/releases/download/v{latest}/{m[1]}'
        elif s.path.startswith('/releases/download/'): to = '/asset' + s.path[18:] + '?sp=r&jwt=' + 'x' * 900
        if to: s.send_response(302); s.send_header('Location', to); s.send_header('Content-Length', '0'); s.end_headers(); return
        f = T/'rel'/s.path.split('?')[0][7:]
        if not s.path.startswith('/asset') or not f.exists(): s.send_response(404); s.send_header('Content-Length', '9'); s.end_headers(); s.wfile.write(b'Not Found'); return
        d = f.read_bytes(); s.send_response(200); s.send_header('Content-Type', 'application/octet-stream'); s.send_header('Content-Length', str(len(d))); s.end_headers()
        if bad and f.name.endswith(bad): d = d[:5000] + bytes([d[5000] ^ 1]) + d[5001:]
        if cut and f.name.endswith(cut): s.wfile.write(d[:len(d) // 2]); s.close_connection = True; return
        s.wfile.write(d)
threading.Thread(target=http.server.ThreadingHTTPServer(('0.0.0.0', 80), H).serve_forever, daemon=True).start()
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, d): (B/'put').write_bytes(d); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
def get(p): h = stdfs('cat', p) if p.startswith('/home') else None; return h if h is not None else subprocess.run(['mtype', '-i', disk(), '::' + p], capture_output=True).stdout
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('update', 'This is the USB stick'); v.wait('$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 400); v.wait('$ '); v.quit()
CF = b'from=http://10.0.2.2/releases\nnotify=%s\nlast=%d\n'; put('/system/update.cfg', CF % (b'off', 0)); sha = lambda d: hashlib.sha256(d).hexdigest()
def start(name, ver): v = VM('disk', '--mem', '2000'); v.wait('sildenOS ' + ver, 120); v.wait('READY ' + name, 120); v.wait('NET online', 60); v.run('keymap us', '$ '); return v
def say(line, w='$ ', t=300): m = len(v.text()); v.run(line, w, t); time.sleep(.4); return clean(v.text()[m:])
[subprocess.run(['mdel', '-i', disk(), '::/system/linux/' + n], check=True) for n in ('kernel-nvidia', 'gpu.img')]      # as on a disk from before 1.98
v = start('fresh', V); t = say('update'); assert 'there is no release yet' in t, t; ok('no release yet: says so')
latest = V; (T/'rel'/('v' + V)).mkdir(); (T/'rel'/('v' + V)/'update.txt').write_text((T/'rel'/('v' + V1)/'update.txt').read_text().replace('version=' + V1, 'version=' + V)); t = say('update'); assert 'You have the newest version' in t, t; ok('nothing newer: says so')
latest = V1; say('echo mine > /home/mine.txt'); say('theme nord'); say('echo // my change >> /src/live/web.wren'); say('mkdir /home/programs/NETWORK_TOOL/Data'); say('echo saved > /home/programs/NETWORK_TOOL/Data/x.txt')
t = say('update check'); assert f'Version {V1} is out' in t and f'- First thing of {V1}.' in t and '- Second thing, on two lines.' in t, t; ok('update check: what is new')
before = get(f'/system/boot.cfg'); bad = '.pack'; t = say('update', '(y/n) '); assert 'own changes in /src are not part' in t, t; t = say('y'); assert 'arrived damaged' in t and 'Nothing was changed' in t, t; bad = ''; ok('a damaged download is refused')
cut = '.pack'; say('update', '(y/n) '); t = say('y'); assert 'Nothing was changed' in t and 'cut off' in t, t; cut = ''; ok('so is half a one'); say('update', '(y/n) '); t = say('n'); assert 'Nothing was changed' in t
got.clear(); say('update', '(y/n) '); v.shot('upd1'); t0 = time.time(); t = say('y'); assert f'Version {V1} is ready as snapshot update1' in t, t; assert not any('linux' in g for g in got), got; v.shot('upd2'); ok(f'{V1} installed in {time.time() - t0:.0f} s, without fetching Linux again')
def again(v):                                                            # restarts, and is switched off before sildenOS wakes the other cores: cut off there, it would leave them off
    m = len(v.text()); v.run('reboot'); e = time.time() + 30
    while 'BdsDxe' not in v.text()[m:] and time.time() < e: time.sleep(.05)
    v.quit()
again(v); v = start('update1', V1); t = say('cat /home/mine.txt'); assert 'mine' in t; t = say('theme'); assert '> nord' in t, t; t = say('cat /src/live/hello.txt'); assert V1 in t, t; t = say('diff'); assert 'matches update1' in t, t; ok(f'{V1} runs; files and settings are there')
t = say('git --version'); assert 'type tools install' in t, t; bad = 'tools.1'; t = say('tools install'); assert 'arrived damaged' in t and 'not installed' in t, t; bad = ''; t = say('ls /system/linux'); assert 'tools.new' not in t and 'tools.img' not in t, t
t = say('tools install'); assert 'The tools are ready' in t, t; t = say('git --version', 'ended with 0'); assert 'git version 2.' in t, t; v.wait('$ '); t = say('tools install'); assert 'up to date' in t, t; ok('tools install: refuses a damaged one, then git is there')
t = say('steam old'); assert 'is not installed' in t, t; cut = 'steam.03'; t = say('steam old install', t=400); assert 'Steam was not installed' in t, t; cut = ''; t = say('ls /system/linux'); assert 'steam.new' not in t and 'steam.img' not in t and 'kernel-steam' in t, t
t = say('steam old install', t=400); assert 'Steam is ready to start' in t, t; t = say('steam old install'); assert 'up to date' in t, t; ok('steam install: nothing is left of half a one, then it is there')
v.quit(); assert b'my change' in get('/home/before-upgrade/live/web.wren') and b'saved' in get('/home/programs/NETWORK_TOOL/Data/x.txt') and get('/home/programs/NETWORK_TOOL/main.wren').startswith(f'// from {V1}'.encode()); assert get('/efi/boot/bootx64.efi') == (T/f'w{V1}/build/bootx64.efi').read_bytes() and get('/system/snap/update1/kernel.efi') == (T/f'w{V1}/build/kernel.efi').read_bytes(); assert all(get('/system/linux/' + n) == (T/f'w{V1}/linux'/n).read_bytes() for n in ('kernel-nvidia', 'gpu.img', 'kernel-steam')); ok('own changes to the source are kept aside, saved data stays, the boot manager is the new one')
old = sha(get('/system/linux/system.img')); assert old == get('/system/linux/id').decode(); latest = V2; put('/system/update.cfg', CF % (b'on', 0)); v = start('update1', V1); v.wait(f'update: version {V2} is out', 120); time.sleep(1); v.shot('upd3'); ok('the daily look: says so by itself'); assert b'last=0' not in get('/system/update.cfg')
cut = 'linux.2'; say('update', '(y/n) '); t = say('y'); assert 'Nothing was changed' in t, t; cut = ''; t = say('ls /system/linux'); assert 'system.new' not in t; ok('cut off in the middle of Linux: nothing is left of it')
say('update', '(y/n) '); t = say('y', t=600); assert 'with a new Linux' in t and f'Version {V2} is ready as snapshot update2' in t, t; ok('with another Linux: fetched as well'); say('rollback update1', 'Rolled back'); v.wait('$ '); say('rollback update2', 'Rolled back'); v.wait('$ '); v.quit()
new = (T/f'w{V2}/linux/system.img').read_bytes(); assert get('/system/linux/system.img') == new and get('/system/linux/id').decode() == sha(new); ok('Linux is the new one, byte for byte')
new = (T/f'w{V2}/linux/tools.img').read_bytes(); assert get('/system/linux/tools.img') == new and get('/system/linux/tools.id').decode() == sha(new); ok('and so are the tools')
new = (T/f'w{V2}/linux/steam.img').read_bytes(); assert get('/system/linux/steam.img') == new and get('/system/linux/steam.id').decode() == sha(new); ok("and Steam's Linux")
# the power goes between taking the old Linux away and giving the new one its name
subprocess.run(['mren', '-i', disk(), '::/system/linux/system.img', '::/system/linux/system.ok'], check=True); subprocess.run(['mren', '-i', disk(), '::/system/linux/tools.img', '::/system/linux/tools.ok'], check=True); subprocess.run(['mren', '-i', disk(), '::/system/linux/steam.img', '::/system/linux/steam.ok'], check=True); v = start('update2', V2); t = say('ls /system/linux'); assert 'system.img' in t and 'system.ok' not in t and 'tools.img' in t and 'tools.ok' not in t and 'steam.img' in t and 'steam.ok' not in t, t; say('steam old remove', 'virtual PC? (y/n) '); t = say('y'); assert 'Steam is removed' in t, t; t = say('ls /system/linux'); assert 'steam.i' not in t, t; t = say('git --version', 'ended with 0'); assert 'git version 2.' in t, t; v.wait('$ '); ok('a power cut at the worst moment is put right at the next start')
v.run('rollback update1', 'Rolled back', 60); v.wait('$ '); again(v); v = start('update1', V1); ok('and back to the version before'); v.quit(); print('ALL PASSED')
