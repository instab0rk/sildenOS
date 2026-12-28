#!/usr/bin/env python3
"""Keyboards and mice on USB, read by src/kernel/usbhid.c: a PC without any PS/2; every key of the Norwegian layout, the wheel, plugging in and out while it runs, a hub, two mice at once, and giving it all back to the firmware.
With "disk" it uses the installed disk of an earlier test. Then, with -DUSB_ASLEEP in src/build.lst, the ports are asleep at first, as on the Yoga 6 (from the stick
that cannot work: it is on such a port itself)."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def ev(*e): v.cmd('input-send-event', events=list(e)); time.sleep(.04)
def rel(dx, dy): ev({'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}})
def press(b): ev({'type':'btn','data':{'down':True,'button':b}}); ev({'type':'btn','data':{'down':False,'button':b}})
def where(): v.run('mouse', 'movement'); v.wait('$ '); return tuple(map(int, re.findall(r'at column (\d+) row (\d+)', v.text())[-1]))
def said(cmd, end='$ '): n = len(v.text()); v.run(cmd); time.sleep(1.2); v.mark = n; v.wait(end); return v.text()[n:]
def add(**a): r = v.cmd('device_add', **a); assert 'return' in r, r
if 'disk' in sys.argv:
    from ffdisk import disk, put
    for f in ('kernel.efi', 'meta.txt'): put('/system/snap/fresh/' + f, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + f], capture_output=True, check=True).stdout)
    subprocess.run(['mdel', '-i', disk(), '::/system/browser.cfg'], capture_output=True); put('/system/browser.cfg', b'web=silden\nstart=off\n'); v = VM('disk', '--mouse', 'usb-only')
else: subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--mouse', 'usb-only')
v.wait('READY', 120); v.wait('$ ')
v.wait('usb: keyboard', 20) if 'usb: keyboard' not in v.text() else None; v.wait('usb: mouse', 20) if 'usb: mouse' not in v.text() else None
print('      ', *re.findall('usb: .*', v.text()), sep='\n       '); ok('the keyboard and the mouse are taken over'); time.sleep(1); v.mark = len(v.text())
v.run('keymap us', '$ '); v.run('echo still typing', 'still typing'); v.wait('$ '); ok('typing, each key once')
v.run('keymap no', '$ '); m0 = len(v.text()); v.type('echo '); v.key('backslash')
for k in [['less'], ['shift', 'less'], ['alt_r', 'less'], ['shift', '2'], ['alt_r', '2'], ['bracket_left'], ['semicolon'], ['apostrophe'],
          ['shift', 'bracket_left'], ['alt_r', 'e'], ['shift', 'backslash'], ['minus'], ['alt_r', '7'], ['alt_r', '0'], ['grave_accent'], ['shift', 'grave_accent']]: v.key(*k)
v.key('backslash'); v.key('ret'); time.sleep(1); v.wait('$ '); want = '<>|"@åøæÅ€*+{}|§'
assert want in v.text()[m0:], v.text()[m0:][-300:]; ok('the Norwegian keys: ' + want)
v.type('echo '); v.mark = len(v.text()); v.key('caps_lock'); v.type('abc'); v.key('caps_lock'); v.type('d'); v.key('ret'); v.wait('ABCd'); v.wait('$ '); ok('Caps Lock')
v.type('echo '); v.key('x', hold=900); v.key('ret'); time.sleep(1); n = max(len(x) for x in re.findall('x{3,}', v.text())); assert 8 < n < 40, n; ok(f'a key that is held comes again ({n} times in 0.9 s)'); v.wait('$ ')
v.run('keymap us', '$ '); v.run('echo a', 'a'); v.wait('$ ')
v.key('meta_l', 'spc'); time.sleep(1); v.mark = len(v.text()); v.type('files'); time.sleep(.5); v.key('ret'); v.wait('opens FILES', 20); time.sleep(.5); v.key('meta_l', 'd'); time.sleep(.5); ok('the Start key')
for i in range(12): rel(-120, -120)
a = where(); [rel(4, 4) for i in range(60)]; b = where(); assert b[0] > a[0] + 5 and b[1] > a[1] + 3, (a, b); ok(f'the mouse moves the pointer: {a} to {b}')
v.run('help', '$ '); time.sleep(.5); v.shot('u0'); [press('wheel-up') for i in range(3)]; time.sleep(.7); v.shot('u1'); assert (B/'u0.png').read_bytes() != (B/'u1.png').read_bytes(); [press('wheel-down') for i in range(3)]; ok('the wheel')
# out and in again, and more of them behind a hub
v.mark = len(v.text()); v.cmd('device_del', id='mouse1'); v.wait('is gone', 20); ok('unplugged'); time.sleep(1); v.run('echo keys go on', 'keys go on'); v.wait('$ ')
add(driver='usb-hub', id='hub', port='4'); time.sleep(3); add(driver='usb-mouse', id='m2', port='4.1'); v.wait('usb: mouse', 25); ok('a mouse behind a hub, plugged in while it runs')
time.sleep(1); a = where(); [rel(4, 0) for i in range(60)]; b = where(); assert b[0] > a[0] + 5, (a, b); ok('and it works')
add(driver='usb-kbd', id='k2', port='4.2'); v.wait('usb: keyboard', 25); time.sleep(1); v.run('echo two keyboards', 'two keyboards'); v.wait('$ '); ok('a second keyboard')
t = said('keyboard'); assert t.count('keyboard, ') >= 2 and 'mouse' in t, t; print('      ', *[l for l in t.split('\n') if 'reports' in l], sep='\n       ')
v.cmd('device_del', id='k2'); v.wait('is gone', 20); time.sleep(1); v.run('echo one is left', 'one is left'); v.wait('$ '); ok('and one is left')
v.run('keyboard usb firmware', '$ '); time.sleep(2); v.run('echo by the firmware', 'by the firmware'); v.wait('$ '); v.run('keyboard usb own', '$ '); time.sleep(3); v.run('echo and back', 'and back'); v.wait('$ '); ok('keyboard usb firmware | own')
v.quit(); print('ALL PASSED')
