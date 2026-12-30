#!/usr/bin/env python3
"""The command devices and the window DEVICES: the list, keyboards and mice switched off and on, the question before the only keyboard or the network goes, what is kept after a restart, and that safe mode takes no notice."""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def said(c, w='$ ', t=40): n = len(v.text()); v.run(c); time.sleep(.7); v.mark = n + len(c); v.wait(w, t); time.sleep(.2); return re.sub('\x01.', '', v.text()[n:])
def nr(t, what): m = re.search(r'(\d+)  ' + what, t); assert m, (what, t); return m[1]
def ev(*e): v.cmd('input-send-event', events=list(e)); time.sleep(.04)
def rel(dx, dy): ev({'type': 'rel', 'data': {'axis': 'x', 'value': dx}}, {'type': 'rel', 'data': {'axis': 'y', 'value': dy}})
def where(): return tuple(map(int, re.findall(r'at column (\d+) row (\d+)', said('mouse'))[-1]))
VM.more = ['-audiodev', 'none,id=a', '-device', 'intel-hda', '-device', 'hda-output,audiodev=a']
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--mouse', 'usb-only'); v.wait('READY', 120); v.wait('$ '); v.wait('usb: keyboard', 20) if 'usb: keyboard' not in v.text() else None; time.sleep(2); v.run('keymap us', '$ '); v.wait('NET online', 60) if 'NET online' not in v.text() else None
t = said('devices'); print(t)
for x in ('SOUND OUT', 'KEYBOARD, MOUSE, TOUCH', 'NETWORK', 'SCREENS', 'DRIVES', 'line out', 'the disk of sildenOS', 'the only screen'): assert x in t, (x, t)
ok('the list'); disk = nr(t, 'the disk of sildenOS'); assert 'sildenOS runs from it' in said('devices off ' + disk); scr = re.search(r'(\d+)  [^\n]*the only screen', t)[1]; assert 'only screen' in said('devices off ' + scr).split(scr, 1)[1]; assert 'There is no device' in said('devices off 77'); ok('the disk of sildenOS and the only screen stay on')
m = re.search(r'(\d+)  [^\n]*mouse on USB', t)[1]; [rel(-120, -120) for _ in range(12)]; [rel(4, 4) for _ in range(40)]; a = where(); assert 'is switched off' in said('devices off ' + m); [rel(4, 4) for _ in range(40)]; b = where(); assert a == b, (a, b); said('devices on ' + m); [rel(4, 4) for _ in range(40)]; b = where(); assert b[0] > a[0], (a, b); ok('the mouse: off, and on again')
k = re.search(r'(\d+)  [^\n]*keyboard on USB', t)[1]; v.run('devices off ' + k); v.wait('Switch it off anyway?', 20); assert 'only keyboard' in v.text()[-600:]; v.type('n'); v.wait('It stays on', 10); v.wait('$ '); said('echo still typing', 'still typing'); ok('the only keyboard: it asks, and "n" leaves it on')
# the window
v.run('devices window'); v.wait('menu: devices', 10); time.sleep(1); v.shot('devices'); n = len(v.text())
for _ in range(int(k) - 1): v.key('down'); time.sleep(.05)
time.sleep(.5); v.shot('devices_sel'); v.key('ret'); time.sleep(1); v.shot('devices_ask'); assert 'is switched off' not in v.text()[n:]; v.key('n'); time.sleep(.5); [v.key('up') for _ in range(int(k) - int(m) if int(k) > int(m) else 0)]; [v.key('down') for _ in range(int(m) - int(k) if int(m) > int(k) else 0)]; time.sleep(.4); v.key('ret'); v.wait('is switched off', 10); time.sleep(1.5); v.shot('devices_off'); v.key('ret'); time.sleep(1.5); assert 'is switched on' in v.text()[n:]; v.key('esc'); time.sleep(.5); ok('the window: it asks before the keyboard, and switches the mouse')
v.mark = len(v.text()); v.key('ret'); v.wait('$ ')
# a mouse and a network cable
t = said('devices')
c = re.search(r'NETWORK\s+(\d+) ', t)[1]; assert 'is switched off' in said('devices off ' + c); time.sleep(1); t = said('devices'); assert re.search(r'cable +OFF +switched off', t), t; assert 'cable is switched off' in said('net') or 'no adapter' in said('net'); ok('the network cable is off'); said('devices off ' + re.search(r'(\d+)  [^\n]*mouse on USB', t)[1])
v.run('reboot'); v.wait('READY', 150); v.wait('$ '); time.sleep(12); t = said('devices'); print(t); assert re.search(r'cable +OFF', t) and re.search(r'OFF +mouse on USB', t), t; assert 'NET online' not in v.text()[v.text().rindex('READY'):]; ok('both are still off after a restart')
said('devices on ' + re.search(r'(\d+)  [^\n]*cable +OFF', t)[1]); v.wait('NET online', 60); time.sleep(1); v.mark = len(v.text()); v.key('ret'); v.wait('$ '); ok('on: the network is back')
v.run('devices off ' + re.search(r'(\d+)  [^\n]*keyboard on USB', said('devices'))[1]); v.wait('Switch it off anyway?', 20); v.type('y'); time.sleep(2); n = len(v.text()); v.type('echo nobody hears this\n'); time.sleep(1.5); assert 'nobody' not in v.text()[n:]; ok('"y": the only keyboard is off')
v.quit(); v = VM('usb', '--full', '--mouse', 'usb-only'); v.wait('READY', 120); time.sleep(8); n = len(v.text()); v.type('echo nobody\n'); time.sleep(1.5); assert 'nobody' not in v.text()[n:]; ok('and after a restart')
v.quit(); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); time.sleep(8); v.mark = len(v.text()); v.run('keymap us', '$ '); t = said('devices'); print(t); assert re.search(r'(the built-in keyboard|PS/2 port) +ON', t) and 'switched off, not there now' in t, t; ok('another keyboard works at once')
# the built-in one off while there is another; when that one goes away, it works again
assert 'switched on' in said('devices on QEMU USB Keyboard'); r = v.cmd('device_add', driver='usb-kbd', id='k2'); assert 'return' in r, r; v.wait('usb: keyboard', 25); time.sleep(2); t = said('devices'); k = re.search(r'(\d+)  [^\n]*(the built-in keyboard|PS/2 port)', t)[1]; t = said('devices off ' + k); assert 'is switched off' in t and 'anyway' not in t, t; time.sleep(1); t = said('devices'); assert re.search(r'(built-in keyboard|PS/2 port) +OFF +switched off', t), t; ok('the built-in keyboard is off, without a question: there is another')
v.cmd('device_del', id='k2'); v.wait('is gone', 20); time.sleep(2); t = said('devices'); assert 'used until there is another' in t, t; ok('the other one is pulled out: it works again by itself')
v.run('devices off ' + k, '$ '); said('devices on ' + k); v.run('devices off ' + k); v.wait('Switch it off anyway?', 20); v.type('y'); v.wait('is switched off', 10); time.sleep(1); n = len(v.text()); v.type('echo nobody\n'); time.sleep(1.5); assert 'nobody' not in v.text()[n:]; ok('and off for good after "y"')
v.quit(); v = VM('usb', '--full', '--mouse', 'usb-only')
for _ in range(60):                                                   # S while the splash screen is there
    v.key('s'); time.sleep(.5)
    if 'Safe mode' in v.text(): break
v.wait('Safe mode', 60); v.wait('$ '); v.skip = False; time.sleep(1); [v.key('backspace') for _ in range(20)]; v.run('keymap us'); time.sleep(1); t = said('devices'); print(t); assert 'In this start everything is on' in t; ok('safe mode: the only keyboard works, though it is switched off')
v.quit(); print('ALL PASSED')
