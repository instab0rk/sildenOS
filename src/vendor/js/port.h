/* The JavaScript engine (QuickJS-ng, see LICENSE) and its mathematics (openlibm, see libm/LICENSE.md) in SildenOS: both are taken
 * over as they are; this file stands between them and our small C library. The maths functions get names of their own, so
 * that nothing else changes. */
#ifndef JS_PORT_H
#define JS_PORT_H
#include "libc.h"
#include "limits.h"
#undef _WIN32
#undef __linux__
#undef __GNUC__
#define __wasi__ 1                                                    /* no threads, no files */
#define QJS_DISABLE_OS_CLOCK 1
#undef assert
#define assert(x) ((void)0)
double jm_sqrt(double); double jm_acos(double); double jm_acosh(double); double jm_asin(double); double jm_asinh(double); double jm_atan(double); double jm_atan2(double, double); double jm_atanh(double); double jm_cbrt(double); double jm_cos(double); double jm_cosh(double); double jm_exp(double); double jm_expm1(double); double jm_hypot(double, double); double jm_log(double); double jm_log10(double); double jm_log1p(double); double jm_log2(double); double jm_pow(double, double); double jm_sin(double); double jm_sinh(double); double jm_tan(double); double jm_tanh(double); double jm_fmod(double, double); double jm_floor(double); double jm_ceil(double); double jm_trunc(double); double jm_round(double); double jm_modf(double, double *); double jm_frexp(double, int *); double jm_copysign(double, double); double jm_rint(double); double jm_scalbn(double, int);
#define sqrt jm_sqrt
#define acos jm_acos
#define acosh jm_acosh
#define asin jm_asin
#define asinh jm_asinh
#define atan jm_atan
#define atan2 jm_atan2
#define atanh jm_atanh
#define cbrt jm_cbrt
#define cos jm_cos
#define cosh jm_cosh
#define exp jm_exp
#define expm1 jm_expm1
#define hypot jm_hypot
#define log jm_log
#define log10 jm_log10
#define log1p jm_log1p
#define log2 jm_log2
#define pow jm_pow
#define sin jm_sin
#define sinh jm_sinh
#define tan jm_tan
#define tanh jm_tanh
#define fmod jm_fmod
#define floor jm_floor
#define ceil jm_ceil
#define trunc jm_trunc
#define round jm_round
#define modf jm_modf
#define frexp jm_frexp
#define copysign jm_copysign
#define rint jm_rint
#define scalbn jm_scalbn
#define ldexp jm_scalbn
/* what else the engine asks for */
typedef long long ssize_t; struct timeval { long long tv_sec; long tv_usec; }; struct timespec { long long tv_sec; long tv_nsec; };
#define CLOCK_MONOTONIC 1
int gettimeofday(struct timeval *t, void *z); int clock_gettime(int which, struct timespec *t); int getentropy(void *b, size_t n);
size_t malloc_usable_size(const void *p); char *strncat(char *d, const char *s, size_t n); long jm_lrint(double x); int jm_signbit(double x); int js_printf(const char *f, ...);
#define lrint jm_lrint
#define signbit(x) jm_signbit(x)
#define isfinite(x) (!isnan((x) - (x)))
#undef isnan
#define isnan(x) ((x) != (x))
#undef NAN
#define NAN jm_nan()
double jm_nan(void);
#define PRId64 "lld"
#define PRIu64 "llu"
#define PRIx64 "llx"
#define PRId32 "d"
#define PRIu32 "u"
#define PRIx32 "x"
#define DBL_MAX 1.7976931348623157e308
#define DBL_MIN 2.2250738585072014e-308
#define DBL_EPSILON 2.2204460492503131e-16
long long js_wall_ms(void); void js_random(void *b, int n); void js_fatal(void);
#define abort js_fatal
#endif
