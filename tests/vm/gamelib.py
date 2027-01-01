#!/usr/bin/env python3
"""Steam's games on the drive of Windows (src/kernel/gamelib.c, "other drives" in lxfs.c): a second drive in the PC with NTFS, and a small script that pretends to be Steam. It has to find the library and nothing else of the
drive, read and change what it wants, and not a byte on the drive is different afterwards. Needs linux/games.img, ntfs-3g and gdisk."""
import hashlib, random, re, shutil
from vm import *
from ffdisk import put, ok, clean
def sh(*a): subprocess.run([str(x) for x in a], check=True, capture_output=True)
D = B/'gamelib'; D.mkdir(exist_ok=True); vol, inn = D/'vol.img', D/'inner.img'; big = random.Random(3).randbytes(70 << 20); (D/'big').write_bytes(big); (D/'acf').write_text('"AppState" { "appid" "70" }\n'); (D/'small').write_text('from Windows\n'); (D/'secret').write_text('SECRET\n')
for p, n in ((vol, 200), (inn, 220)):
    p.unlink(missing_ok=True); f = open(p, 'wb'); f.truncate(n << 20); f.close()
sh('mkntfs', '-q', '-F', '-Q', '-L', 'SPILL', vol)
T = 'Games/SteamLibrary/steamapps/common/Half Try/'.split('/')
sh('sh', '-c', f'mkdir -p "{D}/mnt"; ntfs-3g "{vol}" "{D}/mnt"'); M = D/'mnt'
try:
    (M/'/'.join(T)).mkdir(parents=True); (M/'Users/me').mkdir(parents=True); G = M/'Games/SteamLibrary'; shutil.copy(D/'secret', M/'Users/me/secret'); shutil.copy(D/'secret', G/'secret'); shutil.copy(D/'acf', G/'steamapps/appmanifest_70.acf'); H = G/'steamapps/common/Half Try'; shutil.copy(D/'big', H/'big.pak'); shutil.copy(D/'small', H/'small.txt'); shutil.copy(D/'small', H/'old.txt')
finally: sh('umount', M)
sh('sgdisk', '-n', '1:2048:+200M', '-t', '1:0700', inn); f = open(inn, 'r+b'); f.seek(1 << 20); f.write(vol.read_bytes()); f.close(); was = hashlib.sha256(inn.read_bytes()).hexdigest()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--net', 'off'); v.wait('READY fresh', 200); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M)[1]; v.type(nr + '\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 300); time.sleep(1); v.quit(); ok('installed')
put('/system/linux/games.img', (ROOT/'linux/games.img').read_bytes())
put('/system/steam.sh', r'''#!/bin/bash
case $1 in -shutdown) pkill -f xev; exit;; esac
echo "in the list: $(grep -c drives/SPILL ~/.local/share/Steam/config/libraryfolders.vdf)"; cd ~/drives/*/steamapps || exit
echo "in $PWD"; ls /drives ..; cat appmanifest_70.acf; cd common/Half*; s=$(date +%s%N); sha256sum < big.pak; echo "read in $((($(date +%s%N) - s) / 1000000)) ms"; cat small.txt; ls
if [ ! -e new.txt ]; then echo from sildenOS >> small.txt; rm old.txt; echo new > new.txt; printf XX | dd of=big.pak bs=1 seek=1000000 conv=notrunc 2>/dev/null; echo '"AppState" { "appid" "70" "more" "1" }' > ../../a.tmp; mv ../../a.tmp ../../appmanifest_70.acf; echo changed; else echo it is the second time; fi
df -k . | tail -1; echo looked; exec xev > /dev/null
'''.encode())
VM.more = ['-drive', f'if=none,id=win,format=raw,file={inn}', '-device', 'nvme,drive=win,serial=win']
v = VM('disk', '--mem', '4400', '--net', 'off'); v.wait('READY', 200); v.run('keymap us', '$ ')
S = '/home/.games/steam/.local/share/Steam/steamrt64'; d = ''
for p in S.split('/')[2:]: d += '/' + p; v.run('mkdir /home' + d, '$ ')
v.run(f'cp /system/steam.sh {S}/steam', '$ '); v.run(f"lx bash -c 'chmod +x {S}/steam; echo it is there'", '\nit is there', 200); time.sleep(2)
v.run('drives', 'not added'); n = re.findall(r'^ *(\d+) .*NTFS', clean(v.text()), re.M)[-1]; v.run('drives add ' + n, 'games of Steam on it', 60); ok('drives add finds them')
def go():
    m = len(clean(v.text())); v.run('steam', None); e = time.time() + 250; now = lambda: clean(v.text())[m:]
    while 'steam: looked\n' not in now() and time.time() < e: time.sleep(.5)
    t = now(); time.sleep(3); v.key('f1'); time.sleep(1); v.run('steam close')
    while 'steam: ended' not in now() and time.time() < e: time.sleep(.5)
    print('\n'.join('       ' + l[:160] for l in t.split('\n') if l.startswith(('steam:', 'programs: /')))); assert 'steam: looked\n' in t and 'steam: ended' in now() and 'CRASH' not in now(); time.sleep(6); return t
h = lambda b: hashlib.sha256(b).hexdigest(); t = go(); assert 'has 1 games' in t and 'in the list: 1' in t and h(big) in t and '"appid" "70"' in t and 'from Windows' in t and 'steam: changed' in t and 'SECRET' not in t and 'secret' not in t and 'Users' not in t; ok('Steam has the library, sees nothing else of the drive, and can change it')
t = go(); b2 = big[:1000000] + b'XX' + big[1000002:]; assert h(b2) in t and '"more"' in t and 'from sildenOS' in t and 'old.txt' not in t and 'new.txt' in t and 'the second time' in t; ok('what it changed is there the next time')
v.run('drives remove ' + n, '$ '); t = go(); assert 'has 1 games' not in t and 'in the list: 0' in t, t[-800:]; ok('without the drive Steam does not hear of the library, so it fetches nothing anew')
v.quit(); assert hashlib.sha256(inn.read_bytes()).hexdigest() == was; ok('not a byte on the drive is different'); print('ALL PASSED')
