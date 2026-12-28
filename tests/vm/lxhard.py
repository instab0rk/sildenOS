#!/usr/bin/env python3
"""Programs for Linux that behave badly, and tools that do much (src/kernel/lx.c). On the disk that lx.py has left.    tests/vm/lxhard.py"""
import sys; sys.argv.append('again')
from vm import *
from ffdisk import disk, prepare
prepare('none')
D = B/'lx'; D.mkdir(exist_ok=True)
(D/'fuzz.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <sys/resource.h>
static unsigned long s; static unsigned long r(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static char *buf; static long arg(void) { static const long k[] = { 0, 1, -1, 2, 3, 4, 7, 8, 16, 100, 4095, 4096, 4097, 65536, -100, 0x7fffffff, 0x80000000L, -4096, 0x7ffffffff000L, 0xffffff0000000000L, 1L << 62 }; switch (r() % 5) { case 0: return k[r() % 21]; case 1: return (long)buf + r() % 60000; case 2: return (long)buf + (r() % 15) * 4096; case 3: return r() % 64; } return r() >> r() % 64; }
int main(int c, char **v) { int runs = atoi(v[1]), i, k, st, died = 0;
    for (i = 0; i < runs; i++) { int p = fork(); if (!p) { s = 88172645463325252UL + i * 7919 + atoi(v[2]); buf = mmap(0, 65536, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (k = 0; k < 60; k++) r(); for (k = 0; k < 65536; k++) buf[k] = r(); strcpy(buf, "/tmp/x"); strcpy(buf + 4096, "/proc/self/maps"); strcpy(buf + 8192, "/usr/bin"); strcpy(buf + 12288, "/tmp/../dev/zero");
            for (k = 0; k < 400; k++) { int n = r() % 460; if (n == 60 || n == 231 || n == 57 || n == 58 || n == 56 || n == 34 || n == 130 || n == 35 || n == 230 || n == 62 || n == 200 || n == 234 || n == 61 || n == 247 || n == 7 || n == 23 || n == 270 || n == 271 || n == 202 || n == 128) continue; if (n < 2) continue; if (n == 13 || n == 14) continue; alarm(1); syscall(n, arg(), arg(), arg(), arg(), arg(), arg()); } _exit(0); }
        waitpid(p, &st, 0); if (st) died++; }
    printf("fuzz done, %d of %d died\n", died, runs); return 0; }
''')
(D/'stay.c').write_text(r'''
#include <signal.h>
#include <stdio.h>
int main(void) { int i; for (i = 1; i < 65; i++) signal(i, SIG_IGN); puts("stubborn"); for (;;); }
''')
for n in ('fuzz', 'stay'): subprocess.run(['gcc', '-O1', '-w', '-static', '-o', str(D/n), str(D/(n + '.c'))], check=True); subprocess.run(['mcopy', '-o', '-i', disk(), str(D/n), '::/home/'], check=True)
for i in range(6):                                                        # program files with damage
    b = bytearray((D/'stay').read_bytes()); import random; q = random.Random(i)
    for _ in range(12): b[q.randrange(4, 0x40 + 56 * 10)] = q.randrange(256)
    (D/'bad').write_bytes(b[:len(b) if i % 2 else 70000 * i + 3000]); subprocess.run(['mcopy', '-o', '-i', disk(), str(D/'bad'), f'::/home/bad{i}'], check=True)
v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def clean(): x = v.text(); assert 'EXCEPTION' not in x and 'CRASH' not in x and 'has crashed' not in x and 'not given back' not in x, x[-2500:]
def check(cmd, *want, t=90):
    a = time.time(); v.run(cmd, want[0], t)
    for w in want[1:]: v.wait(w, t)
    v.wait('$ ', 60); clean(); print(f'  ok   {cmd[:100]}  {time.time() - a:.1f} s', flush=True)
check("lx bash -c 'cd /home; rm -rf t; mkdir -p t/a; seq 5000 > t/n; sort -rn t/n | head -1; cp t/n t/a/m; mv t/a/m t/a/k; sed -i s/^4/x/ t/a/k; grep -c x t/a/k; wc -l < t/a/k; rm -r t/a; ls t'", '\n5000', '1111', '\n5000', '\nn')
check('cat /home/t/n', '4999', '5000')
check("lx bash -c 'tar cf - /usr/share/zoneinfo 2>/dev/null | gzip | gzip -d | tar tf - | wc -l; echo end'", 'end', t=100)
check("lx bash -c 'timeout 1 sleep 50; echo t$?; sleep 60 & kill $!; wait $!; echo k$?; cat < <(echo sub); [ -t 1 ] && echo tty; date +%Y; id -un'", 't124', 'k143', 'sub', 'tty', '20', 'silden')
check("lx bash -c 'echo a > /usr/x; cat /system/user.cfg; ls /; echo z > /tmp/q; cat /tmp/q'", 'ead-only', 'No such file', 'proc', '\nz')
for i in (1, 5000, 900000): check(f'run /home/fuzz 60 {i}', 'fuzz done', t=150)
for i in range(6): v.run(f'run /home/bad{i}'); time.sleep(1.2); [v.key('ctrl', 'c') for _ in range(5)]; v.wait('$ ', 30); clean()
print('  ok   damaged program files', flush=True)
v.run('run /home/stay', 'stubborn', 30); v.key('ctrl', 'c'); time.sleep(.5); [v.key('ctrl', 'c') for _ in range(4)]; v.wait('$ ', 30); print('  ok   five times Ctrl+C ends anything', flush=True)
check('ls /home', 'fuzz'); v.shot('lxhard'); v.quit(); print('ALL PASSED')
