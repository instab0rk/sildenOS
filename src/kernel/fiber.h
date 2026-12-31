#ifndef FIBER_H
#define FIBER_H
typedef struct Fib Fib;
Fib *fib_go(void (*fn)(void *), void *arg); void fib_cancel(Fib *f); void fib_dead(Fib *f, void (*fn)(void *)); void fib_yield(void); int fib_run(void);
int fib_on(void); int fib_cancelled(void);                        /* are we in one? has it been told to stop? */
Fib *fib_go_big(void (*fn)(void *), void *arg, int stack); void fib_kill(Fib *f);      /* a stack of another size; an end without asking */
int fib_due(void); void fib_sleep(u64 until); void fib_rest(u64 until); void fib_poke(void); void fib_wake(Fib *f);                  /* costs nothing until then (ticks_ms) */
int fib_offload(int (*fn)(void *), void *arg);
void fib_doing(const char *what); int fib_held(const char **what);      /* what it is at just now; and for how many ms it has kept the others waiting at most, and at what */
#endif
