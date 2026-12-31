#!/usr/bin/env python3
"""A receiver that says it is a keyboard and sends something else (src/kernel/usbhid.c): typing on the real keyboard goes on. Needs a QEMU with usb-redir.   tests/vm/keypad.py [0 | 1]"""
import pathlib
from vm import *
from hidchip import Receiver
def ok(s): print('  ok  ', s, flush=True)
how = int(sys.argv[1]) if len(sys.argv) > 1 else None
p = str(B/'pad.sock'); pathlib.Path(p).unlink(missing_ok=True); c = Receiver(p, how)
VM.more = ['-chardev', f'socket,id=pad,path={p}', '-device', 'usb-redir,chardev=pad']
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full'); v.wait('READY', 200); v.wait('$ ')
v.text().count('Paper receiver') or v.wait('Paper receiver', 30); v.run('keymap us', '$ '); v.run('echo before', 'before'); v.wait('$ '); ok('the receiver counts as a keyboard, typing works')
for n in (8, 8, 8): c.send(n, *([0] * 63)); time.sleep(.2)
v.run('echo after', 'after', 15); v.wait('$ '); ok('a report of its own holds no key down')
v.type('echo '); c.send(6, 2, 0, 4, 5, 0, 0, 0, 0); time.sleep(.1); c.send(6, *([0] * 8)); time.sleep(.1); v.type('c\n'); v.wait('ABc', 15); v.wait('$ '); ok('its own keys are read, with Shift')
c.send(6, 1, 0, 0, 0, 0, 0, 0, 0); v.wait('is held for', 40); ok('a key that it holds for long is in the log'); v.run('echo free', 'free', 15); v.wait('$ '); ok('and no longer counts when another keyboard is used')
c.send(6, 1, 0, 0, 0, 0, 0, 0, 0); time.sleep(.3); v.run('echo still', 'still', 15); v.wait('$ '); ok('also when it says so once more')
v.run('keyboard', 'reports'); v.wait('$ '); v.quit(); print('ALL PASSED')
