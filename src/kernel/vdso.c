/* The clock for programs that run without a Linux: Linux puts a small library into every program (its "vDSO"), and the C library asks that for the time instead of the kernel. Firefox asks
 * thousands of times a second. The clock itself never changes while programs run, so what is needed to count from the processor's own clock stands behind it (lx.c writes it there).
 * This file is not compiled with sildenOS, whose compiler makes no libraries: tests/host/vdso.sh makes vdso.h out of it with gcc. */
typedef unsigned long long u64; typedef long long i64;
struct Clock { u64 from, per_ms; i64 wall_ns, mono_ns; };                       /* the processor's clock at 0, its ticks in a millisecond, and what is added */
extern const char __ehdr_start[] __attribute__((visibility("hidden")));
#define C ((const volatile struct Clock *)(__ehdr_start + 0x2000))
static inline u64 ticks(void) { unsigned a, d; __asm__ volatile("lfence\n rdtsc" : "=a"(a), "=d"(d)); return (u64)d << 32 | a; }
static inline u64 ns(void) { u64 d = ticks() - C->from, f = C->per_ms; return d / f * 1000000 + d % f * 1000000 / f; }      /* as lx_ns in lxfs.c: both give the same */
static inline long call(long n, long a, long b) { long r; __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b) : "rcx", "r11", "memory"); return r; }
int __vdso_clock_gettime(int id, i64 *t) { i64 n; if (id == 0 || id == 5 || id == 11) n = (i64)ns() + C->wall_ns; else if (id == 1 || id == 4 || id == 6 || id == 7) n = (i64)ns() + C->mono_ns; else return (int)call(228, id, (long)t); t[0] = n / 1000000000; t[1] = n % 1000000000; return 0; }
int __vdso_gettimeofday(i64 *t, int *z) { i64 n = (i64)ns() + C->wall_ns; if (t) t[0] = n / 1000000000, t[1] = n % 1000000000 / 1000; if (z) z[0] = z[1] = 0; return 0; }
i64 __vdso_time(i64 *t) { i64 n = ((i64)ns() + C->wall_ns) / 1000000000; if (t) *t = n; return n; }
