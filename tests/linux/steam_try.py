#!/usr/bin/env python3
"""The Linux for Steam alone, in a plain virtual PC (QEMU's microvm, devices like those of src/kernel/vmdev.c), before sildenOS is in between.
tests/linux/steam_try.py test | steam <seconds>       needs /dev/kvm, linux/kernel-steam and linux/steam.img. Pictures and the log go to build/steam"""
import json, os, pathlib, socket, subprocess, sys, threading, time
ROOT = pathlib.Path(__file__).resolve().parents[2]; B = ROOT/'build/steam'; B.mkdir(parents=True, exist_ok=True); app = sys.argv[1]; secs = int(sys.argv[2]) if len(sys.argv) > 2 else 60
disk = B/'home.img'
if not disk.exists():
    with open(disk, 'wb') as f: f.truncate(40 << 30)
q = B/'qmp'; q.unlink(missing_ok=True)
p = subprocess.Popen(['qemu-system-x86_64', '-M', 'microvm,acpi=off,pic=on,pit=on,rtc=on,isa-serial=on', '-enable-kvm', '-cpu', 'host', '-smp', '8', '-m', '7G', '-display', 'none', '-nodefaults', '-no-reboot', '-kernel', str(ROOT/'linux/kernel-steam'),
    '-append', f'console=ttyS0 quiet panic=-1 root=/dev/vda ro rootfstype=squashfs init=/silden/init keymap=us {"app=test" if app == "test" else ""}', '-serial', 'stdio', '-qmp', f'unix:{q},server=on,wait=off',
    '-global', 'virtio-mmio.force-legacy=false', '-drive', f'id=r,file={ROOT}/linux/steam.img,format=raw,if=none,readonly=on', '-device', 'virtio-blk-device,drive=r', '-drive', f'id=d,file={disk},format=raw,if=none,discard=unmap', '-device', 'virtio-blk-device,drive=d',
    '-netdev', 'user,id=n,net=10.77.0.0/24,host=10.77.0.3,dns=10.77.0.1,dhcpstart=10.77.0.50', '-device', 'virtio-net-device,netdev=n', '-device', 'virtio-gpu-device,xres=1600,yres=900', '-device', 'virtio-keyboard-device', '-device', 'virtio-tablet-device', '-device', 'virtio-rng-device'],
    stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
text = []; t0 = time.time()
def read():
    with open(B/'log.txt', 'w') as f:
        for l in p.stdout: l = l.decode('utf8', 'replace').rstrip(); text.append(l); print(f'{time.time() - t0:5.1f}  {l[:220]}', flush=True); f.write(l + '\n'); f.flush()
threading.Thread(target=read, daemon=True).start()
def shot(name):
    s = socket.socket(socket.AF_UNIX); s.settimeout(5); s.connect(str(q)); f = s.makefile('rw'); f.readline()
    for c in ({'execute': 'qmp_capabilities'}, {'execute': 'screendump', 'arguments': {'filename': str(B/name), 'format': 'png'}}): f.write(json.dumps(c) + '\n'); f.flush(); f.readline()
    s.close()
n = 0
for _ in range(6): time.sleep(1); p.stdin.write(b'online\n'); p.stdin.flush()
while time.time() - t0 < secs and p.poll() is None and not any('Kernel panic' in x for x in text[-40:]):
    time.sleep(1)
    if int(time.time() - t0) % 30 == 0:
        try: shot(f's{n}.png'); n += 1
        except OSError: pass
if p.poll() is None:
    try: shot('last.png')
    except OSError: pass
    p.stdin.write(b'off\n'); p.stdin.flush()
    try: p.wait(25)
    except subprocess.TimeoutExpired: p.kill()
print('ended after', int(time.time() - t0), 's')
