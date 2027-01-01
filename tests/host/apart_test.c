/* Firefox, Discord and Steam run side by side in the layer for Linux programs, and must not reach each other: not by System V's numbers and keys, not by a process as a file, not by the list of
 * connections, not by a signal. Three processes that do not run, each on a desk of its own, ask src/kernel/lx.c for each other's things.   tests/host/apart_test.sh */
#include "../../src/kernel/lx.c"
static int bad_, n_; static Th T_[3]; static Fds F_[3]; static Sigs S_[3];
#define OK(x) (n_++, (x) ? 0 : (bad_++, klog("line %d: %s\n", __LINE__, #x)))
static void as(int i) { cur = &T_[i]; }
static i64 ask_(int nr, u64 a, u64 b, u64 c, u64 d) { return sys_(nr, a, b, c, d, 0, 0); }
int main(void) {
    int i, k, id[3][3], me; char b[4096]; i64 r;
    { extern u64 per_ms; u64 a = h_tsc(), t = h_ns(); h_sleep(20000); per_ms = (h_tsc() - a) * 1000000 / (h_ns() - t); } sys.mem_total = 1 << 30;
    h_arena(64 << 20); for (i = 0; i < 3; i++) { Th *t = &T_[i]; t->used = 1; t->tid = t->pid = t->pgid = 100 + i; t->job = 1 + i; t->state = 1; t->fd = &F_[i]; t->sg = &S_[i]; t->m = mm_new(); job[1 + i].desk = i; job[1 + i].view = 0; th[nth++] = t; }
    for (i = 0; i < 3; i++) { as(i); id[i][0] = (int)ipc_call(29, 77, 8192, 01600, 0, 0); id[i][1] = (int)ipc_call(64, 78, 1, 01600, 0, 0); id[i][2] = (int)ipc_call(68, 79, 01600, 0, 0, 0); OK(id[i][0] > 0 && id[i][1] > 0 && id[i][2] > 0); }      /* the same keys, "only if it is new": each gets its own */
    for (me = 1; me < 3; me++) for (i = 0; i < 3; i++) { int own = i == me; as(me);
        r = ipc_call(30, id[i][0], 0, 0, 0, 0); OK(own ? r > 0 : r == -EINVAL); OK((ipc_call(66, id[i][1], 0, 12, 0, 0) == 0) == own); OK((ipc_call(66, id[i][1], 0, 16, 5, 0) == 0) == own);
        OK((ipc_call(71, id[i][2], 1, 0, 0, 0) == -EINVAL) != own); if (!own) { OK(ipc_call(31, id[i][0], 0, 0, 0, 0) == -EINVAL); OK(ipc_call(66, id[i][1], 0, 0, 0, 0) == -EINVAL); OK(ipc_call(71, id[i][2], 0, 0, 0, 0) == -EINVAL); OK(ipc_call(66, id[i][1] % 256, 0, 18, 0, 0) == -EINVAL); OK(ipc_call(31, id[i][0] % 256, 13, 0, 0, 0) == -EINVAL); }
        r = ask_(434, 100 + i, 0, 0, 0); OK(own ? r >= 0 : r == -ESRCH); if (!own) OK(ask_(62, 100 + i, 0, 0, 0) == -ESRCH); }
    for (i = 0; i < 3; i++) { as(i); OK(ipc_call(29, 77, 0, 0, 0, 0) == id[i][0] || !i); OK(ipc_call(66, id[i][1], 0, 12, 0, 0) == (i ? 5 : 0)); }      /* nobody has touched another one's */
    klog("%d checks, %d bad\n", n_, bad_); return bad_ != 0;
}
