/* 32-bit code in a 64-bit program, with segments of its own, as Wine's WoW64 does it: every thread has another base behind fs, goes into 32-bit code, reads through fs there, is interrupted by
 * signals and by the clock meanwhile, and comes back. It must say the same on Linux and on sildenOS.      gcc -O1 -static -pthread */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#include <asm/prctl.h>
#include <ucontext.h>
struct desc { unsigned n, base, lim, fl; };
static int area(int nr, struct desc *d) { int r; asm volatile("push %%rbx; mov %2,%%ebx; int $0x80; pop %%rbx" : "=a"(r) : "a"(nr), "r"((unsigned)(long)d) : "memory", "r8", "r9", "r10", "r11"); return r; }
static volatile int hits32, wrong; static __thread int mine = 5;
static void on(int s, siginfo_t *i, void *u) { ucontext_t *c = u; if ((c->uc_mcontext.gregs[REG_CSGSFS] & 0xFFFF) == 0x23) hits32++; }
/* fs is the thread's in 64-bit code: it is put back by its number, 0, and its base (arch_prctl), as Wine does without FSGSBASE */
static void *work(void *a) {
    int id = (int)(long)a, k; char *m = mmap(0, 1 << 16, 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0); struct desc *d = (void *)(m + 0x8000); unsigned base = (unsigned)(long)m + 0x9000, sel, *out = (void *)(m + 0xA000); unsigned long tls; int n, r;
    /* mov ecx, 20000000; loop: mov eax, fs:[4]; cmp eax, [out + 4]; jne bad; dec ecx; jnz loop; mov [out], eax; retf */
    unsigned char c[64] = { 0xB9, 0, 0, 0, 0, 0x64, 0xA1, 4, 0, 0, 0, 0x3B, 5 }; *(int *)(c + 1) = 20000000; *(unsigned *)(c + 13) = (unsigned)(long)(out + 1); { unsigned char e[] = { 0x75, 3, 0x49, 0x75, 0xEF, 0xA3 }; memcpy(c + 17, e, 6); *(unsigned *)(c + 23) = (unsigned)(long)out; c[27] = 0xCB; } memcpy(m, c, 64);
    memset(d, 0, sizeof *d); d->n = -1; d->base = base; d->lim = 0xFFF; d->fl = 1 | 64; r = area(243, d); sel = d->n << 3 | 3; out[1] = *(unsigned *)(long)(base + 4) = 0x1000 + id; { struct desc *q = d + 1; q->n = d->n; if (r || area(244, q) || q->base != base || q->lim != 0xFFF || !(q->fl & 1)) wrong++; }
    syscall(SYS_arch_prctl, ARCH_GET_FS, &tls);
    for (k = 0; k < 5; k++) { struct { unsigned ip, cs; } far = { (unsigned)(long)m, 0x23 }; char *st = m + 0xF000; out[0] = 0;
        { register void *f asm("r13") = &far, *n asm("r14") = st; register unsigned long g asm("r15") = sel, l asm("r12") = tls; asm volatile("push %%rbx; push %%rbp; mov %%rsp,%%rbx; mov %1,%%rsp; mov $0x2b,%%eax; mov %%ax,%%ds; mov %w2,%%fs; lcall *(%0); mov %%rbx,%%rsp; xor %%eax,%%eax; mov %%ax,%%fs; mov $158,%%eax; mov $0x1002,%%edi; mov %3,%%rsi; syscall; pop %%rbp; pop %%rbx" : "+r"(f), "+r"(n), "+r"(g), "+r"(l) : : "rax", "rcx", "rdi", "rsi", "rdx", "r8", "r9", "r10", "r11", "memory", "cc"); }
        if (out[0] != 0x1000 + id || mine != 5) wrong++; }
    return 0;
}
int main(void) {
    pthread_t t[4]; struct sigaction s = { 0 }; struct desc *d; int i, st; unsigned short cs, ss; s.sa_sigaction = on; s.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK; sigaction(SIGUSR1, &s, 0); asm("mov %%cs,%0; mov %%ss,%1" : "=r"(cs), "=r"(ss)); printf("cs %x ss %x\n", cs, ss);
    for (i = 0; i < 4; i++) pthread_create(&t[i], 0, work, (void *)(long)i); for (i = 0; i < 200; i++) { usleep(500); pthread_kill(t[i & 3], SIGUSR1); } for (i = 0; i < 4; i++) pthread_join(t[i], 0); printf("%d wrong, signals in 32-bit code: %s\n", wrong, hits32 ? "yes" : "no");
    if (!fork()) { work((void *)9L); _exit(wrong); } wait(&st); printf("after fork: %d\n", st);
    d = mmap(0, 4096, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0); d->n = 5; d->lim = 1; d->fl = 65; printf("an entry that is not ours: %d\n", area(243, d));
    /* a number that does not exist must be a fault of the program, not of the system */
    for (i = 0; i < 3; i++) { if (!fork()) { static const unsigned short bad[] = { 0x10, 0x80, 0x73 }; asm volatile("mov %0,%%gs" : : "r"(bad[i])); usleep(1000); _exit(0); } wait(&st); printf("%s ", WIFSIGNALED(st) ? "ended" : "goes on"); } printf("\nsegments done\n"); return 0;
}
