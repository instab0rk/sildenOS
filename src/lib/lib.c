/* sildenOS mini libc: strings, numbers, printf, sort, heap. Shared by boot manager and kernel. */
#include "libc.h"

int errno;

/* ---- assembly helpers (Microsoft x64 calling convention: rcx, rdx, r8, r9) ---- */
asm(".text\n"
".globl memcpy\nmemcpy:\n push %rdi\n push %rsi\n mov %rcx,%rax\n mov %rcx,%rdi\n mov %rdx,%rsi\n mov %r8,%rcx\n rep movsb\n pop %rsi\n pop %rdi\n ret\n"
".globl memset\nmemset:\n push %rdi\n mov %rcx,%r9\n mov %rcx,%rdi\n mov %rdx,%rax\n mov %r8,%rcx\n rep stosb\n mov %r9,%rax\n pop %rdi\n ret\n"
".globl memback\nmemback:\n push %rdi\n push %rsi\n lea -1(%rcx,%r8),%rdi\n lea -1(%rdx,%r8),%rsi\n mov %r8,%rcx\n std\n rep movsb\n cld\n pop %rsi\n pop %rdi\n ret\n"
".globl setjmp\nsetjmp:\n mov %rbx,(%rcx)\n mov %rbp,8(%rcx)\n mov %rdi,16(%rcx)\n mov %rsi,24(%rcx)\n mov %r12,32(%rcx)\n mov %r13,40(%rcx)\n mov %r14,48(%rcx)\n mov %r15,56(%rcx)\n lea 8(%rsp),%rax\n mov %rax,64(%rcx)\n mov (%rsp),%rax\n mov %rax,72(%rcx)\n xor %eax,%eax\n ret\n"
".globl longjmp\nlongjmp:\n mov %edx,%eax\n test %eax,%eax\n jne 1f\n inc %eax\n1:\n mov (%rcx),%rbx\n mov 8(%rcx),%rbp\n mov 16(%rcx),%rdi\n mov 24(%rcx),%rsi\n mov 32(%rcx),%r12\n mov 40(%rcx),%r13\n mov 48(%rcx),%r14\n mov 56(%rcx),%r15\n mov 64(%rcx),%rsp\n jmp *72(%rcx)\n"
);
void memback(void *d, const void *s, size_t n);

void *memmove(void *d, const void *s, size_t n) {
    if ((char *)d <= (char *)s || (char *)d >= (char *)s + n) return memcpy(d, s, n);
    memback(d, s, n);
    return d;
}
int memcmp(const void *a, const void *b, size_t n) {
    const u8 *x = a, *y = b;
    while (n >= 8 && *(u64 *)x == *(u64 *)y) x += 8, y += 8, n -= 8;
    for (; n; n--, x++, y++) if (*x != *y) return *x - *y;
    return 0;
}
void *memchr(const void *s, int c, size_t n) { const u8 *p = s; for (; n; n--, p++) if (*p == (u8)c) return (void *)p; return 0; }
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
char *strcpy(char *d, const char *s) { memcpy(d, s, strlen(s) + 1); return d; }
char *strncpy(char *d, const char *s, size_t n) { size_t i; for (i = 0; i < n && s[i]; i++) d[i] = s[i]; for (; i < n; i++) d[i] = 0; return d; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }
int strncmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { if (*a != *b) return (u8)*a - (u8)*b; if (!*a) break; } return 0; }
int stricmp(const char *a, const char *b) { while (*a && tolower((u8)*a) == tolower((u8)*b)) a++, b++; return tolower((u8)*a) - tolower((u8)*b); }
int strnicmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { int d = tolower((u8)*a) - tolower((u8)*b); if (d) return d; if (!*a) break; } return 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return 0; } }
char *strrchr(const char *s, int c) { char *r = 0; for (;; s++) { if (*s == (char)c) r = (char *)s; if (!*s) return r; } }
size_t strspn(const char *s, const char *set) { size_t n = 0; while (s[n] && strchr(set, s[n])) n++; return n; }
char *strpbrk(const char *s, const char *set) { for (; *s; s++) if (strchr(set, *s)) return (char *)s; return 0; }
char *strstr(const char *a, const char *b) { size_t n = strlen(b); for (;; a++) { if (!strncmp(a, b, n)) return (char *)a; if (!*a) return 0; } }
char *strdup(const char *s) { size_t n = strlen(s) + 1; char *p = malloc(n); if (p) memcpy(p, s, n); return p; }
char *strerror(int e) { return e == ENOENT ? "no such file" : "input/output error"; }
char *strlwr(char *s) { char *p; for (p = s; *p; p++) *p = tolower((u8)*p); return s; }

int isdigit(int c) { return c >= '0' && c <= '9'; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isalpha(int c) { return isupper(c) || islower(c); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
int isxdigit(int c) { return isdigit(c) || ((c | 32) >= 'a' && (c | 32) <= 'f'); }
int isprint(int c) { return c >= 32 && c != 127; }
int iscntrl(int c) { return (c >= 0 && c < 32) || c == 127; }
int isgraph(int c) { return c > 32 && c < 127; }
int ispunct(int c) { return isgraph(c) && !isalnum(c); }
int toupper(int c) { return islower(c) ? c - 32 : c; }
int tolower(int c) { return isupper(c) ? c + 32 : c; }

unsigned long long strtoull(const char *s, char **e, int base) {
    u64 v = 0; int neg = 0, any = 0; const char *st = s;
    while (isspace((u8)*s)) s++;
    if (*s == '-') neg = 1, s++; else if (*s == '+') s++;
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] | 32) == 'x' && isxdigit((u8)s[2])) s += 2, base = 16;
    else if (base == 0) base = *s == '0' ? 8 : 10;
    for (;; s++) {
        int c = (u8)*s, d = isdigit(c) ? c - '0' : isalpha(c) ? (c | 32) - 'a' + 10 : 99;
        if (d >= base) break;
        v = v * base + d; any = 1;
    }
    if (e) *e = (char *)(any ? s : st);
    return neg ? 0 - v : v;
}
long long strtoll(const char *s, char **e, int b) { return (i64)strtoull(s, e, b); }
unsigned long strtoul(const char *s, char **e, int b) { return (unsigned long)strtoull(s, e, b); }
long strtol(const char *s, char **e, int b) { return (long)strtoull(s, e, b); }
int atoi(const char *s) { return (int)strtoull(s, 0, 10); }
int abs(int x) { return x < 0 ? -x : x; }

double ldexp(double x, int e);
static double pow10i(int e) {
    double r = 1, b = 10; int n = e < 0 ? -e : e;
    while (n) { if (n & 1) r *= b; b *= b; n >>= 1; }
    return r;
}
/* Correctly rounded strtod with big integers. It must agree with the C library on Arch to the last bit,
 * or the kernel sildenOS builds of itself would differ from the one built there. */
#define BN 100
typedef struct { u32 d[BN]; } Big;
static void bmul(Big *a, u32 m, u32 add) { u64 c = add; int i; for (i = 0; i < BN; i++) { c += (u64)a->d[i] * m; a->d[i] = (u32)c; c >>= 32; } }
static int bbits(const Big *a) { int i, n; u32 v; for (i = BN - 1; i >= 0 && !a->d[i]; i--); if (i < 0) return 0; for (n = i * 32, v = a->d[i]; v; v >>= 1) n++; return n; }
static void bshl(Big *a, int s) { int w = s / 32, k = s % 32, i; for (i = BN - 1; i >= 0; i--) { u32 v = i >= w ? a->d[i - w] << k : 0; if (k && i > w) v |= a->d[i - w - 1] >> (32 - k); a->d[i] = v; } }
static void bshr1(Big *a) { int i; for (i = 0; i < BN; i++) a->d[i] = a->d[i] >> 1 | (i < BN - 1 ? a->d[i + 1] << 31 : 0); }
static int bsub(Big *a, const Big *b) {                         /* a -= b if a >= b */
    int i; u64 c = 0;
    for (i = BN - 1; i >= 0 && a->d[i] == b->d[i]; i--); if (i >= 0 && a->d[i] < b->d[i]) return 0;
    for (i = 0; i < BN; i++) { u64 t = (u64)a->d[i] - b->d[i] - c; a->d[i] = (u32)t; c = t >> 63; } return 1;
}
double strtod(const char *s, char **end) {
    Big n, d; const char *st = s; int e = 0, neg = 0, any = 0, dig = 0, dot = 0, sh, k; u64 q = 0; double r;
    while (isspace((u8)*s)) s++;
    if (*s == '-') neg = 1, s++; else if (*s == '+') s++;
    memset(&n, 0, sizeof n); memset(&d, 0, sizeof d); d.d[0] = 1;
    for (;; s++) {
        if (*s == '.' && !dot) { dot = 1; continue; }
        if (!isdigit((u8)*s)) break;
        any = 1;
        if (dig || *s != '0') { if (dig < 60) { bmul(&n, 10, *s - '0'); dig++; e -= dot; } else e += !dot; } else e -= dot;
    }
    if (!any) { if (end) *end = (char *)st; return 0; }
    if ((*s | 32) == 'e' && (isdigit((u8)s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit((u8)s[2])))) { char *z; e += (int)strtol(s + 1, &z, 10); s = z; }
    if (end) *end = (char *)s;
    if (!dig || e + dig < -330) return neg ? -0.0 : 0.0;
    if (e + dig > 310) return neg ? -ldexp(1, 1100) : ldexp(1, 1100);
    for (k = 0; k < e; k++) bmul(&n, 10, 0);
    for (k = 0; k > e; k--) bmul(&d, 10, 0);
    sh = 62 - (bbits(&n) - bbits(&d));                          /* so the quotient has 62 or 63 bits */
    if (sh > 0) bshl(&n, sh); else bshl(&d, -sh);
    bshl(&d, 63);
    for (k = 63; k >= 0; k--) { q = q << 1 | bsub(&n, &d); bshr1(&d); }
    k = q >> 62 ? 10 : 9;                                       /* keep 53 bits, round half to even */
    { u64 rest = q & (((u64)1 << k) - 1), half = (u64)1 << (k - 1); q >>= k; if (rest > half || (rest == half && (bbits(&n) || q & 1))) q++; }
    r = ldexp((double)(i64)q, k - sh);
    return neg ? -r : r;
}
double ldexp(double x, int e) { double b = e < 0 ? 0.5 : 2; int n = e < 0 ? -e : e; while (n) { if (n & 1) x *= b; b *= b; n >>= 1; } return x; }
double fmin(double a, double b) { return a < b ? a : b; }
double fmax(double a, double b) { return a > b ? a : b; }
double fabs(double x) { return x < 0 ? -x : x; }
double floor(double x) { double t = (double)(i64)x; return t > x ? t - 1 : t; }
double sqrt(double x) { double r = x > 1 ? x : 1; int i; if (x <= 0) return 0; for (i = 0; i < 60; i++) { double n = (r + x / r) / 2; if (n == r) break; r = n; } return r; }
#define PI_ 3.14159265358979323846
#define LN2_ 0.69314718055994530942
double trunc(double x) { return x >= 9007199254740992.0 || x <= -9007199254740992.0 || x != x ? x : (double)(i64)x; }
double ceil(double x) { double t = trunc(x); return t < x ? t + 1 : t; }
double round(double x) { return x < 0 ? -floor(-x + 0.5) : floor(x + 0.5); }
double fmod(double x, double y) { double q; if (y == 0 || x != x || y != y) return 0.0 / 0.0; q = trunc(x / y); return x - q * y; }
double modf(double x, double *ip) { double t = trunc(x); *ip = t; return x - t; }
double frexp(double x, int *e) { *e = 0; if (x == 0 || x != x) return x; while (fabs(x) >= 1) x /= 2, (*e)++; while (fabs(x) < 0.5) x *= 2, (*e)--; return x; }
double sin(double x) {
    double t, r, x2; int i;
    if (x != x || x - x != 0) return 0.0 / 0.0;
    x -= floor(x / (2 * PI_)) * 2 * PI_; if (x > PI_) x -= 2 * PI_;
    if (x > PI_ / 2) x = PI_ - x; else if (x < -PI_ / 2) x = -PI_ - x;
    for (t = r = x, x2 = x * x, i = 1; i < 12; i++) t *= -x2 / ((2 * i) * (2 * i + 1)), r += t;
    return r;
}
double cos(double x) { return sin(x + PI_ / 2); }
double tan(double x) { return sin(x) / cos(x); }
double exp(double x) {
    int k; double r, t, s; int i;
    if (x != x) return x; if (x > 709) return 1e308 * 10; if (x < -745) return 0;
    k = (int)floor(x / LN2_ + 0.5); r = x - k * LN2_;
    for (s = t = 1, i = 1; i < 25; i++) { t *= r / i; s += t; }
    return ldexp(s, k);
}
double log(double x) {
    int e; double m, y, y2, s, t; int i;
    if (x != x || x < 0) return 0.0 / 0.0; if (x == 0) return -1e308 * 10; if (x - x != 0) return x;
    m = frexp(x, &e); if (m < 0.70710678118654752) m *= 2, e--;
    y = (m - 1) / (m + 1); y2 = y * y; for (s = 0, t = y, i = 1; i < 60; i += 2) { s += t / i; t *= y2; }
    return 2 * s + e * LN2_;
}
double log2(double x) { return log(x) / LN2_; }
double log10(double x) { return log(x) / 2.30258509299404568402; }
double pow(double x, double y) {
    double r = 1, b = x; i64 n;
    if (y == 0) return 1; if (x != x || y != y) return 0.0 / 0.0;
    if (y == trunc(y) && fabs(y) < 1e18) { n = (i64)(y < 0 ? -y : y); while (n) { if (n & 1) r *= b; b *= b; n >>= 1; } return y < 0 ? 1 / r : r; }
    if (x < 0) return 0.0 / 0.0; if (x == 0) return y > 0 ? 0 : 1e308 * 10;
    return exp(y * log(x));
}
double cbrt(double x) { double r; if (x == 0 || x != x) return x; r = pow(fabs(x), 1.0 / 3); r = (2 * r + fabs(x) / (r * r)) / 3; return x < 0 ? -r : r; }
double atan(double x) {
    int inv = 0, neg = x < 0, i; double r = 0, t, x2; if (x != x) return x;
    if (neg) x = -x; if (x > 1) x = 1 / x, inv = 1;
    { int red = x > 0.4142135623730950; if (red) x = (x - 1) / (x + 1);
      for (t = x, x2 = x * x, i = 0; i < 80; i++) { r += t / (2 * i + 1); t *= -x2; }
      if (red) r += PI_ / 4; }
    if (inv) r = PI_ / 2 - r; return neg ? -r : r;
}
double atan2(double y, double x) { if (x > 0) return atan(y / x); if (x < 0) return y >= 0 ? atan(y / x) + PI_ : atan(y / x) - PI_; return y > 0 ? PI_ / 2 : y < 0 ? -PI_ / 2 : 0; }
double asin(double x) { if (x > 1 || x < -1) return 0.0 / 0.0; return atan2(x, sqrt(1 - x * x)); }
double acos(double x) { if (x > 1 || x < -1) return 0.0 / 0.0; return atan2(sqrt(1 - x * x), x); }
int __builtin_clz(unsigned x) { int n = 0; if (!x) return 32; while (!(x & 0x80000000u)) x <<= 1, n++; return n; }
void __builtin_trap(void) { asm(".byte 0x0f,0x0b"); }          /* ud2: always an exception; a write to address 0 is not, with most firmware */
int vsprintf(char *b, const char *f, va_list ap) { return vsnprintf(b, 1 << 20, f, ap); }

static u32 rseed = 12345;
void srand(unsigned s) { rseed = s ? s : 1; }
int rand(void) { rseed ^= rseed << 13; rseed ^= rseed >> 17; rseed ^= rseed << 5; return rseed & 0x7fffffff; }

/* heapsort: no recursion, no worst case */
static void swp(u8 *a, u8 *b, size_t n) { while (n--) { u8 t = *a; *a++ = *b; *b++ = t; } }
void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    u8 *b = base; size_t i, c, r, end = n;
    if (n < 2) return;
    for (i = n / 2; ; ) {
        if (i) i--; else { if (--end == 0) return; swp(b, b + end * sz, sz); }
        for (r = i; (c = 2 * r + 1) < end; r = c) {
            if (c + 1 < end && cmp(b + c * sz, b + (c + 1) * sz) < 0) c++;
            if (cmp(b + r * sz, b + c * sz) >= 0) break;
            swp(b + r * sz, b + c * sz, sz);
        }
    }
}

/* ---- printf ---- */
typedef struct { char *b; size_t n, len; } Out;
static void oc(Out *o, int c) { if (o->len + 1 < o->n) o->b[o->len] = c; o->len++; }
static void os_(Out *o, const char *s, int len, int width, int left, int zero) {
    int pad = width - len;
    if (zero && !left && len && (*s == '-')) oc(o, *s++), len--;
    if (!left) while (pad-- > 0) oc(o, zero ? '0' : ' ');
    while (len-- > 0) oc(o, *s++);
    if (left) while (pad-- > 0) oc(o, ' ');
}
/* width counts characters, not UTF-8 bytes, so columns with æøå line up */
static int u8extra(const char *s, int n) { int x = 0; while (n-- > 0) if ((*s++ & 0xC0) == 0x80) x++; return x; }

int vsnprintf(char *b, size_t n, const char *f, va_list ap) {
    Out o; char t[80];
    o.b = b; o.n = n; o.len = 0;
    for (; *f; f++) {
        int left = 0, zero = 0, plus = 0, alt = 0, width = 0, prec = -1, lng = 0, c, i;
        if (*f != '%') { oc(&o, *f); continue; }
        for (f++;; f++) { if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+') plus = 1; else if (*f == '#') alt = 1; else if (*f != ' ') break; }
        if (*f == '*') { width = va_arg(ap, int); if (width < 0) left = 1, width = -width; f++; } else while (isdigit((u8)*f)) width = width * 10 + *f++ - '0';
        if (*f == '.') { f++; prec = 0; if (*f == '*') prec = va_arg(ap, int), f++; else while (isdigit((u8)*f)) prec = prec * 10 + *f++ - '0'; }
        for (;; f++) {
            if (*f == 'l') { if (f[1] == 'l') lng = 1, f++; } else if (*f == 'z' || *f == 'j' || *f == 't') lng = 1;
            else if (*f == 'I' && f[1] == '6') lng = 1, f += 2; else if (*f == 'h') lng = lng; else break;
        }
        c = *f;
        if (!c) break;
        if (c == 'c') { t[0] = va_arg(ap, int); os_(&o, t, 1, width, left, 0); }
        else if (c == 's') {
            const char *s = va_arg(ap, char *); int l = 0;
            if (!s) s = "(null)";
            while ((prec < 0 || l < prec) && s[l]) l++;
            os_(&o, s, l, width + u8extra(s, l), left, 0);
        } else if (strchr("diuxXop", c)) {
            u64 v; int neg = 0, base = c == 'o' ? 8 : (c | 32) == 'x' || c == 'p' ? 16 : 10; char *p = t + 79;
            if (c == 'p') v = (u64)va_arg(ap, void *), alt = 1;
            else if (c == 'd' || c == 'i') { i64 s = lng ? va_arg(ap, i64) : (i64)va_arg(ap, int); neg = s < 0; v = neg ? 0 - (u64)s : (u64)s; }
            else v = lng ? va_arg(ap, u64) : (u64)va_arg(ap, unsigned);
            i = 0; *p = 0;
            { u64 q = v; do { int d = (int)(q % base); *--p = d < 10 ? '0' + d : (c == 'X' ? 'A' : 'a') + d - 10; q /= base; i++; } while (q); }
            while (i < prec && p > t + 4) *--p = '0', i++;
            if (alt && base == 16 && v) *--p = c == 'X' ? 'X' : 'x', *--p = '0';
            if (neg) *--p = '-'; else if (plus) *--p = '+';
            os_(&o, p, (int)(t + 79 - p), width, left, zero && prec < 0);
        } else if (strchr("fFgGeE", c)) {
            double d = va_arg(ap, double); char *p = t; u64 ip; int k, ex = 0, g = (c | 32) == 'g', e = (c | 32) == 'e';
            if (prec < 0) prec = 6;
            if (d < 0) *p++ = '-', d = -d;
            if (d != d) { strcpy(p, "nan"); p += 3; }
            else if (d > 1e300) { strcpy(p, "inf"); p += 3; }
            else {
                if (e || (g && d != 0 && (d >= 1e15 || d < 1e-5))) { while (d >= 10) d /= 10, ex++; while (d && d < 1) d *= 10, ex--; e = 1; }
                if (prec > 15) prec = 15;
                d += 0.5 / pow10i(prec);
                ip = (u64)d; d -= (double)ip;
                p += snprintf(p, 40, "%llu", ip);
                if (prec) { *p++ = '.'; for (k = 0; k < prec; k++) { int q; d *= 10; q = (int)d; if (q > 9) q = 9; *p++ = '0' + q; d -= q; } if (g) { while (p[-1] == '0') p--; if (p[-1] == '.') p--; } }
                if (e) p += snprintf(p, 10, "e%+03d", ex);
            }
            os_(&o, t, (int)(p - t), width, left, zero);
        } else oc(&o, c);
    }
    if (n) b[o.len < n ? o.len : n - 1] = 0;
    return (int)o.len;
}
int snprintf(char *b, size_t n, const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vsnprintf(b, n, f, ap); va_end(ap); return r; }
int sprintf(char *b, const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vsnprintf(b, 1 << 20, f, ap); va_end(ap); return r; }

/* ---- heap: power-of-two free lists on top of page_alloc(); big blocks are pages of their own ---- */
void *page_alloc(size_t bytes);              /* provided by the boot manager / kernel */
void page_free(void *p, size_t bytes);
typedef struct Hdr { u64 size; struct Hdr *next; } Hdr;    /* 16 bytes keeps alignment */
static Hdr *bins[24];
static u8 *chunk; static size_t chunk_left;
u64 heap_used;
#define BIGMIN (1 << 17)
void (*heap_guard)(int on);                   /* kernel/smp.c: one processor thread at a time */
/* Big blocks that were given back wait here for the next who needs one. The firmware of some PCs needs milliseconds, even half a second, to take memory back, and reading a file means one such
 * block each time: Firefox reads a thousand while it starts */
static Hdr *big[48]; static int nbig; static size_t big_sum; enum { BIGSUM = 48 << 20, BIGONE = 8 << 20 };
static void big_out(int i) { Hdr *h = big[i]; big_sum -= h->size; memmove(big + i, big + i + 1, (--nbig - i) * sizeof *big); page_free(h, h->size); }
static void *get(size_t n) {
    Hdr *h; int b = 5; size_t need = n + sizeof(Hdr);
    if (need > BIGMIN) {
        size_t step = 4096; int i, at = -1; while (step * 16 <= need && step < 1 << 20) step *= 2; need = (need + step - 1) & ~(step - 1);      /* in steps of a sixteenth to an eighth, so that others fit into it later */
        for (i = 0; i < nbig; i++) if (big[i]->size >= need && big[i]->size <= need + need / 2 && (at < 0 || big[i]->size < big[at]->size)) at = i;
        if (at >= 0) { h = big[at]; need = h->size; big_sum -= need; memmove(big + at, big + at + 1, (--nbig - at) * sizeof *big); }
        else while (!(h = page_alloc(need))) { if (!nbig) return 0; big_out(0); }
        h->size = need; heap_used += need;
        return h + 1;
    }
    while (((size_t)1 << b) < need) b++;
    if ((h = bins[b])) bins[b] = h->next;
    else {
        size_t s = (size_t)1 << b;
        if (chunk_left < s) { if (!(chunk = page_alloc(4 << 20))) { chunk_left = 0; return 0; } chunk_left = 4 << 20; }
        h = (Hdr *)chunk; chunk += s; chunk_left -= s;
    }
    h->size = (size_t)1 << b; heap_used += h->size;
    return h + 1;
}
static void give_back(void *p) {
    Hdr *h = (Hdr *)p - 1; int b = 5;
    if (!p) return;
    heap_used -= h->size;
    if (h->size > BIGMIN) {
#ifndef BOOTMGR
        if (h->size <= BIGONE) { while (nbig == 48 || (nbig && big_sum + h->size > BIGSUM)) big_out(0); big[nbig++] = h; big_sum += h->size; return; }
#endif
        page_free(h, h->size); return;
    }
    while (((u64)1 << b) < h->size) b++;
    h->next = bins[b]; bins[b] = h;
}
void *malloc(size_t n) { void *p; if (!heap_guard) return get(n); heap_guard(1); p = get(n); heap_guard(0); return p; }
void free(void *p) { if (!p) return; if (!heap_guard) { give_back(p); return; } heap_guard(1); give_back(p); heap_guard(0); }
void *realloc(void *p, size_t n) {
    void *q; size_t old;
    if (!p) return malloc(n);
    old = ((Hdr *)p - 1)->size - sizeof(Hdr);
    if (n <= old && n > old / 4) return p;
    if (!(q = malloc(n))) return 0;
    memcpy(q, p, n < old ? n : old); free(p);
    return q;
}
void *calloc(size_t n, size_t m) { void *p = malloc(n * m); if (p) memset(p, 0, n * m); return p; }

u32 crc32(u32 crc, const void *p, size_t n) {
    static u32 t[256]; const u8 *b = p; u32 i, j, c;
    if (!t[1]) for (i = 0; i < 256; i++) { for (c = i, j = 0; j < 8; j++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; }
    for (crc = ~crc; n; n--) crc = t[(crc ^ *b++) & 255] ^ (crc >> 8);
    return ~crc;
}
