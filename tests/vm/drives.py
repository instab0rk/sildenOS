#!/usr/bin/env python3
"""USB drives: FAT32 and exFAT, plugged in and pulled out while it runs; what sildenOS writes is checked with fsck and read by other programs.   tests/vm/drives.py
Needs dosfstools, mtools, exfatprogs and sleuthkit."""
import hashlib, random, sys, zipfile
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def sh(*a): return subprocess.run([str(x) for x in a], capture_output=True, text=True)
D = B/'drives'; D.mkdir(exist_ok=True); fat, ex, nt = D/'fat.img', D/'ex.img', D/'nt.img'
def blank(p, mb):
    p.unlink(missing_ok=True); f = open(p, 'wb'); f.truncate(mb << 20); f.close()
# FAT32 in a partition, exFAT without one, one with NTFS, and one with only its mark; and a second drive inside the PC
blank(fat, 300); f = open(fat, 'r+b'); f.seek(446); f.write(bytes([0, 1, 1, 0, 12, 254, 255, 255]) + (2048).to_bytes(4, 'little') + (300 * 2048 - 2048).to_bytes(4, 'little')); f.seek(510); f.write(b'\x55\xaa'); f.close(); assert sh('mkfs.vfat', '-F32', '-n', 'MY STICK', '--offset', '2048', fat, (300 << 10) - 1024).returncode == 0
big = random.Random(5).randbytes(9 << 20); (D/'big.bin').write_bytes(big); (D/'hello.txt').write_text('hello from the host\n')
with zipfile.ZipFile(D/'pack.zip', 'w', zipfile.ZIP_DEFLATED) as z: z.writestr('a/one.txt', 'one\n' * 5000); z.writestr('a/b/Grüße.txt', 'zwei'); z.writestr('../../evil.txt', 'stays here')
m = f'{fat}@@1M'; [sh('mcopy', '-i', m, D/n, '::'+n).check_returncode() for n in ('big.bin', 'hello.txt', 'pack.zip')]
blank(ex, 600); r = sh('mkfs.exfat', '-L', 'BIG DATA', ex); assert r.returncode == 0, r.stderr
blank(nt, 20); f = open(nt, 'r+b'); f.write(b'\xeb\x52\x90NTFS    '); f.seek(510); f.write(b'\x55\xaa'); f.close()
win, inn, vol = D/'win.img', D/'inner.img', D/'vol.img'; (D/'many').write_bytes(b''.join(b'line %d\n' % i for i in range(200000)))
def ntfs(p, mb, label): blank(p, mb); r = sh('mkntfs', '-q', '-F', '-Q', '-C', '-L', label, p); assert r.returncode == 0, r.stderr; [sh('ntfscp', '-f', p, D/a, b).check_returncode() for a, b in (('hello.txt', 'hello.txt'), ('big.bin', 'big.bin'), ('many', 'many lines.txt'))]
ntfs(win, 120, 'WIN STICK'); ntfs(vol, 200, 'STEA'); blank(inn, 420); sh('sgdisk', '-n', '1:2048:+200M', '-t', '1:0700', '-n', '2:0:+100M', '-t', '2:ef00', '-n', '3:0:+100M', '-t', '3:8300', inn).check_returncode()
f = open(inn, 'r+b'); f.seek(1 << 20); f.write(vol.read_bytes()); f.close(); sh('mkfs.vfat', '-F32', '--offset', str(201 * 2048), inn, str(100 << 10)).check_returncode(); sh('mmd', '-i', f'{inn}@@201M', '::EFI').check_returncode(); same = lambda: [hashlib.sha256(p.read_bytes()).hexdigest() for p in (win, inn)]; was = same()
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
VM.more = ['-device', 'qemu-xhci,id=x9', '-object', 'throttle-group,id=slow,x-bps-total=4000000'] + sum([['-blockdev', f'driver=raw,node-name={n},file.driver=file,file.filename={p}', '-blockdev', f'driver=throttle,node-name=s{n},throttle-group=slow,file={n}'] for n, p in (('dfat', fat), ('dex', ex), ('dnt', nt), ('dwin', win))], []) + ['-drive', f'if=none,id=inner,format=raw,file={inn}', '-device', 'nvme,drive=inner,serial=inner']
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(4); v.run('keymap us', '$ '); time.sleep(2)
def plug(n): v.mark = len(v.text()); r = v.cmd('device_add', driver='usb-storage', id='u'+n, drive=n, bus='x9.0'); assert 'error' not in r, r
def pull(n):
    v.mark = len(v.text()); v.cmd('device_del', id='u'+n); time.sleep(1)
part = sys.argv[1:] or ['fat', 'exfat', 'ntfs', 'rest', 'mid']
v.run('drives', 'No USB drive'); ok('none at first')
if 'fat' in part:
    plug('dfat'); v.wait('drives: MY-STICK', 20); v.shot('dr_toast'); v.run('ls /usb/MY-STICK', 'hello.txt'); v.run('cat /usb/my-stick/hello.txt', 'hello from the host'); ok('FAT32 is there by itself')
    v.run('cp /usb/MY-STICK/big.bin /home/big.bin', '$ ', 60); v.run('mkdir /usb/MY-STICK/New', '$ '); v.run('cp /home/big.bin /usb/MY-STICK/New/back.bin', '$ ', 60); v.run('unzip /usb/MY-STICK/pack.zip', 'Unpacked into /usb/MY-STICK/pack', 30)
    v.run('ls /', 'usb/'); v.run('rm -f /usb/MY-STICK', '$ '); v.run('ls /usb', 'MY-STICK'); v.run('eject', 'can be pulled out'); pull('dfat')
    assert sh('mcopy', '-n', '-i', m, '::New/back.bin', D/'back.bin').returncode == 0 and (D/'back.bin').read_bytes() == big; (D/'back.bin').unlink()
    l = sh('mdir', '-/', '-b', '-i', m, '::').stdout; print(l); assert 'one.txt' in l and '::/pack/evil.txt' in l
    p = D/'part.img'; p.write_bytes(fat.read_bytes()[1 << 20:]); r = sh('fsck.vfat', '-n', p); assert r.returncode == 0, r.stdout; p.unlink(); ok('written, ejected, and fsck finds nothing')
if 'exfat' in part:
    plug('dex'); v.wait('drives: BIG-DATA', 20); v.run('cp /src /usb/BIG-DATA/src', '$ ', 120); v.run('cp /src/kernel/fs.c /usb/BIG-DATA/ein-ganz-langer-Name-einer-Datei-die-mehr-als-zwei-Teile-braucht.txt', '$ ')
    if 'fat' in part: v.run('cp /home/big.bin /usb/BIG-DATA/big.bin', '$ ', 60)
    v.run('mv /usb/BIG-DATA/src/kernel /usb/BIG-DATA/moved', '$ ', 60); v.run('rm -f /usb/BIG-DATA/src/live', '$ ', 60); v.run('cat /usb/big-data/moved/fs.c', 'copy_tree'); time.sleep(2); v.run('eject big-data', 'can be pulled out', 20); pull('dex')
    r = sh('fsck.exfat', '-n', ex); print(r.stdout, r.stderr); assert r.returncode == 0 and 'clean' in r.stdout
    fl = sh('fls', '-r', '-p', '-u', '-f', 'exfat', ex).stdout; have = {l.split('\t', 1)[1]: l.split()[1].rstrip(':').split('-')[0] for l in fl.splitlines() if l.startswith('r/r')}
    def cat(n): return subprocess.run(['icat', '-f', 'exfat', str(ex), have[n]], capture_output=True).stdout
    n = 0; src = ROOT/'src'
    for p in (src/'kernel').glob('*.c'): assert cat('moved/'+p.name) == p.read_bytes(), p; n += 1
    assert n > 50 and not any(x.startswith(('src/live', 'src/kernel')) for x in have) and any('zwei-Teile' in x for x in have); assert 'fat' not in part or cat('big.bin') == big; ok(f'exFAT: {n} files are the same, fsck finds nothing')
if 'ntfs' in part:
    plug('dwin'); v.wait('drives: WIN-STICK, 125 MB, NTFS, read-only', 20); v.run('cat /usb/win-stick/HELLO.txt', 'hello from the host'); v.run('cp /usb/WIN-STICK/big.bin /home/big2.bin', '$ ', 60); time.sleep(1); v.mark = len(v.text()); v.run('echo no > /usb/WIN-STICK/no.txt', '$ '); v.run('rm -f /usb/WIN-STICK/big.bin', '$ '); v.run('mkdir /usb/WIN-STICK/x', '$ '); v.run('ls /usb/WIN-STICK', 'big.bin'); assert 'no.txt' not in v.text()[v.mark:].split('ls /usb')[-1]; ok('NTFS on USB is there, and only read')
    m = len(v.text()); v.run('drives', 'Inside this PC'); time.sleep(1); t = v.text()[m:]; assert 'STEA' in t and 'not added' in t and '  2 ' not in t.split('Inside this PC')[1], t; v.run('ls /drives', '$ '); v.run('drives add 1', '/drives/STEA'); time.sleep(1); v.run('ls /', 'drives'); v.run('ls /drives/stea', 'many lines.txt'); v.run('cp "/drives/STEA/many lines.txt" /home/many.txt', '$ ', 60); v.shot('dr_inner'); ok('a drive in the PC, once it is added')
    v.run('eject', 'can be pulled out'); pull('dwin'); plug('dfat'); v.wait('drives: MY-STICK', 20); v.run('cp /home/big2.bin /usb/MY-STICK/n1.bin', '$ ', 60); v.run('cp /home/many.txt /usb/MY-STICK/n2.txt', '$ ', 60); v.run('eject', 'can be pulled out'); pull('dfat'); m = f'{fat}@@1M'
    for a, b in (('n1.bin', 'big.bin'), ('n2.txt', 'many')): sh('mcopy', '-n', '-i', m, '::' + a, D/'x').check_returncode(); assert (D/'x').read_bytes() == (D/b).read_bytes(), b; (D/'x').unlink()
    v.quit(); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); assert 'drives: STEA' in v.text(); v.run('keymap us', '$ '); v.run('cat /drives/STEA/hello.txt', 'hello from the host'); v.run('drives remove STEA', 'no longer in /drives'); v.run('ls /drives', '$ '); v.run('drives', 'not added'); assert same() == was; ok('it is there again after a start, can be taken away, and not a byte on both has changed'); time.sleep(3)
if 'rest' in part:
    plug('dex'); v.wait('drives: BIG-DATA', 20); v.run('cd /usb/BIG-DATA', '$ '); pull('dex'); v.wait('BIG-DATA is gone', 10); v.run('ls /usb', '$ '); v.run('echo alive', 'alive'); ok('pulled out without eject')
    plug('dnt'); v.wait('drives: one with NTFS', 20); v.shot('dr_ntfs'); ok('damaged NTFS is named'); pull('dnt'); plug('dfat'); v.wait('drives: MY-STICK', 20); plug('dex'); v.wait('drives: BIG-DATA', 20); v.run('drives', 'BIG-DATA'); ok('two at once')
    v.run('cp /usb/MY-STICK/big.bin /usb/BIG-DATA/other.bin', '$ ', 60); v.run('unzip /usb/MY-STICK/pack.zip /usb/BIG-DATA/z', 'Unpacked into', 30); v.run('zip /usb/BIG-DATA/n.zip /usb/BIG-DATA/z /usb/MY-STICK/big.bin', 'Packed into', 60); v.run('eject all', 'can be pulled out', 20); assert 'Grüße.txt' in sh('fls', '-r', '-p', '-u', '-f', 'exfat', ex).stdout; r = sh('fsck.exfat', '-n', ex); assert 'clean' in r.stdout, r.stdout; pull('dfat'); pull('dex'); time.sleep(2)
if 'mid' in part:                                                  # a slow drive: everything else goes on; stopped, and pulled out in the middle
    v.run('cd /home', '$ '); v.run('mkdir /home/t', '$ '); [v.run(f'cp /src /home/t/{i}', '$ ', 60) for i in range(2)]; v.run('zip /home/t.zip /home/t /src', 'Packed into', 60); time.sleep(1); v.run('cp /home/t.zip /home/t/3', '$ ', 30)
    for n, name in (('dfat', 'MY-STICK'), ('dex', 'BIG-DATA'))[1 if 'exonly' in part else 0:]:
        v.mark = len(v.text()); r = v.cmd('device_add', driver='usb-storage', id='u'+n, drive='s'+n, bus='x9.0'); assert 'error' not in r, r; v.wait('drives: '+name, 30)
        for how in ('stop', 'pull'):                              # pulled out: one transfer that is under way takes 5 s to give up, the ones after it none (usbguard.c)
            v.run(f'zip /usb/{name}/{how}.zip /home/t', 'in the background', 30); t = time.time(); v.run('echo quick', 'quick\n', 5); print('      echo after %d ms' % ((time.time() - t) * 1000)); v.run('jobs', '%'); v.shot('dr_job')
            if how == 'stop': v.run('jobs stop', 'jobs: ', 20); v.wait('stopped', 5); time.sleep(1); v.run(f'ls /usb/{name}', '$ ')
            else: pull(n); v.wait('jobs: ', 20); time.sleep(3); v.run('echo alive', 'alive')
        assert 'KERNEL PANIC' not in v.text(); ok(f'{name}: stopped, and pulled out in the middle')
v.quit(); print('ALL PASSED')
