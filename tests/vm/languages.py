#!/usr/bin/env python3
"""Python, JavaScript, Lua and C programs: run, errors, line by line, Ctrl+C, built-in ones, programs in folders.   tests/vm/languages.py"""
import re
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def out(line, t=90): m = len(v.text()); v.run(line, '$ ', t); time.sleep(.3); return re.sub('\x01.', '', v.text()[m:])
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); subprocess.run(['cp', str(B/'sildenOS.iso'), str(B/'usb.img')], check=True)
off = int(re.search(r'First sector: (\d+)', subprocess.run(['sgdisk', '-i', '2', str(B/'usb.img')], capture_output=True, text=True).stdout)[1]) * 512
subprocess.run(['rm', '-rf', str(B/'lang')]); subprocess.run(['cp', '-r', str(ROOT/'tests/vm/lang_files'), str(B/'lang')], check=True); subprocess.run(['mcopy', '-o', '-s', '-i', f'{B}/usb.img@@{off}', str(B/'lang'), '::/home/'], check=True)
v = VM('usb', '--full'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); out('cd /home/lang')
for f, name in (('t.py', 'python'), ('t.js', 'javascript'), ('t.lua', 'lua')):
    t = out(f'run {f} one "two words"', 200); assert re.search(name + r' did\s+\d+', t) and 'BAD' not in t, t; ok(f'{name}: ' + re.search(r'did\s+(\d+)', t)[1] + ' things')
    t = out(f'run bad{f[1:]}'); assert 'before' in t and re.search(r'bad\.\w+(", line |:)\d', t), t; v.shot('lang_bad'); ok('an error, and where: ' + [l for l in t.splitlines() if 'rror' in l or 'attempt' in l or 'annot' in l][0].strip())
    v.run('fix'); time.sleep(1.5); v.shot(f'lang_fix_{name}'); v.key('f1'); time.sleep(.5)
def repl(cmd, p, *lines):
    v.run(cmd, p, 60); r = []
    for l in lines: m = len(v.text()); v.type(l + '\n'); time.sleep(1); r.append(re.sub('\x01.', '', v.text()[m:]))
    m = len(v.text()); v.type('\n'); v.wait('$ '); return r
r = repl('python', '>>> ', 'x = 6 * 7', 'x', 'for i in range(2):', '    print("n", i)', '', '1/0', 'import silden; silden.version()'); assert '42' in r[1] and 'n 1' in r[4] and 'ZeroDivisionError' in r[5] and '1.' in r[6], r; ok('python, line by line')
r = repl('javascript', 'js> ', 'let x = {a: [1, 2]}', 'x', 'function f() {', 'return 7 }', 'f()', 'nope', 'silden.size().length'); assert 'a: [1, 2]' in r[1] and '7' in r[4] and 'ReferenceError' in r[5] and '2' in r[6], r; ok('javascript, line by line')
r = repl('lua', 'lua> ', 'x = 6 * 7', 'x', 'for i = 1, 2 do', 'print("n", i) end', 'x.y.z = 1'); assert '42' in r[1] and re.search(r'n\s+2', r[3]) and 'attempt' in r[4], r; ok('lua, line by line')
for l, src in (('py', 'while True: pass'), ('js', 'for (;;);'), ('lua', 'while true do end')):
    out(f"echo '{src}' > loop.{l}"); v.run(f'run loop.{l}'); time.sleep(3); v.key('ctrl', 'c'); v.wait('$ ', 30); assert 'still' in out('echo still')
    v.run(f'run loop.{l}'); time.sleep(1); v.key('ctrl', 'c'); v.wait('$ ', 30)
assert 'python did' in out('run t.py one "two words"', 200); ok('Ctrl+C ends one that never does, twice')
for n in ('snake', 'life', 'stars'):
    m = len(v.text()); v.run(n); time.sleep(2.5 if n == 'snake' else 5); v.shot(f'lang_{n}'); v.key('esc'); v.wait('$ ', 30); t = v.text()[m:]; assert 'rror' not in t and 'warning' not in t and 'unknown' not in t, t
ok('snake (Python), life (JavaScript), stars (Lua)')
for l in ('python', 'javascript', 'lua', 'c'):
    t = out(f'programs new try_{l} {l}'); assert 'Made' in t, t; m = len(v.text()); v.run(f'try_{l}', 'your name?', 60); time.sleep(.3); v.type('Ada\n'); v.wait('$ ', 60); t = v.text()[m:]; assert re.search(r'Hello Ada, from (Python|JavaScript|Lua|C)\b', t) and re.search(r'processor is at\s+\d+', t) and 'warning' not in t, t
t = out('programs'); assert all(f'try_{l}' in t for l in ('python', 'javascript', 'lua', 'c')) and t.count('what it does') == 4 and 'snake.py' in t, t; ok('programs new in four languages, started by name')
out(f"echo 'import silden; silden.text(1)' > x.py"); t = out('run x.py'); assert 'something is missing' in t, t; out(f"echo 'def f(:' > x.py"); t = out('run x.py'); assert 'SyntaxError' in t and 'line 1' in t, t
out(f"echo 'let a = ;' > x.js"); t = out('run x.js'); assert 'SyntaxError' in t and 'x.js:1' in t, t; out(f"echo 'x = = 1' > x.lua"); t = out('run x.lua'); assert 'x.lua:1:' in t, t; ok('errors before a program starts')
v.run('edit /home/programs/built-in/mine.py'); time.sleep(1.5); v.type('# my own\nimport sys\nprint("MINE", len(sys.argv))\n'); v.key('ctrl', 'r'); time.sleep(1.5); v.shot('lang_ctrl_r'); assert 'MINE 1' in v.text()[-400:]; v.key('f3'); time.sleep(.5); v.key('ctrl', 's'); time.sleep(1); v.shot('lang_saved'); v.key('f1'); t = out('mine a b'); assert 'MINE 3' in t, t; assert 'my own' in out('help mine'); ok('Ctrl+R in the editor; a command of one\'s own at once')
t = out('languages'); assert 'JavaScript' in t; t = out('languages functions'); assert 'canvas(w, h)' in t; v.shot('lang_functions'); ok('languages')
v.run('edit t.lua'); time.sleep(1.5); v.shot('lang_lua'); v.key('f6'); time.sleep(4); v.shot('lang_tab'); v.key('f1'); t = out('sysinfo'); v.quit(); print('ALL PASSED')
