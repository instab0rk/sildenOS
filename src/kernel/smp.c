/* All the processor's threads.
 *
 * The first thread (the "main core") runs the screen, keyboard, files, network and everything that asks the firmware
 * for something: the firmware may only be called from there. All other threads are helpers. The firmware starts them
 * for us (EFI_MP_SERVICES_PROTOCOL); from then on each one waits here for work, on its own stack.
 *
 * Hyperthreading (SMT): one core shows up as two threads that share the core's arithmetic. Two threads on one core get
 * more done than one, but less than two cores do. So work goes to cores that are completely free first, then to the
 * second threads, and last to the thread that shares its core with the main core, to keep the screen quick.
 *
 *   parallel(fn, arg, n)   fn(arg, 0) ... fn(arg, n - 1) on all threads at once; returns when all are done
 *   spawn(fn, arg)         fn(arg) on another thread, while the caller goes on; task_done(id), task_join(id), task_stop(id)
 *   on_main(fn, arg)       for helpers: run this on the main core, and wait for it
 *
 * On a helper, malloc, free and printf work as usual. Everything else that is not plain computing needs on_main.
 */
#include "kernel.h"
void cpuid_(u32 leaf, u32 *out); u64 rdmsr_(u32 m); void wrmsr_(u32 m, u64 v); u64 cr0_(void); void cr0_set(u64); u64 cr3_(void); void cr3_set(u64); u64 cr4_(void);
void sidt_(void *p); void lidt_(void *p); void on_stack(void *top, void (*fn)(void)); void isr_table(u64 *t); u64 cr2_(void);
int xchg_(volatile int *p, int v); int xadd_(volatile int *p, int v); void pause_(void); void cr4_set(u64); u64 cs_(void); void fpu_(void); void cli_(void); u64 flags_(void); void flags_set(u64);
void idle_mwait(void *p); void idle_hlt(void *p); void hlt_a(void); void hlt_b(void); void isr2(void);
asm(".text\n"
".globl xchg_\nxchg_:\n mov %edx,%eax\n .byte 0x87,0x01\n ret\n"                 /* xchg eax,[rcx]: always locked */
".globl xadd_\nxadd_:\n mov %edx,%eax\n .byte 0xf0,0x0f,0xc1,0x01\n ret\n"
".globl pause_\npause_:\n .byte 0xf3,0x90\n ret\n"
".globl cr4_set\ncr4_set:\n mov %rcx,%cr4\n ret\n"
".globl cs_\ncs_:\n xor %eax,%eax\n mov %cs,%eax\n ret\n"
".globl fpu_\nfpu_:\n .byte 0xdb,0xe3\n push $0x1f80\n .byte 0x0f,0xae,0x14,0x24\n pop %rax\n ret\n"   /* fninit; ldmxcsr */
".globl cli_\ncli_:\n cli\n ret\n"
".globl flags_\nflags_:\n pushfq\n pop %rax\n ret\n.globl flags_set\nflags_set:\n push %rcx\n popfq\n ret\n"
/* wait until the first 16 bytes at rcx change; returns at once if there is something in them */
".globl idle_mwait\nidle_mwait:\n mov %rcx,%r8\n mov %rcx,%rax\n xor %ecx,%ecx\n xor %edx,%edx\n .byte 0x0f,0x01,0xc8\n"
" cmpq $0,(%r8)\n jne 1f\n cmpl $0,8(%r8)\n jne 1f\n xor %eax,%eax\n xor %ecx,%ecx\n .byte 0x0f,0x01,0xc9\n1:\n ret\n"
/* the same with hlt, for virtual machines: an NMI wakes it. One that comes between the test and the hlt jumps to hlt_b */
".globl idle_hlt\nidle_hlt:\n.globl hlt_a\nhlt_a:\n cmpq $0,(%rcx)\n jne hlt_b\n cmpl $0,8(%rcx)\n jne hlt_b\n hlt\n.globl hlt_b\nhlt_b:\n ret\n"
".globl isr2\nisr2:\n pushq $0\n pushq $2\n jmp isr_all\n");

enum { STACK = 256 << 10, MAXT = 64, MAXTASK = 128 };
enum { FREE, QUEUED, RUNNING, DONE, CRASHED };                              /* tasks */
enum { OFF, STARTING, READY, STUCK, GOING, SYNC };                                       /* threads */
enum { R_NONE, R_CALL, R_READY, R_PAGES, R_WORKING };                        /* requests to the main core */
typedef struct Task { int (*fn)(void *); void *arg; volatile int state, kill, par; int result, gen; u32 order; } Task;
typedef struct Thr {
    Task *volatile job; volatile int leave; char pad[52];                    /* a cache line of its own: this is what an idle thread watches */
    volatile int state, nokill; u32 pw; int num; u32 apic, core; int second;         /* second: the other thread of a core that is already listed */
    volatile u64 busy, since; u64 seen, before; int load, runs;
    jmp_buf jb; volatile int req; int (*rfn)(void *); void *rarg; int rret; void *rptr; size_t rsize;
    int nout; char out[1024]; EFI_EVENT ev; u64 idt[64]; struct { u16 lim; u16 b[4]; } r, old;
    u64 vec, rip, addr, by[8]; volatile int ping, pong; volatile u64 told;
} Thr;
static Thr *thr; static int nt, started, use_hlt, smt = 1, off, shift, main_load; static u32 main_apic, main_core; static u8 *stacks; static u64 stacks_n, main_cr[5], main_pat;
static Task task[MAXTASK]; static volatile int qlock, hlock, nreq, nqueued; static int howner; static u32 order; static char why[120];
typedef struct { EFI_STATUS (*Count)(void *, u64 *, u64 *); EFI_STATUS (*Info)(void *, u64, void *); void *All; EFI_STATUS (*This)(void *, void (*)(void *), u64, EFI_EVENT, u64, void *, u8 *); } MP;

static Thr *me(void) { char c; u64 a = (u64)&c - (u64)stacks; return a < stacks_n ? thr + a / STACK : 0; }
int thread_id(void) { Thr *t = me(); return t ? (int)(t - thr) + 1 : 0; }

/* ---- locks ---- */
static void lock(volatile int *l) { while (xchg_(l, 1)) while (*l) pause_(); }
static void unlock(volatile int *l) { *l = 0; }
static void ap_land(void) { Thr *t = me(); longjmp(t->jb, 1); }
/* a helper that was told to stop does so when it holds nothing that others wait for */
static void kill_point(Thr *t) { if (!t->nokill && t->job && t->job->kill) { t->vec = 2; longjmp(t->jb, 1); } }
/* lib.c calls this around every malloc and free once there are helpers */
extern void (*heap_guard)(int on); extern int guard_depth;
static void heap_hold(int on) {
    Thr *t = me(); int id = t ? (int)(t - thr) + 1 : 0;
    static int depth;
    if (on) {
        if (hlock && howner == id) { depth++; return; }                      /* after a crash inside malloc */
        if (t) t->nokill++;
        while (xchg_(&hlock, 1)) { if (!t) smp_pages(); pause_(); }
        howner = id; depth = 0;
    } else {
        if (depth) { depth--; return; }
        howner = -1; hlock = 0; if (t) { t->nokill--; kill_point(t); }
    }
}
static void heap_drop(void) { if (hlock && howner == thread_id()) { howner = -1; hlock = 0; } }

/* ---- requests to the main core ---- */
volatile u32 works_[16] __attribute__((aligned(64)));
#define lx_work works_[0]                                                        /* counts what the main core should look at soon (fox.c sleeps until it changes) */
int on_main(int (*fn)(void *), void *arg) {
    Thr *t = me(); int r;
    if (!t) return fn(arg);
    t->nokill++; t->rfn = fn; t->rarg = arg; t->req = R_CALL; xadd_(&nreq, 1); xadd_((int *)&lx_work, 1);
    { extern u64 lx_mainwait, lx_mainlong; u64 a = rdtsc_(); while (t->req != R_READY) pause_(); a = rdtsc_() - a; lx_mainwait += a; if (a > lx_mainlong) lx_mainlong = a; }
    r = t->rret; t->req = R_NONE; t->nokill--; kill_point(t);
    return r;
}
/* memory pages come from the firmware too, but may be asked for at any moment, also from the timer interrupt */
void *smp_page(void *p, size_t n) {                                          /* p = 0: get n bytes, else give back */
    Thr *t = me(); void *r;
    t->nokill++; t->rptr = p; t->rsize = n; t->req = R_PAGES; xadd_(&nreq, 1);
    while (t->req != R_READY) pause_();
    r = t->rptr; t->req = R_NONE; t->nokill--; return r;
}
void smp_pages(void) {
    int i; if (!nreq) return;
    for (i = 0; i < nt; i++) { Thr *t = &thr[i];
        if (t->req != R_PAGES) continue;
        t->req = R_WORKING; xadd_(&nreq, -1);
        if (t->rptr) { page_free(t->rptr, t->rsize); t->rptr = 0; } else t->rptr = page_alloc(t->rsize);
        t->req = R_READY; }
}
static int do_req(void *a) { Thr *t = a; return t->rfn(t->rarg); }
extern volatile int pager_work; void pager_main(void);                      /* pages on their way to the swap space or back (pager.c) */
/* called where the main core waits: for keys, for time to pass, or for helpers */
void smp_serve(void) {
    int i; if (pager_work) pager_main(); if (!nreq) return;
    smp_pages();
    for (i = 0; i < nt; i++) { Thr *t = &thr[i]; int r;
        if (t->req != R_CALL) continue;
        t->req = R_WORKING; xadd_(&nreq, -1);
        r = guarded(do_req, t, "a background task"); if (r == -1000 && t->job) t->job->kill = 1;
        t->rret = r; t->req = R_READY; }
}
/* the same, for the loop that waits for keys: a program that starts asks for one file after another, and each question used to wait for a whole round of the loop (network, touchpad, picture).
 * So after an answer it stays for the next question: 0.1 ms, and 6 ms altogether */
int smp_asked(void) { return nreq || pager_work; }      /* somebody waits for the main core */
void smp_serve_more(void) {
    u64 ms = tsc_ms(), t0 = rdtsc_(), last; if (!nreq && !pager_work) return;
    do { smp_serve(); last = rdtsc_(); while (!nreq && !pager_work && rdtsc_() - last < ms / 10) pause_(); } while ((nreq || pager_work) && rdtsc_() - t0 < 6 * ms);
}
/* text printed by a helper is collected, and written by the main core */
static int do_out(void *a) { Thr *t = a; con_write(t->out, t->nout); return 0; }
static void out_flush(Thr *t) { if (t->nout) { on_main(do_out, t); t->nout = 0; } }
int smp_write(const char *s, size_t n) {                                     /* 1: taken care of */
    Thr *t = me(); if (!t) return 0;
    while (n) { size_t k = sizeof t->out - t->nout; if (k > n) k = n; memcpy(t->out + t->nout, s, k); t->nout += (int)k; s += k; n -= k; if (t->nout == sizeof t->out) out_flush(t); }
    return 1;
}

/* ---- giving out work ---- */
static void ipi(Thr *t, u32 cmd) {
    u64 b = rdmsr_(0x1B), tpl = 0; int m = !me();
    if (m) tpl = BS->RaiseTPL(31);
    if (b >> 10 & 1) wrmsr_(0x830, (u64)t->apic << 32 | cmd);
    else { volatile u32 *l = (volatile u32 *)(b & 0xFFFFFF000ULL); while (l[0x300 / 4] >> 12 & 1) pause_(); l[0x310 / 4] = t->apic << 24; l[0x300 / 4] = cmd; }
    if (m) BS->RestoreTPL(tpl);
}
static void nmi(Thr *t) { ipi(t, 0x4400); }
void smp_ipi(int id, u32 cmd) { if (id > 0 && id <= nt) ipi(&thr[id - 1], cmd); }      /* a signal to helper id (thread_id) that runs programs, box.c */
static int working(u32 core) { int i; for (i = 0; i < nt; i++) if (thr[i].core == core && thr[i].job) return 1; return 0; }
static Thr *free_thread(int whole) {                                         /* whole: only cores on which nothing runs */
    int i, s, best = 9; Thr *b = 0;
    for (i = 0; i < nt; i++) { Thr *t = &thr[i];
        if (t->state != READY || t->job) continue;
        s = t->core == main_core ? 2 : working(t->core) ? 1 : 0;
        if (s < best) best = s, b = t; }
    return whole && best > 0 ? 0 : b;
}
static void give(Task *k, int whole) {
    Thr *t; lock(&qlock);
    if ((t = free_thread(whole))) { k->state = RUNNING; t->job = k; } else { k->state = QUEUED; k->order = ++order; nqueued++; }
    unlock(&qlock);
    if (t && use_hlt) nmi(t);
}
static Task *next_task(void) {                                               /* with qlock held */
    int i; Task *b = 0; if (!nqueued) return 0;
    for (i = 0; i < MAXTASK; i++) if (task[i].state == QUEUED && (!b || (int)(task[i].order - b->order) < 0)) b = &task[i];
    if (b) { b->state = RUNNING; nqueued--; }
    return b;
}
static int take_back(Task *k) { int r = 0; lock(&qlock); if (k->state == QUEUED) { k->state = RUNNING; nqueued--; r = 1; } unlock(&qlock); return r; }
static Task *new_task(int (*fn)(void *), void *arg, int par) {
    int i; Task *k = 0; lock(&qlock);
    for (i = 0; i < MAXTASK && !k; i++) if (task[i].state == FREE) k = &task[i];
    if (!k) for (i = 0; i < MAXTASK; i++) if ((task[i].state == DONE || task[i].state == CRASHED) && !task[i].par && (!k || (int)(task[i].order - k->order) < 0)) k = &task[i];
    if (k) { k->fn = fn; k->arg = arg; k->par = par; k->kill = 0; k->result = 0; k->gen = (k->gen + 1) & 0xffff; k->order = ++order; k->state = RUNNING; }
    unlock(&qlock); return k;
}
static Task *task_of(int id) { Task *k; if (id < 0 || (id & 255) >= MAXTASK) return 0; k = &task[id & 255]; return k->state != FREE && k->gen == id >> 8 ? k : 0; }

/* ---- a helper's life ---- */
int smp_exception(u64 vec, u64 *rip, u64 *rsp) {                             /* from on_exception(): 1 = this was a helper */
    Thr *t = me(); if (!t) return 0;
    if (vec == 2) {                                                          /* an NMI: from nmi() above */
        if (*rip >= (u64)hlt_a && *rip < (u64)hlt_b) { *rip = (u64)hlt_b; return 1; }
        if (t->nokill || !t->runs || !t->job || !t->job->kill) return 1;     /* later, in kill_point() */
    }
    t->vec = vec; t->rip = *rip; t->addr = vec == 14 ? cr2_() : 0;
    { u64 a = *rsp & ~7ULL; int i, n = 0; memset(t->by, 0, sizeof t->by); for (i = 0; i < 400 && n < 8; i++) { u64 v, q = a + i * 8; if ((!i || !(q & 4095)) && !mapped(q)) break; v = *(u64 *)q; if (code_call(v)) t->by[n++] = v; } }      /* who called */
    if (!t->runs) { klog("EXCEPTION %d on idle thread %d at %llx\n", (int)vec, (int)(t - thr) + 1, *rip); t->state = STUCK; cli_(); for (;;) idle_hlt(t); }
    *rip = (u64)ap_land; *rsp = (t->jb->r[8] - 1024 & ~(u64)15) - 8;                /* below everything that is still needed */
    return 1;
}
const char *exc_name(int v);
void box_off(void);                                                          /* box.c: a program from Linux has run here */
static void run_job(Thr *t, Task *k) {
    cr3_set(main_cr[3]);                                                     /* the main core may have changed page tables */
    t->before = t->busy; t->since = rdtsc_(); t->nokill = 0; t->nout = 0; t->vec = 0;
    if (!setjmp(t->jb)) { t->runs = 1; kill_point(t); k->result = k->fn(k->arg); t->runs = 0; out_flush(t); k->state = k->state == RUNNING ? DONE : k->state; }
    else {
        t->runs = 0; t->nokill = 1; heap_drop(); fpu_();
        klog("thread %d: task stopped, exception %d at %llx address %llx\n", (int)(t - thr) + 1, (int)t->vec, t->rip, t->addr);
        { char b[500], c[80]; int i, n; code_name(t->rip, c, sizeof c); n = snprintf(b, sizeof b, "%s, from", c); for (i = 0; i < 8 && t->by[i]; i++) if (code_name(t->by[i], c, sizeof c) && n < 400) n += snprintf(b + n, sizeof b - n, " %s", c); klog("  in %s\n", b); }
        if (t->vec != 2 && !k->kill) {
            t->nout = 0; printf("\n" T_BAD "CRASH on processor thread %d: %s" T_TEXT "\n" T_SUB "  at %p%s", (int)(t - thr) + 1, exc_name((int)t->vec), (void *)t->rip, t->vec == 14 ? "" : "\n" T_TEXT);
            if (t->vec == 14) printf(", tried to use address %p\n" T_TEXT, (void *)t->addr);
            out_flush(t);
        }
        k->result = -1000; k->state = CRASHED; t->nokill = 0;
    }
    box_off(); if (t->since) t->busy += rdtsc_() - t->since; t->since = 0;
}
/* guarded() on a helper: a crash inside ends only this part */
int smp_guarded(int (*fn)(void *), void *arg, const char *what) {
    Thr *t = me(); jmp_buf save; int r, nk = t->nokill; memcpy(save, t->jb, sizeof save);
    if (!(r = setjmp(t->jb))) r = fn(arg);
    else {
        t->nokill = nk; heap_drop(); fpu_(); memcpy(t->jb, save, sizeof save);
        if (t->vec == 2) longjmp(t->jb, 1);                                  /* not a crash: the whole task has to stop */
        printf("\n" T_BAD "CRASH in %s: %s" T_TEXT "\n" T_SUB "  at %p" T_TEXT "\n", what, exc_name((int)t->vec), (void *)t->rip); r = -1000;
    }
    memcpy(t->jb, save, sizeof save); return r;
}
static volatile int all_quiet; void power_here(u32 *seen);
/* idle threads look up once, so that none of them keeps the speed that the firmware has left it with */
void smp_nudge(void) { int i; for (i = 0; i < nt; i++) if (thr[i].state == READY && !thr[i].job) { ++*(volatile char *)thr[i].pad; if (use_hlt) nmi(&thr[i]); } }
/* The clocks of two cores (tsc_off in cpu.c): the main core asks, the other one answers with its time. The quickest answer of many is the best one, and what is less than half the
 * way there and back cannot be told from 0 */
extern i64 tsc_off[]; u64 tsc_here(void); static u32 apart, apart_of;        /* the worst of them, in ns, and how exact that is */
static void clock_ask(Thr *t) {
    u64 a, b, x, best = ~(u64)0; i64 o = 0; int i, id = (int)(t - thr) + 1; tsc_off[id] = 0;
    for (i = 1; i <= 300; i++) { a = tsc_here(); t->ping = i; do b = tsc_here(); while (t->pong != i && b - a < tsc_ms() * 2); if (t->pong != i) { while (t->pong != i && tsc_here() - a < tsc_ms() * 20) pause_(); continue; } b = tsc_here(); x = t->told; if (b - a < best) best = b - a, o = (i64)(a + (b - a) / 2 - x); }
    if (best != ~(u64)0) { u64 far = o < 0 ? -o : o, ns = far * 1000000 / tsc_ms(); if (far > best / 2) { tsc_off[id] = o; if (ns > apart) apart = ns > 0xffffffff ? 0xffffffff : (u32)ns; } ns = best / 2 * 1000000 / tsc_ms(); if (ns > apart_of) apart_of = (u32)ns; } t->state = READY;
}
static void clock_tell(Thr *t) { u64 a = tsc_here(); int i; t->ping = t->pong = 0; if (t->state != STARTING) return; t->state = SYNC; while (t->state == SYNC && tsc_here() - a < tsc_ms() * 1500) if ((i = t->ping) != t->pong) t->told = tsc_here(), t->pong = i; }
u32 clock_first(void); void clocks_line(char *o, int n) { if (apart) snprintf(o, n, "up to %u.%03u us apart (put right)", apart / 1000, apart % 1000); else snprintf(o, n, "agree within %u ns", apart_of); snprintf(o + strlen(o), n - strlen(o), "; %u MHz, measured %u.%u", (u32)(tsc_ms() / 1000), clock_first() / 1000, clock_first() / 100 % 10); }
static void ap_loop(void) {
    Thr *t = me(); u64 isr[32], c0 = cr0_(), c4 = cr4_(), fl = flags_(), sel; int i;
    cli_(); sidt_(&t->old); sel = cs_();
    cr0_set((c0 & ~(u64)0xC) | 0x22); cr4_set(c4 | 0x600); fpu_(); wrmsr_(0x277, main_pat); cr3_set(main_cr[3]);
    memset(isr, 0, sizeof isr); isr_table(isr); isr[2] = (u64)isr2;
    for (i = 0; i < 32; i++) { u64 h = isr[i] ? isr[i] : isr[13]; t->idt[i * 2] = (h & 0xffff) | sel << 16 | 0x8E00ULL << 32 | (h >> 16 & 0xffff) << 48; t->idt[i * 2 + 1] = h >> 32; }
    t->r.lim = sizeof t->idt - 1; *(void **)t->r.b = t->idt; lidt_(&t->r);
    clock_tell(t); t->state = READY;
    while (!t->leave) {
        Task *k; power_here(&t->pw); k = t->job;
        if (!k) { if (use_hlt) idle_hlt(t); else idle_mwait(t); continue; }
        run_job(t, k);
        lock(&qlock); t->job = t->leave ? 0 : next_task(); unlock(&qlock);
    }
    /* the main core wakes helpers with NMIs. The last one must arrive while our own table is loaded: the firmware's handler takes it for a crash */
    t->state = GOING; while (!all_quiet) pause_();
    lidt_(&t->old); cr0_set(c0); cr4_set(c4); flags_set(fl); t->state = OFF;
}
static void ap_main(void *a) { Thr *t = a; on_stack(stacks + (t - thr + 1) * STACK - 64, ap_loop); }

/* ---- starting and stopping ---- */
static void topology(void) {
    u32 c[4]; shift = 0; cpuid_(1, c); main_apic = c[1] >> 24; cpuid_(0, c);
    if (c[0] >= 11) { u32 d[4]; cpuid_(11, d); if (d[1] & 0xffff) { shift = d[0] & 31; main_apic = d[3]; } }
    if (!shift) { cpuid_(0x80000000, c); if (c[0] >= 0x8000001E && c[0] < 0x80010000) { u32 d[4]; cpuid_(0x80000001, d); if (d[2] >> 22 & 1) { cpuid_(0x8000001E, d); if (d[1] >> 8 & 255) shift = 1; } } }
    main_core = main_apic >> shift;
}
static void cfg_write(const char *state) { char b[80]; int n = snprintf(b, sizeof b, "start=%s\nthreads=%s\nidle=%s\n", state, off ? "off" : smt ? "all" : "cores", use_hlt ? "hlt" : "mwait"); if (!sys.readonly) write_note("/system/cores.cfg", b); }
static int start(void) {
    EFI_GUID g = {0x3fdda605,0xa76e,0x4f46,{0xad,0x29,0x12,0xf4,0x53,0x1b,0x3d,0x08}}; MP *mp; u64 all = 0, on = 0, t0; u32 c[4]; int i, j, k; char *cfg, v[16];
    if (started) return nt;
    if (sys.safemode || sys.installer) { strcpy(why, "only the main core is used by the installer and in safe mode"); return 0; }
    started = 1; all_quiet = 0; topology();
    cpuid_(1, c); use_hlt = !(c[2] >> 3 & 1) || c[2] >> 31;                  /* in a virtual machine hlt gives the time back to the host */
    if ((cfg = read_file("/system/cores.cfg", 0))) {
        if (cfg_get(cfg, "threads", v, 16)) off = !strcmp(v, "off"), smt = strcmp(v, "cores") != 0;
        if (cfg_get(cfg, "idle", v, 16)) use_hlt = !strcmp(v, "hlt") || !(c[2] >> 3 & 1);
        if (cfg_get(cfg, "start", v, 16) && !strcmp(v, "trying")) { off = 1; cfg_write("failed"); free(cfg); strcpy(why, "switched off: the last start stopped while waking the other cores (cores all tries again)"); return 0; }
        free(cfg);
    }
    if (off) { strcpy(why, "switched off (cores all switches them on)"); return 0; }
    if (!(mp = locate(g)) || EFI_ERR(mp->Count(mp, &all, &on)) || all < 2) { strcpy(why, "the firmware offers only one processor"); return 0; }
    if (all > MAXT) all = MAXT;
    if (!thr) { u8 *p = page_alloc(sizeof(Thr) * MAXT + 64); if (p) memset(p, 0, sizeof(Thr) * MAXT + 64); thr = (Thr *)p; stacks = page_alloc(all * STACK); }
    if (!thr || !stacks) { strcpy(why, "not enough memory"); return 0; }
    main_cr[3] = cr3_(); cpuid_(1, c); main_pat = rdmsr_(0x277); crc32(0, "", 0);          /* fills its table now, not twice at once later */
    for (i = 0, k = 0; i < (int)all; i++) {
        u32 b[64]; Thr *t = &thr[k]; memset(b, 0, sizeof b);
        if (EFI_ERR(mp->Info(mp, i, b)) || b[2] & 1 || !(b[2] & 2)) continue;  /* the main one, or switched off */
        t->num = i; t->apic = b[0]; t->core = t->apic >> shift; t->second = t->core == main_core; t->load = 0; t->job = 0; t->leave = 0; t->req = 0; t->runs = 0; t->nokill = 0; t->busy = t->since = t->seen = 0;
        for (j = 0; j < k; j++) if (thr[j].core == t->core) t->second = 1;
        if (t->second && !smt) continue;
        k++;
    }
    if (!k) { strcpy(why, "no other processor thread to use"); return 0; }
    cfg_write("trying"); apart = apart_of = 0;
    stacks_n = all * STACK;
    for (i = 0; i < k; i++) {
        Thr *t = &thr[i]; EFI_STATUS s; t->state = STARTING;
        if (!t->ev) BS->CreateEvent(0, 0, 0, 0, &t->ev);
        for (t0 = ticks_ms(); (s = mp->This(mp, ap_main, t->num, t->ev, 0, t, 0)) == (0x8000000000000000ULL | 6) && ticks_ms() - t0 < 500; ) BS->Stall(1000);   /* not ready: still on its way out */
        if (EFI_ERR(s)) { t->state = STUCK; klog("cores: thread %d refused: %llx\n", t->num, s); }
    }
    for (t0 = ticks_ms(), j = 0; ticks_ms() - t0 < 1000; pause_()) { for (i = j = 0; i < k; i++) { if (thr[i].state == SYNC) clock_ask(&thr[i]); j += thr[i].state == STARTING; } if (!j) break; }
    for (i = j = 0; i < k; i++) { if (thr[i].state == READY) j++; else thr[i].state = STUCK; }
    heap_guard = heap_hold; nt = k; cfg_write("ok");
    if (!j) { nt = 0; strcpy(why, "the other processor threads did not answer"); }
    klog("cores: %d of %d helper threads ready, %d threads a core, idle with %s\n", j, k, 1 << shift, use_hlt ? "hlt" : "mwait"); { char w[120]; clocks_line(w, sizeof w); klog("cores: their clocks %s\n", w); }
    return nt;
}
static void kill_tasks(int par, u64 lo, u64 hi) {                            /* par: those of parallel(); else code in lo..hi */
    int i, left; u64 t0 = ticks_ms();
    if (!nt) return;
#define MINE(k) ((k)->state == RUNNING || (k)->state == QUEUED) && (par ? (k)->par : (u64)(k)->fn >= lo && (u64)(k)->fn < hi)
    lock(&qlock); for (i = 0; i < MAXTASK; i++) { Task *k = &task[i]; if (MINE(k)) { if (k->state == QUEUED) k->state = CRASHED, nqueued--; else k->kill = 1; } } unlock(&qlock);
    do {
        for (i = left = 0; i < nt; i++) { Thr *t = &thr[i]; Task *k = t->job;
            if (!k || !k->kill || k->state != RUNNING) continue;
            left++; if (t->req == R_CALL) { t->req = R_WORKING; xadd_(&nreq, -1); t->rret = -1; t->req = R_READY; }
            else if (t->req != R_WORKING) nmi(t); }
        smp_pages(); if (left) BS->Stall(50);
    } while (left && ticks_ms() - t0 < 300);
}
void smp_forget(u64 base, u64 size) { kill_tasks(0, base, base + size); }    /* live code is about to be removed */
void smp_stop(void) {                                                       /* before a restart, or to change the settings */
    web_halt(); lx_terms_end();
    int i, n; u64 t0; if (!nt) { started = 0; return; }
    kill_tasks(0, 0, ~(u64)0); lock(&qlock); for (i = 0; i < nt; i++) thr[i].leave = 1; unlock(&qlock);
    for (t0 = ticks_ms(); ticks_ms() - t0 < 200; pause_()) { for (i = n = 0; i < nt; i++) if (thr[i].state == READY) { n++; if (use_hlt) nmi(&thr[i]); } if (!n) break; BS->Stall(100); }
    BS->Stall(200); all_quiet = 1; for (t0 = ticks_ms(); ticks_ms() - t0 < 200; pause_()) { for (i = n = 0; i < nt; i++) if (thr[i].state == GOING) n++; if (!n) break; }
    nt = 0; started = 0;
}

/* ---- for programs ---- */
static struct { void (*fn)(void *, int); void *arg; volatile int next; int n; } P; static volatile int p_on; static int p_depth, p_limit;
static int p_help(void *a) { int i; while ((i = xadd_(&P.next, 1)) < P.n) P.fn(P.arg, i); return 0; }
static void breathe(void) { static u64 last; u64 t; smp_serve(); check_break(); if ((t = ticks_ms()) - last > 250) { last = t; if (!sys.safemode) { void nv_beat(void); nv_beat(); acpi_tick(); thermal_tick(); } } }
void parallel(void (*fn)(void *arg, int i), void *arg, int n) {
    Task *k[MAXT]; int i, m, whole = p_limit < 0, bad = 0;
    if (n < 2 || me() || p_on || !start() || p_limit == 1) { for (i = 0; i < n; i++) { fn(arg, i); if (!me()) breathe(); } return; }
    P.fn = fn; P.arg = arg; P.n = n; P.next = 0; p_depth = guard_depth; p_on = 1;
    for (m = 0; m < nt && m < n - 1; m++) {
        lock(&qlock); i = free_thread(whole) != 0; unlock(&qlock);
        if (!i || !(k[m] = new_task(p_help, 0, 1))) break;
        give(k[m], whole);
    }
    while ((i = xadd_(&P.next, 1)) < n) { fn(arg, i); breathe(); }
    for (i = 0; i < m; i++) {
        if (!take_back(k[i])) while (k[i]->state == RUNNING) { u64 a = rdtsc_(); breathe(); pause_(); cpu_idle(rdtsc_() - a); }
        if (k[i]->state == CRASHED) bad = 1;
        k[i]->state = FREE;
    }
    p_on = 0; if (bad) stop_program();
}
/* a program was stopped half-way (guarded() in cpu.c): its helpers must not go on with memory that is gone */
void fib_unwind(int depth);
void smp_unwind(int depth) { int i; fib_unwind(depth); heap_drop(); if (!p_on || p_depth < depth) return; P.next = P.n; kill_tasks(1, 0, 0); for (i = 0; i < MAXTASK; i++) if (task[i].par && task[i].state != RUNNING) task[i].state = FREE; p_on = 0; }
int parallel_free(void) { return !p_on && !me(); }      /* may parallel() be used here? Not while another one goes on */
int spawn(int (*fn)(void *), void *arg) {
    Task *k; int id;
    if (!me()) start();
    if (!(k = new_task(fn, arg, 0))) return -1;
    id = (int)(k - task) | k->gen << 8;
    if (nt) give(k, 0); else { k->result = fn(arg); k->state = DONE; }
    return id;
}
int task_done(int id) { Task *k = task_of(id); if (!me()) smp_serve(); return !k || k->state == DONE || k->state == CRASHED; }
int task_join(int id) {
    Task *k = task_of(id); int r; if (!k) return -1;
    if (take_back(k)) { if (me()) { k->result = k->fn(k->arg); } else { k->result = guarded(k->fn, k->arg, "a background task"); } k->state = DONE; }
    while (k->state == RUNNING) if (me()) pause_(); else { u64 a = rdtsc_(); breathe(); pause_(); cpu_idle(rdtsc_() - a); }
    r = k->result; k->state = FREE; return r;
}
int waiting(int id) { Task *k = task_of(id); return k && k->state == QUEUED; }
void task_stop(int id) {
    Task *k = task_of(id); int i; u64 t0 = ticks_ms(); if (!k) return;
    if (take_back(k)) k->state = CRASHED; k->kill = k->state == RUNNING;
    while (k->state == RUNNING && ticks_ms() - t0 < 300 && !me()) {
        for (i = 0; i < nt; i++) { Thr *t = &thr[i]; if (t->job != k) continue; if (t->req == R_CALL) { t->req = R_WORKING; xadd_(&nreq, -1); t->rret = -1; t->req = R_READY; } else if (t->req != R_WORKING) nmi(t); }
        smp_pages(); BS->Stall(50);
    }
    if (k->state != RUNNING) k->state = FREE;
}
int cores(void) { return (me() ? nt : start()) + 1; }
int smp_ready(void) { return start() > 0; }
int smp_threads(void) { int i, n = 0; start(); for (i = 0; i < nt; i++) n += thr[i].state == READY && !thr[i].job; return n; }      /* helpers that have nothing to do; starts them */
int smp_free(void) { int i, n = 0; for (i = 0; i < nt; i++) n += thr[i].state == READY && !thr[i].job; return n; }      /* the same, for a helper that asks */
int smp_active(void) { int i; if (nreq) return 1; for (i = 0; i < nt; i++) if (thr[i].job) return 1; return 0; }

/* ---- how busy ---- */
void smp_sample(u64 d, int load) {                                          /* every half second, from cpu.c */
    int i, n = 1; main_load = load;
    for (i = 0; i < nt; i++) { Thr *t = &thr[i]; u64 s = t->since, b = t->busy + (s ? rdtsc_() - s : 0); t->load = b > t->seen ? (int)((b - t->seen) * 100 / d) : 0; if (t->load > 100) t->load = 100; t->seen = b; n += t->load > 0; }
    sys.busy = n;
}
/* a job that sleeps (a core of Linux with nothing to do, vm.c) keeps its thread, but does not count as busy meanwhile */
void smp_asleep(int on) { Thr *t = me(); u64 n = rdtsc_(); if (!t || !t->job) return; if (on && t->since) { t->busy += n - t->since; t->since = 0; } else if (!on && !t->since) t->since = n; }
/* for proc.c. Thread 0 is the main core */
int smp_count(void) { return nt; } int smp_load(int i) { return i < 1 ? main_load : i <= nt ? thr[i - 1].load : 0; } int smp_core(int i) { return i < 1 ? (int)main_core : i <= nt ? (int)thr[i - 1].core : 0; }
int smp_job(int i) { Task *k = i < nt ? thr[i].job : 0; return k && k->state == RUNNING ? k->gen << 8 | (int)(k - task) : -1; }
void *task_work(int id) { Task *k = task_of(id); return k ? (void *)k->fn : 0; }      /* what it runs */
int task_load(int id, u64 *ms) { Task *k = task_of(id); int i; *ms = 0; if (k) for (i = 0; i < nt; i++) if (thr[i].job == k) { u64 s = thr[i].since; *ms = (thr[i].busy - thr[i].before + (s ? rdtsc_() - s : 0)) / tsc_ms(); return thr[i].load; } return 0; }
static u32 mandel_row(int y) { int x, n; u32 s = 0; for (x = 0; x < 160; x++) { double cr = x / 80.0 - 1.5, ci = y / 100.0 - 1, a = 0, b = 0, t; for (n = 0; n < 400 && a * a + b * b < 4; n++) t = a * a - b * b + cr, b = 2 * a * b + ci, a = t; s = s * 31 + n; } return s; }
typedef struct { u32 sum[1600]; } Bench;
static void bench_row(void *a, int i) { ((Bench *)a)->sum[i] = mandel_row(i % 200); }
static int bench(void) {
    Bench *b = malloc(sizeof *b); int step, i, rows, whole = 0; u32 ref = 0, s; u64 t, one = 0; double first = 0;
    for (i = 0; i < nt; i++) { for (step = 0; step < i; step++) if (thr[step].core == thr[i].core) break; whole += step == i && thr[i].core != main_core; } whole++;
    t = rdtsc_(); for (i = 0; i < 20; i++) mandel_row(i * 10); one = (rdtsc_() - t) / 20 + 1;
    rows = (int)(1200 * tsc_ms() / one) / 200 * 200; if (rows < 200) rows = 200; if (rows > 1600) rows = 1600;
    printf("The same calculation, shared by more and more of the processor:\n");
    for (step = 0; step < 3; step++) {
        int n = step == 0 ? 1 : step == 1 ? whole : nt + 1;
        if (step && n == 1 || step == 2 && n == whole) continue;
        p_limit = step == 0 ? 1 : step == 1 ? -1 : 0; t = rdtsc_(); parallel(bench_row, b, rows); t = rdtsc_() - t; p_limit = 0;
        for (s = 0, i = 0; i < rows; i++) s = s * 31 + b->sum[i];
        if (!step) ref = s, first = (double)t;
        printf(T_SUB "  %-26s" T_TEXT "%6d ms", step == 0 ? "1 thread" : step == 1 ? "1 thread on every core" : "all threads", (int)(t / tsc_ms()));
        if (step) printf(T_HI "   %d.%d times as fast" T_TEXT, (int)(first / t), (int)(first * 10 / t) % 10); printf(s == ref ? "\n" : T_BAD "   WRONG RESULT" T_TEXT "\n"); redraw();
    }
    free(b); return 0;
}
static const char *use(char *b, Thr *t) { if (t->state != READY) return "does not answer"; sprintf(b, "%d%%", t->load); return b; }
const char *cores_mode(void) { return off ? "off" : smt ? "all" : "cores"; }
int c_cores(int c, char **v) {
    int i, j, n = 1; char a[24], b[24];
    if (c > 1 && !strcmp(v[1], "test")) { p_limit = 0; if (!start()) { printf("Only the main core is in use: %s.\n", why); return 1; } return bench(); }
    if (c > 1) {
        if (strcmp(v[1], "all") && strcmp(v[1], "cores") && strcmp(v[1], "off")) { printf("usage: cores [all | cores | off | test]\n  all    every thread (hyperthreading)\n  cores  one thread on every core\n  off    only the main core\n"); return 1; }
        if (sys.safemode || sys.installer) { printf("Only the main core is used by the installer and in safe mode.\n"); return 1; }
        { int gpu_busy(void); if (gpu_busy()) return 1; } start(); acpi_wait(); smp_stop(); off = v[1][0] == 'o'; smt = v[1][0] == 'a'; why[0] = 0; cfg_write("ok");
    }
    start(); cpu_usage();
    for (i = 0; i < nt; i++) if (!thr[i].second) n++;
    printf(T_SUB "%-12s" T_TEXT "%s\n", "processor", sys.cpu);
    if (!nt) { printf(T_SUB "%-12s" T_TEXT "1 of %d threads: %s\n", "in use", sys.cpus, why); return 0; }
    printf(T_SUB "%-12s" T_TEXT "%d of %d threads, on %d core%s%s\n", "in use", nt + 1, sys.cpus, n, n == 1 ? "" : "s", !smt ? " (one on every core)" : shift ? " (hyperthreading)" : "");
    { char w[120]; clocks_line(w, sizeof w); printf(T_SUB "%-12s" T_TEXT "%s\n", "clocks", w); }
    for (i = -1; i < nt; i++) {
        u32 core = i < 0 ? main_core : thr[i].core; Thr *s = 0;
        if (i >= 0 && thr[i].second) continue;
        for (j = 0; j < nt; j++) if (j != i && thr[j].core == core) s = &thr[j];
        if (i < 0) sprintf(a, "%d%%", main_load);
        printf(T_SUB "core %-7u" T_TEXT "%-6s", core, i < 0 ? a : use(a, &thr[i])); if (s) printf("%-6s", use(b, s)); printf(T_SUB "%s" T_TEXT "\n", i < 0 ? "  screen, keyboard, programs" : "");
    }
    printf(T_SUB "cores test shows what they are worth." T_TEXT "\n");
    return 0;
}
