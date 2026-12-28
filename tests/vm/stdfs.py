#!/usr/bin/env python3
"""STDfs, the file system of /home (src/kernel/stdfs.c, home.c): on a new installation, moving an existing one there, restarts, a damaged partition, upgrading from the stick. What is on the disk
is read from outside with tests/host/stdfs_look.c. The parts "new", "move" and "bad" can run on their own.    tests/vm/stdfs.py [new | move | bad]"""
import re, zlib, struct
from vm import *
def ok(s): print('  ok  ', s, flush=True)
D = B/'disk.img'; L = B/'stdfs_look'; subprocess.run(['gcc', '-DSTDFS_TEST', '-I', str(ROOT/'tests/host'), '-O1', '-w', '-o', str(L), str(ROOT/'tests/host/stdfs_look.c')], check=True)
KIND = bytes([0x53, 0x54, 0x44, 0x66, 0x73, 0, 0x4f, 0x4d, 0x9b, 0x1e, 0x73, 0x69, 0x6c, 0x64, 0x65, 0x6e])
def look(*a): r = subprocess.run([str(L), str(D), *a], capture_output=True); return r.returncode, r.stdout
def clean(): c, o = look('check'); assert c == 0 and b'clean' in o, o; return o.decode().strip()
def gpt():                                                            # both copies, read by the book; gives the partitions
    with open(D, 'rb') as f:
        end = D.stat().st_size // 512 - 1; out = []
        for me in (1, end):
            f.seek(me * 512); h = f.read(512); assert h[:8] == b'EFI PART' and struct.unpack('<Q', h[24:32])[0] == me; z = h[:16] + bytes(4) + h[20:92]; assert zlib.crc32(z) == struct.unpack('<I', h[16:20])[0], 'a head is wrong'
            f.seek(struct.unpack('<Q', h[72:80])[0] * 512); t = f.read(16384); assert zlib.crc32(t) == struct.unpack('<I', h[88:92])[0], 'a list is wrong'; out.append([(t[i:i+16], *struct.unpack('<QQ', t[i+32:i+48])) for i in range(0, 16384, 128) if any(t[i:i+16])])
        assert out[0] == out[1], 'the two lists differ'; p = sorted(out[0], key=lambda x: x[1]); assert all(a[2] < b[1] for a, b in zip(p, p[1:])); return p
def fat(): return f"{D}@@{next(a for k, a, z in gpt() if k != KIND) * 512}"
def start(): v = VM('disk', '--size', '40G'); v.wait('READY', 200); v.wait('$ '); return v
def said(v, c, w='$ ', t=60): n = len(v.text()); v.run(c); time.sleep(.5); v.mark = n + len(c); v.wait(w, t); time.sleep(.2); return re.sub('\x01.', '', v.text()[n:])
def install():
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--size', '40G'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('disks', 'running from this'); v.wait('$ '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1)
    v.run('install', 'cancel): '); v.type(nr + '\n'); v.wait('> '); v.type(f'ERASE {nr}\n'); v.wait('Installed and verified', 300); v.wait('$ '); t = v.text(); v.run('poweroff'); v.p.wait(30); subprocess.run(['mcopy', '-o', '-i', fat(), '-', '::/system/user.cfg'], input=b'lock=0\n', check=True); return t
def new():
    t = install(); assert 'the rest of the disk, with STDfs' in t; p = gpt(); assert len(p) == 2 and p[1][0] == KIND and p[1][2] - p[1][1] > 7 << 21, p; ok('installed: two partitions, ' + clean()); assert b'built-in' in look('ls', '/home/programs')[1]
    v = start(); t = said(v, 'stdfs'); assert 'STDfs, 8.' in t and 'none seen' in t, t; said(v, 'mkdir "/home/documents/Grüße"'.replace('ü', 'u').replace('ß', 's')); said(v, 'echo one two three > /home/documents/Gruse/note.txt'); assert 'one two three' in said(v, 'cat /HOME/Documents/gruse/NOTE.TXT'); said(v, 'cp /src /home/copy', t=90); t = said(v, 'ls /home/copy/kernel'); assert 'stdfs.c' in t; said(v, 'mv /home/copy /home/moved'); said(v, 'rm /home/moved/live'); t = said(v, 'stdfs speed', 'FAT32', 300); print('\n'.join('       ' + l for l in t.split('\n') if 'MB/s' in l)); v.wait('$ '); t = said(v, 'stdfs check', 'files and', 120); assert 'Everything is in order' in t, t; said(v, 'echo the last thing > /home/last.txt'); time.sleep(2.5); v.quit()      # and the plug
    print('      ', clean()); assert look('cat', '/home/last.txt')[1].strip() == b'the last thing'; assert look('cat', '/home/moved/kernel/fs.c')[1] == (ROOT/'src/kernel/fs.c').read_bytes(); assert b'live' not in look('ls', '/home/moved')[1].replace(b'live/x', b'') and look('ls', '/trash')[1].strip(); ok('files, folders, the trash: all of it is there after the plug was pulled')
    v = start(); assert 'the last thing' in said(v, 'cat /home/last.txt'); assert '/live' in said(v, 'trash'); said(v, 'rm /home/moved'); said(v, 'trash empty', 'for good', 60); v.run('reboot'); v.wait('READY', 200); v.wait('$ '); t = said(v, 'ls /home'); assert 'last.txt' in t and 'moved' not in t; v.run('poweroff'); v.p.wait(60); ok('after two restarts, ' + clean())
def strip():                                                          # as an installation from before STDfs
    with open(D, 'r+b') as f:
        end = D.stat().st_size // 512 - 1
        for me in (end, 1): f.seek(me * 512); h = bytearray(f.read(512)); at = struct.unpack('<Q', h[72:80])[0]; f.seek(at * 512); t = bytearray(f.read(16384)); t[128:256] = bytes(128); f.seek(at * 512); f.write(t); h[88:92] = struct.pack('<I', zlib.crc32(t)); h[16:20] = bytes(4); h[16:20] = struct.pack('<I', zlib.crc32(h[:92])); f.seek(me * 512); f.write(h)
    subprocess.run(['mdel', '-i', fat(), '::/system/home.cfg'], check=True)
def move():
    install(); strip(); assert len(gpt()) == 1; big = os.urandom(30_000_000); open(B/'big.bin', 'wb').write(big); subprocess.run(['mmd', '-i', fat(), '::/home/pictures'], check=True); subprocess.run(['mcopy', '-i', fat(), str(B/'big.bin'), '::/home/pictures/Big One.bin'], check=True)
    v = start(); assert 'ordinary folder' in said(v, 'stdfs'); said(v, 'echo before > /home/before.txt'); said(v, 'echo gone > /home/gone.txt'); said(v, 'rm /home/gone.txt'); said(v, 'cp /src/kernel /home/kernel', t=60); v.run('stdfs setup', '(y/n)', 60); v.type('n\n'); v.wait('Nothing was changed'); v.wait('$ '); v.run('stdfs setup', '(y/n)', 60); v.shot('stdfs_setup'); v.type('y\n'); v.wait('Press a key', 200); v.shot('stdfs_done'); v.key('ret'); v.wait('READY', 200); v.wait('$ ')
    assert 'STDfs, 8.' in said(v, 'stdfs'); assert 'before' in said(v, 'cat /home/before.txt'); v.run('stdfs tidy', '(y/n)'); v.type('y\n'); v.wait('Deleted', 60); v.wait('$ '); v.run('poweroff'); v.p.wait(60); assert len(gpt()) == 2; assert look('cat', '/home/pictures/Big One.bin')[1] == big; ok('an existing /home was moved: ' + clean())
    v = VM('usb', '--size', '40G'); v.wait('READY', 120); v.wait('$ '); v.run('upgrade', '(y/n)', 60); v.type('y\n'); v.wait('Done.', 300); v.wait('$ '); v.run('poweroff'); v.p.wait(30); assert b'src' in look('ls', '/home/before-upgrade')[1] or look('ls', '/home/before-upgrade')[1], look('ls', '/home'); v = start(); assert 'before' in said(v, 'cat /home/before.txt'); v.run('poweroff'); v.p.wait(60); ok('upgraded from the stick, ' + clean())
def bad():
    if not D.exists() or len(gpt()) < 2: install()
    at = gpt()[1][1] * 512; f = open(D, 'r+b'); f.seek(at + 8 * 4096); keep = f.read(8 * 4096); f.seek(at + 8 * 4096); f.write(bytes(8 * 4096)); f.flush(); v = start(); assert 'STDfs, 8.' in said(v, 'stdfs'); v.quit(); ok('the heads at the beginning are gone: those at the end do')
    n = gpt()[1][2] - gpt()[1][1] + 1; e = at + n * 512 - 8 * 4096; f.seek(e); k2 = f.read(8 * 4096); f.seek(at + 8 * 4096); f.write(bytes(8 * 4096)); f.seek(e); f.write(bytes(8 * 4096)); f.flush(); v = start(); time.sleep(9); v.shot('stdfs_bad'); t = said(v, 'stdfs'); assert 'could not be opened' in t and 'only the old folder' in t, t; v.quit()
    f.seek(e); f.write(k2); f.flush(); v = start(); assert 'STDfs, 8.' in said(v, 'stdfs'); v.quit(); ok('all of them: it says so, starts anyway, and changes nothing')
p = {'new': new, 'move': move, 'bad': bad}
for k in (sys.argv[1:2] or p): p[k]()
print('ALL PASSED')
