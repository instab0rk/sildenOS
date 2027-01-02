#!/usr/bin/env python3
"""Two screens beside each other, and the window for them (Start+Shift+M).   tests/vm/screens.py [window|desk|carry|again|sizes|three]"""
import re, sys
from vm import *
from PIL import Image, ImageChops
def ok(s): print('  ok  ', s, flush=True)
def shot(n, dev=None): v.cmd('screendump', filename=str(B/f'{n}.png'), format='png', **({'device': dev} if dev else {})); time.sleep(.4); return Image.open(B/f'{n}.png').convert('RGB')
def both(n): return shot(n + '_a'), shot(n + '_b', 'mon')
def lit(im): return sum(p > 60 for p in im.convert('L').resize((320, 180)).tobytes())
def differ(a, b): return sum(ImageChops.difference(a, b).convert('L').point(lambda p: 255 if p > 8 else 0).histogram()[255:])
def rel(dx, dy):                                                     # slow movement is 0.75 pixel for one count
    while dx or dy: a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': x, 'value': n}} for x, n in (('x', a), ('y', b))]); dx -= a; dy -= b; time.sleep(.02)
def fast(dx, dy, n=30):
    for _ in range(n): v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': dx}}, {'type': 'rel', 'data': {'axis': 'y', 'value': dy}}]); time.sleep(.012)
    time.sleep(.3)
def btn(d): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': d, 'button': 'left'}}]); time.sleep(.15)
def log(f): m = len(v.text()); f(); time.sleep(1); return re.sub('\x01.', '', v.text()[m:])
def start(mem=64, fresh=True):
    global v
    if fresh: subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
    VM.more = ['-device', f'secondary-vga,id=mon,edid=on,vgamem_mb={mem}']; v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 100); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(4)
def window():
    start(); v.key('meta_l', 'shift', 'm'); time.sleep(.6); shot('sc_win')
    t = log(lambda: (v.key('tab'), v.key('ret'))); assert 'shows beside' in t and 'beside each other, 1920x1080 and 1920x1080' in t, t; time.sleep(.5); a, b = both('sc_keep'); assert lit(b) > 100 and differ(a, b) > 20000; ok('the window: beside each other, something else on each')
    m = len(v.text()); time.sleep(12.5); assert 'screens: back' in v.text()[m:]; a, b = both('sc_back'); assert differ(a, b) < 3000, differ(a, b); ok('nobody said "keep": it goes back by itself')
    t = log(lambda: (v.key('tab'), v.key('ret'), time.sleep(1.5), v.key('ret'))); assert 'screens: kept' in t, t; ok('kept')
    t = log(lambda: v.key('left')); assert 'goes to the left' in t, t; t = log(lambda: v.key('up')); assert 'goes above' in t, t; v.key('right'); time.sleep(.5); ok('the arrow keys move the monitor'); shot('sc_win2')
    fast(-60, -60); rel(1115 * 4 // 3, 450 * 4 // 3); time.sleep(.3); btn(True); rel(-400, 0); shot('sc_drag'); rel(-200, 0); t = log(lambda: btn(False)); assert 'goes to the left' in t, t; shot('sc_left'); ok('dragged to the left with the mouse')
    v.key('esc'); v.run('settings screens', '$ '); time.sleep(1); shot('sc_tile'); v.full(); shot('sc_set'); t = log(lambda: (v.key('down'), v.key('right'), time.sleep(.3), v.key('right'))); assert 'monitor beside below: 0' in t and 'monitor beside right: 0' in t, t; ok('SETTINGS: the same picture, and what goes with it')
    # the picture in SETTINGS: it begins at column 30, row 16 there; the monitor is on the right
    fast(-60, -60); rel(860 * 4 // 3, 400 * 4 // 3); btn(True); rel(-250, 0); shot('sc_drag2'); rel(-450, 0); t = log(lambda: btn(False)); shot('sc_set2'); assert 'goes to the left' in t, t; ok('and dragged there')
    v.quit()
def desk():
    start(); v.run('monitor beside right', '$ '); time.sleep(1.5); fast(-60, -60); fast(0, 60, 9); t = log(lambda: fast(60, 0, 60)); assert 'screen: the monitor' in t, t; ok('the pointer goes over the edge, and the keys with it')
    assert 'on another screen' in log(lambda: v.run('windows', '$ ')), 'workspaces of its own'; v.key('f2'); time.sleep(1); a, b = both('sc_files'); assert lit(a) > 100 and differ(a, b) > 20000; ok('FILES there, the terminals here')
    t = log(lambda: fast(-60, 0, 90)); assert "screen: the laptop's" in t, t; v.run('echo hello from here', 'hello from here'); time.sleep(.8); c, d = both('sc_type'); assert differ(a, c) > 500; ok('back again: typing goes to the terminal')
    v.key('meta_l', 'shift', 's'); time.sleep(1); t = log(lambda: fast(60, 0, 60)); assert 'screen:' not in t, t; v.key('ret'); time.sleep(1.5); assert re.search(r'screenshot: /home/pictures/\S+, 1920 x 1080', v.text()); ok('a screenshot of one of them: the pointer stays there meanwhile')
    v.key('meta_l', 'o'); time.sleep(1); e, f = both('sc_swap'); box = (0, 60, 1300, 1000); assert differ(e.crop(box), d.crop(box)) < 9000 and differ(f.crop(box), c.crop(box)) < 9000, (differ(e.crop(box), d.crop(box)), differ(f.crop(box), c.crop(box))); ok('Start+O changes the two over')
    t = log(lambda: v.key('meta_l', 'd')); assert 'screen: the monitor' in t, t; ok('Start+D: the terminals are on the other one, so the keys go there'); v.run('echo on the monitor', 'on the monitor')
    v.key('meta_l', 'ctrl', 'alt', 'right'); time.sleep(1); both('sc_next'); v.key('meta_l', 'd'); time.sleep(.5); v.key('f12'); time.sleep(1.5); both('sc_theme'); v.key('meta_l', 'tab'); time.sleep(.5); ok('another workspace, another theme')
    v.key('meta_l', 'd'); v.run('settings lock', '$ '); [v.key(k) for k in ('down', 'down', 'ret')]; time.sleep(.5); [(v.type(x), v.key('tab'), time.sleep(.2)) for x in ('tester', 'secret12')]; v.type('secret12'); v.key('ret'); time.sleep(3); v.key('meta_l', 'l'); time.sleep(1.5); a, b = both('sc_lock'); assert min(lit(a), lit(b)) == 0 < max(lit(a), lit(b)), (lit(a), lit(b)); ok('locked: the other screen is dark')
    v.type('secret12\n'); time.sleep(2); a, b = both('sc_open'); assert min(lit(a), lit(b)) > 100; ok('and there again afterwards')
    v.quit()
def carry():
    start(); v.run('monitor beside right', '$ '); time.sleep(1.5); fast(-60, -60); fast(0, 60, 9); fast(60, 0, 60); v.key('f2'); meta = lambda d: v.cmd('input-send-event', events=[{'type': 'key', 'data': {'down': d, 'key': {'type': 'qcode', 'data': 'meta_l'}}}])
    def windows(*want):                                              # the last line about them, which begins and goes on like this
        e = time.time() + 8
        while True:
            w = re.findall(r'windows: (.*)', re.sub('\x01.', '', v.text()))[-1]
            if w.startswith(want[0]) and want[-1] in w: return
            assert time.time() < e, (w, want); time.sleep(.2)
    windows('1: *FILES'); meta(True); btn(True); fast(-60, 0, 70); shot('sc_carry'); btn(False); meta(False); windows('1: terminal-1', '*FILES'); both('sc_carried'); ok('Start and the mouse take a window over to the other screen')
    v.key('meta_l', 'shift', '2'); time.sleep(1); both('sc_sent'); v.key('meta_l', '2'); windows('2: *FILES'); v.key('meta_l', 'shift', 'right'); windows('1: *FILES'); both('sc_back2'); ok('Start+Shift+2 sends it to the second workspace of this screen, Start+Shift+right takes it over'); v.quit()
def again():
    start(); v.run('monitor beside left', '$ '); time.sleep(1); v.run('monitor main monitor', '$ '); time.sleep(1); m = v.mark = len(v.text()); v.type('reboot\n'); v.wait('READY', 60); v.wait('$ '); time.sleep(3); a, b = both('sc_main'); t = v.text()[m:]; assert t.count('beside each other') == 1, t
    assert lit(a) > 100 and lit(b) > 100 and differ(a, b) > 5000; v.run('monitor', 'to the left of the laptop; the main screen is the monitor'); ok('it stays after a restart, with the monitor as the main one')
    v.run('monitor laptop', '$ '); time.sleep(1); a, b = both('sc_one'); assert lit(a) > 100 and lit(b) == 0; v.run('monitor both', '$ '); time.sleep(1); a, b = both('sc_both'); assert differ(a, b) < 3000; ok('only one, and the same on both'); v.quit()
def three():                                                         # the laptop and two monitors
    global v
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); VM.more = [x for n in ('mon', 'mon2') for x in ('-device', f'secondary-vga,id={n},edid=on,vgamem_mb=64')]; v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 100); v.wait('$ '); v.run('keymap us', '$ '); time.sleep(4)
    all3 = lambda n: (shot(n + '_a'), shot(n + '_b', 'mon'), shot(n + '_c', 'mon2')); t = log(lambda: v.run('monitor beside above', '$ ')); assert t.count('1920x1080') >= 3 and 'beside each other' in t, t; time.sleep(2); a, b, c = all3('s3_beside'); assert min(map(lit, (a, b, c))) > 60; ok('three screens, something of its own on each')
    t = log(lambda: v.run('monitor 3 right of 2', '$ ')); t = log(lambda: v.run('monitor', '$ ')); assert '2 stands above 1' in t and '3 stands to the right of 2' in t and 'main screen is 1' in t, t; ok('told where they stand')
    fast(-60, 60); fast(60, 0, 8); t = log(lambda: fast(0, -60)); assert re.search('screen: the monitor', t), t; t = log(lambda: fast(60, 0, 60)); assert t.count('screen: the monitor') == 1, t; t = log(lambda: fast(0, 60)); assert 'screen:' not in t, t; v.key('f2'); time.sleep(1); all3('s3_files'); ok('the pointer goes up to one, right to the other, and nothing is below that')
    t = log(lambda: fast(-60, 0, 40)); assert 'screen: the monitor' in t, t; t = log(lambda: fast(0, 60)); assert "screen: the laptop's" in t, t; ok('and back')
    n = [log(lambda: v.key('meta_l', 'tab')) for _ in range(3)]; assert ['laptop' in x for x in n] == [False, False, True], n; ok('Start+Tab goes round')
    v.key('meta_l', 'shift', 'm'); time.sleep(.8); shot('s3_win'); v.key('3'); t = log(lambda: v.key('left')); assert '3 goes to the left' in t, t; time.sleep(.5); shot('s3_win2'); v.key('esc'); t = log(lambda: v.run('monitor', '$ ')); shot('s3_said'); assert '3 stands to the left of 2' in t or '2 stands to the right of 3' in t, t; ok('moved in the window')
    v.run('monitor only', '$ '); time.sleep(2); a, b, c = all3('s3_only'); assert lit(a) == 0 and min(lit(b), lit(c)) > 60; ok('only the monitors: the laptop is dark, they stay beside each other'); v.run('monitor beside', '$ '); time.sleep(1); v.run('monitor main 3', '$ '); time.sleep(1.5); m = v.mark = len(v.text()); v.type('reboot\n'); v.wait('READY', 60); v.wait('$ '); time.sleep(3)
    t = log(lambda: v.run('monitor', '$ ')); assert 'main screen is 3' in t and ('3 stands to the left of 2' in t or '2 stands to the right of 3' in t), t; all3('s3_again'); ok('all of it is there after a restart'); v.run('monitor both', '$ '); time.sleep(1.5); a, b, c = all3('s3_both'); assert differ(a, b) < 3000 and differ(a, c) < 3000; ok('the same on all'); v.quit()
def sizes():
    start(4); v.run('monitor beside above', '$ '); time.sleep(2); a, b = both('sc_small'); print('      ', a.size, b.size); assert a.size != b.size and lit(b) > 100; ok('a smaller monitor, above')
    fast(-60, 60, 30); fast(60, 0, 3); t = log(lambda: fast(0, -60)); assert 'screen: the monitor' in t, t; v.key('f3'); time.sleep(1); both('sc_small2'); t = log(lambda: fast(0, 60)); assert "screen: the laptop's" in t, t; ok('over the upper edge, and back')
    v.run('snake') ; time.sleep(1.5); both('sc_small3'); v.key('meta_l', 'd'); time.sleep(.5); v.run('help', '$ '); time.sleep(1); both('sc_small4'); t = log(lambda: v.run('monitor find')); v.type('n'); v.quit()
for f in ([globals()[sys.argv[1]]] if len(sys.argv) > 1 else [window, desk, carry, again, sizes, three]): f()
print('ALL PASSED')
