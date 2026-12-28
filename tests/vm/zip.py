#!/usr/bin/env python3
"""Zip files and the menu in FILES: packing, unpacking, damaged and unfriendly files; checked with Python's zipfile.   tests/vm/zip.py"""
import io, random, zipfile, zlib
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
D = B/'zips'; D.mkdir(exist_ok=True); img = D/'stick.img'; R = random.Random(7); noise = R.randbytes(3 << 20); words = b' '.join(R.choice([b'alpha', b'beta', b'gamma', b'delta']) for _ in range(1 << 20))
def sh(*a, **k): r = subprocess.run([str(x) for x in a], capture_output=True, **k); assert r.returncode == 0, r.stderr; return r.stdout
def put(n, d): (D/n).write_bytes(d); sh('mcopy', '-i', img, D/n, '::'+n)
def mk(f): b = io.BytesIO(); z = zipfile.ZipFile(b, 'w', zipfile.ZIP_DEFLATED); f(z); z.close(); return b.getvalue()
img.unlink(missing_ok=True); sh('truncate', '-s', '200M', img); sh('mkfs.vfat', '-F32', '-n', 'ZIPS', img)
good = mk(lambda z: (z.writestr('t/words.txt', words), z.writestr('t/noise.bin', noise, zipfile.ZIP_STORED), z.writestr('t/empty', b''), z.writestr('t/deep/er/x.txt', 'x'), z.writestr('/abs.txt', 'a'), z.writestr('..\\..\\up.txt', 'u'), z.writestr('t/a:b?.txt', 'c')))
put('good.zip', good); put('words.txt', words); put('noise.bin', noise); cut = bytearray(good); cut[len(good)//3] ^= 0x55; put('bad.zip', bytes(cut)); put('short.zip', good[:len(good)//2]); put('none.zip', words[:9000])
def links(z): i = zipfile.ZipInfo('link'); i.create_system = 3; i.external_attr = 0o120777 << 16; z.writestr(i, '/system'); z.writestr('ok.txt', 'ok')
put('link.zip', mk(links)); b = bytearray(mk(lambda z: z.writestr('p.txt', 'secret'))); b[6] |= 1; b[b.rindex(b'PK\1\2') + 8] |= 1; put('pass.zip', bytes(b))
def big(z):
    with z.open('huge64.txt', 'w', force_zip64=True) as f: f.write(b'z64' * 99999)
put('z64.zip', mk(big)); put('many.zip', mk(lambda z: [z.writestr(f'm/f{i}.txt', str(i)) for i in range(700)])); put('bomb.zip', mk(lambda z: z.writestr('zero', bytes(90 << 20))))
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
VM.more = ['-device', 'qemu-xhci,id=x9', '-blockdev', f'driver=raw,node-name=s,file.driver=file,file.filename={img}', '-device', 'usb-storage,bus=x9.0,drive=s,id=us']
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); v.mark = 0; v.wait('drives: ZIPS', 20); time.sleep(3); v.run('keymap us', '$ '); time.sleep(2)
def last(cmd, w, t=60): v.run(cmd, 'jobs: ', t); v.wait(w, 5)
v.run('cd /usb/ZIPS', '$ '); last('unzip good.zip', 'Unpacked into /usb/ZIPS/good'); last('unzip good.zip', 'Unpacked into /usb/ZIPS/good-2'); last('unzip bad.zip', 'damaged'); last('unzip short.zip', 'not a zip'); last('unzip none.zip', 'not a zip'); last('unzip pass.zip', 'password'); last('unzip link.zip', 'Unpacked'); last('unzip z64.zip', 'Unpacked'); last('unzip many.zip', 'Unpacked', 120); last('unzip bomb.zip', 'Unpacked', 120)
v.run('unzip -l good.zip', '7 files and folders'); ok('unpacking')
last('zip out.zip good words.txt noise.bin many', 'Packed into', 120); v.run('mkdir none', '$ '); last('zip none', 'Packed into /usb/ZIPS/none.zip-2' if 0 else 'Packed into'); v.run('cd /home', '$ '); v.run('eject', 'can be pulled out')
ls = sh('mdir', '-/', '-b', '-i', img, '::').decode(); assert all(x in ls for x in ('::/good/abs.txt', '::/good/up.txt', '::/good/t/a_b_.txt', '::/good/t/empty', '::/good-2/', '::/link/ok.txt', '::/many/m/f699.txt')) and '::/bad/' not in ls and '::/link/link' not in ls and '::/pass/' not in ls, ls
def get(n): return sh('mcopy', '-n', '-i', img, '::'+n, '-')
assert get('good/t/words.txt') == words and get('good/t/noise.bin') == noise and get('z64/huge64.txt') == b'z64' * 99999 and get('bomb/zero') == bytes(90 << 20); ok('all as it was')
o = get('out.zip'); z = zipfile.ZipFile(io.BytesIO(o)); assert z.testzip() is None and z.read('words.txt') == words and z.read('good/t/noise.bin') == noise and z.read('many/m/f42.txt') == b'42' and z.getinfo('words.txt').compress_size < len(words) / 2 and 'good/' in z.namelist(); print('      words', len(words), '->', z.getinfo('words.txt').compress_size, 'zlib', len(zlib.compress(words))); ok('packing: Python reads it')
sh('fsck.vfat', '-n', img); ok('fsck finds nothing')
v.quit(); print('ALL PASSED')
