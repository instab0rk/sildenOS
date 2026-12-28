#!/usr/bin/env python3
"""The editor: several files, side by side, find and replace, moving and commenting lines, colours.   tests/vm/editor.py"""
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(3); v.run('keymap us', '$ '); time.sleep(.5)
def out(c, t=.8): v.key('f1'); m = len(v.text()); v.type(c + '\n'); time.sleep(t); return v.text()[m:].replace('\r', '')
def keys(*k):
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.12)
    time.sleep(.3)
def save(): keys(('ctrl', 's')); time.sleep(.5)
def file(n, *want):
    t = out(f'cat {n}'); t = t[t.index(f'cat {n}') + len(f'cat {n}'):]; t = t[:t.rindex('root@')].strip('\n'); assert t == '\n'.join(want), (t, want)
out('edit /home/a.txt'); v.type('one cat\ntwo Cat\nthree cats\n'); save(); v.shot('ed_one')
keys(('ctrl', 'home'), ('ctrl', 'h')); v.type('cat\n'); v.type('dog\n'); time.sleep(.3); v.shot('ed_ask'); v.type('ny'); time.sleep(.3); keys('esc'); save(); file('/home/a.txt', 'one cat', 'two dog', 'three cats'); ok('replace: no, yes, stop')
v.key('f3'); keys(('ctrl', 'home'), ('ctrl', 'h')); v.type('cat\n'); v.type('catcat\n'); time.sleep(.3); v.type('a'); time.sleep(.3); save(); file('/home/a.txt', 'one catcat', 'two dog', 'three catcats'); ok('all of them, also when the new text has the old one in it')
v.key('f3'); keys(('ctrl', 'z')); save(); file('/home/a.txt', 'one cat', 'two dog', 'three cats'); v.key('f3'); keys(('ctrl', 'y')); save(); file('/home/a.txt', 'one catcat', 'two dog', 'three catcats'); ok('undo and redo')
v.key('f3'); keys(('ctrl', 'home'), ('alt', 'down')); keys(('ctrl', 'd')); save(); file('/home/a.txt', 'two dog', 'one catcat', 'one catcat', 'three catcats'); ok('a line down, a line twice')
out('edit /home/b.py'); v.type('import os\ndef hello(name, n=42):\n    # says hello\nprint("hi " + name, True)'); save(); keys(('ctrl', 'home'), ('shift', 'down'), ('shift', 'down'), ('ctrl', 'slash')); save(); file('/home/b.py', '# import os', '# def hello(name, n=42):', '    # says hello', '    print("hi " + name, True)')
v.key('f3'); keys(('ctrl', 'slash')); keys('tab'); save(); file('/home/b.py', '    import os', '    def hello(name, n=42):', '    # says hello', '    print("hi " + name, True)'); v.key('f3'); keys(('shift', 'tab'), 'esc'); save(); ok('comment and indent')
v.shot('ed_two'); keys(('ctrl', 'b')); v.shot('ed_beside'); keys(('alt', 'right')); keys(('ctrl', 'end')); v.type('left side'); v.shot('ed_beside2'); keys(('ctrl', 'w')); v.shot('ed_warn'); save(); file('/home/a.txt', 'two dog', 'one catcat', 'one catcat', 'three catcats', 'left side'); ok('side by side')
out('edit /src/kernel/bluetooth.c'); time.sleep(.5); keys(('ctrl', 'f')); v.type('bt_state'); time.sleep(.4); v.shot('ed_find'); keys('down'); v.shot('ed_find2'); keys('ret'); v.shot('ed_c'); out('edit /src/live/ui.wren'); time.sleep(.5); keys('pgdn', ('ctrl', 'b')); v.shot('ed_three'); keys(('ctrl', 'b')); v.shot('ed_wren')
for f, t in (('p.html', '<!-- hi -->\n<h1 class="a">Hei &amp; hallo</h1>\n'), ('s.css', 'h1 { color: #ff0000; margin: 2px }\n'), ('c.json', '{ "name": "x", "n": 12, "ok": true }\n'), ('m.md', '# Title\nSome **bold** and `code` and [a link](http://x)\n')): out('edit /home/' + f, .5); v.type(t); save()
v.shot('ed_md'); keys(*[('ctrl', 'w')] * 9); v.shot('ed_closed'); out('edit /home/a.txt'); out('edit /home/b.py'); v.key('f3'); v.type('x = 1\n'); keys(('ctrl', 'b')); time.sleep(.3); ok('closing')
v.skip = False; m = len(v.text()); v.key('f1'); v.type('sleep\n'); time.sleep(12); assert v.p.poll() is not None; v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); time.sleep(4); v.key('f3'); time.sleep(.6); v.shot('ed_back'); ok('after sleep')
print('ALL PASSED')
