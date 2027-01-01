#!/usr/bin/env python3
"""Steam in the STEAM tab, in the Linux of src/kernel/vm.c. Needs KVM with virtualization inside, linux/kernel-steam and linux/steam.img (linux/steam.sh).
SIZE=60G tests/vm/steam.py [again [image]] [pictures] [game] [proton] [real <seconds>]       without "real" only what it needs is tried: windows, drawing, 32-bit programs, containers. "real" fetches Steam from Valve, "game" leaves the first part out.
"drive": instead, a drive of a Windows PC with a Steam library on it (drives add): Steam finds it, can change what it wants, and not a byte on the drive is different afterwards. Needs ntfs-3g and gdisk.
"pictures": everything that draws with Vulkan takes the way that a graphics card without a screen needs (linux/steam/pictures.c).
"torment": instead, two programs that draw with Vulkan the "pictures" way for 7 minutes, whose windows change their size, are full screen and back, are destroyed, and which are killed. "torment", "proton" and the Direct3D programs need the image with D3D=<folder> linux/steam.sh:
    in the folder d3d64.exe, d3d32.exe (tests/linux/d3d.c) and d3d12.exe (tests/linux/d3d12.c); the rest comes by itself.
"release": instead, "steam install" from the real release of this version, and whether it starts"""
from ffdisk import *
from PIL import Image
K = ROOT/'linux/kernel-steam'; I = ROOT/'linux/steam.img'
def look(v, n): v.shot(n); return len(set(Image.open(B/(n + '.png')).convert('RGB').resize((160, 100)).getdata()))
if 'again' not in sys.argv: prepare('none'); put('/system/linux/linux.cfg', b'append=pictures=1 app=torment\n' if 'torment' in sys.argv else b'append=pictures=1\n' if 'pictures' in sys.argv else b'')
if 'release' in sys.argv:
    v = VM('disk', '--mem', '7000', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('NET online', 60); v.run('keymap us', '$ '); v.run('steam old', 'is not installed'); v.run('steam old install', 'Steam is ready to start', 400); ok('steam install, from GitHub'); time.sleep(1)
    v.run('steam old install', 'up to date', 60); time.sleep(1); v.run('steam old test'); v.wait('containers work', 150); v.wait('vm: Linux has', 60); assert 'vkcube: 0' in clean(v.text()) and 'no disk' not in v.text(); ok('and it starts'); v.quit(); print('ALL PASSED'); sys.exit()
if 'again' not in sys.argv or 'image' in sys.argv:
    for f, n in ((K, 'kernel-steam'), (I, 'steam.img')): subprocess.run(['mcopy', '-o', '-i', disk(), str(f), '::/system/linux/' + n], check=True)
if 'drive' in sys.argv:
    import hashlib, os, random, shutil, struct
    D = B/'games'; shutil.rmtree(D, ignore_errors=True); L = D/'src/SteamLibrary/steamapps'; T = L/'common/Try'; T.mkdir(parents=True); (D/'mnt').mkdir(); R = random.Random(3); run = lambda *a, **k: subprocess.run([str(x) for x in a], check=True, capture_output=True, text=True, **k).stdout
    (L/'appmanifest_77.acf').write_text('"AppState"\n{\n\t"appid"\t\t"77"\n}\n'); (T/'a.txt').write_text('as it was\n'); (T/'gone.txt').write_text('x'); (T/'big.pak').write_bytes(R.randbytes(150 << 20)); [(T/f'part {i}.dat').write_bytes(R.randbytes(R.randrange(90000))) for i in range(700)]
    vol, inn = D/'vol.img', D/'inner.img'; run('truncate', '-s', '400M', vol); run('mkntfs', '-q', '-F', '-Q', '-L', 'STEA', vol); run('ntfs-3g', vol, D/'mnt'); run('cp', '-r', D/'src/SteamLibrary', D/'mnt'); run('umount', D/'mnt')
    b = bytearray(vol.read_bytes()); m = struct.unpack_from('<Q', b, 48)[0] * b[13] * 512 + 3 * 1024; o = m + struct.unpack_from('<H', b, m + 20)[0]                          # as Windows leaves a drive that it wants to repair
    while struct.unpack_from('<I', b, o)[0] != 0x70: o += struct.unpack_from('<I', b, o + 4)[0]
    b[o + struct.unpack_from('<H', b, o + 20)[0] + 10] |= 1; run('truncate', '-s', '402M', inn); run('sgdisk', '-n', '1:2048:+400M', '-t', '1:0700', inn)
    with open(inn, 'r+b') as f: f.seek(1 << 20); f.write(b)
    was = hashlib.sha256(inn.read_bytes()).digest(); want = run('bash', '-c', 'find . -type f | LC_ALL=C sort | xargs -d "\\n" md5sum | md5sum', cwd=D/'src').split()[0]; VM.more = ['-drive', f'if=none,id=inner,format=raw,file={inn}', '-device', 'nvme,drive=inner,serial=inner']
    v = VM('disk', '--mem', '7000', '--kbd', 'ps2'); v.wait('READY', 250); v.wait('$ '); v.run('keymap us', '$ '); v.run('drives', 'not added'); v.run('drives add 1', 'There are games of Steam on it')
    for k in range(2):
        m = len(v.text()); v.run('steam old test'); v.wait('containers work', 200); v.wait('vm: Linux has', 60); t = clean(v.text())[m // 2:]; print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'test: ' in l or 'vm: ' in l or 'drive ' in l or 'ntfs' in l), flush=True); t = clean(v.text()[m:])
        assert 'drive STEA: 1 things' in t and '/home/silden/drives/STEA/SteamLibrary, 1 of them' in t and 'failed' not in t
        if not k: assert want in t
        assert 'as it was' in t and 'changed' in t and 'big.pak' in t and 'gone.txt' not in t.split('changed')[-1]; time.sleep(3); v.key('f1'); time.sleep(2)
    v.quit(); assert hashlib.sha256(inn.read_bytes()).digest() == was; ok('the games are there, changes stay, and the drive is untouched'); print('ALL PASSED'); sys.exit()
v = VM('disk', '--mem', '7000', '--kbd', 'ps2', '--res', '1920x1200'); v.wait('READY', 250); v.wait('$ '); v.run('keymap us', '$ ')
if 'torment' in sys.argv:
    v.run('steam old test')
    try: v.wait('torment done', 540)
    finally: t = clean(v.text()); look(v, 'st_torment'); print('\n'.join('       ' + l[:500] for l in t.split('\n') if 'test: ' in l or 'PANIC' in l or 'CRASH' in l), flush=True)
    assert 'torment: right' in t; ok('two Vulkan programs, tormented'); v.quit(); print('ALL PASSED'); sys.exit()
if 'game' not in sys.argv:
    v.run('steam old test')
    try: v.wait('containers work', 150); v.wait('vm: Linux has', 60)
    finally: t = clean(v.text()); print('\n'.join('       ' + l[:200] for l in t.split('\n') if 'test: ' in l or 'vm: ' in l or 'steam' in l.lower() or 'PANIC' in l or 'CRASH' in l), flush=True); look(v, 'st_test')
    assert 'llvmpipe' in t and 'ld.so' in t and 'vkcube: 0' in t; assert t.count('test: pictures: ') >= 3 and 'us for the X server; sent' in t and not re.search('pictures: .* failed', t), 'pictures.c'; assert 'no disk' not in t and 'making the file system' in t; ok('windows, drawing, 32-bit programs, containers, and a disk that was made'); time.sleep(3)
    v.key('f1'); time.sleep(1); m = len(v.text()); v.run('steam report', '$ '); assert 'not running' in v.text()[m:]; ok('it has ended, and the tab is free')
# a game gets the entire screen and its window fills it; afterwards everything is as before
def corner(v, n): v.shot(n); i = Image.open(B/(n + '.png')).convert('RGB'); return i, len(set(i.crop((0, 6, i.width, 20)).getdata()))
v.run('steam old game'); v.wait('steam: game 77', 90); v.wait('window of the game: ', 40); time.sleep(5); i, top = corner(v, 'st_game'); v.wait('LINUX test: display', 30); time.sleep(1); v.key('ctrl', 'q'); time.sleep(3); assert 'the game is to end' not in v.text(); v.key('meta_l', 'q'); v.wait('test: the game has ended', 15); v.wait('steam: game 0', 20); assert v.text().count('steam: game 77') == 1; time.sleep(3); j, bar = corner(v, 'st_after')
t = clean(v.text()); size = re.findall(r'test: +0x\w+ (?!.*xterm|.*wlroots).*?\s(\d+)x(\d+)\+', t)[-1]; print('       window', size, 'colours in the first line', top, 'and afterwards', bar, *[l[:160] for l in t.split('\n') if 'its screen is' in l or 'window of the game' in l], sep='\n       ')
assert int(size[0]) > 1900 and int(size[1]) > 1150 and top < 4 < bar and len(i.crop((i.width // 2 - 300, i.height // 2 - 300, i.width // 2 + 300, i.height // 2 + 300)).getcolors(1 << 24)) > 500; ok('a game has the entire screen; Start+Q ends it, Ctrl+Q does not, and Steam is there as before')
assert '*STEAM' in [l for l in t.split('\n') if 'windows: ' in l][-1] and 'switched itself off' not in t[t.rindex('steam: game 0'):]
v.wait('test: it hangs', 40); v.key('meta_l', 'q'); time.sleep(6); v.shot('st_hang'); assert 'second game has ended' not in v.text(); v.key('meta_l', 'q'); v.wait('test: the second game has ended', 15); ok('one that hangs: the second time ends it'); v.wait('switched itself off', 60); time.sleep(2); v.key('f1'); time.sleep(1)
if 'proton' in sys.argv:                                                # Windows programs, 64 bits and 32, and Direct3D 11 through Vulkan
    v.run('steam old proton'); t0 = time.time()
    try: v.wait('proton done', 420)
    finally: look(v, 'st_proton'); print('\n'.join('       ' + l[:220] for l in clean(v.text()).split('\n') if 'test: ' in l), f'{int(time.time() - t0)} s', flush=True)
    assert clean(v.text()).count(', right') == 2 + ('test: d3d12.exe' in clean(v.text())); ok('Proton: 64 and 32 bits draw with Direct3D 11, and with Direct3D 12'); v.wait('switched itself off', 60); time.sleep(2); v.key('f1'); time.sleep(1)
if 'real' in sys.argv:
    n = int(sys.argv[sys.argv.index('real') + 1]); t0 = time.time(); v.run('steam old'); k = 0
    while time.time() - t0 < n: time.sleep(20); print(f'       {int(time.time() - t0)} s: {look(v, f"st_{k}")} colours', flush=True); k += 1
    v.key('f1'); time.sleep(1); v.run('steam report', '$ ', 30); time.sleep(3); m = len(v.text()); v.run('steam close'); v.wait('vm: Linux has', 60); print('\n'.join('       ' + l[:220] for l in clean(v.text()).split('\n')[-60:]), flush=True)
v.quit(); print('ALL PASSED')
