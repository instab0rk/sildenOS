/* What the files of openlibm in this folder need, for SildenOS. They are used by JavaScript only (jm_...), see ../port.h */
#ifndef MATH_PRIVATE_H
#define MATH_PRIVATE_H
#include "../port.h"
typedef uint32_t u_int32_t; typedef uint64_t u_int64_t;
typedef union { double value; struct { uint32_t lsw, msw; } parts; struct { uint64_t w; } xparts; } ieee_double_shape_type;
#define EXTRACT_WORDS(a, b, d) do { ieee_double_shape_type u_; u_.value = (d); (a) = u_.parts.msw; (b) = u_.parts.lsw; } while (0)
#define EXTRACT_WORD64(i, d) do { ieee_double_shape_type u_; u_.value = (d); (i) = u_.xparts.w; } while (0)
#define GET_HIGH_WORD(i, d) do { ieee_double_shape_type u_; u_.value = (d); (i) = u_.parts.msw; } while (0)
#define GET_LOW_WORD(i, d) do { ieee_double_shape_type u_; u_.value = (d); (i) = u_.parts.lsw; } while (0)
#define INSERT_WORDS(d, a, b) do { ieee_double_shape_type u_; u_.parts.msw = (a); u_.parts.lsw = (b); (d) = u_.value; } while (0)
#define INSERT_WORD64(d, i) do { ieee_double_shape_type u_; u_.xparts.w = (i); (d) = u_.value; } while (0)
#define SET_HIGH_WORD(d, v) do { ieee_double_shape_type u_; u_.value = (d); u_.parts.msw = (v); (d) = u_.value; } while (0)
#define SET_LOW_WORD(d, v) do { ieee_double_shape_type u_; u_.value = (d); u_.parts.lsw = (v); (d) = u_.value; } while (0)
#define STRICT_ASSIGN(t, a, b) ((a) = (b))
#define nan_mix(x, y) ((x) + (y))
#define __ieee754_sqrt sqrt
#define __ieee754_acos acos
#define __ieee754_acosh acosh
#define __ieee754_log log
#define __ieee754_log2 log2
#define __ieee754_atanh atanh
#define __ieee754_asin asin
#define __ieee754_atan2 atan2
#define __ieee754_exp exp
#define __ieee754_cosh cosh
#define __ieee754_fmod fmod
#define __ieee754_pow pow
#define __ieee754_log10 log10
#define __ieee754_sinh sinh
#define __ieee754_hypot hypot
int __ieee754_rem_pio2(double, double *); double __kernel_sin(double, double, int); double __kernel_cos(double, double); double __kernel_tan(double, double, int); int __kernel_rem_pio2(double *, double *, int, int, int); double __ldexp_exp(double, int);
#define DBL_MANT_DIG 53
#define LDBL_MANT_DIG 53
#define DBL_MAX_EXP 1024
#define LDBL_MAX_EXP 1024
#define OLM_DLLEXPORT
#define openlibm_weak_reference(a, b)
#define openlibm_strong_reference(a, b)
#define __inline
#endif
