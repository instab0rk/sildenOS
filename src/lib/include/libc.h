/* sildenOS mini C library: only what the kernel, TinyCC and live programs need. */
#ifndef SILDEN_LIBC_H
#define SILDEN_LIBC_H
#include <stdarg.h>
#include <stddef.h>

typedef unsigned char u8;   typedef signed char i8;
typedef unsigned short u16; typedef short i16;
typedef unsigned int u32;   typedef int i32;
typedef unsigned long long u64; typedef long long i64;
#ifndef _STDINT_T
#define _STDINT_T
typedef i8 int8_t; typedef u8 uint8_t; typedef i16 int16_t; typedef u16 uint16_t;
typedef i32 int32_t; typedef u32 uint32_t; typedef i64 int64_t; typedef u64 uint64_t;
typedef i64 intptr_t; typedef u64 uintptr_t;
#endif
#ifndef UINT32_MAX
#define UINT8_MAX 255
#define UINT16_MAX 65535
#define UINT32_MAX 0xffffffffU
#define INT32_MAX 0x7fffffff
#define INT32_MIN (-INT32_MAX-1)
#define UINT64_MAX 0xffffffffffffffffULL
#define INT64_MAX 0x7fffffffffffffffLL
#define INT64_MIN (-INT64_MAX-1)
#define SIZE_MAX UINT64_MAX
#define INTPTR_MAX INT64_MAX
#define INTPTR_MIN INT64_MIN
#define UINTPTR_MAX UINT64_MAX
#define PTRDIFF_MAX INT64_MAX
#define UINT64_C(x) x##ULL
#define INT64_C(x) x##LL
#endif
#ifndef EOF
#define EOF (-1)
#endif
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

/* string.h */
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
void *memchr(const void *s, int c, size_t n);
size_t strlen(const char *s);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
char *strcat(char *d, const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
int stricmp(const char *a, const char *b);
int strnicmp(const char *a, const char *b, size_t n);
#define strcasecmp stricmp
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *a, const char *b);
size_t strspn(const char *s, const char *set); char *strpbrk(const char *s, const char *set);
char *strdup(const char *s);
char *strerror(int e);
char *strlwr(char *s);

/* ctype.h */
int isdigit(int c); int isalpha(int c); int isalnum(int c); int isspace(int c);
int isupper(int c); int islower(int c); int isxdigit(int c); int isprint(int c);
int toupper(int c); int tolower(int c); int iscntrl(int c); int isgraph(int c); int ispunct(int c);

/* stdlib.h */
void *malloc(size_t n);
void *calloc(size_t n, size_t m);
void *realloc(void *p, size_t n);
void free(void *p);
int atoi(const char *s);
int abs(int x);
long strtol(const char *s, char **e, int base);
unsigned long strtoul(const char *s, char **e, int base);
long long strtoll(const char *s, char **e, int base);
unsigned long long strtoull(const char *s, char **e, int base);
double strtod(const char *s, char **e);
void qsort(void *b, size_t n, size_t sz, int (*cmp)(const void *, const void *));
void exit(int code);
int rand(void);
void srand(unsigned s);
void *alloca(size_t n);
char *getenv(const char *name);

/* math.h (small, good enough for demos) */
double ldexp(double x, int e);
double fabs(double x); double floor(double x); double sqrt(double x); double fmin(double a, double b); double fmax(double a, double b);
double sin(double x); double cos(double x); double tan(double x);
double ceil(double x); double round(double x); double trunc(double x); double fmod(double x, double y); double modf(double x, double *ip);
double pow(double x, double y); double exp(double x); double log(double x); double log2(double x); double log10(double x); double cbrt(double x);
double atan(double x); double atan2(double y, double x); double asin(double x); double acos(double x); double frexp(double x, int *e);
#define isnan(x) ((x) != (x))
#define isinf(x) (!isnan(x) && isnan((x) - (x)))
#define NAN (0.0 / 0.0)
#define INFINITY (1e308 * 10)
#define HUGE_VAL INFINITY

/* setjmp.h */
typedef struct { u64 r[10]; } jmp_buf[1];
int setjmp(jmp_buf b);
void longjmp(jmp_buf b, int v);

/* stdio.h: a FILE is a memory buffer that is written out on fclose() */
typedef struct FILE { char *buf; size_t len, cap, pos; char *path; int mode; } FILE;
extern FILE _std[3];
#ifndef stdout
#define stdin  (&_std[0])
#define stdout (&_std[1])
#define stderr (&_std[2])
#endif
FILE *fopen(const char *path, const char *mode);
FILE *fdopen(int fd, const char *mode);
int fclose(FILE *f);
size_t fread(void *p, size_t s, size_t n, FILE *f);
size_t fwrite(const void *p, size_t s, size_t n, FILE *f);
int fseek(FILE *f, long off, int wh);
long ftell(FILE *f);
int fputc(int c, FILE *f);
int fputs(const char *s, FILE *f);
int fflush(FILE *f);
int fgetc(FILE *f); char *fgets(char *b, int n, FILE *f); int ungetc(int c, FILE *f); int feof(FILE *f); int ferror(FILE *f);
#define getc fgetc
int putchar(int c);
int puts(const char *s);
int printf(const char *f, ...);
int fprintf(FILE *o, const char *f, ...);
int vfprintf(FILE *o, const char *f, va_list ap);
int sprintf(char *b, const char *f, ...);
int vsprintf(char *b, const char *f, va_list ap);
int snprintf(char *b, size_t n, const char *f, ...);
int vsnprintf(char *b, size_t n, const char *f, va_list ap);
int unlink(const char *path);

/* fcntl.h / io.h */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 0x100
#define O_TRUNC 0x200
#define O_BINARY 0x8000
int open(const char *path, int flags, ...);
int read(int fd, void *b, unsigned n);
long lseek(int fd, long off, int wh);
int close(int fd);
extern int errno;
#define ENOENT 2
#define ERANGE 34

/* time.h */
typedef long long time_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
time_t time(time_t *t);
#define BUFSIZ 1024
#define CLOCKS_PER_SEC 1000
long clock(void);
struct tm *localtime(const time_t *t);
#endif
