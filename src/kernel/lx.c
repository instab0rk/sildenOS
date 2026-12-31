/* Runs programs made for Linux, without Linux: "run <program>". The program's own code runs directly on the processor (box.c); what it asks for with a
 * call is done here, in the way the Linux manual (section 2) describes. The numbers of the calls, the structures and the error numbers are those of Linux on x86-64.
 *
 * All these programs live in one world: a terminal's, and Firefox. Their threads stand in a queue, and up to HELPERS helper threads take the next one from it. A call that has to wait
 * changes nothing and gives BLOCK: the thread sleeps, and the same call is made again when something has happened (lx_poke), until it gets something. One lock is for everything here;
 * it is open while a program's own code runs. On the main core, lx_run() only shows what is written and passes on what is typed.
 *
 * What a program can reach is in lxfs.c (files) and lxsock.c (windows, the internet). It sees no device, and nothing else of sildenOS. */
#include "lx.h"
#include "swap.h"
#define PG 4096ULL
EFI_FILE *file_open(const char *path, int write); void pause_(void);
#define UP(x) (((x) + PG - 1) & ~(PG - 1))
enum { HELPERS = 8 };
static Th *th[NTH]; static int nth, ntid, trace_; Th *cur; static int gone;      /* gone: the thread whose turn it is has ended */
Job job[NJOB];
#define T (job[cur->job])
#define CORES 8                                                              /* what programs are told: they start as many threads as they find processors */
int xchg_(volatile int *p, int v); int thread_id(void); void smp_ipi(int id, u32 cmd); u64 rdtsc_(void);

/* ---- the lock, the queue, and the helpers ---- */
static volatile int lock_, nhelp, napping[65], closing; static volatile int nnap; static Th *qhead, *qtail, *qfast; static int nq; static u32 evgen, seen_gen, seen_ext; volatile u32 lx_ext; static u64 next_dead;
u64 tsc_ms(void); static u64 k_wait, k_held, k_at, k_long, k_ns[512], k_top[512], k_chore, k_fault, k_sk; static u64 k_late[2], k_from; static u32 k_n, k_hit; static int k_sys, k_longsys; u64 lx_mainwait, lx_mainlong;      /* for the report: who had the lock, for how long */
void lx_lock(void) { int main_ = !thread_id(); u64 a = rdtsc_(), b; int hit = 0; while (xchg_(&lock_, 1)) { hit = 1; while (lock_) { if (main_) smp_serve(); pause_(); } } b = rdtsc_(); if (hit) k_hit++, k_wait += b - a; k_n++; k_at = b; k_sys = -1; }      /* the main core goes on serving: whoever has the lock may be waiting for it */ void lx_unlock(void) { u64 n = rdtsc_() - k_at; k_held += n; if (n > k_long) k_long = n, k_longsys = k_sys; lock_ = 0; }
static u32 any_at, net_at; static int yield_; void lx_poke(u32 *what) { evgen++; if (what) *what = evgen; else any_at = evgen; }
static void wake_one(void) { int i; if (nnap) for (i = 1; i < 65; i++) if (napping[i] == 1) { napping[i] = 2; nnap--; smp_ipi(i, 0x40F1); return; } }
static void ready_(Th *t) { if (t->inq || t->on || t->state == 3) return; t->rdy = rdtsc_(); t->inq = 1; t->qn = 0; if (t->fast) { t->qn = qfast ? qfast->qn : qhead; if (qfast) qfast->qn = t; else qhead = t; qfast = t; if (!t->qn) qtail = t; } else if (qtail) qtail->qn = t; else qhead = t; if (!t->fast) qtail = t; nq++; wake_one(); }      /* fast: it needed little time before it went to sleep, sound for example. Such ones go first */
static void unqueue(Th *t) { Th **p, *b = 0; if (!t->inq) return; for (p = &qhead; *p && *p != t; p = &(*p)->qn) b = *p; if (*p) { *p = t->qn; if (qfast == t) qfast = b; if (qtail == t) qtail = b; nq--; } t->inq = 0; }
void lx_nudge(void) { int i; for (i = 1; i < 65; i++) if (napping[i] == 1) { smp_ipi(i, 0x40F1); break; } }      /* main: a helper that sleeps looks around (chores), but nothing new has happened to the programs */
void lx_wake(void) { int i; lx_ext++; for (i = 1; i < 65; i++) if (napping[i] == 1) { smp_ipi(i, 0x40F1); break; } }

u64 now_ns(void) { return lx_ns(); }

/* ---- threads ---- */
static Th *th_new(void) { int i; for (i = 0; i < NTH; i++) if (!th[i]) { Th *t = calloc(1, sizeof *t); if (!t) return 0; th[i] = t; if (i >= nth) nth = i + 1; t->used = 1; t->tid = ++ntid; t->state = 1; t->job = cur ? cur->job : 0; t->start = now_ns(); return t; } return 0; }
static Th *th_of(int tid) { int i; for (i = 0; i < nth; i++) if (th[i] && th[i]->tid == tid) return th[i]; return 0; }
static void fds_put(Fds *f) { int i; if (!f || --f->refs) return; for (i = 0; i < f->n; i++) lx_close(f->f[i]); free(f); }
static int futex_wake(Mm *m, u64 a, int n, u32 bits); static volatile u32 *word_at(Mm *m, u64 a, int write);
static int sig_process(int pid, int s);
static void th_gone(Th *t, int code) {                                       /* this thread ends; with the last one the process */
    int i, more = 0; if (t->state == 3) return; if (t->on && t->on != thread_id()) { t->die = 1; t->diecode = code; smp_ipi(t->on, 0x40F1); return; }      /* it runs on another helper just now, which does this as soon as it has the lock. Not cur decides that: who ends a whole job sets it to each of them */
    if (t == cur) gone = 1; unqueue(t); lx_poke(0); if (t->clear && t->m) { volatile u32 *w = word_at(t->m, t->clear, 1); if (w) *w = 0; futex_wake(t->m, t->clear, 1, ~0u); }
    for (i = 0; i < nth; i++) if (th[i] && th[i] != t && th[i]->pid == t->pid && th[i]->state != 3) more = 1;
    fds_put(t->fd); t->fd = 0; mm_free(t->m); t->m = 0; if (!--t->sg->refs) free(t->sg); t->sg = 0; if (!--t->f->refs) free(t->f); t->f = 0; t->state = 3; t->code = code;
    if (t->tid != t->pid) { Th *l = th_of(t->pid); for (i = 0; i < nth; i++) if (th[i] == t) th[i] = 0; free(t->exe); free(t->args); free(t); if (!more && l && l->state == 3) { l->code = code; l->exiting = 2; t = l; } else return; } else if (more) return; else t->exiting = 2;
    for (i = 0; i < nth; i++) if (th[i] && th[i]->ppid == t->pid && th[i]->pid != t->pid) th[i]->ppid = 1;      /* children without a parent */
    if (t->ppid > 1) sig_process(t->ppid, 17);
}
static void group_end(int pid, int code) { int i; Th *l; for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == pid && th[i]->tid != pid) th_gone(th[i], code); if ((l = th_of(pid))) th_gone(l, code); }
static void th_free(Th *t) { int i; for (i = 0; i < nth; i++) if (th[i] == t) th[i] = 0; free(t->exe); free(t->args); free(t); }

/* ---- starting a program ---- */
typedef struct { u8 id[16]; u16 type, mach; u32 ver; u64 entry, phoff, shoff; u32 flags; u16 ehsize, phsize, phn, shsize, shn, shstr; } Ehdr;
typedef struct { u32 type, flags; u64 off, va, pa, filesz, memsz, align; } Phdr;
/* one program file into m. *entry, *base; ph: where its table is, for the program itself */
static i64 elf_in(Mm *m, Node *n, u64 want, u64 *entry, u64 *base, u64 *ph, int *phn, char *interp, u64 *end) {
    Ehdr e; Phdr p[64]; u64 lo = ~0ULL, hi = 0, b = 0; int i; if (node_read(n, 0, &e, sizeof e) != sizeof e || memcmp(e.id, "\177ELF\2\1", 6) || e.mach != 62 || (e.type != 2 && e.type != 3) || e.phsize != 56 || !e.phn || e.phn > 64) return -ENOEXEC;
    if (node_read(n, e.phoff, p, e.phn * 56) != e.phn * 56) return -ENOEXEC; for (i = 0; i < e.phn; i++) { if (p[i].type == 1) { if (p[i].va + p[i].memsz < p[i].va || p[i].va + p[i].memsz > UTOP || p[i].filesz > p[i].memsz || (p[i].va ^ p[i].off) & (PG - 1)) return -ENOEXEC; if (p[i].va < lo) lo = p[i].va; if (p[i].va + p[i].memsz > hi) hi = p[i].va + p[i].memsz; }
        if (p[i].type == 3 && interp) { if (p[i].filesz > 255 || node_read(n, p[i].off, interp, p[i].filesz) != (i64)p[i].filesz) return -ENOEXEC; interp[p[i].filesz] = 0; } }
    if (hi <= lo || hi > 1ULL << 46) return -ENOEXEC; lo &= ~(PG - 1); hi = UP(hi); if (e.type == 3) { b = want ? want : mm_room(m, hi - lo); if (!b) return -ENOMEM; b -= lo; } else if (hi > UTOP) return -ENOEXEC;
    if (ph) { *ph = 0; *phn = e.phn; }
    for (i = 0; i < e.phn; i++) if (p[i].type == 1) { u64 s = b + (p[i].va & ~(PG - 1)), fe = b + p[i].va + p[i].filesz, me = UP(b + p[i].va + p[i].memsz), off = p[i].off & ~(PG - 1); int pr = (p[i].flags & 4 ? 1 : 0) | (p[i].flags & 2 ? 2 : 0) | (p[i].flags & 1 ? 4 : 0);
        if (p[i].filesz) { if (!mm_map(m, s, UP(fe) - s, pr, 0, n, off)) return -ENOMEM; if (p[i].memsz > p[i].filesz && fe & (PG - 1) && pr & 2) { static u8 z[4096]; if (!uput(m, fe, z, UP(fe) - fe)) return -ENOMEM; } } else fe = s; if (me > UP(fe) && !mm_map(m, UP(fe), me - UP(fe), pr, 0, 0, 0)) return -ENOMEM;
        if (ph && e.phoff >= p[i].off && e.phoff < p[i].off + p[i].filesz) *ph = b + p[i].va + e.phoff - p[i].off; }
    *entry = b + e.entry; *base = b + lo; if (end) *end = b + hi; return 0;
}
/* argv and envp: strings, one behind the other, each with a 0 */
typedef struct { char *s; int n, len, cap; } Strs;
static int str_add(Strs *s, const char *t) { int n = (int)strlen(t) + 1; if (s->len + n > s->cap) { int c = (s->len + n) * 2 + 256; char *p; if (c > 4 << 20 || !(p = realloc(s->s, c))) return 0; s->s = p; s->cap = c; } memcpy(s->s + s->len, t, n); s->len += n; s->n++; return 1; }
/* the library with the clock (vdso.c), and behind it what it counts from. Where it is, or 0 */
#include "vdso.h"
static u64 clock_in(Mm *m) { u64 a, c[4]; extern u64 lx_from(void); if (!(a = mm_map(m, 0, 3 * PG, 3, 0, 0, 0))) return 0; c[0] = lx_from(); c[1] = tsc_ms(); c[2] = (u64)lx_wall0 * 1000000; c[3] = 1000000000; if (!uput(m, a, vdso_, sizeof vdso_) || !uput(m, a + 2 * PG, c, sizeof c) || !mm_protect(m, a, a + 2 * PG, 5) || !mm_protect(m, a + 2 * PG, a + 3 * PG, 1)) return 0; return a; }
static i64 program(Th *t, const char *path, Strs *av, Strs *ev, int depth) {
    File *f; i64 r; Mm *m; u64 entry, base, ph, end, go, ib = 0, sp, a, rnd[2], v[48]; int phn, i, k = 0; char interp[256], h[256], abs[1024]; Node *n; Loc l; if (depth > 4) return -40; interp[0] = 0; if ((r = lx_find(&l, path, 1))) return r; if (l.type != 2) return -EACCES; strcpy(abs, l.path); if ((r = lx_open(path, 0, 0, &f))) return r; if (f->kind != F_NODE) { lx_close(f); return -EACCES; } n = f->node;
    memset(h, 0, sizeof h); node_read(n, 0, h, 255);
    if (h[0] == '#' && h[1] == '!') {                                        /* a script: its first line names the program */
        Strs q; char *s, *p = h + 2, *e = strchr(h, '\n'); lx_close(f); if (!e) return -ENOEXEC; *e = 0; while (*p == ' ' || *p == '\t') p++; for (e = p; *e && *e != ' ' && *e != '\t'; e++); if (*e) { *e++ = 0; while (*e == ' ' || *e == '\t') e++; } for (s = e + strlen(e); s > e && (s[-1] == ' ' || s[-1] == '\r'); *--s = 0); memset(&q, 0, sizeof q);
        str_add(&q, p); if (*e) str_add(&q, e); str_add(&q, path); for (i = 1, s = av->s; i < av->n; i++) s += strlen(s) + 1, str_add(&q, s); r = program(t, p, &q, ev, depth + 1); free(q.s); return r; }
    if (!(m = mm_new())) { lx_close(f); return -ENOMEM; } lx_random(rnd, 16); m->next = 0x7F0000000000ULL + (rnd[0] & 0xFFFFFF) * PG; if ((r = elf_in(m, n, 0x550000000000ULL + (rnd[1] & 0xFFFFFFF) * PG, &entry, &base, &ph, &phn, interp, &end))) goto bad; go = entry; m->brk0 = m->brk = end + (rnd[0] >> 40 & 0x1FFF) * PG;
    if (interp[0]) { File *g; u64 b2; if ((r = lx_open(interp, 0, 0, &g))) goto bad; r = g->kind == F_NODE ? elf_in(m, g->node, 0, &go, &ib, 0, 0, 0, 0) : -ENOEXEC; (void)b2; lx_close(g); if (r) goto bad; }
    /* the stack: strings on top, below them the lists that point at them, as the ABI for x86-64 says */
    a = 0x7FFFFFFF0000ULL - (rnd[1] >> 32 & 0xFFFFF) * PG; r = -ENOMEM; if (!mm_map(m, a - (256 << 10), 256 << 10, 3, 2, 0, 0)) goto bad; sp = a - 16; { u64 plat = sp -= 16, rn, ex, as, es; char *s; uput(m, plat, "x86_64", 7); rn = sp -= 16; { u64 r2[2]; lx_random(r2, 16); uput(m, rn, r2, 16); } sp -= strlen(abs) + 1; ex = sp; uput(m, ex, abs, strlen(abs) + 1);
        r = -E2BIG; if (av->len + ev->len > 4 << 20) goto bad; r = -ENOMEM; es = sp -= ev->len; if (ev->len && !uput(m, es, ev->s, ev->len)) goto bad; as = sp -= av->len; if (av->len && !uput(m, as, av->s, av->len)) goto bad;
#define AUX(x, y) v[k++] = x, v[k++] = y
        AUX(3, ph); AUX(4, 56); AUX(5, phn); AUX(6, PG); AUX(7, ib); AUX(8, 0); AUX(9, entry); AUX(11, 1000); AUX(12, 1000); AUX(13, 1000); AUX(14, 1000); AUX(15, plat); AUX(16, 0x178BFBFF); AUX(17, 100); AUX(23, 0); AUX(25, rn); AUX(26, 0); AUX(31, ex); AUX(51, 3632); { u64 q = clock_in(m); if (q) AUX(33, q); } AUX(0, 0);
        { u64 c[2], words = 1 + av->n + 1 + ev->n + 1 + k, w; (void)c; sp &= ~15ULL; if (words & 1) sp -= 8; sp -= words * 8; w = sp; { u64 x = av->n; if (!uput(m, w, &x, 8)) goto bad; w += 8; for (i = 0, s = av->s; i < av->n; i++) { x = as + (s - av->s); if (!uput(m, w, &x, 8)) goto bad; w += 8; s += strlen(s) + 1; } x = 0; uput(m, w, &x, 8); w += 8; for (i = 0, s = ev->s; i < ev->n; i++) { x = es + (s - ev->s); if (!uput(m, w, &x, 8)) goto bad; w += 8; s += strlen(s) + 1; } x = 0; uput(m, w, &x, 8); w += 8; if (!uput(m, w, v, k * 8)) goto bad; } } }
    lx_close(f); mm_free(t->m); t->m = m; memset(&t->c, 0, sizeof t->c); t->c.rip = go; t->c.rsp = sp; t->c.rflags = 0x202; t->c.cs = 0x33; t->c.ss = 0x2B; memset(&t->seg, 0, sizeof t->seg); t->fs = t->gs = 0; box_fpu(t->fpu); t->alt = t->altn = 0; t->clear = t->robust = 0; free(t->exe); t->exe = strdup(abs); free(t->args); if ((t->args = malloc(av->len + 1))) memcpy(t->args, av->s, av->len); t->nargs = av->len; { char *s = strrchr(av->n && 0 ? av->s : abs, '/'); snprintf(t->name, 16, "%s", s ? s + 1 : abs); } return 0;
bad: lx_close(f); mm_free(m); return r;
}

/* ---- signals ---- */
static int sig_ignored(Th *t, int s) { u64 h; if (s == 9 || s == 19) return 0; h = t->sg->h[s]; return h == 1 || (!h && (s == 17 || s == 18 || s == 23 || s == 28 || s == 19 || s == 20 || s == 21 || s == 22)); }
void sig_to(Th *t, int s) { if (t->state == 3 || !t->sg) return; if (sig_ignored(t, s) && !(t->mask >> (s - 1) & 1)) return; t->pend |= 1ULL << (s - 1); if (t->on) { if (t->on != thread_id()) smp_ipi(t->on, 0x40F1); } else ready_(t); }
static int sig_process(int pid, int s) { int i, n = 0; Th *a = 0; for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == pid && th[i]->state != 3) { n++; if (!a || (a->mask >> (s - 1) & 1 && !(th[i]->mask >> (s - 1) & 1))) a = th[i]; } if (!n) { Th *z = th_of(pid); return z != 0; } if (s) sig_to(a, s); return 1; }
static int sig_group(int pg, int s) { int i, n = 0; for (i = 0; i < nth; i++) if (th[i] && th[i]->tid == th[i]->pid && th[i]->pgid == pg) n += sig_process(th[i]->pid, s); return n; }
typedef struct { u64 ret, flags, link, ssp; u32 ssf, pad; u64 ssn, r8, r9, r10, r11, r12, r13, r14, r15, rdi, rsi, rbp, rbx, rdx, rax, rcx, rsp, rip, efl; u16 cs, gs, fs, ss; u64 err, trap, oldmask, cr2, fpst, res[8], mask; int si[32]; } Sframe;
static void fpu_ok(u8 *f) { u64 *h = (u64 *)(f + 512); int i; *(u32 *)(f + 24) &= 0xFFFF; h[0] &= 7; for (i = 1; i < 8; i++) h[i] = 0; }
/* before a thread goes on: a signal that waits for it. 1: the thread is gone */
static int sig_deliver(Th *t, u64 fault_addr) {
    u64 can = t->pend & ~t->mask; int s; Sframe f; u64 sp, fp; if (!can) { if (t->haswas && t->state == 1) t->haswas = 0, t->mask = t->was; return 0; } for (s = 1; !(can >> (s - 1) & 1); s++); t->pend &= ~(1ULL << (s - 1)); if (sig_ignored(t, s)) return 0;
    if (!t->sg->h[s]) { if (trace_) klog("lx %d: ends with signal %d at %llx, address %llx\n", t->tid, s, t->c.rip, fault_addr); group_end(t->pid, s); return 1; }
    if (t->sys >= 0 && t->state == 2) { if (t->sg->flags[s] & 0x10000000 && !(t->sys == 35 || t->sys == 230 || t->sys == 7 || t->sys == 271 || t->sys == 23 || t->sys == 270 || t->sys == 232 || t->sys == 281 || t->sys == 130 || t->sys == 34)) t->c.rip -= 2, t->c.rax = t->sys; else t->c.rax = -EINTR; t->state = 1; t->sys = -1; }      /* it waited in a call: make that again afterwards, or say that it was interrupted */
    memset(&f, 0, sizeof f); sp = t->c.rsp - 128; if (t->sg->flags[s] & 0x08000000 && t->altn && !(sp >= t->alt && sp < t->alt + t->altn)) sp = t->alt + t->altn; fp = (sp - 832) & ~63ULL; sp = ((fp - sizeof f) & ~15ULL) - 8;
    f.ret = t->sg->rest[s]; f.ssp = t->alt; f.ssn = t->altn; f.ssf = t->altn ? 0 : 2; f.flags = 6;
#define C(r) f.r = t->c.r
    C(r8); C(r9); C(r10); C(r11); C(r12); C(r13); C(r14); C(r15); C(rdi); C(rsi); C(rbp); C(rbx); C(rdx); C(rax); C(rcx); C(rsp); C(rip);
#undef C
    f.efl = t->c.rflags; f.cs = (u16)t->c.cs; f.ss = 0x2B; f.err = t->c.err; f.trap = t->c.why; f.cr2 = fault_addr; f.fpst = fp; f.mask = t->haswas ? t->was : t->mask; t->haswas = 0; f.si[0] = s; f.si[2] = s == 11 ? 1 : s == 17 ? 1 : 0; if (s == 11 || s == 7 || s == 4 || s == 8 || s == 5) *(u64 *)&f.si[4] = s == 11 || s == 7 ? fault_addr : t->c.rip; else f.si[4] = t->pid, f.si[5] = 1000, f.si[2] = t->direct >> (s - 1) & 1 ? -6 : f.si[2]; t->direct &= ~(1ULL << (s - 1));      /* -6: from tgkill. The C library ends a thread that is cancelled only when it says so, and otherwise waits for ever */
    if (!uput(t->m, fp, t->fpu, 832) || !uput(t->m, sp, &f, sizeof f)) { group_end(t->pid, 11); return 1; } t->c.rsp = sp; t->c.cs = 0x33; t->c.rip = t->sg->h[s]; t->c.rdi = s; t->c.rsi = sp + 312; t->c.rdx = sp + 8; t->c.rax = 0; t->c.rflags = 0x202; t->mask |= t->sg->mask[s]; if (!(t->sg->flags[s] & 0x40000000)) t->mask |= 1ULL << (s - 1); if (t->sg->flags[s] & 0x80000000u) t->sg->h[s] = 0; t->mask &= ~(1ULL << 8 | 1ULL << 18); return 0;
}
static void sig_return(Th *t) { Sframe f; u64 sp = t->c.rsp - 8; if (!uget(t->m, &f, sp, sizeof f) || !uget(t->m, t->fpu, f.fpst, 832)) { sig_to(t, 9); return; }
#define C(r) t->c.r = f.r
    C(r8); C(r9); C(r10); C(r11); C(r12); C(r13); C(r14); C(r15); C(rdi); C(rsi); C(rbp); C(rbx); C(rdx); C(rax); C(rcx); C(rsp); C(rip);
#undef C
    t->c.rflags = f.efl; t->c.cs = f.cs == 0x23 ? 0x23 : 0x33; fpu_ok(t->fpu); t->mask = f.mask & ~(1ULL << 8 | 1ULL << 18); }

/* ---- what is open ---- */
File *fd_of(int fd) { Fds *d = cur->fd; return fd >= 0 && fd < d->n ? d->f[fd] : 0; }
int fd_put(File *f, int from, int cloexec) { Fds *d = cur->fd; int i; if (from < 0) from = NFD; for (i = from; i < NFD; i++) if (i >= d->n || !d->f[i]) { if (i >= d->n) d->n = i + 1; d->f[i] = f; d->cloexec[i] = cloexec != 0; return i; } lx_close(f); return -EMFILE; }
int fd_close(int fd) { File *f = fd_of(fd); if (!f) return -EBADF; cur->fd->f[fd] = 0; cur->fd->cloexec[fd] = 0; if (f->path && f->node && f->refs == 1) { } lx_close(f); return 0; }
int path_at(int fd, u64 up, char *o, int cap, int empty) {            /* a path from the program, made whole. empty: "" may stand for fd itself */
    char p[1024]; int n = ustr(cur->m, p, up, sizeof p); const char *b; if (n < 0) return n; if (!n) { File *f; if (!empty) return -ENOENT; if (fd == -100) return snprintf(o, cap, "%s", cur->f->cwd), 0; if (!(f = fd_of(fd))) return -EBADF; return f->path ? snprintf(o, cap, "%s", f->path), 1 : 2; }
    if (p[0] == '/') { snprintf(o, cap, "%s", p); return 0; } if (fd == -100) b = cur->f->cwd; else { File *f = fd_of(fd); if (!f) return -EBADF; if (f->kind != F_DIR) return -ENOTDIR; b = f->path; } if (snprintf(o, cap, "%s/%s", strcmp(b, "/") ? b : "", p) >= cap) return -36; return 0;
}
/* /proc/self/fd/5, which is also /dev/fd/5: a pipe or something else without a name of its own is opened as what it is */
static i64 open_(const char *p, int fl, int mode, File **o) {
    Loc l; const char *s; if ((!strncmp(p, "/dev/", 5) || !strncmp(p, "/proc/", 6)) && !lx_find(&l, p, 2) && l.where == L_PROC && l.type == 3 && !strncmp(l.path, "/proc/", 6) && (s = strstr(l.path, "/fd/"))) { Th *t = th_of(atoi(l.path + 6)); int n = atoi(s + 4); File *f = t && t->fd && n >= 0 && n < t->fd->n ? t->fd->f[n] : 0; if (f && (f->kind != F_NODE || !f->path || !strncmp(f->path, "/memfd:", 7)) && f->kind != F_DIR) { if (f->kind == F_NODE) { File *g = file_new(F_NODE); if (!g) return -ENOMEM; if (fl & 3 && f->node->seals & 24) { free(g); return -EPERM; } g->node = f->node; g->node->refs++; g->path = strdup(f->path); g->flags = fl & ~0x2C0; *o = g; return 0; } f->refs++; *o = f; return 0; } }
    return lx_open(p, fl, mode, o);
}
/* What a program hears: 48 kHz, 16 bits, one channel from /dev/mic (mic.c). PulseAudio reads it, or waits for it, only while somebody records: that switches the microphone on, and a second without that off */
void mic_want(int bit, int on), mic_pump(void); i64 mic_at(void); int mic_get(i64 *at, i16 *o, int n); static volatile int mic_on; static volatile u64 mic_seen; static u64 mic_next; static i64 mic_r;
static int mic_here(void) { mic_seen = now_ns(); if (!mic_on) mic_on = 1, mic_r = mic_at(), mic_want(1, 1), lx_work++; return (int)(mic_at() - mic_r); }
static i64 mic_read(File *f, u64 a, u64 n) { static i16 b[2048]; int k = mic_here(); if (n < 2) return -EINVAL; if (k < 480) return WAITS(f); k = mic_get(&mic_r, b, n / 2 > 2048 ? 2048 : (int)(n / 2)); return uput(cur->m, a, b, k * 2) ? k * 2 : -EFAULT; }
/* what could be done with it now: 1 read, 4 write, 16 the other side is gone (the numbers of poll) */
/* What Firefox plays: PulseAudio mixes it and writes 48 kHz, 16 bits, two channels to /dev/sound, a pipe that empties as fast as it is heard. FIONREAD says how much is still to be heard, so
 * picture and sound stay together. A fifth of a second is in reserve. Starting and stopping is the main core's (snd_main) */
void audio_pump(void); void live_reset(int k); void live_play(int k, int on); int live_on(void); void live_put(int k, const i16 *p, int n); i64 live_heard(int k), live_written(int k); enum { SND = 9600 * 4 }; static volatile int snd_wants; static u64 snd_at, snd_next;
static int snd_left(void) { i64 d = live_written(0) - live_heard(0); return d < 0 ? 0 : (int)d * 4; } int live_late(void); static int snd_room(void) { return SND + live_late() * 4 - snd_left(); }
static i64 snd_write(File *f, u64 a, u64 n) { static i16 b[8192]; int k = snd_room(); if (n & 3) return -EINVAL; if (k < 4096) return WAITS(f); if (n > (u64)k) n = k; if (n > sizeof b) n = sizeof b; if (!uget(cur->m, b, a, n)) return -EFAULT; snd_at = now_ns(); if (!snd_wants) snd_wants = 1, lx_work++; live_put(0, b, (int)(n / 4)); return (i64)n; }
static void mic_chores(u64 n, u64 *next); static void snd_chores(u64 n, u64 *next) { mic_chores(n, next); if (!snd_wants) return; if (n >= snd_next) snd_next = n + 4000000, audio_pump(); if (!*next || snd_next < *next) *next = snd_next; }
static void mic_chores(u64 n, u64 *next) { if (!mic_on) return; if (n - mic_seen > 1000000000 && n > mic_seen) { mic_on = 0; mic_want(1, 0); return; } if (n >= mic_next) mic_next = n + 4000000, mic_pump(); if (!*next || mic_next < *next) *next = mic_next; }
void snd_main(int up) { if (!up && mic_on) mic_on = 0, mic_want(1, 0); static int mine; if (snd_wants && !mine) mine = 1, live_play(0, 1); else if (mine && (!up || (now_ns() - snd_at > 600000000 && !snd_left()))) { live_play(0, 0); live_reset(0); mine = 0; snd_wants = 0; } }
static int ready(File *f) {
    switch (f->kind) {
    case F_TTY: return (T.iw != T.ir || T.eof ? 1 : 0) | (T.ow - T.or_ < OUT - 512 ? 4 : 0);
    case F_PIPE: if (f->sub & 1) return (f->p->n ? 1 : 0) | (f->p->writers ? 0 : 16); return (f->p->cap - f->p->n >= 4096 ? 4 : 0) | (f->p->readers ? 0 : 8);
    case F_SOCK: return sk_ready(f);
    case F_SOUND: return snd_room() >= 4096 ? 4 : 0; case F_MIC: return mic_on && mic_at() - mic_r >= 480 ? 1 : 0;
    case F_EVENT: return (f->a ? 1 : 0) | 4; case F_TIMER: return f->a && now_ns() >= f->a ? 1 : 0;
    case F_EPOLL: { int ep_any(File *f), r; static int deep; if (deep > 4) return 0; deep++; r = ep_any(f); deep--; return r ? 1 : 0; }      /* one can be in another, or in itself */
    } return 5;
}
static i64 pipe_get(Pipe *p, u64 a, u64 n) { u64 done = 0; if (n > (u64)p->n) n = p->n; while (done < n) { u64 k = p->cap - p->r; if (k > n - done) k = n - done; lx_poke(&p->at); if (!uput(cur->m, a + done, p->b + p->r, k)) return done ? (i64)done : -EFAULT; p->r = (p->r + (int)k) % p->cap; p->n -= (int)k; p->moved++; done += k; } return (i64)done; }
static i64 pipe_put(Pipe *p, u64 a, u64 n) { u64 done = 0; if (n > (u64)(p->cap - p->n)) n = p->cap - p->n; while (done < n) { int w = (p->r + p->n) % p->cap; u64 k = p->cap - w; if (k > n - done) k = n - done; lx_poke(&p->at); if (!uget(cur->m, p->b + w, a + done, k)) return done ? (i64)done : -EFAULT; p->n += (int)k; p->moved++; done += k; } return (i64)done; }
static Pipe *pipe_new(void) { Pipe *p = calloc(1, sizeof *p); if (!p || !(p->b = malloc(65536))) { free(p); return 0; } p->cap = 65536; return p; }
static i64 rd(File *f, u64 a, u64 n, i64 at) {
    u8 b[4096]; u64 done = 0, k; i64 r; if (!n) return 0; if ((f->flags & 3) == 1 && f->kind != F_TTY) return -EBADF;
    switch (f->kind) {
    case F_NODE: { u64 p = at >= 0 ? (u64)at : f->pos; while (done < n) { u64 q; k = PG - ((p + done) & (PG - 1)); if (p + done >= f->node->size) break; if (k > n - done) k = n - done; if (k > f->node->size - p - done) k = f->node->size - p - done; if (!(q = node_page(f->node, (p + done) / PG, 0))) return done ? (i64)done : -EIO; if (!uput(cur->m, a + done, (u8 *)q + ((p + done) & (PG - 1)), k)) return done ? (i64)done : -EFAULT; done += k; } if (at < 0) f->pos += done; return (i64)done; }
    case F_DIR: return -21; case F_NULL: return 0; case F_TEXT: { u64 p = at >= 0 ? (u64)at : f->pos; if (p >= (u64)f->ntext) return 0; if (n > f->ntext - p) n = f->ntext - p; if (!uput(cur->m, a, f->text + p, n)) return -EFAULT; if (at < 0) f->pos += n; return (i64)n; }
    case F_ZERO: case F_FULL: case F_RANDOM: memset(b, 0, sizeof b); while (done < n) { k = n - done > sizeof b ? sizeof b : n - done; if (f->kind == F_RANDOM) lx_random(b, k); if (!uput(cur->m, a + done, b, k)) return done ? (i64)done : -EFAULT; done += k; if (done >= 1 << 20) break; } return (i64)done;
    case F_TTY: if (cur->pgid != T.fgpg && T.fgpg) return -EIO; for (; done < n && T.ir != T.iw; done++) { u8 c = T.in[T.ir % IN]; if (T.lflag & 2 && done && T.in[(T.ir - 1) % IN] == '\n') break; if (!uput(cur->m, a + done, &c, 1)) return -EFAULT; T.ir++; } if (done) return (i64)done; if (T.eof) { T.eof--; return 0; } if (!(T.lflag & 2) && !T.cc[6]) return 0; return WAITS(f);
    case F_PIPE: if (!(f->sub & 1)) return -EBADF; if (!f->p->n) return f->p->writers ? WAITS(f) : 0; return pipe_get(f->p, a, n);
    case F_SOCK: return sk_io(f, a, n, 0); case F_MIC: return mic_read(f, a, n);
    case F_EVENT: if (n < 8) return -EINVAL; if (!f->a) return WAITS(f); { u64 x = f->sub ? 1 : f->a; f->a -= x; lx_poke(&f->at); return PUT(a, x) ? 8 : -EFAULT; }
    case F_TIMER: if (n < 8) return -EINVAL; if (!f->a || now_ns() < f->a) return WAITS(f); { u64 x = 1; if (f->b_) x = (now_ns() - f->a) / f->b_ + 1, f->a += x * f->b_; else f->a = 0; return PUT(a, x) ? 8 : -EFAULT; }
    } (void)r; return -EINVAL;
}
static i64 wr(File *f, u64 a, u64 n, i64 at) {
    u8 b[1024]; u64 done = 0, k; if (!n) return 0; if (!(f->flags & 3) && f->kind != F_TTY) return -EBADF;
    switch (f->kind) {
    case F_NODE: { u64 p = at >= 0 ? (u64)at : f->flags & 0x400 ? f->node->size : f->pos; if (f->node->seals & 24) return -EPERM; if (f->node->seals & 4 && p + n > f->node->size) return -EPERM; while (done < n) { u64 q; k = PG - ((p + done) & (PG - 1)); if (k > n - done) k = n - done; if (p + done + k > 1ULL << 38) return done ? (i64)done : -27; if (!(q = node_page(f->node, (p + done) / PG, 1))) return done ? (i64)done : -28; if (!uget(cur->m, (u8 *)q + ((p + done) & (PG - 1)), a + done, k)) return done ? (i64)done : -EFAULT; done += k; if (p + done > f->node->size) f->node->size = p + done; } node_touch(f->node, p, done); f->node->dirty = 1; f->node->mtime = lx_wall0 / 1000 + now_ns() / 1000000000; if (at < 0) f->pos = p + done; return (i64)done; }
    case F_NULL: case F_ZERO: case F_RANDOM: return (i64)n; case F_FULL: return -28;
    case F_TTY: while (done < n && T.ow - T.or_ < OUT) { u32 w = T.ow % OUT; k = OUT - (T.ow - T.or_); if (k > OUT - w) k = OUT - w; if (k > n - done) k = n - done; if (!uget(cur->m, T.out + w, a + done, k)) return done ? (i64)done : -EFAULT; T.ow += (u32)k; done += k; } return done ? (i64)done : WAITS(f);
    case F_SOUND: return snd_write(f, a, n);
    case F_PIPE: if (f->sub & 1) return -EBADF; if (!f->p->readers) { sig_to(cur, 13); return -EPIPE; } k = f->p->cap - f->p->n; if (!k || (n <= 4096 && k < n)) return WAITS(f); return pipe_put(f->p, a, n);
    case F_SOCK: return sk_io(f, a, n, 1);
    case F_EVENT: { u64 x; if (n < 8) return -EINVAL; if (!GET(x, a)) return -EFAULT; if (x > ~1ULL - f->a) return WAITS(f); f->a += x; f->ntext++; lx_poke(&f->at); return 8; }
    } (void)b; return -EINVAL;
}
static i64 vec(File *f, u64 v, int n, i64 at, int write) {                   /* readv, writev: what has moved counts, even when a later part would have to wait */
    i64 done = 0; int i; if (n < 0 || n > 1024) return -EINVAL; for (i = 0; i < n; i++) { u64 x[2]; i64 r; if (!uget(cur->m, x, v + i * 16, 16)) return done ? done : -EFAULT; if (!x[1]) continue; r = write ? wr(f, x[0], x[1], at < 0 ? -1 : at + done) : rd(f, x[0], x[1], at < 0 ? -1 : at + done); if (r < 0) return done ? done : r; done += r; if (r < (i64)x[1]) break; } return done;
}

/* ---- how something is described ---- */
typedef struct { u64 dev, ino, nlink; u32 mode, uid, gid, pad; u64 rdev; i64 size, blksize, blocks; i64 at, atn, mt, mtn, ct, ctn, un[3]; } Stat;
static void stat_loc(const Loc *l, Stat *s) { static const u32 k[] = { 0, 0040000, 0100000, 0120000, 0060000, 0020000, 0010000, 0140000 }; memset(s, 0, sizeof *s); s->dev = l->where; s->ino = l->no ? l->no : 1; s->nlink = l->type == 1 ? 2 : 1; s->mode = k[l->type] | (l->mode & 07777); s->uid = s->gid = l->where == L_HOME || l->where == L_MEM || l->where == L_PROC ? 1000 : 0; s->size = (i64)l->size; s->blksize = 4096; s->blocks = (s->size + 511) / 512; s->at = s->mt = s->ct = l->mtime; if (l->type == 5) s->rdev = strcmp(l->path, "/dev/tty") ? 0x103 : 0x500; }
static int stat_file(File *f, Stat *s) { Loc l; if (f->node) { memset(&l, 0, sizeof l); l.where = f->node->kind == N_IMG ? L_IMG : f->node->kind == N_HOME ? L_HOME : L_MEM; l.type = 2; l.size = f->node->size; l.no = f->node->no; l.mtime = f->node->mtime; l.mode = f->node->mode; stat_loc(&l, s); return 0; } if (f->path && f->kind != F_TTY && !lx_find(&l, f->path, 0)) { stat_loc(&l, s); return 0; } memset(s, 0, sizeof *s); s->nlink = 1; s->blksize = 4096; s->uid = s->gid = 1000; s->ino = 77; s->mode = f->kind == F_TTY ? 0020620 : f->kind == F_PIPE ? 0010600 : f->kind == F_SOCK ? 0140777 : 0600; if (f->kind == F_TTY) s->rdev = 0x8800, s->ino = 3; return 0; }
static i64 do_stat(int fd, u64 path, u64 out, int flags, int x) {
    char p[2048]; Stat s; int r = path || !(flags & 0x1000) ? path_at(fd, path, p, sizeof p, flags & 0x1000) : 1; File *f; Loc l; if (r < 0) return r; if (r) { if (!(f = fd_of(fd))) return -EBADF; stat_file(f, &s); } else { if ((r = lx_find(&l, p, flags & 0x100 ? 0 : 1))) return r; stat_loc(&l, &s); }
    if (!x) return PUT(out, s) ? 0 : -EFAULT; { u32 b[64]; memset(b, 0, sizeof b); b[0] = 0x7FF; b[1] = 4096; b[4] = (u32)s.nlink; b[5] = s.uid; b[6] = s.gid; *(u16 *)&b[7] = (u16)s.mode; *(u64 *)&b[8] = s.ino; *(i64 *)&b[10] = s.size; *(i64 *)&b[12] = s.blocks; *(i64 *)&b[16] = *(i64 *)&b[20] = *(i64 *)&b[24] = *(i64 *)&b[28] = s.mt; b[32] = (u32)(s.rdev >> 8); b[33] = (u32)s.rdev & 255; b[35] = (u32)s.dev; return PUT(out, b) ? 0 : -EFAULT; }
}
static i64 dents(File *f, u64 a, u64 n) { u64 o = 0; int r; if (f->kind != F_DIR) return -ENOTDIR; if ((r = lx_list(f))) return r; while (f->pos < (u64)f->nent) { static const u8 ty[] = { 0, 4, 8, 10, 6, 2, 1, 12 }; Ent *e = &f->ent[f->pos]; u8 b[1100]; int k = (int)strlen(e->name), l = (19 + k + 1 + 7) & ~7; if (o + l > n) { if (!o) return -EINVAL; break; } memset(b, 0, sizeof b); *(u64 *)b = e->no; *(u64 *)(b + 8) = f->pos + 1; *(u16 *)(b + 16) = (u16)l; b[18] = ty[e->type]; memcpy(b + 19, e->name, k); if (!uput(cur->m, a + o, b, l)) return -EFAULT; o += l; f->pos++; } return (i64)o; }

/* ---- /proc ---- */
static Th *proc_th(const char *p, const char **rest) { int n = 0; const char *q; Th *t; p += 5; if (*p != '/') return 0; p++; if (!strncmp(p, "self", 4) && (!p[4] || p[4] == '/')) t = th_of(cur->pid), q = p + 4; else if (!strncmp(p, "thread-self", 11)) t = cur, q = p + 11; else { for (q = p; *q >= '0' && *q <= '9'; q++) n = n * 10 + *q - '0'; if (q == p || (*q && *q != '/')) return 0; t = th_of(n); } if (*q == '/') q++; *rest = q; return t; }
static const char *const pfiles[] = { "cpuinfo", "filesystems", "loadavg", "meminfo", "mounts", "stat", "uptime", "version", "sys/kernel/osrelease", "sys/kernel/pid_max", "sys/vm/overcommit_memory", "sys/kernel/random/boot_id", "sys/fs/pipe-max-size", 0 };
/* sildenOS' own log, only for reading, and not for Firefox (view): so Claude Code on this PC can see what went wrong */
static const char *const sfiles[] = { "log", "last", "crash", "wifi", 0 }; static int may_log(void) { return cur && !job[cur->job].view; } char *log_copy(const char *w), *wifi_logged(void);
 static const char *const tfiles[] = { "cmdline", "comm", "environ", "maps", "smaps", "mounts", "mountinfo", "stat", "statm", "status", "cgroup", "oom_score_adj", 0 };
static int is_in(const char *const *l, const char *s) { int i; for (i = 0; l[i]; i++) if (!strcmp(l[i], s)) return 1; return 0; }
int procfs_type(const char *p) { const char *r; Th *t; if (!strncmp(p, "/proc/sildenos", 14) && (!p[14] || p[14] == '/')) return !may_log() ? 0 : !p[14] ? 1 : is_in(sfiles, p + 15) ? 2 : 0; if (!strcmp(p, "/proc") || !strcmp(p, "/proc/sys") || !strcmp(p, "/proc/sys/kernel") || !strcmp(p, "/proc/sys/vm") || !strcmp(p, "/proc/sys/fs") || !strcmp(p, "/proc/sys/kernel/random")) return 1; if (!strcmp(p, "/proc/self") || !strcmp(p, "/proc/thread-self")) return 3; if ((t = proc_th(p, &r))) { if (!*r || !strcmp(r, "fd") || !strcmp(r, "task") || !strcmp(r, "fdinfo")) return 1; if (!strcmp(r, "exe") || !strcmp(r, "cwd") || !strcmp(r, "root")) return 3; if (!strncmp(r, "fd/", 3)) { int n = atoi(r + 3); Th *q = t->fd ? t : cur; return q->fd && n >= 0 && n < q->fd->n && q->fd->f[n] ? 3 : 0; } if (!strncmp(r, "task/", 5)) return strchr(r + 5, '/') ? 2 : 1; return is_in(tfiles, r) ? 2 : 0; } return is_in(pfiles, p + 6) ? 2 : 0; }
int procfs_link(const char *p, char *o, int cap) { const char *r; Th *t; if (!strcmp(p, "/proc/self")) return snprintf(o, cap, "/proc/%d", cur->pid); if (!strcmp(p, "/proc/thread-self")) return snprintf(o, cap, "/proc/%d", cur->tid); if (!(t = proc_th(p, &r))) return -ENOENT; if (!strcmp(r, "exe")) return snprintf(o, cap, "%s", t->exe ? t->exe : ""); if (!strcmp(r, "root")) return snprintf(o, cap, "/"); if (!strcmp(r, "cwd")) return snprintf(o, cap, "%s", t->f ? t->f->cwd : "/"); if (!strncmp(r, "fd/", 3)) { int n = atoi(r + 3); Th *q = t->fd ? t : cur; File *f = q->fd && n >= 0 && n < q->fd->n ? q->fd->f[n] : 0; if (!f) return -ENOENT; if (f->path) return snprintf(o, cap, "%s", f->path); return snprintf(o, cap, f->kind == F_TTY ? "/dev/tty" : f->kind == F_PIPE ? "pipe:[%d]" : f->kind == F_SOCK ? "socket:[%d]" : "anon_inode:[%d]", n); } return -ENOENT; }
int procfs_list(const char *p, Ent **e) { int n = 0, i, k; const char *r; Th *t; Ent *o = calloc(NTH + 1100, sizeof *o); *e = o; if (!o) return 0; if (!strcmp(p, "/proc")) { for (i = 0; i < nth; i++) if (th[i] && th[i]->tid == th[i]->pid) snprintf(o[n].name, 20, "%d", th[i]->pid), o[n++].type = 1; strcpy(o[n].name, "self"); o[n++].type = 3; for (i = 0; pfiles[i]; i++) if (!strchr(pfiles[i], '/')) strcpy(o[n].name, pfiles[i]), o[n++].type = 2; strcpy(o[n].name, "sys"); o[n++].type = 1; if (may_log()) strcpy(o[n].name, "sildenos"), o[n++].type = 1; } else if (!strcmp(p, "/proc/sildenos")) { for (i = 0; sfiles[i] && may_log(); i++) strcpy(o[n].name, sfiles[i]), o[n++].type = 2; } else if ((t = proc_th(p, &r))) { if (!*r) { for (i = 0; tfiles[i]; i++) strcpy(o[n].name, tfiles[i]), o[n++].type = 2; strcpy(o[n].name, "exe"); o[n++].type = 3; strcpy(o[n].name, "cwd"); o[n++].type = 3; strcpy(o[n].name, "fd"); o[n++].type = 1; strcpy(o[n].name, "task"); o[n++].type = 1; } else if (!strncmp(r, "fd", 2) && t->fd) { for (k = 0; k < t->fd->n; k++) if (t->fd->f[k]) snprintf(o[n].name, 20, "%d", k), o[n++].type = 3; } else if (!strcmp(r, "task")) for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == t->pid && th[i]->state != 3) snprintf(o[n].name, 20, "%d", th[i]->tid), o[n++].type = 1; } return n; }
/* memory as it is: what is free, all, the swap space, and what is free of that. pager.c keeps some of it free, so that Firefox does not think it has to throw its tabs away as long as there is swap space */
static u64 lx_mem(u64 *all, u64 *s, u64 *sf) { int k = sw.on && !sw.bad; *all = sys.mem_total; *s = k ? (u64)sw.lim << 20 : 0; *sf = k ? *s - (u64)sw.used * 4096 : 0; return mem_left() + (u64)pg_left() * 4096 + pg_spare(); }
char *procfs_text(const char *p, int *len) {
    if (!strncmp(p, "/proc/sildenos/", 15)) { char *l = p[15] == 'w' ? wifi_logged() : log_copy(p + 15); *len = l ? (int)strlen(l) : 0; return l; }
    int cap = 65536, n = 0, i; char *b; const char *r = 0; Th *t = proc_th(p, &r); u64 up = now_ns(); if (t && t->m && !strcmp(r, "maps")) cap = t->m->nv * 220 + 1024; if (!(b = malloc(cap))) return 0;
#define P(...) n += snprintf(b + n, cap - n, __VA_ARGS__)
    if (t) { u64 vm = 0; if (!strncmp(r, "task/", 5)) { r += 5; while (*r && *r != '/') r++; if (*r) r++; } if (t->m) for (i = 0; i < t->m->nv; i++) vm += t->m->v[i].e - t->m->v[i].s;
        if (!strcmp(r, "maps") || !strcmp(r, "smaps")) { if (t->m) for (i = 0; i < t->m->nv; i++) { Vma *v = &t->m->v[i]; P("%012llx-%012llx %c%c%c%c %08llx 00:00 %llu %*s%s\n", v->s, v->e, v->prot & 1 ? 'r' : '-', v->prot & 2 ? 'w' : '-', v->prot & 4 ? 'x' : '-', v->flags & 1 ? 's' : 'p', v->off, v->node ? v->node->no : 0, 20, "", v->flags & 2 ? "[stack]" : v->s >= t->m->brk0 && v->e <= UP(t->m->brk) && t->m->brk ? "[heap]" : ""); if (n > cap - 300) break; } }
        else if (!strcmp(r, "cmdline")) { if (t->args) memcpy(b, t->args, n = t->nargs > cap ? cap : t->nargs); } else if (!strcmp(r, "comm")) P("%s\n", t->name); else if (!strcmp(r, "environ")); else if (!strcmp(r, "cgroup")) P("0::/\n"); else if (!strcmp(r, "oom_score_adj")) P("0\n"); else if (!strcmp(r, "mounts") || !strcmp(r, "mountinfo")) goto mounts;
        else if (!strcmp(r, "stat")) P("%d (%s) %c %d %d %d 34816 %d 0 0 0 0 0 %llu 0 0 0 20 0 1 0 %llu %llu %llu 18446744073709551615 0 0 0 0 0 0 0 0 0 0 0 0 17 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n", t->pid, t->name, t->state == 3 ? 'Z' : t->state == 2 ? 'S' : 'R', t->ppid, t->pgid, t->sid, T.fgpg, t->ns / 10000000, t->start / 10000000, vm, t->m ? t->m->pages : 0);
        else if (!strcmp(r, "statm")) P("%llu %llu 0 0 0 0 0\n", vm / PG, t->m ? t->m->pages : 0); else if (!strcmp(r, "status")) { int k = 0; for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == t->pid) k++; P("Name:\t%s\nUmask:\t0022\nState:\t%s\nTgid:\t%d\nPid:\t%d\nPPid:\t%d\nTracerPid:\t0\nUid:\t1000\t1000\t1000\t1000\nGid:\t1000\t1000\t1000\t1000\nVmSize:\t%llu kB\nVmRSS:\t%llu kB\nThreads:\t%d\nCpus_allowed_list:\t0-7\n", t->name, t->state == 3 ? "Z (zombie)" : t->state == 2 ? "S (sleeping)" : "R (running)", t->pid, t->pid, t->ppid, vm / 1024, t->m ? t->m->pages * 4 : 0, k); } }
    else if (!strcmp(p, "/proc/meminfo")) { u64 all, s, sf, f = lx_mem(&all, &s, &sf); P("MemTotal:       %llu kB\nMemFree:        %llu kB\nMemAvailable:   %llu kB\nBuffers:        0 kB\nCached:         0 kB\nSwapTotal:      %llu kB\nSwapFree:       %llu kB\n", all / 1024, f / 1024, f / 1024, s / 1024, sf / 1024); }
    else if (!strcmp(p, "/proc/cpuinfo")) for (i = 0; i < CORES; i++) P("processor\t: %d\nvendor_id\t: AuthenticAMD\nmodel name\t: %s\ncpu MHz\t\t: %llu.000\ncpu cores\t: 8\nflags\t\t: fpu sse sse2 ssse3 sse4_1 sse4_2 cx16 popcnt\n\n", i, sys.cpu, tsc_ms() / 1000);
    else if (!strcmp(p, "/proc/stat")) P("cpu  0 0 0 %llu 0 0 0 0 0 0\ncpu0 0 0 0 %llu 0 0 0 0 0 0\nbtime %lld\n", up / 10000000, up / 10000000, lx_wall0 / 1000); else if (!strcmp(p, "/proc/uptime")) P("%llu.%02llu 0.00\n", up / 1000000000, up / 10000000 % 100); else if (!strcmp(p, "/proc/loadavg")) P("0.00 0.00 0.00 1/1 %d\n", ntid);
    else if (!strcmp(p, "/proc/version")) P("Linux version 6.1.0 (sildenOS %s)\n", OS_VERSION); else if (!strcmp(p, "/proc/filesystems")) P("nodev\tproc\nnodev\ttmpfs\n"); else if (!strcmp(p, "/proc/mounts")) { mounts: P("system / squashfs ro 0 0\nhome /home stdfs rw 0 0\ntmpfs /tmp tmpfs rw 0 0\nproc /proc proc rw 0 0\n"); }
    else if (strstr(p, "osrelease")) P("6.1.0\n"); else if (strstr(p, "pid_max")) P("4194304\n"); else if (strstr(p, "pipe-max")) P("1048576\n"); else if (strstr(p, "boot_id")) P("00000000-0000-4000-8000-%012llx\n", (u64)lx_wall0); else P("0\n");
#undef P
    *len = n < cap ? n : cap; return b;
}

/* ---- waiting for each other ---- */
/* a number that others may change at the same moment: read in one go, and changed only if nobody was faster */
u32 cas32_(volatile u32 *p, u32 old, u32 nw); asm(".text\n.globl cas32_\ncas32_:\n mov %edx,%eax\n .byte 0xf0,0x44,0x0f,0xb1,0x01\n ret\n");
static volatile u32 *word_at(Mm *m, u64 a, int write) { u64 *t; if (a & 3 || a >= UTOP) return 0; t = mm_pte(m, a, 0); if (!t || (*t & 5) != 5 || (write && !(*t & 2))) { if (!mm_fault(m, a, write, 0)) return 0; t = mm_pte(m, a, 0); if (!t || (*t & 5) != 5) return 0; } *t |= write ? 0x60 : 0x20; return (volatile u32 *)((*t & 0x000FFFFFFFFFF000ULL) + (a & 4095)); }
static u64 futex_key(Mm *m, u64 a) { u64 *t; if (!word_at(m, a, 0)) return 0; { Vma *v = mm_at(m, a); if (v && v->flags & 1 && (t = mm_pte(m, a, 0))) return (*t & 0x000FFFFFFFFFF000ULL) | (a & 4095) | 1; } return (u64)m ^ a << 1; }
static int futex_wake(Mm *m, u64 a, int n, u32 bits) { u64 k = futex_key(m, a); int i, c = 0; if (!k) return 0; for (i = 0; i < nth && c < n; i++) if (th[i] && th[i]->state == 2 && th[i]->key == k && !th[i]->woken && th[i]->bits & bits) th[i]->woken = 1, th[i]->state = 1, ready_(th[i]), c++; return c; }
/* a time to wait until: rel: from now on; real: by the clock on the wall; otherwise by CLOCK_MONOTONIC, which programs see one second ahead of now_ns (clock_of) */
static int deadline(u64 a, int rel, int real) { i64 t[2]; if (cur->first) { if (!a) { cur->until = 0; return 0; } if (!GET(t, a)) return -EFAULT; if (t[0] < 0 || (u64)t[1] > 999999999) return -EINVAL; { u64 n = t[0] > 4000000000LL ? 1ULL << 62 : (u64)t[0] * 1000000000 + t[1]; if (rel) n += now_ns(); else if (real) { u64 w = (u64)lx_wall0 * 1000000; n = n > w ? n - w : 1; } else n = n > 1000000000 ? n - 1000000000 : 1; cur->until = n ? n : 1; } } return 0; }
static int late(void) { return cur->until && now_ns() >= cur->until; }
static i64 futex(u64 a, int op, u32 val, u64 tm, u64 b, u32 v3) {
    int o = op & 127, r; u32 x; u64 k;
    switch (o) {
    case 0: case 9: if ((r = deadline(tm, !o, op & 256))) return r; if (cur->first) { volatile u32 *w = word_at(cur->m, a, 0); if (!w) return -EFAULT; x = *w; if (x != val) return -EAGAIN; cur->key = futex_key(cur->m, a); cur->woken = 0; cur->bits = o ? v3 : ~0u; if (!cur->key) return -EFAULT; if (late()) { cur->key = 0; return -ETIMEDOUT; } return BLOCK; } if (cur->woken) { cur->key = 0; cur->woken = 0; return 0; } if (late()) { cur->key = 0; return -ETIMEDOUT; } return BLOCK;
    case 1: return futex_wake(cur->m, a, (int)val, ~0u); case 10: return futex_wake(cur->m, a, (int)val, v3);
    case 3: case 4: { u64 kb; int i, c, mv = 0; if (o == 4) { if (!GET(x, a)) return -EFAULT; if (x != v3) return -EAGAIN; } k = futex_key(cur->m, a); kb = futex_key(cur->m, b); if (!k || !kb) return -EFAULT; c = futex_wake(cur->m, a, (int)val, ~0u); for (i = 0; i < nth && mv < (int)tm; i++) if (th[i] && th[i]->state == 2 && th[i]->key == k && !th[i]->woken) th[i]->key = kb, mv++; return c + mv; }
    case 5: { u32 old, arg = v3 >> 12 & 0xFFF, cmp = v3 & 0xFFF; int c, f = v3 >> 28 & 15, q = v3 >> 24 & 15, y; if (f & 8) arg = 1u << (arg & 31), f &= 7; volatile u32 *w = word_at(cur->m, b, 1); if (!w) return -EFAULT; do { old = *w; x = f == 0 ? arg : f == 1 ? old + arg : f == 2 ? old | arg : f == 3 ? old & ~arg : old ^ arg; } while (cas32_(w, old, x) != old); c = futex_wake(cur->m, a, (int)val, ~0u); y = q == 0 ? old == cmp : q == 1 ? old != cmp : q == 2 ? (int)old < (int)cmp : q == 3 ? (int)old <= (int)cmp : q == 4 ? (int)old > (int)cmp : (int)old >= (int)cmp; if (y) c += futex_wake(cur->m, b, (int)tm, ~0u); return c; }
    } return -ENOSYS;
}
static i64 do_poll(u64 a, u32 n) { u32 i; int c = 0; if (n > NFD) return -EINVAL; for (i = 0; i < n; i++) { struct { int fd; i16 ev, rev; } p; File *f; if (!uget(cur->m, &p, a + i * 8, 8)) return -EFAULT; p.rev = 0; if (p.fd >= 0) { f = fd_of(p.fd); if (!f) p.rev = 32; else { int r; if (f->kind == F_MIC && p.ev & 65) mic_here(); r = ready(f); if (r & 1) r |= 64; if (r & 4) r |= 256; p.rev = (i16)(r & (p.ev | 24)); } } if (p.rev) c++; if (!uput(cur->m, a + i * 8 + 6, &p.rev, 2)) return -EFAULT; } if (c) return c; return late() ? 0 : BLOCK; }
static i64 do_select(int n, u64 r, u64 w, u64 e) { u64 in[3][16], out[3][16], a[3]; int i, k, c = 0, by; if (n < 0 || n > NFD) return -EINVAL; by = (n + 63) / 64 * 8; a[0] = r; a[1] = w; a[2] = e; memset(in, 0, sizeof in); memset(out, 0, sizeof out); for (k = 0; k < 3; k++) if (a[k] && !uget(cur->m, in[k], a[k], by)) return -EFAULT; for (i = 0; i < n; i++) { int q = 0; File *f; for (k = 0; k < 3; k++) q |= (int)(in[k][i / 64] >> i % 64 & 1) << k; if (!q) continue; if (!(f = fd_of(i))) return -EBADF; { int y = ready(f); if (q & 1 && y & 17) out[0][i / 64] |= 1ULL << i % 64, c++; if (q & 2 && y & 12) out[1][i / 64] |= 1ULL << i % 64, c++; } } if (!c && !late()) return BLOCK; for (k = 0; k < 3; k++) if (a[k] && !uput(cur->m, a[k], out[k], by)) return -EFAULT; return c; }
typedef struct { int n, cap; struct { File *f; int fd; u32 ev; u64 data; u32 last, stamp; } *e; } Epoll;      /* a file that is closed leaves it by itself: what is watched is looked up again by its number */
/* changes whenever something new has come: who asked to be told once (EPOLLET) is told again then */
static u32 stamp(File *f) { return f->kind == F_PIPE ? f->p->moved : f->kind == F_SOCK ? sk_stamp(f) : f->kind == F_EVENT ? (u32)f->ntext : 0; }
static u32 ep_look(Epoll *p, int i) { File *f = fd_of(p->e[i].fd); int r; if (f != p->e[i].f) { p->e[i] = p->e[--p->n]; return ~0u; } r = ready(f); if (r & 1) r |= 64; if (r & 4) r |= 256; if (r & 16) r |= 0x2000; return (u32)r & (p->e[i].ev | 24); }
int ep_any(File *f) { Epoll *p = f->x; int i; for (i = 0; i < p->n; i++) { u32 r = ep_look(p, i); if (r == ~0u) i--; else if (r) return 1; } return 0; }
static i64 ep_wait(File *f, u64 a, int max) { Epoll *p = f->x; int i, c = 0; if (f->kind != F_EPOLL || max < 1) return -EINVAL; for (i = 0; i < p->n && c < max; i++) { u32 r = ep_look(p, i), had; u8 b[12]; if (r == ~0u) { i--; continue; } had = p->e[i].last; p->e[i].last = r; { u32 s = stamp(p->e[i].f); if (p->e[i].ev >> 31 && s == p->e[i].stamp) r &= ~had; p->e[i].stamp = s; } if (!r) continue; *(u32 *)b = r; *(u64 *)(b + 4) = p->e[i].data; if (!uput(cur->m, a + c * 12, b, 12)) return -EFAULT; if (p->e[i].ev >> 30 & 1) p->e[i].ev = 0; c++; } if (c) return c; return late() ? 0 : BLOCK; }
static i64 ep_ctl(File *f, int op, int fd, u64 a) { Epoll *p = f->x; File *g = fd_of(fd); u8 b[12]; int i; if (f->kind != F_EPOLL) return -EINVAL; if (!g) return -EBADF; if (g->kind == F_NODE || g->kind == F_DIR) return -EPERM; for (i = 0; i < p->n && (p->e[i].fd != fd || p->e[i].f != g); i++); if (op == 2) { if (i == p->n) return -ENOENT; p->e[i] = p->e[--p->n]; return 0; } lx_poke(&f->at); if (!uget(cur->m, b, a, 12)) return -EFAULT; if (op == 1) { if (i < p->n) return -EEXIST; if (p->n == p->cap) { void *q = realloc(p->e, (p->cap + 32) * sizeof *p->e); if (!q) return -ENOMEM; p->e = q; p->cap += 32; } p->n++; } else if (i == p->n) return -ENOENT; p->e[i].f = g; p->e[i].fd = fd; p->e[i].ev = *(u32 *)b; p->e[i].data = *(u64 *)(b + 4); p->e[i].last = 0; p->e[i].stamp = stamp(g) - 1; return 0; }

/* ---- processes ---- */
static i64 lx_clone(u64 flags, u64 stack, u64 ptid, u64 ctid, u64 tls) {
    Th *p = cur, *t; u32 id; if (flags & 0x10000 && !(flags & 0x800 && flags & 0x100)) return -EINVAL; if (flags & 0x7E020000) return -EPERM; if (!(t = th_new())) return -EAGAIN; id = t->tid;      /* no namespaces */
    if (flags & 0x100) t->m = p->m, t->m->refs++; else if (!(t->m = mm_copy(p->m))) { th_free(t); return -ENOMEM; }
    if (flags & 0x400) t->fd = p->fd, t->fd->refs++; else { int i; if (!(t->fd = malloc(sizeof *t->fd))) { mm_free(t->m); th_free(t); return -ENOMEM; } *t->fd = *p->fd; t->fd->refs = 1; for (i = 0; i < t->fd->n; i++) if (t->fd->f[i]) t->fd->f[i]->refs++; }
    if (flags & 0x800) t->sg = p->sg, t->sg->refs++; else { t->sg = malloc(sizeof *t->sg); *t->sg = *p->sg; t->sg->refs = 1; } if (flags & 0x200) t->f = p->f, t->f->refs++; else { t->f = malloc(sizeof *t->f); *t->f = *p->f; t->f->refs = 1; }
    t->pid = flags & 0x10000 ? p->pid : t->tid; t->ppid = flags & 0x10000 ? p->ppid : flags & 0x8000 ? p->ppid : p->pid; t->pgid = p->pgid; t->sid = p->sid; t->c = p->c; t->c.rax = 0; if (stack) t->c.rsp = stack; memcpy(t->fpu, p->fpu, sizeof t->fpu); t->fs = flags & 0x80000 ? tls : p->fs; t->gs = p->gs; t->seg = p->seg; if (flags & 0x80000) t->seg.fs = 0; t->mask = p->mask; if (p->haswas) t->mask = p->was; t->sys = -1; if (!(flags & 0x100) || flags & 0x4000) t->alt = p->alt, t->altn = p->altn; memcpy(t->name, p->name, 16); t->exe = p->exe ? strdup(p->exe) : 0; if (p->args && (t->args = malloc(p->nargs + 1))) memcpy(t->args, p->args, t->nargs = p->nargs);
    if (flags & 0x100000) PUT(ptid, id); if (flags & 0x1000000) uput(t->m, ctid, &id, 4); if (flags & 0x200000) t->clear = ctid; if (flags & 0x4000) t->vfork_of = p->tid, p->woken = 0; ready_(t); return id;
}
static void vfork_done(Th *t) { Th *p; if (t->vfork_of && (p = th_of(t->vfork_of))) p->woken = 1, ready_(p); t->vfork_of = 0; }
static i64 strs_from(Strs *s, u64 list) { char *t; i64 r = 0; u64 a; if (!list) return 0; if (!(t = malloc(131072))) return -ENOMEM; for (;; list += 8) { if (!GET(a, list)) { r = -EFAULT; break; } if (!a) break; if ((r = ustr(cur->m, t, a, 131072)) < 0) { r = -E2BIG; break; } r = 0; if (!str_add(s, t)) { r = -E2BIG; break; } } free(t); return r; }
static i64 lx_exec(int fd, u64 path, u64 av, u64 ev, int flags) {
    char p[2048]; Strs a, e; i64 r = path_at(fd, path, p, sizeof p, flags & 0x1000); int i; if (r < 0) return r; memset(&a, 0, sizeof a); memset(&e, 0, sizeof e); if ((r = strs_from(&a, av)) || (r = strs_from(&e, ev))) goto out; if (!a.n) str_add(&a, p);
    r = program(cur, p, &a, &e, 0); if (r) goto out; for (i = 0; i < nth; i++) if (th[i] && th[i] != cur && th[i]->pid == cur->pid && th[i]->tid != cur->pid) th_gone(th[i], 0);
    if (cur->tid != cur->pid) { Th *l = th_of(cur->pid); int me = cur->tid; if (l) l->tid = me; cur->tid = cur->pid; if (l) { if (l->state == 3) th_free(l); else th_gone(l, 0); } gone = 0; }      /* a thread that is not the first one: it takes that one's number */
    if (cur->fd->refs > 1) { Fds *n = malloc(sizeof *n); *n = *cur->fd; n->refs = 1; cur->fd->refs--; cur->fd = n; for (i = 0; i < n->n; i++) if (n->f[i]) n->f[i]->refs++; } for (i = 0; i < cur->fd->n; i++) if (cur->fd->f[i] && cur->fd->cloexec[i]) fd_close(i);
    if (cur->sg->refs > 1) { Sigs *n = malloc(sizeof *n); *n = *cur->sg; n->refs = 1; cur->sg->refs--; cur->sg = n; } for (i = 1; i < NSIG_; i++) if (cur->sg->h[i] > 1) cur->sg->h[i] = 0; vfork_done(cur);
out: free(a.s); free(e.s); return r;
}
static i64 lx_wait(int pid, u64 st, int opt, u64 ru, u64 info) {
    int i, have = 0; if (ru) { u64 z[18]; memset(z, 0, sizeof z); if (!PUT(ru, z)) return -EFAULT; }
    for (i = 0; i < nth; i++) { Th *t = th[i]; if (!t || t->tid != t->pid || t->ppid != cur->pid || (pid > 0 ? t->pid != pid : pid == 0 ? t->pgid != cur->pgid : pid < -1 ? t->pgid != -pid : 0)) continue; have = 1; if (t->state != 3 || t->exiting != 2) continue;
        { int id = t->pid, c = t->code; if (st && !PUT(st, c)) return -EFAULT; if (info) { int s[32]; memset(s, 0, sizeof s); s[0] = 17; s[2] = c & 127 ? 2 : 1; s[4] = id; s[5] = 1000; s[6] = c & 127 ? c & 127 : c >> 8; if (!PUT(info, s)) return -EFAULT; } if (!(opt & 0x1000000)) th_free(t); return info ? 0 : id; } }
    if (!have) return -ECHILD; if (opt & 1) { if (info) { int s[32]; memset(s, 0, sizeof s); PUT(info, s); } return 0; } return BLOCK;
}
static i64 lx_mmap(u64 a, u64 n, int prot, int fl, int fd, u64 off) {
    File *f = 0; Node *nd = 0; int sh = (fl & 15) == 1 || (fl & 15) == 3, own = 0; u64 r; if (!n || off & (PG - 1)) return -EINVAL; if (n > UTOP) return -ENOMEM; n = UP(n); if (fl & 0x100010 && a & (PG - 1)) return -EINVAL; if (!(fl & 0x100010)) a &= ~(PG - 1);
    if (!(fl & 0x20)) { if (!(f = fd_of(fd))) return -EBADF; if (f->kind == F_ZERO); else if (f->kind != F_NODE) return -19; else { if (sh && prot & 2 && (f->flags & 3) != 2) return -EACCES; if (sh && prot & 2 && f->node->seals & 24) return -EPERM; nd = f->node; } } if (!nd && sh) { if (!(nd = mem_node())) return -ENOMEM; nd->size = n; own = 1; off = 0; }
    if (a && !(fl & 0x100010)) { Mm *m = cur->m; int i, hit = a + n > UTOP || a < 0x10000; for (i = 0; !hit && i < m->nv; i++) if (m->v[i].s < a + n && m->v[i].e > a) hit = 1; if (hit) a = 0; } else if (fl & 0x100000 && a) { int i; for (i = 0; i < cur->m->nv; i++) if (cur->m->v[i].s < a + n && cur->m->v[i].e > a) return -EEXIST; }
    if (!a && fl & 0x100010) { if (own) node_put(nd); return -EPERM; } r = mm_map(cur->m, a, n, prot & 7, sh | (fl & 0x100 ? 2 : 0), nd, off); if (own) node_put(nd); return r ? (i64)r : -ENOMEM;
}
static i64 lx_mremap(u64 a, u64 n, u64 n2, int fl, u64 to) {
    Mm *m = cur->m; Vma *v, x; u64 b, i; mm_quiet(m); if (a & (PG - 1) || !n2 || (fl & 2 && (!(fl & 1) || !to || to & (PG - 1)))) return -EINVAL; if (n > UTOP || n2 > UTOP) return -ENOMEM; n = UP(n); n2 = UP(n2); if (fl & 2 && to < a + n && a < to + n2) return -EINVAL; if (!(v = mm_at(m, a)) || (n && v->e < a + n)) return -EFAULT; if (n2 <= n && !(fl & 2)) { if (n2 < n) mm_unmap(m, a + n2, a + n); return (i64)a; }
    if (!(fl & 2) && v->e == a + n && a + n2 <= UTOP && (v == &m->v[m->nv - 1] || v[1].s >= a + n2)) { v->e = a + n2; if (v->node && v->node->kind == N_MEM && v->flags & 1 && v->node->size < v->off + v->e - v->s) v->node->size = v->off + v->e - v->s; return (i64)a; } if (!(fl & 1)) return -ENOMEM;
    x = *v; if (x.node) x.node->refs++; b = mm_map(m, fl & 2 ? to : 0, n2, x.prot, x.flags | 4, x.node, x.off + a - x.s); if (x.node) node_put(x.node); if (!b) return -ENOMEM; for (i = 0; i < n && i < n2; i += PG) { u64 *p = mm_pte(m, a + i, 0), *q; if (!p || !*p) continue; if (!(q = mm_pte(m, b + i, 1))) return -ENOMEM; *q = *p; *p = 0; } if ((v = mm_at(m, b))) v->flags &= ~4; if (n && !(fl & 4)) mm_unmap(m, a, a + n); return (i64)b;
}
static i64 lx_ioctl(int fd, u32 q, u64 a) {
    File *f = fd_of(fd); int x; if (!f) return -EBADF; if (q == 0x5421) { if (!GET(x, a)) return -EFAULT; f->flags = x ? f->flags | 0x800 : f->flags & ~0x800; return 0; } if (q == 0x5451) { cur->fd->cloexec[fd] = 1; return 0; } if (q == 0x5450) { cur->fd->cloexec[fd] = 0; return 0; }
    if (q == 0x541B) { x = f->kind == F_TTY ? (int)(T.iw - T.ir) : f->kind == F_SOUND ? snd_left() : f->kind == F_MIC ? (int)(mic_at() - mic_r) * 2 : f->kind == F_SOCK ? sk_has(f) : f->p && f->sub & 1 ? f->p->n : f->kind == F_NODE ? (int)(f->node->size - f->pos) : -1; if (x < 0) return -ENOTTY; return PUT(a, x) ? 0 : -EFAULT; }
    if (f->kind != F_TTY) return -ENOTTY;
    switch (q) {
    case 0x5401: { struct { u32 f[4]; u8 line, cc[19]; } t; memset(&t, 0, sizeof t); t.f[0] = T.iflag; t.f[1] = T.oflag; t.f[2] = T.cflag; t.f[3] = T.lflag; memcpy(t.cc, T.cc, 19); return PUT(a, t) ? 0 : -EFAULT; }
    case 0x5402: case 0x5403: case 0x5404: { struct { u32 f[4]; u8 line, cc[19]; } t; if (!GET(t, a)) return -EFAULT; T.iflag = t.f[0]; T.oflag = t.f[1]; T.cflag = t.f[2]; memcpy(T.cc, t.cc, 19); T.lflag = t.f[3]; if (q == 0x5404) T.ir = T.iw; return 0; }
    case 0x5413: { u16 w[4]; w[0] = (u16)T.rows; w[1] = (u16)T.cols; w[2] = w[3] = 0; return PUT(a, w) ? 0 : -EFAULT; } case 0x5414: return 0;
    case 0x540F: x = T.fgpg; return PUT(a, x) ? 0 : -EFAULT; case 0x5410: if (!GET(x, a)) return -EFAULT; T.fgpg = x; return 0; case 0x540E: T.fgpg = cur->pgid; return 0; case 0x5429: x = cur->sid; return PUT(a, x) ? 0 : -EFAULT; case 0x5409: case 0x540A: case 0x5425: return 0; case 0x540B: T.ir = T.iw; return 0;
    } return -ENOTTY;
}
static i64 lx_seek(File *f, i64 o, int how) { i64 p; if (!f) return -EBADF; if (f->kind == F_DIR) { if (how || o < 0) return -EINVAL; f->pos = o; return o; } if (f->kind != F_NODE && f->kind != F_TEXT) return f->kind == F_ZERO || f->kind == F_NULL ? 0 : -ESPIPE; { i64 end = f->node ? (i64)f->node->size : f->ntext; if (how == 3) return o < end ? (f->pos = o) : -6; if (how == 4) return o < end ? (f->pos = end) : -6; p = how == 0 ? o : how == 1 ? (i64)f->pos + o : how == 2 ? end + o : -1; } if (p < 0) return -EINVAL; f->pos = p; return p; }
static i64 lx_dup(int a, int b, int fl) { File *f = fd_of(a); Fds *d = cur->fd; if (!f || b < 0 || b >= NFD) return -EBADF; if (a == b) return b; f->refs++; if (b < d->n && d->f[b]) { File *o = d->f[b]; d->f[b] = 0; lx_close(o); } while (d->n <= b) d->f[d->n] = 0, d->cloexec[d->n++] = 0; d->f[b] = f; d->cloexec[b] = fl != 0; return b; }
static i64 lx_pair(u64 out, int fl) { File *a = file_new(F_PIPE), *b = file_new(F_PIPE); Pipe *p = pipe_new(); int v[2]; if (!a || !b || !p) { free(a); free(b); if (p) free(p->b), free(p); return -ENOMEM; } a->p = b->p = p; a->flags = fl & 0x800; b->flags = (fl & 0x800) | 1; a->sub = 1; p->readers = p->writers = 1; if ((v[0] = fd_put(a, 0, fl & 0x80000)) < 0) { lx_close(b); return -EMFILE; } if ((v[1] = fd_put(b, 0, fl & 0x80000)) < 0) { fd_close(v[0]); return -EMFILE; } return PUT(out, v) ? 0 : -EFAULT; }
static void set_mask(u64 a) { u64 m; if (cur->first && a && GET(m, a)) { cur->was = cur->mask; cur->haswas = 1; cur->mask = m & ~(1ULL << 8 | 1ULL << 18); } }
static i64 clock_of(int id, i64 *t) { u64 n = now_ns(); if (id == 0 || id == 5 || id == 11) { i64 w = lx_wall0 * 1000000 + (i64)n; t[0] = w / 1000000000; t[1] = w % 1000000000; return 0; } if (id == 1 || id == 4 || id == 6 || id == 7) n += 1000000000; else if (id == 2 || id == 3 || id < 0) n = cur->ns; else return -EINVAL; t[0] = n / 1000000000; t[1] = n % 1000000000; return 0; }
static i64 statfs_(u64 a) { u64 b[15], all, fr = lx_free(&all); memset(b, 0, sizeof b); b[0] = 0x01021994; b[1] = 4096; b[2] = all / 4096; b[3] = b[4] = fr / 4096; b[5] = b[6] = 1 << 20; b[8] = 255; b[9] = 4096; return PUT(a, b) ? 0 : -EFAULT; }
#define PATH(fd, a, e) if ((r = path_at(fd, a, p, sizeof p, e)) < 0) return r
#define FD(x) if (!(f = fd_of((int)(x)))) return -EBADF
static i64 sys_(int nr, u64 a, u64 b, u64 c, u64 d, u64 e, u64 g) {
    char p[2048], p2[2048]; i64 r; File *f; Loc l;
    switch (nr) {
    case 0: FD(a); return rd(f, b, c, -1); case 1: FD(a); return wr(f, b, c, -1); case 17: FD(a); return f->kind == F_NODE || f->kind == F_TEXT ? rd(f, b, c, (i64)d) : -ESPIPE; case 18: FD(a); return f->kind == F_NODE ? wr(f, b, c, (i64)d) : -ESPIPE;
    case 19: FD(a); return vec(f, b, (int)c, -1, 0); case 20: FD(a); return vec(f, b, (int)c, -1, 1); case 295: FD(a); return vec(f, b, (int)c, (i64)d, 0); case 296: FD(a); return vec(f, b, (int)c, (i64)d, 1);
    case 2: e = d; d = c; c = b; b = a; a = (u64)-100; case 257: PATH((int)a, b, 0); if ((r = open_(p, (int)c, (int)d & ~cur->f->umask, &f))) return r; return fd_put(f, 0, c & 0x80000); case 85: PATH(-100, a, 0); if ((r = open_(p, 0x241, (int)b & ~cur->f->umask, &f))) return r; return fd_put(f, 0, 0);
    case 3: return fd_close((int)a); case 436: { int i; if ((int)a < 0) return -EINVAL; for (i = (int)a; i < cur->fd->n && (u32)i <= (u32)b; i++) if (cur->fd->f[i]) { if (c & 4) cur->fd->cloexec[i] = 1; else fd_close(i); } return 0; }
    case 4: return do_stat(-100, a, b, 0, 0); case 6: return do_stat(-100, a, b, 0x100, 0); case 5: FD(a); return do_stat((int)a, 0, b, 0x1000 | 0x2000, 0) == 0 ? 0 : -EFAULT; case 262: return do_stat((int)a, b, c, (int)d, 0); case 332: return do_stat((int)a, b, e, (int)c, 1);
    case 7: if (cur->first) cur->until = (int)c < 0 ? 0 : now_ns() + c * 1000000 + 1; return do_poll(a, (u32)b); case 271: if ((r = deadline(c, 1, 0))) return r; set_mask(d); return do_poll(a, (u32)b);
    case 23: if (cur->first && e) { i64 t[2]; if (!GET(t, e)) return -EFAULT; cur->until = now_ns() + t[0] * 1000000000 + t[1] * 1000 + 1; } return do_select((int)a, b, c, d); case 270: if ((r = deadline(e, 1, 0))) return r; if (g && cur->first) { u64 m; if (GET(m, g)) set_mask(m); } return do_select((int)a, b, c, d);
    case 8: return lx_seek(fd_of((int)a), (i64)b, (int)c); case 9: return lx_mmap(a, b, (int)c, (int)d, (int)e, g); case 10: if (a & (PG - 1)) return -EINVAL; if (!b) return 0; if (b > UTOP || a + UP(b) > UTOP || a + UP(b) < a) return -ENOMEM; return mm_protect(cur->m, a, a + UP(b), (int)c & 7) ? 0 : -ENOMEM; case 11: if (a & (PG - 1) || !b || a + UP(b) > UTOP || a + b < a) return -EINVAL; return mm_unmap(cur->m, a, a + UP(b)) ? 0 : -ENOMEM; case 25: return lx_mremap(a, b, c, (int)d, e);
    case 12: { Mm *m = cur->m; if (a < m->brk0 || a > m->brk0 + (64ULL << 30)) return (i64)m->brk; if (UP(a) > UP(m->brk)) { int i; for (i = 0; i < m->nv; i++) if (m->v[i].s < UP(a) && m->v[i].e > UP(m->brk)) return (i64)m->brk; if (!mm_map(m, UP(m->brk), UP(a) - UP(m->brk), 3, 0, 0, 0)) return (i64)m->brk; } else if (UP(a) < UP(m->brk)) mm_unmap(m, UP(a), UP(m->brk)); m->brk = a; return (i64)a; }
    case 13: { u64 s[4]; Sigs *k = cur->sg; if (a < 1 || a > 64 || ((a == 9 || a == 19) && b)) return -EINVAL; if (c) { s[0] = k->h[a]; s[1] = k->flags[a]; s[2] = k->rest[a]; s[3] = k->mask[a]; if (b) { u64 q[4]; if (!GET(q, b)) return -EFAULT; if (!PUT(c, s)) return -EFAULT; memcpy(s, q, 32); } else return PUT(c, s) ? 0 : -EFAULT; } else if (b && !GET(s, b)) return -EFAULT; if (b) k->h[a] = s[0], k->flags[a] = s[1], k->rest[a] = s[2], k->mask[a] = s[3]; return 0; }
    case 14: { u64 o = cur->mask, m; if (b) { if (!GET(m, b)) return -EFAULT; cur->mask = a == 0 ? o | m : a == 1 ? o & ~m : m; cur->mask &= ~(1ULL << 8 | 1ULL << 18); } if (c && !PUT(c, o)) return -EFAULT; return 0; } case 15: sig_return(cur); return (i64)cur->c.rax;
    case 127: return PUT(a, cur->pend) ? 0 : -EFAULT; case 34: return BLOCK; case 130: set_mask(a); return BLOCK; case 128: { u64 m; int i; if (cur->first && (r = deadline(c, 1, 0))) return r; if (!GET(m, a)) return -EFAULT; for (i = 1; i < 65; i++) if (cur->pend & m & 1ULL << (i - 1)) { cur->pend &= ~(1ULL << (i - 1)); if (b) { int s[32]; memset(s, 0, sizeof s); s[0] = i; PUT(b, s); } return i; } return late() ? -EAGAIN : BLOCK; }
    case 131: { u64 s[3]; if (b) { s[0] = cur->alt; s[1] = cur->altn ? 0 : 2; s[2] = cur->altn; if (!PUT(b, s)) return -EFAULT; } if (a) { if (!GET(s, a)) return -EFAULT; if (s[1] & 2) cur->alt = cur->altn = 0; else { if (s[2] < 2048) return -ENOMEM; cur->alt = s[0]; cur->altn = s[2]; } } return 0; }
    case 16: return lx_ioctl((int)a, (u32)b, c); case 21: c = b; b = a; a = (u64)-100; case 269: case 439: PATH((int)a, b, 0); if ((r = lx_find(&l, p, 1))) return r; if (c & 2 && strcmp(l.path, "/system/linux/data.img") && (l.where == L_IMG || (l.where == L_HOME && strncmp(l.path, "/home", 5)))) return -EROFS; if (c & 1 && l.type == 2 && !(l.mode & 0111)) return -EACCES; return 0;
    case 22: return lx_pair(a, 0); case 293: return lx_pair(a, (int)b);
    case 24: yield_ = 1; return 0; case 26: case 28: case 149: case 150: case 151: case 152: case 325: if (nr == 28 && (c == 4 || c == 9)) { Mm *m = cur->m; u64 x, z = a + UP(b); if (a & (PG - 1)) return -EINVAL; if (b > UTOP || z > UTOP || z < a) return -ENOMEM; mm_quiet(m); for (x = a; x < z; x += PG) { u64 *t = mm_pte(m, x, 0); Vma *v; if (!t) { x |= 0x1FF000; continue; } if (IS_SWAPPED(*t)) { pager_drop(SLOT_OF(*t)); *t = 0; continue; } if (!(*t & 1)) continue; if ((v = mm_at(m, x)) && v->flags & 1) continue; pg_free(*t & 0x000FFFFFFFFFF000ULL); *t = 0; m->pages -= m->pages != 0; } } return 0;
    case 27: { u64 i; u8 one; if (a & (PG - 1)) return -EINVAL; for (i = 0; i < UP(b) / PG; i++) { u64 *t; if (!mm_at(cur->m, a + i * PG)) return -ENOMEM; t = mm_pte(cur->m, a + i * PG, 0); one = t && *t & 1; if (!PUT(c + i, one)) return -EFAULT; } return 0; }
    case 32: FD(a); f->refs++; return fd_put(f, 0, 0); case 33: return lx_dup((int)a, (int)b, 0); case 292: if (a == b) return -EINVAL; return lx_dup((int)a, (int)b, c & 0x80000 ? 1 : 0);
    case 35: if ((r = deadline(a, 1, 0))) return r; return late() || !cur->until ? 0 : BLOCK; case 230: if ((r = deadline(c, !(b & 1), a == 0))) return r; return late() ? 0 : BLOCK;
    case 36: case 38: case 37: { u64 z[4]; if (nr == 37) { r = cur->waketime > now_ns() ? (i64)((cur->waketime - now_ns()) / 1000000000 + 1) : 0; cur->waketime = a ? now_ns() + a * 1000000000 : 0; return r; } memset(z, 0, sizeof z); if (nr == 38 && b) { if (!GET(z, b)) return -EFAULT; cur->waketime = z[2] | z[3] ? now_ns() + z[2] * 1000000000 + z[3] * 1000 : 0; } return 0; }
    case 39: return cur->pid; case 186: return cur->tid; case 110: return cur->ppid; case 102: case 104: case 107: case 108: return 1000; case 111: return cur->pgid; case 121: { Th *t = a ? th_of((int)a) : cur; return t ? t->pgid : -ESRCH; } case 124: { Th *t = a ? th_of((int)a) : cur; return t ? t->sid : -ESRCH; } case 109: { Th *t = a ? th_of((int)a) : th_of(cur->pid); int i, v; if (!t) return -ESRCH; v = b ? (int)b : t->pid; for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == t->pid) th[i]->pgid = v; return 0; } case 112: { int i; if (cur->pgid == cur->pid) return -EPERM; for (i = 0; i < nth; i++) if (th[i] && th[i]->pid == cur->pid) th[i]->pgid = th[i]->sid = cur->pid; return cur->pid; }
    case 105: case 106: case 113: case 114: case 116: case 117: case 119: return 0; case 115: { u32 v = 1000; if (!a) return 1; return PUT(b, v) ? 1 : -EFAULT; } case 118: case 120: { u32 v = 1000; return PUT(a, v) && PUT(b, v) && PUT(c, v) ? 0 : -EFAULT; }
    case 40: { File *o = fd_of((int)a), *i = fd_of((int)b); u64 off, done = 0; if (!o || !i) return -EBADF; if (i->kind != F_NODE || o->kind == F_NODE) return -EINVAL; if (c && !GET(off, c)) return -EFAULT; (void)done; return -EINVAL; }      /* programs then use read and write */
    case 56: if (cur->first) { r = lx_clone(a, b, c, d, e); if (r > 0 && a & 0x4000) { cur->bits = (u64)r; return BLOCK; } return r; } return cur->woken ? (cur->woken = 0, (i64)cur->bits) : BLOCK; case 57: return lx_clone(17, 0, 0, 0, 0); case 58: if (cur->first) { r = lx_clone(0x4111, 0, 0, 0, 0); if (r < 0) return r; cur->bits = (u64)r; return BLOCK; } return cur->woken ? (cur->woken = 0, (i64)cur->bits) : BLOCK;
    case 59: return lx_exec(-100, a, b, c, 0); case 322: return lx_exec((int)a, b, c, d, (int)e); case 61: return lx_wait((int)a, b, (int)c, d, 0); case 247: return lx_wait(a == 0 ? -1 : a == 1 ? (int)b : -(int)b, 0, (d & 1) | (d & 0x1000000), e, c);
    case 62: if ((int)a > 0) return sig_process((int)a, (int)b) ? 0 : -ESRCH; if (!a) return sig_group(cur->pgid, (int)b) ? 0 : -ESRCH; if ((int)a == -1) { int i; for (i = 0; i < nth; i++) if (th[i] && th[i]->tid == th[i]->pid && th[i]->pid != cur->pid) sig_process(th[i]->pid, (int)b); return 0; } return sig_group(-(int)a, (int)b) ? 0 : -ESRCH; case 200: c = b; b = a; case 234: { Th *t = th_of((int)b); if (!t || t->state == 3) return -ESRCH; if (c > 64) return -EINVAL; if (c) t->direct |= 1ULL << (c - 1), sig_to(t, (int)c); return 0; }
    case 63: { char u[6][65]; memset(u, 0, sizeof u); strcpy(u[0], "Linux"); strcpy(u[1], "sildenOS"); strcpy(u[2], "6.1.0"); snprintf(u[3], 65, "sildenOS %s", OS_VERSION); strcpy(u[4], "x86_64"); return PUT(a, u) ? 0 : -EFAULT; }
    case 133: case 259: { char p[1024]; Loc l; if ((r = ustr(cur->m, p, nr == 133 ? a : b, sizeof p)) < 0) return r; if (!strcmp(p, "/dev/mic")) return 0;      /* PulseAudio wants to have made it itself */
        return lx_find(&l, p, 0) ? -EPERM : -EEXIST; }
    case 72: FD(a); switch ((int)b) { case 0: case 1030: f->refs++; return fd_put(f, (int)c, b == 1030); case 1: return cur->fd->cloexec[(int)a]; case 2: cur->fd->cloexec[(int)a] = c & 1; return 0; case 3: return f->flags & ~0x80040; case 4: f->flags = (f->flags & ~0xC00) | ((int)c & 0xC00); return 0; case 5: case 6: case 7: case 36: case 37: case 38: if (b == 5 || b == 36) { i16 t = 2; PUT(c, t); } return 0; case 1031: case 1032: return f->p ? f->p->cap : -EBADF; case 1033: if (!f->node || f->node->kind != N_MEM) return -EINVAL; if (f->node->seals & 1) return -EPERM; f->node->seals |= (int)c & 31; return 0; case 1034: return f->node && f->node->kind == N_MEM ? f->node->seals : -EINVAL; case 8: case 9: case 10: case 11: return 0; } return -EINVAL;
    case 73: case 203: case 187: case 221: case 141: case 144: case 142: case 157: if (nr == 157) { if (a == 15) { char n[16]; if (!uget(cur->m, n, b, 16) && !ustr(cur->m, n, b, 16)) return -EFAULT; n[15] = 0; strcpy(cur->name, n); return 0; } if (a == 16) return uput(cur->m, b, cur->name, 16) ? 0 : -EFAULT; if (a == 3) return 1; if (a == 1 || a == 4 || a == 38 || a == 36 || a == 0x59616d61 || a == 29 || a == 0x53564d41) return 0; if (a == 39) return 0; if (a == 23) return b < 41 ? 0 : -EINVAL; return -EINVAL; } return 0;
    case 74: case 75: case 306: case 277: FD(a); return f->node ? lx_sync(f->node) : 0; case 162: return 0; case 76: PATH(-100, a, 0); if ((r = open_(p, 1, 0, &f))) return r; r = f->node ? lx_size(f->node, b) : -EINVAL; lx_close(f); return r; case 77: FD(a); return f->node && f->flags & 3 ? (b < f->node->size && f->node->seals & 2) || (b > f->node->size && f->node->seals & 4) ? -EPERM : lx_size(f->node, b) : -EINVAL; case 285: FD(a); if (!f->node) return -19; if (!(b & 1) && c + d > f->node->size) return lx_size(f->node, c + d); return b & ~1ULL ? -95 : 0;
    case 78: return -ENOSYS; case 217: FD(a); return dents(f, b, c); case 79: { int n = (int)strlen(cur->f->cwd) + 1; if ((u64)n > b) return -ERANGE; return uput(cur->m, a, cur->f->cwd, n) ? n : -EFAULT; } case 80: PATH(-100, a, 0); if ((r = lx_find(&l, p, 1))) return r; if (l.type != 1) return -ENOTDIR; strcpy(cur->f->cwd, l.path); return 0; case 81: FD(a); if (f->kind != F_DIR) return -ENOTDIR; if ((r = lx_find(&l, f->path, 1))) return r; strcpy(cur->f->cwd, l.path); return 0;
    case 82: d = b; b = a; a = c = (u64)-100; e = 0; case 264: if (nr == 264) e = 0; case 316: PATH((int)a, b, 0); if ((r = path_at((int)c, d, p2, sizeof p2, 0)) < 0) return r; if (e & 2) return -EINVAL; return lx_rename(p, p2, e & 1);
    case 83: c = b; b = a; a = (u64)-100; case 258: PATH((int)a, b, 0); if (!(r = lx_mkdir(p))) lx_mode(p, (int)c & 07777 & ~cur->f->umask); return r; case 84: PATH(-100, a, 0); return lx_unlink(p, 1); case 87: PATH(-100, a, 0); return lx_unlink(p, 0); case 263: PATH((int)a, b, 0); return lx_unlink(p, c & 0x200 ? 1 : 0); case 86: d = b; b = a; a = c = (u64)-100; case 265: PATH((int)a, b, 0); if ((r = path_at((int)c, d, p2, sizeof p2, 0)) < 0) return r; return lx_hard(p, p2); case 88: c = b; b = (u64)-100; case 266: if ((r = ustr(cur->m, p2, a, sizeof p2)) < 0) return r; PATH((int)b, c, 0); return lx_symlink(p2, p);
    case 89: d = c; c = b; b = a; a = (u64)-100; case 267: PATH((int)a, b, 1); if ((r = lx_find(&l, p, 0))) return r; if ((r = lx_link(&l, p2, sizeof p2)) < 0) return r; if ((u64)r > d) r = (i64)d; return uput(cur->m, c, p2, r) ? r : -EFAULT;
    case 90: case 91: case 92: case 93: case 94: case 260: case 268: case 452: case 132: case 235: case 261: case 280: if (nr == 90 || nr == 92 || nr == 94 || nr == 132 || nr == 235) { PATH(-100, a, 0); if ((r = lx_find(&l, p, 1))) return r; } else if ((nr == 268 || nr == 260 || nr == 280 || nr == 452) && b) { PATH((int)a, b, 1); if (!r && (r = lx_find(&l, p, 1))) return r; } else return 0; if (nr == 90 && l.where == L_MEM && !l.node) lx_mode(l.path, (int)b); if (nr == 268 && l.where == L_MEM && !l.node) lx_mode(l.path, (int)c); if (l.node) { if (nr == 90) l.node->mode = (u32)b & 07777; if (nr == 268 || nr == 452) l.node->mode = (u32)c & 07777; } return l.where == L_IMG ? -EROFS : 0;
    case 95: r = cur->f->umask; cur->f->umask = (int)a & 0777; return r; case 96: { i64 t[2]; clock_of(0, t); t[1] /= 1000; if (a && !PUT(a, t)) return -EFAULT; if (b) { u64 z = 0; PUT(b, z); } return 0; } case 201: { i64 t[2]; clock_of(0, t); if (a && !PUT(a, t[0])) return -EFAULT; return t[0]; } case 228: { i64 t[2]; if ((r = clock_of((int)a, t))) return r; return PUT(b, t) ? 0 : -EFAULT; } case 229: { i64 t[2]; t[0] = 0; t[1] = 1; return !b || PUT(b, t) ? 0 : -EFAULT; }
    case 97: case 302: { u64 z[2]; int k = nr == 97 ? (int)a : (int)b; u64 o = nr == 97 ? b : d; if (nr == 302 && !o) return 0; z[0] = z[1] = ~0ULL; if (k == 3) z[0] = 8 << 20; if (k == 7) z[0] = z[1] = NFD; if (k == 4) z[0] = 0; return PUT(o, z) ? 0 : -EFAULT; } case 160: return 0; case 98: { u64 z[18]; memset(z, 0, sizeof z); z[0] = cur->ns / 1000000000; z[1] = cur->ns / 1000 % 1000000; z[4] = cur->m->pages * 4; return PUT(b, z) ? 0 : -EFAULT; } case 100: { u64 z[4]; memset(z, 0, sizeof z); z[0] = cur->ns / 10000000; if (a && !PUT(a, z)) return -EFAULT; return (i64)(now_ns() / 10000000); }
    case 99: { u8 z[112]; u64 all, s, sf, fr = lx_mem(&all, &s, &sf); memset(z, 0, sizeof z); *(u64 *)z = now_ns() / 1000000000; *(u64 *)(z + 32) = all; *(u64 *)(z + 40) = fr; *(u64 *)(z + 64) = s; *(u64 *)(z + 72) = sf; *(u16 *)(z + 80) = 1; *(u32 *)(z + 104) = 1; return PUT(a, z) ? 0 : -EFAULT; } case 137: case 138: return statfs_(b);
    case 158: if (a == 0x1002) { if (b >= UTOP) return -EPERM; cur->fs = b; cur->seg.fs = 0; return 0; } if (a == 0x1001) { if (b >= UTOP) return -EPERM; cur->gs = b; cur->seg.gs = 0; return 0; } if (a == 0x1003) return PUT(b, cur->fs) ? 0 : -EFAULT; if (a == 0x1004) return PUT(b, cur->gs) ? 0 : -EFAULT; return -EINVAL;
    case 125: { u32 z[6]; memset(z, 0, sizeof z); if (b) PUT(b, z); return 0; } case 126: case 135: return 0;      /* capget, capset, personality: nobody has special rights here */
    case 202: return futex(a, (int)b, (u32)c, d, e, (u32)g); case 204: { u64 all = (1ULL << CORES) - 1; if (b < 8) return -EINVAL; return PUT(c, all) ? 8 : -EFAULT; } case 143: case 145: case 146: case 147: if (nr == 143) { u32 z = 0; return PUT(b, z) ? 0 : -EFAULT; } return 0; case 309: { u32 z = 0; if (a) PUT(a, z); if (b) PUT(b, z); return 0; } case 218: cur->clear = a; return cur->tid; case 273: cur->robust = a; return 0; case 274: { u64 z = 24; return PUT(b, cur->robust) && PUT(c, z) ? 0 : -EFAULT; }
    case 213: case 291: { Epoll *q; if (!(f = file_new(F_EPOLL)) || !(q = calloc(1, sizeof *q))) return -ENOMEM; f->x = q; return fd_put(f, 0, nr == 291 && a & 0x80000); } case 233: FD(a); return ep_ctl(f, (int)b, (int)c, d); case 232: case 281: FD(a); if (cur->first) { cur->until = (int)d < 0 ? 0 : now_ns() + d * 1000000 + 1; if (nr == 281) set_mask(e); } return ep_wait(f, b, (int)c); case 441: FD(a); if ((r = deadline(d, 1, 0))) return r; set_mask(e); return ep_wait(f, b, (int)c);
    case 284: b = 0; case 290: if (!(f = file_new(F_EVENT))) return -ENOMEM; f->a = (u32)a; f->sub = b & 1; f->flags = 2 | ((int)b & 0x800); return fd_put(f, 0, b & 0x80000);
    case 283: if (!(f = file_new(F_TIMER))) return -ENOMEM; f->flags = (int)b & 0x800; f->ntext = (int)a; return fd_put(f, 0, b & 0x80000); case 286: { u64 t[4], n; FD(a); if (f->kind != F_TIMER) return -EINVAL; if (!GET(t, c)) return -EFAULT; if (d) { u64 z[4]; memset(z, 0, sizeof z); if (f->a > now_ns()) z[2] = (f->a - now_ns()) / 1000000000, z[3] = (f->a - now_ns()) % 1000000000; PUT(d, z); } n = t[2] * 1000000000 + t[3]; f->b_ = t[0] * 1000000000 + t[1]; if (n && !(b & 1)) n += now_ns(); else if (n) { u64 w = f->ntext == 0 ? (u64)lx_wall0 * 1000000 : 1000000000; n = n > w ? n - w : 1; } f->a = n; lx_poke(&f->at); return 0; } case 287: { u64 z[4]; FD(a); memset(z, 0, sizeof z); if (f->a > now_ns()) z[2] = (f->a - now_ns()) / 1000000000, z[3] = (f->a - now_ns()) % 1000000000; return PUT(b, z) ? 0 : -EFAULT; }
    case 318: { u8 t[256]; u64 n = 0; if (b > 1 << 20) b = 1 << 20; while (n < b) { u64 k = b - n > 256 ? 256 : b - n; lx_random(t, k); if (!uput(cur->m, a + n, t, k)) return -EFAULT; n += k; } return (i64)b; }
    case 319: if ((r = ustr(cur->m, p, a, 250)) < 0) return r; { Node *n = mem_node(); if (!n || !(f = file_new(F_NODE))) return -ENOMEM; f->node = n; n->seals = b & 2 ? 0 : 1; f->flags = 2; snprintf(p2, sizeof p2, "/memfd:%s (deleted)", p); f->path = strdup(p2); return fd_put(f, 0, b & 1); }
    case 188: case 189: case 190: case 191: case 192: case 193: case 194: case 195: case 196: case 197: case 198: case 199: return -95;                              /* no extended attributes */
    case 41: case 42: case 43: case 44: case 45: case 46: case 47: case 48: case 49: case 50: case 51: case 52: case 53: case 54: case 55: case 288: case 299: case 307: return sk_call(nr, a, b, c, d, e, g);
    case 435: { u64 v[11]; if (b < 64 || b > 4096) return -EINVAL; memset(v, 0, sizeof v); if (!uget(cur->m, v, a, b > 88 ? 88 : b)) return -EFAULT; if (cur->first) { r = v[5] ? lx_clone(v[0] | v[4], v[5] + v[6], v[3], v[2], v[7]) : lx_clone(v[0] | v[4], 0, v[3], v[2], v[7]); if (r > 0 && v[0] & 0x4000) { cur->bits = (u64)r; return BLOCK; } return r; } return cur->woken ? (cur->woken = 0, (i64)cur->bits) : BLOCK; }
    case 140: return 20; case 251: return 0; case 252: return 4 << 13; case 324: return 0;
    } if (trace_) klog("lx %d: call %d is not known\n", cur->tid, nr); return -ENOSYS;
}
/* A call as 32-bit programs make it (int 0x80). Whole 32-bit programs do not run here, but Wine's 64-bit part, which runs 32-bit Windows programs without any 32-bit code of Linux, has no other way
 * to get segments of its own: set_thread_area(2). An entry is only ever data of the lowest level, whatever is asked for */
static i64 call32(Th *t) {
    struct { u32 n, base, lim, fl; } d; u64 p = (u32)t->c.rbx, *e; if ((u32)t->c.rax == 1 || (u32)t->c.rax == 252) return -ENOSYS; if ((u32)t->c.rax != 243 && (u32)t->c.rax != 244) { klog("programs: %s wants call %d of 32-bit programs\n", t->name, (int)t->c.rax); return -ENOSYS; } if (!GET(d, p)) return -EFAULT;
    if (d.n == ~0u && (u32)t->c.rax == 243) { for (d.n = 12; d.n < 15 && t->seg.tls[d.n - 12]; d.n++); if (d.n == 15) return -ESRCH; if (!PUT(p, d.n)) return -EFAULT; } if (d.n < 12 || d.n > 14) return -EINVAL; e = &t->seg.tls[d.n - 12];
    if ((u32)t->c.rax == 244) { u64 x = *e; d.base = (u32)(x >> 16 & 0xFFFFFF) | (u32)(x >> 56) << 24; d.lim = (u32)(x & 0xFFFF) | (u32)(x >> 32 & 0xF0000); d.fl = (u32)(x >> 54 & 1) | (u32)(x >> 42 & 3) << 1 | !(x >> 41 & 1) << 3 | (u32)(x >> 55 & 1) << 4 | !(x >> 47 & 1) << 5 | (u32)(x >> 52 & 1) << 6; return PUT(p, d) ? 0 : -EFAULT; }
    if (!d.base && !d.lim && ((d.fl & 0x7F) == 0x28 || !d.fl)) *e = 0; else { if (!(d.fl & 1) || (d.fl >> 1 & 3) > 1) return -EINVAL; *e = (d.lim & 0xFFFF) | (u64)(d.base & 0xFFFFFF) << 16 | (u64)(0x70 | (d.fl >> 1 & 3) << 2 | (d.fl & 8 ? 0 : 2) | 1 | (d.fl & 32 ? 0 : 0x80)) << 40 | (u64)(d.lim >> 16 & 15) << 48 | (u64)((d.fl >> 6 & 1) | 4 | (d.fl >> 4 & 1) << 3) << 52 | (u64)(d.base >> 24) << 56; }
    t->seg.on = 1; return 0;
}
/* 1: goes on; 0: waits, or is gone */
static int stirred(Th *t, u64 now, int all);
static int call(Th *t) {
    int nr; i64 r; t->first = t->sys < 0; nr = t->first ? (int)t->c.rax : t->sys; if (t->first) t->until = 0, t->key = 0;
    if (nr == 60 || nr == 231) { int c = ((int)t->c.rdi & 255) << 8; vfork_done(t); if (nr == 231) group_end(t->pid, c); else th_gone(t, c); return 0; }
    r = sys_(nr, t->c.rdi, t->c.rsi, t->c.rdx, t->c.r10, t->c.r8, t->c.r9); if (trace_ == 1 && (r != BLOCK || t->first)) klog("lx %d: %d(%llx, %llx, %llx, %llx) = %lld\n", t->tid, nr, t->c.rdi, t->c.rsi, t->c.rdx, t->c.r10, r);
    if (r == BLOCK) { t->sys = nr; t->state = 2; t->since = evgen; if (t->until && (!next_dead || t->until < next_dead)) next_dead = t->until; if (nr == 0 || nr == 7 || nr == 271 || nr == 232 || nr == 281 || nr == 441) stirred(t, now_ns() - 5000000, 1); return 0; }      /* stirred: a timer among what it waits for has to be in next_dead from now on. chores() may have looked before anybody waited for it, and would not look again */ t->sys = -1; t->state = 1; t->key = 0; t->until = 0; t->c.rax = (u64)r; return 1;
}
static char short_[16]; static volatile int short_new; const char *mem_short(int clear) { if (!short_new) return 0; if (clear) short_new = 0; return short_; }      /* main: who was ended because there is no memory left */
static u64 k_ft[4]; static u32 k_fn[4]; extern int pg_failed; extern u64 sq_t; extern u32 sq_n;      /* page faults: for new memory, the image, files on the disk, shared memory */
static void fault(Th *t) {                                                   /* the program did something that the processor refused */
    static const u8 sg[] = { 8, 5, 0, 5, 11, 11, 4, 11, 11, 11, 11, 11, 11, 11, 11, 11, 8, 7, 11, 8 }; int s = t->c.why < 20 ? sg[t->c.why] : 11; u64 a = t->c.why == 14 ? box_addr() : 0;
    if (t->c.why == 14) { u64 b = rdtsc_(); int ok; pager_wait = 1; pg_failed = 0; ok = mm_fault(t->m, a, t->c.err >> 1 & 1, t->c.err >> 4 & 1); pager_wait = 0;
        if (ok == 2) { t->state = 2; t->key = pager_key; t->until = now_ns() + 100000000; if (!next_dead || t->until < next_dead) next_dead = t->until; return; }      /* the page is in the swap space: it sleeps until main has read it (chores), then touches it again */ if (!ok && pg_failed) snprintf(short_, sizeof short_, "%s", t->name), short_new = 1, klog("programs: no memory is left for %s\n", t->name); if (ok) { Vma *v = mm_at(t->m, a); int k = !v || !v->node ? 0 : v->node->kind == N_IMG ? 1 : v->node->kind == N_HOME ? 2 : 3; k_fn[k]++; k_ft[k] += rdtsc_() - b; return; } } klog("programs: %s (%d): exception %d at %llx, address %llx, code %llx\n", t->name, t->tid, (int)t->c.why, t->c.rip, a, t->c.err);
    if (sig_ignored(t, s) || t->mask >> (s - 1) & 1) t->sg->h[s] = 0, t->mask &= ~(1ULL << (s - 1)); t->pend |= 1ULL << (s - 1); sig_deliver(t, a);
}
/* ---- the helpers ---- */
static const char *const env_[] = { "PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin", "HOME=/home", "USER=silden", "LOGNAME=silden", "SHELL=/bin/bash", "LANG=C.UTF-8", "TERM=dumb", "TMPDIR=/tmp", "XDG_RUNTIME_DIR=/run/user/1000", "WAYLAND_DISPLAY=wayland-0", "HISTFILE=", "PAGER=cat", 0 };
void lxfs_tools(void);
static void job_begin(int j) {
    Job *q = &job[j]; Strs a, e; i64 r; int i; File *f; Th *t; if (!j || j >= TJ) lxfs_tools(); memset(&a, 0, sizeof a); memset(&e, 0, sizeof e); for (i = 0; i < q->argc; i++) str_add(&a, q->argv[i]); for (i = 0; q->env && q->env[i]; i++) str_add(&e, q->env[i]); for (i = 0; env_[i]; i++) { int k, n = (int)(strchr(env_[i], '=') - env_[i]) + 1; for (k = 0; q->env && q->env[k] && strncmp(q->env[k], env_[i], n); k++); if (!q->env || !q->env[k]) str_add(&e, env_[i]); }
    cur = 0; t = th_new(); t->job = j; t->pid = t->pgid = t->sid = q->first = q->fgpg = t->tid; t->sys = -1; t->sg = calloc(1, sizeof *t->sg); t->sg->refs = 1; t->f = calloc(1, sizeof *t->f); t->f->refs = 1; t->f->umask = 022; t->fd = calloc(1, sizeof *t->fd); t->fd->refs = 1; cur = t; { Loc l; strcpy(t->f->cwd, !lx_find(&l, q->cwd, 1) && l.type == 1 ? q->cwd : "/home"); }
    f = file_new(F_TTY); f->flags = 2; f->refs = 3; t->fd->n = 3; t->fd->f[0] = t->fd->f[1] = t->fd->f[2] = f; r = program(t, q->path, &a, &e, 0); free(a.s); free(e.s); q->state = J_RUNS; if (!r) { ready_(t); return; }
    snprintf(q->why, sizeof q->why, "%s", r == -ENOEXEC ? "this is not a program for Linux on 64-bit PCs" : r == -ENOMEM ? "there is not enough memory" : r == -ENOENT ? "a file that it needs is not there (its loader comes with \"firefox install\")" : r == -EACCES ? "it is not a file that can be run" : "it could not be loaded"); gone = 0; t->on = 0; group_end(t->pid, 126 << 8);
}
/* Has something changed since t went to sleep that it waits for? Most of the 150 threads of Firefox wait at any moment, and something changes ten thousand times a second: so nobody is woken in vain */
static int newer(u32 at, u32 since) { return (i32)(at - since) > 0; }
static int moved_(Fds *d, File *f, u32 since, u64 now) {
    if (!f) return 1; switch (f->kind) { case F_PIPE: return newer(f->p->at, since); case F_EVENT: return newer(f->at, since); case F_SOCK: return newer(sk_at(f), since) || (!f->x ? 1 : 0); case F_TIMER: if (f->a && now < f->a) { if (!next_dead || f->a < next_dead) next_dead = f->a; } return newer(f->at, since) || (f->a && now >= f->a); case F_TTY: return newer(net_at, since); case F_MIC: if (!mic_on) return 0; if (mic_at() - mic_r >= 480) return 1; if (!next_dead || now + 4000000 < next_dead) next_dead = now + 4000000; return 0; case F_SOUND: if (snd_room() >= 4096) return 1; if (!next_dead || now + 4000000 < next_dead) next_dead = now + 4000000; return 0;
    case F_EPOLL: { Epoll *p = f->x; int i, r = newer(f->at, since); static int deep; if (deep > 4) return 1; deep++; for (i = 0; i < p->n; i++) { int k = p->e[i].fd; if (k >= d->n || d->f[k] != p->e[i].f || moved_(d, d->f[k], since, now)) r = 1; } deep--; return r; } } return 0;
}
static int stirred(Th *t, u64 now, int all) {
    File *f; int i, r = 0; (void)all; if (newer(any_at, t->since)) return 1; switch (t->sys) {
    case 0: case 1: case 19: case 20: case 43: case 44: case 45: case 46: case 47: case 288: case 42: case 232: case 281: case 441: i = (int)t->c.rdi; f = i >= 0 && i < t->fd->n ? t->fd->f[i] : 0; return moved_(t->fd, f, t->since, now);
    case 7: case 271: { struct { int fd; short ev, got; } p[64]; u64 n = t->c.rsi; if (n > 64 || !uget(t->m, p, t->c.rdi, n * 8)) return 1; for (i = 0; i < (int)n; i++) if (p[i].fd >= 0 && moved_(t->fd, p[i].fd < t->fd->n ? t->fd->f[p[i].fd] : 0, t->since, now)) r = 1; return r; }
    case 35: case 230: case 34: case 130: return 0; } return 1;
}
static int job_threads(int j) { int i, n = 0; for (i = 0; i < nth; i++) if (th[i] && th[i]->job == j && th[i]->state != 3) n++; return n; }
static void job_kill(int j) { int i; for (i = 0; i < nth; i++) if (th[i] && th[i]->job == j && th[i]->state != 3) { cur = th[i]; group_end(th[i]->pid, 9); } }
/* what has to be looked at now and then. Whoever has the lock and nothing better to do */
static void chores(void) {
    int i, j; u64 n = now_ns(), nx = 0; Th *t;
    if (pager_here && xchg_(&pager_here, 0)) for (i = 0; i < nth; i++) if ((t = th[i]) && t->state == 2 && t->sys < 0 && !t->inq && !t->on && pager_come(t->key)) ready_(t);
    for (j = 0; j < NJOB; j++) { Job *q = &job[j]; if (q->state == J_ASKED) job_begin(j); if (q->state != J_RUNS) continue;
        if (q->sig) { int s = q->sig; q->sig = 0; if (s == 99) { q->code = 137; job_kill(j); q->first = 0; } else for (i = 0, s = s; i < nth; i++) if (th[i] && th[i]->job == j) { cur = th[i]; sig_group(q->fgpg, s); break; } } if (q->winch) { q->winch = 0; sig_group(q->fgpg, 28); }
        if (evgen == seen_gen && lx_ext == seen_ext) continue; if (q->first) { t = th_of(q->first); if (!t || (t->state == 3 && t->exiting == 2)) { if (t) q->code = t->code & 127 ? 128 + (t->code & 127) : t->code >> 8; q->first = 0; job_kill(j); } }      /* its first program has ended: what it has left behind ends too */
        if (!q->first && !job_threads(j)) { for (i = 0; i < nth; i++) if (th[i] && th[i]->job == j) th_free(th[i]); q->state = J_DONE; lx_work++; lx_poke(0); } }
    if (lx_ext != seen_ext) evgen++, net_at = evgen; { u64 a = rdtsc_(); sk_chores(n, &nx); k_sk += rdtsc_() - a; } snd_chores(n, &nx); if (nx && (!next_dead || nx < next_dead)) next_dead = nx;
    if (evgen != seen_gen || lx_ext != seen_ext || (next_dead && n >= next_dead)) { int all = evgen != seen_gen || lx_ext != seen_ext; seen_gen = evgen; seen_ext = lx_ext; next_dead = nx;
#define DUE(x) if (!next_dead || (x) < next_dead) next_dead = (x)
        for (i = 0; i < nth; i++) { if (!(t = th[i])) continue; if (t->waketime) { if (n >= t->waketime) t->waketime = 0, sig_process(t->pid, 14); else DUE(t->waketime); } if (t->state == 3) { if (t->tid == t->pid && t->exiting == 2 && t->pid != job[t->job].first) { Th *p = th_of(t->ppid); if (!p || p->state == 3 || (p->sg && p->sg->h[17] == 1)) th_free(t); } continue; }
            if (t->state == 2 && !t->inq && !t->on) { if ((t->until && n >= t->until) || (!t->key && stirred(t, n, all))) ready_(t); else if (t->until) DUE(t->until); } }
#undef DUE
    }
    { u8 at_[NJOB]; memset(at_, 0, sizeof at_); for (i = 0; i < nth; i++) if (th[i] && th[i]->state != 3 && (th[i]->state == 1 || th[i]->inq || th[i]->on || th[i]->sys < 0)) at_[th[i]->job] = 1; for (j = 0; j < NJOB; j++) if (job[j].state == J_RUNS && (!j || j >= TJ)) job[j].want = !at_[j]; }
}
static int call_(Th *t) { yield_ = 0; pager_need(); int nr = (int)(t->sys >= 0 ? t->sys : (i64)t->c.rax) & 511, r; u64 a = rdtsc_(); k_sys = nr; r = call(t); a = rdtsc_() - a; k_ns[nr] += a; if (a > k_top[nr]) k_top[nr] = a; return r; }
static u64 in_ns, turn_ns, nap_ns; static u32 ngo, nfault, ncall[512], nturn;      /* for the report */
/* t gets its turn: until it waits, ends, or has had 10 ms */
static void turn(Th *t, int me) {
    u64 t0, z; cur = t; gone = 0; t->on = me; z = rdtsc_() - t->rdy; if (z > k_late[t->fast]) k_late[t->fast] = z; if (t->die) { t->die = 0; th_gone(t, t->diecode); goto end; } if (t->state == 2 && t->sys < 0) t->state = 1, t->key = t->until = 0;      /* it slept for a page */
    if (t->sys >= 0) { if (t->pend & ~t->mask && sig_deliver(t, 0)) goto end; if (t->sys >= 0 && !call_(t)) goto end; } if (gone || t->state != 1 || sig_deliver(t, 0) || gone) goto end;
    for (t0 = now_ns();;) {
        { u64 a = now_ns(); box_go(&t->c, t->fpu, &t->fs, &t->gs, &t->seg, t->m, 5000); in_ns += now_ns() - a; ngo++; if (t->c.why == 256) ncall[t->c.rax < 512 ? t->c.rax : 511]++; else if (t->c.why == 14) nfault++; } cur = t; gone = 0; if (t->die) { t->die = 0; th_gone(t, t->diecode); goto end; }
        if (t->c.why == 256) { t->sys = -1; if (!call_(t)) break; if (yield_ && nq) break; }      /* it lets others go first: it waits for one of them */ else if (t->c.why == 128) t->c.rax = (u64)call32(t); else if (t->c.why < 32 && t->c.why != 2) { u64 f = rdtsc_(); k_sys = 511; fault(t); k_fault += rdtsc_() - f; } if (gone || t->state != 1) break;
        if ((t->pend & ~t->mask || t->haswas) && (sig_deliver(t, 0) || gone)) break; if ((z = now_ns() - t0) > (nq ? 4000000 : 10000000)) break; { static u32 told; if (evgen != seen_gen && evgen != told && nnap) told = evgen, wake_one(); }
    }
    if (!gone) { u64 d = now_ns() - t0; t->ns += d; t->run += d; if (t->state == 2) t->fast = t->run < 1000000, t->run = 0; else t->fast = 0; } turn_ns += now_ns() - t0; nturn++;
end: if (!gone) { t->on = 0; if (t->state == 1 || (t->state == 2 && (t->die || t->pend & ~t->mask))) ready_(t); } gone = 0;      /* a signal may have come just before it went to sleep */
}
void power_here(u32 *seen), power_count(void); u32 power_gen(void); extern u64 power_a, power_m; int lx_film(char *o, int n);
static int helper(void *x) {
    int me = thread_id(), nap = 100, first = x == 0, i; u64 idle = 0; lx_lock(); if (first) { char why[200]; why[0] = 0; ntid = 100; nth = 0; qhead = qtail = qfast = 0; nq = 0; next_dead = 0; evgen = 1; seen_gen = 0; any_at = net_at = 0; seen_ext = lx_ext; pager_reset();      /* all that is counted starts again: an any_at of last time would lie ahead, and everybody would look woken */
        memset(th, 0, sizeof th); if (!lxfs_start(why, sizeof why)) { for (i = 0; i < NJOB; i++) if (job[i].state == J_ASKED) strcpy(job[i].why, why), job[i].state = J_DONE; closing = 1; nhelp--; lx_unlock(); return -1; } sk_start(); }
    if (!box_on()) { if (first) for (i = 0; i < NJOB; i++) if (job[i].state == J_ASKED) strcpy(job[i].why, "the processor thread could not be prepared"), job[i].state = J_DONE; if (first) closing = 1, sk_end(), lxfs_end(); nhelp--; lx_unlock(); return -1; }
    for (;;) {
        static u32 pw[65]; if (pw[me] != power_gen()) lx_unlock(), power_here(&pw[me]), lx_lock(); power_count();      /* the speed may have changed: a helper stays here as long as Firefox runs */
        Th *t; { u64 a = rdtsc_(); k_sys = 510; chores(); k_chore += rdtsc_() - a; } if ((t = qhead)) { qhead = t->qn; if (qfast == t) qfast = 0; if (!qhead) qtail = 0; nq--; t->inq = 0; idle = 0; nap = 100; if (qhead) { if (nnap) wake_one(); else if (nhelp < HELPERS && nq > 0) { int smp_free(void); if (smp_free() > 1) { nhelp++; if (spawn(helper, (void *)1) < 0) nhelp--; } } } turn(t, me); continue; }
        { u64 n = now_ns(); int k; if (!idle) idle = n; if (first) { int left = 0; for (i = 0; i < NJOB; i++) left |= job[i].state == J_ASKED || job[i].state == J_RUNS; if (!left) { if (nhelp > 1) { closing = 2; } else { xchg_(&closing, 1); for (i = 0; i < NJOB; i++) left |= job[i].state == J_ASKED; if (!left) break; xchg_(&closing, 0); } } else if (closing == 2) closing = 0; } else if (closing || n - idle > 3000000000ULL) break;
            if (nap < 4000 && n - idle > 300000) nap = nap * 2 > 4000 ? 4000 : nap * 2; k = nap; if (next_dead) k = next_dead <= n ? 1 : (next_dead - n) / 1000 < (u64)k ? (int)((next_dead - n) / 1000) + 1 : k; if (!first && k == nap && k == 4000) k = 50000; if (next_dead && next_dead > n && (next_dead - n) / 1000 < (u64)k) k = (int)((next_dead - n) / 1000) + 1; xchg_(&napping[me], 1); nnap++; if (pager_here) k = 1; lx_unlock(); { u64 a = now_ns(); box_nap(k); nap_ns += now_ns() - a; } lx_lock(); if (napping[me] == 1) nnap--; napping[me] = 0; }
    }
    if (first) { for (i = 0; i < NTH; i++) if (th[i]) th_free(th[i]); nth = 0; sk_end(); lxfs_end(); if (pg_used()) klog("programs: %llu pages were not given back\n", pg_used()); pg_drop(); } nhelp--; lx_unlock(); box_nap(20); box_nap(20); return 0;      /* what somebody still sent to this thread arrives now, not later when it does something else */
}
/* main: a job's fields are filled in, now it runs. 0: it cannot */
static int world = -1;
static void world_look(void) { if (world >= 0 && task_done(world)) { int i, r = task_join(world); world = -1; if (r == -1000) { lock_ = 0; klog("programs: the part that runs them has crashed\n"); for (i = 0; i < NJOB; i++) if (job[i].state == J_RUNS || job[i].state == J_ASKED) job[i].code = -1000, job[i].state = J_DONE; } } }
int job_start(int j) { u64 t = ticks_ms(); world_look(); xchg_(&job[j].state, J_ASKED); if (world >= 0) { while (closing == 1 && !task_done(world)) { smp_serve(); pause_(); } world_look(); if (world >= 0) { lx_wake(); return 1; } if (job[j].state != J_ASKED) return 0; } while (nhelp > 0 && ticks_ms() - t < 1000) { smp_serve(); pause_(); } closing = 0; nnap = 0; memset((void *)napping, 0, sizeof napping); nhelp = 1; if ((world = spawn(helper, 0)) < 0) { nhelp = 0; job[j].state = J_FREE; return 0; } return 1; }
void lx_idle(void) { lx_disk(0); world_look(); if (world < 0) pg_trim(); }              /* main, often */
int job_over(int j) { world_look(); return job[j].state == J_DONE || job[j].state == J_FREE; }
int lx_line(int j, char *o, int cap) { Job *q = &job[j]; u32 r = q->or_; int n = 0; while (r != q->ow) { u8 c = q->out[r++ % OUT]; if (c == '\n' || n == cap - 1) { o[n] = 0; q->or_ = r; return 1; } if (c >= 32) o[n++] = (char)c; } return 0; }

/* ---- the main core: the terminal ---- */
/* A program that is typed at a prompt gets a job of its own, from TJ on, and the terminal keeps it: lx_run() is back at once, the shell goes on in the other terminals,
 * lx_terms() shows from getkey() what the programs write, each in its terminal, and lx_key() takes what is typed there. Everything else (a line that goes on after the
 * program, a command that needs what it wrote) waits for it in lx_run(), as job 0. */
static struct { int on, id, cc, nseq, nedit; u64 t, hup; u8 seq[64]; char edit[2048]; } ui[NJOB]; static int uj; int cmd_tail;      /* id: of its terminal. hup: when that was closed. uj: whose turn it is below. cmd_tail: nothing comes after this command (shell.c) */
#define T0 (job[uj])
#define seq (ui[uj].seq)
#define nseq (ui[uj].nseq)
#define edit (ui[uj].edit)
#define nedit (ui[uj].nedit)
int term_index(int id), term_id(int i), term_current(void), term_job(void), term_into(int i), term_keep(int j), term_width(int i, int *h); void term_back(void), term_done(void);
void term_cursor(int on), term_edit(int what, int n); extern int *nobreak, brk_flag;
static void shown(const u8 *s, u32 n) {                                      /* what the program writes. Of the control sequences only colours and what moves inside a line */
    static const char col[] = "ckijfghc"; char o[1200]; int k = 0; while (n--) { u8 c = *s++;
        if (nseq) { if (nseq < 63) seq[nseq++] = c; if (nseq == 2 && c == '[') continue; if (nseq == 2 && c == ']') continue; if (seq[1] == ']') { if (c == 7 || (c == '\\' && seq[nseq - 2] == 27)) nseq = 0; else if (nseq > 62) nseq = 3; continue; } if (nseq == 2) { nseq = 0; continue; } if (c < 64) continue;
            { int a = atoi((char *)seq + 2), i; seq[nseq] = 0; if (c == 'm') { char *q = (char *)seq + 2; for (i = 0; ; ) { a = atoi(q); if (!a || a == 39) i = 'c'; else if (a >= 30 && a < 38) i = col[a - 30]; else if (a >= 90 && a < 98) i = col[a - 90]; else if (a == 38) break; else if (a == 1 && !i) i = 'l'; while (*q >= '0' && *q <= '9') q++; if (*q++ != ';') break; } if (i) o[k++] = 1, o[k++] = (char)i; } else { con_write(o, k); k = 0; term_edit(c, a); } nseq = 0; } }
        else if (c == 27) seq[nseq++] = c; else if (c >= 32 || c == '\n' || c == '\r' || c == 8 || c == 9) o[k++] = (char)c; if (k > 1100) con_write(o, k), k = 0; } if (k) con_write(o, k);
}
static int utf8_put(char *b, int c) { if (c < 128) { b[0] = (char)c; return 1; } if (c < 2048) { b[0] = (char)(0xC0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); return 2; } b[0] = (char)(0xE0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); return 3; }
static void typed(const char *s, int n) { while (n-- && T0.iw - T0.ir < IN) { T0.in[T0.iw % IN] = (u8)*s++; T0.iw++; } }
static void echo(const char *s, int n) { if (T0.lflag & 8) con_write(s, n); }
static void key(Key k) {
    static const struct { int k; const char *s; } ks[] = { { K_UP, "\033[A" }, { K_DOWN, "\033[B" }, { K_RIGHT, "\033[C" }, { K_LEFT, "\033[D" }, { K_HOME, "\033[H" }, { K_END, "\033[F" }, { K_DEL, "\033[3~" }, { K_PGUP, "\033[5~" }, { K_PGDN, "\033[6~" }, { K_ESC, "\033" } }; char b[8]; int n = 0, c = k.ch, i;
    if (k.ctrl && c >= 'a' && c <= 'z') c -= 96; else if (k.ctrl && c == '\\') c = 28; if (c == '\n') c = T0.iflag & 0x100 ? '\n' : '\r'; if (c == 8 && !k.ctrl) c = T0.cc[2]; if (T0.lflag & 1 && c && (c == T0.cc[0] || c == T0.cc[1])) { if (T0.lflag & 8) con_write(c == T0.cc[0] ? "^C\n" : "^\\\n", 3); nedit = 0; T0.ir = T0.iw; T0.sig = c == T0.cc[0] ? 2 : 3; return; }
    if (T0.lflag & 2) {                                                       /* a whole line at a time, which can be corrected until Enter */
        if (c == T0.cc[2]) { if (nedit) { do nedit--; while (nedit && (edit[nedit] & 0xC0) == 0x80); if (T0.lflag & 8) con_write("\b \b", 3); } return; } if (c == T0.cc[3]) { while (nedit) { do nedit--; while (nedit && (edit[nedit] & 0xC0) == 0x80); if (T0.lflag & 8) con_write("\b \b", 3); } return; } if (c == T0.cc[4]) { if (nedit) typed(edit, nedit), nedit = 0; else T0.eof++; return; }
        if (c == '\n' || c == '\r') { edit[nedit++] = '\n'; echo("\n", 1); typed(edit, nedit); nedit = 0; return; } if ((c >= 32 || c == 9) && nedit < 2000) { n = utf8_put(b, c); memcpy(edit + nedit, b, n); nedit += n; echo(b, n); } return; }
    if (k.key) { for (i = 0; i < 10; i++) if (ks[i].k == k.key) typed(ks[i].s, (int)strlen(ks[i].s)); return; } if (!c) return; if (k.alt) typed("\033", 1); n = utf8_put(b, c); typed(b, n); if (T0.lflag & 8) echo(b, n);
}
int utf8_next(const char **s); static int typing;                                                           /* a program has the terminal */
/* the clipboard goes to the program, as if it was typed; the end of the last line is left for you to press */
int lx_paste(const char *s) { int n; uj = typing ? 0 : term_job(); if (!typing && !uj) return 0; n = (int)strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) n--; { const char *e = s + n; while (s < e) { Key k; memset(&k, 0, sizeof k); k.ch = utf8_next(&s); if (k.ch == '\r' || (k.ch < 32 && k.ch != '\n' && k.ch != 9)) continue; key(k); } } lx_wake(); return 1; }
/* a program for Linux (1), or a script that names one in its first line (2)? By how the file begins */
int is_elf(const char *path) { EFI_FILE *f = file_open(path, 0); u8 b[8]; u64 n = 8; int r = 0; if (f) { r = !EFI_ERR(f->Read(f, &n, b)) ? n == 8 && !memcmp(b, "\177ELF", 4) ? 1 : n > 2 && b[0] == '#' && b[1] == '!' ? 2 : 0 : 0; f->Close(f); } return r; }
/* path: as the program sees it (lxfs.c) */
static int begin_(const char *path, int argc, char **argv) {
    int w, h, j = uj; memset(&T0, 0, sizeof T0); memset(&ui[j], 0, sizeof ui[j]); w = term_width(term_current(), &h); T0.path = strdup(path); T0.argc = argc; T0.argv = argv; snprintf(T0.cwd, sizeof T0.cwd, "%s", sys.cwd); T0.cols = w; T0.rows = h; T0.iflag = 0x500; T0.oflag = 5; T0.cflag = 0xBF; T0.lflag = 0x8A3B;
    T0.cc[0] = 3; T0.cc[1] = 28; T0.cc[2] = 127; T0.cc[3] = 21; T0.cc[4] = 4; T0.cc[6] = 1; T0.cc[10] = 26; ui[j].t = ticks_ms(); if (job_start(j)) return 1; uj = j; strcpy(T0.why, "no processor thread is free"); T0.state = J_DONE; return 0;
}
static int write_some(void) { u32 n = T0.ow - T0.or_, o = T0.or_ % OUT; if (!n) return 0; if (n > OUT - o) n = OUT - o; if (n > 4096) n = 4096; shown(T0.out + o, n); T0.or_ += n; return n; }
static void size_(int i) { int h, w = term_width(i, &h); if (T0.cols != w || T0.rows != h) T0.cols = w, T0.rows = h, T0.winch = 1, lx_wake(); }
static int over_(void) {
    int i = T0.code; con_write(T_TEXT, 2); if (i == -1000) printf(T_BAD "The part that runs programs for Linux has crashed." T_TEXT "\n"); if (T0.why[0]) printf(T_BAD "%s cannot be run" T_TEXT ": %s\n", T0.argv ? T0.argv[0] : T0.path, T0.why);
    klog("programs: %s ended with %d after %d ms, %d times the disk was asked\n", T0.path, T0.code, (int)(ticks_ms() - ui[uj].t), lx_ntalk); lx_ntalk = 0; i = T0.why[0] ? 126 : i == -1000 ? -1000 : T0.code; free(T0.path); T0.path = 0; T0.state = J_FREE; return i;
}
int lx_run(const char *path, int argc, char **argv) {
    static int busy; int was = *nobreak, i, j; u64 last = 0; char why[160]; Key k; if (world < 0 && !box_able(why, sizeof why)) { printf(T_BAD "Programs for Linux do not run here" T_TEXT ": %s\n", why); return 1; }
    if (cmd_tail) { cmd_tail = 0; for (j = TJ; j < NJOB && ui[j].on; j++); if (j < NJOB) { char **a = calloc(argc + 1, sizeof *a); for (i = 0; i < argc; i++) a[i] = strdup(argv[i]); uj = j; begin_(path, argc, a); ui[j].on = 1; ui[j].id = term_id(term_current()); term_keep(j); return 0; } }
    if (busy) { printf("A program for Linux is already running.\n"); return 1; } busy = 1; uj = 0; (*nobreak)++; typing = 1; begin_(path, argc, argv);
    for (;;) {
        int quiet; uj = 0; if (write_some() == 4096) smp_serve(); if (T0.ow == T0.or_ && job_over(0)) break; { u64 e = ticks_us() + 500; while (ticks_us() < e && T0.ow == T0.or_ && T0.state != J_DONE && !T0.want) { smp_serve(); pause_(); } } quiet = T0.want && T0.ow == T0.or_;      /* it waits for something: so can we */
        if (T0.want || ticks_ms() - last > 20) { if (quiet) term_cursor(1), redraw(); k = getkey(quiet ? 20 : 0); uj = 0; last = ticks_ms(); term_cursor(0); brk_flag = 0; if (sys.tick && !k.ch && !k.key) sys.tick(); size_(term_current()); if (!k.ch && !k.key) continue; if (k.ctrl && k.ch == 'c') { if (++ui[0].cc >= 5) { T0.sig = 99; lx_wake(); continue; } } else ui[0].cc = 0; if (handle_global_key(k) || sys.tab) continue; if (k.key == K_WHEELUP || k.key == K_WHEELDOWN) { term_scroll(k.key == K_WHEELUP ? sys.lines : -sys.lines); continue; } if (k.key >= K_CLICK) continue; uj = 0; key(k); lx_wake(); }
    }
    typing = 0; lx_disk(1); *nobreak = was; term_cursor(0); i = over_(); busy = 0; return i;
}
/* what is typed in the terminal of job j; the fifth Ctrl+C in a row ends it whatever it thinks of that. 1: that was it */
int lx_break(int j, Key k) { if (!k.ch && !k.key) return 0; if (!(k.ctrl && k.ch == 'c')) { ui[j].cc = 0; return 0; } if (++ui[j].cc < 5) return 0; ui[j].cc = 0; job[j].sig = 99; lx_wake(); return 1; }
void lx_key(int j, Key k) { uj = j; key(k); lx_wake(); }
/* main, from getkey(): what the programs in the terminals have written. 1: the one in the current terminal has ended */
int lx_terms(void) {
    static int in; static u64 drawn; static int fresh; int j, i, n, r = 0, was = uj; if (in) return 0; in = 1;
    for (j = TJ; j < NJOB; j++) { if (!ui[j].on) continue; uj = j; i = term_index(ui[j].id);
        if (i < 0) {                                                          /* its terminal was closed: it is told, and has three seconds */
            T0.or_ = T0.ow; T0.eof = 1; if (!ui[j].hup) ui[j].hup = ticks_ms(), T0.sig = 1, lx_wake(); else if (ticks_ms() - ui[j].hup > 3000 && ui[j].hup > 1) ui[j].hup = 1, T0.sig = 99, lx_wake();
            if (!job_over(j)) continue; klog("programs: %s ended with its terminal\n", T0.path); free(T0.path); T0.path = 0; T0.state = J_FREE;
        } else {
            u64 t = ticks_ms(); size_(i); if (T0.ow != T0.or_) { term_into(i); for (n = 0; n < 64 && ticks_ms() - t < 8 && write_some(); n++); term_back(); fresh = 1; }
            if (T0.ow != T0.or_ || !job_over(j)) continue; r |= i == term_current(); term_into(i); over_(); term_done(); term_back(); fresh = 1;
        }
        for (i = 0; i < T0.argc; i++) free(T0.argv[i]); free(T0.argv); T0.argv = 0; ui[j].on = 0; lx_disk(1); }
    if (fresh && ticks_ms() - drawn >= 30) { fresh = 0; redraw(); drawn = ticks_ms(); } uj = was; in = 0; return r;
}
/* how many of them there are; busy: only those that are not just waiting */
int lx_terms_on(int busy) { int j, n = 0; for (j = TJ; j < NJOB; j++) n += ui[j].on && (!busy || !job[j].want || job[j].ow != job[j].or_); return n; }
/* before a restart */
void lx_terms_end(void) { u64 t = ticks_ms(); int j, hard = 0; if (!lx_terms_on(0)) return; for (j = TJ; j < NJOB; j++) if (ui[j].on) job[j].sig = 15; lx_wake(); while (lx_terms_on(0) && ticks_ms() - t < 4000) { smp_serve(); lxnet_pump(); for (j = TJ; j < NJOB; j++) if (ui[j].on) { job[j].or_ = job[j].ow; if (job_over(j)) ui[j].on = 0; } if (!hard && ticks_ms() - t > 2000) { hard = 1; for (j = TJ; j < NJOB; j++) if (ui[j].on) job[j].sig = 99; lx_wake(); } BS->Stall(500); } lx_disk(1); }
#undef seq
#undef nseq
#undef edit
#undef nedit
/* lx <command>: one of the image's own commands, or its shell */
int c_lx(int c, char **v) { char p[300]; static char *sh[] = { "bash", 0 }; if (c > 1 && !strcmp(v[1], "-t")) { trace_ = 1; c--; v++; } else trace_ = 0; if (exists("/system/linux/system.img") != 1) { printf("The programs come with Firefox: type " T_HI "firefox install" T_TEXT ".\n"); return 1; } if (c < 2) return lx_run("/bin/bash", 1, sh); if (strchr(v[1], '/')) abs_path(p, v[1]); else snprintf(p, sizeof p, "/usr/bin/%s", v[1]); { Loc l; Th *was; lx_lock(); was = cur; cur = 0;      /* nobody's question: cur may be a thread that is long gone */ if (!strchr(v[1], 0x2F) && lx_find(&l, p, 1)) { char s[300]; snprintf(s, sizeof s, "/usr/sbin/%s", v[1]); if (!lx_find(&l, s, 1)) strcpy(p, s); } cur = was; lx_unlock(); } return lx_run(p, c - 1, v + 1); }
u32 lx_gen(void) { return evgen + lx_ext; } void lx_trace(int on) { trace_ = on; }
/* main, for lists of what runs */
int lx_load(int desk, u64 *ms) { static u64 at[4], was[4]; static int pct[4]; u64 n = ticks_ms(), sum = 0; int i, d = desk & 3; lx_lock(); for (i = 0; i < nth; i++) if (th[i] && th[i]->job && th[i]->job < TJ && th[i]->job != J_SOUND && job[th[i]->job].desk == d) sum += th[i]->ns; lx_unlock(); *ms = sum / 1000000; if (sum < was[d]) was[d] = sum; if (n - at[d] >= 1000) { if (at[d]) pct[d] = (int)((sum - was[d]) / 1000 / (n - at[d])); at[d] = n; was[d] = sum; } return pct[d]; }      /* in thousandths of one thread */
/* MB of memory: all that programs have, shared out by what each has in its page tables, since much of it belongs to several of them */
int lx_memory(int desk) { u64 all = 1, mine = 0; int i; lx_lock(); for (i = 0; i < nth; i++) if (th[i] && th[i]->tid == th[i]->pid && th[i]->state != 3 && th[i]->m) { all += th[i]->m->pages; if (th[i]->job && th[i]->job < TJ && th[i]->job != J_SOUND && job[th[i]->job].desk == desk) mine += th[i]->m->pages; } lx_unlock(); return (int)(((pg_used() >> 8) * mine + all - 1) / all); }
/* what programs did since somebody looked last: for "browser report", short enough for a photo. More goes to the log */
int linux_launch(char *o, int n);
void lx_report(int show) {
    extern u64 lx_mainlong; u64 m = tsc_ms(), now = rdtsc_(), all = (now - k_from) / m + 1; char o[1900], c[400], d[500]; int i, j, n = 0, k, busy = 0; u32 most[512]; u64 tot[512]; lx_lock();
    for (i = 0; i < nth; i++) if (th[i] && th[i]->state != 3) busy += (int)((th[i]->ns - th[i]->ns0) / 10000 / all);
    n = snprintf(o, sizeof o, "Programs, in the last %d s: %d%% of one processor thread, %d helpers, %llu MB, %d connections. Busiest:", (int)(all / 1000), busy, nhelp, pg_used() >> 8, lxnet_open());
    for (j = 0; j < 7; j++) { Th *b = 0; for (i = 0; i < nth; i++) if (th[i] && th[i]->state != 3 && th[i]->ns > th[i]->ns0 && (!b || th[i]->ns - th[i]->ns0 > b->ns - b->ns0)) b = th[i]; if (!b) break; n += snprintf(o + n, sizeof o - n, "%s %.15s %d%%", j ? "," : "", b->name, (int)((b->ns - b->ns0) / 10000 / all)); b->ns0 = b->ns; } for (i = 0; i < nth; i++) if (th[i]) th[i]->ns0 = th[i]->ns;
    n += snprintf(o + n, sizeof o - n, "\nLongest wait for a turn %d us, of those that need little %d us; the lock was closed %d%% of the time, at most %d us (%d); the main core made them wait %d ms, at most %d us; %d KB on the way to the disk\n", (int)(k_late[0] * 1000 / m), (int)(k_late[1] * 1000 / m), (int)(k_held / m * 100 / all), (int)(k_long * 1000 / m), k_longsys, (int)(lx_mainwait / m), (int)(lx_mainlong * 1000 / m), lx_queued());
    n += linux_launch(o + n, sizeof o - n); n += lx_film(o + n, sizeof o - n); if (power_m) n += snprintf(o + n, sizeof o - n, "Firefox's cores work at %d.%d GHz\n", (int)(power_a * (tsc_ms() / 1000) / power_m) / 1000, (int)(power_a * (tsc_ms() / 1000) / power_m) / 100 % 10); power_a = power_m = 0;
    memcpy(most, ncall, sizeof most); memcpy(tot, k_ns, sizeof tot); for (j = k = 0; j < 14; j++) { int b = 0; for (i = 1; i < 512; i++) if (most[i] > most[b]) b = i; k += snprintf(c + k, sizeof c - k, " %d:%u", b, most[b]); most[b] = 0; } for (j = k = 0; j < 14; j++) { int b = 0; for (i = 1; i < 512; i++) if (tot[i] > tot[b]) b = i; k += snprintf(d + k, sizeof d - k, " %d:%d/%d", b, (int)(tot[b] / m), (int)(k_top[b] * 1000 / m)); tot[b] = 0; }
    i = nhelp; lx_unlock(); { char *q = o, *e; while ((e = strchr(q, '\n'))) klog("%.*s\n", (int)(e - q), q), q = e + 1; } klog("firefox: %u turns %d ms, %u crossings with %d ms inside, naps %d ms, %u page faults, the disk %d times; calls%s\n", nturn, (int)(turn_ns / 1000000), ngo, (int)(in_ns / 1000000), (int)(nap_ns / 1000000), nfault, (int)lx_ntalk, c);
    klog("firefox: the lock was taken %u times, %u times it was not free, waited %d ms, held %d ms; looking around %d ms, windows %d ms, page faults %d ms; calls (ms/longest us)%s\n", k_n, k_hit, (int)(k_wait / m), (int)(k_held / m), (int)((k_chore - k_sk) / m), (int)(k_sk / m), (int)(k_fault / m), d);
    klog("firefox: page faults: new memory %u in %d ms, the image %u in %d ms, files %u in %d ms, shared %u in %d ms; %u pieces of the image unpacked in %d ms\n", k_fn[0], (int)(k_ft[0] / m), k_fn[1], (int)(k_ft[1] / m), k_fn[2], (int)(k_ft[2] / m), k_fn[3], (int)(k_ft[3] / m), sq_n, (int)(sq_t / m));
    if (sw.on && pager_n[3]) klog("swap: %u pages went out, %u of them without writing, %u came back; %u times the disk was too slow, %u times there was no room; at most %u us at once\n", pager_n[3], pager_n[1] + pager_n[2], pager_n[4], pager_n[5], pager_n[6], pager_n[7]);
    lx_lock(); memset(k_ft, 0, sizeof k_ft); memset(k_fn, 0, sizeof k_fn); sq_t = sq_n = 0; memset(k_ns, 0, sizeof k_ns); memset(k_top, 0, sizeof k_top); memset(ncall, 0, sizeof ncall); k_wait = k_held = k_long = k_chore = k_fault = k_sk = k_late[0] = k_late[1] = lx_mainwait = lx_mainlong = turn_ns = in_ns = nap_ns = 0; k_n = k_hit = nturn = ngo = nfault = 0; lx_ntalk = 0; k_from = rdtsc_(); lx_unlock(); if (show) printf("%s", o);
}
u32 lx_net_at(void) { return net_at; }
void job_say(int j) { int i; lx_lock(); klog("programs: job %d: state %d, first %d\n", j, job[j].state, job[j].first); for (i = 0; i < nth; i++) if (th[i] && th[i]->job == j) klog("programs:   %d of %d %s: state %d, call %d(%llx, %llx, %llx), on %d\n", th[i]->tid, th[i]->pid, th[i]->name, th[i]->state, th[i]->sys, th[i]->c.rdi, th[i]->c.rsi, th[i]->c.rdx, th[i]->on); lx_unlock(); }      /* what holds it up */
