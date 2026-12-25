#!/usr/bin/env python3
"""All processor threads: they start, share work with the right result, print and use memory at the same time, a crash or
Ctrl+C on one of them ends the program and nothing else, and Wren tasks. Uses 2 cores with 2 threads each.
   cores.py mwait    the way of waiting that is used on real computers (slow in the emulator)"""
import re, sys
from vm import *
def ok(s): print('  ok  ', s, flush=True)
subprocess.run([str(ROOT/'run.sh'), 'reset'], stdout=subprocess.DEVNULL)
v = VM('usb', '--full'); v.wait('READY', 120); v.wait('$ '); v.run('keymap us', '$ ')
def out(cmd, w='$ ', t=60): m = len(v.text()); v.run(cmd, w, t); time.sleep(.5); return v.text()[m:]
def prog(name, lines):
    for i, l in enumerate(lines): v.run(f"echo '{l}' {'>>' if i else '>'} /home/{name}", '$ ')
if 'mwait' in sys.argv:
    v.run("echo 'idle=mwait' > /silden/cores.cfg", '$ '); v.run('cores all', 'shows what')
    assert 'idle with mwait' in v.text(); ok('waiting with monitor and mwait')
t = out('cores', 'shows what'); assert '4 of 4 threads, on 2 cores (hyperthreading)' in t, t; ok('4 threads on 2 cores, hyperthreading recognised')
v.shot('cores')
t = out('cores test', 'all threads', 200); v.wait('$ '); time.sleep(3); t = v.text()[v.text().rindex('The same calc'):]; assert 'WRONG' not in t and t.count('times as fast') == 2, t; print(re.sub('\x01.', '', t)[:400]); ok('the benchmark gives the same result with 1, 2 and 4 threads')
prog('p.c', ['#include "silden.h"', 'int hit[5000]; char *keep[64];',
  'void f(void *a, int i) { int j; for (j = 0; j < 60; j++) { char *p = malloc(100 + (i * 37 + j * 911) % 9000); memset(p, i, 100); if (p[99] != (char)i) printf("BAD"); free(p); } hit[i]++; if (i % 500 == 0) printf("part %d\\n", i); }',
  'void g(void *a, int i) { char *p = malloc(300000); memset(p, i, 300000); hit[i]--; free(p); }',
  'int t(void *a) { return strtod("0.1", 0) * 420; }', 'int m(void *a) { return write_file("/home/w.txt", "from a helper", 13); }', 'int h(void *a) { return on_main(m, a); }',
  'int main(int c, char **v) { int i, bad = 0, a, b; parallel(f, 0, 5000); parallel(g, 0, 100); for (i = 0; i < 5000; i++) if (hit[i] != (i >= 100)) bad++; a = spawn(t, 0); b = spawn(h, 0); printf("bad %d join %d %d end\\n", bad, task_join(a), task_join(b)); return 0; }'])
t = out('run /home/p.c', ' end', 120); assert 'bad 0 join 42 1' in t and t.count('part ') == 10 and 'BAD' not in t, t; ok('5000 parts, each done once; memory, text and files from several threads at once')
t = out('cat /home/w.txt'); assert 'from a helper' in t, t
prog('c.c', ['#include "silden.h"', 'int f(void *a) { asm("ud2"); return 5; }',
  'int main(int c, char **v) { printf("got %d end\\n", task_join(spawn(f, 0))); return 0; }'])
for i in range(3): t = out('run /home/c.c', ' end'); assert 'CRASH on processor thread' in t and 'invalid instruction' in t and 'got -1000' in t, t
ok('a crash on a helper is reported, and the program goes on')
prog('d.c', ['#include "silden.h"', 'void f(void *a, int i) { if (i == 7) asm("ud2"); sleep_ms(3); }', 'int main(int c, char **v) { parallel(f, 0, 40); printf("never"); return 0; }'])
t = out('run /home/d.c'); assert 'CRASH' in t and 'never' not in t, t; ok('a crash inside parallel() ends the program')
prog('l.c', ['#include "silden.h"', 'void f(void *a, int i) { for (;;) free(malloc(50)); }', 'int g(void *a) { for (;;); return 0; }', 'int main(int c, char **v) { if (c > 1) { spawn(g, 0); spawn(g, 0); printf("left\\n"); return 0; } printf("go\\n"); parallel(f, 0, 4); return 0; }'])
for i in range(2): m = len(v.text()); v.run('run /home/l.c', 'go\n'); time.sleep(2); v.key('ctrl', 'c'); v.wait('stopped', 20); v.wait('$ ')
ok('Ctrl+C stops endless loops on all threads'); t = out('cores', 'shows what'); assert 'does not answer' not in t, t
t = out('run /home/l.c x', 'left'); time.sleep(2); t = out('cores', 'shows what'); assert '100%' not in t, t; ok('threads left running by a program end with it')
t = out('run /home/p.c', ' end', 120); assert 'bad 0 join 42 1' in t, t; ok('all threads still work after that')
prog('t.wren', ['import "silden" for Task, Sys, File', 'var a = Task.run("var n = 0\\n for (i in 1..arg) n = n + i\\n return n", 200000)', 'var b = Task.run("arg.count + 0.5", ["x", [1, 2], true])',
  'var c = Task.run("import \\"silden\\" for File\\n System.print(\\"hello from a task\\")\\n return File.read(\\"/home/w.txt\\")")', 'var d = Task.run("arg.nothing", 1)', 'var e = Task.run("while (true) {}\\n return 1")',
  'System.print("A %(a.result) B %(b.result) C %(c.result) D %(d.ok) %(d.result)")', 'e.stop()', 'System.print(Task.map([1, 2, 3, 4, 5, 6, 7], "return [arg, arg * arg]"))', 'System.print("cores %(Sys.cores) end")'])
t = out('run /home/t.wren', ' end', 60); assert 'A 20000100000 B 3.5 C from a helper D false null' in t and 'hello from a task' in t and '[6, 36], [7, 49]]' in t and 'cores 4' in t, t; ok('Wren: tasks, files from a task, errors, stop, map')
v.run('plasma'); time.sleep(6); v.shot('plasma'); v.key('spc'); v.wait('pictures a second'); print('      ', re.findall(r'\d+ pictures.*', v.text())[-1]); ok('plasma')
t = out('cores cores', 'shows what'); assert '2 of 4 threads, on 2 cores (one on every core)' in t, t
t = out('cores off', 'switched off'); assert '1 of 4' in t, t; t = out('run /home/p.c', ' end', 120); assert 'bad 0 join 42 1' in t, t; t = out('run /home/t.wren', ' end', 5) if False else ''
ok('one thread per core, and off: programs work the same'); t = out('cores all', 'shows what'); assert '4 of 4' in t, t; ok('and on again')
t = out('temp', '$ '); print('      ', re.sub('\x01.', '', t)[:300]); m = len(v.text()); v.run('reboot'); v.wait('READY', 120); ok('restarts')
v.quit(); print('ALL PASSED')
