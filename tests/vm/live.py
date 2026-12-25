#!/usr/bin/env python3
"""Fingers on a pretend touchpad while pretend laptop firmware wants the same reports (fakefw.c, touchpad_live.h).
   ./tests/vm/live.py [folder with other src and tests, or start: only firmware that hangs while the touchpad starts]"""
import re, shutil, atexit
from vm import *
def ok(s): print('  ok  ', s, flush=True)
atexit.register(lambda: subprocess.run(['pkill', '-9', '-f', 'qemu-system']))
S = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 and sys.argv[1] != 'start' else ROOT
L = [l for l in (S/'src/build.lst').read_text().replace('\r', '').split('\n') if l]; flags = ' '.join(l for l in L if l[0] == '-').split()
inc = ['-I'+str(S/'src'/d) for d in ['kernel', 'lib/include', 'vendor/tcc/include', 'vendor/tcc'] + [l[3:] for l in L if l.startswith('+I ')]]
subprocess.run([str(B/'tcc-host'), '-w', '-DTP_LIVE', *flags, *inc, '-o', str(B/'live.efi'), *[str(S/'src'/l) for l in L if l[0] not in '-+#']], check=True)
a = (ROOT/'tests/data/acpi/touchpad_e.asl').read_text().replace('"DSDT"', '"SSDT"'); (B/'pad.asl').write_text('\n'.join(l for l in a.split('\n') if 'Device (PCI0)' not in l))
subprocess.run(['iasl', '-p', str(B/'pad'), str(B/'pad.asl')], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
def image(loop):
    subprocess.run([str(B/'tcc-host'), '-w', f'-DLOOP={loop}', *flags, *inc, '-o', str(B/'fakefw.efi'), str(ROOT/'tests/vm/fakefw.c'), str(ROOT/'src/vendor/tcc/lib/libtcc1.c'), str(ROOT/'src/vendor/tcc/lib/chkstk.S')], check=True)
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); shutil.copy(B/'sildenos.iso', B/'usb.img')
    sec = [l for l in subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout.split('\n') if 'First sector' in l][0].split()[2]
    img = f'{B/"usb.img"}@@{int(sec)*512}'; k = (B/'live.efi').read_bytes(); import zlib
    (B/'meta.txt').write_text(f'parent=\ndate=2026-01-01 00:00\nnote=live test\nsize={len(k)}\ncrc={zlib.crc32(k):08x}\nstate=good\ntries=0\n')
    for f, to in (('bootx64.efi', 'efi/boot/REAL.EFI'), ('fakefw.efi', 'efi/boot/bootx64.efi'), ('live.efi', 'silden/snap/fresh/kernel.efi'), ('meta.txt', 'silden/snap/fresh/meta.txt')): subprocess.run(['mcopy', '-o', '-i', img, str(B/f), '::/'+to], check=True)
def boot(): v = VM('usb', '--full', '--acpi', str(B/'pad.aml')); v.wait('READY', 150); v.wait('$ '); return v
def alive(v, t=20):
    v.mark = len(v.text()); v.type('echo a$((1+1))live\n') if 0 else v.type('echo still here\n'); e = time.time() + t
    while time.time() < e:
        if 'still here' in v.text()[v.mark:]: return True
        time.sleep(.2)
    return False
def moves(v): v.run('mouse log all', '$ '); time.sleep(1); t = v.text(); t = t[t.rindex('last movements'):]; return len(re.findall(r'^\s*\d+ touchpad', t, re.M))
def started(loop):
    image(loop); v = boot(); time.sleep(22); v.run('keymap us', '$ '); assert alive(v), 'FROZEN'; v.run('mouse', 'movement'); time.sleep(1); m = v.text()[-1500:]; v.run('mouse log', '$ '); time.sleep(1); t = v.text(); v.run('cat /silden/touchpad.cfg', '$ '); time.sleep(.5); c = v.text()[-400:]
    return v, m, t, c
def hangs():
    for loop in (9, 10):                                               # the Lenovo Yoga 6 with 1.16: the touch screen's driver asked without end, and the touchpad went down with it
        v, m, t, c = started(loop); assert 'every finger (precision' in m and 'did not end' not in m and 'did not end: stopped' not in t and 'touchpad=on' in c.replace('untouched', 'on'), (m, t[-3000:], c); assert moves(v) > 10
        assert ('every finger (touch screen' in m) if loop == 9 else ('keeps it' in t and 'through the firmware' in m), (m, t[-3000:]); ok('firmware that asks the touch screen without end, ' + ('until it hears of an error: both devices work' if loop == 9 else 'whatever the answer: it keeps the touch screen, the touchpad works')); v.quit()
    v, m, t, c = started(6); assert 'does not stop' in t and "stopping the firmware's drivers did not end" in t and 'every finger (precision' in m, t[-3500:]; assert moves(v) > 10; ok('a firmware driver that never stops is left behind, and the touchpad works'); v.quit()
    v, m, t, c = started(7); assert 'in a callback of the firmware' in t and 'switched off: starting it did not end' in m and 'off after a hang' in c, (m, t[-3500:], c); v.shot('start7')
    v.run('ls /src', '$ '); v.run('echo x > /home/x.txt', '$ '); v.run('cat /home/x.txt', '\nx'); ok('firmware that hangs as long as its bus is taken: noticed, touchpad off, the rest goes on'); v.run('reboot'); v.wait('READY', 150); time.sleep(8); assert alive(v); v.quit()
    image(8); v = boot(); v.wait('READY', 60); v.wait('$ '); time.sleep(8); v.run('keymap us', '$ '); assert alive(v); v.run('mouse', 'movement'); assert 'switched off by itself after a hang' in v.text(); v.run('mouse log', '$ '); time.sleep(1); assert 'in a callback of the firmware' in v.text(); ok('firmware that hangs for good: the PC restarts by itself without the touchpad, and says where it was'); v.quit()
if 'start' in sys.argv: hangs(); print('ALL PASSED'); sys.exit()
image(1); v = boot(); time.sleep(7); v.run('keymap us', '$ '); v.run('mouse', 'movement'); t = v.text(); assert 'every finger (precision' in t and 'every finger (touch screen' in t, t[-1500:]; ok('both devices run on our driver')
v.run('cat /silden/touchpad.cfg', '$ '); assert 'touchpad=untouched' in v.text(), v.text()[-300:]
time.sleep(12); assert alive(v), 'FROZEN'; ok('fingers on the touchpad, firmware that reads as long as there is something: the PC does not freeze'); assert moves(v) > 10; ok('and the pointer moves'); v.shot('live')
time.sleep(8); assert alive(v); v.run('mouse', 'movement'); assert 'every finger (precision' in v.text()[-1500:]; v.run('cat /silden/touchpad.cfg', '$ '); time.sleep(.5); assert 'touchpad=on 1.' in v.text()[-300:], v.text()[-300:]; ok('still ours after 20 seconds, and noted as proven')
v.run('mouse touchpad off', '$ '); assert alive(v); v.run('mouse touchpad on', '$ ', 40); time.sleep(14); assert alive(v); ok('off and on again, with fingers on it')
v.run('mouse log', '$ '); time.sleep(1); t = v.text(); assert 'I2C controller:' not in t and 'kept asking' not in t, t[-2500:]; ok('the I2C controller was used correctly')
v.quit()
image(2); v = boot(); time.sleep(20); v.run('keymap us', '$ '); assert alive(v), 'FROZEN'; assert moves(v) > 10; v.run('mouse', 'movement'); assert 'every finger (precision' in v.text()[-1500:]; ok('firmware that reads until something comes: no freeze, and the pointer moves'); v.quit()
image(3); v = boot(); time.sleep(20); v.run('keymap us', '$ '); assert alive(v), 'FROZEN'; v.run('mouse log', '$ '); time.sleep(1); t = v.text(); assert 'the firmware kept asking' in t, t[-2500:]; ok('firmware that never stops asking: gets its bus back, no freeze'); v.quit()
image(4); v = boot(); time.sleep(20); v.run('keymap us', '$ '); assert alive(v), 'FROZEN'; t = v.text(); assert 'FW driver off pad' in t and 'FW driver off screen' in t, t[-2500:]; assert moves(v) > 10; ok('firmware with a proper driver: it is ended, and the pointer moves')
v.run('mouse touchpad off', '$ '); time.sleep(1); t = v.text(); assert t.rindex('FW driver on pad') > t.rindex('FW driver off pad'); ok('and it is started again after mouse touchpad off'); v.quit()
image(5); v = boot(); time.sleep(20); v.shot('blackbox'); v.quit(); ok('firmware that hangs: build/blackbox.png')
# the old kernel's freeze: switched off hard at the first touch
image(1); v = boot(); time.sleep(7); v.quit(); v = boot(); v.run('keymap us', '$ '); time.sleep(2); v.run('cat /silden/touchpad.cfg', '$ '); time.sleep(.5); assert 'untouched again' in v.text(), v.text()[-1500:]; ok('after a hard switch-off before the first touch: on all the same'); v.quit()
v = boot(); time.sleep(8); v.run('keymap us', '$ '); v.run('mouse', 'movement'); assert 'switched off: twice' in v.text(), v.text()[-1500:]; ok('after two in a row, the firmware keeps the touchpad'); v.quit()
hangs()
print('ALL PASSED')
