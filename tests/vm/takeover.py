#!/usr/bin/env python3
"""Laptop tables with touchpads (tests/data/acpi/touchpad_e.asl) on a PC that has none: the driver takes the pointers over from
the firmware, finds no I2C controller, gives them back, and the system goes on with keyboard and mouse."""
import re, shutil
from vm import *
import atexit; atexit.register(lambda: subprocess.run(['pkill', '-9', '-f', 'qemu-system']))
def ok(s): print('  ok  ', s, flush=True)
a = (ROOT/'tests/data/acpi/touchpad_e.asl').read_text().replace('"DSDT"', '"SSDT"'); a = '\n'.join(l for l in a.split('\n') if 'Device (PCI0)' not in l)
(B/'pad.asl').write_text(a); subprocess.run(['iasl', '-p', str(B/'pad'), str(B/'pad.asl')], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
for mouse in ('ps2', 'usb'):
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
    v = VM('usb', '--full', '--acpi', str(B/'pad.aml'), '--mouse', mouse); v.wait('READY', 120); v.wait('$ '); time.sleep(8); v.run('keymap us', '$ '); v.run('mouse log', '$ '); time.sleep(1); t = v.text()
    print('\n'.join('       ' + l for l in t[t.index('touchpad driver'):].split('\n')[:26] if 'touchpad' in l or 'firmware' in l))
    assert 'OSTP: done, 70' in t and 'does not look like' in t, t[-3000:]; ok('OSTP ran; the controllers are not there')
    v.run('echo still alive', 'still alive'); v.run('mouse', 'movement'); assert 'CRASH' not in v.text(), v.text()[-2000:]; ok(f'keyboard and system go on ({mouse} mouse)')
    v.quit()
# the same with firmware that has a mouse driver of its own, talking to both devices all the time (tests/vm/fakefw.c)
flags = ' '.join(l for l in (ROOT/'src/build.lst').read_text().split('\n') if l.startswith('-')).split()
subprocess.run([str(B/'tcc-host'), '-w', *flags, *['-I'+str(ROOT/'src'/d) for d in ('kernel','lib/include','vendor/tcc/include','vendor/tcc')], '-o', str(B/'fakefw.efi'), str(ROOT/'tests/vm/fakefw.c'), str(ROOT/'src/vendor/tcc/lib/libtcc1.c'), str(ROOT/'src/vendor/tcc/lib/chkstk.S')], check=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); shutil.copy(B/'sildenos.iso', B/'usb.img')
sec = [l for l in subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout.split('\n') if 'First sector' in l][0].split()[2]
for f, to in (('bootx64.efi', 'REAL.EFI'), ('fakefw.efi', 'bootx64.efi')): subprocess.run(['mcopy', '-o', '-i', f'{B/"usb.img"}@@{int(sec)*512}', str(B/f), '::/efi/boot/'+to], check=True)
v = VM('usb', '--full', '--acpi', str(B/'pad.aml')); v.wait('starting the boot manager', 60); v.wait('READY', 120); v.wait('$ '); time.sleep(12); v.run('keymap us', '$ '); v.run('mouse log', '$ '); time.sleep(1)
t = v.text(); log = t[t.index('touchpad driver'):]; print('\n'.join('       ' + l for l in log.split('\n')[:40] if 'firmware' in l))
fw = lambda: [re.search(r'FW %s (\w+) (\d+) (\d+) odd (\d+)' % n, x).groups() for n in ('pad', 'screen') for x in [[l for l in v.text().split('\n') if 'FW '+n+' ' in l][-1]]]
assert 'device 2c' in log and 'device 0a' in log and 'given back' in log; ok('the bus of each device was known by what the firmware asks for')
assert all(int(x[1]) > 100 and x[2] == '0' for x in fw()), fw(); ok('no controller of ours here: the firmware is never cut off')
a = fw(); time.sleep(9); b = fw(); print('      ', a, b); assert all(x[0] == 'served' and int(y[1]) > int(x[1]) + 300 and x[3] == y[3] == '0' for x, y in zip(a, b)); ok('no device here for the driver: the firmware has both buses, and lost no request')
v.run('mouse', 'movement'); assert re.search(r'firmware', v.text()); v.run('mouse log all', '$ '); time.sleep(1); assert re.search(r'firmware\s+\d+\s+0', v.text()), v.text()[-1500:]; ok('and its pointer works')
v.run('mouse touchpad off', '$ '); v.run('mouse touchpad on', '$ ', 60); time.sleep(3); v.run('echo still alive', 'still alive'); assert 'CRASH' not in v.text(); ok('off and on again')
v.quit()
print('ALL PASSED')
