#!/usr/bin/env python3
"""The editor: Tab writes the rest of a word, and is Tab again afterwards.   tests/vm/complete.py"""
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(.5)
def out(c, t=.8): v.key('f1'); m = len(v.text()); v.type(c + '\n'); time.sleep(t); return v.text()[m:].replace('\r', '')
def keys(*k):
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.12)
    time.sleep(.3)
def file(n, *want):
    keys(('ctrl', 's')); time.sleep(.5); t = out(f'cat {n}'); t = t[t.index(f'cat {n}') + len(f'cat {n}'):]; t = t[:t.rindex('root@')].strip('\n'); assert t == '\n'.join(want), (t, want)
out('edit /home/a.txt'); v.type('strawberry\nstr'); keys('tab'); v.type(' x'); file('/home/a.txt', 'strawberry', 'strawberry x'); ok('the only one that fits is written')
out('edit /home/b.txt'); v.type('strawberry\nstr'); keys('tab', 'tab'); v.type('x\n'); keys('tab'); v.type('y '); keys('tab'); v.type('z\nqqq'); keys('tab'); v.type('w'); file('/home/b.txt', 'strawberry', 'strawberry    x', '    y     z', '    qqq    w'); ok('after completing, at the start, after a space and where nothing fits: spaces')
out('edit /home/c.txt'); v.type('counter\ncountry\ncou'); keys('tab'); v.shot('co_list'); keys('down', 'tab', 'tab'); v.type('.\ncou'); keys('tab'); v.type('e'); keys('ret'); v.type('\ncou'); keys('tab', 'esc', 'tab'); v.type('.')
file('/home/c.txt', 'counter', 'country', 'counter    .', 'counter', 'count    .'); ok('a list: the arrows, more letters, Enter, Esc')
v.key('f3'); keys(('ctrl', 'a'), 'delete'); v.type('counter\ncountry\ncou'); keys('tab', 'tab', ('ctrl', 'z')); file('/home/c.txt', 'counter', 'country', 'cou'); ok('one Ctrl+Z takes it back')
out('edit /home/d.wren'); v.type('import "silden" for Scr'); keys('tab'); v.type('\nScreen.'); keys('tab'); v.shot('co_wren'); v.type('hots'); keys('tab'); v.type('(1)\nscre'); keys('tab'); v.shot('co_case'); keys('esc'); file('/home/d.wren', 'import "silden" for Screen', 'Screen.hotspot(1)', 'Screen'); ok('Wren: the classes of sildenOS and what they can do, capitals or not')
out('edit /home/e.py'); v.type('import silden\nsilden.batt'); keys('tab'); v.type('()\nretu'); keys('tab'); v.type(' 1\nsilden.'); keys('tab'); v.shot('co_py'); keys('esc'); file('/home/e.py', 'import silden', 'silden.battery()', 'return 1', 'silden.'); ok('Python: the functions of silden, and the words of the language')
out('edit /home/f.c'); v.type('int main() { scroll_b'); keys('tab'); v.type('; os()->snapsh'); file('/home/f.c', 'int main() { scroll_begin; os()->snapsh'); ok('C: silden.h')
out('edit /src/kernel/screen.c', 1.5); keys(('ctrl', 'end')); v.type('\nst'); t0 = time.time(); keys('tab'); v.shot('co_big'); print(f'       a large file: {time.time() - t0:.1f} s'); keys('esc', ('shift', 'up'), 'tab'); v.shot('co_mark'); ok('a large file; marked lines still move')
out('edit /home/g.txt'); v.type('read\nread_file\nre'); keys('tab', 'ret'); v.type('re'); keys('tab', 'tab'); v.type('x'); file('/home/g.txt', 'read', 'read_file', 'read', 'read    x'); ok('a whole word with longer ones beside it: Enter and Tab as always')
v.quit(); print('ALL PASSED')
