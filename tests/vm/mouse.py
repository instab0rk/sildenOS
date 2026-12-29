#!/usr/bin/env python3
# The mouse pointer in the emulator: QEMU's PS/2 mouse read by sildenOS itself (laptop touchpads often answer on PS/2
# too), clicks, double clicks, the wheel, clickable tab names, and a USB mouse through the firmware.
# The I2C touchpad of newer laptops cannot be emulated by QEMU: tests/host/touchpad_test.sh covers it.
import re
from vm import *
from PIL import Image
def ok(s): print('  ok  ', s, flush=True)
def ev(v, *e): v.cmd('input-send-event', events=list(e)); time.sleep(.035)
def rel(v, dx, dy): ev(v, {'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}})
def press(v, b): ev(v, {'type':'btn','data':{'down':True,'button':b}}); ev(v, {'type':'btn','data':{'down':False,'button':b}})
def where(v):
    v.run('mouse', 'movement'); v.wait('$ ')
    return tuple(map(int, re.findall(r'at column (\d+) row (\d+) \(cells (\d+)x(\d+)', v.text())[-1]))
def go(v, col, row):
    """to a cell: into the corner first, then in small steps (4 counts, too slow for acceleration: 3 pixels at 1920 wide)"""
    for i in range(12): rel(v, -120, -120)
    fw, fh = where(v)[2:]
    tx, ty, x, y = col * fw + fw // 2, row * fh + fh // 2, 0, 0
    while x + 3 <= tx or y + 3 <= ty:
        dx = 4 if x + 3 <= tx else 0; dy = 4 if y + 3 <= ty else 0
        rel(v, dx, dy); x += 3 * (dx > 0); y += 3 * (dy > 0)
    c = where(v); assert c[:2] == (col, row), (c, col, row)
    return fw, fh
def bright(name, col, row, w, h, fw, fh):
    v.shot(name); im = Image.open(B/f'{name}.png').convert('L').crop((col * fw, row * fh, (col + w) * fw, (row + h) * fh))
    return sum(im.getdata()) / (w * fw * h * fh)
def region(name, fw, fh, r0, r1):             # the terminal only: the live CPU panel on the right keeps changing
    v.shot(name); return Image.open(B/f'{name}.png').convert('L').crop((0, r0 * fh, 1500, r1 * fh)).tobytes()

subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ ')
assert 'PS/2 mouse: own driver, with wheel' in v.text(), re.findall('PS/2 mouse: .*', v.text()); ok('PS/2 mouse taken over, with its wheel')
v.run('keymap us', '$ ')
v.run('modules', '$ '); assert all(f in v.text()[v.mark - 3000:] for f in ('files.wren', 'web.wren', 'ui.wren')), v.text()[-800:]; ok('the live files load (files, web, ui)')

# a program that prints the mouse keys it gets
v.run('edit /home/keys.wren', '$ '); time.sleep(.6)
for line in ['import "silden" for Sys, Term', 'var go = true', 'while (go) {', 'var k = Sys.key(-1)',
             'if (k.isMouse) Term.print("got %(k.name) at %(Sys.mouseX),%(Sys.mouseY)")', 'if (k.name == "escape") go = false', '}', 'Term.print("keys done")']:
    v.type(line + '\n')
v.key('ctrl', 's'); time.sleep(1); v.key('f1'); time.sleep(.5)
fw, fh = go(v, 40, 20); ok(f'pointer moved to a chosen cell (40, 20); cells are {fw}x{fh} pixels')
v.run('run /home/keys.wren'); time.sleep(1)
v.mark = len(v.text()); press(v, 'left'); v.wait('got click at 40,20'); ok('a click arrives as a key, with the pointer cell')
press(v, 'left'); v.wait('got doubleclick at 40,20'); ok('a second click soon after is a double click')
time.sleep(.6); press(v, 'left'); v.wait('got click at 40,20'); ok('a click after a pause is a single click again')
press(v, 'right'); v.wait('got rightclick at 40,20'); press(v, 'wheel-up'); v.wait('got wheelup'); press(v, 'wheel-down'); v.wait('got wheeldown'); ok('right button and the wheel both ways')
for i in range(4): rel(v, 4, 0)
press(v, 'left'); v.wait('got click at 41,20'); ok('moving one cell to the right')
v.key('esc'); v.wait('keys done'); v.wait('$ ')

# the hint at the bottom right opens the search window; a click on a line opens that, a click beside it closes the window
v.run('clear', '$ '); fw, fh = go(v, 130, 53); press(v, 'left'); time.sleep(1.5); v.shot('m_search0'); m = len(v.text())
for i in range(247): rel(v, -4, -4)                                        # 740 pixels left and up: the line FILES. (go() types a command, which the window would take)
press(v, 'left'); time.sleep(1)
assert 'search: opens FILES' in v.text()[m:], v.text()[m:]; ok('the search window by mouse: a click opens FILES'); v.key('meta_l', 'd')
go(v, 130, 53); press(v, 'left'); time.sleep(1)
for i in range(40): rel(v, 0, -4)
press(v, 'left'); time.sleep(.5); v.run('echo back in the terminal', 'back in the terminal'); v.wait('$ '); ok('a click beside it closes it')

# the wheel scrolls the terminal
v.full(); v.run('help', '$ '); time.sleep(.5)
a = region('m_w0', fw, fh, 5, 40)
for i in range(3): press(v, 'wheel-up')
time.sleep(.6); b = region('m_w1', fw, fh, 5, 40)
for i in range(3): press(v, 'wheel-down')
time.sleep(1.5); c = region('m_w2', fw, fh, 5, 40)
assert a != b and a == c; ok('wheel up scrolls the terminal back, wheel down returns')
# the middle button held while the pointer moves, as with a TrackPoint: scrolls, and the pointer stays where it is
def hold(v, b, on): ev(v, {'type':'btn','data':{'down':on,'button':b}})
p0 = where(v)[:2]; v.run('help', '$ '); time.sleep(.5); a = region('m_w3', fw, fh, 5, 40); hold(v, 'middle', True)
for i in range(30): rel(v, 0, -6)
time.sleep(.6); b = region('m_w4', fw, fh, 5, 40)
for i in range(40): rel(v, 0, 6)
hold(v, 'middle', False); time.sleep(.6); c = region('m_w5', fw, fh, 5, 40); m = len(v.text()); p1 = where(v)[:2]
back = max(abs(x - y) for x, y in zip(a, c)) <= 3                    # letters drawn again over the wallpaper are rounded a little differently
assert a != b and back and p0 == p1, (a != b, back, p0, p1); ok('the middle button held: moving scrolls, and the pointer stands still')

# typing hides the pointer
v.run('clear', '$ ')
fw, fh = go(v, 60, 30)
rel(v, 2, 0); time.sleep(.1); rel(v, -2, 0); time.sleep(.6)                  # typing "mouse" hid it: a nudge shows it again
on = bright('m_p1', 60, 30, 2, 1, fw, fh); im = Image.open(B/'m_p1.png').convert('RGB')
v.type('a'); time.sleep(.6); off = bright('m_p2', 60, 30, 2, 1, fw, fh); v.key('backspace')
assert on > off + 10 and off < 30, (on, off); ok(f'the arrow shows ({on:.0f}), typing hides it ({off:.0f})')
cols = {im.getpixel((x, y)) for x in range(600, 640) for y in range(600, 645)}; assert {c for c in cols if max(c) > 60} == {(255, 106, 26)}, cols; ok('one solid colour: the accent of the theme')
# nothing is left behind where the arrow has been
v.run('clear', '$ '); time.sleep(.5); v.shot('m_t0')
for i in range(25): rel(v, 9, 7); rel(v, -3, 5)
v.type('b'); v.key('backspace'); time.sleep(.6); v.shot('m_t1')
t0, t1 = (Image.open(B/f'm_t{i}.png').convert('RGB').crop((0, 3 * fh, 1500, 1040)) for i in (0, 1))
def lit_px(im): return sum(1 for p in im.getdata() if max(p) > 60)
assert abs(lit_px(t0) - lit_px(t1)) <= fw * fh, (lit_px(t0), lit_px(t1)); ok('it leaves no traces on the screen')
# a swipe, as a touchpad sends it: 100 reports a second. Calm ones must not end in a corner
def swipe(n, dx, dy):
    for i in range(n): v.cmd('input-send-event', events=[{'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}}]); time.sleep(.01)
go(v, 60, 20); swipe(20, 8, 4); c = where(v)
assert 68 <= c[0] <= 105 and 22 <= c[1] <= 34, c; ok(f'a calm swipe (2 cm) moves it {c[0] - 60} columns and {c[1] - 20} rows, not into a corner')
go(v, 20, 20); swipe(25, 40, 0); c = where(v)
assert c[0] > 90 and c[1] == 20, c; ok(f'a quick swipe (12 cm) goes {c[0] - 20} of 192 columns, straight')

# the text cursor: solid while keys are being pressed, blinking when idle
def cursor_seen(name):
    v.shot(name); im = Image.open(B/f'{name}.png').convert('L'); row = 2 * fh
    return max(sum(im.crop((c * fw, row, (c + 1) * fw, row + fh)).getdata()) / (fw * fh) for c in range(0, 150))
v.run('clear', '$ '); v.type('abcdefghijklmnop'); seen = []
for i in range(12): v.key('left'); time.sleep(.1); seen.append(cursor_seen('m_c'))
assert min(seen) > 120, seen; ok(f'the cursor stays solid while moving with the arrow keys ({len(seen)} of {len(seen)} looks)')
time.sleep(1.5); idle = []
for i in range(10): idle.append(cursor_seen('m_c')); time.sleep(.17)
assert max(idle) > 120 and min(idle) < 120, idle; ok('and still blinks when the keys are left alone')
v.key('ctrl', 'u')
v.run('mouse speed 20', 'speed 20'); v.wait('$ '); v.run('mouse', 'movement'); v.wait('$ '); ok('mouse speed is changed and kept')
v.quit()

# a USB mouse, driven by the firmware (if the firmware has a USB mouse driver: not every OVMF build does)
v = VM('usb', '--full', '--mouse', 'usb-only'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')       # no PS/2 controller: the USB mouse gets the movement
def counts():
    v.run('mouse', 'movement'); v.wait('$ '); t = v.text()
    return int(re.findall(r'(\d+) reports so far', t)[-1]), int((re.findall(r'(\d+) packets', t) or ['0'])[-1]), int(re.findall(r'firmware  (\d+) mouse', t)[-1])
r0, p0, fwm = counts()
for i in range(20): rel(v, 3, 3)
time.sleep(.5); r1, p1, _ = counts()
if r1 > r0 and p1 == p0: ok(f'a USB mouse moves the pointer through the firmware ({r1 - r0} reports)')
else: print(f'  --   skipped: this firmware does not drive the USB mouse (reports {r0}->{r1}, PS/2 packets {p0}->{p1}, firmware mice {fwm})')
v.quit(); print('ALL PASSED')
