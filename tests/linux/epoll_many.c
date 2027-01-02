/* How long a question and its answer take through epoll when many other pipes lie idle in it, as in wineserver, which has some for every thread of a game.     gcc -O2 epoll_many.c && ./a.out [ms for each size] */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
int main(int c, char **v) {
    int ms = c > 1 ? atoi(v[1]) : 1000, size[] = { 0, 50, 150, 300, 600 }, k;
    for (k = 0; k < 5; k++) {
        int ep = epoll_create1(0), q[2], a[2], i, n = 0; struct epoll_event e = { .events = EPOLLIN }, o[64]; double t, t0, in = 0; char b = 1; pid_t p;
        for (i = 0; i < size[k]; i++) { int f[2]; if (pipe(f)) { perror("pipe"); return 1; } e.data.fd = f[0]; epoll_ctl(ep, EPOLL_CTL_ADD, f[0], &e); }
        if (pipe(q) || pipe(a)) { perror("pipe"); return 1; } e.data.fd = q[0]; epoll_ctl(ep, EPOLL_CTL_ADD, q[0], &e);
        if (!(p = fork())) { close(q[0]); while (write(q[1], &b, 1) == 1 && read(a[0], &b, 1) == 1 && b); _exit(0); }
        t0 = now(); while (now() - t0 < ms * 1e3) { if (epoll_wait(ep, o, 64, 1000) < 1) { puts("nothing came"); return 1; } if (read(q[0], &b, 1) != 1) return 1; n++; write(a[1], &b, 1); t = now(); epoll_wait(ep, o, 64, 0); in += now() - t; }
        if (read(q[0], &b, 1) != 1) return 1; b = 0; write(a[1], &b, 1); waitpid(p, 0, 0); printf("%4d idle ones: %7.1f us for a question and its answer, %6.1f us for looking once\n", size[k], ms * 1e3 / n, in / n); fflush(stdout); for (i = 3; i < 1400; i++) close(i);
    }
    return 0;
}
