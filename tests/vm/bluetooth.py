#!/usr/bin/env python3
"""Bluetooth, with a chip and devices made of Python (btchip.py) at QEMU's USB: loading its program, pairing keyboards and mice of both kinds, typing and moving, going away and coming back, wrong numbers and strangers.
Needs a QEMU with usb-redir (Debian's and Arch's have it). "old", "new", "rest", "phones", "wheel" (headphones with a volume of their own, and the command devices), "load" (a chip that is slow or hangs while it gets its program), "channel" (headphones that are not ready at once) and "program" (what a program for Linux plays) each do a part of it, and can run beside each other in trees of their own.
"own" is for a build with -DBT_OWN=16 in src/build.lst: the chip hangs at a second USB controller, as if the firmware had left it out, and sildenOS' own driver (xhci.c) takes that one over.
"lend" is for -DBT_OWN=16 -DBT_KNOWN -DBT_SLOW=5000: the firmware has the chip, but is slow. "deaflend" is for -DBT_OWN=16 -DBT_KNOWN -DBT_DEAF. "deaf" is for a build with -DBT_DEAF: the firmware listens for data, but never brings any. "dock" is for the same build as "own": a hub with keyboard, mouse and a USB drive is at that controller too, as with a dock. The chip is used beside the firmware's driver, and nothing else may stop working, also when that goes wrong. "vain", also the same build: a controller without the chip is taken from the firmware only once."""
import math, re
from vm import *
from btchip import *
def ok(s): print('  ok  ', s, flush=True)
def start(devs, **k):
    global v, c
    x2 = ['-device', 'qemu-xhci,id=x2,addr=0x10']
    p = str(B/'bt.sock'); pathlib.Path(p).unlink(missing_ok=True); c = Chip(p, devs, **k); VM.more = ['-chardev', f'socket,id=bt,path={p}', *(x2 + ['-device', 'usb-mouse,bus=x2.0', '-device', 'usb-redir,chardev=bt,id=btdev,bus=x2.0,port=4'] if part in ('own', 'talkown') else x2 + DOCK if part in ('dock', 'lend', 'deaflend') else x2 + CAM if part == 'vain' else ['-device', 'usb-redir,chardev=bt,id=btdev'])]; VM.more += ['-drive', f'if=none,id=st,format=raw,file={B/"dock.img"}', '-device', 'usb-storage,drive=st'] if part in ('talks', 'talks2', 'talkend', 'talkown', 'talkloop', 'record') else []; VM.more += ['-audiodev', f'wav,id=a,path={B/"room.wav"},out.frequency=48000', '-device', 'intel-hda,id=h0,addr=0x11', '-device', 'hda-output,audiodev=a'] if any(d.snd for d in devs) else []; v = VM('usb', '--full'); v.wait('READY', 150); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(1)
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
BEEP = r'''
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(void) {                                                      /* 8 s, and how evenly it goes on: a video follows this clock */
    static short b[8 * 48000][2]; int h = open("/dev/sound", O_WRONLY), i, n, left, all = sizeof b, at = 0; double t0, step, worst = 0; long heard, was = 0; if (h < 0) { puts("beep: no /dev/sound"); return 1; }
    for (i = 0; i < 8 * 48000; i++) b[i][0] = 9000 * sin(i * 440 * 6.283185307 / 48000), b[i][1] = 9000 * sin(i * 660 * 6.283185307 / 48000);
    t0 = step = ms(); while (was < all) { struct pollfd p = { h, POLLOUT, 0 }; if (at < all && poll(&p, 1, 5) == 1) { n = write(h, (char *)b + at, all - at < 8192 ? all - at : 8192); if (n > 0) at += n; } else if (at >= all) usleep(5000);
        ioctl(h, FIONREAD, &left); heard = at - left; if (heard > was) { if (ms() - step > worst && was) worst = ms() - step; was = heard; step = ms(); } else if (ms() - step > 5000) break; }
    printf("beep: %d ms, longest wait %d\n", (int)(ms() - t0), (int)worst); return 0;
}'''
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
def load():                                                           # the start of the chip: in small pieces, so that everything else goes on. The chip is quick, slow, silent for a while, silent for good
    H = Phones('Air Max', '00 22 33 44 55 70'); start([H]); said('echo ok > /home/x')
    def held(n): t = v.text()[n:]; h = re.findall(r'held up for longer than (\d+) ms \(([^)]*)\)', t); print('       ', re.findall(r'on after \d+ ms', t), h, re.findall(r'held up for \d+ ms: .*', t)); return int(h[-1][0]) if h else None
    def again(**k): said('bluetooth off'); c.fw = c.on = False; c.sent = 0; c.wmt = b''; [setattr(c, a, b) for a, b in k.items()]; n = len(v.text()); return n, said('bluetooth on', t=120)
    n = len(v.text()); t = said('bluetooth on', t=120); assert 'Bluetooth is on' in t and c.sent > 500000, t[-400:]; quick = held(n); assert quick < 100, quick; ok('a quick chip')
    n, t = again(lazy=.003); assert 'Bluetooth is on' in t, t[-400:]; assert held(n) < 100; ok('a slow chip')
    n, t = again(lazy=0, busy={100000: 1.5, 300000: .3, 536000: 1}); assert 'Bluetooth is on' in t, t[-400:]; assert held(n) < 150 and not c.errors, c.errors; ok('a chip that does not answer for more than a second, twice')
    n, t = again(busy={200000: 1000}); assert 'does not start: the chip stopped at byte' in t, t[-400:]; print('       ', re.findall(r'held up for \d+ ms: .*', v.text()[n:])); c.nak = 0; c.held = []; ok('a chip that hangs: given up, and said so')
    n, t = again(busy={}); assert 'Bluetooth is on' in t, t[-400:]; pair(H); ok('and it works after that')
    c.forget = True; H.clear(); v.run('reboot'); v.wait('READY', 150); t = v.text(); i = t.rindex(' kernel\n'); print('       ', re.findall(r'start: .*|on after \d+ ms.*|bluetooth: .* found after.*', t[i:])); assert t.index('found after', i) < t.index('READY', i); v.wait('$ '); until(lambda: H.state in ('open', 'plays'), 'there after a restart', 60); ok('after a restart the chip is found behind the splash screen')
    said('bluetooth remove 1'); c.forget = True; v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: 'on after' in v.text()[v.text().rindex(' kernel\n'):], 'started with nothing paired', 60); ok('also when nothing is paired, as this PC has a chip')
    c.forget = True; c.lazy = .01; v.run('reboot'); until(lambda: not c.forget and c.sent > 50000, 'the program is on its way', 150); v.cmd('system_reset'); v.mark = len(v.text()); c.lazy = 0; v.wait('READY', 150); v.wait('$ '); time.sleep(3); k = v.text()[v.text().rindex(' kernel\n'):]; assert 'so it is off now' in k and 'on after' not in k, k[-800:]; ok('a start that did not end is not tried again by itself')
def lend():                                                           # the firmware's driver has the chip and is slow (5 ms for a question): its pipe for questions is ours while the program is loaded, and then the firmware's again
    K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); subprocess.run(['truncate', '-s', '64M', str(B/'dock.img')]); subprocess.run(['mkfs.vfat', '-n', 'DOCKSTICK', str(B/'dock.img')], check=True, capture_output=True); start([K]); until(lambda: '(QEMU USB Mouse)' in v.text() and 'drives: DOCKSTICK' in v.text(), 'the dock', 40); time.sleep(1); said('echo ok > /home/x'); said('cp /system/kernel.efi /usb/DOCKSTICK/k0')
    def again(t=120, fault=0, **k): said('bluetooth off'); fault and said(f'echo {fault} > /home/fault'); c.fw = c.on = False; c.sent = 0; c.wmt = b''; [setattr(c, a, b) for a, b in k.items()]; n = len(v.text()); r = said('bluetooth on', t=t); t = v.text()[n:]; print('       ', *re.findall(r'(?:bluetooth: (?:(?:the firmware.s driver takes|our own driver)|\d+ pieces|program loaded|on after|our own way)|usb: |held up).*', t), sep='\n        '); return r, t
    def dock(when): n = len(v.text()); said('cp /usb/DOCKSTICK/k0 /home/k1'); t = said('cmp /home/k1 /system/kernel.efi && echo same'); assert 'same' in t, t; v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': a, 'value': -100}} for a in 'xy']); assert 'is gone' not in v.text()[n:]; ok(when)
    r, t = again(); assert 'Bluetooth is on' in r, r; m = re.search(r'program loaded, (\d+) ms', t); assert 'our own driver goes on' in t and int(m[1]) < 9000, t; assert not c.errors, c.errors; ok('a slow firmware: our own driver takes the chip over'); dock('mouse and drive at the same controller do not notice'); pair(K); works(K)
    r, t = again(lazy=.003); assert 'Bluetooth is on' in r and 'our own driver goes on' in t, t; until(lambda: K.h is not None and K.enc, 'back', 60); time.sleep(1); works(K); ok('a slow chip')
    r, t = again(lazy=0, busy={100000: 1.2, 300000: .3}); assert 'Bluetooth is on' in r, t; ok('one that does not answer for more than a second')
    r, t = again(busy={200000: 1000}); assert 'does not start: the chip stopped at byte' in r, r; c.nak = 0; c.held = []; r, t = again(busy={}); assert 'Bluetooth is on' in r and 'our own driver goes on' in t, t; dock('one that hangs is given up; works the next time')
    r, t = again(180, 1); assert 'Bluetooth is on' in r and 'cannot take over' in t, t; until(lambda: K.h is not None and K.enc, 'back', 60); time.sleep(1); works(K); dock('where the controller does not allow it: slowly, through the firmware'); said('rm -f /home/fault')
    K.seen = False
    for when, k in (('the ring for orders is lost meanwhile', 0), ('the pipes cannot be put back', 1)):      # after such a thing that controller is left alone until the next start
        if k: said('bluetooth off'); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: 'DOCKSTICK' in said('drives'), 'the dock'); time.sleep(8); r, t = again(180); assert 'our own driver goes on' in t, t
        n = len(v.text()); r, t = again(180, 3) if not k else (said('echo 1 > /home/fault'), said('bluetooth off')); until(lambda: 'is started anew by the firmware' in v.text()[n:], 'the firmware starts it anew'); until(lambda: '(QEMU USB Mouse)' in v.text()[n:] and 'drives: DOCKSTICK' in v.text()[n:], 'everything is back', 40); time.sleep(3); v.run(''); said('rm -f /home/fault')
        r, t = again(180); assert 'Bluetooth is on' in r, r; K.seen = True; K.enc = False; until(lambda: K.h is not None and K.enc, 'back', 60); time.sleep(1); works(K); dock(when + ': the firmware brings everything back, and the chip works at the next try'); K.seen = False
def deaf():                                                           # a build with -DBT_DEAF: the firmware never brings data from the chip. Our own driver takes over. "deaflend": with -DBT_OWN=16 -DBT_KNOWN as well, where that can be refused
    H = Phones('Air Max', '00 22 33 44 55 70'); own_ = part == 'deaflend'; (subprocess.run(['truncate', '-s', '64M', str(B/'dock.img')]), subprocess.run(['mkfs.vfat', '-n', 'DOCKSTICK', str(B/'dock.img')], check=True, capture_output=True)) if own_ else 0; start([H]); said('echo ok > /home/x'); n = len(v.text()); pair(H); t = v.text()[n:]; assert 'the firmware brings no data' in t and 'our own driver goes on' in t and H.state in ('open', 'plays'), t
    def hears(): H.packets = []; H.sbc = b''; said('sound test'); until(lambda: len(H.packets) > 100, 'sound'); listen(H, [(440, 0), (660, 1)], 'the tone')
    hears(); ok('data comes in the other way, and the headphones play'); t = said('devices') + said('net report') + said('bluetooth report'); print(t); hears(); ok('also after the list of devices was asked for'); assert not c.errors, c.errors
    n = len(H.packets); c.tardy = 9; said('sound test'); until(lambda: len(H.packets) > n + 90, 'sound'); c.tardy = 0; assert not c.errors, c.errors; ok('late answers: nothing comes twice, nothing is lost'); until(lambda: H.state == 'open', 'the end of the sound', 30); H.clear(); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: H.state in ('open', 'plays'), 'back after a restart', 90); hears(); assert not c.errors, c.errors; ok('and after a restart')
    if own_: said('echo 1 > /home/fault'); until(lambda: H.state == 'open', 'the end of the sound', 30); H.clear(); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: H.state in ('open', 'plays'), 'back once more', 90); assert 'so it is fetched' in v.text()[v.text().rindex(' kernel\n'):]; hears(); assert not c.errors, c.errors; ok('where our own driver cannot take over: the data is fetched through the firmware')
def talks():                                                          # the microphone of a headset, in calls (Hands-Free Profile). For a build with -DMIC_TEST (micstub.c); "talkown": with -DBT_OWN=16 as well, then the chip is our own driver's. Otherwise it is the firmware's, and lent to us for that
    import numpy as np
    H = Phones('Air Max', '00 22 33 44 55 70', wheel=100); H.handsfree(); subprocess.run(['truncate', '-s', '64M', str(B/'dock.img')]); subprocess.run(['mkfs.vfat', '-n', 'DOCKSTICK', str(B/'dock.img')], check=True, capture_output=True); start([H]); until(lambda: 'drives: DOCKSTICK' in v.text(), 'the drive', 40); turn = [0]
    def music(what): H.packets = []; H.sbc = b''; said('sound test'); until(lambda: len(H.packets) > 100, 'sound'); listen(H, [(440, 0), (660, 1)], 'the tone'); assert not c.errors, c.errors; ok(what)
    def mic(hz, rate, least=25, holes=.5, sec=4):                       # what the program got: the right pitch, nothing missing, nothing between
        turn[0] += 1; n = f'm{turn[0]}.raw'; time.sleep(sec); t = said('micstub save'); said(f'cp /home/mic.raw /usb/DOCKSTICK/{n}'); time.sleep(3); r = subprocess.run(['mcopy', '-n', '-i', str(B/'dock.img'), '::' + n, '-'], capture_output=True).stdout; got = int(re.search(r'samples at (\d+)', t)[1]); assert got == rate, t
        x = np.frombuffer(r, '<i2').astype(float)[rate // 2:]; assert len(x) > rate * (sec - 1), len(x); w = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; k = round(hz * len(x) / rate); m = int(8 + len(x) / rate * 3); p = np.argmax(w) * rate / len(x); clean = 10 * np.log10(w[k - m:k + m].sum() / (w.sum() - w[k - m:k + m].sum() + 1)); u = rate // 100; e = np.sqrt((x[:len(x) // u * u].reshape(-1, u) ** 2).mean(1)); print(f'        {len(x) / rate:.1f} s, {p:.1f} Hz, {clean:.0f} dB cleaner than the rest, quietest hundredth {e.min() / np.median(e):.2f}'); assert abs(p - hz) < 3 and clean > least and e.min() > holes * np.median(e); return clean
    def back(freqs, rate):                                              # what is played, as the headset hears it
        c.heard_ = b''; said('sound test'); time.sleep(2.5); b = c.heard_
        if rate == 16000:
            i = b.index(b'\x01\x08\xad'); b = b''.join(b[k + 2:k + 59] for k in range(i, len(b) - 59, 60)); b = subprocess.run(['ffmpeg', '-v', 'error', '-f', 'sbc', '-i', '-', '-f', 's16le', '-ar', '16000', '-ac', '1', '-'], input=b, capture_output=True).stdout
        x = np.frombuffer(b[:len(b) // 2 * 2], '<i2').astype(float); k = np.nonzero(abs(x) > 300)[0]; x = x[k[0]:k[-1]]; w = np.abs(np.fft.rfft(x)) ** 2; f = np.fft.rfftfreq(len(x), 1 / rate); part = [w[abs(f - q) < 15].sum() / w.sum() for q in freqs]; print(f'        {len(x) / rate:.1f} s come to the headset:', ', '.join(f'{q} Hz {p:.0%}' for q, p in zip(freqs, part))); assert sum(part) > .95 and min(part) > .15, part
    def begins(wide, what, t=30): assert 'bt_mic says 1' in said('micstub on'); until(lambda: c.sco and vtext('the microphone is on'), 'a call: ' + what, t); assert c.wide == wide
    mark = [0]; vtext = lambda x: x in v.text()[mark[0]:]
    def fresh(): mark[0] = len(v.text()); c.links = []
    def ends(): said('micstub off'); until(lambda: c.sco is None and H.state in ('open', 'plays') and c.alt == 0 and not H.call, 'the call ends')
    def sw(on): t = said('devices'); m = re.search(r'(\d+)  Air Max, microphone', t)[1]; return said(f'devices {"on" if on else "off"} {m}')
    pair(H); music('as before'); assert 'there 0' in said('micstub') and 'bt_mic says 0' in said('micstub on') and not c.links and 'line' not in H.ch and re.search('Air Max, microphone +OFF', said('devices')); said('micstub off'); ok('the microphone is off by itself: nobody can listen, and the headset is not even asked')
    fresh(); print(sw(1)); until(lambda: vtext('call: ready'), 'the line for calls', 30); print('       ', H.said, H.lines); assert 'there 1 Air Max' in said('micstub') and not c.links and H.state in ('open', 'plays') and re.search('Air Max, microphone +ON', said('devices')); music('switched on: ready, and the sound is still the good one')
    if part == 'talkloop':
        for i in range(12): fresh(); begins(True, 'mSBC'); time.sleep(3); ends(); print('       ', i)
        return
    if part not in ('talks2', 'talkend'):
        fresh(); begins(True, 'mSBC'); assert c.links == [(True, 0x380, 13, 2)] and H.call == 1 and c.alt == (6 if c.six else 1), (c.links, H.call, c.alt); mic(1000, 16000); H.tone = 2500; time.sleep(1); said('micstub on'); mic(2500, 16000); back([440, 660], 16000); assert not c.errors, c.errors; assert 'listening' in said('devices'); v.shot('bt_call'); ok('a program listens: mSBC, the tone of the microphone arrives, and what is played goes to the headset')
        print(said('bluetooth report')); ends(); assert H.call == 0; music('nobody listens any more: the good sound again'); print('\n'.join(re.findall(r'bluetooth: call: .*', v.text()[mark[0]:])))
        fresh(); H.tone = 1000; begins(True, 'again'); c.lose = .04; c.t_lose = 1; said('micstub on'); mic(1000, 16000, 14, .3); c.lose = 0; ends(); ok('4 of 100 packets are lost: heard without holes')
        fresh(); c.six = False; c.why_not = lambda wide, typ: 0x11 if typ == 0x380 and wide else 0; begins(True, 'the other link'); assert [x[1] for x in c.links] == [0x380, 0x3C8]; said('micstub on'); mic(1000, 16000); ends(); c.why_not = 0; ok('one kind of link refused: the next one')
        fresh(); c.why_not = lambda wide, typ: 0x1A if wide else 0; H.codec = 2; begins(False, 'plain samples'); assert H.codec == 1; said('micstub on'); mic(1000, 8000); back([440, 660], 8000); ends(); c.why_not = 0; music('no link for mSBC: 8 kHz, both ways')
        fresh(); c.dry = True; said('micstub on'); until(lambda: vtext('the next way') or vtext('nothing comes in'), 'nothing comes', 30); time.sleep(4); c.dry = False; until(lambda: c.sco and vtext('nothing comes in') and v.text()[mark[0]:].count('the microphone is on') > 1, 'another way', 60); time.sleep(4); said('micstub off'); until(lambda: c.sco is None and H.state in ('open', 'plays'), 'the end', 30); ok('a link that brings nothing: noticed, and another way is tried')
        return
    if part != 'talkend':
        fresh(); c.why_not = 0x0D; said('micstub on'); until(lambda: vtext('gives no sound') or vtext('does not open the link for its voice'), 'given up', 60); time.sleep(12); n = len(c.links); time.sleep(8); assert len(c.links) == n; said('micstub off'); c.why_not = 0; music('every link refused: said so, not tried for ever, and the music goes on')
        fresh(); begins(True, 'before it goes'); c.cut(H, 8); time.sleep(1); assert 'there 0' in said('micstub'); H.clear(); H.rf = {}; until(lambda: H.h is not None and c.sco and v.text()[mark[0]:].count('the microphone is on') > 1, 'back, and the microphone too', 60); said('micstub on'); mic(1000, 16000); ends(); music('gone in the middle of a call: back by itself, and the call as well')
        for mood, what in (('garbage', 'nonsense in its orders and its list'), ('no codec', 'no answer about the codec'), ('refuse line', 'the line for calls refused')):
            fresh(); sw(0); time.sleep(1); H.mood = [mood]; H.said = []; H.lines = []; sw(1); time.sleep(8); said('micstub on'); time.sleep(14); said('micstub off'); time.sleep(3); H.mood = []; print('\n'.join(re.findall(r'bluetooth: call: .*', v.text()[mark[0]:])[-6:])); c.errors[:] = [e for e in c.errors if not e.startswith('no answer to the headset') and 'AT+' not in e]; until(lambda: H.state in ('open', 'plays') and c.sco is None, 'the music', 20); music(what + ': nothing breaks')
        fresh(); sw(0); c.cut(H, 0x13); time.sleep(1); H.clear(); H.handsfree(codecs=(1,), feat=0x1C); sw(1); said('bluetooth connect'); until(lambda: vtext('call: ready'), 'an older headset', 40); begins(False, 'CVSD'); said('micstub on'); mic(1000, 8000); ends(); assert not any('BCS' in x for x in H.lines), H.lines; ok('one that knows no codecs but the old one')
    fresh(); c.cut(H, 0x13); time.sleep(1); H.clear(); H.handsfree(); H.leads = True; c.ev(4, H.addr + b'\x18\4\x24\1'); until(lambda: H.h is not None and H.ch.get('media', [0, 0, 0])[2] == 3, 'they come back', 30); H.comes(4); until(lambda: vtext('call: ready'), 'its own line', 20); begins(True, 'by its own line'); said('micstub on'); mic(1000, 16000); ends(); assert not c.errors, c.errors; ok('the headset opens the line for calls by itself')
    fresh(); sw(0); c.cut(H, 0x13); time.sleep(1); H.clear(); H.leads = False; H.handsfree(chan=0); said('bluetooth connect'); sw(1); until(lambda: vtext('no microphone that sildenOS knows'), 'headphones without one', 30); assert 'there 0' in said('micstub') and 'they have none' in said('devices'); music('headphones without a microphone'); print(said('bluetooth report'))
def record():                                                         # the whole way: the command record hears the headset (mic.c, bluetooth.c), once by itself chosen, and once when the headset goes meanwhile
    import numpy as np, wave
    H = Phones('Air Max', '00 22 33 44 55 70', wheel=100); H.handsfree(); subprocess.run(['truncate', '-s', '64M', str(B/'dock.img')]); subprocess.run(['mkfs.vfat', '-n', 'DOCKSTICK', str(B/'dock.img')], check=True, capture_output=True); start([H]); until(lambda: 'drives: DOCKSTICK' in v.text(), 'the drive', 40); pair(H)
    def wav(n): time.sleep(2); r = subprocess.run(['mcopy', '-n', '-i', str(B/'dock.img'), '::' + n, '-'], capture_output=True).stdout; (B/'r.wav').write_bytes(r); w = wave.open(str(B/'r.wav')); assert w.getframerate() == 48000; return np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(float)
    t = said('sound input'); assert 'over Bluetooth' not in t, t; t = said('devices'); m = re.search(r'(\d+)  Air Max, microphone +OFF', t)[1]; said('devices on ' + m); until(lambda: 'call: ready' in v.text(), 'the line for calls', 30); t = said('sound input'); assert 'Air Max' in t and 'over Bluetooth' in t, t; ok('switched on: it is the one that is used')
    v.run('record /usb/DOCKSTICK/a.wav 8', 's in /usb', 40); x = wav('a.wav'); assert len(x) == 8 * 48000, len(x); x = x[3 * 48000:]; w = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / 48000); near = w[abs(f - H.tone) < 10].sum() / w.sum(); e = np.sqrt((x[:len(x) // 480 * 480].reshape(-1, 480) ** 2).mean(1)); print(f'        {f[w.argmax()]:.1f} Hz, {near:.2%} of it the tone, quietest hundredth {e.min() / np.median(e):.2f}'); assert near > .98 and e.min() > .5 * np.median(e)
    until(lambda: c.sco is None and H.state in ('open', 'plays') and not H.call, 'the call ends'); ok('record: the tone of the headset, all eight seconds, then the good sound again')
    v.run('record /usb/DOCKSTICK/b.wav 10', 'listens for'); time.sleep(4); c.cut(H, 0x13); H.clear(); v.wait('s in /usb', 30); x = wav('b.wav'); assert len(x) == 10 * 48000, len(x); assert not c.errors, c.errors; ok('the headset is gone in the middle: silence, and the recording has its full length')
def channel():                                                        # headphones that do not open their channel for sound at once
    def hears(H): H.packets = []; H.sbc = b''; said('sound test'); until(lambda: len(H.packets) > 100, 'sound'); listen(H, [(440, 0), (660, 1)], 'the tone')
    names = {'wait': 'they let us wait for six seconds', 3: 'refused once, the line is not safe enough', 4: 'refused once, no room', 'silent': 'no answer to the first question', 'cross': 'both ask at the same moment', 'hangup': 'they hang up: once more from the start'}; H = Phones('Air Max', '00 22 33 44 55 70'); start([H]); first = True
    for m, what in names.items():
        H.moods = [m]; H.asks = []; H.key = None; pair(H); assert H.state in ('open', 'plays') and H.asks[0] == m, (H.state, H.asks); hears(H) if m in ('wait', 'cross', 'hangup') else None; assert not c.errors, c.errors; ok(what); said('bluetooth remove 1'); until(lambda: H.h is None, 'gone'); H.clear(); time.sleep(.5)
    H.moods = [4] * 50; t = pair(H, good=False); assert 'refuses its channel for sound (4, it has no room)' in t, t; t = said('bluetooth'); assert 'Air Max' in t and 'not there' in t, t; ok('refused every time: it says why, and they stay paired')
    H.moods = []; H.clear(); until(lambda: H.state in ('open', 'plays'), 'called again by itself', 60); hears(H); ok('and called again a little later')
    said('bluetooth remove 1'); until(lambda: H.h is None, 'gone'); H.clear(); H.moods = ['hangup'] * 9; t = pair(H, good=False); assert 'it hung up (13) when it was asked for its channel' in t, t; ok('they hang up every time: it says so')
    H.moods = []; H.clear(); until(lambda: H.state in ('open', 'plays'), 'called again', 60); c.cut(H, 0x13); time.sleep(1); H.clear(); H.leads = True; c.ev(4, H.addr + b'\x18\4\x24\1'); until(lambda: H.h is not None and H.ch.get('media', [0, 0, 0])[2] == 3, 'they come back by themselves', 30); hears(H); ok('they come back by themselves'); c.tardy = 9; H.packets = []; said('sound test'); until(lambda: len(H.packets) > 90, 'sound'); c.tardy = 0; assert not c.errors, c.errors; ok('a chip that says late that it has a packet: none comes twice, none is lost'); print(said('bluetooth report')); print('\n'.join(re.findall(r'bluetooth: .*', v.text())[-60:]))
def own():
    K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); M = Dev('Old Mouse', '00 22 33 44 55 77', 0, 0); start([K, M]); until(lambda: '(QEMU USB Mouse)' in v.text(), 'the mouse at the same controller')
    t = said('bluetooth report', 'Nothing is paired'); v.wait('$ '); assert re.search(r'port \d 0627:0001, class 00', t) and '0e8d:7961, class e0/01/01, Bluetooth' in t and 'address   01:02' in t, t; ok('taken from the firmware: a mouse and the chip, and it has its program')
    pair(K); works(K); M.hide() if M.le else None; pair(M); works(M); n = len(v.text()); said('bluetooth off'); until(lambda: '(QEMU USB Mouse)' in v.text()[n:], 'the firmware has its controller back'); ok('off: the firmware has its controller back, and the mouse there works again')
    K.seen = M.seen = True; said('bluetooth on'); until(lambda: K.h is not None and K.enc, 'back', 30); time.sleep(1); works(K); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: K.h is not None and K.enc, 'there after a restart', 60); time.sleep(1); works(K); ok('and after a restart')
    # a dock is plugged in at the controller that is ours alone: the firmware gets it back at once, and the chip is then used beside it
    n = len(v.text()); K.enc = False; assert 'return' in v.cmd('device_add', driver='usb-hub', id='h1', bus='x2.0', port='3'); assert 'return' in v.cmd('device_add', driver='usb-kbd', id='k3', bus='x2.0', port='3.1'); until(lambda: 'something new at port' in v.text()[n:], 'it is noticed'); until(lambda: 'usb: keyboard' in v.text()[n:], 'the keyboard at the dock', 30)
    until(lambda: K.h is not None and K.enc, 'the chip again, beside the dock', 60); time.sleep(1); assert 'beside the firmware at' in v.text()[n:]; works(K); reports('typed at the dock'); ok('a dock plugged in while the controller was ours: its keyboard works, and Bluetooth is back by itself')
    n = len(v.text()); v.cmd('device_del', id='h1'); until(lambda: 'is gone' in v.text()[n:], 'the dock is gone'); time.sleep(2); works(K); assert 'the chip is gone' not in v.text()[n:]; ok('the dock is pulled out: Bluetooth goes on')
DOCK = ['-device', 'usb-hub,id=h1,bus=x2.0,port=1', '-device', 'usb-kbd,id=k1,bus=x2.0,port=1.1', '-device', 'usb-mouse,id=m1,bus=x2.0,port=1.2', '-drive', f'if=none,id=st,format=raw,file={B/"dock.img"}', '-device', 'usb-storage,drive=st,bus=x2.0,port=1.3', '-device', 'usb-redir,chardev=bt,id=btdev,bus=x2.0,port=4']
def reports(word):                                                      # typing goes to the USB keyboard that was plugged in last: its own count of reports must go up
    n = lambda: sum(int(x) for x in re.findall(r'(\d+) reports', said('keyboard'))); a = n(); v.run('echo ' + word, word); v.wait('$ '); b = n(); assert b > a + 2 * len(word), (a, b)
CAM = ['-device', 'usb-hub,bus=x2.0,id=cam,port=1']      # stands for the camera, alone at its controller
def vain():
    start([]); n = lambda: v.text().count('usb: taking'); t = said('bluetooth report', 'Nothing is paired'); v.wait('$ '); assert n() == 1 and '0409:55aa' in t and 'no Bluetooth chip found' in t, t; time.sleep(2)
    for i in range(3): t0 = time.time(); t = said('bluetooth report', 'Nothing is paired'); v.wait('$ '); assert n() == 1 and '0409:55aa' in t, t
    print(t); ok('a controller without the chip is taken once, and remembered'); m = len(v.text()); assert 'return' in v.cmd('device_del', id='cam'); time.sleep(3); assert 'return' in v.cmd('device_add', driver='usb-hub', id='c2', bus='x2.0', port='2'); time.sleep(5); said('bluetooth report', 'Nothing is paired'); v.wait('$ '); assert n() == 2; ok('something else is plugged in: it is looked at again')
def dock():
    import hashlib, random
    D = B/'dock.img'; big = random.Random(7).randbytes(6 << 20); (B/'big.bin').write_bytes(big)
    def image(): D.unlink(missing_ok=True); f = open(D, 'wb'); f.truncate(64 << 20); f.close(); subprocess.run(['mkfs.vfat', '-n', 'DOCKSTICK', str(D)], check=True, capture_output=True); subprocess.run(['mcopy', '-i', str(D), str(B/'big.bin'), '::big.bin'], check=True)
    turn = [0]
    def all_work(when):                                                 # keyboard, mouse and drive at the dock
        turn[0] += 1; n = f'b{turn[0]}.bin'; reports('dock ' + when.split()[0]); [v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': a, 'value': -100}} for a in 'xy']) for i in range(12)]; time.sleep(.5); a = where()
        for i in range(60): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': 4}}]); time.sleep(.02)
        time.sleep(.5); b = where(); assert b[0] > a[0] + 5, (a, b); v.run(f'cp /usb/DOCKSTICK/big.bin /usb/DOCKSTICK/{n}', '$ ', 90); time.sleep(3)
        r = subprocess.run(['mcopy', '-n', '-i', str(D), '::' + n, '-'], capture_output=True).stdout; assert hashlib.sha256(r).digest() == hashlib.sha256(big).digest(), (n, len(r)); ok(f'{when}: keyboard, mouse and drive at the dock work')
    def plug(when):                                                     # needs the firmware's ring for orders
        n = len(v.text()); assert 'return' in v.cmd('device_add', driver='usb-kbd', id='k2', bus='x2.0', port='2'); until(lambda: 'usb: keyboard' in v.text()[n:], 'the new keyboard', 30); time.sleep(1); reports('new'); n = len(v.text()); v.cmd('device_del', id='k2'); until(lambda: 'is gone' in v.text()[n:], 'gone'); time.sleep(1); ok(f'{when}: another keyboard plugged in, used and pulled out')
    def up(): until(lambda: '(QEMU USB Mouse)' in v.text() and 'drives: DOCKSTICK' in v.text(), 'the mouse and the drive at the dock', 40); time.sleep(1)
    K = Dev('Air Keys', 'd1 22 33 44 55 66', 1, 1, sc=1); image(); start([K]); up(); all_work('before'); t = said('bluetooth report', 'Nothing is paired'); print(t); v.wait('$ '); assert 'beside the firmware' in t and '0e8d:7961, class e0/01/01, Bluetooth' in t and 'address   01:02' in t, t; ok('the chip is started beside the firmware, and has its program')
    all_work('while the chip runs'); pair(K); works(K); all_work('with a device on Bluetooth'); works(K); plug('with a device on Bluetooth'); works(K); K.seen = True; said('bluetooth off'); time.sleep(1); all_work('off again'); plug('off again'); n = len(v.text()); K.enc = False; said('bluetooth on'); until(lambda: K.h is not None and K.enc, 'back', 60); time.sleep(1); works(K); ok('off and on')
    assert 'usb: taking' not in v.text() and 'firmware\'s again' not in v.text(); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: K.h is not None and K.enc, 'there after a restart', 60); time.sleep(1); works(K); all_work('restarted'); K.seen = False
    for k, what in ((1, 'refused at the first step'), (2, 'no answer to an order'), (3, 'the worst: the ring for orders is lost')):
        said('bluetooth off'); said(f'echo {k} > /home/fault'); n = len(v.text()); t = said('bluetooth on'); t += said('bluetooth report'); print(t); assert 'left alone' in t, t; assert 'unplug dock' in t, t
        if k == 3: until(lambda: 'is started anew by the firmware' in v.text()[n:], 'the firmware starts it anew'); until(lambda: '(QEMU USB Mouse)' in v.text()[n:] and 'drives: DOCKSTICK' in v.text()[n:], 'everything is back', 40); time.sleep(2)
        else: assert 'is gone' not in v.text()[n:], v.text()[n:]
        all_work(what); plug(what); said('rm -f /home/fault')
        if k == 1: K.seen = True; K.enc = False; said('bluetooth on'); until(lambda: K.h is not None and K.enc, 'back', 60); time.sleep(1); works(K); ok('and without the fault it works again'); K.seen = False
        elif k == 2: n = len(v.text()); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: '(QEMU USB Mouse)' in v.text()[n:] and 'drives: DOCKSTICK' in v.text()[n:], 'the dock after a restart', 40); time.sleep(8)
def decode(d):                                                          # (hertz, samples of both ears), by a program that is not ours
    import numpy as np, shutil
    f = B/'heard.sbc'; f.write_bytes(d.sbc); subprocess.run(['sbcdec', '-f', str(B/'heard.au'), str(f)] if shutil.which('sbcdec') else ['ffmpeg', '-y', '-loglevel', 'error', '-f', 'sbc', '-i', str(f), '-c:a', 'pcm_s16be', '-f', 'au', str(B/'heard.au')], check=True, capture_output=True); b = (B/'heard.au').read_bytes()
    return struct.unpack('>I', b[16:20])[0], np.frombuffer(b[struct.unpack('>I', b[4:8])[0]:], '>i2').astype(float).reshape(-1, 2)
def listen(d, freqs, what):                                             # by a program that is not ours: which tones, and is anything between them
    import numpy as np
    hz, x = decode(d); assert hz == (48000 if d.conf[0] & 0x10 else 44100); got = []
    for want, side in freqs:
        y = x[:, side]; w = 4096; best = 0
        for o in range(0, len(y) - w, w // 2):
            s = np.abs(np.fft.rfft(y[o:o + w] * np.hanning(w))) ** 2; k = round(want * w / hz); clean = 10 * np.log10(s[k - 4:k + 5].sum() / (s.sum() - s[k - 4:k + 5].sum() + 1e-9)); best = max(best, clean if s.max() > 1e10 else 0)
        got.append(best); assert best > 25, (what, want, best)
    a = [t for t, n in d.packets]; gap = max(j - i for i, j in zip(a, a[1:])); sent = sum(n for t, n in d.packets) * 128 / hz; print(f'        {what}: {len(a)} packets, {sent:.1f} s of sound in {a[-1] - a[0]:.1f} s, longest pause {gap * 1000:.0f} ms, tones cleaner than the rest by {[round(g) for g in got]} dB'); return hz
def phones():                                                         # headphones: found, paired, heard; gone and back in every way
    H = Phones('Air Max', '00 22 33 44 55 70'); K = Dev('Old Keys', '00 22 33 44 55 66', 0, 1); start([H, K]); pair(H); assert H.state == 'open' and H.conf[0] == 0x11, (H.state, H.conf); ok('headphones are found, paired and connected')
    t = said('bluetooth'); assert 'connected, headphones' in t, t; H.packets = []; H.sbc = b''; said('sound test'); until(lambda: H.starts, 'the start'); time.sleep(1); assert listen(H, [(440, 0), (660, 1)], '48 kHz') == 48000; ok('both tones arrive clean, each on its own ear')
    until(lambda: H.stops, 'they rest before the look', 15); H.packets = []; H.sbc = b''; said('hardware'); said('sound test'); time.sleep(1.5); assert H.packets, 'after "hardware" the sound went elsewhere'; listen(H, [(440, 0), (660, 1)], 'after hardware'); H.stops = 0; ok('"hardware" looks at the sound chip, and they have the sound again')
    until(lambda: H.stops, 'they may rest when nothing plays', 15); ok('nothing plays: they are told so'); pair(K); works(K); n = H.starts; said('sound jingle'); until(lambda: H.starts > n, 'the jingle'); works(K); ok('typing while it plays')
    v.key('meta_l', 'k'); time.sleep(.6); v.shot('bt_phones'); v.key('esc'); time.sleep(.3); assert 'Volume 30' in said('volume'); said('volume 35'); n = H.starts; said('sound jingle'); time.sleep(1); c.cut(H, 0x13); time.sleep(1); assert 'Volume 25' in said('volume'); works(K); said('sound test'); time.sleep(3); ok('gone in the middle of the jingle; they have a volume of their own')
    t = said('bluetooth'); assert t.count('not there') == 1, t; H.clear(); t = said('bluetooth connect'); assert 'Air Max: connected' in t and H.state in ('open', 'plays'), t; ok('called back'); assert 'Volume 35' in said('volume'); time.sleep(5); H.sbc = b''; H.packets = []; said('sound test'); time.sleep(1); listen(H, [(440, 0), (660, 1)], 'again')
    away(H); t = said('bluetooth connect'); assert 'does not answer' in t, t; ok('not there: it says so'); H.clear(); H.seen = True; H.leads = True; c.ev(4, H.addr + b'\x18\4\x24\1'); until(lambda: H.h is not None and H.ch.get('media', [0, 0, 0])[2] == 3, 'they come and lead'); assert H.found and b'\x19\x11\x0a' in H.found and b'\x09\x01\x03' in H.found, H.found; assert H.conf == bytes([0x21, 0x15, 2, 40]), H.conf
    time.sleep(1); said('sound test'); time.sleep(1); assert listen(H, [(440, 0), (660, 1)], 'they lead, 44.1 kHz') == 44100; ok('they come by themselves, ask what is here, and choose 44.1 kHz')
    c.cut(H, 8); H.leads = False; H.clear(); until(lambda: H.state in ('open', 'plays'), 'called again after the line broke', 40); ok('out of reach and back: called again'); time.sleep(1); H.clear(); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); until(lambda: H.state in ('open', 'plays'), 'there after a restart', 60); ok('and after a restart'); print(said('bluetooth report'))
def program():                                                        # what a program for Linux plays, as Firefox does, comes over the air; headphones that are slow to start, or refuse at first
    import http.server, threading; H = Phones('Air Max', '00 22 33 44 55 70', wheel=100); (B/'beep.c').write_text(BEEP); subprocess.run(['gcc', '-O2', '-static', '-o', str(B/'beep'), str(B/'beep.c'), '-lm'], check=True); data = (B/'beep').read_bytes(); start([H])
    class Web(http.server.BaseHTTPRequestHandler):
        def do_GET(s): s.send_response(200); s.send_header('Content-Length', len(data)); s.end_headers(); s.wfile.write(data)
        def log_message(s, *a): pass
    web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web); threading.Thread(target=web.serve_forever, daemon=True).start(); said(f'firewall allow tcp {web.server_port}'); said(f'get http://10.0.2.2:{web.server_port}/beep /home/beep'); pair(H)
    def plays(what):
        H.packets = []; H.sbc = b''; t = said('run /home/beep', 'beep: '); time.sleep(1); v.wait('ended with', 20); t = re.sub('\x01.', '', v.text()); took, worst = map(int, re.findall(r'beep: (\d+) ms, longest wait (\d+)', t)[-1]); print('      ', what, took, 'ms, longest step of the clock', worst)
        assert 7300 < took < 9200, took; assert worst < 120, worst; listen(H, [(440, 0), (660, 1)], what); assert not H.chip.errors, H.chip.errors; ok(what)
    plays('a program is heard, and its clock is even')
    until(lambda: H.stops, 'they rest', 15); H.slow = 1.7; plays('headphones that take 1.7 s to start'); until(lambda: H.stops > 1, 'they rest again', 15); H.refuse = 1; plays('refused once')
    until(lambda: H.stops > 2, 'and again', 15); H.refuse = 3; H.packets = []; H.sbc = b''; said('run /home/beep', 'ended with'); assert H.refused == 4 and getattr(H, 'renewed', 0), H.refused; until(lambda: H.state == 'open', 'made anew'); plays('refused three times: the way is made anew'); print(said('bluetooth report'))
def wheel():                                                          # headphones as Apple's: a wheel for the volume, a button, a microphone that nobody uses
    H = Phones('Air Max', '00 22 33 44 55 70', wheel=100); P = Phones('Second Pair', '00 22 33 44 55 71'); start([H, P])
    def loud(f=440):
        H.packets = []; H.sbc = b''; said('sound test'); until(lambda: len(H.packets) > 30, 'the tone'); time.sleep(1); return abs(decode(H)[1]).max()
    pair(H); until(lambda: H.vols, 'a volume from us'); assert H.vols[0] == round(30 * 1.27), H.vols; assert H.ch['remote'][2] == 3; ok('they get our volume, and only then everything at full level')
    a = loud(); said('volume 80'); until(lambda: H.vols[-1] == 102, 'the new volume'); b = loud(); print('       the tone at volume 30:', a, 'at 80:', b); assert a > 9000 and abs(a - b) < a / 10; ok('volume 80 is told to them, and the sound itself stays the same')
    n = len(H.vols); H.turn(51); until(lambda: 'Volume 40' in said('volume'), 'the wheel'); assert len(H.vols) == n and H.tell is not None; H.turn(64); until(lambda: 'Volume 50' in said('volume'), 'the wheel again'); ok('the wheel on them: volume 40, then 50; nothing is sent back')
    t, d = H.tells(1, 1, b'\xff\x30\xff\xff\xff\xff\xff'); assert (t, d[:2]) == (12, b'\xff\x30'), (t, d); t, d = H.tells(2, 1, b'\xff\x31\x07\xff\xff\xff\xff'); assert t == 12 and d[3] == 0x48; t, d = H.tells(3, 1, b'\x48\0\0\x19\x58\x10\0\0\1\2'); assert t == 12 and d[-5:] == b'\2\1\0\x19\x58', d.hex(); t, d = H.tells(4, 1, b'\x48\0\0\x19\x58\x20\0\0\0'); assert t == 10, (t, d.hex()); ok('what they ask is answered: what we are, what we can; what we do not know is refused')
    import http.server, threading, wave; w = wave.open(str(B/'long.wav'), 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(8000); w.writeframes(bytes(128 + int(45 * math.sin(i * .25 * math.pi)) for i in range(8000)) * 100); w.close(); data = (B/'long.wav').read_bytes()
    class Web(http.server.BaseHTTPRequestHandler):
        def do_GET(s): s.send_response(200); s.send_header('Content-Length', len(data)); s.end_headers(); s.wfile.write(data)
        def log_message(s, *a): pass
    web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web); threading.Thread(target=web.serve_forever, daemon=True).start(); said(f'firewall allow tcp {web.server_port}'); said(f'get http://10.0.2.2:{web.server_port}/long.wav /home/long.wav')
    said('play /home/long.wav'); time.sleep(2); assert H.press(0x46) == [9, 9]; time.sleep(1); assert 'paused' in said('play'); assert H.press(0x44) == [9, 9]; time.sleep(1); assert 'paused' not in said('play'); assert H.press(0x35)[0] == 8; ok('their button stops and goes on')
    # the sound goes to the room and back while it plays, and they stay connected
    room = lambda: (B/'room.wav').stat().st_size if (B/'room.wav').exists() else 0; t = said('sound output'); print(t); assert re.search('1 +Air Max +the sound goes here', t), t; v.shot('bt_output'); said('volume 20')
    t = said('sound output 2'); time.sleep(1.5); a = len(H.packets); z = room(); time.sleep(1.5); assert len(H.packets) - a < 3 and room() - z > 200000, (len(H.packets) - a, room() - z, t); assert H.h is not None and 'Volume 20' not in said('volume'); ok('chosen: the room, while it plays; they stay connected, and the room has its own volume')
    said('sound output bluetooth'); time.sleep(1.5); a = len(H.packets); z = room(); time.sleep(1.5); assert len(H.packets) - a > 50 and room() - z < 20000, (len(H.packets) - a, room() - z); assert 'Volume 20' in said('volume'); ok('and back to them'); said('volume 50'); said('play stop')
    # brought back: the volume that they had, not a loud one
    H.vols.clear(); away(H); said('volume 25'); H.clear(); H.seen = True; t = said('bluetooth connect'); assert 'connected' in t, t; until(lambda: H.vols, 'the volume after they came back'); assert H.vols[0] == 64, H.vols; ok('gone and back: they are as loud as before')
    # two pairs: each by its number
    t = said('bluetooth disconnect'); assert 'disconnected' in t, t; until(lambda: H.h is None, 'gone'); pair(P); t = said('bluetooth'); print(t); i = re.search(r'(\d) +(?:\S+ +)?Air Max', t); i = i[1] if i else '1'; H.clear(); t = said('bluetooth connect ' + i); assert 'Air Max: connected' in t, t; until(lambda: P.h is None and H.state in ('open', 'plays'), 'the other pair'); ok('two pairs: connect <number> changes between them')
    # DEVICES: the microphone is off by itself, and headphones can be switched off
    t = said('devices'); print(t); assert re.search('Air Max, microphone +OFF', t), t; m = re.search(r'(\d+)  Air Max, microphone', t)[1]; assert 'like a telephone' in said('devices on ' + m); t = ['']; until(lambda: t.__setitem__(0, said('devices')) or 'it does not get ready' in t[0], 'said so', 90); assert H.conf and H.state in ('open', 'plays') and not c.links; said('devices off ' + m); ok('the microphone is off by itself; switched on where there is none: said so, and the sound stays in the good way')
    m = re.search(r'(\d+)  Air Max +ON +headphones', t)[1]; assert 'is switched off' in said('devices off ' + m); until(lambda: H.h is None, 'they are let go'); H.clear(); c.ev(4, H.addr + b'\x18\4\x24\1'); time.sleep(4); assert H.h is None and H.state == 'idle', 'let in'; assert 'switched off' in said('devices'); v.run('reboot'); v.wait('READY', 150); v.wait('$ '); time.sleep(12); assert H.h is None and H.state == 'idle'; ok('switched off: let go, turned away, not called, also after a restart')
    t = said('devices'); said('devices off ' + re.search(r'(\d+)  Second Pair +ON', t)[1]); until(lambda: P.h is None, 'the others are let go'); t = said('devices'); m = re.search(r'(\d+)  Air Max +OFF', t)[1]; assert 'is switched on' in said('devices on ' + m); until(lambda: H.h is not None and H.state in ('open', 'plays'), 'they are called', 60); ok('switched on: called at once'); print(said('bluetooth report'))
part_ = {'phones': phones, 'record': record, 'talks': talks, 'talkown': talks, 'talkloop': talks, 'talks2': talks, 'talkend': talks, 'wheel': wheel, 'window': window, 'new': new, 'old': old, 'rest': rest, 'own': own, 'load': load, 'deaf': deaf, 'deaflend': deaf, 'lend': lend, 'channel': channel, 'program': program, 'dock': dock, 'vain': vain}
for p in [part] if part else ('window', 'new', 'old', 'rest', 'phones', 'wheel', 'program', 'load', 'channel'): part_[p]()
assert not c.errors, c.errors; v.quit(); print('ALL PASSED')
