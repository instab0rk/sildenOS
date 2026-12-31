#!/usr/bin/env python3
"""The proper end of the Linux with the NVIDIA card (linux/gpu/end), with a stand-in for NVIDIA's driver in the real kernel-nvidia, the real gpu.img and the real linux/steam.img; without sildenOS, KVM or a card.
First everything that linux/gpu calls has to be in Steam's Linux. Then the driver has to let go of the card, and when a program keeps the card for good, that has to be said. About a minute.
    tests/linux/gpu_end.py <kernel source, set up like in linux/build.sh ... nvidia, after make modules_prepare>"""
import os, pathlib, re, subprocess, sys, tempfile, threading, time
R = pathlib.Path(__file__).resolve().parent.parent.parent; L = R/'linux'; W = pathlib.Path(tempfile.mkdtemp()); run = lambda *a, **k: subprocess.run([str(x) for x in a], check=True, stdout=subprocess.PIPE, **k).stdout
MODULE = r"""/* stands in for NVIDIA's driver: the same name and numbers, held by whoever has /dev/nvidia0 open, and slow to go */
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/delay.h>
static const struct file_operations f = { .owner = THIS_MODULE };
static int __init in(void) { pr_info("NVRM: stand-in loaded\n"); return register_chrdev(195, "nvidia", &f); }
static void __exit out(void) { unregister_chrdev(195, "nvidia"); msleep(3000); pr_info("NVRM: stand-in has shut the card down\n"); }
module_init(in); module_exit(out); MODULE_LICENSE("GPL");
"""
LIB = r"""/* stands in for libnvidia-ml: keeps the card open, like the real one */
#include <fcntl.h>
#include <string.h>
static unsigned long long e; typedef void *D; typedef unsigned U;
int nvmlInit_v2(void) { return open("/dev/nvidia0", O_RDWR) < 0; } int nvmlDeviceGetHandleByIndex_v2(U i, D *d) { *d = &e; return 0; }
int nvmlDeviceGetTemperature(D d, int s, U *v) { *v = 35; return 0; } int nvmlDeviceGetFanSpeed(D d, U *v) { *v = 0; return 0; } int nvmlDeviceGetPowerUsage(D d, U *v) { *v = 17000 + ++e % 90; return 0; }
int nvmlDeviceGetPowerManagementLimit(D d, U *v) { *v = 250000; return 0; } int nvmlDeviceGetPowerManagementLimitConstraints(D d, U *a, U *b) { *a = 250000; *b = 360000; return 0; }
int nvmlDeviceGetClockInfo(D d, int s, U *v) { *v = 180; return 0; } int nvmlDeviceGetUtilizationRates(D d, U *v) { v[0] = v[1] = 0; return 0; } int nvmlDeviceGetTotalEnergyConsumption(D d, unsigned long long *v) { *v = e * 17; return 0; }
"""
SMI = r"""#!/bin/sh
exec 9<>/dev/nvidia0 || exit 9
case "$*" in *query*) echo Stand-in, 1 ;; "-q -d"*) echo "    GPU Shutdown Temp : 101 C"; echo "    Min Power Limit : 250 W" ;; *) echo done ;; esac
"""
have = {l.split('squashfs-root/')[1].split()[0].split('/')[-1] for l in run('unsquashfs', '-ll', L/'steam.img').decode().split('\n') if re.search(r'squashfs-root/(usr/)?s?bin/', l)}
KNOWN = 'rmmod modprobe insmod lsmod awk sed dd ldconfig setpriv pgrep mount umount mknod seq timeout dmesg grep tail head cat chmod chown mkdir rm mv cp sync stty python3 bash curl sha256sum tar xz find ln stat lsof fuser ps readlink touch cut tr'.split()
for f in ('init', 'end', 'install', 'load'):
    t = re.sub(r"<<'P'.*?\nP\n", '\n', '\n'.join(re.sub(r'(^|\s)#.*', '', l) for l in (L/'gpu'/f).read_text().split('\n')), flags=re.S); m = [c for c in KNOWN if re.search(rf'(^|[\s(|;&]){c}\s', t) and c not in have]; assert not m, f'linux/gpu/{f} calls {m}, which Steam\'s Linux does not have'
print('  ok   everything that linux/gpu calls is there', flush=True)
(W/'m').mkdir(); (W/'m/nvidia.c').write_text(MODULE); (W/'m/Makefile').write_text('obj-m := nvidia.o\n'); run('make', '-C', sys.argv[1], f'M={W}/m', 'KBUILD_MODPOST_WARN=1', 'modules', stderr=subprocess.DEVNULL)
V = re.search(r'VERSION=(\S+)', (L/'gpu/sum').read_text())[1]; T = W/'d/.nvidia'/V/'tree/usr'; (T/'bin').mkdir(parents=True); (T/'lib/x86_64-linux-gnu').mkdir(parents=True); (T.parent.parent/'complete').write_text(''); (T/'bin/nvidia-smi').write_text(SMI); (T/'bin/nvidia-smi').chmod(0o755)
(W/'l.c').write_text(LIB); run('gcc', '-shared', '-fPIC', '-w', '-o', T/'lib/x86_64-linux-gnu/libnvidia-ml.so.1', W/'l.c'); run('mkfs.ext4', '-q', '-F', '-d', W/'d', W/'d.img', '64M')
def file_(name, d=b'', mode=0o100755): f = [900, mode, 0, 0, 1, 0, len(d), 0, 0, 0, 0, len(name) + 1, 0]; h = b'070701' + b''.join(b'%08X' % x for x in f) + name.encode() + b'\0'; h += b'\0' * (-len(h) % 4); return h + d + b'\0' * (-len(d) % 4)
def go(name, busy):
    b = (L/'gpu.img').read_bytes(); b += b'\0' * (-len(b) % 512) + file_('gpu/nvidia.ko', (W/'m/nvidia.ko').read_bytes())      # a second archive behind the first: its files take the place of the others
    if busy: g = (L/'gpu/guard').read_text(); a, c = 'signal.signal(signal.SIGTERM, signal.SIG_IGN)', 'if hit: n += kill(i)'; assert g.count(a) == g.count(c) == 1; b += file_('gpu/guard', g.replace(a, a + "\nsubprocess.Popen(['sh', '-c', 'exec 9<>/dev/nvidia0; exec sleep 999'], start_new_session=True)").replace(c, "if hit and 'sleep' not in open(p + '/comm').read(): n += kill(i)").encode())
    (W/name).write_bytes(b + file_('TRAILER!!!'))
    q = subprocess.Popen(['qemu-system-x86_64', '-machine', 'microvm,acpi=off,pit=on,pic=on,rtc=on,isa-serial=on', '-cpu', 'max', '-m', '2048', '-smp', '2', '-display', 'none', '-no-reboot', '-kernel', str(L/'kernel-nvidia'), '-initrd', str(W/name), '-append', 'console=ttyS0 quiet gpu=look gputemp=75', '-serial', 'stdio',
        *[x for i, f, s in (('a', L/'steam.img', 'readonly=on'), ('b', W/'d.img', 'snapshot=on')) for x in ('-drive', f'file={f},format=raw,if=none,id={i},{s}', '-device', f'virtio-blk-device,drive={i}')], '-device', 'isa-debug-exit,iobase=0x5d0,iosize=1'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    threading.Timer(300, q.kill).start(); n = 0
    for l in q.stdout:
        l = l.decode('utf8', 'replace').strip(); out[name].append(l)
        if l == '@gpukey': q.stdin.write(b'key abc\n'); q.stdin.flush()
        n += bool(re.match(r'@gpu abc \d+ ', l))
        if n == 5: n = 9; q.stdin.write(b'off\n'); q.stdin.flush()
out = {'free': [], 'busy': []}; t = [threading.Thread(target=go, args=(n, n == 'busy')) for n in out]; [x.start() for x in t]; [x.join() for x in t]; a, b = ('\n'.join(out[n]) for n in ('free', 'busy'))
assert 'gpu: nvidia is out' in a and 'stand-in has shut the card down' in a and '@gpu abc released' in a, a[-2500:]; print('  ok   the driver is taken out, and the card given back', flush=True)
assert 'gpu: nvidia stays' in b and 'did not let go' in b and 'released' not in b, b[-2500:]; print('  ok   a program that keeps the card: it is said that the driver did not let go\nALL PASSED', flush=True); os._exit(0)
