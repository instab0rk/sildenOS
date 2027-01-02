/* The half of lx_host.c that speaks to the Linux it is tried on: a process with nothing in it but a "syscall" instruction for every space of a program, driven with ptrace. Whatever the program
 * asks for stops it (PTRACE_SYSEMU, nothing of it reaches this Linux), and so does every page that it has not got yet. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>
#include <pthread.h>
#include <poll.h>
#include <elf.h>
#include <cpuid.h>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ptrace.h>
#include <sys/prctl.h>
#include <sys/user.h>
#include <sys/uio.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "lx_host.h"
#define STUB 0x7FFFFFFFE000ULL                                               /* the last page a program may have. None does */
#define DIE(x) do { perror(x); fprintf(stderr, "%s:%d\n", __FILE__, __LINE__); exit(97); } while (0)
static int mem; static U64 base, size, used; enum { MEMFD = 200 };
U64 h_arena(U64 n) { mem = memfd_create("pages", 0); if (mem < 0 || ftruncate(mem, n) || dup2(mem, MEMFD) < 0) DIE("memory"); base = (U64)mmap((void *)0x1000000000, n, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, MEMFD, 0); if (base != 0x1000000000) DIE("memory"); size = n; return base; }
void *h_pages(U64 n) { void *p; n = (n + 4095) & ~4095ULL; if (used + n > size) return 0; p = (void *)(base + used); used += n; return p; }
/* ---- a program's space ---- */
struct Space { int pid; void *fpu; }; static __thread int id; static int xsize;
int h_id(void) { return id; }
static int stop(int pid) { int st; for (;;) { int r = waitpid(pid, &st, __WALL); if (r == pid) return st; if (r < 0 && errno == EINTR) syscall(SYS_tgkill, pid, pid, SIGUSR1); else if (r < 0) DIE("waitpid"); } }
static long inject(Space *s, long nr, long a, long b, long c, long d, long e, long f) {
    struct user_regs_struct r; int st; memset(&r, 0, sizeof r); r.rip = STUB; r.orig_rax = -1; r.rax = nr; r.rdi = a; r.rsi = b; r.rdx = c; r.r10 = d; r.r8 = e; r.r9 = f; r.cs = 0x33; r.ss = 0x2b; r.eflags = 0x202; r.rsp = 0;
    if (ptrace(PTRACE_SETREGS, s->pid, 0, &r)) DIE("setregs"); for (;;) { if (ptrace(PTRACE_CONT, s->pid, 0, 0)) DIE("cont"); st = stop(s->pid); if (!WIFSTOPPED(st)) { fprintf(stderr, "lx_host: a space is gone (%x)\n", st); exit(97); } if (WSTOPSIG(st) == SIGTRAP) break; if (WSTOPSIG(st) != SIGUSR1 && WSTOPSIG(st) != SIGSTOP) { siginfo_t i; ptrace(PTRACE_GETSIGINFO, s->pid, 0, &i); ptrace(PTRACE_GETREGS, s->pid, 0, &r); fprintf(stderr, "lx_host: signal %d at %llx, address %p in a call of ours\n", WSTOPSIG(st), r.rip, i.si_addr); exit(97); } }
    if (ptrace(PTRACE_GETREGS, s->pid, 0, &r)) DIE("getregs"); return r.rax;
}
Space *h_space(void) {
    Space *s = calloc(1, sizeof *s); int st, i; if (!xsize) { unsigned a, b, c, d; __cpuid_count(0xD, 0, a, b, c, d); xsize = c; }
    if (!(s->pid = fork())) { u_int8_t *p; prctl(PR_SET_PDEATHSIG, SIGKILL); for (i = 1; i < 65; i++) signal(i, SIG_DFL); { sigset_t z; sigemptyset(&z); sigprocmask(SIG_SETMASK, &z, 0); } p = mmap((void *)STUB, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); if (p != (void *)STUB) _exit(9); memcpy(p, "\x0f\x05\xcc\xcd\x80\xcc", 6);
        for (i = 0; i < 1100; i++) if (i != MEMFD) close(i); ptrace(PTRACE_TRACEME, 0, 0, 0); syscall(SYS_kill, getpid(), SIGSTOP); _exit(9); }
    if (s->pid < 0) DIE("fork"); while (waitpid(s->pid, &st, __WALL) < 0 && errno == EINTR); if (!WIFSTOPPED(st)) { fprintf(stderr, "lx_host: no space (%x)\n", st); exit(97); } ptrace(PTRACE_SETOPTIONS, s->pid, 0, PTRACE_O_EXITKILL | PTRACE_O_TRACESYSGOOD); if (inject(s, SYS_munmap, 0, STUB, 0, 0, 0, 0)) DIE("munmap"); inject(s, SYS_munmap, STUB + 4096, 0, 0, 0, 0, 0); return s;
}
void h_space_end(Space *s) { int st; kill(s->pid, SIGKILL); while (waitpid(s->pid, &st, __WALL) == s->pid && !WIFSIGNALED(st) && !WIFEXITED(st)); free(s); }
/* 0: Linux allows a process no more than 65530 pieces of memory, and ours lie scattered, so that nearly every page is one. sildenOS knows no such limit */
int h_map(Space *s, U64 a, U64 pa, U64 n, int prot) { long r = inject(s, SYS_mmap, a, n, prot, MAP_SHARED | MAP_FIXED, MEMFD, pa - base); if (r == -ENOMEM) return 0; if (r != (long)a) { errno = -r; fprintf(stderr, "map %llx %llx %llx\n", a, pa, n); DIE("map"); } return 1; }
void h_unmap(Space *s, U64 a, U64 n) { long r = inject(s, SYS_munmap, a, n, 0, 0, 0, 0); if (r) { errno = -r; DIE("unmap"); } }
/* the registers that sildenOS does not know (AVX-512) stay here, for every thread, found by where it keeps the others */
static struct Xs { void *k; unsigned char *b; } xs[8192]; static struct Xs *xs_of(void *k) { unsigned i = (unsigned)((U64)k >> 4) * 2654435761u >> 19; while (xs[i].k && xs[i].k != k) i = (i + 1) & 8191; if (!xs[i].k) { xs[i].k = k; if (posix_memalign((void **)&xs[i].b, 64, xsize)) DIE("xs"); memset(xs[i].b, 0, xsize); } return &xs[i]; }
void h_run(Space *s, HCx *c, void *fpu, U64 *fs, U64 *gs, HSeg *g, U64 *addr) {
    struct user_regs_struct r; struct Xs *x = xs_of(fpu); struct iovec v = { x->b, xsize }; int st, sg, i; siginfo_t si; static HSeg had; static Space *hs;
    { U64 hi = *(U64 *)(x->b + 512) & ~7ULL; memcpy(x->b, fpu, 832); *(U64 *)(x->b + 512) = (*(U64 *)(x->b + 512) & 7) | hi; memset(x->b + 520, 0, 56); if (ptrace(PTRACE_SETREGSET, s->pid, NT_X86_XSTATE, &v)) DIE("setfpu"); }
    if (g->on && (hs != s || memcmp(had.tls, g->tls, sizeof had.tls))) { for (i = 0; i < 3; i++) { U64 d = g->tls[i]; struct { unsigned n, base, lim, fl; } u = { 12 + i, (d >> 16 & 0xFFFFFF) | (d >> 56) << 24, (d & 0xFFFF) | (d >> 32 & 0xF0000), 0 }; u.fl = (d >> 54 & 1) | (d >> 42 & 3) << 1 | !(d >> 41 & 1) << 3 | (d >> 55 & 1) << 4 | !(d >> 47 & 1) << 5 | (d >> 52 & 1) << 6; if (!d) u.base = u.lim = 0, u.fl = 0x28; if (ptrace(PTRACE_SET_THREAD_AREA, s->pid, 12 + i, &u)) DIE("tls"); } had = *g; hs = s; }
    memset(&r, 0, sizeof r); r.orig_rax = -1; r.cs = c->cs; r.ss = c->ss; r.eflags = c->rflags; r.fs_base = *fs; r.gs_base = *gs; if (g->on) r.ds = g->ds, r.es = g->es, r.fs = g->fs, r.gs = g->gs;
#define R(a) r.a = c->a
    R(rax); R(rbx); R(rcx); R(rdx); R(rsi); R(rdi); R(rbp); R(r8); R(r9); R(r10); R(r11); R(r12); R(r13); R(r14); R(r15); R(rip); R(rsp);
#undef R
    if (ptrace(PTRACE_SETREGS, s->pid, 0, &r)) { fprintf(stderr, "lx_host: rip %llx rsp %llx fs %llx gs %llx cs %llx ss %llx %x %x\n", r.rip, r.rsp, r.fs_base, r.gs_base, r.cs, r.ss, g->fs, g->gs); DIE("setregs"); }
    if (ptrace(PTRACE_SYSEMU, s->pid, 0, 0)) DIE("sysemu"); st = stop(s->pid); if (!WIFSTOPPED(st)) { fprintf(stderr, "lx_host: a space ended by itself (%x)\n", st); exit(97); }
    sg = WSTOPSIG(st); if (ptrace(PTRACE_GETREGS, s->pid, 0, &r)) DIE("getregs"); v.iov_len = xsize; if (ptrace(PTRACE_GETREGSET, s->pid, NT_X86_XSTATE, &v)) DIE("getfpu"); memcpy(fpu, x->b, 832); { U64 *h = (U64 *)((char *)fpu + 512); h[0] &= 7; }
#define R(a) c->a = r.a
    R(rax); R(rbx); R(rcx); R(rdx); R(rsi); R(rdi); R(rbp); R(r8); R(r9); R(r10); R(r11); R(r12); R(r13); R(r14); R(r15); R(rip); R(rsp); R(cs); R(ss);
#undef R
    c->rflags = r.eflags; *fs = r.fs_base; *gs = r.gs_base; g->ds = r.ds; g->es = r.es; g->fs = r.fs; g->gs = r.gs; c->err = 0; *addr = 0;
    if (sg == (SIGTRAP | 0x80)) { unsigned char b[2]; long w = ptrace(PTRACE_PEEKTEXT, s->pid, r.rip - 2, 0); memcpy(b, &w, 2); c->rax = r.orig_rax; c->why = b[0] == 0xCD ? 128 : 256; return; }
    if (sg == SIGUSR1 || sg == SIGSTOP) { c->why = 0xF0; return; } if (ptrace(PTRACE_GETSIGINFO, s->pid, 0, &si)) DIE("siginfo");
    switch (sg) { case SIGSEGV: if (si.si_code == SEGV_MAPERR || si.si_code == SEGV_ACCERR || si.si_code == SEGV_PKUERR) c->why = 14, *addr = (U64)si.si_addr; else c->why = 13; break; case SIGBUS: c->why = 17; break; case SIGILL: c->why = 6; break; case SIGFPE: c->why = si.si_code == FPE_INTDIV || si.si_code == FPE_INTOVF ? 0 : 19; break; case SIGTRAP: c->why = si.si_code == TRAP_TRACE || si.si_code == TRAP_HWBKPT ? 1 : 3; break; default: fprintf(stderr, "lx_host: signal %d, %d\n", sg, si.si_code); c->why = 13; }
}
/* ---- threads, time ---- */
static void nothing(int s) { (void)s; } static timer_t tick; static struct { pthread_t t; int (*fn)(void *); void *x; int r, done, id; } ts[64]; static int nts; static volatile int bell;
void h_tick(int us) { struct sigevent e = { 0 }; struct itimerspec t = { { 0, us * 1000 }, { 0, us * 1000 } }; struct sigaction a = { 0 }; a.sa_handler = nothing; sigaction(SIGALRM, &a, 0); e.sigev_notify = SIGEV_THREAD_ID; e.sigev_signo = SIGALRM; e._sigev_un._tid = gettid(); if (timer_create(CLOCK_MONOTONIC, &e, &tick) || timer_settime(tick, 0, &t, 0)) DIE("timer"); }
static void *body(void *p) { int i = (int)(long)p; id = ts[i].id; ts[i].r = ts[i].fn(ts[i].x); __atomic_store_n(&ts[i].done, 1, __ATOMIC_SEQ_CST); return 0; }
int h_thread(int (*fn)(void *), void *x) { int i = nts++; if (i == 64) return -1; ts[i].fn = fn; ts[i].x = x; ts[i].id = i + 1; return pthread_create(&ts[i].t, 0, body, (void *)(long)i) ? -1 : i; } int h_done(int t) { return __atomic_load_n(&ts[t].done, __ATOMIC_SEQ_CST); } int h_join(int t) { pthread_join(ts[t].t, 0); return ts[t].r; }
void h_nap(int us) { struct timespec t = { us / 1000000, us % 1000000 * 1000L }; syscall(SYS_futex, &bell, FUTEX_WAIT, 0, &t, 0, 0); bell = 0; } void h_wake(void) { bell = 1; syscall(SYS_futex, &bell, FUTEX_WAKE, 9, 0, 0, 0); } void h_sleep(int us) { usleep(us); }
U64 h_tsc(void) { unsigned a, d; __asm__ volatile("lfence\n rdtsc" : "=a"(a), "=d"(d)); return (U64)d << 32 | a; } U64 h_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ULL + t.tv_nsec; } long long h_wall_ms(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
void h_random(void *p, int n) { while (n > 0) { int k = getrandom(p, n > 256 ? 256 : n, 0); if (k > 0) p = (char *)p + k, n -= k; } } void h_say(const char *s, int n) { (void)!write(2, s, n); } void h_out(const char *s, int n) { (void)!write(1, s, n); }
/* ---- files ---- */
/* sildenOS' disks do not tell VERSION.dll from version.dll, this Linux does: p gets the letters that the name has here, as far as there is such a one */
void h_case(char *p) { char *q = p, *e; if (!access(p, F_OK)) return; while (*q == '/') q++; for (; *q; q = e) { DIR *d; struct dirent *n; char was; e = strchr(q, '/'); if (!e) e = q + strlen(q); was = *e; *e = 0; if (access(p, F_OK)) { q[-1] = 0; d = opendir(*p ? p : "/"); q[-1] = '/'; while (d && (n = readdir(d))) if (!strcasecmp(n->d_name, q)) { memcpy(q, n->d_name, e - q); break; } if (d) closedir(d); if (access(p, F_OK)) { *e = was; return; } } *e = was; while (*e == '/') e++; } }
int h_create(const char *p) { return open(p, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0755); }
int h_open(const char *p, int w) { int f; struct stat s; if (!stat(p, &s) && S_ISDIR(s.st_mode)) return open(p, O_RDONLY | O_CLOEXEC); f = open(p, w ? O_RDWR | O_CREAT | O_CLOEXEC : O_RDONLY | O_CLOEXEC, 0755); return f; } void h_close(int f) { close(f); } long long h_io(int f, void *p, U64 n, U64 at, int w) { return w ? pwrite(f, p, n, at) : pread(f, p, n, at); }
int h_stat(int f, U64 *z, long long *m, int *d) { struct stat s; if (fstat(f, &s)) return 0; *z = s.st_size; *m = s.st_mtime; *d = S_ISDIR(s.st_mode); return 1; } int h_cut(int f, U64 z) { return !ftruncate(f, z); } int h_mkdir(const char *p) { return !mkdir(p, 0755) || errno == EEXIST; } int h_rename(const char *a, const char *b) { return !rename(a, b); }
int h_remove(const char *p) { struct stat s; if (lstat(p, &s)) return 0; return S_ISDIR(s.st_mode) ? !rmdir(p) : !unlink(p); }
int h_list(const char *p, void (*add)(void *, const char *, int, U64, long long), void *x) { DIR *d = opendir(p); struct dirent *e; struct stat s; if (!d) return 0; while ((e = readdir(d))) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && !fstatat(dirfd(d), e->d_name, &s, 0)) add(x, e->d_name, S_ISDIR(s.st_mode), s.st_size, s.st_mtime); closedir(d); return 1; }
/* ---- the internet. 10.0.2.2 is this PC, as in QEMU ---- */
static struct sockaddr_in where(unsigned ip, int port) { struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = ip == htonl(0x0A000202) ? htonl(0x7F000001) : ip; return a; }
int h_tcp(unsigned ip, int port) { struct sockaddr_in a = where(ip, port); int f = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); if (f < 0) return -1; if (connect(f, (void *)&a, sizeof a) && errno != EINPROGRESS) { close(f); return -1; } return f; }
int h_tcp_on(int f) { struct pollfd p = { f, POLLOUT }; int e = 0; socklen_t n = sizeof e; if (poll(&p, 1, 0) <= 0) return 0; getsockopt(f, SOL_SOCKET, SO_ERROR, &e, &n); return e ? -1 : 1; }
int h_send(int f, const void *p, int n) { int r = send(f, p, n, MSG_NOSIGNAL | MSG_DONTWAIT); return r < 0 ? errno == EAGAIN ? 0 : -1 : r; } int h_recv(int f, void *p, int n) { int r = recv(f, p, n, MSG_DONTWAIT); return r > 0 ? r : r == 0 ? -1 : errno == EAGAIN ? 0 : -1; } void h_fin(int f) { shutdown(f, SHUT_WR); }
int h_udp(void) { char l[200]; FILE *f = fopen("/etc/resolv.conf", "r"); struct sockaddr_in a = where(htonl(0x7F000001), 53); int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); if (f) { while (fgets(l, 200, f)) { char q[100]; if (sscanf(l, "nameserver %99s", q) == 1 && inet_pton(AF_INET, q, &a.sin_addr) == 1) break; } fclose(f); } return connect(s, (void *)&a, sizeof a) ? -1 : s; } int h_udp_send(int f, const void *p, int n) { return send(f, p, n, 0); }
/* 192.0.2.1, which exists nowhere, is this PC: for lx_calls.c */
int h_udp_any(void) { return socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0); } int h_udp_to(int f, unsigned ip, int port, const void *p, int n) { struct sockaddr_in a = where(ip == htonl(0xC0000201) ? htonl(0x7F000001) : ip, port); return sendto(f, p, n, 0, (void *)&a, sizeof a); }
int h_udp_from(int f, void *p, int n, unsigned *ip, int *port) { struct sockaddr_in a; socklen_t l = sizeof a; int r = recvfrom(f, p, n, 0, (void *)&a, &l); if (r > 0) *ip = a.sin_addr.s_addr == htonl(0x7F000001) ? htonl(0xC0000201) : a.sin_addr.s_addr, *port = ntohs(a.sin_port); return r; }
int h_line(char *o, int n) { static char b[4096]; static int k; struct pollfd p = { 0, POLLIN }; char *e; if (poll(&p, 1, 0) > 0) { int r = read(0, b + k, sizeof b - 1 - k); if (r > 0) k += r; } b[k] = 0; if (!(e = strchr(b, '\n'))) return 0; *e = 0; snprintf(o, n, "%s", b); k -= e + 1 - b; memmove(b, e + 1, k); return 1; }
void h_exit(int c) { fflush(0); _exit(c); } const char *h_env(const char *n) { return getenv(n); }
__attribute__((constructor)) static void first(int c, char **v, char **e) { (void)e; if (c && !getenv("GLIBC_TUNABLES")) { setenv("GLIBC_TUNABLES", "glibc.pthread.rseq=0", 1); execv("/proc/self/exe", v); } signal(SIGPIPE, SIG_IGN); }      /* without rseq: this Linux would look for its memory in the spaces */
