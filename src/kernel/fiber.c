/* Fibers: things on the main core that take turns, each with a stack of its own. A web page needs dozens of files, and
 * getting one is mostly waiting; with fibers they all wait at the same time, while keys and scrolling go on as usual.
 * A fiber runs until it waits for the network (net_idle() in net.c), then the next one gets its turn. Long sums, such as
 * the ones that open a secure connection, are handed to another processor core meanwhile: fib_offload(). */
#include "kernel.h"
#include "fiber.h"
#define FSTACK (384 * 1024)
struct Fib { u64 sp; u8 *stk; void (*fn)(void *); void *arg; int state, cancel, size, net; u64 wake; struct Fib *next; void (*dead)(void *); const char *doing, *held_at; int held, told; };       /* state: 1 can run, 2 finished */
void fib_switch(u64 *save, u64 to);
asm(".text\n.globl fib_switch\nfib_switch:\n push %rbp\n push %rbx\n push %rdi\n push %rsi\n push %r12\n push %r13\n push %r14\n push %r15\n sub $168,%rsp\n"
    " movups %xmm6,(%rsp)\n movups %xmm7,16(%rsp)\n"
    " mov %rsp,(%rcx)\n mov %rdx,%rsp\n"
    " movups (%rsp),%xmm6\n movups 16(%rsp),%xmm7\n"
    " add $168,%rsp\n pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rsi\n pop %rdi\n pop %rbx\n pop %rbp\n ret\n");
static Fib *all, *cur; static u64 main_sp; static u8 *spare[16]; static int nspare, inside;
int fib_on(void) { return cur != 0; }
int fib_cancelled(void) { return cur && cur->cancel; }
static void entry(void) { cur->fn(cur->arg); cur->state = 2; fib_switch(&cur->sp, main_sp); for (;;); }
Fib *fib_go(void (*fn)(void *), void *arg) { return fib_go_big(fn, arg, FSTACK); }
Fib *fib_go_big(void (*fn)(void *), void *arg, int size) {
    Fib *f = calloc(1, sizeof *f); u64 *s; f->size = size; f->stk = nspare && size == FSTACK ? spare[--nspare] : page_alloc(size); if (!f->stk) { free(f); return 0; } f->fn = fn; f->arg = arg; f->state = 1;
    s = (u64 *)(((u64)f->stk + size - 256) & ~(u64)15); *--s = 0; *--s = (u64)entry; s -= 8; memset(s, 0, 64); s = (u64 *)((u8 *)s - 168); memset(s, 0, 168); f->sp = (u64)s; f->next = all; all = f; return f;
}
void fib_dead(Fib *f, void (*fn)(void *)) { f->dead = fn; }        /* fn(arg) when it crashed */
void fib_cancel(Fib *f) { if (f) f->cancel = 1; }
void fib_kill(Fib *f) { if (f && f != cur) f->state = 2; }
void fib_wake(Fib *f) { if (f) f->wake = 0; }
void fib_sleep(u64 until) { if (cur) { cur->wake = until; fib_switch(&cur->sp, main_sp); } }
/* until then, or until something comes from the network */
void fib_rest(u64 until) { if (cur) { cur->net = 1; fib_sleep(until); cur->net = 0; } }
void fib_poke(void) { Fib *f; for (f = all; f; f = f->next) if (f->net) f->wake = 0; }
int fib_due(void) { Fib *f; u64 t = ticks_ms(); int d = 1000; for (f = all; f; f = f->next) if (f->state == 1) { int k = f->wake > t ? (int)(f->wake - t) : 0; if (k < d) d = k; } return d; }      /* ms until one of them has something to do */
void fib_yield(void) { if (cur) fib_switch(&cur->sp, main_sp); }
void fib_doing(const char *w) { if (cur) cur->doing = w; } int fib_held(const char **w) { if (w) *w = cur && cur->held_at ? cur->held_at : "nothing"; return cur ? cur->held / 1000 : 0; }
static void held(Fib *f, u64 us) { if (!f->doing) return; if (us > (u64)f->held) f->held = (int)us, f->held_at = f->doing; if (us > 60000 && f->told++ < 10) klog("held up for %d ms: %s\n", (int)(us / 1000), f->doing); }      /* only those that say what they are at. Everything stands still meanwhile, so it should be a few ms */
static int resume(void *a) { fib_switch(&main_sp, ((Fib *)a)->sp); return 0; }
/* everyone gets a turn. Called where the system waits: for a key, or for the network */
int fib_run(void) {
    Fib *f, **p; int n = 0; u64 t = ticks_ms(); if (inside || cur || !all || thread_id()) return 0; inside = 1;
    for (f = all; f; f = f->next) if (f->state == 1 && f->wake <= t) { u64 a = ticks_us(); cur = f; f->wake = 0; if (guarded(resume, f, "work in the background") == -1000) { f->state = 2; if (f->dead) f->dead(f->arg); } cur = 0; n++; held(f, ticks_us() - a); }      /* a crash or Ctrl+C ends only this one */
    for (p = &all; (f = *p); ) if (f->state == 2) { *p = f->next; if (nspare < 16 && f->size == FSTACK) spare[nspare++] = f->stk; else page_free(f->stk, f->size); free(f); } else p = &f->next;
    inside = 0; return n;
}
void fib_unwind(void) { inside = 0; cur = 0; }                       /* a program was stopped while it waited in here */
/* fn(arg) on another core if there is one; other fibers go on meanwhile */
int fib_offload(int (*fn)(void *), void *arg) { int id; if (!cur || !smp_active()) return fn(arg); id = spawn(fn, arg); if (id < 0) return fn(arg); while (!task_done(id)) fib_sleep(ticks_ms() + 1); return task_join(id); }
