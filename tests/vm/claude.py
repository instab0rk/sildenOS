#!/usr/bin/env python3
"""The command claude (src/kernel/claude.c), and pasting into a program for Linux. Needs an installed disk (smoke.py leaves one) and Claude Code's program in $CLAUDE.    tests/vm/claude.py"""
import os, re
from ffdisk import *
subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/home/.claude-code'], capture_output=True); subprocess.run(['mcopy', '-o', '-i', disk(), os.environ.get('CLAUDE', '/opt/claude-code/bin/claude'), '::/home/.claude-code/claude'], check=True)
[put('/system/snap/fresh/' + n, subprocess.run(['mtype', '-i', str(B/'esp.img'), '::/system/snap/fresh/' + n], capture_output=True, check=True).stdout) for n in ('kernel.efi', 'meta.txt')]
v = VM('disk', '--mem', '4000', '--kbd', 'ps2'); v.wait('READY', 300); time.sleep(2); v.run('keymap us', '$ ')
def since(n): return clean(v.text()[n:])
def until(f, t, what):
    e = time.time() + t
    while time.time() < e:
        if f(): return
        time.sleep(.4)
    v.shot('timeout'); print(since(0)[-2500:]); raise SystemExit('TIMEOUT: ' + what)
n = len(v.text()); [v.run(c, 'ended with') for c in ('lx true', 'lx ls /home', 'lx nothing-like-this', 'lx true')]; time.sleep(1); assert 'CRASH' not in v.text(), since(n)[-1500:]; ok('lx again and again')
from PIL import Image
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
v.run('clear', '$ '); n = len(v.text()); v.type('claude connect\n'); until(lambda: 'Paste code' in since(n), 90, 'the sign-in'); time.sleep(2); a = v.shot('cl_login'); url = re.search(r'https://claude\.ai/\S+', since(n))[0]; ok('claude connect asks to sign in')
row = int(os.environ.get('ROW', 9)); to(1, row); btn('left', True); to(len(url), row); btn('left', False); time.sleep(.4); v.key('ctrl', 'c'); time.sleep(1); v.shot('cl_copied'); assert 'ended with' not in since(n), 'Ctrl+C on highlighted text ended the program'; ok('the address is copied, and the program goes on')
v.key('ctrl', 'v'); time.sleep(2); v.shot('cl_pasted'); t = since(n); assert t.count(url) >= 2, t[-1500:]; ok('Ctrl+V reaches the program'); m = len(v.text()); v.key('ret'); time.sleep(8); v.shot('cl_after'); print(since(m)[-600:])
[(v.key('ctrl', 'c'), time.sleep(.7)) for i in range(6)]; until(lambda: 'bash ended with' in since(n), 20, 'the end'); time.sleep(1); n = len(v.text()); v.run('echo ab', '$ '); assert '\nab' in since(n).replace('\r', ''), since(n); ok('and the terminal is as before'); v.quit(); print('ALL PASSED')
