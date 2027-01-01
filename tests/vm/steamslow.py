#!/usr/bin/env python3
"""What the STEAM tab shows while Steam fetches itself the first time and has no window yet: how far it is, and not a black screen. Only pretended ("slow" in linux/steam/start), nothing comes from Valve.
Needs linux/kernel-steam and linux/steam.img. tests/vm/steamslow.py [again] [offline]       offline: instead, the real start without the internet: it says so, and ends"""
import sys; from ffdisk import *
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []
try: prepare('none', ROOT/'linux/test.img')
except subprocess.CalledProcessError: subprocess.run(['mmd', '-i', disk(), '::/system/linux'], check=True)
for n in ('steam.img', 'kernel-steam'): subprocess.run(['mcopy', '-o', '-i', disk(), str(ROOT/'linux'/n), '::/system/linux/' + n], check=True)
put('/system/linux/linux.cfg', b'')
from PIL import Image
def amber(n):                                                              # how much of the bar's line and the text is there: colours of sildenOS, not of Linux
    v.shot(n); return Image.open(B/(n + '.png')).convert('RGB')
v = VM('disk', '--mem', '5000', '--kbd', 'ps2', *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ ')
if 'offline' in sys.argv:
    v.run('steam old'); v.wait('Fetching Steam from Valve', T(60)); v.wait('@failed Steam could not be fetched. curl: (', T(200)); v.wait('switched itself off', T(60)); time.sleep(2); v.shot('ss_off'); t = clean(v.text()); assert 'notify: Steam: Steam could not be fetched' in t; ok('it cannot be fetched: said, with the reason'); v.quit(); print('ALL PASSED'); sys.exit()
v.run('steam old slow'); v.wait('20 Steam is being fetched', T(60)) if 0 else v.wait('@progress 50 Steam is being fetched from Valve: 252 of 504 MB', T(100)); time.sleep(2); amber('ss_half')
v.wait('steam: Error: something pretended', T(20)); v.wait('Steam is being unpacked', T(20)); time.sleep(2); amber('ss_unpack')
v.wait('@window 1', T(30)); time.sleep(3); amber('ss_window1'); v.wait('@window 0', T(30)); time.sleep(2); amber('ss_between'); v.wait('@window 1', T(30)); time.sleep(3); amber('ss_window2')
a, b, c = (Image.open(B/f'ss_{n}.png').convert('RGB') for n in ('half', 'window1', 'between')); mid = lambda i: i.crop((i.width // 4, i.height // 4, i.width * 3 // 4, i.height * 3 // 4)); n = lambda i: sum(1 for p in mid(i).getdata() if p[0] > 200 and 90 < p[1] < 200 and p[2] < 60)
print('       amber in the middle:', n(a), n(b), n(c), flush=True); assert n(a) > 500 and n(b) < n(a) // 5 and n(c) > 100
v.wait('switched itself off', T(60)); t = clean(v.text()); assert t.count('@window') == 3 and 'game 79 has ended after' in t and 'why: steam: game error for <account>' in t and 'why: steam: PermissionError: pretended' in t and 'why: the end: trace:nothing' in t and 'of before' not in t and '7656119' not in t.split('why: ', 1)[1] and 'why: proton: err:module:pretended.dll not found' in t; ok('a game without a window: why, and nobody\'s account'); ok('progress until there is a window, and between two of them'); time.sleep(2); v.key('f1'); time.sleep(1)
def out(c): m = len(v.text()); v.run(c, '$ ', T(20)); time.sleep(1); return clean(v.text()[m:])
one = out('log pretended'); two = out('log pretended'); assert one.count('Error: something pretended') == 1 == two.count('Error: something pretended'), (one, two); ok('"log <word>" does not repeat what it wrote before'); v.quit(); print('ALL PASSED')
