#!/usr/bin/env python3
"""Another keyboard is plugged in while sildenOS runs, and has to work (src/kernel/usbhid.c, usbport.c): at the same port and at another, quickly, behind a hub, of every kind, slow to answer, with a key held down, in the lock
screen, while something else keeps the PC busy; and nothing is doubled or lost meanwhile. Needs a QEMU with usb-redir.   tests/vm/kbdswap.py [parts ...] [kernel=<another kernel.efi>: how an older one does]"""
import re, zlib
from PIL import Image
import numpy as np
from vm import *
from kbdchip import *
args = [a for a in sys.argv[1:] if '=' not in a]; other = next((a[7:] for a in sys.argv[1:] if a.startswith('kernel=')), None); bad = []; n = 0
def result(good, s): print('  ok   ' if good else '  FAIL ', s, flush=True); good or bad.append(s); return good
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
import shutil; shutil.copy(B/'sildenOS.iso', B/'usb.img'); off = [int(l.split()[2]) * 512 for l in subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout.split('\n') if 'First sector' in l][0]; f = f"{B/'usb.img'}@@{off}"
def put(a, b): subprocess.run(['mcopy', '-o', '-i', f, str(a), '::' + b], check=True)
(B/'busy.tmp').write_text('local t = os.clock(); while os.clock() - t < 9 do end print("program ended")\n'); put(B/'busy.tmp', '/home/busy.lua')
if other:                                                          # only the kernel is another one
    k = pathlib.Path(other).read_bytes(); m = subprocess.run(['mtype', '-i', f, '::/system/snap/fresh/meta.txt'], capture_output=True, text=True).stdout; (B/'meta.tmp').write_text(re.sub('size=.*', f'size={len(k)}', re.sub('crc=.*', f'crc={zlib.crc32(k):08x}', m)))
    put(other, '/system/snap/fresh/kernel.efi'); put(B/'meta.tmp', '/system/snap/fresh/meta.txt')
VM.more = ['-device', 'qemu-xhci,id=x2']                            # one controller with the stick, the mouse and the keyboard, and one with nothing
v = VM('usb', '--full', '--mouse', 'usb-only'); v.wait('READY', 240); v.wait('$ '); time.sleep(2); v.run('keymap us', '$ '); v.run('echo a', 'a'); v.wait('$ ')
old = [x['name'] for x in v.cmd('qom-list', path='/machine/peripheral-anon')['return'] if x['type'] == 'child<usb-kbd>'][0]; v.cmd('device_del', id='/machine/peripheral-anon/' + old); time.sleep(3)
def types(b, what, t=15, gap=.05):
    """what is typed on it arrives, each key once"""
    global n; n += 1; w = f'w{n}ab-ba'; e = time.time() + t; m0 = len(v.text())
    while time.time() < e:
        b.type_('\n', gap); m = len(v.text()); b.type_(f'echo {w}\n', gap); time.sleep(1.2)
        if re.search(rf'^{w}\r?$', v.text()[m:], re.M): return result(1, what)
    result(0, what); print('         ', *[l for l in v.text()[m0 - 600:].split('\n') if 'usb:' in l][-8:], sep='\n         '); return 0
def swap(a, *k, rest=2, wait=4, **kw): a and a.pull(); time.sleep(rest); b = Board(v, *k, **kw); time.sleep(wait); return b
def rel(dx, dy):
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': x, 'value': k}} for x, k in (('x', a), ('y', b))]); dx -= a; dy -= b; time.sleep(.02)
def arrow():                                                        # letters have its colour too, but no spot of 4 x 4 (as in click.py)
    v.shot('ks_arrow'); m = abs(np.asarray(Image.open(B/'ks_arrow.png').convert('RGB')).astype(int) - (255, 106, 26)).sum(2) < 12; k = m[:-3, :-3].copy()
    for i in range(16): k &= m[i // 4:m.shape[0] - 3 + i // 4, i % 4:m.shape[1] - 3 + i % 4]
    ys, xs = np.where(k)
    if not len(xs): return None
    y, x = int(ys.min()), int(xs[ys.argmin()]); ys, xs = np.where(m[max(0, y - 12):y + 12, max(0, x - 12):x + 12]); return int(xs.min()) + max(0, x - 12), int(ys.min()) + max(0, y - 12)
def click(col, row):
    """a click with the mouse at this letter of the screen (as in topbar.py)"""
    rel(-2000, -1200); rel(300, 300)                                   # from the corner, wherever it was
    for _ in range(25):
        time.sleep(.2); a = arrow()
        if not a: rel(-30, 10); continue
        dx, dy = col * 10 + 5 - a[0], row * 20 + 8 - a[1]
        if abs(dx) <= 4 and abs(dy) <= 7: break
        rel(dx if abs(dx) > 40 else int(dx / 1.4) or (dx > 0) - (dx < 0), dy if abs(dy) > 40 else int(dy / 1.4) or (dy > 0) - (dy < 0))
    else: return result(0, f'the mouse gets to {col},{row}')
    m = len(v.text())
    for d in (True, False): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': d, 'button': 'left'}}]); time.sleep(.12)
    time.sleep(1.5); return v.text()[m:]
P, Q = '1', '4'                                                    # two free ports
parts = {}
def part(f): parts[f.__name__] = f
def alone_(t):                                                          # a newer firmware (seen with QEMU 11.2) asks often enough itself: then sildenOS has nothing to do
    if 'the firmware has shown nothing new' in t: return False
    print('  --    the firmware managed it by itself: sildenOS had nothing to start anew', flush=True); return True
@part
def plain():
    a = swap(None, 'One', P, [BOOT, VOLUME]); types(a, 'another keyboard at the same port'); a = swap(a, 'Two', P, [BOOT]); types(a, 'and another one'); a = swap(a, 'Three', Q, [BOOT, VOLUME, MOUSE]); types(a, 'at another port'); m = a.v.text()
    b = swap(None, 'Four', P, [BOOT]); types(b, 'two at once'); types(a, 'and the first of them goes on'); a.pull(); time.sleep(2); types(b, 'also when the other is pulled out'); b.pull()
@part
def quick():
    a = None
    for i in range(6): a = swap(a, f'Quick {i}', P, [[VOLUME, BOOT, MOUSE], [BOOT, VOLUME], [MAKER, MOUSE, BOOT]][i % 3], rest=[0, .3, .8][i % 3]); types(a, f'quickly one after the other, {i + 1}')
    a.pull()
@part
def kinds():
    for name, k, sp in (('keys on the second part', [MOUSE, BOOT], 1), ('low speed', [BOOT], 0), ('high speed', [BOOT, VOLUME], 2), ('no simple report, only its own', [OWN], 1), ('that on the second part', [MAKER, OWN], 1), ('keys and a mouse in one part', [BOTH], 1), ('the same, and it knows the simple report', [COMBO], 1), ('five parts', [VOLUME, MAKER, MOUSE, BOOT, MAKER], 1), ('three parts with keys', [BOOT, OWN, BOTH], 1)): a = swap(None, 'Kind', P, k, speed=sp); types(a, name, 6); a.pull(); time.sleep(2)
@part
def twice():                                                        # the same key on two parts at the same time
    a = swap(None, 'Twice', P, [BOOT, OWN]); types(a, 'two parts with keys'); a.type_('echo '); m = len(v.text())
    for c in 'xyz': a.keys(0, U[c], part=0); a.keys(0, U[c], part=1); time.sleep(.05); a.keys(0, part=0); a.keys(0, part=1); time.sleep(.05)
    a.type_('\n'); time.sleep(1); result(re.search(r'^xyz\r?$', v.text()[m:], re.M), 'a key that comes from both of them counts once'); a.pull()
@part
def slow():
    for k in (2, 3, 6): a = swap(None, f'Slow {k}', P, [BOOT, VOLUME], asleep=k); types(a, f'refuses the first {k} questions', 30); a.pull()
    a = swap(None, 'Shy', P, [MAKER, OWN], shy=2); types(a, 'gives its description at the second or third time', 20); a.pull()
@part
def busy():                                                         # while a program has the main core, so that nobody looks: a new part may get the handle of an old one
    a = swap(None, 'Busy 0', P, [BOOT, VOLUME, MAKER]); types(a, 'before')
    for i in range(4): v.mark = len(v.text()); a.type_('lua /home/busy.lua\n'); time.sleep(1); a = swap(a, f'Busy {i + 1}', P, [[VOLUME, BOOT], [MAKER, VOLUME, BOOT], [BOOT, VOLUME, MAKER], [VOLUME, MAKER, BOOT]][i], rest=1.3, wait=1); v.wait('program ended', 60); time.sleep(3); types(a, f'put in while a program keeps the PC busy, {i + 1}')
    a.pull()
@part
def hub():
    v.cmd('device_add', driver='usb-hub', id='hub', bus='usb-bus.0', port=Q); time.sleep(3); a = swap(None, 'Hub 1', Q + '.1', [BOOT, VOLUME]); types(a, 'behind a hub'); a = swap(a, 'Hub 2', Q + '.1', [MOUSE, BOOT]); types(a, 'another at the same port of the hub'); a = swap(a, 'Hub 3', Q + '.2', [BOOT], rest=0); types(a, 'quickly at another port of it')
    a = swap(a, 'Hub 4', Q + '.3', [BOOT], asleep=4); types(a, 'behind a hub, and refuses the first 4 questions', 40); v.cmd('device_del', id='hub'); time.sleep(3); a.v.cmd('chardev-remove', id='c' + a.id); a = swap(None, 'Hub 5', Q, [BOOT, VOLUME]); types(a, 'without the hub, at its port'); a.pull()
@part
def held():
    a = swap(None, 'Held', P, [BOOT, VOLUME]); types(a, 'before'); a.keys(0x22, 5); time.sleep(.3); a.pull(); time.sleep(3); m = len(v.text()); time.sleep(1); a = swap(None, 'Held 2', P, [BOOT]); types(a, 'pulled out while Shift and b are held: no key stays down'); a.pull()
@part
def lock():
    a = swap(None, 'Lock 1', P, [BOOT]); a.type_('user new\n'); v.wait('LOGIN form', 15); time.sleep(.5); a.type_('me\npass1\npass1\n'); v.wait('LOGIN ok', 40); time.sleep(1); a.type_('lock\n'); v.wait('LOGIN locked', 15); v.mark = len(v.text())
    if not other: a.pull(); a = None; time.sleep(4); v.shot('ks_lock'); result('looking for keyboards again' in str(click(96, 50)), 'no keyboard on the lock screen: a click looks for one'); result('LOGIN ok' not in v.text()[v.mark:], 'and it stays locked')
    a = swap(a, 'Lock 2', Q, [VOLUME, BOOT]); a.type_('pass1\n'); time.sleep(3); result('LOGIN ok' in v.text()[v.mark:], 'the password on another keyboard'); a.type_('user remove\n'); time.sleep(1); a.type_('pass1\n'); time.sleep(3); a.pull()
@part
def alone():                                                        # nothing but keyboards at its controller, and it answers late: in the end that one is started anew
    m = len(v.text()); a = swap(None, 'Alone', '2', [BOOT, VOLUME], asleep=10, bus='x2.0'); types(a, 'alone at a controller, refuses the first 10 questions', 60); other or alone_(v.text()[m:]) or result('started anew by' in v.text()[m:], 'the controller was started anew for it'); a.pull()      # each look of the firmware is 3 questions: two resets are not enough
@part
def ask():                                                          # somebody asks for it: it goes to sleep again, so that nothing comes by itself
    a = swap(None, 'Ask', P, [BOOT]); types(a, 'before it is looked for again'); a.type_('keyboard usb again\n'); time.sleep(8); types(a, 'keyboard usb again: the one that works goes on')
    a.pull(); a = swap(None, 'Ask 2', '1', [BOOT], bus='x2.0'); a.type_('keyboard usb again\n'); time.sleep(9); types(a, 'the same at another controller'); a.pull()
@part
def mouse():                                                        # with nothing but the mouse
    if other: return
    result('the power window' in str(click(190, 0)), 'no keyboard: a click opens the power window'); v.shot('ks_power'); result('looking for keyboards again' in str(click(72, 30)), 'and one there looks for keyboards again'); time.sleep(7); v.shot('ks_after')
    a = swap(None, 'Mouse', P, [BOOT]); types(a, 'a keyboard after that'); a.pull()
@part
def drive():                                                        # a drive at the same controller is read meanwhile: only the keyboard's port may be touched
    d = B/'swapdrive.img'; subprocess.run(['truncate', '-s', '64M', str(d)], check=True); subprocess.run(['mformat', '-i', str(d), '-F', '-v', 'SWAPTEST', '::'], check=True); data = bytes(range(256)) * 80000; (B/'swap.tmp').write_bytes(data); subprocess.run(['mcopy', '-i', str(d), str(B/'swap.tmp'), '::/big.bin'], check=True)
    v.cmd('blockdev-add', **{'node-name': 'sd', 'driver': 'raw', 'file': {'driver': 'file', 'filename': str(d)}}); v.mark = len(v.text()); r = v.cmd('device_add', driver='usb-storage', id='swd', drive='sd', bus='x2.0', port='1'); assert 'return' in r, r; v.wait('drives: SWAPTEST', 40)
    k = swap(None, 'Drive 1', P, [BOOT]); types(k, 'beside a drive'); m = len(v.text()); k.type_('cp /usb/SWAPTEST/big.bin /usb/SWAPTEST/two.bin\n'); k.pull()
    a = swap(None, 'Drive 2', '2', [BOOT], asleep=10, bus='x2.0'); types(a, 'refuses the first 10 questions, at the same controller as a drive', 60); t = v.text()[m:]; other or alone_(t) or result(len(re.findall('port 6 of 00:05.0: (?:reset|switched)', t)) > 2, 'it came to the point where the controller would be started anew'); result('started anew by' not in t and 'SWAPTEST is gone' not in t, 'the drive stayed, and its controller was not started anew')
    v.mark = len(v.text()); a.type_('eject all\n'); v.wait('can be pulled out', 60); a.pull(); v.cmd('device_del', id='swd'); time.sleep(2); subprocess.run(['mcopy', '-o', '-i', str(d), '::/two.bin', str(B/'swap2.tmp')]); result((B/'swap2.tmp').exists() and (B/'swap2.tmp').read_bytes() == data, 'what was copied on it meanwhile is whole'); [(B/x).unlink(missing_ok=True) for x in ('swapdrive.img', 'swap.tmp', 'swap2.tmp')]
for name, f in parts.items():
    if args and name not in args: continue
    print(f' {name}', flush=True); f(); time.sleep(2.5)
if v.p.poll() is None: v.shot('kbdswap'); t = v.text(); 'KERNEL PANIC' in t and result(0, 'no panic'); v.quit()
print('ALL PASSED' if not bad else f'{len(bad)} FAILED: ' + '; '.join(bad)); sys.exit(bool(bad))
