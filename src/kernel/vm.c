/* A PC inside the PC: runs Linux beside sildenOS, with the processor's own help (AMD-V, also called SVM).
 *
 * Every processor core that Linux sees is one of the helper threads of smp.c, which does nothing else as long as Linux runs.
 * The main core goes on with the screen, keys and touchpad. Linux only sees memory that was set aside for it: the processor
 * itself translates each of its addresses (nested paging), so nothing it does can touch sildenOS or the disks.
 *
 * The pretended PC has no BIOS and no real devices: memory, processors (each with its interrupt controller, x2APIC, and its
 * timer), the old interrupt controller for devices (two 8259), a clock, and a serial port that carries text.
 * AMD's manual, volume 2, chapter 15 and appendix B, describes what the numbers in here mean. */
#include "vm.h"
#include "pass.h"
extern int steam_on;
u64 rdmsr_(u32 m); void wrmsr_(u32 m, u64 v); u64 rdtsc_(void); extern i64 tsc_off[]; int thread_id(void); u64 cr4_(void); void cr4_set(u64); void sidt_(void *p); void lidt_(void *p); u64 cs_(void); void pause_(void); void fpu_(void); int xchg_(volatile int *p, int v); long long js_wall_ms(void);
void vm_doze(volatile u32 *p, u32 seen); void vm_enter(u64 vmcb, u64 *regs, u64 host); void vm_hlt(void); void vm_window(void); void vm_irq(void); void cpuid2(u32 leaf, u32 sub, u32 *out); void or_(volatile u32 *p, u32 bits); void clr_(volatile u32 *p, u32 bits); u64 xgetbv_(void); void xsetbv_(u64 v); int smp_threads(void); extern int *nobreak; extern volatile int brk_flag; extern u32 vm_frames; void vm_rest(int ms);
void power_here(u32 *seen);                                                  /* power.c: how fast this core may run */
u64 vm_lapic;                                                                /* where the real interrupt controller is */
asm(".text\n"
".globl vm_enter\nvm_enter:\n push %rbx\n push %rbp\n push %rdi\n push %rsi\n push %r12\n push %r13\n push %r14\n push %r15\n push %rdx\n push %r8\n"
" .byte 0x0f,0x01,0xdd\n"                                                    /* clgi: from here on nothing interrupts */
" mov %r8,%rax\n .byte 0x0f,0x01,0xdb\n mov %rcx,%rax\n"                     /* vmsave: our own FS, GS, TR ... */
" mov (%rdx),%rbx\n mov 24(%rdx),%rsi\n mov 32(%rdx),%rdi\n mov 40(%rdx),%rbp\n mov 48(%rdx),%r8\n mov 56(%rdx),%r9\n mov 64(%rdx),%r10\n mov 72(%rdx),%r11\n mov 80(%rdx),%r12\n mov 88(%rdx),%r13\n mov 96(%rdx),%r14\n mov 104(%rdx),%r15\n mov 8(%rdx),%rcx\n mov 16(%rdx),%rdx\n"
" .byte 0x0f,0x01,0xda\n sti\n .byte 0x0f,0x01,0xd8\n cli\n .byte 0x0f,0x01,0xdb\n"        /* vmload, vmrun, vmsave */
" push %rdx\n mov 16(%rsp),%rdx\n mov %rbx,(%rdx)\n mov %rcx,8(%rdx)\n mov %rsi,24(%rdx)\n mov %rdi,32(%rdx)\n mov %rbp,40(%rdx)\n mov %r8,48(%rdx)\n mov %r9,56(%rdx)\n mov %r10,64(%rdx)\n mov %r11,72(%rdx)\n mov %r12,80(%rdx)\n mov %r13,88(%rdx)\n mov %r14,96(%rdx)\n mov %r15,104(%rdx)\n"
" pop %rax\n mov %rax,16(%rdx)\n pop %rax\n .byte 0x0f,0x01,0xda\n pop %rdx\n"
" pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rsi\n pop %rdi\n pop %rbp\n pop %rbx\n .byte 0x0f,0x01,0xdc\n ret\n"      /* stgi */
".globl vm_hlt\nvm_hlt:\n sti\n hlt\n cli\n ret\n.globl vm_window\nvm_window:\n sti\n nop\n nop\n cli\n ret\n"
/* an interrupt of the real controller while a core belongs to Linux: only says "seen", vcpu_run() looks why */
".globl vm_irq\nvm_irq:\n push %rax\n push %rcx\n push %rdx\n mov $0x1b,%ecx\n rdmsr\n test $0x400,%eax\n jne 1f\n mov vm_lapic(%rip),%rax\n xor %ecx,%ecx\n mov %ecx,0xb0(%rax)\n jmp 2f\n1:\n mov $0x80b,%ecx\n xor %eax,%eax\n xor %edx,%edx\n wrmsr\n2:\n pop %rdx\n pop %rcx\n pop %rax\n iretq\n"
".globl cpuid2\ncpuid2:\n push %rbx\n mov %ecx,%eax\n mov %edx,%ecx\n cpuid\n mov %eax,(%r8)\n mov %ebx,4(%r8)\n mov %ecx,8(%r8)\n mov %edx,12(%r8)\n pop %rbx\n ret\n"
".globl or_\nor_:\n .byte 0xf0,0x09,0x11\n ret\n"                            /* lock or %edx,(%rcx) */
".globl vm_doze\nvm_doze:\n mov %rcx,%r8\n mov %edx,%r9d\n mov %rcx,%rax\n xor %ecx,%ecx\n xor %edx,%edx\n .byte 0x0f,0x01,0xc8\n cmp %r9d,(%r8)\n jne 1f\n xor %eax,%eax\n xor %ecx,%ecx\n .byte 0x0f,0x01,0xc9\n1:\n ret\n"              /* monitor, mwait: sleep until somebody writes there */
".globl clr_\nclr_:\n not %edx\n .byte 0xf0,0x21,0x11\n ret\n"                    /* lock and %edx,(%rcx) */
".globl xgetbv_\nxgetbv_:\n xor %ecx,%ecx\n .byte 0x0f,0x01,0xd0\n shl $32,%rdx\n or %rdx,%rax\n ret\n"
".globl xsetbv_\nxsetbv_:\n mov %rcx,%rax\n mov %rcx,%rdx\n shr $32,%rdx\n xor %ecx,%ecx\n .byte 0x0f,0x01,0xd1\n ret\n");

enum { RBX, RCX, RDX, RSI, RDI, RBP, R8, MAXV = 12, POOL = 16, V_TIMER = 0xF0, V_KICK = 0xF1, RING = 1 << 16 };
enum { WAIT_INIT, WAIT_SIPI, RUNS };                                         /* a core before Linux starts it */
typedef struct {
    u8 *cb; u64 cbp, host; u64 r[14]; int id, state, extint; u32 phys;       /* cb: the control block (VMCB), what the processor loads and stores */
    volatile int inside, sipi, init, dead; volatile u32 irr[8]; u32 isr[8]; u32 tpr, svr, lvt[8], ldr, esr, icr_n, div; u64 deadline, armed, period; u64 icr, ratio;
    volatile int within; u64 xcr0, halted; volatile u64 nap, exits; u32 tlb; u32 msr_odd[8]; u32 pw; int nodd, task; u64 count[8];     /* count: interrupts, cpuid, registers, ports, halts, memory, windows, others */
} Vcpu;
typedef struct { u8 irr, imr, isr, base, init, read_isr, level, auto_eoi; } Pic;
static struct {
    int on, n, threads; volatile int stop, frozen; Vcpu *v; u64 low, high; u64 *unit; u32 nunit; volatile u32 given; volatile int mlock; u64 pool[POOL]; volatile int npool; int quiet; volatile u32 tlb, wants; u64 *npt; u8 *iopm, *msrpm, *pages; u64 npages, used, tsc_khz, start;
    volatile int plock, why; int stuck; u64 off; char msg[300]; Pic pic[2]; u32 intr; u8 ier, lcr, mcr, scr, dll, dlm, fcr, cmos, port61; int thri; u8 rx[1024]; volatile int rxh, rxt;
    long long wall; u64 ended; char *ring; volatile u32 head, tail; int status; char state[80];
} M;
enum { W_NONE, W_OFF, W_STOPPED, W_ERROR };                                  /* why it ended */
#define VB(o) (v->cb[o])
#define VW(o) (*(u16 *)(v->cb + (o)))
#define VD(o) (*(u32 *)(v->cb + (o)))
#define VQ(o) (*(u64 *)(v->cb + (o)))
#define RAX_ VQ(0x5F8)
static void lock(volatile int *l) { while (xchg_(l, 1)) while (*l) pause_(); }
static void unlock(volatile int *l) { *l = 0; }
int gpu_on(void), gpu_busy(void), gpu_fault(const char *n); void gpu_char(int c), gpu_aside(void), gpu_tick(void);      /* gpu.c: the graphics card and its guard */
static void quit(int why, const char *f, ...) { if (xchg_(&M.why, M.why ? M.why : why) == W_NONE) { va_list a; va_start(a, f); vsnprintf(M.msg, sizeof M.msg, f, a); va_end(a); } M.stop = 1; }

/* ---- memory ---- */
static u8 *page(int n) { u8 *p; if (M.used + n > M.npages) return 0; p = M.pages + M.used * 4096; M.used += n; return p; }
/* Linux may use a lot of memory, but only gets what it touches: in units of 2 MB. The first touch of a unit ends vmrun (nested page fault), and
 * the unit gets memory; the main core keeps some ready, because only it may ask the firmware. When Linux says that it does not
 * need a unit any more (free page reporting, vmdev.c), it goes back to the firmware. Memory: from 0 to low, and from 4 GB on. */
#define UNIT 0x200000ULL
void vm_cut(const char *why);
static u64 *npt_leaf(u64 a) { u64 *t = M.npt; int s; for (s = 39; s > 21; s -= 9) { u64 *e = &t[a >> s & 511]; if (!*e) { u8 *p = page(1); static u64 none; if (!p) { vm_cut("that Linux has used up the room for its page tables"); return &none; } *e = (u64)p | 7; } t = (u64 *)(*e & 0xFFFFFFFFFF000ULL); } return &t[a >> 21 & 511]; }
static int unit_of(u64 a) { if (a < M.low) return (int)(a / UNIT); if (a >= 1ull << 32 && a - (1ull << 32) < M.high) return (int)((a - (1ull << 32) + M.low) / UNIT); return -1; }
static u64 *old_; static u32 nold;                                             /* memory of a Linux that has ended, kept for the next one */
#ifdef NOJOIN                                                          /* a firmware that never joins them, for tests: they are lost */
#define EDGE(p, n) ((void)(p))
#else
#define EDGE(p, n) page_free(p, n)
#endif
static u64 unit_get(void) {                                                   /* from the firmware, on a 2 MB border: ask for more, give back what sticks out */
    u8 *p; u64 a, e; if (nold) return old_[--nold]; if (!(p = page_alloc(2 * UNIT - 4096))) return 0; a = ((u64)p + UNIT - 1) & ~(UNIT - 1); e = (u64)p + 2 * UNIT - 4096; if (a > (u64)p) EDGE(p, a - (u64)p); if (e > a + UNIT) EDGE((void *)(a + UNIT), e - a - UNIT); return a;
}
/* so many units at once, for a Linux that gets all of its memory at the start. In pieces of 1 GB, or smaller ones when there are none: not every firmware joins what it gets back with what lies beside it,
 * and then each unit from unit_get() costs twice as much */
void *page_try(size_t n);
static void gather(u32 want) {
    u32 size = 512, i; u64 *b; if (want <= nold || !(b = calloc(want, 8))) return; memcpy(b, old_, nold * 8); free(old_); old_ = b;
    while (nold < want && size) { u32 n = want - nold < size ? want - nold : size; u8 *p = page_try(n * UNIT + UNIT - 4096); u64 a, e; if (!p) { size /= 2; continue; } a = ((u64)p + UNIT - 1) & ~(UNIT - 1); e = (u64)p + n * UNIT + UNIT - 4096; if (a > (u64)p) EDGE(p, a - (u64)p); if (e > a + n * UNIT) EDGE((void *)(a + n * UNIT), e - a - n * UNIT); for (i = 0; i < n; i++) old_[nold++] = a + i * UNIT; }
    klog("vm: %u of %u MB in large pieces\n", nold * 2, want * 2);
}
static int refill(int most) { int n = 0; while (M.npool < POOL && n < most) { u64 a = unit_get(); if (!a) break; lock(&M.mlock); if (M.npool < POOL) M.pool[M.npool++] = a, a = 0; unlock(&M.mlock); if (a) { page_free((void *)a, UNIT); break; } n++; } return n; }
static u8 *give(int u) {
    u64 a = 0, old; int main_ = !thread_id(); if ((old = M.unit[u])) return (u8 *)old;
    for (;;) { lock(&M.mlock); if (M.npool) a = M.pool[--M.npool]; unlock(&M.mlock); if (a) break; if (M.stop) return 0; if (main_) { if (!refill(8)) return 0; } else { M.wants = 1; vm_work++; pause_(); } }
    memset((void *)a, 0, UNIT); lock(&M.mlock); if (!M.unit[u]) { u64 g = u * UNIT; if (g >= M.low) g += (1ull << 32) - M.low; *npt_leaf(g) = a | 0x87; M.unit[u] = a; M.given++; a = 0; }      /* present, writable, for user, large */
    if (a && M.npool < POOL) M.pool[M.npool++] = a, a = 0; old = M.unit[u]; unlock(&M.mlock); if (a && main_) page_free((void *)a, UNIT); return (u8 *)old;
}
u8 *vm_mem(u64 a) { int u = unit_of(a); u8 *p; if (u < 0 || !M.unit) return 0; p = M.unit[u] ? (u8 *)M.unit[u] : give(u); return p ? p + (a & (UNIT - 1)) : 0; }
#define gp vm_mem
static void kick(Vcpu *t);
/* the windows of a real device (pass.c) */
static int window(u64 a, u64 host, int large) {
    u64 *e, *t; int ok = 0; lock(&M.mlock); e = npt_leaf(a); if (large && !*e) *e = host | 0x87, ok = 1;
    else { if (!*e) *e = (u64)page(1); if (*e) { *e |= 7; ok = 1; if (!(*e & 0x80)) { t = (u64 *)(*e & 0xFFFFFFFFFF000ULL); t[a >> 12 & 511] = (large ? host + (a & 0x1FF000) : host) | 7; } } } unlock(&M.mlock); return ok;
}
void vm_unmap(u64 a, u64 n) { u64 e = a + n; int i; if (!M.npt) return; lock(&M.mlock); for (; a < e; a = (a | (UNIT - 1)) + 1) { u64 *l = npt_leaf(a), *t, k; if (!(*l & 1)) continue; if (*l & 0x80) { *l = 0; continue; } t = (u64 *)(*l & 0xFFFFFFFFFF000ULL); for (k = a; k < e && k <= (a | (UNIT - 1)); k += 4096) t[k >> 12 & 511] = 0; } unlock(&M.mlock); xchg_((volatile int *)&M.tlb, (int)M.tlb + 1); for (i = 0; i < M.n; i++) kick(&M.v[i]); }
u32 vm_phys(int d, int logical) { int i; for (i = 0; i < M.n; i++) if (logical ? d >> i & 1 : d == i) return M.v[i].phys; return M.v[0].phys; }
void vm_memory_back(u64 a, u64 n) {
    u64 e = a + n, got[64]; int k = 0, i; a = (a + UNIT - 1) & ~(UNIT - 1); if (thread_id()) return;
    for (; a + UNIT <= e || k; a += UNIT) {
        if (a + UNIT <= e && k < 64) { int u = unit_of(a); if (u < 0) continue; lock(&M.mlock); if (M.unit[u]) { *npt_leaf(a) = 0; got[k++] = M.unit[u]; M.unit[u] = 0; M.given--; } unlock(&M.mlock); if (k < 64 && a + 2 * UNIT <= e) continue; }
        if (!k) continue; xchg_((volatile int *)&M.tlb, (int)M.tlb + 1);                  /* xchg: seen by all before "within" is read */
        for (i = 0; i < M.n; i++) { Vcpu *v = &M.v[i]; u64 x = v->exits; if (!v->within) continue; kick(v); while (v->within && v->exits == x && !M.stop) pause_(); }      /* no core may still remember where it was */
        while (k) page_free((void *)got[--k], UNIT);
    }
}
static int gw(u64 a, const void *d, u64 n) { const u8 *s = d; while (n) { u8 *p = gp(a); u64 k = 4096 - (a & 4095); if (k > n) k = n; if (!p) return 0; memcpy(p, s, k); s += k; a += k; n -= k; } return 1; }

/* ---- the real interrupt controller of this core ---- */
static int x2(void) { return rdmsr_(0x1B) >> 10 & 1; }                       /* it is reached through registers, not memory */
void la_w(u32 r, u32 x) { if (x2()) wrmsr_(0x800 + (r >> 4), x); else *(volatile u32 *)(vm_lapic + r) = x; }
u32 la_r(u32 r) { return x2() ? (u32)rdmsr_(0x800 + (r >> 4)) : *(volatile u32 *)(vm_lapic + r); }
static void kick(Vcpu *t) {
    int m = !thread_id(); u64 tpl = 0; if (!t->inside) return; if (m) tpl = BS->RaiseTPL(31);                      /* the main core shares its controller with the firmware */
    if (x2()) wrmsr_(0x830, (u64)t->phys << 32 | 0x4000 | V_KICK); else { while (la_r(0x300) >> 12 & 1) pause_(); la_w(0x310, t->phys << 24); la_w(0x300, 0x4000 | V_KICK); }
    if (m) BS->RestoreTPL(tpl);
}

/* ---- Linux's interrupt controllers ---- */
static void raise_v(Vcpu *t, int vec) { or_(&t->irr[vec >> 5], 1u << (vec & 31)); kick(t); }
void vm_msi(u64 a, u32 d) { int to = (int)(a >> 12 & 255), lg = (int)(a >> 2 & 1), i; for (i = 0; i < M.n; i++) if (lg ? to >> i & 1 : to == i || to == 255) { raise_v(&M.v[i], d & 255); if ((d >> 8 & 7) == 1) break; } }      /* a message of a real device */
static int top(const volatile u32 *w) { int i, b; for (i = 7; i >= 0; i--) if (w[i]) { u32 x = w[i]; for (b = 31; !(x >> b & 1); b--); return i * 32 + b; } return -1; }
static int pic_pending(void) {                                                /* with plock held: the number of the vector, or -1 */
    int k, i, r[2]; for (k = 1; k >= 0; k--) { Pic *p = &M.pic[k]; int q = p->irr & ~p->imr; if (!k && r[1] >= 0) q |= 4 & ~p->imr; r[k] = -1; for (i = 0; i < 8; i++) { if (p->isr >> i & 1 && !(k == 0 && i == 2)) break; if (q >> i & 1) { r[k] = i; break; } } }
    return r[0] < 0 ? -1 : r[0] == 2 ? 8 + r[1] : r[0];
}
static int pic_take(void) { int i = pic_pending(); Pic *p; if (i < 0) return -1; p = &M.pic[i >> 3]; if (!(p->level >> (i & 7) & 1)) p->irr &= ~(1 << (i & 7)); if (!p->auto_eoi) p->isr |= 1 << (i & 7); if (i > 7) M.pic[0].isr |= 4; return p->base + (i & 7); }
void vm_line(int irq, int on) {                                              /* a device's signal line; from any core */
    Pic *p = &M.pic[irq >> 3]; int b = 1 << (irq & 7); lock(&M.plock); if (on) { if (!(M.intr >> irq & 1)) p->irr |= b; M.intr |= 1u << irq; } else { M.intr &= ~(1u << irq); if (p->level & b) p->irr &= ~b; } unlock(&M.plock); if (on) kick(&M.v[0]); }
static void pic_out(int k, int a, u8 x) {
    Pic *p = &M.pic[k]; int i; lock(&M.plock);
    if (!a) { if (x & 16) { p->init = 1; p->imr = p->isr = p->irr = 0; p->read_isr = 0; } else if (x & 8) { if (x & 2) p->read_isr = x & 1; } else { if ((x & 0x60) == 0x60) p->isr &= ~(1 << (x & 7)); else if (x & 0x20) { for (i = 0; i < 8; i++) if (p->isr >> i & 1) { p->isr &= ~(1 << i); break; } } } }
    else if (p->init == 1) p->base = x & 0xF8, p->init = 2; else if (p->init == 2) p->init = 3; else if (p->init == 3) p->init = 0, p->auto_eoi = x >> 1 & 1; else p->imr = x;
    unlock(&M.plock);
}
static void ipi(Vcpu *v, u64 c) {
    int mode = c >> 8 & 7, vec = c & 255, sh = c >> 18 & 3, i; u32 d = (u32)(c >> 32);
    for (i = 0; i < M.n; i++) { Vcpu *t = &M.v[i]; int hit = sh == 1 ? t == v : sh == 2 ? 1 : sh == 3 ? t != v : (c >> 11 & 1) ? (d >> 16 == (u32)i >> 4 && d >> (i & 15) & 1) || d == 0xffffffff : d == (u32)i || d == 0xffffffff;
        if (!hit) continue; if (mode < 2) raise_v(t, vec); else if (mode == 5) { if (c >> 14 & 1) t->init = 1, kick(t); } else if (mode == 6) { t->sipi = vec | 0x100; kick(t); } else if (mode == 4) { t->extint |= 2; kick(t); } }
}
static void timer_set(Vcpu *v, u64 when) { v->deadline = when; }
static u64 ticks_to_tsc(Vcpu *v, u32 n) { return (u64)n << v->div; }         /* the timer without deadlines counts the processor's clock, divided */
static u64 msr_apic_r(Vcpu *v, u32 r) {
    if (r >= 0x10 && r < 0x18) return v->isr[r - 0x10]; if (r >= 0x20 && r < 0x28) return v->irr[r - 0x20]; if (r >= 0x18 && r < 0x20) return 0;
    switch (r) { case 2: return v->id; case 3: return 0x00060015; case 8: case 0xA: return v->tpr; case 0xD: return (u32)(v->id >> 4) << 16 | 1u << (v->id & 15); case 0xF: return v->svr; case 0x28: return v->esr; case 0x30: return v->icr;
    case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37: return v->lvt[r - 0x32]; case 0x38: return v->icr_n; case 0x39: { u64 t = rdtsc_(); return v->deadline > t ? (v->deadline - t) >> v->div : 0; } case 0x3E: return v->div == 0 ? 0xB : v->div < 4 ? v->div - 1 : 8 | (v->div - 4); } return 0;
}
static void msr_apic_w(Vcpu *v, u32 r, u64 x) {
    int i; switch (r) { case 8: v->tpr = (u32)x & 255; VB(0x60) = (u8)(x >> 4 & 15); return; case 0xB: if ((i = top(v->isr)) >= 0) v->isr[i >> 5] &= ~(1u << (i & 31)); return; case 0xF: v->svr = (u32)x; return; case 0x28: v->esr = 0; return;
    case 0x30: v->icr = x; ipi(v, x); return; case 0x3F: raise_v(v, (int)x & 255); return; case 0x32: v->lvt[0] = (u32)x; if ((x >> 17 & 3) == 2) v->deadline = 0; return; case 0x33: case 0x34: case 0x35: case 0x36: case 0x37: v->lvt[r - 0x32] = (u32)x; return;
    case 0x38: v->icr_n = (u32)x; v->period = 0; if (!x) { timer_set(v, 0); return; } timer_set(v, rdtsc_() + ticks_to_tsc(v, (u32)x)); if ((v->lvt[0] >> 17 & 3) == 1) v->period = ticks_to_tsc(v, (u32)x); return; case 0x3E: i = (int)((x & 3) | (x >> 1 & 4)); v->div = (i + 1) & 7; return; }
}

/* ---- ports ---- */
static void serial_out(char c) { if (gpu_on()) gpu_char(c); u32 h = M.head; if (h - M.tail < RING) { M.ring[h % RING] = c; M.head = h + 1; } }
static void uart_line(void) { vm_line(4, (M.ier & 1 && M.rxh != M.rxt) || (M.ier & 2 && M.thri)); }
static u8 bcd(int x) { return x / 10 * 16 + x % 10; }
static u8 cmos(int r) {
    long long s = (M.wall + (long long)ticks_ms()) / 1000, d = s / 86400; int sec = (int)(s % 86400), y, m, day; { long long z = d + 719468, era = z / 146097; int doe = (int)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153; day = doy - (153 * mp + 2) / 5 + 1; m = mp < 10 ? mp + 3 : mp - 9; y = (int)(yoe + era * 400) + (m <= 2); }
    switch (r) { case 0: return bcd(sec % 60); case 2: return bcd(sec / 60 % 60); case 4: return bcd(sec / 3600); case 6: return (int)((d + 4) % 7) + 1; case 7: return bcd(day); case 8: return bcd(m); case 9: return bcd(y % 100); case 0x32: return bcd(y / 100); case 0xA: return 0x26; case 0xB: return 2; case 0xD: return 0x80; } return 0;
}
static u32 port_in(int p) {
    switch (p) {
    case 0x20: case 0xA0: { Pic *q = &M.pic[p == 0xA0]; return q->read_isr ? q->isr : q->irr; } case 0x21: return M.pic[0].imr; case 0xA1: return M.pic[1].imr; case 0x4D0: return M.pic[0].level; case 0x4D1: return M.pic[1].level;
    case 0x3F8: if (M.lcr & 0x80) return M.dll; { int c = 0; lock(&M.plock); if (M.rxh != M.rxt) c = M.rx[M.rxt], M.rxt = (M.rxt + 1) & 1023; unlock(&M.plock); uart_line(); return c; } case 0x3F9: return M.lcr & 0x80 ? M.dlm : M.ier;
    case 0x3FA: { int r = M.ier & 1 && M.rxh != M.rxt ? 4 : M.ier & 2 && M.thri ? 2 : 1; if (r == 2) M.thri = 0, uart_line(); return r | (M.fcr & 1 ? 0xC0 : 0); }
    case 0x3FB: return M.lcr; case 0x3FC: return M.mcr; case 0x3FD: return 0x60 | (M.rxh != M.rxt); case 0x3FE: return M.mcr & 16 ? (M.mcr & 1) << 5 | (M.mcr & 2) << 3 | (M.mcr & 4) << 4 | (M.mcr & 8) << 4 : 0xB0; case 0x3FF: return M.scr;
    case 0x61: return M.port61 ^= 0x10; case 0x71: return cmos(M.cmos & 0x7F); case 0x40: case 0x41: case 0x42: return (rdtsc_() * 1193 / M.tsc_khz) & 255; } return 0xffffffff;
}
static void port_out(Vcpu *v, int p, u32 x) {
    switch (p) {
    case 0x20: pic_out(0, 0, x); return; case 0x21: pic_out(0, 1, x); return; case 0xA0: pic_out(1, 0, x); return; case 0xA1: pic_out(1, 1, x); return; case 0x4D0: M.pic[0].level = x; return; case 0x4D1: M.pic[1].level = x; return;
    case 0x3F8: if (M.lcr & 0x80) { M.dll = x; return; } if (M.mcr & 16) return; serial_out((char)x); M.thri = 1; uart_line(); return; case 0x3F9: if (M.lcr & 0x80) M.dlm = x; else { if (x & 2 && !(M.ier & 2)) M.thri = 1; M.ier = x & 15; uart_line(); } return;
    case 0x3FA: M.fcr = x; return; case 0x3FB: M.lcr = x; return; case 0x3FC: M.mcr = x; return; case 0x3FF: M.scr = x; return; case 0x70: M.cmos = x; return;
    case 0x5D0: M.status = (int)x; quit(W_OFF, "Linux switched itself off"); return; }     /* our own: the way out, with a number */
}

/* ---- what Linux is told about the processor ---- */
static void do_cpuid(Vcpu *v) {
    u32 l = (u32)RAX_, s = (u32)v->r[RCX], c[4]; int n = M.n; memset(c, 0, sizeof c);
    if (l >= 0x40000000 && l < 0x40000100) { if (l == 0x40000000) { c[0] = 0x40000001; memcpy(c + 1, "KVMKVMKVM\0\0\0", 12); } }      /* the usual sign for "you run on a virtual machine": no special functions */
    else { cpuid2(l, s, c);
        switch (l) {
        case 1: c[1] = (c[1] & 0xffff) | n << 16 | v->id << 24; c[2] = (c[2] & ~(u32)(1 << 3 | 1 << 27)) | 1u << 31 | 1 << 21 | 1 << 24 | (VQ(0x548) >> 18 & 1) << 27; c[3] = (c[3] & ~(u32)(1 << 7 | 1 << 14 | 1 << 12)) | 1 << 28 | 1 << 9; break;
        case 5: case 0xA: case 0xF: case 0x10: case 0x12: case 0x14: case 0x15: case 0x16: case 0x19: memset(c, 0, sizeof c); break; case 6: memset(c, 0, sizeof c); c[0] = 4; break;
        case 7: if (s) { memset(c, 0, sizeof c); break; } c[0] = 0; c[1] &= ~(u32)(1 << 2 | 1 << 12 | 1 << 15 | 1 << 25); c[2] &= ~(u32)(1 << 3 | 1 << 4 | 1 << 5 | 1 << 7 | 1 << 16 | 1 << 24); c[3] &= 1 << 4; break;
        case 0xB: c[3] = v->id; if (s == 0) c[0] = 0, c[1] = 1, c[2] = 1 << 8; else if (s == 1) c[0] = 4, c[1] = n, c[2] = 2 << 8 | 1; else c[0] = c[1] = 0, c[2] = s; break;
        case 0xD: if (s == 0) c[0] &= 7, c[3] = 0; else if (s == 1) c[0] &= 7, c[1] = c[2] = c[3] = 0; else if (s > 2) memset(c, 0, sizeof c); break;
        case 0x80000001: c[2] &= ~(u32)(1 << 2 | 1 << 3 | 1 << 9 | 1 << 10 | 1 << 12 | 1 << 13 | 1 << 15 | 1 << 19 | 1 << 22 | 1 << 23 | 1 << 24 | 1 << 27 | 1 << 28 | 1 << 29); break;
        case 0x80000007: c[0] = c[1] = c[2] = 0; c[3] = 1 << 8; break; case 0x80000008: c[1] &= 1; c[2] = (n - 1) | 4 << 12; c[3] = 0; break;
        default: if (l > 0x80000008 && l != 0x80000019) memset(c, 0, sizeof c); } }
    RAX_ = c[0]; v->r[RBX] = c[1]; v->r[RCX] = c[2]; v->r[RDX] = c[3];
}
static int do_msr(Vcpu *v, int write) {                                       /* 0: there is no such register */
    u32 m = (u32)v->r[RCX]; u64 x = write ? (u32)RAX_ | v->r[RDX] << 32 : 0; int i;
    if (m >= 0x800 && m < 0x840) { if (write) msr_apic_w(v, m - 0x800, x); else x = msr_apic_r(v, m - 0x800); }
    else switch (m) {
    case 0x1B: x = 0xFEE00000ULL | 0xC00 | (v->id ? 0 : 0x100); break; case 0x6E0: if (write) { v->period = 0; timer_set(v, x); } else x = v->deadline; break; case 0x277: if (write) VQ(0x668) = x; else x = VQ(0x668); break;
    case 0xC0000080: if (write) { VQ(0x4D0) = x | 0x1000; if (x & 0x100 && VQ(0x558) >> 31) VQ(0x4D0) |= 0x400; } else x = VQ(0x4D0) & ~(u64)0x1000; break; case 0x10: if (!write) x = rdtsc_(); break;
    case 0x8B: x = 0; break; case 0xC0010015: x = 1 << 24; break; case 0x1A0: case 0x17: case 0xFE: case 0x179: case 0x17A: x = 0; break;
    default: for (i = 0; i < v->nodd && v->msr_odd[i] != m; i++); if (i == v->nodd && i < 8) v->msr_odd[v->nodd++] = m; x = 0; if (m >= 0x4b564d00 && m < 0x4b564e00) return 0; }
    if (!write) RAX_ = (u32)x, v->r[RDX] = x >> 32; return 1;
}

/* ---- a device's register was touched: which instruction was it? Linux only uses plain moves for that ---- */
static u64 walk(Vcpu *v, u64 a) { u64 t = VQ(0x550) & 0xFFFFFFFFFF000ULL, e = 0; int s; for (s = 39; s >= 12; s -= 9) { u8 *p = vm_mem(t); if (!p) return ~0ULL; e = ((u64 *)p)[a >> s & 511]; if (!(e & 1)) return ~0ULL; if (s == 12 || (e & 0x80 && s < 39)) return (e & 0xFFFFFFFFFF000ULL & ~((1ull << s) - 1)) | (a & ((1ull << s) - 1)); t = e & 0xFFFFFFFFFF000ULL; } return ~0ULL; }
static u64 *reg(Vcpu *v, int n) { static const signed char at[8] = { -1, RCX, RDX, RBX, -2, RBP, RSI, RDI }; return n > 7 ? &v->r[R8 + n - 8] : at[n] == -1 ? &VQ(0x5F8) : at[n] == -2 ? &VQ(0x5D8) : &v->r[(int)at[n]]; }
static int mmio(Vcpu *v, u64 a, u32 why) {
    u8 c[16], *p; int i, n = 0, size = 4, rex = 0, op, m, rn, wr = 0, zx = 0, imm = 0, high = 0; u64 ip = VQ(0x578), x, *r; u32 val = 0; int far = 0; u64 v8 = 0; for (i = 0; i < 15; i++) { static const u8 nop = 0x90; u64 g = walk(v, ip + i); p = g == ~0ULL ? 0 : vm_mem(g); c[i] = p ? *p : nop; }
    for (;; n++) if (c[n] == 0x66) size = 2; else if (c[n] >= 0x40 && c[n] < 0x50) rex = c[n]; else break;
    op = c[n++]; if (op == 0x0F) { op = c[n++]; if (op != 0xB6 && op != 0xB7) return 0; size = op == 0xB6 ? 1 : 2; zx = 1; } else if (op == 0x8A || op == 0x88 || op == 0xC6) size = 1, wr = op != 0x8A; else if (op == 0x8B || op == 0x89 || op == 0xC7) wr = op != 0x8B; else return 0; if (a < VM_MMIO || a >= VM_MMIO + 8192) far = 1; if (rex & 8 && size == 4) { if (!far) return 0; size = 8; } imm = op == 0xC6 || op == 0xC7;
    m = c[n++]; if (m >> 6 == 3) return 0; if ((m & 7) == 4) { int sib = c[n++]; if (!(m >> 6) && (sib & 7) == 5) n += 4; } else if (!(m >> 6) && (m & 7) == 5) n += 4; n += m >> 6 == 1 ? 1 : m >> 6 == 2 ? 4 : 0;
    rn = (m >> 3 & 7) | (rex & 4) << 1; if (size == 1 && !zx && !rex && rn > 3 && rn < 8) high = 8, rn &= 3; r = reg(v, rn);
    if (far) {                                                                /* a real device: 8 bytes at once too */
        if (wr) { if (imm) { int s4 = 0; memcpy(&s4, c + n, size == 8 ? 4 : size); n += size == 8 ? 4 : size; v8 = (u64)(i64)s4; } else v8 = *r >> high; pass_mmio(a, 1, size, &v8); }
        else { u64 k = size == 1 ? 0xff : size == 2 ? 0xffff : size == 4 ? 0xffffffffULL : ~0ULL; pass_mmio(a, 0, size, &v8); v8 &= k; if (size >= 4 || zx) *r = v8; else *r = (*r & ~(k << high)) | v8 << high; } VQ(0x578) = ip + n; VD(0x068) = 0; return 1;
    }
    if (wr) { if (imm) { memcpy(&val, c + n, size); n += size; } else val = (u32)(*r >> high); if (size < 4) val &= (1u << size * 8) - 1; vmdev_mmio(a, 1, size, &val); }
    else { vmdev_mmio(a, 0, size, &val); x = val; if (size == 4 || zx) *r = x; else { u64 k = (size == 1 ? 0xffULL : 0xffffULL) << high; *r = (*r & ~k) | (x << high & k); } }
    VQ(0x578) = ip + n; VD(0x068) = 0; return 1;
}

/* ---- one core ---- */
static void seg(Vcpu *v, int o, u16 sel, u16 attr, u32 lim, u64 base) { VW(0x400 + o) = sel; VW(0x402 + o) = attr; VD(0x404 + o) = lim; VQ(0x408 + o) = base; }
static void core_reset(Vcpu *v) {                                             /* as after switching on; what the processor needs to know is in the first 1 KB */
    int o; memset(v->cb, 0, 4096); memset(v->r, 0, sizeof v->r); v->r[RDX] = 0x600; memset((void *)v->irr, 0, 32); memset(v->isr, 0, 32); v->tpr = 0; v->svr = 0xFF; for (o = 0; o < 8; o++) v->lvt[o] = 0x10000; v->deadline = v->period = 0; v->div = 1; v->xcr0 = 1; v->tlb = M.tlb - 1;
    VD(0x00C) = 1 | 1 << 1 | 1 << 2 | 1 << 3 | 1 << 18 | 1 << 22 | 1 << 24 | 1 << 26 | 1 << 27 | 1 << 28 | 1u << 31; VD(0x010) = 0x3FFF & ~(1 << 7) & ~(1 << 8);      /* what makes it come back to us */
    VQ(0x040) = (u64)M.iopm; VQ(0x048) = (u64)M.msrpm; VD(0x058) = 1; VQ(0x060) = 1 << 24; VQ(0x090) = 1; VQ(0x0B0) = (u64)M.npt;
    for (o = 0; o < 0x60; o += 16) seg(v, o, 0, 0x93, 0xFFFF, 0); seg(v, 0x10, 0xF000, 0x9B, 0xFFFF, 0xF0000); seg(v, 0x60, 0, 0, 0xFFFF, 0); seg(v, 0x70, 0, 0x82, 0xFFFF, 0); seg(v, 0x80, 0, 0, 0xFFFF, 0); seg(v, 0x90, 0, 0x8B, 0xFFFF, 0);
    VQ(0x4D0) = 0x1000; VQ(0x558) = 0x60000010; VQ(0x560) = 0x400; VQ(0x568) = 0xFFFF0FF0; VQ(0x570) = 2; VQ(0x578) = 0xFFF0; VQ(0x668) = 0x0007040600070406ULL;
}
static void inject_fault(Vcpu *v, int vec, int err) { VQ(0x0A8) = (u64)(u32)err << 32 | 1u << 31 | (err >= 0 ? 1 << 11 : 0) | 3 << 8 | vec; }
static void skip(Vcpu *v, int n) { VQ(0x578) = VQ(0x0C8) ? VQ(0x0C8) : VQ(0x578) + n; VD(0x068) = 0; }
static void timer_arm(Vcpu *v) {                                              /* the core's own timer wakes it for Linux's next one */
    u64 now, d; if (gpu_on() && !(!v->id && vmdev_sounds())) { u64 t = rdtsc_() + M.tsc_khz * 1000; if (!v->deadline || v->deadline > t) { v->armed = 1; la_w(0x380, (u32)(M.tsc_khz * 1000 / v->ratio + 1)); return; } }      /* every core comes round once a second at least, for gpu_aside() */
    if (!v->id && vmdev_sounds()) { u64 t = rdtsc_() + M.tsc_khz * 5; if (!v->deadline || v->deadline > t) { v->armed = 1; la_w(0x380, (u32)(M.tsc_khz * 5 / v->ratio + 1)); return; } } if (v->deadline == v->armed) return;      /* while something plays, the first core is there every 5 ms */
    v->armed = v->deadline; if (!v->deadline) { la_w(0x380, 0); return; } now = rdtsc_(); d = v->deadline > now ? v->deadline - now : 1; d = d / v->ratio + 1; if (d > 0xffffffff) d = 0xffffffff; la_w(0x380, (u32)d);
}
static void timer_early(Vcpu *v) { if (v->deadline && v->deadline == v->armed && rdtsc_() < v->deadline && !la_r(0x390)) v->armed = 0; }      /* its timer was a little fast: once more */
static int next_vector(Vcpu *v) { int i = top(v->irr), s = top(v->isr), t = VB(0x60) & 15; v->tpr = (v->tpr & 15) | t << 4; if (i < 16 || (s >= 0 && s >> 4 >= i >> 4) || t >= i >> 4) return -1; return i; }
static void deliver(Vcpu *v) {                                                /* interrupts are off here: one that comes now ends vmrun at once */
    int i, ext = 0, open; u64 t;
    if (v->deadline && (t = rdtsc_()) >= v->deadline) { if (v->period) { v->deadline += v->period; if (v->deadline < t) v->deadline = t + v->period; } else v->deadline = 0; if (!(v->lvt[0] >> 16 & 1)) or_(&v->irr[(v->lvt[0] & 255) >> 5], 1u << (v->lvt[0] & 31)); }
    timer_arm(v); VQ(0x060) = (VQ(0x060) & 0xF) | 1 << 24; VD(0x00C) &= ~(1 << 4);
    if (!v->id && (v->lvt[3] & 0x10700) == 0x700) { lock(&M.plock); ext = pic_pending() >= 0; unlock(&M.plock); }
    i = next_vector(v); if (i < 0 && !ext) return; open = VQ(0x570) >> 9 & 1 && !(VD(0x068) & 1) && !(VQ(0x0A8) >> 31 & 1);
    if (open) { if (i >= 0) { u32 b = 1u << (i & 31); clr_(&v->irr[i >> 5], b); v->isr[i >> 5] |= b; } else { lock(&M.plock); i = pic_take(); unlock(&M.plock); ext = 0; } if (i >= 0) VQ(0x0A8) = 1u << 31 | i; if (next_vector(v) < 0 && !ext) return; }
    VQ(0x060) = (VQ(0x060) & 0xF) | 1 << 24 | 1 << 8 | 0xF << 16 | 1 << 20; VD(0x00C) |= 1 << 4;                    /* tell us as soon as Linux lets interrupts in */
}
static void start_ap(Vcpu *v, int vec) { core_reset(v); seg(v, 0x10, (u16)(vec << 8), 0x9B, 0xFFFF, (u64)vec << 12); VQ(0x578) = 0; v->state = RUNS; }
static int vcpu_main(void *arg) {
    i64 skew = tsc_off[thread_id()];                                         /* Linux gets the clock that all cores share */
    Vcpu *v = arg; struct { u16 lim; u16 b[4]; } old, mine; u64 *idt = (u64 *)(v->host + 8192), efer = rdmsr_(0xC0000080), c4 = cr4_(), x0 = 0, sel = cs_(), h = (u64)vm_irq, code; u32 c[4], lvtt, svr, tdcr, lvt0; int i;
    /* this core for us alone: a table of interrupts of its own, the timer, AMD-V on */
    sidt_(&old); memset(idt, 0, 4096); memcpy(idt, *(void **)old.b, old.lim + 1 > 512 ? 512 : old.lim + 1); for (i = 32; i < 256; i++) { idt[i * 2] = (h & 0xffff) | sel << 16 | 0x8E00ULL << 32 | (h >> 16 & 0xffff) << 48; idt[i * 2 + 1] = h >> 32; if (pass_vector(i)) { u64 q = pass_vector(i); idt[i * 2] = (q & 0xffff) | sel << 16 | 0x8E00ULL << 32 | (q >> 16 & 0xffff) << 48; idt[i * 2 + 1] = q >> 32; } } mine.lim = 4095; *(void **)mine.b = idt; lidt_(&mine);
    cpuid2(11, 0, c); v->phys = c[1] & 0xffff ? c[3] : 0; if (!(c[1] & 0xffff)) { cpuid2(1, 0, c); v->phys = c[1] >> 24; }
    lvtt = la_r(0x320); svr = la_r(0xF0); tdcr = la_r(0x3E0); lvt0 = la_r(0x350); la_w(0xF0, 0x1FF); la_w(0x350, 0x10000); la_w(0x320, V_TIMER); la_w(0x3E0, 3);
    { u64 a, b; u32 n; la_w(0x320, 0x10000 | V_TIMER); la_w(0x380, 0xffffffff); a = rdtsc_(); while ((b = rdtsc_()) - a < M.tsc_khz * 2); n = 0xffffffff - la_r(0x390); la_w(0x380, 0); la_w(0x320, V_TIMER); v->ratio = n ? (b - a + n / 2) / n : 16; if (!v->ratio) v->ratio = 1; }      /* ratio: how many of the processor's ticks one of the timer's is */
    wrmsr_(0xC0000080, efer | 0x1000); wrmsr_(0xC0010117, v->host); cpuid2(1, 0, c); if (c[2] >> 26 & 1) { cr4_set(c4 | 0x40000); x0 = xgetbv_(); }
    while (!M.stop) {
        if (v->init) { v->init = 0; if (v->id) v->state = WAIT_SIPI; } if (v->state == WAIT_SIPI && v->sipi) { i = v->sipi & 255; start_ap(v, i); if (x0) xsetbv_(1); fpu_(); } v->sipi = 0;
        xchg_(&v->inside, 1);
        if (M.frozen && !M.stop) { la_w(0x380, 0); v->armed = 0; smp_asleep(1); vm_hlt(); smp_asleep(0); v->inside = 0; continue; }      /* Linux is held: until a kick */
        if (v->state != RUNS) { if (!v->init && !v->sipi && !M.stop) smp_asleep(1), vm_hlt(), smp_asleep(0); v->inside = 0; continue; }
        if (gpu_on()) gpu_aside(); power_here(&v->pw); vmdev_sound(); if (pass_on == 1) pass_irqs(); deliver(v); if (v->init || M.stop) { v->inside = 0; continue; }
        xchg_(&v->within, 1); VQ(0x050) = (u64)skew; { u32 g = M.tlb; VB(0x05C) = g != v->tlb; v->tlb = g; } vm_enter(v->cbp, v->r, v->host + 4096); v->exits++; v->within = 0; v->inside = 0; code = VQ(0x070);
        VQ(0x0A8) = 0; if (VQ(0x088) >> 31 & 1) { u32 e = (u32)VQ(0x088); int ty = e >> 8 & 7; if (ty != 4) VQ(0x0A8) = VQ(0x088); }      /* it was just about to handle an interrupt: again */
        switch (code) {
        case 0x60: v->count[0]++; vm_window(); timer_early(v); break;
        case 0x61: case 0x62: case 0x63: break; case 0x64: v->count[6]++; break;
        case 0x72: v->count[1]++; do_cpuid(v); skip(v, 2); break;
        case 0x7C: v->count[2]++; if (do_msr(v, (int)VQ(0x078) & 1)) skip(v, 2); else inject_fault(v, 13, 0); break;
        case 0x7B: { u32 q = (u32)VQ(0x078); int p = q >> 16; u64 m = q >> 4 & 1 ? 0xff : q >> 5 & 1 ? 0xffff : 0xffffffff; v->count[3]++; if (q & 4) { quit(W_ERROR, "Linux used a port in a way that is not provided (%x)", q); break; } if (pass_on == 1 && (p & ~7) == 0xCF8) { u32 x = (u32)(RAX_ & m); pass_port(p, !(q & 1), q >> 4 & 7, &x); if (q & 1) RAX_ = m == 0xffffffff ? x : (RAX_ & ~m) | (x & m); } else if (q & 1) { u32 x = port_in(p) & (u32)m; RAX_ = m == 0xffffffff ? x : (RAX_ & ~m) | x; } else port_out(v, p, (u32)(RAX_ & m)); VQ(0x578) = VQ(0x080); VD(0x068) = 0; break; }
        case 0x78: v->count[4]++; skip(v, 1); { u64 t = rdtsc_(); v->nap = t; for (;;) { int w; xchg_(&v->inside, 1); if (gpu_on()) gpu_aside(); vmdev_sound(); if (pass_on == 1) pass_irqs(); deliver(v); w = VQ(0x0A8) >> 31 & 1 || VD(0x00C) & 1 << 4; if (w || M.stop || M.frozen || v->init) break; smp_asleep(1); vm_hlt(); smp_asleep(0); timer_early(v); } v->inside = 0; v->nap = 0; v->halted += rdtsc_() - t; } break;
        case 0x8D: { u64 x = (u32)RAX_ | v->r[RDX] << 32; if ((u32)v->r[RCX] || !(x & 1) || x & ~(u64)7 || (x & 6) == 4) { inject_fault(v, 13, 0); break; } xsetbv_(x); v->xcr0 = x; skip(v, 3); break; }
        case 0x89: case 0x76: skip(v, 2); break; case 0x8A: case 0x8B: case 0x8C: case 0x81: case 0x7A: case 0x80: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: inject_fault(v, 6, -1); break;
        case 0x400: v->count[5]++; { u64 a = VQ(0x080); int u = unit_of(a); if (u >= 0) { if (!give(u) && !M.stop) quit(W_ERROR, "no memory left for Linux"); break; } if (a >= VM_MMIO && a < VM_MMIO + 8192 && mmio(v, a, (u32)VQ(0x078))) break; if (pass_on == 1) { u64 h; int big, k = pass_at(a, &h, &big); if (k == 1 && window(a, h, big)) break; if (k == 2 && mmio(v, a, 0)) break; } }
            quit(W_ERROR, "Linux used an address where nothing is: %llx (%x) at %llx", (unsigned long long)VQ(0x080), (u32)VQ(0x078), (unsigned long long)VQ(0x578)); break;
        case 0x7F: quit(W_ERROR, "Linux crashed so badly that the pretended PC restarted (core %d at %llx)", v->id, (unsigned long long)VQ(0x578)); break;
        default: quit(W_ERROR, "the processor refused to go on: reason %llx, %llx %llx (core %d at %llx)", (unsigned long long)code, (unsigned long long)VQ(0x078), (unsigned long long)VQ(0x080), v->id, (unsigned long long)VQ(0x578)); }
    }
    if (!v->id && gpu_fault("core")) { u64 t = ticks_ms(); while (ticks_ms() - t < 9000) pause_(); }      /* gpu test core: it comes back late */
    if (pass_on == 1) pass_quiet(); la_w(0x380, 0); la_w(0x320, 0x10000); vm_window(); la_w(0x3E0, tdcr); la_w(0x320, lvtt); la_w(0x350, lvt0); la_w(0xF0, svr);
    if (x0) xsetbv_(x0); cr4_set(c4); wrmsr_(0xC0000080, efer); fpu_(); lidt_(&old); v->dead = 1; return 0;
}

/* ---- can this PC do it? ---- */
int vm_able(char *why, int n) {                                              /* 1 yes */
    u32 c[4]; u64 x; cpuid2(0, 0, c); if (memcmp(c + 1, "AuthcAMDenti", 12)) { snprintf(why, n, "this needs an AMD processor; there is no Intel version yet"); return 0; }
    cpuid2(0x80000001, 0, c); if (!(c[2] >> 2 & 1)) { snprintf(why, n, "this processor has no virtualization (AMD-V), or the firmware hides it"); return 0; }
    x = rdmsr_(0xC0010114); if (x >> 4 & 1) { snprintf(why, n, "virtualization is switched off in the firmware's setup"); return 0; }
    cpuid2(0x8000000A, 0, c); if (!(c[3] & 1)) { snprintf(why, n, "this processor's virtualization is too old (no nested paging)"); return 0; } return 1;
}
/* ---- setting up ---- */
/* Giving memory back to the firmware can take seconds, and the PC would stand still. So what Linux had is kept for the next Linux (unit_get), and given back when something else needs it (page_alloc in cpu.c) */
static void vm_forget(void) {
    u32 i; u64 *b = calloc(M.nunit + POOL + nold + 1, 8), k = 0; for (i = 0; b && i < nold; i++) b[k++] = old_[i]; if (b) free(old_), old_ = b;
#define BACK(a) { if (b) b[k++] = a; else page_free((void *)(a), UNIT); }
    if (M.unit) for (i = 0; i < M.nunit; i++) if (M.unit[i]) BACK(M.unit[i]) while (M.npool) { u64 a = M.pool[--M.npool]; BACK(a) } if (b) nold = (u32)k; free(M.unit); M.unit = 0;
}
int disk_cache_drop(void); u64 disk_cached(void);
int vm_spare_free(void) { if (thread_id()) return 0; if (!nold) return disk_cache_drop(); page_free((void *)old_[--nold], UNIT); return 1; }                  /* page_alloc() found nothing: 1 when there is a little more now */
u64 vm_spare(void) { return nold * UNIT + disk_cached(); }
static void vm_free(void) { int had = pass_on == 1; pass_end(); if (had && pass_own_shy()) { klog("linux: its memory is not used again: the IOMMU does not answer, and nobody knows what the device still does\n"); free(M.unit); M.unit = 0; M.npool = 0; } vm_forget(); if (M.pages) page_free(M.pages, M.npages * 4096); free(M.ring); memset(&M, 0, sizeof M); }
static int vm_memory(u64 mb) {
    u64 total = (mb & ~1ULL) << 20; M.low = total > 3ull << 30 ? 3ull << 30 : total; M.high = total - M.low; M.nunit = (u32)(total / UNIT); if (!(M.unit = calloc(M.nunit, 8))) return 0; if (pass_on == 1 || gpu_on()) gather(M.nunit + POOL);
    M.npages = 64 + MAXV * 8 + total / (512 * UNIT) + 16 + (pass_on == 1 ? 256 : 0); M.pages = page_alloc((M.npages + 1) * 4096); if (!M.pages) return 0; memset(M.pages, 0, M.npages * 4096); M.npt = (u64 *)page(1); refill(POOL); return M.npool == POOL;
}
static void msr_free(u32 m) { int o = m < 0x2000 ? 0 : m < 0xC0002000 ? 0x800 : 0x1000, b = (m & 0x1FFF) * 2; M.msrpm[o + b / 8] &= ~(3 << (b & 7)); }
static void mp_table(void) {                                                  /* how many processors there are, in the form of 1994 */
    u8 t[600], f[16]; int i, n = 44, s; memset(t, 0, sizeof t); memcpy(t, "PCMP", 4); t[6] = 4; memcpy(t + 8, "SILDEN  VIRTUAL     ", 20); *(u32 *)(t + 36) = 0xFEE00000;
    for (i = 0; i < M.n; i++, n += 20) { t[n] = 0; t[n + 1] = i; t[n + 2] = 0x15; t[n + 3] = 1 | (i ? 0 : 2); *(u32 *)(t + n + 4) = 0x800F12; *(u32 *)(t + n + 8) = 0x201; } t[n] = 1; memcpy(t + n + 2, "ISA   ", 6); n += 8; for (i = 0; i < 18; i++, n += 8) { t[n] = i < 16 ? 3 : 4; t[n + 1] = i < 16 ? 0 : 19 - i == 2 ? 1 : 3; t[n + 5] = i < 16 ? i : 0; t[n + 6] = i < 16 ? 0 : 0xFF; t[n + 7] = i < 16 ? i : i - 16; }
    *(u16 *)(t + 4) = n; *(u16 *)(t + 34) = M.n + 19; for (i = s = 0; i < n; i++) s += t[i]; t[7] = -s; gw(0xF0010, t, n); memset(f, 0, 16); memcpy(f, "_MP_", 4); *(u32 *)(f + 4) = 0xF0010; f[8] = 1; f[9] = 4; for (i = s = 0; i < 16; i++) s += f[i]; f[10] = -s; gw(0xF0000, f, 16);
}
static int load_linux(u8 *k, u64 nk, u8 *rd, u64 nrd, const char *cmd) {
    u8 *bp = gp(0x10000); u64 setup, pref, at, ini, rdat, pml = 0x20000; u32 *e; Vcpu *v = &M.v[0]; int i;
    if (nk < 4096 || memcmp(k + 0x202, "HdrS", 4) || *(u16 *)(k + 0x206) < 0x20C || !(*(u16 *)(k + 0x236) & 1)) return 0;
    setup = (k[0x1F1] ? k[0x1F1] : 4) * 512 + 512; pref = *(u64 *)(k + 0x258); ini = *(u32 *)(k + 0x260); at = pref; if (at + ini > M.low || setup >= nk) return 0;
    memset(bp, 0, 4096); memcpy(bp + 0x1F1, k + 0x1F1, 0x202 + k[0x201] - 0x1F1); gw(at, k + setup, nk - setup); rdat = (M.low - nrd - 4096) & ~(u64)4095; if (nrd) gw(rdat, rd, nrd); gw(0x18000, cmd, strlen(cmd) + 1);
    bp[0x210] = 0xFF; bp[0x211] |= 1; *(u32 *)(bp + 0x228) = 0x18000; *(u32 *)(bp + 0x218) = nrd ? (u32)rdat : 0; *(u32 *)(bp + 0x21C) = (u32)nrd; *(u16 *)(bp + 0x1FA) = 0xFFFF;
    e = (u32 *)(bp + 0x2D0); i = 0;                                          /* where there is memory */
#define E820(a, n, t) { u64 a_ = (a), n_ = (n); memcpy((u8 *)e + i * 20, &a_, 8); memcpy((u8 *)e + i * 20 + 8, &n_, 8); *(u32 *)((u8 *)e + i * 20 + 16) = t; i++; }
    E820(0, 0x9F000, 1) E820(0xF0000, 0x10000, 2) E820(0x100000, M.low - 0x100000, 1) if (M.high) E820(1ull << 32, M.high, 1) bp[0x1E8] = i;
    { u64 *t = (u64 *)gp(pml), q; for (i = 0; i < 512 * 6; i++) t[i] = 0; t[0] = (pml + 0x1000) | 3; for (q = 0; q < 4; q++) { t[512 + q] = (pml + 0x2000 + q * 0x1000) | 3; for (i = 0; i < 512; i++) t[1024 + q * 512 + i] = (q << 30 | (u64)i << 21) | 0x83; } }
    { u64 g[4] = { 0, 0, 0x00AF9B000000FFFFULL, 0x00CF93000000FFFFULL }; gw(0x1000, g, 32); }
    core_reset(v); seg(v, 0x10, 0x10, 0xA9B, 0xFFFFFFFF, 0); for (i = 0; i < 0x60; i += 16) if (i != 0x10) seg(v, i, 0x18, 0xC93, 0xFFFFFFFF, 0); seg(v, 0x60, 0, 0, 31, 0x1000);
    VQ(0x4D0) = 0x1500; VQ(0x548) = 0x20; VQ(0x550) = pml; VQ(0x558) = 0x80000011; VQ(0x578) = at + 0x200; VQ(0x5D8) = 0x17000; v->r[RSI] = 0x10000; v->state = RUNS; return 1;
}
static u32 refused_; static int pass_ask;                                                         /* the next one gets the devices of pass.cfg */
/* starts Linux; 1 when it runs */
static int vm_start(const char *kernel, const char *image, u64 mb, int cores, const char *cmd, const char *root, const char *data, int w, int h, char *why, int wn) {
    size_t nk, nr = 0; u8 *k, *r = 0; int i, free_ = smp_threads(); u64 b = rdmsr_(0x1B); char line[1500]; if (M.on) { snprintf(why, wn, M.stuck ? "a core of the last Linux does not come back. Restart the PC" : "it runs already"); return 0; } if (!vm_able(why, wn)) return 0;
    if (free_ < 1) { snprintf(why, wn, "the other processor threads are switched off (cores all)"); return 0; } memset(&M, 0, sizeof M); M.n = cores ? cores : free_ > 3 ? free_ - 2 : free_ > 1 ? free_ - 1 : 1; if (M.n > free_) M.n = free_; if (M.n > MAXV) M.n = MAXV;
    vm_lapic = b & 0xFFFFFF000ULL; M.tsc_khz = tsc_ms(); if (!(k = (u8 *)read_file(kernel, &nk))) { snprintf(why, wn, "%s is missing", kernel); return 0; } if (image && !(r = (u8 *)read_file(image, &nr))) { free(k); snprintf(why, wn, "%s is missing", image); return 0; }
    if (pass_ask && !pass_ready(mb, why, wn)) { if (pass_on == 1) pass_on = 0; free(k); free(r); return 0; }
    if (!vm_memory(mb)) { vm_free(); free(k); free(r); snprintf(why, wn, "not enough free memory for %d MB", (int)mb); return 0; }
    M.ring = malloc(RING); M.iopm = page(3); memset(M.iopm, 0xff, 3 * 4096); M.msrpm = page(2); memset(M.msrpm, 0xff, 2 * 4096);
    { static const u32 pass[] = { 0xC0000100, 0xC0000101, 0xC0000102, 0xC0000081, 0xC0000082, 0xC0000083, 0xC0000084, 0x174, 0x175, 0x176, 0xC0000103 }; for (i = 0; i < 11; i++) msr_free(pass[i]); }
    M.v = (Vcpu *)page(3); for (i = 0; i < M.n; i++) { Vcpu *v = &M.v[i]; v->id = i; v->cb = page(1); v->cbp = (u64)v->cb; v->host = (u64)page(3); core_reset(v); v->state = WAIT_INIT; } M.pic[0].imr = M.pic[1].imr = 0xff;
    snprintf(line, sizeof line, "console=ttyS0 noapic tsc=reliable tsc_early_khz=%d no_timer_check virtio_snd.pcm_buffer_ms=500 lpj=%d panic=-1 reboot=t %s", (int)M.tsc_khz, (int)(M.tsc_khz * 4), cmd); if (pass_on == 1 || gpu_on()) { u32 u; int full = 0; for (i = 1, u = 0; i && u < M.nunit; u++) { u64 g = u * UNIT; u8 *p = give(u); if (g >= M.low) g += (1ull << 32) - M.low; i = p && (!pass_on || pass_dma(g, (u64)p)); full = p && !i; } if (full) snprintf(why, wn, "the IOMMU's tables are too small: %d of %d MB. This is a fault of sildenOS", (int)(u - 1) * 2, (int)mb), klog("vm: %s\n", why); else if (!i) snprintf(why, wn, "only %d of %d MB of memory were to be had. Close Firefox and other programs, or restart the PC", (int)(u - 1) * 2, (int)mb), klog("vm: %s\n", why); if (!i || (pass_on && !pass_begin(why, wn))) { free(k); free(r); vm_free(); return 0; } }      /* a device cannot wait for memory, and the card's guard must not: all of it now */
    vmdev_start(line, sizeof line, root, data, w, h); M.pic[0].level = 0x68; M.pic[1].level = 0xDE;
    mp_table(); i = load_linux(k, nk, r, nr, line); free(k); free(r); if (!i) { vmdev_stop(); vm_free(); snprintf(why, wn, "%s is not a Linux kernel that can be used here", kernel); return 0; }
    M.on = 1; M.start = ticks_ms(); M.wall = js_wall_ms() - (long long)M.start; for (i = 0; i < M.n; i++) M.v[i].task = spawn(vcpu_main, &M.v[i]); return 1;
}
int vm_running(void) { return M.on && !M.stop; }
/* Linux is held between two steps: no core works for it, and it keeps its memory. Its clock goes on, so afterwards it looks to Linux as if everything had been slow once */
int vm_frozen(void) { return M.on && M.frozen; }
void vm_freeze(int on) { int i; if (!M.on || M.frozen == on || (on && gpu_on())) return; xchg_(&M.frozen, on); for (i = 0; i < M.n; i++) kick(&M.v[i]); }      /* never while it looks after a graphics card (gpu.c) */
void linux_watch(void);
/* what the main core does for Linux, whenever it waits for something (input.c) */
/* A core that sleeps is woken by its own timer or by a kick. In some PCs that can come late or not at all, and then Firefox stands still until something else happens, such as another key.
 * So the main core, which comes by every few milliseconds, looks after them, and counts how often that was needed */
static struct { u32 timers, kicks; int most; } late; 
static void wake_late(void) {
    int i, k; u64 t = rdtsc_(), ms = M.tsc_khz; if (M.frozen || M.stop) return; for (i = 0; i < M.n; i++) { Vcpu *v = &M.v[i]; u64 d = v->deadline, nap = v->nap; static u64 told[MAXV]; u32 w = 0; if (!nap || t < nap + ms * 3 || t < told[i] + ms * 3) continue;
        if (d && t > d + ms * 3) { late.timers++; if (d != 1 && (int)((t - d) / ms) > late.most) late.most = (int)((t - d) / ms); told[i] = t; kick(v); continue; } for (k = 0; k < 8; k++) w |= v->irr[k]; if (w || (!i && pic_pending() >= 0)) late.kicks++, told[i] = t, kick(v); } }
void vm_late(char *o, int n) { snprintf(o, n, "%u timers late, up to %d ms; %u calls repeated", late.timers, late.most, late.kicks); }
void vm_poll(void) { if (!M.on) return; if (M.stuck) { linux_watch(); return; } wake_late(); if (M.npool < POOL) { u64 t = ticks_us(); M.wants = 0; while (M.npool < POOL && refill(1) && ticks_us() - t < 5000); } vmdev_poll(); pass_poll(); linux_watch(); }
/* the main core's rest while Linux runs: until a request, an interrupt, or the time is over */
u64 vm_due(void);
void vm_rest(int ms) { static int can = -1; u64 end = rdtsc_() + M.tsc_khz * ms, due = vm_due(); u32 seen = vm_work, prog = works_[0], c[4]; if (can < 0) { cpuid2(1, 0, c); can = (c[2] >> 3 & 1) && !(c[2] >> 31); } if (vmdev_busy() || M.wants) return; if (due && due < end) end = due; while (vm_work == seen && works_[0] == prog && !M.stop && rdtsc_() < end) { if (can && (end != due || rdtsc_() + M.tsc_khz < end)) vm_doze(&vm_work, seen); else BS->Stall(50); } }      /* a picture that waits is shown on time: the last millisecond before it without sleep */
/* all cores back. One that does not come within 3 seconds keeps its memory (stuck), and vm_poll looks for it from then on: when it does come, everything goes on as if nothing had been */
static void vm_stop(void) {
    int i, k, left = 0; u64 t = ticks_ms(); if (!M.on) return; if (!M.stuck) vmdev_stop(); M.stop = 1;
    for (i = 0; i < M.n; i++) { int j = M.v[i].task; if (j < 0) continue; while (!task_done(j) && !M.stuck && ticks_ms() - t < 3000) { smp_serve(); for (k = 0; k < M.n; k++) kick(&M.v[k]); BS->Stall(200); } if (task_done(j)) task_join(j), M.v[i].task = -1; else { left++; kick(&M.v[i]); if (!M.stuck) klog("vm: core %d does not come back\n", i); } }
    if (left) { if (pass_on == 1) pass_quiet(); M.stuck = 1; return; } if (M.stuck) klog("vm: all cores are back now\n"); M.on = 0; M.ended = ticks_ms(); pass_poll(); refused_ = pass_refused(); pass_end();
}

/* ---- "linux" in the terminal ---- */
static int gpl(void) { printf(T_SUB "Linux 6.12 is free software (GPL 2). /system/linux/README says how this kernel was built and where its source is." T_TEXT "\n"); return 0; }
static void report(void) {
    int i, k; u64 up = M.ended - M.start; static const char *nm[] = { "interrupts", "cpuid", "registers", "ports", "pauses", "memory", "windows" };
    printf(T_SUB "%d cores, %d of at most %d MB used, %d ms." T_TEXT "\n", M.n, (int)M.given * 2, (int)((M.low + M.high) >> 20), (int)up); for (i = 0; i < M.n; i++) { Vcpu *v = &M.v[i]; printf(T_SUB "core %-2d thread %-3u asleep %3d%%  came back %u times:", i, v->phys, up ? (int)(v->halted / M.tsc_khz * 100 / up) : 0, (u32)v->exits); for (k = 0; k < 7; k++) if (v->count[k]) printf(" %s %u", nm[k], (u32)v->count[k]); if (v->nodd) { printf("; unknown registers"); for (k = 0; k < v->nodd; k++) printf(" %x", v->msr_odd[k]); } printf("; at %llx" T_TEXT "\n", (unsigned long long)VQ(0x578)); }
}
/* a line for every core: how much it did since the last call, and where Linux is in it */
void vm_cores(int show) { int i; static u64 e[MAXV], h[MAXV], at; u64 now = rdtsc_(); if (show) printf("cores (busy, came back, at):"); for (i = 0; i < M.n; i++) { Vcpu *v = &M.v[i]; u64 d = now - at, z = v->nap, s = v->halted + (z && now > z ? now - z : 0); int pc = d && s > h[i] ? 100 - (int)((s - h[i]) * 100 / d) : 100;      /* nap: it sleeps right now, since then */ if (show) printf(" %d%% %u %x%s", pc < 0 ? 0 : pc, (u32)(v->exits - e[i]), (u32)VQ(0x578), i < M.n - 1 ? "," : "\n"); e[i] = v->exits; h[i] = s; } at = now; }
void vm_halt(void) { if (M.on) { vm_stop(); if (!M.on) vm_free(); } }
void vm_cut(const char *why) { int i; quit(W_ERROR, "%s", why); for (i = 0; i < M.n; i++) kick(&M.v[i]); }      /* from any core: all leave, and the first of them cuts the devices off */
/* the Linux with a picture, from linux.c */
/* asks Linux to close Firefox and write everything to its disk (linux/system/init listens on the serial port), and waits a while for that */
void vm_say(const char *q) { if (!M.on || M.stop || M.quiet) return; if (!M.off && !strcmp(q, "off\n")) M.off = ticks_ms(); lock(&M.plock); while (*q) { int n = (M.rxh + 1) & 1023; if (n == M.rxt) break; M.rx[M.rxh] = *q++; M.rxh = n; } unlock(&M.plock); uart_line(); }
void linux_quit(void);
/* with a graphics card it is told at once, and has 75 seconds from then on, whoever asks: the driver has to let go of the card (linux/gpu/end). Without it 14 seconds, first as if somebody pressed Ctrl+Q, so that Firefox remembers its pages */
int vm_closing(void) { return gpu_on() && M.off ? (int)(ticks_ms() - M.off) : 0; }
void vm_goodbye(void) {
    int card = gpu_on(), said = 0; u64 t = ticks_ms(); if (!M.on || M.stop || M.quiet || (!vm_frames && !card)) return; vm_freeze(0); if (card && M.off) t = M.off, said = 1; else if (!vm_frames || card) said = 1, vm_say("off\n");
    set_status(C_TEXT, card ? "The graphics card is being given back. That can take a minute ..." : steam_on ? "Steam is being closed ..." : "Firefox is being closed ..."); redraw(); if (vm_frames && !card) linux_quit();
    while (M.on && !M.stop && ticks_ms() - t < (card ? 75000 : 14000)) { vm_poll(); if (card) gpu_tick(); vm_rest(2); if (!said && ticks_ms() - t > 9000) said = 1, vm_say("off\n"); } set_status(C_TEXT, "Ready"); }
static char ended_[300]; void linux_said(const char *s); void firefox_open(const char *what);
const char *linux_ended(void) { return ended_; }
int vm_task(int job) { int i; if (M.on && job >= 0) for (i = 0; i < M.n; i++) if (M.v[i].task == job) return 1; return 0; }
int vm_load(u64 *ms) { int i, n = 0; u64 one; *ms = 0; if (M.on) for (i = 0; i < M.n; i++) if (M.v[i].task >= 0) n += task_load(M.v[i].task, &one) * 10, *ms += one; return n; }
int linux_memory(void) { return M.on ? (int)M.given * 2 : 0; }
/* Steam: its own kernel and image, and its disk with the games in /home/.steam */
/* with a graphics card all of Linux's memory is taken at once (vm_start), so it can only be what is left: half of the PC's at most, and an eighth of it stays free for sildenOS and Firefox */
u64 mem_used(void); static u64 card_mb(void) { u64 all = sys.mem_total >> 20, used = mem_used() >> 20, left = all > used + all / 8 ? all - used - all / 8 : 0, mb = all / 2; if (mb > left) mb = left; klog("vm: %d of %d MB are in use, Linux gets %d with the card\n", (int)used, (int)all, (int)(mb & ~1ull)); return mb & ~1ull; }
const char *steam_img(void); int steam_on; static const char GPK[] = "/system/linux/kernel-nvidia", GPI[] = "/system/linux/gpu.img"; extern char gpu_pretend[12]; int gpu_ready(char *why, int n); void gpu_begin(const char *mode, char *cmd, int n), gpu_never(void); static const char STK[] = "/system/linux/kernel-steam", STD_[] = "/home/.steam/disk.img"; int steam_there(void) { return exists(STK) == 1 && exists(steam_img()) == 1; }
int linux_begin(int w, int h, const char *extra, char *why, int n) {
    u64 mb = sys.mem_total >> 20; ended_[0] = 0; if (M.on && !M.stuck) return 1; mb = mb > 4096 ? mb - 2048 : mb / 2; if (mb < 256) mb = 256; if (steam_on && !steam_there()) { snprintf(why, n, "Steam in the virtual PC is not installed: type steam old install"); return 0; } if (!steam_on && exists("/system/linux/system.img") != 1) { snprintf(why, n, "/system/linux/system.img is not on this disk: start from the USB stick and type upgrade"); return 0; }
    { char *t = read_file("/system/linux/linux.cfg", 0), v[40], cmd[600]; int cores = 0, r; if (steam_on && (pass_wanted(1) || gpu_pretend[0]) && (mb = card_mb()) < 512) { free(t); gpu_pretend[0] = 0; snprintf(why, n, "too little memory is free for the graphics card's Linux: close Firefox and other programs, or restart the PC"); return 0; } if (t) { if (cfg_get(t, "mb", v, 40)) mb = atoi(v); if (cfg_get(t, "cores", v, 40)) cores = atoi(v); }
      snprintf(cmd, sizeof cmd, "quiet root=/dev/vda ro rootfstype=squashfs init=/silden/init keymap=%.2s %s", sys.keymap, extra); if (!cores) { cores = smp_threads() * 2 / 3; if (cores < 1) cores = 1; } if (t) { char *a = strstr(t, "append="); if (a) { int l = 0; a += 7; while (a[l] && a[l] != 13 && a[l] != 10) l++; snprintf(cmd + strlen(cmd), sizeof cmd - strlen(cmd), " %.*s", l > 300 ? 300 : l, a); } } free(t);
      if (steam_on) { if (sys.readonly) { snprintf(why, n, "this disk is read-only"); return 0; } if (!make_dir("/home/.steam")) { snprintf(why, n, "/home/.steam cannot be made"); return 0; } if (pass_wanted(1) || gpu_pretend[0]) { r = 0; if (gpu_ready(why, n)) { char g[80]; gpu_begin("steam", g, sizeof g); snprintf(cmd + strlen(cmd), sizeof cmd - strlen(cmd), " %s", g); pass_ask = !gpu_pretend[0]; r = vm_start(GPK, GPI, mb, cores, cmd, steam_img(), STD_, w, h, why, n); pass_ask = 0; if (!r) gpu_never(); } gpu_pretend[0] = 0; return r; }      /* with the NVIDIA card */
        r = vm_start(STK, 0, mb, cores, cmd, steam_img(), STD_, w, h, why, n); return r; }
      r = vm_start("/system/linux/kernel", 0, mb, cores, cmd, "/system/linux/system.img", sys.readonly ? 0 : "/system/linux/data.img", w, h, why, n); return r; }
}
/* the same Linux without a picture (gpu.c): look, test or install */
int vm_card(const char *mode, int pass, char *why, int n) {
    u64 mb = sys.mem_total >> 21; char cmd[300], g[80]; int r; if (M.on) { snprintf(why, n, M.stuck ? "a core of the last Linux does not come back. Restart the PC" : "it runs already"); return 0; } if (mb > 2048) mb = 2048; ended_[0] = 0; if (!make_dir("/home/.steam")) { snprintf(why, n, "/home/.steam cannot be made"); return 0; } gpu_begin(mode, g, sizeof g); snprintf(cmd, sizeof cmd, "quiet %s", g);
    { char *t = read_file("/system/linux/linux.cfg", 0), *a = t ? strstr(t, "append=") : 0; if (a) { int l = 0; a += 7; while (a[l] && a[l] != 13 && a[l] != 10) l++; snprintf(cmd + strlen(cmd), sizeof cmd - strlen(cmd), " %.*s", l > 150 ? 150 : l, a); } free(t); }
    steam_on = 1; pass_ask = pass; r = vm_start(GPK, GPI, mb, smp_threads() > 1 ? 2 : 1, cmd, steam_img(), STD_, 0, 0, why, n); pass_ask = 0; if (!r) steam_on = 0; return r;
}
/* did it end by itself? Then everything back. The last lines it wrote go to the log */
void linux_watch(void) {
    static char l[400]; static int nl; while (M.on && !M.quiet && M.tail != M.head) { char x = M.ring[M.tail++ % RING]; if (x == '\n' || nl > 390) { static u32 many; l[nl] = 0; nl = 0; { int gpu_line(char *l); void gpu_key(void); int g = !strncmp(l, "@gpu ", 5), mine = !g || gpu_line(l); if (!mine) l[0] = '?'; if (!strcmp(l, "@gpukey")) gpu_key(); if (l[0]) if (!g || !mine || !isdigit((u8)l[5]) || !(many++ % 30)) klog("LINUX %s\n", l); } if (l[0] == '@') { int web_seat(int k), w = web_seat(steam_on); linux_said(l + 1); web_seat(w); } } else if (x != '\r') l[nl++] = x; }
    if (!M.on || !M.stop || M.quiet) return; if (M.stuck) { vm_stop(); if (!M.on) vm_free(); return; } vm_stop(); snprintf(ended_, sizeof ended_, M.why == W_OFF ? "Linux has switched itself off." : "Linux has ended: %s", M.msg); klog("vm: %s\n", ended_); if (!M.on) vm_free();
}
int c_linux(int c, char **v) {
    char why[300], more[200] = "", cl[260]; u32 *away = 0; int j_, pci = 0, verbose = 0, i, cores = 0, mb = 512, limit = 60000, r = 0; char *b; u64 t;
    if (c > 1 && !strcmp(v[1], "about")) return gpl();
    if (c > 1 && !strcmp(v[1], "start")) { firefox_open(0); return 0; }
    if (c > 1 && !strcmp(v[1], "stop")) { if (!M.on) { printf("Linux is not running.\n"); return 0; } vm_goodbye(); vm_halt(); printf("Linux was switched off.\n"); return 0; }
    if (c > 1 && !strcmp(v[1], "status")) { extern u64 vm_rx, vm_tx; if (!M.on) printf("Linux is not running. %s\n", ended_); else { M.ended = ticks_ms(); report(); { int pw, ph; void vm_picture(int *, int *); vm_picture(&pw, &ph); printf(T_SUB "picture %d x %d, ", pw, ph); } { u32 q[4]; void vm_inputs(u32 *); vm_inputs(q); printf(T_SUB "keys %u, taken by Linux %u; pointer %u, taken %u" T_TEXT "\n", q[0], q[1], q[2], q[3]); } printf(T_SUB "pictures %u, network %d KB in, %d KB out, %d MB ready for it" T_TEXT "\n", vm_frames, (int)(vm_rx >> 10), (int)(vm_tx >> 10), M.npool * 2); } return 0; }
    for (i = 1; i < c; i++) if (!strcmp(v[i], "all")) verbose = 1; else if (!strcmp(v[i], "pci")) pci = 1; else if (!strncmp(v[i], "arg=", 4)) snprintf(more, sizeof more, "%s", v[i] + 4); else if (!strncmp(v[i], "cores=", 6)) cores = atoi(v[i] + 6); else if (!strncmp(v[i], "mb=", 3)) mb = atoi(v[i] + 3); else if (strcmp(v[i], "test")) { printf("usage: linux start | stop | status | about\n       linux test [all] [cores=n] [mb=n]   a small Linux that measures and ends. all: everything that it writes\n"); return 1; }
    if (c < 2) { printf("%s\n" T_SUB "linux test starts a small Linux and says how well it runs; linux about" T_TEXT "\n", vm_able(why, sizeof why) ? T_OK "This PC can run Linux beside sildenOS." T_TEXT : why); return 0; }
    if (mb < 128) mb = 128; if (gpu_busy()) return 1; if (pci && pass_wanted(0) && pass_vendor(0x10de)) { printf("/system/linux/pass.cfg names an NVIDIA card. Only " T_HI "gpu look" T_TEXT " and Steam use it, with a guard for its temperature.\n"); return 1; } printf("Getting ready ...\n"); redraw(); vm_halt(); ++*nobreak;
    if (pci && !pass_wanted(0)) { printf("/system/linux/pass.cfg names no device.\n"); --*nobreak; return 1; } pass_ask = pci; if (pci && (away = page_alloc(4096))) for (i = 0; i < 1024; i++) away[i] = 0x4E444C53;      /* a page of ours that the device is told to change */
    snprintf(cl, sizeof cl, "away=%llx %s %s", (unsigned long long)away, verbose ? "earlyprintk=serial,ttyS0,115200" : "quiet", more);
    i = vm_start(pci ? "/system/linux/kernel-pass" : "/system/linux/kernel", "/system/linux/test.img", mb, cores, cl, 0, 0, 0, 0, why, sizeof why); pass_ask = 0;
    if (!i) {
        printf(T_BAD "Linux cannot run: %s" T_TEXT "\n", why); if (strstr(why, "setup")) printf("Switch the PC off. Switch it on and press F2 again and again (Lenovo: also Fn+F2) until the setup comes. Look for\n" T_HI "AMD V(TM) Technology" T_TEXT ", " T_HI "SVM Mode" T_TEXT " or " T_HI "Virtualization" T_TEXT " (Configuration, or Advanced), set it to " T_HI "Enabled" T_TEXT ", and press F10 to save.\n"); --*nobreak; return 1; }
    M.quiet = 1; b = malloc(4100); t = ticks_ms();
    while (!M.stop || M.tail != M.head) {
        Key k = getkey(M.tail != M.head ? 0 : 20); u32 n = M.head - M.tail; int j; if (n > 4000) n = 4000; for (i = j = 0; i < (int)n; i++) { char x = M.ring[(M.tail + i) % RING]; if (x != '\r') b[j++] = x; } if (n) con_write(b, j), M.tail += n, redraw();
        if (k.ch == 3 || (k.ctrl && k.ch == 'c')) { quit(W_STOPPED, "stopped with Ctrl+C"); } if (ticks_ms() - t > (u64)limit) quit(W_ERROR, "no end after %d seconds", limit / 1000);
    }
    vm_stop(); if (away) { for (i = j_ = 0; i < 1024; i++) j_ += away[i] != 0x4E444C53; printf(j_ ? T_BAD "The device CHANGED memory of sildenOS." T_TEXT "\n" : "sildenOS's memory is untouched, %u accesses were refused.\n", refused_); page_free(away, 4096); } free(b); brk_flag = 0; if (M.why == W_OFF) { r = M.status != 42; printf(r ? T_BAD "Linux ended with number %d" T_TEXT "\n" : T_OK "Linux ran and switched itself off properly." T_TEXT "\n", M.status); } else { r = 1; printf(T_BAD "%s" T_TEXT "\n", M.msg); } if (!M.on) vm_forget(); report(); if (!M.on) vm_free(); else M.quiet = 0; --*nobreak; return r;
}
