/* fibers (src/kernel/fiber.h) on the PC that builds, for tests: with the C library's own way to change stacks */
#include <stdlib.h>
#include <ucontext.h>
typedef struct Fib { ucontext_t c; void (*fn)(void *), (*dead)(void *); void *arg, *stk; int state; struct Fib *next; } Fib; static Fib *all, *cur; static ucontext_t main_;
static void entry(void) { cur->fn(cur->arg); cur->state = 2; } int fib_on(void) { return cur != 0; } void fib_doing(const char *w) { }
Fib *fib_go_big(void (*fn)(void *), void *arg, int size) { Fib *f = calloc(1, sizeof *f); f->stk = malloc(size); f->fn = fn; f->arg = arg; getcontext(&f->c); f->c.uc_stack.ss_sp = f->stk; f->c.uc_stack.ss_size = size; f->c.uc_link = &main_; makecontext(&f->c, entry, 0); f->next = all; all = f; return f; }
void fib_dead(Fib *f, void (*fn)(void *)) { f->dead = fn; } void fib_yield(void) { swapcontext(&cur->c, &main_); } void fib_crash(void) { cur->state = 3; swapcontext(&cur->c, &main_); }
int fib_run(void) { Fib *f, **p; int n = 0; for (f = all; f; f = f->next) { cur = f; swapcontext(&main_, &f->c); cur = 0; if (f->state == 3) { f->state = 2; if (f->dead) f->dead(f->arg); } n++; } for (p = &all; (f = *p); ) if (f->state == 2) { *p = f->next; free(f->stk); free(f); } else p = &f->next; return n; }
