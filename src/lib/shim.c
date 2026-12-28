/* Glue TinyCC expects from an operating system: stdio on files, executable memory, clock. */
#include "libc.h"
#include "../kernel/kernel.h"
#include <windows.h>

FILE _std[3];
static struct { char *b; size_t n, pos; } fds[32];

int snprintf_(char *b, size_t n, const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vsnprintf(b, n, f, ap); va_end(ap); return r; }
int vsnprintf_(char *b, size_t n, const char *f, va_list ap) { return vsnprintf(b, n, f, ap); }

int open(const char *path, int flags, ...) {
    int i;
    for (i = 3; i < 32 && fds[i].b; i++);
    if (i == 32 || (flags & 3)) return -1;
    if (!(fds[i].b = read_file(path, &fds[i].n))) { errno = ENOENT; return -1; }
    fds[i].pos = 0;
    return i;
}
int read(int fd, void *b, unsigned n) {
    if (fd < 3 || fd >= 32 || !fds[fd].b) return -1;
    if (n > fds[fd].n - fds[fd].pos) n = (unsigned)(fds[fd].n - fds[fd].pos);
    memcpy(b, fds[fd].b + fds[fd].pos, n); fds[fd].pos += n;
    return n;
}
long lseek(int fd, long off, int wh) {
    i64 p = off + (i64)(wh == SEEK_CUR ? fds[fd].pos : wh == SEEK_END ? fds[fd].n : 0);
    if (p < 0) return -1;
    if ((size_t)p > fds[fd].n) p = fds[fd].n;
    return (long)(fds[fd].pos = p);
}
int close(int fd) { if (fd < 3 || fd >= 32) return -1; free(fds[fd].b); fds[fd].b = 0; return 0; }
void close_all(void) { int i; for (i = 3; i < 32; i++) free(fds[i].b), fds[i].b = 0; }

FILE *fopen(const char *path, const char *mode) {
    FILE *f = calloc(1, sizeof *f);
    f->path = strdup(path); f->mode = *mode;
    if (*mode != 'w') {
        f->buf = read_file(path, &f->len); f->cap = f->len;
        if (!f->buf && *mode == 'r') { free(f->path); free(f); errno = ENOENT; return 0; }
        if (*mode == 'a') f->pos = f->len;
    }
    return f;
}
FILE *fdopen(int fd, const char *mode) { return 0; }
size_t fwrite(const void *p, size_t s, size_t n, FILE *f) {
    size_t k = s * n;
    if (f == stdout || f == stderr) { con_write(p, k); return n; }
    if (f->pos + k > f->cap) { f->cap = (f->pos + k) * 2 + 64; f->buf = realloc(f->buf, f->cap); }
    if (f->pos > f->len) memset(f->buf + f->len, 0, f->pos - f->len);
    memcpy(f->buf + f->pos, p, k); f->pos += k;
    if (f->pos > f->len) f->len = f->pos;
    return n;
}
size_t fread(void *p, size_t s, size_t n, FILE *f) {
    size_t k = s * n;
    if (f->pos + k > f->len) k = f->len > f->pos ? f->len - f->pos : 0;
    memcpy(p, f->buf + f->pos, k); f->pos += k;
    return s ? k / s : 0;
}
int fseek(FILE *f, long off, int wh) { f->pos = off + (wh == SEEK_CUR ? f->pos : wh == SEEK_END ? f->len : 0); return 0; }
long ftell(FILE *f) { return (long)f->pos; }
int fflush(FILE *f) { return 0; }
int feof(FILE *f) { return f->pos >= f->len; }
int ferror(FILE *f) { return 0; }
int fgetc(FILE *f) { return f->pos < f->len ? (u8)f->buf[f->pos++] : EOF; }
int ungetc(int c, FILE *f) { if (c != EOF && f->pos) f->pos--; return c; }
char *fgets(char *b, int n, FILE *f) { int i = 0, c; if (f == stdin) { char *l = read_line(""); if (!l) return 0; snprintf(b, n, "%s\n", l); return b; } while (i < n - 1 && (c = fgetc(f)) != EOF) { b[i++] = c; if (c == '\n') break; } if (!i) return 0; b[i] = 0; return b; }
char *getenv(const char *name) { return 0; }
#include "locale.h"
struct lconv *localeconv(void) { static struct lconv l = { "." }; return &l; }
int fclose(FILE *f) {
    int r = 0;
    if (f == stdout || f == stderr || f == stdin) return 0;
    if (f->mode != 'r') r = write_file(f->path, f->buf ? f->buf : "", f->len) ? 0 : EOF;
    free(f->buf); free(f->path); free(f);
    return r;
}
int fputc(int c, FILE *f) { char b = c; fwrite(&b, 1, 1, f); return c; }
int fputs(const char *s, FILE *f) { fwrite(s, 1, strlen(s), f); return 0; }
int putchar(int c) { return fputc(c, stdout); }
int puts(const char *s) { fputs(s, stdout); return fputc('\n', stdout); }
int vfprintf(FILE *o, const char *f, va_list ap) {
    char t[512], *b = t; int n; va_list a2;
    va_copy(a2, ap);
    n = vsnprintf(t, sizeof t, f, ap);
    if (n >= (int)sizeof t) { b = malloc(n + 1); vsnprintf(b, n + 1, f, a2); }
    fwrite(b, 1, n, o);
    if (b != t) free(b);
    return n;
}
int fprintf(FILE *o, const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vfprintf(o, f, ap); va_end(ap); return r; }
int printf(const char *f, ...) { va_list ap; int r; va_start(ap, f); r = vfprintf(stdout, f, ap); va_end(ap); return r; }
int unlink(const char *p) { return remove_path(p) ? 0 : -1; }
char *getcwd(char *b, int n) { strncpy(b, os()->cwd, n); return b; }
char *_fullpath(char *o, const char *p, size_t n) {
    char t[512]; abs_path(t, p);
    if (!o) return strdup(t);
    strncpy(o, t, n); return o;
}
time_t time(time_t *t) { if (t) *t = 0; return 0; }             /* fixed: rebuilds must be byte-identical */
struct tm *localtime(const time_t *t) { static struct tm z; z.tm_year = 126; z.tm_mday = 1; return &z; }

/* compiled programs live in executable pages */
void *VirtualAlloc(void *a, size_t n, int t, int p) { return code_alloc(n); }
int VirtualFree(void *p, size_t n, int t) { page_free(p, n); return 1; }
int VirtualProtect(void *p, size_t n, int m, DWORD *old) { return 1; }
long clock(void) { return (long)ticks_ms(); }
