#!/usr/bin/env python3
"""Programs made for Linux, run without Linux (src/kernel/box.c, lx.c): a static one from /home, and those of the image.
   Needs linux/system.img and gcc.    tests/vm/lx.py    tests/vm/lx.py again    then on the disk from last time"""
import re
from vm import *
from ffdisk import disk, prepare
prepare('none')
D = B/'lx'; D.mkdir(exist_ok=True)
(D/'hello.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <setjmp.h>
#include <math.h>
static volatile int hits; static jmp_buf jb; static void on(int s) { hits++; if (s == SIGSEGV) siglongjmp(jb, 1); }
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static int sum; static void *work(void *a) { for (int i = 0; i < 1000; i++) { pthread_mutex_lock(&m); sum++; pthread_mutex_unlock(&m); } return a; }
int main(int c, char **v) {
    char b[100]; int p[2], st, i; pthread_t t[4]; void *r; double x = 2;
    printf("hello from %s, %d arguments, root %.6f\n", v[0], c, sqrt(x));
    signal(SIGUSR1, on); raise(SIGUSR1); printf("signal %d\n", hits); signal(SIGSEGV, on); if (!sigsetjmp(jb, 1)) *(volatile int *)16 = 1; printf("caught %d\n", hits);
    for (i = 0; i < 4; i++) pthread_create(&t[i], 0, work, (void *)(long)i); for (i = 0; i < 4; i++) pthread_join(t[i], &r); printf("threads %d\n", sum);
    pipe(p); if (!fork()) { close(p[0]); hits = 77; write(p[1], "from the child", 15); _exit(7); } close(p[1]); read(p[0], b, 100); wait(&st); printf("%s, %d, %d\n", b, WEXITSTATUS(st), hits);
    { char *q = mmap(0, 1 << 20, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0); if (!fork()) { strcpy(q + 500000, "shared"); _exit(0); } wait(0); printf("memory %s\n", q + 500000); }
    { FILE *f = fopen("/home/made.txt", "w"); fprintf(f, "written by a program\n"); fclose(f); f = fopen("/system/user.cfg", "r"); printf("outside: %s\n", f ? "VISIBLE" : "not visible"); }
    signal(SIGSEGV, SIG_DFL);      /* what must not be possible */
    { int k; for (k = 0; k < 4; k++) { if (!(st = fork())) { if (k == 0) *(volatile char *)0xFFFFFF0000010000UL = 1; if (k == 1) asm("cli"); if (k == 2) asm("mov %cr3,%rax"); if (k == 3) printf("%d", *(volatile char *)0x100000); _exit(0); } wait(&st); printf("forbidden %d: signal %d\n", k, WTERMSIG(st)); } }
    printf("end of the program\n"); return 42;
}
''')
subprocess.run(['gcc', '-O1', '-w', '-static', '-pthread', '-o', str(D/'hello'), str(D/'hello.c'), '-lm'], check=True); subprocess.run(['gcc', '-O1', '-w', '-pthread', '-o', str(D/'hellod'), str(D/'hello.c'), '-lm'], check=True)
subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/home'], capture_output=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/system/linux'], capture_output=True)
subprocess.run(['mcopy', '-o', '-i', disk(), str(D/'hello'), str(D/'hellod'), '::/home/'], check=True)
v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def check(cmd, *want, t=90):
    a = time.time(); m = len(v.text()); v.run(cmd, want[-1], t); v.wait('$ ', 60)
    x = re.sub(r'programs: \w+ \(\d+\): exception[^\n]*\n', '', v.text()[m:]); at = 0      # the log shares the line to here, and may come in the middle of a word
    for w in want: assert w in x[at:], (w, x[-2500:]); at = x.index(w, at) + len(w)
    print(f'  ok   {cmd}  {time.time() - a:.1f} s', flush=True)
every = ('root 1.414214', 'signal 1', 'caught 2', 'threads 4000', 'from the child, 7, 2', 'memory shared', 'outside: not visible', 'forbidden 0: signal 11', 'forbidden 1: signal 11', 'forbidden 2: signal 11', 'forbidden 3: signal 11', 'end of the program')
check('run /home/hello a b', 'hello from', *every)
check('cat /home/made.txt', 'written by a program')
check('run /home/hellod', 'hello from', *every)
check('lx ls -la /home', 'made.txt')
check("lx bash -c 'for i in 1 2 3; do echo n$i; done | sort -r | tr n N; ls /usr/bin | wc -l'", 'N3', 'N2', 'N1')
v.run('lx', '$ ', 90); v.shot('lx_shell'); v.run('echo $((6*7)) > /home/x.txt; cat /home/x.txt', '\n42', 30); v.run('sleep 100', None); time.sleep(2); v.key('ctrl', 'c'); v.run('echo still $?', 'still 130', 30); v.run('exit', '$ ', 30); print('  ok   its shell', flush=True)
check('cores', 'thread'); check('lx sha256sum /usr/bin/bash', 'bash')
v.shot('lx'); v.quit(); print('ALL PASSED')
