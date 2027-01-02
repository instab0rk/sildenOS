/* NVIDIA's driver with a pretended RTX 50 card, as a program of this Linux: how far does the way of nvidia/card.c go, what is asked for that is not there, does everything come back?
 * The card's registers are memory without access: each access ends in SIGSEGV, the model below says or takes the value, and the instruction runs once more for itself (single step). */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <fcntl.h>
#include <elf.h>
#include <time.h>
#include <sys/mman.h>
#include <pthread.h>
#include "../../../src/kernel/nvapi.h"
typedef unsigned long long u64; typedef unsigned u32; typedef unsigned char u8;
#define R0 0xd8000000ull
#define R1 0xf800000000ull
#define R3 0xfc00000000ull
static u32 *shadow; static int verbose; static u64 nr, nw; static volatile u64 pend; static int pendw; static u64 t0; static u32 regs_[1 << 24];
u32 model_r(u32 o, u32 v); void model_w(u32 o, u32 v);
static u8 *fb; static u64 root[3], rshift[3]; u8 *back(u64 a); static u8 *bk, *bk2; static u64 pend2; static int pendw2;
static u64 now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
static u8 *win(u64 a) { u8 *b; if (!(a >= R1 && a < R1 + (16ull << 30)) && !(a >= R3 && a < R3 + (32 << 20))) return a >= R0 && a < R0 + (64 << 20) ? 0 : (u8 *)a; b = back(a); return b ? b + (a & 4095) : 0; }
static void segv(int s, siginfo_t *i, void *c) {
    ucontext_t *u = c; u64 a = (u64)i->si_addr, pg = a & ~4095ull; int w = u->uc_mcontext.gregs[REG_ERR] >> 1 & 1;
    { u8 *q = (u8 *)u->uc_mcontext.gregs[REG_RIP]; int rex = 0, k = 0; if ((q[0] & 0xf0) == 0x40) rex = q[k++]; if (q[k] == 0x0f && (q[k + 1] == 0x20 || q[k + 1] == 0x22 || q[k + 1] == 0x32 || q[k + 1] == 0x30 || q[k + 1] == 9)) { static const int g[16] = { REG_RAX, REG_RCX, REG_RDX, REG_RBX, REG_RSP, REG_RBP, REG_RSI, REG_RDI, REG_R8, REG_R9, REG_R10, REG_R11, REG_R12, REG_R13, REG_R14, REG_R15 }; int op = q[k + 1], m = q[k + 2]; printf("privileged %02x %02x ecx %x\n", op, m, (u32)u->uc_mcontext.gregs[REG_RCX]); if (op == 0x20) u->uc_mcontext.gregs[g[(m & 7) | (rex & 1) << 3]] = (m >> 3 & 7) == 4 ? 0x6f8 : 0x80010033, k++; if (op == 0x22) k++; if (op == 0x32) u->uc_mcontext.gregs[REG_RAX] = u->uc_mcontext.gregs[REG_RDX] = 0; u->uc_mcontext.gregs[REG_RIP] += k + 2; return; } }
    if (!(a >= R0 && a < R0 + (64 << 20)) && !(a >= R1 && a < R1 + (16ull << 30)) && !(a >= R3 && a < R3 + (32 << 20))) { printf("CRASH at %llx, address %llx\n", (u64)u->uc_mcontext.gregs[REG_RIP], a); { u64 *sp = (u64 *)u->uc_mcontext.gregs[REG_RSP]; int k, n = 0; for (k = 0; k < 400 && n < 25; k++) if (sp[k] > 0x10000000 && sp[k] < 0x11000000) printf(" %llx", sp[k]), n++; puts(""); } fflush(stdout); _exit(3); }
    { u8 *q = (u8 *)u->uc_mcontext.gregs[REG_RIP]; greg_t *g = u->uc_mcontext.gregs; if (a < R0 || a >= R0 + (64 << 20)) if (q[0] == 0xf3 && (q[1] == 0xaa || q[1] == 0xa4) && !pend) {      /* rep stosb, rep movsb in a window into its memory: up to the end of the page at once, not a signal for each byte */
        u64 d = g[REG_RDI], f = g[REG_RSI], n = g[REG_RCX], k = 4096 - (d & 4095); u8 *to, *from; if (n > k) n = k; if (q[1] == 0xa4 && n > (k = 4096 - (f & 4095))) n = k; to = win(d); from = win(f); if (to && (q[1] == 0xaa || from)) { if (q[1] == 0xaa) memset(to, (int)g[REG_RAX], n); else memmove(to, from, n), g[REG_RSI] += n; g[REG_RDI] += n; g[REG_RCX] -= n; return; } } }
    if (pend) { pend2 = pend; pendw2 = pendw; bk2 = bk; } mprotect((void *)pg, 4096, PROT_READ | PROT_WRITE); if (a >= R0 && a < R0 + (64 << 20)) { u32 o = (a - R0) & ~3u; if (!w) *(volatile u32 *)(R0 + o) = regs_[o / 4] = model_r(o, regs_[o / 4]), nr++; if (!w && verbose > 1) printf("%8llu r %06x = %08x\n", (now() - t0) / 1000, o, *(u32 *)(R0 + o)); }
    bk = back(a); if (bk) memcpy((void *)pg, bk, 4096); pend = a; pendw = w; u->uc_mcontext.gregs[REG_EFL] |= 0x100;
}
/* A signal for every access can take 40 ms (on sildenOS itself). So the driver's two functions for registers of 32 bits, where FASTR and FASTW say that they are, ask the model without one; everything else still goes the long way */
static u32 fast_r(void *g, u64 *m, u32 at) { u64 a = m[0] + at; u32 o = (a - R0) & ~3u; u8 *b; if (a < R0 || a >= R0 + (64 << 20)) return *(volatile u32 *)a; regs_[o / 4] = model_r(o, regs_[o / 4]); nr++; b = back(a); return b ? *(u32 *)(b + (a & 4095)) : regs_[o / 4]; }
static void fast_w(void *g, u64 *m, u32 at, u32 v) { u64 a = m[0] + at; u32 o = (a - R0) & ~3u; u8 *b; if (a < R0 || a >= R0 + (64 << 20)) { *(volatile u32 *)a = v; return; } if ((b = back(a))) *(u32 *)(b + (a & 4095)) = v; nw++; regs_[o / 4] = v; model_w(o, v); }
static void fast(const char *name, void *to) { char *e = getenv(name); u8 *p = e ? (u8 *)strtoull(e, 0, 16) : 0; if (!p) return; p[0] = 0x48; p[1] = 0xb8; memcpy(p + 2, &to, 8); p[10] = 0xff; p[11] = 0xe0; }      /* mov $to,%rax; jmp *%rax */
static void alrm(int s, siginfo_t *i, void *c) { ucontext_t *u = c; u64 *sp = (u64 *)u->uc_mcontext.gregs[REG_RSP]; int k, n = 0; printf("CRASH time over at %llx, state %d", (u64)u->uc_mcontext.gregs[REG_RIP], 0); for (k = 0; k < 400 && n < 25; k++) if (sp[k] > 0x10000000 && sp[k] < 0x11000000) printf(" %llx", sp[k]), n++; puts(""); fflush(stdout); _exit(5); }
static void trap(int s, siginfo_t *i, void *c) {
    ucontext_t *u = c; u64 a = pend; if (pend2) { if (pendw2 && bk2) memcpy(bk2, (void *)(pend2 & ~4095ull), 4096); mprotect((void *)(pend2 & ~4095ull), 4096, PROT_NONE); pend2 = 0; } if (a && pendw && bk) memcpy(bk, (void *)(a & ~4095ull), 4096); u->uc_mcontext.gregs[REG_EFL] &= ~0x100; if (!a) return; pend = 0;
    if (a >= R0 && a < R0 + (64 << 20)) { u32 o = (a - R0) & ~3u, v = *(volatile u32 *)(R0 + o); if (pendw) { nw++; if (verbose > 1) printf("%8llu w %06x = %08x\n", (now() - t0) / 1000, o, v); regs_[o / 4] = v; model_w(o, v); } } else if (verbose > 1) printf("window %llx %c %s\n", a, pendw ? 'w' : 'r', bk ? "" : "NOT MAPPED");
    mprotect((void *)(a & ~4095ull), 4096, PROT_NONE);
}
MS static void *a_mem(u64 n) { return malloc(n); } MS static void a_unmem(void *p) { free(p); } static u64 low = 0x100000000ull; static int npages;
MS static void *a_pages(u64 n) { void *p; n = (n + 4095) & ~4095ull; p = mmap((void *)low, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0); low += n + 4096; npages++; return p == MAP_FAILED ? 0 : p; } MS static void a_unpages(void *p, u64 n) { munmap(p, (n + 4095) & ~4095ull); npages--; }
MS static u64 a_ns(void) { return now(); } MS static void a_delay(u64 us) { usleep(us); } MS static void a_say(const char *s) { printf("%8llu  %s\n", (now() - t0) / 1000, s); fflush(stdout); } MS static void a_random(void *p, int n) { u8 *q = p; while (n--) *q++ = rand(); } MS static unsigned a_date(void) { return 1700000000; } MS static int a_thread(void) { return 1; } MS static int a_cores(void) { return 8; }
/* settings: a root port 00:01.0 and the card 01:00.0 */
static u8 pc[2][4096]; static u8 *dev(int bdf) { return bdf == 8 ? pc[0] : bdf == 0x100 ? pc[1] : 0; }
MS static int a_cfg(int w, int bdf, int r, int n, unsigned *v) { u8 *d = dev(bdf); if (w) { if (verbose) printf("cfg w %x %x = %x\n", bdf, r, *v); if (bdf != 0x100) return 0; memcpy(d + r, v, n); return 1; } *v = ~0u >> (32 - n * 8); if (d) *v = 0, memcpy(v, d + r, n); return 1; }
static u8 *map_; static u64 inmap; MS static int a_dma(u64 at, u64 n, int on) { u64 i; int ok = 1; for (i = 0; i < n; i++) { u8 *m = &map_[(at >> 12) + i & (1 << 24) - 1]; if (on > 0) { ++*m; inmap++; } else if (on == 0) { if (*m) --*m, inmap--; else ok = 0; } else if (*m) inmap -= *m, *m = 0, ok = 0; } return ok; }
int reach_(u64 at) { return map_[(at >> 12) & (1 << 24) - 1]; }
MS static int a_reach(u64 at, u64 n) { return 1; } static const char *fw[2]; MS static const void *a_file(int i, unsigned *n) { static void *p[2]; static unsigned l[2]; if (!p[i]) { FILE *f = fopen(fw[i], "rb"); if (!f) return 0; fseek(f, 0, 2); l[i] = ftell(f); rewind(f); p[i] = malloc(l[i]); fread(p[i], 1, l[i], f); fclose(f); } *n = l[i]; return p[i]; }
MS static u64 a_table(int i) { return 0; } static int stop_; MS static int a_asked(void) { return stop_; }
static const Api api = { API_VERSION, a_mem, a_unmem, a_pages, a_unpages, a_ns, a_delay, a_say, a_random, a_date, a_thread, a_cores, a_cfg, a_dma, a_reach, a_file, a_table, a_asked };
/* PROG: a program made for Linux asks (src/kernel/lxnv.c does this in sildenOS). Its memory is umem[], everything else is refused. Two files: 1 is /dev/nvidiactl, 2 is /dev/nvidia0 */
static Calls calls; static u8 umem[65536]; static int ncopy, nbad; static u64 wanted_ = 4096; static Seen *seen_;
static int call(int op, int file, unsigned cmd, void *d, unsigned n) {
    static u8 data[16384]; static Call q; memset(&q, 0, sizeof q); memset(data, 0, sizeof data); if (n) memcpy(data, d, n); q.op = op; q.file = 7ull << 32 | file; q.minor = file == 2 ? 0 : 255; q.pid = 4242; q.cmd = cmd; q.size = n; q.data = data; q.n = wanted_; while (__atomic_exchange_n(&calls.lock, 1, 5)); q.next = calls.first; calls.first = &q; __atomic_store_n(&calls.lock, 0, 5);
    for (;;) { int s = __atomic_load_n(&q.state, 5); if (s == C_DONE) break; if (s < C_GET) { usleep(20); continue; } if (s == C_FILE) { q.ok = q.at == 3 || q.at == 4; if (q.ok) q.own = (void *)(q.at - 2), q.n = q.at == 3 ? 255 : 0, q.at = 7ull << 32 | q.at - 2; }
        else if (q.at < (u64)umem || q.at + q.n > (u64)umem + sizeof umem) q.ok = 0, nbad++; else { if (s == C_GET) memcpy(q.own, (void *)q.at, q.n); else memcpy((void *)q.at, q.own, q.n); q.ok = 1; ncopy++; } __atomic_store_n(&q.state, C_WORK, 5); }
    if (n) memcpy(d, data, n); return q.ret; }
static void *prog(void *x) {
    u32 b[64]; int r, ok = 1; while (!calls.on && seen_->step != N_DONE) usleep(1000); if (!calls.on) return 0;
    memset(b, 0, sizeof b); strcpy((char *)(b + 2), NV_VERSION); r = call(C_IOCTL, 1, 210, b, 72); printf("program: version %d, known %u\n", r, b[1]); ok &= !r && b[1] == 1;
    memset(b, 0, sizeof b); r = call(C_IOCTL, 1, 200, b, 72); printf("program: card %d, there %d, bus %x\n", r, b[0] & 1, (b[2] & 255)); ok &= !r && b[0] & 1;
    b[0] = 3; r = call(C_IOCTL, 2, 201, b, 4); printf("program: the two files belong together %d\n", r); ok &= !r;
    memset(b, 0, 48); r = call(C_IOCTL, 1, 0x2b, b, 32); { u32 cl = b[2]; printf("program: client %d, status %x, %x\n", r, b[6], cl); ok &= !r && !b[6] && cl;
        { u32 z[14]; u64 p = (u64)umem; memset(z, 0, sizeof z); z[0] = cl; z[1] = cl; z[2] = 0x201; memset(umem, 0, 4096); memcpy(z + 4, &p, 8); z[6] = 128; r = call(C_IOCTL, 1, 0x2a, z, 32); printf("program: the cards' numbers %d, status %x, %x\n", r, z[7], *(u32 *)umem); ok &= !r && !z[7] && *(u32 *)umem && *(u32 *)umem != ~0u;      /* NV0000_CTRL_CMD_GPU_GET_ATTACHED_IDS */
          p = 0x12345000; memcpy(z + 4, &p, 8); z[7] = 0; r = call(C_IOCTL, 1, 0x2a, z, 32); printf("program: an address that is not its own %d, status %x\n", r, z[7]); ok &= z[7] != 0; }
        { u32 z[14]; memset(z, 0, sizeof z); z[0] = 0xc1d00001; z[1] = 0xc1d00001; z[2] = 0x201; { u64 p = (u64)umem; memcpy(z + 4, &p, 8); } z[6] = 128; r = call(C_IOCTL, 1, 0x2a, z, 32); printf("program: somebody else's client %d, status %x\n", r, z[7]); ok &= z[7] != 0; } }
    { static u64 big[2048]; Maps *m = (void *)big; memset(big, 0, sizeof big); r = call(C_MMAP, 2, 0, big, sizeof big); printf("program: mmap of what nobody allowed %d\n", r); ok &= r == -22; }
    { /* device, subdevice, the doorbell (class c661) and where it lies, as NVIDIA's Vulkan does */
      static u64 big[2048]; Maps *m = (void *)big; u32 cl, z[16]; u64 p = (u64)umem; memset(b, 0, 48); call(C_IOCTL, 1, 0x2b, b, 32); cl = b[2]; memset(umem, 0, 4096); memset(z, 0, 64); z[0] = z[1] = cl; z[2] = 0xbeef0003; z[3] = 0x80; memcpy(z + 4, &p, 8); r = call(C_IOCTL, 1, 0x2b, z, 32); printf("program: the card as a device %d, status %x\n", r, z[6] | z[7]);
      memset(umem, 0, 4096); memset(z, 0, 64); z[0] = cl; z[1] = 0xbeef0003; z[2] = 0xbeef0004; z[3] = 0x2080; memcpy(z + 4, &p, 8); r = call(C_IOCTL, 1, 0x2b, z, 32); printf("program: its part %d, status %x\n", r, z[6] | z[7]);
      memset(z, 0, 64); z[0] = cl; z[1] = 0xbeef0004; z[2] = 0xbeefc661; z[3] = 0xc661; r = call(C_IOCTL, 1, 0x2b, z, 32); printf("program: the doorbell %d, status %x\n", r, z[6] | z[7]);
      memset(z, 0, 64); z[0] = cl; z[1] = 0xbeef0004; z[2] = 0xbeefc661; z[6] = 0x10000; z[12] = 4; r = call(C_IOCTL, 1, 0x4e, z, 56); printf("program: may it be reached: %d, status %x\n", r, z[10]); memset(big, 0, sizeof big); wanted_ = 0x10000; r = call(C_MMAP, 2, 0, big, sizeof big); printf("program: mmap %d: %d pieces, %llx, %llx bytes, io %d wc %d ro %d\n", r, m->n, m->r[0].at, m->r[0].n, m->io, m->wc, m->ro); ok &= !r && m->n == 1 && m->io && m->r[0].n == 0x10000; wanted_ = 0x20000; r = call(C_MMAP, 2, 0, big, sizeof big); printf("program: more than that %d\n", r); ok &= r == -6; }
    r = call(C_IOCTL, 1, 0x99, b, 4); ok &= r != 0; if (strcmp(x, "leave")) call(C_CLOSE, 2, 0, 0, 0), call(C_CLOSE, 1, 0, 0, 0); usleep(20000); printf("program: %s, %d copies, %d refused, %u files given back\n", ok ? "ALL RIGHT" : "WRONG", ncopy, nbad, calls.back_w); fflush(stdout); return 0; }
int main(int c, char **v) {
    int f = open(v[1], O_RDONLY), i; Elf64_Ehdr h; Elf64_Phdr p[8]; const Drv *(MS *entry)(const Api *); const Drv *d; static Seen s; Card card = { 0x100, 0x2c0210de, 0x89cd1043, { R0, R1, 0, R3 }, { 64 << 20, 16ull << 30, 0, 32 << 20 }, 2, "" }; struct sigaction sa = { 0 }; static u8 alt[65536]; stack_t ss = { alt, 0, sizeof alt }; t0 = now(); fw[0] = v[2]; fw[1] = v[3]; if (c > 4) verbose = atoi(v[4]); if (c > 5) strcpy(card.play, v[5]);
    static Show show_; if (getenv("SHOW")) card.show = &show_; if (getenv("PROG")) { pthread_t t; card.calls = &calls; seen_ = &s; pthread_create(&t, 0, prog, getenv("PROG")); }
    pread(f, &h, sizeof h, 0); pread(f, p, h.e_phnum * sizeof *p, h.e_phoff); for (i = 0; i < h.e_phnum; i++) if (p[i].p_type == PT_LOAD) { u64 b = p[i].p_vaddr & ~4095ull, e = (p[i].p_vaddr + p[i].p_memsz + 4095) & ~4095ull; if (mmap((void *)b, e - b, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 1; pread(f, (void *)p[i].p_vaddr, p[i].p_filesz, p[i].p_offset); }
    fast("FASTR", fast_r); fast("FASTW", fast_w); map_ = calloc(1, 1 << 24); fb = mmap(0, 17ull << 30, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); mmap((void *)R0, 64 << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0); mmap((void *)R1, 16ull << 30, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0); mmap((void *)R3, 32 << 20, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0);
    { u32 *k = (u32 *)pc[1]; k[0] = 0x2c0210de; k[1] = 0x00100006; k[2] = 0x030000a1; k[3] = 0; k[4] = R0; k[5] = (u32)R1 | 12; k[6] = R1 >> 32; k[7] = (u32)R3 | 12; k[8] = R3 >> 32; k[11] = 0x89cd1043; k[13] = 0x40; k[16] = 0x00034801; k[18] = 0x00820005; *(u32 *)(pc[1] + 0x44) = 0; }
    { u32 *k = (u32 *)pc[0]; k[0] = 0x14db1022; k[1] = 0x00100007; k[2] = 0x06040000; k[3] = 0x010000; k[6] = 0x00010100; k[13] = 0x40; k[16] = 0x00420010; }
    sigaltstack(&ss, 0); sa.sa_flags = SA_SIGINFO | SA_NODEFER; sa.sa_sigaction = segv; sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGILL, &sa, 0); sa.sa_sigaction = trap; sigaction(SIGTRAP, &sa, 0);
    sa.sa_sigaction = alrm; sigaction(SIGALRM, &sa, 0); alarm(c > 6 ? atoi(v[6]) : 50); entry = (void *)h.e_entry; d = entry(&api); if (!d) { puts("version"); return 1; } i = d->look(&card, &s); if (card.show) printf("screens: ready %d, %d connectors, why: %s\n", show_.ready, show_.n, show_.why); printf("result %d (%s), step %d, clean %d, name %s, %d degrees, %d W of %d W, %u values, %d bytes left, %d pieces of pages left, %llu pages in the map, %d lacking, %llu reads, %llu writes\n", i, s.why, s.step, s.clean, s.name, s.temp, s.watt, s.most, s.count, s.left, npages, inmap, d->lacking(), nr, nw); return 0;
}
#include "card_model.c"
