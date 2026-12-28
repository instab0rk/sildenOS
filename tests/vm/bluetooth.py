#!/usr/bin/env python3
"""Bluetooth, with a chip and devices made of Python (btchip.py) at QEMU's USB: loading its program, pairing keyboards and mice of both kinds, typing and moving, going away and coming back, wrong numbers and strangers.
Needs a QEMU with usb-redir (Debian's and Arch's have it). "old", "new", "rest" and "phones" each do a part of it, and can run beside each other in trees of their own.
"own" is for a build with -DBT_OWN=16 in src/build.lst: the chip hangs at a second USB controller, as if the firmware had left it out, and sildenOS' own driver (xhci.c) takes that one over."""
import re
from vm import *
from btchip import *
def ok(s): print('  ok  ', s, flush=True)
def start(devs, **k):
    global v, c
    p = str(B/'bt.sock'); pathlib.Path(p).unlink(missing_ok=True); c = Chip(p, devs, **k); VM.more = ['-chardev', f'socket,id=bt,path={p}', *(['-device', 'qemu-xhci,id=x2,addr=0x10', '-device', 'usb-mouse,bus=x2.0', '-device', 'usb-redir,chardev=bt,id=btdev,bus=x2.0'] if part == 'own' else ['-device', 'usb-redir,chardev=bt,id=btdev'])]; VM.more += ['-audiodev', f'wav,id=a,path={B/"room.wav"},out.frequency=48000', '-device', 'intel-hda,id=h0,addr=0x11', '-device', 'hda-output,audiodev=a'] if any(d.snd for d in devs) else []; v = VM('usb', '--full'); v.wait('READY', 150); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(1)
def said(cmd, end='$ ', t=60): n = len(v.text()); v.run(cmd); time.sleep(.6); v.mark = n + len(cmd); v.wait(end, t); return re.sub('\x01.', '', v.text()[n:])
def until(f, what, t=20):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.1)
    v.shot('timeout'); v.quit(); raise SystemExit(f'waited for: {what}\n' + v.text()[-2500:] + '\n' + '\n'.join(c.errors))
def typed(d, t, s):                                                   # on the Bluetooth keyboard
    for ch in s:
        k = 0x28 if ch == '\n' else 0x2C if ch == ' ' else 0x04 + ord(ch.lower()) - 97 if ch.isalpha() else 0x27 if ch == '0' else 0x1E + ord(ch) - 49; m = 2 if ch.isupper() else 0
        c.report(d, 1, bytes([m, 0, k, 0, 0, 0, 0, 0])); time.sleep(.03); c.report(d, 1, bytes(8)); time.sleep(.03)
def move(d, x, y, b=0, w=0): c.report(d, 3, bytes([b, x & 255, x >> 8 & 15 | (y & 15) << 4, y >> 4 & 255, w & 255]))
def where(): return tuple(map(int, re.findall(r'at column (\d+) row (\d+)', said('mouse'))[-1]))
def pair(d, number=lambda n: n, good=True):
    n = len(v.text()); v.run('bluetooth add', 'Which one?', 60); m = re.search(r'(\d) +' + re.escape(d.name), re.sub('\x01.', '', v.text()[n:])); assert m, v.text()[n:]; v.mark = len(v.text()); v.type(m[1])
    if d.keys:
        v.wait('on the new keyboard', 30); k = int(re.findall(r'Type (\d{6}) on', re.sub('\x01.', '', v.text()[n:]))[-1]); time.sleep(.3)
        if d.le: d.typed = number(k); d.pin_.set()
        else: until(lambda: d.wait, 'the question for the number'); d.wait(number(k))
    v.wait('is connected.' if good else 'did not work', 60); v.wait('$ '); return re.sub('\x01.', '', v.text()[n:])
def works(d):
    if d.keys: n = len(v.text()); typed(d, 0, 'echo Hello from the air\n'); v.mark = n; v.wait('\nHello from the air', 10); v.wait('$ ')
    else:
        a = where(); [(move(d, 40, 10), time.sleep(.02)) for _ in range(12)]; time.sleep(.3); b = where(); assert b[0] > a[0] and b[1] > a[1], (a, b)
    ok(f'{d.name}: ' + ('typing' if d.keys else f'the pointer moves, {a} to {b}'))
def away(d): c.cut(d, 0x13); d.seen = False; time.sleep(.5)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); part = sys.argv[1] if len(sys.argv) > 1 else ''
def new():
    K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); M = Dev('Air Mouse', '41 22 33 44 55 67', 1, 0, sc=1, rpa=1); start([K, M])
    t = said('bluetooth'); assert 'not started' in t and not c.commands, t; ok('nothing paired: the chip is left alone')
    t = pair(K); size = sum(struct.unpack('<I', (ROOT/'assets/firmware/mediatek/BT_RAM_CODE_MT7961_1_2_hdr.bin').read_bytes()[112 + 64 * i:116 + 64 * i])[0] for i in range(4)); assert c.sent == size, (c.sent, size); ok(f'the chip has its whole program, {size} bytes'); ok('the keyboard is paired, with a number typed on it'); works(K)
    typed(K, 0, 'ls'); c.report(K, 1, bytes([0, 0, 0x2A, 0, 0, 0, 0, 0])); time.sleep(.6); c.report(K, 1, bytes(8)); typed(K, 0, 'echo held\n'); v.wait('\nheld'); ok('a key that is held comes again')
    M.hide(); pair(M); ok('the mouse is paired'); works(M); works(K); away(K); away(M); t = said('bluetooth'); assert t.count('not there') == 2, t; M.hide(); K.seen = M.seen = True; until(lambda: M.cccd and M.enc and K.enc, 'both come back'); time.sleep(.5); works(K); works(M); ok('both came back by themselves, the mouse with another address')
    print(said('bluetooth report')); assert not c.errors, c.errors; v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: K.enc and M.enc, 'both are there after a restart', 60); time.sleep(.5); works(K); works(M); ok('and after a restart'); said('bluetooth off'); assert K.h is None; ok('off')
def old():                                                            # BR/EDR; an ordinary stick, that needs no program
    K = Dev('Old Keys', '00 22 33 44 55 66', 0, 1); M = Dev('Old Mouse', '00 22 33 44 55 67', 0, 0); P = Dev('Older Keys', '00 22 33 44 55 68', 0, 1, old=1); start([K, M, P], vid=0x0A12, pid=1, acl=310)
    pair(K); assert c.sent == 0; ok('a stick from another maker; the keyboard is paired'); works(K); pair(M); works(M); pair(P); ok('one from before 2007, with a PIN'); works(P); works(K)
    away(K); away(M); t = said('bluetooth'); assert t.count('not there') == 2, t
    for d, early in ((K, False), (M, True)): d.seen = True; d.early = early; c.ev(4, d.addr + bytes([0x40 if d.keys else 0x80, 0x25, 0, 1])); until(lambda: d.h is not None and d.enc and d.ch.get(0x13, [0, 0, 0])[2] == 3, d.name + ' comes back'); time.sleep(.5); works(d)
    ok('they come back when they want to, also one that asks before the line is encrypted')
    away(K); K.key = os.urandom(16); K.seen = True; K.early = True; c.ev(4, K.addr + bytes([0x40, 0x25, 0, 1])); until(lambda: K.h is None, 'thrown out'); time.sleep(.5); assert 0x13 not in K.ch; ok('one with the address of a paired keyboard, but not its key, does not get in')
    X = Dev('Stranger', '00 99 33 44 55 66', 0, 1); c.devs.append(X); c.ev(4, X.addr + bytes([0x40, 0x25, 0, 1])); until(lambda: X.turned == 0x0F, 'the stranger is turned away'); ok('a stranger is turned away')
    said('bluetooth remove 1'); t = said('bluetooth'); assert 'Old Keys' not in t and 'Old Mouse' in t, t; ok('forgotten')
def rest():                                                           # Low Energy with the older pairing, small packets, and what goes wrong
    K = Dev('Elder Keys', 'd1 22 33 44 55 66', 1, 1); M = Dev('Elder Mouse', '00 22 33 44 55 67', 1, 0, mtu=23); start([K, M], leacl=27); t = pair(K, lambda n: (n + 1) % 1000000, False); assert 'not the same' in t, t; ok('a wrong number is noticed'); pair(K); ok('the right one is taken'); works(K); pair(M); works(M)
    v.key('caps_lock'); until(lambda: K.leds == 2, 'the light for Caps Lock'); v.key('caps_lock'); until(lambda: K.leds == 0, 'the light goes out'); ok('the light for Caps Lock'); time.sleep(.3); a = c.report; a(K, 1, bytes([0, 0, 4, 5, 6, 7, 8, 9])); c.cut(K, 8); time.sleep(2.5); v.key('ret'); time.sleep(1); n = len(v.text()); time.sleep(1); assert len(v.text()) - n < 40, 'a key hangs'; ok('no key hangs when the line breaks off'); until(lambda: K.enc, 'it is back'); time.sleep(.5); works(K)
    away(M); M.wrong = True; M.seen = True; v.wait('has forgotten this PC', 20); M.wrong = False; pair(M); works(M); ok('one that has forgotten this PC: it says so, and can be paired again')
def window():                                                         # the window: Start+K, and the sign in the top bar
    K = Dev('Old Keys', '00 22 33 44 55 66', 0, 1); M = Dev('Air Mouse', '41 22 33 44 55 67', 1, 0, sc=1, rpa=1); start([K, M]); log = lambda n: v.text()[n:]; M.seen = False
    def keys(*k):
        for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.2)
    def look(): keys('ret'); until(lambda: c.scan, 'it looks around', 30); until(lambda: not c.scan, 'it stops', 20); time.sleep(.8)
    n = len(v.text()); keys(('meta_l', 'k')); time.sleep(.5); v.shot('bt_empty'); assert 'menu: Bluetooth' in log(n) and not c.commands; ok('the window; the chip is left alone')
    look(); v.shot('bt_found'); keys('ret'); until(lambda: K.wait, 'the number'); time.sleep(.6); v.shot('bt_number'); keys('esc'); until(lambda: K.h is None, 'stopped'); time.sleep(.6); v.shot('bt_stopped'); assert 'is paired' not in v.text(); ok('Esc stops the pairing'); K.wait = None
    look(); keys('ret'); until(lambda: K.wait, 'the number again'); K.wait(K.pass_ + 1); time.sleep(1.5); v.shot('bt_wrong'); assert 'is paired' not in v.text(); K.wait = None; look(); keys('ret'); until(lambda: K.wait, 'the number'); K.wait(K.pass_); until(lambda: 'Old Keys is paired' in v.text(), 'paired'); time.sleep(1); v.shot('bt_paired'); ok('a wrong number, then the right one')
    keys('esc'); v.mark = len(v.text()); works(K); keys(('meta_l', 'k')); M.seen = True; M.slow = 1.5; M.hide()
    n = len(v.text()); keys('esc', ('meta_l', 'k'), 'down', 'ret'); until(lambda: c.scan, 'it looks around', 20); time.sleep(1.5); v.shot('bt_looks'); keys('up', 'ret', 'f1'); until(lambda: 'notify: Bluetooth: Air Mouse is connected' in log(n), 'the notification', 20); time.sleep(1); v.shot('bt_toast'); works(M); ok('chosen while it still looks around, and the window closed meanwhile')
    keys(('meta_l', 'k')); time.sleep(.4); v.shot('bt_two'); keys('delete'); time.sleep(.3); v.shot('bt_sure'); assert 'is forgotten' not in log(n); keys('delete'); until(lambda: 'Old Keys is forgotten' in log(n) and K.h is None, 'forgotten'); time.sleep(.3); v.shot('bt_forgot'); ok('Del asks first, then forgets')
    keys('up'); keys('ret'); until(lambda: M.h is None, 'off'); time.sleep(1); v.shot('bt_off'); keys('ret'); until(lambda: M.enc, 'on again, and the mouse is back', 30); time.sleep(1); v.shot('bt_on'); ok('off and on')
def own():
    K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); M = Dev('Old Mouse', '00 22 33 44 55 77', 0, 0); start([K, M]); until(lambda: '(QEMU USB Mouse)' in v.text(), 'the mouse at the same controller')
    t = said('bluetooth report', 'Nothing is paired'); v.wait('$ '); assert re.search(r'port \d 0627:0001, class 00', t) and '0e8d:7961, class e0/01/01, Bluetooth' in t and 'address   01:02' in t, t; ok('taken from the firmware: a mouse and the chip, and it has its program')
    pair(K); works(K); M.hide() if M.le else None; pair(M); works(M); n = len(v.text()); said('bluetooth off'); until(lambda: '(QEMU USB Mouse)' in v.text()[n:], 'the firmware has its controller back'); ok('off: the firmware has its controller back, and the mouse there works again')
    K.seen = M.seen = True; said('bluetooth on'); until(lambda: K.h is not None and K.enc, 'back', 30); time.sleep(1); works(K); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: K.h is not None and K.enc, 'there after a restart', 60); time.sleep(1); works(K); ok('and after a restart')
def listen(d, freqs, what):                                             # by a program that is not ours: which tones, and is anything between them
    import numpy as np
    f = B/'heard.sbc'; f.write_bytes(d.sbc); subprocess.run(['sbcdec', '-f', str(B/'heard.au'), str(f)], check=True, capture_output=True); b = (B/'heard.au').read_bytes(); hz = struct.unpack('>I', b[16:20])[0]
    x = np.frombuffer(b[struct.unpack('>I', b[4:8])[0]:], '>i2').astype(float).reshape(-1, 2); assert hz == (48000 if d.conf[0] & 0x10 else 44100); got = []
    for want, side in freqs:
        y = x[:, side]; w = 4096; best = 0
        for o in range(0, len(y) - w, w // 2):
            s = np.abs(np.fft.rfft(y[o:o + w] * np.hanning(w))) ** 2; k = round(want * w / hz); clean = 10 * np.log10(s[k - 4:k + 5].sum() / (s.sum() - s[k - 4:k + 5].sum() + 1e-9)); best = max(best, clean if s.max() > 1e10 else 0)
        got.append(best); assert best > 25, (what, want, best)
    a = [t for t, n in d.packets]; gap = max(j - i for i, j in zip(a, a[1:])); sent = sum(n for t, n in d.packets) * 128 / hz; print(f'        {what}: {len(a)} packets, {sent:.1f} s of sound in {a[-1] - a[0]:.1f} s, longest pause {gap * 1000:.0f} ms, tones cleaner than the rest by {[round(g) for g in got]} dB'); return hz
def phones():                                                         # headphones: found, paired, heard; gone and back in every way
    H = Phones('Air Max', '00 22 33 44 55 70'); K = Dev('Old Keys', '00 22 33 44 55 66', 0, 1); start([H, K]); pair(H); assert H.state == 'open' and H.conf[0] == 0x11, (H.state, H.conf); ok('headphones are found, paired and connected')
    t = said('bluetooth'); assert 'connected, headphones' in t, t; H.packets = []; H.sbc = b''; said('sound test'); until(lambda: H.starts, 'the start'); time.sleep(1); assert listen(H, [(440, 0), (660, 1)], '48 kHz') == 48000; ok('both tones arrive clean, each on its own ear')
    until(lambda: H.stops, 'they may rest when nothing plays', 15); ok('nothing plays: they are told so'); pair(K); works(K); n = H.starts; said('sound jingle'); until(lambda: H.starts > n, 'the jingle'); works(K); ok('typing while it plays')
    v.key('meta_l', 'k'); time.sleep(.6); v.shot('bt_phones'); v.key('esc'); time.sleep(.3); assert 'Volume 30' in said('volume'); said('volume 35'); n = H.starts; said('sound jingle'); time.sleep(1); c.cut(H, 0x13); time.sleep(1); assert 'Volume 25' in said('volume'); works(K); said('sound test'); time.sleep(3); ok('gone in the middle of the jingle; they have a volume of their own')
    t = said('bluetooth'); assert t.count('not there') == 1, t; H.clear(); t = said('bluetooth connect'); assert 'Air Max: connected' in t and H.state in ('open', 'plays'), t; ok('called back'); assert 'Volume 35' in said('volume'); time.sleep(5); H.sbc = b''; H.packets = []; said('sound test'); time.sleep(1); listen(H, [(440, 0), (660, 1)], 'again')
    away(H); t = said('bluetooth connect'); assert 'does not answer' in t, t; ok('not there: it says so'); H.clear(); H.seen = True; H.leads = True; c.ev(4, H.addr + b'\x18\4\x24\1'); until(lambda: H.h is not None and H.ch.get('media', [0, 0, 0])[2] == 3, 'they come and lead'); assert H.found and b'\x19\x11\x0a' in H.found and b'\x09\x01\x03' in H.found, H.found; assert H.conf == bytes([0x21, 0x15, 2, 40]), H.conf
    time.sleep(1); said('sound test'); time.sleep(1); assert listen(H, [(440, 0), (660, 1)], 'they lead, 44.1 kHz') == 44100; ok('they come by themselves, ask what is here, and choose 44.1 kHz')
    c.cut(H, 8); H.leads = False; H.clear(); until(lambda: H.state in ('open', 'plays'), 'called again after the line broke', 40); ok('out of reach and back: called again'); time.sleep(1); H.clear(); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: H.state in ('open', 'plays'), 'there after a restart', 60); ok('and after a restart'); print(said('bluetooth report'))
part_ = {'phones': phones, 'window': window, 'new': new, 'old': old, 'rest': rest, 'own': own}
for p in [part] if part else ('window', 'new', 'old', 'rest', 'phones'): part_[p]()
assert not c.errors, c.errors; v.quit(); print('ALL PASSED')
