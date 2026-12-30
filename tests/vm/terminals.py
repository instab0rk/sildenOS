#!/usr/bin/env python3
"""Several terminals, each with a program for Linux of its own (lx.c, term.c): one that waits holds up nobody.    tests/vm/terminals.py    needs linux/system.img"""
from vm import *
from ffdisk import disk, prepare
prepare('none')
v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def ok(s): print('  ok   ' + s, flush=True)
def since(m, s, t=60):
    e = time.time() + t
    while s not in v.text()[m:]:
        assert time.time() < e, (s, v.text()[m:][-1500:]); time.sleep(.2)
def new(): v.key('meta_l', 'ret'); time.sleep(1.5)
v.run('lx bash -c "read -p code? x; echo got-$x"', 'code?', 90); time.sleep(1)
m = len(v.text()); new(); since(m, '$ ', 20); ok('a program waits for a code, another terminal opens')
v.run('echo in $((2))', 'in ', 20); v.run('lx uname -s', 'Linux', 60); ok('and has commands of sildenOS and of Linux'); v.shot('terminals2')
m = len(v.text()); v.key('meta_l', 'left'); time.sleep(1); v.run('1234', 'got-1234', 20); since(m, 'ended with 0'); ok('the first one gets its answer'); v.run('echo back', 'back', 20)
v.run('lx bash -c "for i in $(seq 1 12); do echo tick$i; sleep 1; done"', 'tick', 30)
v.run('lx bash -c "for i in 1 2 3 4 5 6 7 8 9 10 11 12; do echo tack$i; sleep 1; done"', 'tack2', 30)
v.key('meta_l', 'right'); time.sleep(1); m = len(v.text()); v.run('lx bash -c "for i in 1 2 3 4 5; do echo tock$i; sleep 1; done"', 'tock5', 30); t = v.text()[m:]; assert 'tack' in t, t[-800:]; v.shot('terminals_two'); ok('two write at the same time'); since(m, 'tack12', 30); time.sleep(1)
v.run('lx cat; echo after', None); time.sleep(3); v.run('line', 'line\nline', 20); v.key('ctrl', 'd'); v.wait('after', 20); ok('a line with more after the program goes on after it')
v.run('lx sleep 500', None); time.sleep(3); m = len(v.text()); v.key('ctrl', 'c'); since(m, 'ended with 130'); ok('Ctrl+C ends the one with the keys')
v.run('lx sleep 500', None); time.sleep(3); m = len(v.text()); v.key('meta_l', 'q'); since(m, 'ended with its terminal'); v.run('echo here', 'here', 20); ok('a closed terminal takes its program with it')
for i in range(4): new(); v.run(f'lx bash -c "sleep 3; echo many{i}; sleep 4"', None); time.sleep(.5)
m = len(v.text()); since(0, 'many3', 40); v.shot('terminals_many'); [since(0, f'many{i}') for i in range(4)]; ok('four more at once'); time.sleep(6)
new(); v.run('lx bash -c "head -c 3000000 /dev/zero | tr \'\\\\0\' x | fold -w 60 | tail -n 20000; echo all-of-it"', 'all-of-it', 90); ok('much at once')
v.run('lx sleep 500', None); time.sleep(2); new(); v.run('reboot', None); m = len(v.text()); since(m, 'READY', 200); ok('a restart while one runs')
v.quit(); print('ALL PASSED')
