/* Who sleeps is not looked at before something of his has changed (quiet_ in src/kernel/lx.c). Threads that are only pretended wait for pipes, sockets, events and lists of them, by chance, and things change by chance:
 * nobody may be overlooked whom a proper look (stirred) would wake.     tests/host/quiet_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned u32; typedef int i32; typedef unsigned long long u64; typedef long long i64;
enum { F_NODE, F_PIPE, F_EVENT, F_SIGNAL, F_SOCK, F_TIMER, F_TTY, F_MIC, F_SOUND, F_EPOLL, F_GPU, NTH = 64, NFD = 64, S_LISTEN = 9 };
typedef struct { u32 at; } Pipe; typedef struct { u32 at; } Chan; typedef struct { int dom, loc, st; Chan *in, *out; } Sock; typedef struct File { int kind, sub; u32 at; Pipe *p; void *x; u64 a, pos; } File; typedef struct { int n; File *f[64]; } Fds; typedef struct { u64 rdi, rsi, rdx, r10; } Cx;
typedef struct { int n, cap; struct { File *f; int fd; u32 ev; u64 data; u32 last, stamp; } *e; } Epoll;
typedef struct Th { int state, sys, inq, on, die, place; u64 waketime, until, key; u32 since; Fds *fd; Cx c; void *m; char name[16]; } Th;
static u32 evgen = 1, seen_gen, any_at, net_at, nv_at, sig_at; static u64 next_dead; static int mic_on, woke; static u64 mic_at(void) { return 0; } static u64 mic_r; static int snd_room(void) { return 0; }
static struct { int fd; short ev, got; } polls[64][64]; static u64 sets[64]; static int uget(void *m, void *to, u64 a, u64 n) { if (a >= 1000) memcpy(to, &sets[a - 1000], n); else memcpy(to, polls[a], n); return 1; }
#define SK(f) ((Sock *)(f)->x)
static int un(File *f) { return SK(f)->dom != 2 || SK(f)->loc; } u32 lx_net_at(void) { return net_at; } static u32 ipc_at(int i) { return 1; }
static int newer(u32 at, u32 since) { return (i32)(at - since) > 0; }
#include "sock.h"
#include "bits.h"
#include "look.h"
static int R(int n) { return rand() % n; } static File *fs[64]; static Th ts[NTH];
static void file(int i) { File *f = calloc(1, sizeof *f); int k[] = { F_PIPE, F_PIPE, F_EVENT, F_SIGNAL, F_SOCK, F_SOCK, F_TIMER, F_TTY, F_EPOLL, F_GPU, F_NODE }; f->kind = k[R(11)]; if (f->kind == F_PIPE) f->p = calloc(1, sizeof(Pipe)); if (f->kind == F_TIMER && R(2)) f->a = 1ULL << 40; if (f->kind == F_SOCK) { Sock *s = f->x = calloc(1, sizeof *s); s->dom = (int[]){ 1, 2, 16 }[R(3)]; s->loc = R(2); s->st = R(4) ? 1 : S_LISTEN; if (s->dom == 16 || R(5)) s->in = calloc(1, sizeof(Chan)), s->out = calloc(1, sizeof(Chan)); }
    if (f->kind == F_EPOLL) { Epoll *p = f->x = calloc(1, sizeof *p); p->e = calloc(40, sizeof *p->e); int n = R(40); while (i && p->n < n) { int q = R(i); p->e[p->n].fd = q; p->e[p->n++].f = fs[q]; } } fs[i] = f; }
static void change(void) { File *f = fs[R(64)]; switch (R(30)) { case 0: lx_poke(0); return; case 1: lx_poke(&net_at); return; case 2: lx_poke(&nv_at); return; case 3: lx_poke(&sig_at); return; } switch (f->kind) { case F_PIPE: lx_poke(&f->p->at); break; case F_EVENT: case F_TIMER: case F_EPOLL: lx_poke(&f->at); break; case F_SOCK: { Sock *s = f->x; if (s->in && s->st != S_LISTEN) lx_poke(R(2) ? &s->in->at : &s->out->at); else if (s->dom == 1) lx_poke(&f->at); } } }
static void sleep_(int i) { static const int sy[] = { 0, 232, 7, 7, 270, 35, 61, 202 }; Th *t = &ts[i]; int k = sy[R(8)], j; t->place = i; t->state = 2; t->sys = k; t->key = k == 202; t->until = R(4) ? 0 : evgen + 50; t->since = evgen; t->c.rdi = R(64); if (k == 7) { t->c.rdi = i; t->c.rsi = R(20); for (j = 0; j < (int)t->c.rsi; j++) polls[i][j].fd = R(12) ? R(64) : -1; } if (k == 270) { sets[i] = (u64)R(1 << 30) << 33 & (u64)R(1 << 30) << 20 | 1ULL << R(64); t->c.rdi = 64; t->c.rsi = 1000 + i; t->c.rdx = t->c.r10 = 0; } quiet(t); }
int main(int c, char **v) {
    Fds d = { 64 }; long step, skipped = 0, looked = 0; int i, r, rounds = c > 1 ? atoi(v[1]) : 40;
    for (r = 0; r < rounds; r++) { srand(r + 1); for (i = 0; i < 64; i++) file(i), d.f[i] = fs[i]; memset(quiet_, 0, sizeof quiet_); memset(who_, 0, sizeof who_); memset(loud_, 0, sizeof loud_); for (i = 0; i < NTH; i++) ts[i].fd = &d, sleep_(i);
        for (step = 0; step < 20000; step++) { u64 p0, p1; for (i = R(4); i > 0; i--) change(); if (!R(3)) { i = R(NTH); sleep_(i); } p0 = poked_[0]; p1 = poked_[1]; poked_[0] = poked_[1] = 0;
            for (i = 0; i < NTH; i++) { struct Quiet *q = &quiet_[i]; Th *t = &ts[i]; int must = !t->key && stirred(t, 5, 1), b, seen = loud_[0] >> i & 1; for (b = 0; b < 128; b++) if ((b < 64 ? p0 : p1) >> (b & 63) & 1) seen |= who_[b][0] >> i & 1; if (t->until && (!dead_ || dead_ > t->until)) { printf("round %d step %ld: thread %d: nobody knows until when it waits\n", r, step, i); return 1; } if (seen != !(q->t && !((q->w[0] & p0) | (q->w[1] & p1)))) { printf("round %d step %ld: thread %d, call %d: the lists say something else\n", r, step, i, t->sys); return 1; } if (!seen) { skipped++; if (must) { printf("round %d step %ld: thread %d, call %d overlooked\n", r, step, i, t->sys); return 1; } } else looked++; if (must) sleep_(i); } } }
    printf("%ld skipped, %ld looked at, nobody overlooked: ALL PASSED\n", skipped, looked); return skipped < looked;
}
