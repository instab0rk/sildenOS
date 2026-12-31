#!/usr/bin/env python3
"""A real PCI device for the small Linux (src/kernel/pass.c), here pretended ones of QEMU behind its AMD IOMMU: a network card (e1000e) that Linux drives with its own driver, with MSI-X, and
QEMU's teaching device (edu), which copies memory to where it is told and has MSI. They work, stay inside that Linux, and nothing happens without pass.cfg. Needs KVM with virtualization inside, and linux/kernel-pass:
linux/build.sh /path/to/linux-6.12.60 pass"""
import re, sys
from vm import *
clean = lambda s: re.sub('\x01.', '', s)
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True); E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', E, str(B/'put'), '::' + p], check=True)
put('/system/linux/kernel-pass', (ROOT/'linux/kernel-pass').read_bytes())
IOMMU = ['-machine', 'kernel-irqchip=split', '-device', 'amd-iommu,intremap=on,dma-remap=on']
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 6 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []      # without KVM: possible, but slow
DEV = ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10', '-netdev', 'user,id=n9', '-device', 'e1000e,netdev=n9,bus=rp,romfile=', '-device', 'edu,addr=0x11,dma_mask=0xffffffffffffffff']
def start(more): VM.more = more; v = VM('usb', '--full', '--mem', '4000', '--kbd', 'ps2', *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ '); return v
def out(v, cmd, w='$ ', t=60): m = len(v.text()); v.run(cmd, w, T(t)); time.sleep(1); return clean(v.text()[m:])
def lines(t): print('\n'.join('       ' + l[:170] for l in dict.fromkeys(t.split('\n')) if re.search(r'pass: |PCI-MSI|network  |edu  |pci  |devices  |reset  |refused|DMAR', l)), flush=True)
v = start(IOMMU + DEV); t = out(v, 'linux test pci'); assert 'names no device' in t, t; t = out(v, 'linux test', 'came back', 90); assert 'properly' in t and 'pass:' not in v.text(), t; bus = '01'; ok('without pass.cfg nothing happens'); v.quit()
put('/system/linux/pass.cfg', b'device=01:00.0 8086:1234\n'); v = start(IOMMU + DEV); t = out(v, 'linux test pci'); assert 'not what pass.cfg says' in t, t; ok('another device at that place is refused'); v.quit()
put('/system/linux/pass.cfg', b'device=00:03.0 1b36:0010\n'); v = start(IOMMU + DEV); t = out(v, 'linux test pci'); print('      ', t.strip().split('\n')[-2][:150]); assert 'Linux cannot run' in t; v.quit()
put('/system/linux/pass.cfg', b'device=01:00.0 8086:10d3\ndevice=00:11.0 1234:11e8\n'); v = start(DEV); t = out(v, 'linux test pci'); assert 'no IOMMU' in t, t; ok('without an IOMMU nothing is handed over'); v.quit()
def good(t):
    lines(t); assert 'properly' in t and 'all correct' in t and 'devices     all correct' in t and 'copies memory there and back: correct' in t and 'nothing came' in t and '200 interrupts by MSI' in t and 'memory is untouched' in t and int(re.search(r'untouched, (\d+) acc', t)[1]) >= 2 and 'refused: 00:11.0, an address outside' in t, t[-6000:]
    assert re.search(r'network +eth\d: (199\d|2000) of 2000', t), t
v = start(IOMMU + DEV); t = out(v, 'linux test pci all', 'came back', 90); good(t); assert t.count('PCI-MSIX') >= 3; ok('a network card with MSI-X, and a device that tries to get out')
t = out(v, 'linux test pci arg=again=1', 'came back', 90); good(t); ok('and once more')
t = out(v, 'linux test', 'came back', 90); assert 'properly' in t and 'pci  ' not in t; ok('afterwards Linux without devices'); assert out(v, 'echo still here').count('still here') >= 2; v.quit()
put('/system/linux/pass.cfg', b'device=01:00.0 8086:10d3\nreset=bus\n'); v = start(IOMMU + DEV); t = out(v, 'linux test pci', 'came back', 90); lines(t + v.text()); assert '(bus)' in v.text() and 'devices     all correct' in t; ok('a reset by the slot'); v.quit()
put('/system/linux/pass.cfg', b'device=01:00.0 8086:10c9\n'); IGB = [x.replace('e1000e,', 'igb,') for x in DEV]; v = start(IOMMU + IGB); t = out(v, 'linux test pci arg=again=1', 'came back', 90); lines(t + v.text()); assert '(flr)' in v.text() and v.text().count('was reset') >= 2 and re.search(r'reset +\S+: done', t); ok('a reset of its own (FLR), by sildenOS and by Linux'); v.quit()
put('/system/linux/pass.cfg', b'device=01:00.0 10de:2c02\n'); put('/system/linux/hang.cfg', b'device=01:00.0 8086:10d3\nreset=off\nfault=hang\n'); put('/system/linux/good.cfg', b'device=01:00.0 8086:10d3\nreset=off\n')
v = start(IOMMU + DEV); t = out(v, 'linux test pci'); assert 'names an NVIDIA card' in t and 'Getting ready' not in t, t; ok('an NVIDIA card is not for this test')
out(v, 'cp /system/linux/hang.cfg /system/linux/pass.cfg'); t = out(v, 'linux test pci', 'came back', 90); lines(t); assert 'a core hangs in the device: it is cut off all the same' in t and re.search(r'vm: core \d does not come back', t), t; assert 'does not come back' in out(v, 'linux test') or SLOW; v.wait('all cores are back now', T(30)); out(v, 'cp /system/linux/good.cfg /system/linux/pass.cfg'); t = out(v, 'linux test pci', 'came back', 90); lines(t); assert 'properly' in t and 'devices     all correct' in t, t; ok('a core hangs inside the device: the others go on, the device is cut off, and when the core is back all is as before'); v.quit()
print('ALL PASSED')
