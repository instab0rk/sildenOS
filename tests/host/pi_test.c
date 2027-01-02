/* What the C library does around FUTEX_LOCK_PI, by chance, with up to 9 threads and three locks: takes and lets go without the kernel where it can, waits with a limit, is disturbed by signals and by being woken for nothing, and ends with a lock in its hands */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long long u64; typedef long long i64; typedef unsigned u32;
enum { EPERM = 1, ESRCH = 3, EAGAIN = 11, EFAULT = 14, EINVAL = 22, EDEADLK = 35, ETIMEDOUT = 110 }; enum { BLOCK = -100000, N = 9, LOCKS = 3 };
typedef struct Mm { int x; } Mm; typedef struct Th { int tid, state, sys, first, woken; u64 key, until, pia; u32 pin, bits; Mm *m; int want, op; long born; } Th;
static Mm mm; static Th *th[N], *cur; static int nth = N; static u32 word[LOCKS]; static u64 now = 1; static int bad;
static volatile u32 *word_at(Mm *m, u64 a, int w) { return a >= 4096 && a < 4096 + 4 * LOCKS ? &word[(a - 4096) / 4] : 0; } static u64 futex_key(Mm *m, u64 a) { return a * 2 + 77; } static void ready_(Th *t) {} static int late(void) { return cur->until && now >= cur->until; }
static int deadline(u64 a, int rel, int real) { cur->until = a; return 0; } static u32 cas32_(volatile u32 *p, u32 old, u32 nw) { u32 o = *p; if (o == old) *p = nw; return o; } static Th *th_of(int tid) { int i; for (i = 0; i < N; i++) if (th[i] && th[i]->tid == tid) return th[i]; return 0; }
#include "pi.h"
#define MUST(x) do { if (!(x) && bad++ < 9) printf("WRONG in line %d: %s\n", __LINE__, #x); } while (0)
static u32 seed = 7; static int rnd(int n) { seed = seed * 1103515245 + 12345; return (seed >> 8) % n; }
static int owner[LOCKS]; static long got, ended, lates, asked, given, turn_; static long since_[N];
static void has(int i, int l) { MUST(!owner[l]); owner[l] = th[i]->tid; MUST((word[l] & WHO) == (u32)th[i]->tid); got++; }
/* the call goes on, or begins. r: its answer when it is over */
static i64 call(int i) { Th *t = th[i]; i64 r; cur = t; t->first = t->sys < 0; if (t->first) t->key = t->pia = 0, t->until = 0; r = pi_futex(4096 + 4 * t->want, t->op, t->first && rnd(4) == 0 ? now + 1 + rnd(40) : 0, 0); if (r == BLOCK) { t->sys = 202; t->state = 2; } else t->sys = -1, t->state = 1; return r; }
static void over(int i, i64 r) { Th *t = th[i]; int l = t->want; if (r == BLOCK) return; if (!r) has(i, l); else { MUST(r == -ETIMEDOUT || (r == -EAGAIN && t->op == 8)); if (r == -ETIMEDOUT) lates++; } t->want = -1; }
int main(void) {
    int i, l, k, tid = 100; for (i = 0; i < N; i++) { th[i] = calloc(1, sizeof(Th)); th[i]->tid = ++tid; th[i]->state = 1; th[i]->sys = -1; th[i]->m = &mm; th[i]->want = -1; }
    for (k = 0; k < 3000000; k++) { now++; i = rnd(N); Th *t = th[i]; cur = t;
        if (t->sys >= 0) {                                                   /* it waits in the call */
            if (t->woken) { MUST(t->state == 1); given++; over(i, call(i)); } else if (t->until && now >= t->until) t->state = 1, over(i, call(i)); else if (!rnd(30)) t->state = 1, over(i, call(i));      /* woken for nothing */
            else if (!rnd(30)) { t->sys = -1; t->state = 1; over(i, call(i)); }      /* a signal: the call is made again */ continue; }
        for (l = 0; l < LOCKS && owner[l] != t->tid; l++);
        if (!rnd(400)) { t->state = 3; pi_end(t); if (l < LOCKS) { owner[l] = 0; if ((word[l] & WHO) == (u32)t->tid) word[l] = 0; } t->tid = ++tid; t->state = 1; t->want = -1; ended++; continue; }      /* gone, with or without a lock (without anybody waiting the program would be stuck on Linux too: here it is made free) */
        if (l < LOCKS) { if (rnd(3)) continue; owner[l] = 0; if (word[l] == (u32)t->tid) word[l] = 0; else { int n; Th *nx = pi_next(futex_key(0, 4096 + 4 * l), &n); t->want = l; t->op = 7; t->first = 1; asked++; MUST(pi_futex(4096 + 4 * l, 7, 0, 0) == 0); MUST(nx ? nx->woken && (word[l] & WHO) == (u32)nx->tid : !word[l]); MUST(!(n > 1) || word[l] & WAITS); t->want = -1; } }
        else { l = rnd(LOCKS); t->want = l; if (!word[l]) { word[l] = t->tid; has(i, l); t->want = -1; } else { t->op = rnd(8) ? rnd(2) ? 6 : 13 : 8; over(i, call(i)); } }
        for (l = 0; l < LOCKS; l++) { int n; pi_next(futex_key(0, 4096 + 4 * l), &n); MUST(!n || word[l] & WAITS); MUST(!n || word[l] & WHO); }      /* who waits is known in the word: nobody can take or let go past them */
    }
    /* nobody new: everything that waits comes to its end */
    for (k = 0; k < 20000; k++) { now++; for (i = 0; i < N; i++) { Th *t = th[i]; cur = t; if (t->sys >= 0) { if (t->woken || (t->until && now >= t->until)) t->state = 1, over(i, call(i)); } else for (l = 0; l < LOCKS; l++) if (owner[l] == t->tid) { owner[l] = 0; if (word[l] == (u32)t->tid) word[l] = 0; else { t->first = 1; MUST(pi_futex(4096 + 4 * l, 7, 0, 0) == 0); } } } }
    for (i = 0; i < N; i++) MUST(th[i]->sys < 0); for (l = 0; l < LOCKS; l++) MUST(!(word[l] & WHO)); cur = th[0]; cur->first = 1; cur->sys = -1; word[0] = 0; MUST(pi_futex(4096, 7, 0, 0) == -EPERM); word[0] = th[0]->tid; MUST(pi_futex(4096, 6, 0, 0) == -EDEADLK); word[0] = 99999; MUST(pi_futex(4096, 6, 0, 0) == -ESRCH); MUST(pi_futex(4098, 6, 0, 0) == -EINVAL); MUST(pi_futex(64, 6, 0, 0) == -EFAULT);
    printf("%ld times taken, %ld let go through the kernel, %ld handed over, %ld too late, %ld ended\n", got, asked, given, lates, ended); puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
