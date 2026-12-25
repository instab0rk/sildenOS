/* The only program in the small Linux of "linux test": says what it finds, measures, and switches off. gcc -O2 -static -pthread */
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/io.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static volatile double sink;
static void *work(void *a) { long i, n = 60000000; double x = (long)a; if (a) { cpu_set_t s; CPU_ZERO(&s); CPU_SET((long)a - 1, &s); sched_setaffinity(0, sizeof s, &s); } for (i = 0; i < n; i++) x = x * 1.0000001 + .5; sink = x; return 0; }
static void line(const char *f, const char *k) { FILE *p = fopen(f, "r"); char b[300]; size_t n = strlen(k); if (!p) return; while (fgets(b, sizeof b, p)) if (!strncmp(b, k, n)) { char *c = strchr(b, ':'); printf("  %-12s%s", k, c ? c + 2 : b); break; } fclose(p); }
static void end(int n) { fflush(stdout); usleep(100000); ioperm(0x5D0, 1, 1); outb(n, 0x5D0); for (;;) pause(); }
int main(void) {
    struct utsname u; int i, n, bad = 0; double t, one, all, worst = 0, sum = 0; pthread_t th[64]; time_t w; int p[2], q[2]; char c = 1; char *m; size_t sz = 256u << 20;
    mount("proc", "/proc", "proc", 0, 0); mount("sysfs", "/sys", "sysfs", 0, 0); mount("devtmpfs", "/dev", "devtmpfs", 0, 0); i = open("/dev/console", O_RDWR); if (i >= 0) { dup2(i, 0); dup2(i, 1); dup2(i, 2); } setvbuf(stdout, 0, _IOLBF, 0);
    uname(&u); n = sysconf(_SC_NPROCESSORS_ONLN); w = time(0); printf("\nHello from %s %s\n", u.sysname, u.release); line("/proc/cpuinfo", "model name"); printf("  %-12s%d\n", "cores", n); line("/proc/meminfo", "MemTotal"); printf("  %-12s%s", "time (UTC)", asctime(gmtime(&w)));
    t = now(); work(0); one = now() - t; t = now(); for (i = 0; i < n; i++) pthread_create(&th[i], 0, work, (void *)(long)(i + 1)); for (i = 0; i < n; i++) pthread_join(th[i], 0); all = now() - t; printf("  %-12s%.0f ms on one core, %.1f times as much on all\n", "arithmetic", one * 1e3, n * one / all);
    for (i = 0; i < 200; i++) { double a = now(), d; struct timespec s = { 0, 1000000 }; nanosleep(&s, 0); d = now() - a - .001; if (d < 0) bad = 1; if (d > worst) worst = d; sum += d; } printf("  %-12s1 ms sleeps are %.3f ms late, at most %.2f ms\n", "timer", sum / 200 * 1e3, worst * 1e3);
    pipe(p); pipe(q); if (!fork()) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(n > 1, &s); sched_setaffinity(0, sizeof s, &s); while (read(p[0], &c, 1) == 1) write(q[1], &c, 1); _exit(0); } t = now(); for (i = 0; i < 5000; i++) { write(p[1], &c, 1); read(q[0], &c, 1); } printf("  %-12s%.1f us for a question and answer between two programs\n", "switching", (now() - t) / 5000 * 1e6); 
    t = now(); m = mmap(0, sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (m != MAP_FAILED) { for (i = 0; i < (int)(sz >> 12); i++) *(int *)(m + ((size_t)i << 12)) = i * 7; printf("  %-12s%.0f ms for 256 MB", "memory", (now() - t) * 1e3); for (i = 0; i < (int)(sz >> 12); i++) if (*(int *)(m + ((size_t)i << 12)) != i * 7) bad = 1; printf("%s\n", bad ? ", DAMAGED" : ", all correct"); munmap(m, sz); }
    { double a = now(); volatile float f[1024]; for (i = 0; i < 1024; i++) f[i] = i; while (now() - a < 1.5) { for (i = 1; i < 1024; i++) f[i] = f[i] * 1.5f / 1.5f; } for (i = 1; i < 1024; i++) if (f[i] < i * .999f || f[i] > i * 1.001f) bad = 1; printf("  %-12s%s\n", "long sums", bad ? "WRONG" : "correct while the rest goes on"); }
    end(bad ? 1 : 42); return 0;
}
