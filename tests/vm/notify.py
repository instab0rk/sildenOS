#!/usr/bin/env python3
"""Notifications, and what "hardware" says about sound.   tests/vm/notify.py"""
import re, sys
from PIL import Image
from vm import *
def ok(s): print('  ok  ', s, flush=True)
VM.more = ['-device', 'intel-hda', '-device', 'hda-duplex']
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(1)
src = (ROOT/'tests/vm/topbar.py').read_text(); exec('def ev(' + src.split('def ev(')[1].split('def btn(')[0])           # the pointer: ev(), rel(), arrow(), to()
def click(b='left'):
    for d in (True, False): ev({'type': 'btn', 'data': {'down': d, 'button': b}}); time.sleep(.12)
    time.sleep(.6)
def out(cmd, w='$ '): m = len(v.text()); v.run(cmd, w); w != '$ ' and v.wait('$ '); time.sleep(.3); return re.sub('\x01.', '', v.text()[m:])
def px(n): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')

t = out('hardware', 'PS/2'); print(t[t.find('sound'):][:700]); assert re.search(r'sound\s+HD Audio\s+8086:2668', t) and 'QEMU (an emulator)' in t and 'line out' in t and re.search('codecs 1, (rings|one by one)', t), t; ok('hardware: the sound controller, its codec and the pins')
out('clear'); time.sleep(.5); a = px('nt_before'); t = out('notify "Hei du, this is a somewhat longer message that needs two lines"'); assert 'notify: root: Hei du' in t, t; time.sleep(.7); b = px('nt_toast')
box = (1920 - 490, 40, 1910, 140); assert a.crop(box).tobytes() != b.crop(box).tobytes(); ok('comes up in the corner'); time.sleep(8); c = px('nt_after'); assert a.crop(box).tobytes() == c.crop(box).tobytes(); ok('goes away by itself')
out('clear'); to(167, 0); click(); v.shot('nt_menu'); v.key('esc'); assert 'longer message' in out('notify'); ok('stays in the list')
to(186, 3); out('notify again'); time.sleep(.7); v.shot('nt_again'); rel(1, 0); click(); out('clear'); time.sleep(.5); d = px('nt_cross'); assert d.crop((1440, 60, 1800, 120)).tobytes() == a.crop((1440, 60, 1800, 120)).tobytes(); ok('the cross closes it')
out('notify off'); out('notify silent'); out('clear'); time.sleep(.7); assert px('nt_off').crop((1440, 60, 1800, 120)).tobytes() == a.crop((1440, 60, 1800, 120)).tobytes(); out('notify on'); out('notify clear'); assert 'No notifications' in out('notify'); ok('off, on, clear')

v.quit(); print('ALL PASSED')
