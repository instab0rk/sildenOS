#!/usr/bin/env python3
"""NVIDIA's own driver in sildenOS itself (src/kernel/nv.c, nvidia/), without a card: it is loaded, both parts start and end, three times, nothing is left over, and sildenOS goes on. Files that are cut or changed are refused.
Needs nvidia/driver.snv (nvidia/build.sh)"""
import sys; from ffdisk import *
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
D = (ROOT/'nvidia/driver.snv').read_bytes(); bad = bytearray(D); bad[len(D) // 2] ^= 0x55; subprocess.run(['mmd', '-i', E, '::/system/nvidia'], check=True)
def put(n, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', E, str(B/'put'), '::/system/nvidia/' + n], check=True)
put('good', D); put('cut', D[:-50000]); put('bad', bytes(bad)); put('other', b'SNV2' + D[4:]); put('size', D[:8] + b'\xff' * 4 + D[12:])
def out(c, w='$ ', t=60): m = len(v.text()); v.run(c, w, T(t)); time.sleep(1); return clean(v.text()[m:])
v = VM('usb', '--full', '--mem', '4000', '--kbd', 'ps2', *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ ')
out('rm /system/firmware/nvidia/driver.snv'); t = out('gpu native'); assert 'driver.snv is not there' in t, t; ok('without the file: said')
for n, w in (('other', 'is not a driver'), ('size', 'damaged'), ('cut', 'damaged')): out(f'cp /system/nvidia/{n} /system/firmware/nvidia/driver.snv'); t = out('gpu native'); assert w in t and 'It is started' not in t, (n, t)
ok('files that are cut or of another kind are refused')
out('cp /system/nvidia/good /system/firmware/nvidia/driver.snv')
for k in range(3): t = out('gpu native'); print('\n'.join('       ' + l[:180] for l in t.split('\n') if 'nvidia: ' in l or 'driver' in l), flush=True); assert "NVIDIA's driver starts and ends in sildenOS" in t and ', 0 bytes did not come back' in t and 'CRASH' not in t, t
ok('the driver starts and ends in sildenOS, three times'); d = re.search(r'its clock is at (\d+)', v.text()); assert d and abs(int(d[1]) - time.time()) < 15 * 3600, d; ok('it is told the date'); assert out('echo still here').count('still here') >= 2; v.quit(); print('ALL PASSED')
