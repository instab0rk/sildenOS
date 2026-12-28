#!/usr/bin/env python3
"""From a version before 1.68, where the folder /system was called /silden: its own "update" to this one, back again, and forth.
tests/vm/move.py <a built tree of the older version>   (this tree must be built too)"""
import sys, pathlib, re, time, tempfile, threading, functools, http.server, hashlib, subprocess, shutil
NEW = pathlib.Path(__file__).resolve().parents[2]; sys.path.insert(0, str(pathlib.Path(sys.argv[1]).resolve()/'tests/vm')); sys.dont_write_bytecode = True
from vm import *
def ok(s): print('  ok  ', s, flush=True)
ver = lambda r: re.search(r'OS_VERSION "([^"]+)"', (r/'src/kernel/kernel.h').read_text())[1]; OLD, V = ver(ROOT), ver(NEW); assert OLD != V
T = pathlib.Path(tempfile.mkdtemp(prefix='silden-move.')); import atexit; atexit.register(lambda: shutil.rmtree(T))
rel = T/'releases/download'/('v' + V); subprocess.run(['tools/release.py', str(rel)], cwd=NEW, check=True, stdout=subprocess.DEVNULL); shutil.copytree(rel, T/'releases/latest/download')
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(s, *a): pass
srv = http.server.ThreadingHTTPServer(('0.0.0.0', 443), functools.partial(H, directory=str(T))); threading.Thread(target=srv.serve_forever, daemon=True).start()
def disk(): o = [l for l in subprocess.run(['sgdisk', '-p', str(B/'disk.img')], capture_output=True, text=True).stdout.split('\n') if ' EF00 ' in l][0].split(); return f"{B/'disk.img'}@@{int(o[1])*512}"
def put(p, d): (B/'put').write_bytes(d); subprocess.run(['mcopy', '-o', '-i', disk(), str(B/'put'), '::' + p], check=True)
def get(p): return subprocess.run(['mtype', '-i', disk(), '::' + p], capture_output=True).stdout
def names(): return subprocess.run(['mdir', '-b', '-i', disk(), '::/'], capture_output=True, text=True).stdout
def only(n): t = names(); assert f'::/{n}/' in t and f"::/{'silden' if n == 'system' else 'system'}/" not in t, t
clean = lambda s: re.sub('\x01.', '', s)
def start(name, version): v = VM('disk', '--mem', '2000'); v.wait('sildenOS ' + version, 120); v.wait('READY ' + name, 120); v.wait('NET online', 60); v.run('keymap us', '$ '); return v
def say(line, w='$ ', t=300): m = len(v.text()); v.run(line, w, t); time.sleep(.4); return clean(v.text()[m:])
def again(): v.run('reboot'); time.sleep(3); v.quit()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 400); v.wait('$ '); v.quit(); only('silden')
put('/silden/update.cfg', b'from=http://10.0.2.2:%d/releases\nnotify=off\nlast=0\n' % srv.server_port); big = hashlib.sha256(get('/silden/linux/system.img')).hexdigest()
v = start('fresh', OLD); say('theme nord'); say('alias ll=ls'); say('update', '(y/n) '); t = say('y', t=600); assert f'Version {V} is ready as snapshot update1' in t, t; ok(f'{OLD} installs {V}')
again(); v = start('update1', V); t = say('ls /'); assert 'system' in t and 'silden/' not in t, t; assert '> nord' in say('theme'); t = say('alias'); assert 'll' in t, t; ok(f'{V} starts, the folder is /system, the settings are there')
t = say('cat /silden/boot.cfg'); assert 'default=update1' in t, t; say('echo hello > /silden/x.txt'); assert 'hello' in say('cat /system/x.txt'); ok('the old name leads there too')
say('echo no > /silden/start.log'); again(); only('system'); assert b'no\n' != get('/system/start.log'); assert hashlib.sha256(get('/system/linux/system.img')).hexdigest() == big; ok('on the disk as well, Linux unharmed, the log is protected under both names')
v = start('update1', V); say('rollback fresh', 'Rolled back'); v.wait('$ '); again(); v = start('fresh', OLD); assert '> nord' in say('theme'); t = say('ls /'); assert 'silden/' in t, t; ok(f'back to {OLD}: it finds its folder and the settings')
again(); only('silden'); v = start('fresh', OLD); say('rollback update1', 'Rolled back'); v.wait('$ '); again(); v = start('update1', V); assert '> nord' in say('theme'); say('cat /system/x.txt'); again(); only('system'); ok(f'and to {V} once more')
# the boot manager could not be replaced: the old one starts the new version
old = (ROOT/'build/bootx64.efi').read_bytes(); new = get('/efi/boot/bootx64.efi'); put('/efi/boot/bootx64.efi', old); subprocess.run(['mren', '-i', disk(), '::/system', '::/silden'], check=True)
v = start('update1', V); assert '> nord' in say('theme'); t = say('cat /system/boot.cfg'); assert 'default=update1' in t, t; say('theme amber'); again(); only('silden'); ok('with the boot manager of before: it works with the old name')
put('/efi/boot/bootx64.efi', new); v = start('update1', V); assert '> amber' in say('theme'); again(); only('system'); ok('and the new one puts it right'); print('ALL PASSED')
