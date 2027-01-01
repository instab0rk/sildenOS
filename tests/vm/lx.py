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
#include <time.h>
#include <errno.h>
#include <poll.h>
#include <semaphore.h>
#include <sys/timerfd.h>
static volatile int hits; static jmp_buf jb; static void on(int s) { hits++; if (s == SIGSEGV) siglongjmp(jb, 1); }
/* a timer, forty times, while others are busy: whoever waits for it must not be forgotten */
static volatile int stop_; static void *noise(void *a) { int p[2]; char b; pipe(p); while (!stop_) { write(p[1], "x", 1); read(p[0], &b, 1); usleep(50); } return a; }
static void timers(void) { pthread_t t[3]; int i, f = timerfd_create(1, 0); unsigned long long n; for (i = 0; i < 3; i++) pthread_create(&t[i], 0, noise, 0); for (i = 0; i < 40; i++) { struct itimerspec it = { 0 }; struct pollfd p = { f, POLLIN }; it.it_value.tv_nsec = 5000000 + i * 1000; timerfd_settime(f, 0, &it, 0); if (i & 1) poll(&p, 1, -1); read(f, &n, 8); } stop_ = 1; for (i = 0; i < 3; i++) pthread_join(t[i], 0); printf("timers: %d\n", i + 37); }
/* every way to wait for 60 ms: none may come back too early, or much too late */
static double at(int c) { struct timespec t; clock_gettime(c, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; } static struct timespec in60(int c) { struct timespec t; clock_gettime(c, &t); if ((t.tv_nsec += 60000000) >= 1000000000) t.tv_nsec -= 1000000000, t.tv_sec++; return t; }
static void waits(void) { int k, bad = 0; for (k = 0; k < 9; k++) { double a = at(1), d; struct timespec t = { 0, 60000000 }; pthread_mutex_t q = PTHREAD_MUTEX_INITIALIZER; pthread_cond_t c; pthread_condattr_t ca; sem_t s; struct pollfd p; unsigned long long n; struct itimerspec it = { 0 }; sem_init(&s, 0, 0); pthread_condattr_init(&ca);
    if (k == 0) nanosleep(&t, 0); if (k == 1) t = in60(1), clock_nanosleep(1, TIMER_ABSTIME, &t, 0); if (k == 2) t = in60(0), clock_nanosleep(0, TIMER_ABSTIME, &t, 0); if (k == 3 || k == 4) pthread_condattr_setclock(&ca, k == 3), pthread_cond_init(&c, &ca), t = in60(k == 3), pthread_mutex_lock(&q), pthread_cond_timedwait(&c, &q, &t);
    if (k == 5) t = in60(0), sem_timedwait(&s, &t); if (k == 6) poll(0, 0, 60); if (k == 7 || k == 8) { p.fd = timerfd_create(k == 7, 0); it.it_value = in60(k == 7); timerfd_settime(p.fd, TFD_TIMER_ABSTIME, &it, 0); read(p.fd, &n, 8); close(p.fd); }
    d = at(1) - a; if (d < 59 || d > 300) bad++, printf("waiting %d: %.0f ms\n", k, d); } printf("waits: %d wrong\n", bad); }
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static int sum; static void *work(void *a) { for (int i = 0; i < 1000; i++) { pthread_mutex_lock(&m); sum++; pthread_mutex_unlock(&m); } return a; }
static void *poller(void *a) { struct pollfd p = { *(int *)a, POLLIN }; poll(&p, 1, -1); return 0; }
int main(int c, char **v) {
    if (c > 1 && !strcmp(v[1], "cancel")) { int i, n = 0, p[2]; pipe(p); for (i = 0; i < 20; i++) { pthread_t t; void *r = 0; pthread_create(&t, 0, poller, p); usleep(i * 1000); pthread_cancel(t); pthread_join(t, &r); n += r == PTHREAD_CANCELED; } printf("cancelled %d of 20\n", n); return 0; }
    char b[100]; int p[2], st, i; pthread_t t[4]; void *r; double x = 2;
    printf("hello from %s, %d arguments, root %.6f\n", v[0], c, sqrt(x));
    signal(SIGUSR1, on); raise(SIGUSR1); printf("signal %d\n", hits); signal(SIGSEGV, on); if (!sigsetjmp(jb, 1)) *(volatile int *)16 = 1; printf("caught %d\n", hits);
    waits(); timers(); for (i = 0; i < 4; i++) pthread_create(&t[i], 0, work, (void *)(long)i); for (i = 0; i < 4; i++) pthread_join(t[i], &r); printf("threads %d\n", sum);
    pipe(p); if (!fork()) { close(p[0]); hits = 77; write(p[1], "from the child", 15); _exit(7); } close(p[1]); read(p[0], b, 100); wait(&st); printf("%s, %d, %d\n", b, WEXITSTATUS(st), hits);
    { char *q = mmap(0, 1 << 20, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0); if (!fork()) { strcpy(q + 500000, "shared"); _exit(0); } wait(0); printf("memory %s\n", q + 500000); }
    { FILE *f = fopen("/home/made.txt", "w"); fprintf(f, "written by a program\n"); fclose(f); f = fopen("/system/user.cfg", "r"); printf("outside: %s\n", f ? "VISIBLE" : "not visible"); }
    signal(SIGSEGV, SIG_DFL);      /* what must not be possible */
    { int k; for (k = 0; k < 4; k++) { if (!(st = fork())) { if (k == 0) *(volatile char *)0xFFFFFF0000010000UL = 1; if (k == 1) asm("cli"); if (k == 2) asm("mov %cr3,%rax"); if (k == 3) printf("%d", *(volatile char *)0x100000); _exit(0); } wait(&st); printf("forbidden %d: signal %d\n", k, WTERMSIG(st)); } }
    printf("end of the program\n"); return 42;
}
''')
subprocess.run(['gcc', '-O1', '-w', '-static', '-pthread', '-o', str(D/'hello'), str(D/'hello.c'), '-lm'], check=True); subprocess.run(['gcc', '-O1', '-w', '-static', '-o', str(D/'passed'), str(ROOT/'tests/linux/passed.c')], check=True); subprocess.run(['gcc', '-O1', '-w', '-pthread', '-o', str(D/'hellod'), str(D/'hello.c'), '-lm'], check=True)
subprocess.run(['gcc', '-O1', '-w', '-static', '-mno-red-zone', '-pthread', '-o', str(D/'seg32'), str(ROOT/'tests/linux/seg32.c')], check=True)
MORE = 'ipc', 'fifo', 'passed'; [subprocess.run(['gcc', '-O1', '-w', '-static', '-pthread', '-o', str(D/n), str(ROOT/f'tests/linux/{n}.c'), '-lrt'], check=True) for n in MORE]
subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/home'], capture_output=True); subprocess.run(['mmd', '-D', 's', '-i', disk(), '::/system/linux'], capture_output=True)
subprocess.run(['mcopy', '-o', '-i', disk(), str(D/'hello'), str(D/'hellod'), str(D/'seg32'), *[str(D/n) for n in MORE], '::/home/'], check=True)
v = VM('disk', '--mem', '2000'); v.wait('READY', 300); v.wait('$ ', 60); v.run('keymap us', '$ ', 120)
def check(cmd, *want, t=90):
    a = time.time(); m = len(v.text()); v.run(cmd, want[-1], t); v.wait('$ ', 60)
    x = re.sub(r'(programs: \w+ \(\d+\): exception|temperature: |tick: was|disk: \d+ MB in|programs: the image)[^\n]*\n', '', v.text()[m:]); at = 0      # the log shares the line to here, and may come in the middle of a word
    for w in want: assert w in x[at:], (w, x[-2500:]); at = x.index(w, at) + len(w)
    print(f'  ok   {cmd}  {time.time() - a:.1f} s', flush=True)
every = ('root 1.414214', 'signal 1', 'caught 2', 'waits: 0 wrong', 'timers: 40', 'threads 4000', 'from the child, 7, 2', 'memory shared', 'outside: not visible', 'forbidden 0: signal 11', 'forbidden 1: signal 11', 'forbidden 2: signal 11', 'forbidden 3: signal 11', 'ended with 42')
check('run /home/hello a b', 'hello from', *every)
check('cat /home/made.txt', 'written by a program')
check('run /home/hellod', 'hello from', *every)
for i in range(4): check('run /home/hellod', 'hello from', 'waits: 0 wrong', 'timers: 40', 'ended with 42')      # again and again: nothing may be left over from the time before
check('run /home/passed', '28800 of 28800', '2000 of 2000')      # ends of connections: closed in every order, and sent through themselves
check('run /home/hellod cancel', 'cancelled 20 of 20')      # a thread that waits is ended by another one: Firefox does so when it ends
check('run /home/seg32', 'cs 33 ss 2b', '0 wrong, signals in 32-bit code: yes', 'after fork: 0', 'not ours: -22', 'ended ended ended', 'segments done', t=300)      # 32-bit code with segments of its own, as Wine needs it
# as they end on Linux: System V's memory, semaphores and messages, timers, processes and signals as files; pipes with names; connections in connections
check('run /home/ipc', 'signals as a file: 11 1 128 1 128 1', 'named: 1 0', 'ipc done', t=200); check('run /home/fifo /tmp', 'broken off: 4', '3 2 0', t=200); check('run /home/passed', '28800 of 28800', '2000 of 2000', t=300)
check('lx ls -la /home', 'made.txt')
check("lx bash -c 'for i in 1 2 3; do echo n$i; done | sort -r | tr n N; ls /usr/bin | wc -l'", 'N3', 'N2', 'N1')
v.run('lx', '$ ', 90); v.shot('lx_shell'); v.run('echo $((6*7)) > /home/x.txt; cat /home/x.txt', '\n42', 30); v.run('sleep 100', None); time.sleep(2); v.key('ctrl', 'c'); v.run('echo still $?', 'still 130', 30); v.run('exit', '$ ', 30); print('  ok   its shell', flush=True)
check('cores', 'thread'); check('lx sha256sum /usr/bin/bash', 'bash')
# sildenOS' own log, for Claude Code on this PC: this start, and after it was cut off the one before
v.run('echo word-one', '$ '); check('lx ls /proc/sildenos', 'crash', 'last', 'log', 'wifi'); check("lx sh -c 'grep -c box: /proc/sildenos/log; tail -n 1 /proc/sildenos/log | cut -c1-4; wc -c < /proc/sildenos/log; echo end-$?'", 'end-0'); check("lx sh -c 'echo x > /proc/sildenos/log; echo wrote-$?'", 'wrote-'); assert not re.search(r'\nwrote-0', v.text())
no = re.search(r'READY[^\n]*', v.text())[0]; time.sleep(17); m = len(v.text()); v.cmd('system_reset'); time.sleep(3); v.mark = m; v.wait('did not end properly', 300); v.wait('$ ', 60); time.sleep(2)
for w in ('last', 'crash'): check(f"lx sh -c 'grep -c . /proc/sildenos/{w}; grep -q {no.split()[0]} /proc/sildenos/{w}; echo found-$?'", 'found-0')
v.shot('lx'); v.quit(); print('ALL PASSED')
