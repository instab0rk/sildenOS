#!/usr/bin/env python3
"""Firmware code that never finishes (tests/data/acpi/touchpad_hang.asl: an I2C touch device whose _STA loops forever, and
an I2C controller whose _PS0 waits for hardware that never answers) must not stop SildenOS.
USB stick set to start everything: the touchpad starts by itself. Read-only CD: installer mode, so it does not start;
then it is started by hand.   ./tests/vm/hang.py [older.iso]  shows how an older version behaves (USB only)."""
import sys, shutil
from vm import *
def ok(s): print('  ok  ', s, flush=True)
old = sys.argv[1] if len(sys.argv) > 1 else None
def alive(v, what):
    v.mark = len(v.text()); v.type('echo still here\n')
    try: v.wait('still here', 60)
    except SystemExit: print(f'  FAIL  {what}: no answer to typing'); sys.exit(1)
    v.wait('$ ')
for mode in ('usb',) if old else ('usb', 'cd'):
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
    if old: shutil.copy(old, B/'usb.img')
    v = VM(mode, *(['--full'] if mode == 'usb' and not old else []), '--kbd', 'ps2', '--acpi', str(ROOT/'tests/data/acpi/touchpad_hang.aml'))
    v.wait('READY', 120); v.wait('$ '); time.sleep(15)                # the touchpad starts 3 s after boot
    if mode == 'cd':
        assert 'SildenOS installer' in v.text() and 'touchpad driver' not in v.text() and 'acpi:' not in v.text(); ok('cd: the installer runs no firmware code at all')
        alive(v, mode); ok('cd: typing works'); v.quit(); continue
    alive(v, mode); ok(f'{mode}: typing works after firmware code that never finishes')
    t = v.text(); assert 'time limit' in t and 'XXXX0001' in t, t[-1500:]; ok(f'{mode}: the endless firmware code was given up, and logged')
    v.shot(f'hang_{mode}'); v.quit()
print('ALL PASSED')
