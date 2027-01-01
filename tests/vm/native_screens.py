#!/usr/bin/env python3
"""sildenOS on the graphics card's own connectors (src/kernel/show.c, nvidia/show.c), without a card: in place of NVIDIA's display driver a pretended one with two screens, 5120x1440 at 240 Hz on DisplayPort and 1920x1080 at
144 Hz on HDMI. The guard, the cores and the way of every wish are the real ones; the pretended driver refuses what the real one would. What the screens would show is painted small into QEMU's picture, and read out of the memory in full.
Needs nvidia/driver.snv (nvidia/build.sh). tests/vm/native_screens.py [first] [sizes] [window] [plug] [nap] [wrong] [speed]"""
from ffdisk import *
from PIL import Image
SLOW = not os.access('/dev/kvm', os.W_OK); T = lambda t: t * 8 if SLOW else t; OPT = ['--cpu', 'max'] if SLOW else []; part = lambda n: len(sys.argv) < 2 or n in sys.argv
def fresh():
    subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
    E = f"{B/'usb.img'}@@{int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512}"
    subprocess.run(['mmd', '-i', E, '::/system/firmware/nvidia'], capture_output=True); subprocess.run(['mcopy', '-o', '-i', E, str(ROOT/'nvidia/driver.snv'), '::/system/firmware/nvidia/driver.snv'], check=True); (B/'put').write_bytes(b'installer=off\n'); subprocess.run(['mcopy', '-o', '-i', E, str(B/'put'), '::/system/installer.cfg'], check=True)
def start(res='1920x1080'): v = VM('usb', '--full', '--mem', '4000', '--kbd', 'ps2', '--res', res, *OPT); v.wait('READY', T(250)); v.wait('$ ', T(60)); v.run('keymap us', '$ '); return v
clean = lambda s: re.sub('\x01.|\x1b\\[[0-9;]*m', '', s)
def since(v, m): return clean(v.text()[m:])
def out(v, c, w=r'\$ ', t=60): m = len(v.text()); v.type(c + '\n'); until(v, m, re.escape(c) + r'\s[\s\S]*?' + w, t); time.sleep(1); return since(v, m)
def until(v, m, r, t=60):
    e = time.time() + T(t)
    while time.time() < e:
        if re.search(r, since(v, m)): time.sleep(.5); return since(v, m)      # the line may only be half there
        time.sleep(.2)
    raise AssertionError(f'{r} did not come:\n' + since(v, m)[-3000:])
def shot(v, n): v.cmd('screendump', filename=str(B/f'{n}.png'), format='png'); time.sleep(.5); return Image.open(B/f'{n}.png').convert('RGB')
SHOWS = r'screens: (\S+ \d) shows (\d+) x (\d+) at (\d+)\.(\d+) Hz \(\d+ kHz\), a picture of (\d+) x (\d+) at (\d+),(\d+) as (\d+) x (\d+), head (\d), ([0-9a-f]+) \+ ([0-9a-f]+)'
def shows(v):                                                      # what each connector shows now, from the log
    o = {}
    for l in clean(v.text()).split('\n'):
        if m := re.search(SHOWS, l): o[m[1]] = dict(zip(('W', 'H', 'hz', 'mhz', 'w', 'h', 'x', 'y', 'ow', 'oh', 'head'), map(int, m.groups()[1:12])), at=int(m[13], 16), n=int(m[14], 16))
    return o
def picture(v, k, n):                                              # the picture itself, out of the PC's memory
    s = shows(v)[k]; f = B/'pic.bin'; f.unlink(missing_ok=True); v.cmd('pmemsave', val=s['at'], size=s['n'], filename=str(f)); time.sleep(1); im = Image.frombuffer('RGB', (s['w'], s['h']), f.read_bytes(), 'raw', 'BGRX', s['n'] // s['h'] // 256 * 256, 1).copy(); im.save(B/f'{n}.png'); f.unlink(); return im
def lit(im): return sum(p > 60 for p in im.convert('L').resize((320, 180)).tobytes())
def on(v, how=''): m = len(v.text()); v.run('gpu native screens test' + (' ' + how if how else ''), 'Is it good like this', T(60)); t = since(v, m); return m, t
def keep(v, m): v.key('y'); return until(v, m, r'shows sildenOS now')
def off(v): m = len(v.text()); v.run('gpu native screens off', 'given back', T(60)); return until(v, m, r'nvidia: the card was \S+.*\n')
def alive(v): assert out(v, 'echo still here').count('still here') >= 2
def none_left(t): assert re.search(r' 0 bytes of the driver did not come back, 0 functions are lacking', t), t[-2500:]; assert 'LEFT OVER' not in t and 'REFUSED' not in t, t
if part('first'):
    fresh(); v = start(); before = shot(v, 'ns_before'); m, t = on(v); s = shows(v); print('      ', s); a, b = s['DP 1'], s['HDMI 1']
    assert (a['W'], a['H'], a['hz'], a['w'], a['h']) == (5120, 1440, 240, 5120, 1440) and (b['W'], b['H'], b['hz'], b['w']) == (1920, 1080, 143, 1920) and a['head'] != b['head'], s; assert 'beside each other, 5120x1440 and 1920x1080' in t, t; ok('both light at their own size and their highest rate, beside each other')
    time.sleep(T(1)); shot(v, 'ns_first'); assert lit(picture(v, 'DP 1', 'ns_dp')) > 100; picture(v, 'HDMI 1', 'ns_hdmi'); t = until(v, m, r'given back', 60); assert 'Nobody said that it is good' in t, t; none_left(until(v, m, r'nvidia: the card was')); alive(v); after = shot(v, 'ns_after'); assert after.size == before.size and lit(after) > 100; ok('nobody answers: after 15 seconds the firmware\'s screen is back, and the driver has ended')
    m, t = on(v); keep(v, m); t = out(v, 'gpu native screens rate', r'pictures a second counted', 60); t = until(v, m, r'HDMI 1 .*counted|HDMI 1 .*say'); print('\n'.join('       ' + l for l in t.split('\n') if 'counted' in l)); r = [float(x) for x in re.findall(r'([\d.]+) pictures a second counted', t)]; assert len(r) == 2 and all(x > 3 for x in r), t; ok('kept; it counts what is really shown')
    t = out(v, 'gpu native screens'); assert 'show sildenOS' in t; t = out(v, 'monitor find'); assert 'on the graphics card' in t, t; t = out(v, 'gpu native look'); assert 'runs already' in t, t; none_left(off(v)); alive(v); ok('off again by command, nothing is left over'); v.quit()
if part('sizes'):
    fresh(); v = start(); m, t = on(v); keep(v, m); t = out(v, 'monitor size', r'monitor size 1 1920x1080'); print('\n'.join('       ' + l[:170] for l in t.split('\n')[1:6])); assert re.search(r'5120x1440@240,144,120,60', t) and re.search(r'2560x1440@240', t) and '1920x1080@144,120,60,50' in t, t
    def size(c, yes=True, w=''):
        m = len(v.text()); v.run(c, 'Is it good like this', T(60)); s = shows(v); time.sleep(T(1)); return m, s
    m, s = size('monitor size 1 2560x1440'); a = s['DP 1']; assert (a['W'], a['H'], a['hz'], a['w'], a['h'], a['x'], a['y'], a['ow'], a['oh']) == (5120, 1440, 240, 2560, 1440, 1280, 0, 2560, 1440), a; im = shot(v, 'ns_2560'); assert picture(v, 'DP 1', 'ns_2560_full').size == (2560, 1440); v.key('y'); until(v, m, 'Kept'); ok('2560x1440 on 5120x1440: black bars left and right, 1280 wide each, still 240 Hz')
    x = 4 + 1280 // 4; row = [im.getpixel((i, 1080 - 4 - 180)) for i in (20, 200)]; print('       the bars:', row)
    m, s = size('monitor size 1 1920x1080@120'); a = s['DP 1']; assert (a['hz'], a['x'], a['y'], a['ow'], a['oh']) == (120, 1280, 0, 2560, 1440), a; t = until(v, m, r'as it was before', 40); a = shows(v)['DP 1']; assert (a['w'], a['h'], a['hz']) == (2560, 1440, 240), a; ok('1920x1080 at 120 Hz: enlarged to 2560x1440 in the middle; no answer: back to the one before')
    m, s = size('monitor scale 1 fill'); a = s['DP 1']; assert (a['x'], a['ow'], a['oh']) == (0, 5120, 1440), a; shot(v, 'ns_fill'); v.key('n'); until(v, m, 'as it was before'); m, s = size('monitor size 1 1920x1080'); v.key('y'); until(v, m, 'Kept'); m, s = size('monitor scale 1 real'); a = s['DP 1']; assert (a['x'], a['y'], a['ow'], a['oh']) == (1600, 180, 1920, 1080), a; shot(v, 'ns_real'); v.key('y'); until(v, m, 'Kept'); ok('over the whole screen; and at its real size in the middle')
    m, s = size('monitor size 2 1280x720@120'); b = s['HDMI 1']; assert (b['W'], b['hz'], b['w'], b['ow'], b['oh']) == (1920, 120, 1280, 1920, 1080), b; v.key('y'); until(v, m, 'Kept'); t = out(v, 'monitor size 1 1234x777'); assert 'no such size' in t, t; t = off(v); none_left(t)
    v.mark = len(v.text()); v.type('reboot\n'); v.wait('READY', T(250)); v.wait('$ ', T(60)); time.sleep(3); m, t = on(v); s = shows(v); a, b = s['DP 1'], s['HDMI 1']; assert (a['w'], a['h'], a['ow'], a['hz']) == (1920, 1080, 1920, 240) and (b['w'], b['hz'], b['ow']) == (1280, 120, 1920), s; ok('remembered for each screen, also after a restart'); keep(v, m); t = out(v, 'res 5120x1440', 'Is it good'); v.key('y'); time.sleep(T(1)); assert shows(v)['DP 1']['w'] == 5120; ok('and with "res"')
    m = len(v.text()); v.run('poweroff'); v.p.wait(T(120)); t = since(v, m); none_left(t); assert 'the card was given back' in t; ok('the PC goes off: first the card is given back')
if part('window'):
    fresh(); v = start(); m, t = on(v); keep(v, m); v.key('meta_l', 'shift', 'm'); time.sleep(T(2)); picture(v, 'DP 1', 'ns_window')
    for _ in range(8): v.key('tab')
    v.key('right'); time.sleep(T(1)); picture(v, 'DP 1', 'ns_window_pick'); m = len(v.text()); v.key('tab'); v.key('tab'); v.key('tab'); v.key('ret'); t = until(v, m, r'screens: 0 to \d+x\d+'); time.sleep(T(2)); a = shows(v)['DP 1']; print('      ', a); assert a['w'] != 5120, a; picture(v, 'DP 1', 'ns_window_ask'); until(v, m, 'screens: back', 40); assert shows(v)['DP 1']['w'] == 5120; ok('chosen in the window, and back by itself after 15 seconds'); v.key('esc'); none_left(off(v)); v.quit()
if part('plug'):
    fresh(); v = start(); m, t = on(v); keep(v, m); m = len(v.text()); v.run('gpu native screens unplug 3'); t = until(v, m, r'on 1 of the graphics'); time.sleep(T(1)); alive(v); shot(v, 'ns_one'); ok('the HDMI screen is unplugged: everything is on the other one')
    m = len(v.text()); v.run('gpu native screens plug 3'); t = until(v, m, r'on 2 of the graphics'); assert 'HDMI 1 shows 1920 x 1080 at 143' in t, t; time.sleep(T(1)); alive(v); ok('plugged in again: it is there as before')
    m = len(v.text()); v.run('gpu native screens unplug 1'); t = until(v, m, r'on 1 of the graphics'); alive(v); m = len(v.text()); v.run('gpu native screens unplug 3'); t = until(v, m, r'nvidia: the card was given back'); assert 'no screen is left' in t, t; none_left(t); alive(v); assert lit(shot(v, 'ns_none')) > 100; ok('the last one is unplugged: the firmware\'s screen'); v.quit()
if part('nap'):                                                     # as a large monitor on a real card did: lit, and 0.7 s later it is gone
    fresh(); v = start(); m = len(v.text()); v.run('gpu native screens test nap', 'Is it good like this', T(60)); a = shows(v)['DP 1']; assert (a['W'], a['H']) == (2560, 1440), a; t = until(v, m, r'cards: back after', 30); time.sleep(1); t = since(v, m); a = shows(v)['DP 1']; assert (a['W'], a['H'], a['hz']) == (5120, 1440, 240) and 'Waiting for one' in t and 'the largest 5120x1440 at 240.0' in t, t
    assert re.search(r'cards: DP 1   0 00ffffffffffff00\w{8}--------', t), t; time.sleep(8); assert 'given back' not in since(v, m); keep(v, m); alive(v); picture(v, 'DP 1', 'ns_nap'); none_left(off(v)); ok('a monitor that is half asleep goes away for 3 seconds: it is waited for, and comes back in its full size')
    m = len(v.text()); v.run('gpu native screens test gone', 'Is it good like this', T(60)); t = until(v, m, r'nvidia: the card was given back', 90); assert 'again and again' in t and t.count('Waiting for one') == 4, t; none_left(t); alive(v); assert lit(shot(v, 'ns_gone')) > 100; ok('one that never stays: after 5 times it ends'); v.quit()
if part('wrong'):
    fresh(); v = start(); m, t = on(v, 'narrow'); a = shows(v)['DP 1']; assert a['hz'] == 143, a; ok('240 Hz is refused: the next lower rate'); v.key('n'); until(v, m, 'nvidia: the card was given back')
    m, t = on(v, 'rigid'); keep(v, m); v.run('monitor size 1 1920x1080', 'Is it good like this', T(60)); a = shows(v)['DP 1']; assert (a['x'], a['ow']) == (1600, 1920), a; ok('a card that does not enlarge: the picture at its real size in the middle'); v.key('n'); time.sleep(T(1)); off(v)
    m, t = on(v, 'late'); keep(v, m); m = len(v.text()); t = out(v, 'monitor size 1 2560x1440'); assert 'could not be set' in t, t; alive(v); print('      ', [l for l in t.split('\n') if 'screens:' in l or 'REFUSED' in l][:4]); t = until(v, m, r'nvidia: the card was given back'); assert 'went dark while' in t, t; none_left(t); assert lit(shot(v, 'ns_late')) > 100; ok('a mode that fails though it was accepted, and the one before does not come back: the firmware\'s screen')
    m, t = on(v); v.key('ctrl', 'c'); t = until(v, m, r'nvidia: the card was given back'); none_left(t); alive(v); ok('Ctrl+C at the question: the picture is not kept, and the card is given back')
    m, t = on(v); keep(v, m); t = out(v, 'cores off'); assert 'gpu native screens off' in t, t; alive(v); off(v); ok('the cores are not taken away while the driver runs')
    m, t = on(v, 'blind'); t = until(v, m, r'nvidia: the card was given back'); assert 'no values for the power' in t, t; none_left(t); alive(v); ok('no values for the power: ended')
    m, t = on(v, 'hot'); t = until(v, m, r'nvidia: the card was given back'); assert re.search(r'the end is asked for: \d+ degrees', t), t; none_left(t); alive(v); assert lit(shot(v, 'ns_hot')) > 100; ok('too hot: the firmware\'s screen, and the card is given back')
    m, t = on(v); keep(v, m); m = len(v.text()); v.run('gpu native screens play crash'); t = until(v, m, r'nvidia: the card was NOT given back'); assert 'has crashed' in t and 'CUT OFF' in t, t; time.sleep(T(1)); alive(v); assert lit(shot(v, 'ns_crash')) > 100; ok('the driver crashes while its screens are lit: cut off, and sildenOS goes on on the firmware\'s screen'); v.quit()
if part('speed'):
    fresh(); v = start(); m, t = on(v); keep(v, m); t = out(v, 'video', 'video fast', 60); print('\n'.join('       ' + l for l in t.split('\n') if re.search('screen|speed|memory', l))); off(v); t = out(v, 'video', 'video fast', 60); print('\n'.join('       ' + l for l in t.split('\n') if re.search('screen|speed|memory', l))); v.quit()
print('ALL PASSED')
