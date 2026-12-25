/* The functions that the JavaScript engine expects from a system (see port.h). */
#include "port.h"
#undef lrint
#undef signbit
unsigned long long ticks_us(void);
double jm_nan(void) { union { u64 u; double d; } v; v.u = 0x7ff8000000000000ULL; return v.d; }
double jm_sqrt(double x) { __asm__ volatile(".byte 0xf2,0x0f,0x10,0x00,0xf2,0x0f,0x51,0xc0,0xf2,0x0f,0x11,0x00" : : "a"(&x) : "memory"); return x; }      /* sqrtsd */
long jm_lrint(double x) { double r = jm_rint(x); return (long)r; }
int jm_signbit(double x) { union { double d; u64 u; } v; v.d = x; return (int)(v.u >> 63); }
char *strncat(char *d, const char *s, size_t n) { char *p = d + strlen(d); while (n-- && *s) *p++ = *s++; *p = 0; return d; }
int gettimeofday(struct timeval *t, void *z) { long long ms = js_wall_ms(); t->tv_sec = ms / 1000; t->tv_usec = (long)(ms % 1000) * 1000; return 0; }
int clock_gettime(int which, struct timespec *t) { unsigned long long us = ticks_us(); t->tv_sec = us / 1000000; t->tv_nsec = (long)(us % 1000000) * 1000; return 0; }
int getentropy(void *b, size_t n) { js_random(b, (int)n); return 0; }
/* what other compilers have built in */
static int clz_(unsigned a) { int n = 0; if (!a) return 32; if (!(a >> 16)) n += 16, a <<= 16; if (!(a >> 24)) n += 8, a <<= 8; if (!(a >> 28)) n += 4, a <<= 4; if (!(a >> 30)) n += 2, a <<= 2; return n + !(a >> 31); }
int __builtin_clzll(unsigned long long a) { return a >> 32 ? clz_((unsigned)(a >> 32)) : 32 + clz_((unsigned)a); }
int __builtin_ctz(unsigned a) { return a ? 31 - clz_(a & -a) : 32; }
int __builtin_ctzll(unsigned long long a) { return (unsigned)a ? __builtin_ctz((unsigned)a) : 32 + __builtin_ctz((unsigned)(a >> 32)); }
size_t malloc_usable_size(const void *p) { return 0; }              /* js.c brings its own memory */
