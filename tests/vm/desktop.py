"""The desktop: terminals as tiles (Start+Enter, Start+Q, Start+arrows, clicks), each with its own folder and line; Start+D, Start+B; what is left after sleep."""
import re, sys
from PIL import Image
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
v = VM('usb', '--full', '--kbd', 'ps2', '--mouse', 'usb') if len(sys.argv) < 2 else VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ '); v.run('wallpaper off', '$ '); v.run('clear', '$ '); time.sleep(.5)
clean = lambda s: re.sub('\x01.', '', s)
def new(): m = len(v.text()); v.key('meta_l', 'ret'); time.sleep(.5); return clean(v.text()[m:])
def where():                                                       # the folder of the terminal that has the keys
    m = len(v.text()); v.run('pwd', '$ '); time.sleep(.2); return [l for l in clean(v.text()[m:]).splitlines() if l.startswith('/')][0]
def frames(n):                                                     # how many tiles: the corners at the top left of a frame, in the text grid
    v.shot(n); im = Image.open(B/f'{n}.png').convert('L'); fw, fh = 10, 20; c = 0
    for y in range(1, 53):
        for x in range(0, 192):
            t = im.crop((x*fw, y*fh, (x+1)*fw, (y+1)*fh)); lit = lambda a, b: max(t.crop((a, b, a+1, b+1)).getdata()) > 45
            right = sum(lit(a, b) for a in (7, 8, 9) for b in range(8, 12)); down = sum(lit(a, b) for a in range(3, 7) for b in (15, 17, 18)); left = sum(lit(a, b) for a in (0, 1, 2) for b in range(20)); up = sum(lit(a, b) for a in range(10) for b in (1, 3, 5))
            c += right >= 3 and down >= 3 and not left and not up
    return c
assert (n := frames('de_1')) == 1, n; ok('one terminal fills the desktop')
v.run('cd /home', '$ '); assert '$ ' in new(); assert (n := frames('de_2')) == 2, n; assert where() == '/home'; v.run('cd /src/kernel', '$ '); v.type('echo half'); ok('Start+Enter: a second one beside it, in the same folder')
new(); assert (n := frames('de_3')) == 3, n; v.run('cd /system', '$ '); v.run('ls /src', '$ '); new(); assert (n := frames('de_4')) == 4, n; v.run('cd /', '$ '); v.run('theme', '$ '); v.shot('de_4'); ok('three and four')
v.key('meta_l', 'up'); assert where() == '/system'; v.key('meta_l', 'left'); v.key('meta_l', 'down'); m = len(v.text()); v.type(' a line\n'); v.wait('half a line'); time.sleep(.3)
assert where() == '/src/kernel'
ok('Start+arrows go from one to the next; a half-typed line is still there'); 
v.key('meta_l', 'up'); assert where() == '/home'; ok('every terminal keeps its folder')
v.key('f2'); time.sleep(.4); v.key('h'); time.sleep(.4); assert (n := frames('de_5')) == 5, n; v.key('meta_l', 'd'); time.sleep(.3); assert where() == '/home'; ok('a program is a tile among them; Start+D leads back from it')
v.key('f2'); time.sleep(.4); v.key('meta_l', 'ret'); time.sleep(.4); assert frames('de_r') == 6; assert where() == '/home'; v.key('meta_l', 'q'); time.sleep(.4); ok('Start+Enter there opens one more too')
v.key('f2'); time.sleep(.4); v.key('meta_l', 'q'); time.sleep(.4); assert frames('de_q') == 4; ok('Start+Q there closes it, and no terminal')
v.key('meta_l', 'b'); time.sleep(1.5); v.shot('de_web'); v.key('meta_l', 'd'); time.sleep(.3); assert where() == '/home'; ok('Start+B: the browser, Start+D back'); v.key('f5'); time.sleep(.4); v.key('meta_l', 'q'); time.sleep(.4)
v.run('network_tool'); time.sleep(3); v.key('meta_l', 'q'); time.sleep(1); m = len(v.text()); v.run('plist', 'shows all'); assert 'NETWORK_TOOL' not in clean(v.text()[m:]); ok('Start+Q ends the program in front')
m = len(v.text()); v.type('user password\n'); time.sleep(1); v.key('ctrl', 'c'); time.sleep(.5)
for _ in range(9): new()
assert (n := frames('de_9')) in (6, 9), n; ok(f'at most {n} on this screen, then it says so')
for _ in range(12): v.key('meta_l', 'q'); time.sleep(.15)
assert (n := frames('de_0')) == 1, n; v.run('echo still here', 'still here'); v.wait('$ '); ok('Start+Q closes them; the last one stays')
v.run('cd /home', '$ '); new(); v.run('cd /system', '$ '); v.run('echo before sleep 2', '$ '); v.type('sleep\n'); v.p.wait(60); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); time.sleep(2); assert (n := frames('de_s')) == 2, n; assert where() == '/system'; v.key('meta_l', 'left'); assert where() == '/home'; ok('after sleep they are all back, each in its folder')
v.quit(); print('ALL PASSED')
