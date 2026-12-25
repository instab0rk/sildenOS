#!/usr/bin/env python3
"""The small programs in /home/programs/built-in: commands from the start, changed while the system runs, and a bad one harms nobody.   tests/vm/builtin.py"""
from vm import *
def ok(s): print('  ok  ', s, flush=True)
def out(line, t=60): m = len(v.text()); v.run(line, '$ ', t); time.sleep(.3); return v.text()[m:]
def start(): v = VM('usb', '--full'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); return v
D = '/home/programs/built-in/'
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL); v = start()
t = out('help').split('LIVE PROGRAMS')[1]; assert all(w in t for w in ('matrix', 'clock', 'plasma', 'hello')), t; assert 'alling characters' in out('help matrix'); ok('in the list of commands before they are used')
t = out('programs'); assert 'NETWORK_TOOL' in t and 'matrix.wren' in t and 'plasma.c' in t, t; v.key('f6'); time.sleep(4); v.shot('bi_tab'); v.key('f1'); ok('"programs" lists them')
assert 'running inside' in out('hello') and 'running inside' in out('hello'); out('hello > /home/h.txt'); assert 'running inside' in out('cat /home/h.txt'); ok('hello: the first time, again, and into a file')
for n in ('matrix', 'clock', 'plasma'):
    for i in (1, 2): m = len(v.text()); v.run(n); time.sleep(5); v.shot(f'bi_{n}'); v.key('spc'); v.wait('$ '); t = v.text()[m:]; assert 'unknown' not in t and 'annot' not in t and 'rror' not in t, t
ok('matrix, clock and plasma (C), twice each')
v.run(f'edit {D}hello.wren', '$ '); time.sleep(.8)
for _ in range(4): v.key('down')
v.key('end'); v.type('\n  Term.print("CHANGED")'); v.key('ctrl', 's'); time.sleep(2); v.shot('bi_edit'); v.key('f1'); assert 'CHANGED' in out('hello'); assert 'matches' in out('diff'); ok('saved in the editor: changed at once, and /src has nothing to do with it')
out(f"echo 'void init(void) {{ for (;;); }}' > {D}hang.c"); out(f"echo 'nonsense(' > {D}bad.wren"); out(f"echo 'int main(int c, char **v) {{ printf(\"MINE %d\", c); return 0; }}' > {D}mine.c"); out(f'rm {D}clock.wren'); assert 'no longer in' in out('clock'); ok('a removed one says so')
v.run('reboot'); v.wait('READY', 200); v.wait('$ '); v.run('keymap us', '$ '); assert 'MINE 3' in out('mine a b') and 'unknown command' in out('clock') and 'CHANGED' in out('hello'); ok('an endless one does not stop the start; new files are commands')
assert 'bad.wren' in out('bad'); v.run('hang'); time.sleep(3); v.key('ctrl', 'c'); v.wait('$ ', 30); assert 'still here' in out('echo still here'); ok('an error is shown, Ctrl+C stops the endless one'); v.quit(); print('ALL PASSED')
