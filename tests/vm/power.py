#!/usr/bin/env python3
"""The processor's speed and heat (src/kernel/power.c): the rule against a laptop made of numbers (power_test.c), then a kernel with a pretend Ryzen
(power_live.h): every thread gets the limit, also those that run Linux; it goes down when it is hot and up again; and a PC that stops while this is
tried for the first time leaves it alone the next time. Needs QEMU with AMD-V as tests/vm/linux.py does."""
import re, shutil, zlib
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run(['gcc', '-w', '-o', str(B/'pt'), str(ROOT/'tests/host/power_test.c'), '-lm'], check=True); r = subprocess.run([str(B/'pt')], capture_output=True, text=True); print(r.stdout, end=''); assert not r.returncode
L = [l for l in (ROOT/'src/build.lst').read_text().split('\n') if l]; flags = ' '.join(l for l in L if l[0] == '-').split(); inc = ['-I'+str(ROOT/'src'/d) for d in ['kernel', 'lib/include', 'vendor/tcc/include', 'vendor/tcc'] + [l[3:] for l in L if l.startswith('+I ')]]
subprocess.run([str(B/'tcc-host'), '-w', '-DPOWER_LIVE', *flags, *inc, '-o', str(B/'power.efi'), *[str(ROOT/'src'/l) for l in L if l[0] not in '-+#']], check=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); shutil.copy(B/'sildenOS.iso', B/'usb.img')
sec = [l for l in subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout.split('\n') if 'First sector' in l][0].split()[2]; img = f'{B/"usb.img"}@@{int(sec)*512}'
k = (B/'power.efi').read_bytes(); (B/'meta.txt').write_text(f'parent=\ndate=2026-01-01 00:00\nnote=power test\nsize={len(k)}\ncrc={zlib.crc32(k):08x}\nstate=good\ntries=0\n')
for f, to in (('power.efi', 'system/snap/fresh/kernel.efi'), ('meta.txt', 'system/snap/fresh/meta.txt')): subprocess.run(['mcopy', '-o', '-i', img, str(B/f), '::/'+to], check=True)
def start(): v = VM('usb', '--full', '--mem', '3000', '--smp', '8,cores=4,threads=2'); v.wait('READY', 200); v.wait('$ '); time.sleep(8); v.run('keymap us', '$ '); return v
def say(line, t=60): m = len(v.text()); v.run(line, '$ ', t); time.sleep(.4); return re.sub('\x01.', '', v.text()[m:])
def load(x): say(f'run /home/load.c {x}')
def limit(): t = say('power'); return float(re.search(r'limit +([\d.]+) GHz', t)[1]), int(re.search(r'processor +(\d+)', t)[1]), t
v = start(); say("echo 'int main(int c, char **v){ *(volatile unsigned char *)0x60010 = atoi(v[1]); *(volatile unsigned char *)0x60011 = c > 2; *(volatile unsigned char *)0x60012 = c > 3; return 0; }' > /home/load.c"); load(0)
t = v.text(); assert 'power: auto, CPPC, levels 16 46 81 166' in t, t[-2000:]; t = say('log may'); n = {int(x) for x in re.findall(r'live: thread (\d+) may do', t)}; assert n == set(range(8)), n; ok('all 8 processor threads got the limit, also those with nothing to do')
time.sleep(15); a, t0, t = limit(); print('      ', ' | '.join(l.strip() for l in t.split('\n')[1:6])); assert 'auto: quick, but cool' in t and ' W, the whole processor' in t; v.shot('power1'); load(100); lo = 9; hi = 0
for i in range(24): time.sleep(5); g, c, t = limit(); lo = min(lo, g); hi = max(hi, c)
ok(f'cool: {a} GHz at {t0} degrees; two minutes of hard work: at most {hi} degrees, down to {lo} GHz'); assert hi <= 74 and lo < a, (hi, lo, a, t); v.shot('power2'); temp = say('temp'); assert ' W, the whole' in temp and 'limit' in temp
load('250 tell'); m = len(v.text()); v.run('cores test', 'all threads', 200); time.sleep(20); g, c, t = limit(); v.run('cores test', 'all threads', 200); time.sleep(2); w = [(int(i), int(x)) for i, x in re.findall(r'live: thread (\d+) may do (\d+)', say('log may'))]
print(f'       much too hot ({c} degrees, {g} GHz): main core', [x for i, x in w if not i], 'others', [x for i, x in w if i]); assert g < 2 and min(x for i, x in w if not i) >= 81 and min(x for i, x in w if i) < 81, w; ok('when it is hot the others get slow, the main core keeps its normal speed')
load(0); time.sleep(60); g, c, t = limit(); assert g >= a - .1, (g, a); ok(f'cooled down: {g} GHz again')
t = say('power quiet'); assert 'quiet: cool and silent' in t; load(100); time.sleep(60); g, c, t = limit(); assert c <= 63, (g, c); ok(f'power quiet: {c} degrees with hard work');
t = say('power full'); assert 'full: as fast' in t and float(re.search(r'limit +([\d.]+)', t)[1]) > 3; ok('power full'); load(0); assert 'usage' in say('power nonsense')
say('power auto'); load('100 tell'); m = len(v.text()); v.run('linux test', '$ ', 200); time.sleep(1); t = v.text()[m:]; w = {}
for i, x in re.findall(r'live: thread (\d+) may do (\d+)', t): w.setdefault(int(i), []).append(int(x))
print('       changes by thread while Linux ran:', {i: len(x) for i, x in sorted(w.items())}); assert sum(len(x) > 2 for i, x in w.items() if i) >= 3, w; load(0); print('      ', 'Linux ran:', 'yes' if 'Linux' in t else t[-300:]); w = [l for l in t.split('\n') if 'crash' in l.lower() or 'EXCEPTION' in l]; assert not w, w; ok('the threads that run Linux follow every change while they work')
# a program made for Linux in sildenOS itself: its thread works on without a pause, and has to follow too. With a film there is a lowest speed as well, but not when it is too hot
load('0 tell film'); time.sleep(4); load('100 tell film'); m = len(v.text()); v.run("lx sh -c 'i=0; while [ $i -lt 1500000 ]; do i=$((i+1)); done; echo counted'", 'counted\n', 300); time.sleep(1); t = v.text()[m:]; w = {}
for i, x, y in re.findall(r'live: thread (\d+) may do (\d+), at least (\d+)', t): w.setdefault(int(i), []).append((int(x), int(y)))
print('       changes while a Linux program ran:', {i: x[:6] for i, x in sorted(w.items())}); assert sum(len(x) > 2 for i, x in w.items() if i) >= 1, t[-1500:]; assert all(y <= x for l in w.values() for x, y in l) and any(y >= 100 for i, l in w.items() if i for x, y in l), w; ok('a Linux program follows every change while it works, and a film has a lowest speed')
load('250 tell film'); time.sleep(60); g, c, t = limit(); print(f'       film, much too hot: {c} degrees, {g} GHz'); t = say('log may'); load(0); time.sleep(20)
t = say('cat /system/power.cfg'); assert 'power=auto' in t and 'state=ok' in t, t; say('echo power=auto > /system/power.cfg'); say('echo state=trying >> /system/power.cfg'); v.quit(); v = start(); t = say('power'); assert 'left alone: the PC stopped' in t, t; ok('stopped while it was tried for the first time: left alone at the next start'); t = say('power auto'); assert 'GHz at the moment' in t, t; ok('and power auto tries again'); v.quit()
print('ALL PASSED')
