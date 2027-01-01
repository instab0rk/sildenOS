#!/usr/bin/env python3
"""A card for NVIDIA's own driver inside sildenOS (src/kernel/nv.c, pass.c), without one: everything that is refused, QEMU's teaching device (edu) behind its AMD IOMMU in place of the card, which tries to reach memory that was
not shown to it, the guard with a card that gets hot, falls silent, hangs or crashes, and the way of the real card as far as another device gets there.
Needs nvidia/driver.snv (nvidia/build.sh). FW=<folder with NVIDIA's gsp_ga10x.bin and ucodes_ga10x.bin> for the last part: they are not in here. tests/vm/native_card.py [refuse] [ways] [guard] [lost] [attach]"""
from ffdisk import *
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []; part = lambda n: len(sys.argv) < 2 or n in sys.argv
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
for d in ('system/nvidia', 'system/linux'): subprocess.run(['mmd', '-i', E, '::/' + d], capture_output=True)
def put(p, b): (B/'put').write_bytes(b); subprocess.run(['mcopy', '-o', '-i', E, str(B/'put'), '::' + p], check=True)
def gone(p): subprocess.run(['mdel', '-i', E, '::' + p], capture_output=True)
OLDER = 'dma-remap' not in subprocess.run(['qemu-system-x86_64', '-device', 'amd-iommu,help'], capture_output=True, text=True).stdout      # QEMU 8 has no such switch
IOMMU = ['-machine', 'kernel-irqchip=split', '-device', 'amd-iommu,intremap=on' + ('' if OLDER else ',dma-remap=on')]; SLOT = ['-device', 'pcie-root-port,id=rp,chassis=5,slot=5,addr=0x10']; EDU = ['-device', 'edu,addr=0x11,dma_mask=0xffffffffffffffff']; CFG = '/system/linux/pass.cfg'; INSLOT = SLOT + ['-device', 'edu,bus=rp,addr=0.0']; IN = b'device=01:00.0 1234:11e8\nreset=off\n'; AT = b'device=00:11.0 1234:11e8\nreset=off\n'      # on the first bus: QEMU 8 looks up what is behind a slot under a wrong number (that of the time before the buses had one), so its IOMMU lets it through
put('/system/firmware/nvidia/driver.snv', (ROOT/'nvidia/driver.snv').read_bytes()); put('/system/installer.cfg', b'installer=off\n')
def start(more=[]): VM.more = more; v = VM('usb', '--full', '--mem', '4000', '--kbd', 'ps2', *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ '); assert 'does not implement' not in v.text(), v.text()[-3000:]; return v
def out(v, c, w='$ ', t=60): m = len(v.text()); v.run(c, w, T(t)); time.sleep(2 if SLOW else 1); return clean(v.text()[m:])
def show(t, r=r'nvidia: |pass: |given back|cut off|ended|does not work|CRASH'): print('\n'.join('       ' + l[:190] for l in dict.fromkeys(t.split('\n')) if re.search(r, l)), flush=True)
def test(v, how, t=60): x = out(v, 'gpu native test ' + how, 'nvidia: the card was', t); time.sleep(1); x = clean(v.text()[v.text().rfind('gpu native test ' + how):]); show(x); return x
def alive(v): assert out(v, 'echo still here').count('still here') >= 2
if part('refuse'):
    v = start(IOMMU + EDU); t = out(v, 'gpu native look'); assert 'The card is not allowed' in t, t; ok('not allowed: nothing happens'); v.quit()
    put(CFG, AT); v = start(IOMMU + EDU); t = out(v, 'gpu native test attach'); assert 'could reach them past the IOMMU' in t and 'pass:' not in v.text(), t; ok('a device that is not alone behind its slot: refused'); v.quit()
    put(CFG, IN); v = start(IOMMU + INSLOT); t = out(v, 'gpu native look'); assert 'is no NVIDIA card' in t, t; t = out(v, 'gpu native test attach'); assert 'gsp_ga10x.bin is not there' in t, t; ok("a device that is no NVIDIA card; without NVIDIA's files")
    t = out(v, 'cp /system/firmware/nvidia/driver.snv /system/nvidia/gsp_ga10x.bin'); t = out(v, 'gpu native test attach'); assert 'is not the one of' in t and 'checksum' in t, t; assert 'pass:' not in v.text(); ok("another file in place of NVIDIA's: refused, and the device was not touched"); v.quit()
    put(CFG, b'device=00:11.0 10de:2c02\nreset=off\n'); v = start(IOMMU + EDU); t = out(v, 'gpu native look'); show(t, 'not|no '); assert 'not ready' in t or 'not what pass.cfg says' in t, t; assert '(y/n)' not in t and 'pass:' not in v.text(); ok('pass.cfg names a card that is not there: refused'); v.quit()
    put(CFG, AT); v = start(EDU); t = out(v, 'gpu native test ok'); assert 'no IOMMU' in t and 'given back' not in t, t; ok('without an IOMMU: refused'); v.quit()
    put(CFG, b'device=01:00.0 1234:11e8\n'); v = start(IOMMU + SLOT + ['-device', 'edu,bus=rp,addr=0.0,multifunction=on', '-device', 'edu,bus=rp,addr=0.1']); t = out(v, 'gpu native test ok'); assert 'belongs to the same card' in t, t; ok('a part of the card is not named in pass.cfg: refused'); v.quit()
if part('ways'):
    put(CFG, AT); v = start(IOMMU + EDU); t = test(v, 'ok'); assert 'It reaches no memory yet' in t and 'shown memory can be reached' in t and 'hidden memory and memory for reading only are safe' in t and 'and what was taken back too' in t and 'The card was given back.' in t and re.search(r'(29|3[0-2]) values', t) and (OLDER or t.count('refused: 00:11.0') >= 3) and 'can be reached by' not in t, t; ok('the device reaches what it was shown, and nothing else: not hidden memory, not for writing what is only for reading, not what was taken back')
    t = test(v, 'slow'); assert 'The card was given back.' in t, t; ok('a start that takes 8 seconds, and once more after the first'); m = len(v.text()); v.run('gpu native test ok'); v.wait('Esc ends it', T(20)); v.key('esc'); v.wait('nvidia: the card was given back', T(60)); assert 'you said so' in clean(v.text()[m:]); ok('Esc ends it')
    t = out(v, 'gpu native', 'did not come back', 60); assert "NVIDIA's driver starts and ends in sildenOS" in t, t; alive(v); v.quit()
if part('guard'):
    put(CFG, AT); v = start(IOMMU + EDU)
    t = test(v, 'hot'); assert re.search(r'the end is asked for: 7[5-9] degrees', t) and 'CUT OFF' not in t and 'was given back' in t, t; ok('75 degrees: ended properly')
    t = test(v, 'power'); assert '300 W without any load' in t and 'was given back' in t, t; ok('300 W without load: ended properly')
    m = len(v.text()); v.run('gpu native test ok'); v.wait('Esc ends it', T(20)); v.key('ctrl', 'c'); v.wait('nvidia: the card was given back', T(60)); time.sleep(1); t = clean(v.text()[m:]); assert 'you said so' in t and 'The card was given back' in t, t; alive(v); ok('Ctrl+C ends it properly too')
    t = test(v, 'alone'); assert 'the command that looked after it has crashed' in t and 'the card was given back' in t and 'CUT OFF' not in t, t; alive(v); ok('the command itself crashes: the card is given back all the same')
    t = test(v, 'silent'); assert 'no temperature for 3 seconds' in t and 'CUT OFF' not in t and 'was given back' in t, t; ok('no values for 3 seconds: ended properly')
    t = test(v, 'busy'); assert 'sildenOS itself does not go on' in t and 'CUT OFF' not in t and 'was given back' in t, t; ok('the main core is busy for 14 seconds: the guard asks for the end by itself')
    t = test(v, 'guard'); assert 'the guard itself stands still' in t and 'was NOT given back' in t, t; ok('the guard stands still: the main core cuts the card off')
    t = test(v, 'still'); assert 'no temperature for 3 seconds' in t and 'does not end' in t and 'reaches nothing any more' in t and 'was NOT given back' in t, t; ok('the driver stands still: cut off, and its core is taken back'); alive(v)
    t = test(v, 'crash'); assert 'CRASH on processor' in t and 'has crashed' in t and 'was NOT given back' in t, t; alive(v); ok('the driver crashes: cut off, and sildenOS goes on')
    t = test(v, 'broken'); assert 'says that it cannot go on' in t and 'was NOT given back' in t, t; alive(v); ok('the driver itself gives up: cut off at once')
    t = test(v, 'stuck'); assert 'the start takes too long' in t and 'does not come to an end' in t and 'was NOT given back' in t, t; ok('the start does not end: cut off after 15 seconds')
    t = test(v, 'keep'); assert 'does not let go' in t and 'was NOT given back' in t, t; ok('the end does not come: cut off')
    t = test(v, 'fire'); assert 'degrees' in t and 'CUT OFF' in t, t; ok('it gets hotter and the driver does not end: cut off')
    t = out(v, 'gpu native'); assert 'stands still since an earlier try' in t, t; alive(v); ok('after that NVIDIA\'s driver is not used again until the PC is started anew'); v.quit()
if part('lost'):
    put(CFG, AT); v = start(IOMMU + EDU); t = test(v, 'dirty'); assert 'stays cut off until the PC is switched off' in t and 'was not ended properly' in t, t; t = out(v, 'gpu native test ok'); assert 'was not given back properly' in t and 'reaches no memory yet' not in t, t; alive(v); ok('not ended properly: it stays behind the empty table, and nothing uses it again'); v.quit()
    v = start(IOMMU + EDU); t = test(v, 'still really'); assert 'was NOT given back' in t, t; v.wait('switched off in 30', T(20)) if 'switched off in 30' not in clean(v.text()) else 0; v.run('gpu stay', 'The PC stays on', T(20)); t = out(v, 'gpu native look'); assert 'not given back properly' in t and '(y/n)' not in t, t; t = out(v, 'gpu look'); assert 'not given back properly' in t, t
    v.run('reboot now'); v.p.wait(T(120)); assert 'switched off instead of restarted' in clean(v.text())[-3000:]; ok('the same as with a real card: a countdown, no more use of it, and a restart switches the PC off')
    v = start(IOMMU + EDU); v.run('gpu native look', '(y/n)', T(30)); v.run('n', 'Do that first', T(30)); ok('and the next start asks whether the PC was really off'); v.quit(); gone('/system/linux/gpu.used')
if part('freeze'):
    put(CFG, AT); v = start(IOMMU + EDU); m = v.text().count('READY'); v.run('gpu native test freeze'); v.wait('the main core hangs', T(30)); t0 = time.time()
    while v.text().count('READY') == m and time.time() - t0 < T(120): time.sleep(1)
    assert v.text().count('READY') > m, clean(v.text()[-1500:]); ok(f'sildenOS hangs for good: the guard starts the PC anew ({time.time() - t0:.0f} s)'); v.quit()
if part('attach') and 'FW' in os.environ:
    put(CFG, IN); [put('/system/nvidia/' + n, open(os.environ['FW'] + '/' + n, 'rb').read()) for n in ('gsp_ga10x.bin', 'ucodes_ga10x.bin')]; v = start(IOMMU + INSLOT); t = out(v, 'gpu native test attach', 'nvidia: the card was', 100); time.sleep(1); t = clean(v.text()[v.text().rfind('gpu native test attach'):]); show(t); assert "NVIDIA's driver does not know the device 1234:11e8" in t and 'it was never started' in t and '0 bytes of the driver did not come back' in t, t; alive(v); ok("the real way with NVIDIA's files: the driver looks at the device, does not know it, and it is given back"); v.quit()
if part('lit'):                                                    # the firmware has made a screen on a part of the card: its driver is stopped, and the card goes to ours
    put(CFG, b'device=00:11.0 1234:11e8\ndevice=00:11.1 1234:1111\nreset=off\n'); v = start(IOMMU + ['-device', 'edu,addr=0x11.0,multifunction=on,dma_mask=0xffffffffffffffff', '-device', 'bochs-display,addr=0x11.1']); t = out(v, 'gpu check'); show(t, 'screen')
    t = test(v, 'ok'); assert "given up, the others go on" in t and 'The card was given back.' in t, t; alive(v); t = test(v, 'ok'); assert 'given up' not in t and 'The card was given back.' in t, t; alive(v); ok('one of two screens was on the card: it is given up, the other goes on, and a second time works too'); v.quit()
    put(CFG, b'device=00:11.0 1234:11e8\ndevice=00:11.1 1234:1111\nreset=off\n'); os.environ['VGA_AT'] = '0x11.1'; v = start(IOMMU + ['-device', 'edu,addr=0x11.0,multifunction=on,dma_mask=0xffffffffffffffff']); t = test(v, 'ok'); assert 'there is no other' in t and 'shown memory can be reached' in t and 'The card was given back.' in t, t; alive(v)
    m = len(v.text()); v.type('reboot\n'); v.wait('READY', T(250)); assert 'CRASH' not in clean(v.text()[m:]); ok('the only screen was on the card: sildenOS goes on without one, and after a restart it is there again'); v.quit(); del os.environ['VGA_AT']
print('ALL PASSED')
