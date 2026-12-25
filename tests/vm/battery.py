#!/usr/bin/env python3
"""Battery through ACPI (tests/data/acpi/battery.asl: a pretend battery whose charge and state the test sets in CMOS),
and installer mode on a USB stick: battery, lid, touchpad and PS/2 mouse stay off there."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def cmos(v, reg, val, name):        # a tiny live program that sets the pretend battery
    v.run(f"echo 'int main(int c, char **v){{ __asm__(\"movb ${reg}, %al; outb %al, $0x70; movb ${val}, %al; outb %al, $0x71\"); return 0; }}' > /home/{name}.c", '$ ')
    v.run(f'run /home/{name}.c', '$ ')
A = str(ROOT/'tests/data/acpi/battery.aml')
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--acpi', A); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
assert 'installer mode' in v.text(), v.text()[-800:]; ok('a start from the USB stick is in installer mode')
v.run('battery', 'installed system'); v.wait('$ '); v.run('mouse', 'movement'); v.wait('$ '); t = v.text()[v.mark - 900:]
assert 'off in the installer' in t and 'PS/2      off when started' in t and 'SildenOS installer' in v.text(), t; ok('installer mode: battery, touchpad and PS/2 mouse are off')
v.run('installer off', 'Saved'); v.wait('$ '); m = len(v.text()); v.run('reboot'); v.wait('READY', 120); v.wait('$ ')
assert 'installer mode' not in v.text()[m:] and 'everything on (installer off)' in v.text()[m:], v.text()[m:]; ok('installer off: the stick starts everything after a restart')
time.sleep(6); v.run('keymap us', '$ '); v.run('battery', 'charge'); v.wait('$ '); t = v.text()[v.mark - 1500:]
assert re.search(r'charge\s+80%\s+on battery, 4:00 left', t) and 'SILDEN-TEST' in t and '36000 of 45000 mWh' in t and '90% left of that' in t and 'cycles      123' in t, t
assert 'BAT1' not in t or 'not inserted' in t; ok('battery read: 80 %, on battery, 4:00 left, health 90 %, 123 cycles; the second one is not inserted')
v.shot('bat_80'); cmos(v, 0x7e, 2, 'charge'); v.run('battery', 'charge'); v.wait('$ '); t = v.text()[v.mark - 800:]
assert re.search(r'80%\s+charging, 1:00 until full', t), t; ok('charging: mains adapter in, 1:00 until full')
v.shot('bat_charging'); cmos(v, 0x7e, 1, 'unplug'); cmos(v, 0x7d, 8, 'low'); v.run('battery', 'charge'); v.wait('$ '); t = v.text()[v.mark - 800:]
assert re.search(r'8%\s+on battery.*low', t), t; time.sleep(1); v.shot('bat_low'); ok('8 % on battery: shown as low, with a warning on the status line')
v.quit(); print('ALL PASSED')
