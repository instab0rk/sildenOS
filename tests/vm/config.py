#!/usr/bin/env python3
"""The config file /home/config/sildenOS.conf: keys, settings, themes, commands at the start, and what is wrong in it.   tests/vm/config.py"""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = VM('usb', '--full', '--kbd', 'ps2'); v.wait('READY', 120); v.wait('$ '); time.sleep(2); v.run('keymap us', '$ '); time.sleep(1)
def clean(s): return re.sub('\x01.', '', s)
def keys(*k):
    m = len(v.text())
    for x in k: v.key(*x) if isinstance(x, tuple) else v.key(x); time.sleep(.2)
    time.sleep(.5); return clean(v.text()[m:])
def out(c): v.key('meta_l', 'd'); m = len(v.text()); v.run(c, '$ '); time.sleep(.5); return clean(v.text()[m:])
def has(a, *w):
    for x in w: assert x in a, (x, a[-1500:])
P = '/home/config/sildenOS.conf'
def write(*lines):
    out(f'echo "{lines[0]}" > {P}')
    for l in lines[1:]: out(f'echo "{l}" >> {P}')
    time.sleep(1.5)
t = out(f'cat {P}'); has(t, '[keys]', '# search = Start+Space, Ctrl+Space', '[appearance]', '# theme = amber', '# run = clock'); has(out('config check'), 'everything is right. 0 lines'); ok('the file is there, with everything as notes')
v.shot('co_file'); out('config'); time.sleep(1); v.shot('co_edit'); keys(('meta_l', 'd'))
write('[keys]', 'search = Start+J', 'power = none', 'Start+X = echo from my key', 'Start+Y = calendar', '[editor keys]', 'save = Ctrl+E'); has(out('config check'), 'everything is right. 5 lines')
a = keys(('meta_l', 'j')); v.shot('co_j'); keys('esc'); b = keys(('meta_l', 'spc')); v.shot('co_space'); assert 'menu' not in keys(('meta_l', 'p')); has(keys(('meta_l', 'y')), 'menu: calendar'); keys('esc'); has(keys(('meta_l', 'x')), 'keys: echo from my key', '\nfrom my key'); has(keys(('meta_l', 'c')), 'menu: calendar'); keys('esc'); ok('keys: another one, none, for a command, and one more')
t = out('config keys'); has(t, 'Start+J', 'none', 'Start+C, Start+Y', 'Ctrl+E'); v.shot('co_keys'); ok('config keys')
out('echo old > /home/t.txt'); out('edit /home/t.txt'); time.sleep(.5); keys('x', ('ctrl', 's')); time.sleep(.3); assert 'xold' not in out('cat /home/t.txt'); keys('f3', ('ctrl', 'e')); time.sleep(.5); has(out('cat /home/t.txt'), 'xold'); ok('a key in the editor')
write('[theme mine]', 'based on = blue', 'text = #40ff80', '[appearance]', 'theme = mine', 'text size = 24', '[mouse]', 'pointer speed = 15', '[sound]', 'notifications = off'); time.sleep(4.5); t = out('config check'); v.shot('co_theme'); has(out('theme'), 'mine'); has(out('mouse'), '15'); ok('settings and a theme of one\'s own')
keys('f12'); time.sleep(3); t = out(f'cat {P}'); assert 'theme = mine' not in t, t; ok('F12 changes its line: ' + re.search(r'\ntheme = (\w+)', t)[1]); out('theme mine'); time.sleep(3); has(out(f'cat {P}'), 'theme = mine'); ok('and back')
write('[keys]', 'serch = Start+J', 'lock = Start+Foo', '[appearance]', 'theme = nothing', 'text size = 23', '[mose]', 'hello'); t = out('config check'); v.shot('co_bad'); has(t, 'line 2', 'line 3: Start+Foo is not a key', 'line 5: theme can be: amber', 'line 6: text size can be: auto', 'no section [mose]', 'line 8'); ok('what is wrong is said, with its line')
write('[theme mine]', 'text = #40ff80', '[appearance]', 'theme = mine', '[keys]', 'search = Start+J', '[start]', 'run = echo good morning'); time.sleep(4); v.run('reboot'); time.sleep(3); m = len(v.text()); v.wait('READY', 120); time.sleep(6); v.shot('co_start'); t = clean(v.text()[m:]); has(t, '\ngood morning'); assert t.count('\ngood morning') == 1; has(out('theme'), 'mine'); ok('after a restart: the theme, and the command at the start')
has(out('config new'), 'is new'); has(out(f'cat {P}.old'), 'good morning'); time.sleep(1); keys(('meta_l', 'spc')); v.shot('co_new'); keys('esc'); ok('config new'); v.quit(); print('ALL PASSED')
