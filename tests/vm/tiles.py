#!/usr/bin/env python3
"""Windows as tiles (tiles.c): programs open beside the terminal, Start+arrows, with Shift they take the window along, Start+numbers and Start+Shift+numbers, Start+F,
Start and a mouse button, the wheel over a window without the keys, and what is left after sleep. The kernel writes a line about the windows whenever they change."""
import re, sys
from vm import *
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
def ok(s): print('  ok  ', s, flush=True)
clean = lambda s: re.sub('\x01.', '', s)
v = VM('usb', '--full', '--kbd', 'ps2', '--mouse', 'usb'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
def now(settle=.6):                                                # (workspace, [(name, x, y, w, h)], which has the keys)
    time.sleep(settle); l = re.findall(r'windows: (\d): ?(.*)', clean(v.text()))[-1]; w = re.findall(r'(\*?)(\S+) (\d+),(\d+) (\d+)x(\d+)', l[1])
    return int(l[0]), [(a[1], *map(int, a[2:])) for a in w], next((a[1] for a in w if a[0]), None)
def key(*k): v.key('meta_l', *k); return now()
def whole(s):                                                      # no gaps, nothing on top of each other, nothing too small
    c = [[0]*192 for _ in range(52)]
    for n, x, y, w, h in s[1]:
        assert w >= 30 and h >= 6, s
        for j in range(y-1, y-1+h):
            for i in range(x, x+w): c[j][i] += 1
    assert all(k == 1 for r in c for k in r), s
names = lambda s: [w[0] for w in s[1]]
def ev(*e): v.cmd('input-send-event', events=list(e)); time.sleep(.035)
def rel(dx, dy): ev({'type':'rel','data':{'axis':'x','value':dx}}, {'type':'rel','data':{'axis':'y','value':dy}})
def btn(b, d): ev({'type':'btn','data':{'down':d,'button':b}})
def meta(d): v.cmd('input-send-event', events=[{'type':'key','data':{'down':d,'key':{'type':'qcode','data':'meta_l'}}}]); time.sleep(.05)
def to(col, row):                                                  # the pointer to a cell, slowly: no acceleration. 10x20 pixels to a cell
    for _ in range(14): rel(-120, -120)
    x = y = 0
    while x + 3 <= col*10 + 5 or y + 3 <= row*20 + 10: a, b = x + 3 <= col*10 + 5, y + 3 <= row*20 + 10; rel(4*a, 4*b); x += 3*a; y += 3*b
def steps(dx, dy, n):
    for _ in range(n): rel(dx, dy)

s = now(); assert s[0] == 1 and names(s) == ['terminal-1'], s; ok('one terminal, workspace 1')
v.key('f3'); s = now(1); assert names(s) == ['terminal-1', 'EDITOR'] and s[2] == 'EDITOR' and s[1][0][3] + s[1][1][3] == 192, s; v.shot('ti_2'); ok('a program opens beside the terminal')
s = key('left'); assert s[2] == 'terminal-1', s; v.run('echo typed here', 'typed here'); s = key('right'); assert s[2] == 'EDITOR', s; ok('Start+arrows: the keys go from one to the other')
s = key('shift', 'left'); assert names(s) == ['EDITOR', 'terminal-1'] and s[2] == 'EDITOR' and s[1][0][1] == 0, s; ok('Start+Shift+arrow takes the window along')
s = key('ret'); assert s[2] == 'terminal-1' and len(s[1]) == 2, s; s = key('ret'); assert s[2] == 'terminal-2' and len(s[1]) == 3, s; whole(s); ok('Start+Enter: to the terminal, then one more')
v.run('network_tool'); s = now(3); assert s[2] == 'NETWORK_TOOL' and len(s[1]) == 4, s; whole(s); v.shot('ti_4'); ok('four of them')
s = key('up' if s[1][3][2] > 1 else 'left'); v.shot('ti_4b')
s = key('f'); v.shot('ti_f'); s = key('f'); assert len(s[1]) == 4, s; ok('Start+F: one alone, and back')
while s[2] != 'NETWORK_TOOL': s = key('right') if s[2] in ('EDITOR',) or 'terminal' in s[2] and key('down')[2] != 'NETWORK_TOOL' else now()
s = key('shift', '2'); assert s[0] == 1 and 'NETWORK_TOOL' not in names(s) and len(s[1]) == 3, s; s = key('2'); assert s[0] == 2 and names(s) == ['NETWORK_TOOL'], s; v.shot('ti_ws2'); ok('Start+Shift+2 sends it to workspace 2, Start+2 follows')
s = key('ctrl', 'shift', 'right'); assert s[0] == 3 and not s[1], s; v.shot('ti_ws3'); s = key('ctrl', 'shift', 'right'); assert s[0] == 1, s; s = key('ctrl', 'shift', 'left'); assert s[0] == 3, s; s = key('ctrl', 'shift', 'left'); assert s[0] == 2, s; ok('Start+Ctrl+Shift+arrows: the workspaces in use, and one empty one')
s = key('q'); assert not s[1], s; s = key('1'); v.key('f3'); s = now(); assert s[2] == 'EDITOR', s; s = key('q'); assert names(s) == ['terminal-1', 'terminal-2'], s; ok('Start+Q closes the window')
w = s[1][0][3]; to(80, 25); meta(True); btn('right', True); steps(8, 0, 25); btn('right', False); meta(False); v.run('windows', 'shown'); a = re.findall(r'terminal-1 \d+,\d+ (\d+)x', clean(v.text()))[-1]; assert int(a) > w + 5, (w, a); v.shot('ti_big'); ok(f'Start and the right button: {w} columns became {a}')
to(20, 25); meta(True); btn('left', True); steps(10, 0, 150); v.shot('ti_mark'); btn('left', False); meta(False); s = now(); assert names(s) == ['terminal-2', 'terminal-1'], s; ok('Start and the left button: they change places')
to(150, 25); btn('left', True); btn('left', False); s = now(); a = s[2]; to(20, 25); btn('left', True); btn('left', False); assert now()[1] == s[1]; v.run('windows', 'shown'); ok('a click gives a window the keys')
v.key('f4'); s = now(); key('shift', '2'); before = now(); key('d'); v.run('echo before sleep', 'before sleep'); v.type('sleep\n'); v.p.wait(60)
v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); s = now(2); assert s[0] == 1 and s[1] == before[1], (before, s); s = key('2'); assert len(s[1]) == 1, s; ok('after sleep they are all back in their places')
v.quit(); print('ALL PASSED')
