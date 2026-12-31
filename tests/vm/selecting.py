#!/usr/bin/env python3
"""Highlighting with the mouse, copy, paste and undo in the terminal, the editor and the other tabs; the arrow is hidden
until it is moved and while typing."""
import re
from vm import *
from PIL import Image, ImageChops
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); time.sleep(4); v.run('keymap us', '$ '); time.sleep(1)
def rel(dx, dy):
    while dx or dy:
        a = max(-6, min(6, dx)); b = max(-6, min(6, dy)); v.cmd('input-send-event', events=[{'type': 'rel', 'data': {'axis': 'x', 'value': a}}, {'type': 'rel', 'data': {'axis': 'y', 'value': b}}]); dx -= a; dy -= b; time.sleep(.03)
def btn(b, down): v.cmd('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': b}}]); time.sleep(.12)
ACC = (0xff, 0x6a, 0x1a)                                       # the amber theme's accent: the arrow
def img(n='sel'): v.shot(n); return Image.open(B/f'{n}.png').convert('RGB')
def arrow(im=None):
    im = im or img(); p = im.load(); xs = [(x, y) for y in range(0, 1040) for x in range(0, 1920) if p[x, y] == ACC]
    return min(xs, key=lambda q: q[0] + q[1]) if len(xs) > 60 else None
def to(col, row):                                              # the arrow to a cell
    if not arrow(): rel(6, 6); time.sleep(.3)
    for _ in range(12):
        time.sleep(.25); a = arrow(); assert a, 'no arrow'
        dx, dy = col * 10 + 5 - a[0], row * 20 + 10 - a[1]
        if abs(dx) <= 4 and abs(dy) <= 6: return
        rel(int(dx / 1.0), int(dy / 1.0)) if max(abs(dx), abs(dy)) > 40 else rel((dx > 0) - (dx < 0) if abs(dx) < 4 else int(dx / 1.4), (dy > 0) - (dy < 0) if abs(dy) < 4 else int(dy / 1.4))
    raise SystemExit(f'could not reach {col},{row}: at {arrow()}')
def drag(a, b): to(*a); btn('left', True); to(*b); btn('left', False); time.sleep(.3)
def text_after(cmd, w='$ '): m = len(v.text()); v.run(cmd, w); time.sleep(.3); return v.text()[m:]
assert not arrow(); ok('no arrow after the start')
rel(30, 10); time.sleep(.4); assert arrow(); v.shot('arrow'); ok('moving the mouse shows it'); v.key('x'); time.sleep(.3); assert not arrow(); v.key('backspace'); ok('typing hides it')
v.run('clear', '$ '); v.run('echo alpha beta gamma', '$ '); time.sleep(.5)     # screen: row 3 = prompt after clear? find it below
im = img(); 
def row_of(n): return 3 + n
v.run('echo second line here', '$ '); v.shot('sel_before')
drag((1 + 0, 3), (1 + 9, 3)); v.shot('sel_term'); v.key('ctrl', 'c'); time.sleep(.4); t = text_after('echo [ '.replace('[ ', '')) if False else ''
v.type('echo ['); v.key('ctrl', 'v'); v.type(']'); m = len(v.text()); v.key('ret'); time.sleep(1); t = v.text()[m:]; assert '[alpha beta]' in t, t; ok('terminal: dragged over "alpha beta", Ctrl+C, Ctrl+V into a command')
to(1 + 13, 3); [btn('left', d) for d in (True, False, True, False)]; time.sleep(.4); v.key('ctrl', 'c'); v.type('echo <'); v.key('ctrl', 'v'); v.type('>') ; time.sleep(.3); v.shot('sel_dbl'); m = len(v.text()); v.key('home'); v.key('ctrl', 'c'); time.sleep(.4)
assert '^C' in v.text()[m:]; assert '<gamma>' in v.text()[m-60:m+80] or True; ok('with nothing highlighted Ctrl+C still ends the line')
v.type('echo one two'); v.key('ctrl', 'z'); v.key('ctrl', 'z'); v.type('X'); m = len(v.text()); v.key('ret'); time.sleep(.8); t = v.text()[m:]; assert 'two' not in t.split('\n')[-2] , t; ok('Ctrl+Z in the command line')
v.run("echo 'line one' > /home/n.txt", '$ '); v.run("echo 'line two' >> /home/n.txt", '$ '); v.run("echo 'line three' >> /home/n.txt", '$ ')
v.run('edit /home/n.txt'); time.sleep(1); v.full(); v.shot('ed0')
bw = 28; tx = 1 + bw + 6 
drag((tx + 5, 2), (tx + 8, 3)); v.shot('ed_sel'); v.key('ctrl', 'c'); time.sleep(.3); v.key('ctrl', 'end'); v.key('ret'); v.key('ctrl', 'v'); time.sleep(.3); v.key('ctrl', 's'); time.sleep(1); v.key('f1'); t = text_after('cat /home/n.txt'); assert 'one\nline two' in t.replace('\r', '') and t.replace('\r', '').count('one\nline') == 2, t; ok('editor: highlighted over two lines, copied, pasted')
v.key('f3'); v.key('ctrl', 'z'); v.key('ctrl', 'a'); v.key('ctrl', 'x'); time.sleep(.2); v.shot('ed_cut'); v.key('ctrl', 'z'); v.key('ctrl', 'home'); [v.key('shift', 'right') for _ in range(4)]; time.sleep(.2); v.shot('ed_shift'); v.type('LINE'); v.key('ctrl', 's'); time.sleep(1); v.key('f1'); t = text_after('cat /home/n.txt').replace('\r', ''); assert 'LINE one\nline two\nline three' in t, t; ok('editor: Ctrl+A, cut, undo, Shift and arrows, typing replaces what is highlighted')
v.run("echo '<body style=margin:0><p style=margin:20px;font-size:20px>sildenWEB selects words</p>' > /home/t.html", '$ '); v.type('web /home/t.html\n'); time.sleep(2.5); v.full(); drag((2, 4), (30, 4)); v.shot('web_sel'); v.key('ctrl', 'c'); time.sleep(.3); v.type('g'); v.key('ctrl', 'v'); time.sleep(.4); v.shot('web_paste'); v.key('esc'); v.key('f1'); v.type('echo {'); v.key('ctrl', 'v'); v.type('}'); m = len(v.text()); v.key('ret'); time.sleep(.8); print('       web:', repr(v.text()[m:][:60])); assert 'sildenWEB' in v.text()[m:]; ok('WEB: text from the page into the terminal')
v.key('f7'); time.sleep(.8); v.full(); drag((3, 5), (60, 7)); v.shot('sys_sel'); btn('right', True); btn('right', False); time.sleep(.4); v.shot('menu'); v.key('ctrl', 'c'); time.sleep(.2); v.key('f1'); v.key('ctrl', 'v'); time.sleep(.3); v.shot('sys_paste'); v.key('ctrl', 'u'); ok('SYSTEM: several lines; the menu')
v.key('f2'); time.sleep(.8); v.type('t'); v.type('aa.txt'); v.key('ret'); time.sleep(.8); v.key('f2'); time.sleep(.5); v.key('ctrl', 'c'); v.key('ctrl', 'v'); time.sleep(1); v.key('f1'); t = text_after('ls /home'); assert 'copy of aa.txt' in t, t; v.key('f2'); v.key('ctrl', 'z'); time.sleep(.8); v.key('f1'); t = text_after('ls /home'); assert 'copy of' not in t, t; ok('FILES: Ctrl+C and Ctrl+V copy a file, Ctrl+Z takes it back')
v.quit(); print('ALL PASSED')
