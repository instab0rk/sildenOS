#!/usr/bin/env python3
"""Discord's own program without a virtual machine (src/kernel/fox.c, lx*.c, wl.c, linux.c): installed with the button from Discord's servers, its window with the login page, typing, the clipboard, closing. Nobody
signs in. Needs the internet and much time: QEMU without KVM is 10 to 30 times slower than a PC.
   tests/vm/discord.py [again: on the disk from last time, with what has been built since] [install: only that] [ca=<file.img>: another system.img, for a network that has certificates of its own]
   [pki=<folder>: the same for Discord itself, a .pki/nssdb with cert9.db, key4.db, pkcs11.txt] [proxy=<port>: through one on this PC] [res=1280x800] [qr: the code has to be there]"""
import re, sys
from vm import *
from ffdisk import disk, put, ok, clean
import numpy as np
from PIL import Image
PKI = 'cert9.db', 'key4.db', 'pkcs11.txt'; opt = dict(a.split('=', 1) for a in sys.argv[1:] if '=' in a); t0 = time.time()
def shot(n): v.shot(n); return np.asarray(Image.open(B/f'{n}.png').convert('RGB')).astype(int)
def said(w): return w in clean(v.text())[m:]
def until(f, t, what):
    e = time.time() + t; i = 0
    while time.time() < e:
        if f(): return
        time.sleep(1); i += 1
        if i % 20 == 0: shot('dc_last'); print('       %4.0f s' % (time.time() - t0), clean(v.text())[-160:].replace('\n', ' | '), flush=True)
    shot('timeout'); print(clean(v.text())[-5000:]); v.quit(); raise SystemExit('TIMEOUT: ' + what)
if 'again' not in sys.argv:
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb'); v.wait('READY fresh', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('install', 'cancel): '); nr = re.search(r'^  (\d+)\s+NVMe', v.text(), re.M).group(1); v.type(nr+'\n'); v.wait('ERASE'); time.sleep(.5); v.type(f'ERASE {nr}\n'); v.wait('reboot.', 120); time.sleep(1); v.quit(); ok('sildenOS is installed')
else: [put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
if 'ca' in opt: subprocess.run(['mcopy', '-o', '-i', disk(), opt['ca'], '::/system/linux/system.img'], check=True)
if 'pki' in opt: [put('/system/pki-' + n, (pathlib.Path(opt['pki'])/n).read_bytes()) for n in PKI]
put('/system/linux/linux.cfg', ('discord=--proxy-server=http://10.0.2.2:%s\n' % opt['proxy'] if 'proxy' in opt else '\n').encode())
v = VM('disk', '--mem', '4400', *(['--res', opt['res']] if 'res' in opt else []), '--kbd', 'ps2'); v.wait('READY', 120); v.wait('NET online', 60); v.run('keymap us', '$ '); 'proxy' in opt and v.run('firewall allow tcp ' + opt['proxy'], '$ ')
if 'pki' in opt:
    v.run('mkdir /home/.discord'); time.sleep(1); v.run('mkdir /home/.discord/.pki'); time.sleep(1); v.run('mkdir /home/.discord/.pki/nssdb'); time.sleep(1); [(v.run(f'cp /system/pki-{n} /home/.discord/.pki/nssdb/{n}'), time.sleep(1.5)) for n in PKI]
m = len(clean(v.text())); t0 = time.time(); v.run('discord'); time.sleep(3); shot('dc1')
if 'again' not in sys.argv or 'install' in sys.argv:
    v.key('ret'); time.sleep(20); shot('dc2'); until(lambda: said('discord: version') or said('discord: a picture') or said('ended') or said('failed'), 520, 'Discord is installed'); print('       installed after %.0f s' % (time.time() - t0)); shot('dc3')
    if 'install' in sys.argv: print(clean(v.text())[-1500:]); v.run('discord close'); time.sleep(8); v.run('shutdown'); time.sleep(10); v.quit(); raise SystemExit
else: v.key('ret')
until(lambda: said('discord: a picture'), 300, 'a picture'); ok('a picture after %.0f s' % (time.time() - t0)); shot('dc4')
until(lambda: said('remote-auth-gateway') or 'connecting to wss' in v.text(), 500, 'the login page'); time.sleep(15); shot('dc5'); ok('the login page after %.0f s' % (time.time() - t0))
v.type('hello-Layer'); time.sleep(8); shot('dc6'); v.key('ctrl', 'a'); time.sleep(1); v.key('ctrl', 'c'); time.sleep(3); v.key('f1'); time.sleep(1); v.type('echo '); v.key('ctrl', 'v'); time.sleep(.5); v.type('\n'); time.sleep(2); assert re.search(r'echo hello-Layer\s+hello-Layer', clean(v.text())[m:]); ok('typing, and copying to the terminal'); shot('dc7')
def go(dx, dy):
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': a}}, {'type': 'rel', 'data': {'axis': 'y', 'value': b}}]); dx -= a; dy -= b; time.sleep(.02)
def qr(): a = shot('dc8'); w = a.shape[1]; return (a[:, w // 2:].min(axis=2) > 250).sum() > 6000
if 'qr' in sys.argv: until(qr, 90, 'the code for the phone'); ok('the code for the phone is drawn')
# its own cross only hides it: the tab goes out of sight, and discord brings it back
W = shot('dc8').shape[1]; windows = lambda: re.findall(r'windows: (.*)', clean(v.text()))[-1]; go(W + 400, -1500); go(-27, 56); time.sleep(1); [(v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': d, 'button': 'left'}}]), time.sleep(.2)) for d in (True, False)]
until(lambda: 'DISCORD' not in windows(), 40, 'its window hides'); ok('the cross hides it'); v.key('f1') if 'terminal' not in windows() else 0; n = len(v.text()); v.run('discord'); until(lambda: 'DISCORD' in windows() and re.search('Quitting secondary', v.text()[n:]), 90, 'it comes back'); time.sleep(8); shot('dc9'); ok('and discord brings it back'); v.key('f1'); time.sleep(1)
v.run('discord report', None); time.sleep(3); print(clean(v.text())[-2500:]); v.run('discord close'); until(lambda: said('discord: ended'), 40, 'closing'); ok('discord close closes it'); v.quit(); print('ALL PASSED')
