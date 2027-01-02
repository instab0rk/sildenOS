/* Locks with priority inheritance, as NVIDIA's library for Vulkan makes them (src/kernel/lx.c, pi_futex): only one thread at a time, waiting with a time limit, signals meanwhile, a condition, a thread that ends with the lock.   gcc -O1 -pthread pi.c && ./a.out */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static int bad, total; static void is(const char *w, long a, long b) { total++; if (a != b) bad++; printf("  %-5s %s: %ld, wanted %ld\n", a == b ? "ok" : "FAIL", w, a, b); }
static long fx(volatile int *a, int op, void *t) { long r = syscall(SYS_futex, a, op | 128, 0, t, 0, 0); return r < 0 ? -errno : r; }
static pthread_mutex_t m; static pthread_cond_t cv; static volatile int in, stop, turn; static long n, two, err, sigs; static volatile int word;
static void hup(int s) { __atomic_add_fetch(&sigs, 1, 5); }
static void *work(void *x) { int k = 0; while (!stop) { if (pthread_mutex_lock(&m)) { __atomic_add_fetch(&err, 1, 5); continue; } if (in++) two++; n++; if (!(++k % 64)) sched_yield(); if (!(k % 1024)) usleep(50); if (--in) two++; if (pthread_mutex_unlock(&m)) __atomic_add_fetch(&err, 1, 5); } return 0; }
static void *ping(void *x) { int i; pthread_mutex_lock(&m); for (i = 0; i < 2000; i++) { while (turn != (int)(size_t)x) pthread_cond_wait(&cv, &m); turn ^= 1; pthread_cond_broadcast(&cv); } pthread_mutex_unlock(&m); return 0; }
static void *dies(void *x) { word = syscall(SYS_gettid); usleep(100000); syscall(SYS_exit, 0); return 0; }
static void *waits(void *x) { return (void *)fx(&word, 6, 0); }
static void make(pthread_mutex_t *q, int type, int shared) { pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, type); pthread_mutexattr_setpshared(&a, shared); is("the protocol", pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT), 0); is("a lock is made", pthread_mutex_init(q, &a), 0); }
static void in_time(struct timespec *t, int c, int ms) { clock_gettime(c, t); t->tv_nsec += ms * 1000000L; if (t->tv_nsec > 999999999) t->tv_nsec -= 1000000000, t->tv_sec++; }
int main(void) {
    pthread_t t[12]; int i, k; struct timespec z, a, b; void *v; struct sigaction s = { 0 }; s.sa_handler = hup; sigaction(SIGUSR1, &s, 0);
    for (k = 0; k < 2; k++) { make(&m, k ? PTHREAD_MUTEX_RECURSIVE : PTHREAD_MUTEX_NORMAL, 0); n = two = err = sigs = stop = 0; for (i = 0; i < 12; i++) pthread_create(&t[i], 0, work, 0); for (i = 0; i < 1500; i++) { usleep(1000); if (k) pthread_kill(t[i % 12], SIGUSR1); } stop = 1; for (i = 0; i < 12; i++) pthread_join(t[i], 0); printf("  %ld times, %ld signals\n", n, sigs); is("two at once", two, 0); is("errors", err, 0); is("much was done", n > 10000, 1); }
    pthread_mutex_lock(&m); pthread_cond_init(&cv, 0); pthread_mutex_unlock(&m); pthread_create(&t[0], 0, ping, (void *)0); pthread_create(&t[1], 0, ping, (void *)1); pthread_join(t[0], 0); pthread_join(t[1], 0); is("a condition, back and forth", turn, 0);
    word = 0; is("let go of what is nobody's", fx(&word, 7, 0), -EPERM); is("take it", fx(&word, 6, 0), 0); is("  it has my number", word, syscall(SYS_gettid)); is("once more", fx(&word, 6, 0), -EDEADLK); is("let go", fx(&word, 7, 0), 0); is("  nobody's", word, 0);
    word = 0x3FFFFFF0; is("of one who is not there", fx(&word, 6, 0), -ESRCH); is("only try", fx(&word, 8, 0), -EAGAIN);
    word = 0; pthread_create(&t[0], 0, dies, 0); while (!word) usleep(100); is("only try, somebody has it", fx(&word, 8, 0), -EAGAIN);
    in_time(&z, CLOCK_REALTIME, 30); clock_gettime(CLOCK_MONOTONIC, &a); is("30 ms", fx(&word, 6, &z), -ETIMEDOUT); clock_gettime(CLOCK_MONOTONIC, &b); i = (b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000; is("  it was so long", i >= 28 && i < 200, 1);
    in_time(&z, CLOCK_MONOTONIC, 20); is("20 ms, by the other clock", fx(&word, 13, &z), -ETIMEDOUT);
    pthread_create(&t[1], 0, waits, 0); pthread_join(t[1], &v); is("its holder ends: the next one has it", (long)v, 0); is("  and is told", word >> 30 & 1, 1); pthread_join(t[0], 0);
    { pthread_mutex_t *q = mmap(0, 4096, 3, MAP_SHARED | MAP_ANONYMOUS, -1, 0); long *c = (long *)(q + 1); make(q, PTHREAD_MUTEX_NORMAL, PTHREAD_PROCESS_SHARED); for (i = 0; i < 4; i++) if (!fork()) { int j; for (j = 0; j < 20000; j++) { pthread_mutex_lock(q); { long x = *c; if (!(j % 100)) sched_yield(); *c = x + 1; } pthread_mutex_unlock(q); } _exit(0); } while (wait(0) > 0); is("between four processes", *c, 80000); }
    printf("%d of %d right\n", total - bad, total); return bad != 0;
}
