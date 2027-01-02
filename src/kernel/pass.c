/* A real PCI device for the Linux of vm.c: it drives the device itself, with its own driver. Nothing of this happens unless /system/linux/pass.cfg names a device:
 *     device=01:00.0 10de:2c02      where it is and what it must be, both have to match; one line for each function, at most 4, and all functions of a card together
 *     reset=flr                     how it is brought back to its first state before and after: flr (it does so itself), bus (the slot does), off (the way for an NVIDIA card, also without this line)
 *     steam=on                      the Linux of Steam gets it. Without this line only "linux test pci" does
 * Three things keep the device inside that Linux:
 *  - AMD's IOMMU translates each address that the device itself reads and writes, with a table that only holds that Linux's memory. All other devices go on as if there were none.
 *  - The IOMMU also has a table of the interrupts it may send: up to 64, vectors 0x80 to 0xBF, to cores that belong to that Linux.
 *  - Linux only sees a copy of its settings (configuration space): what could reach beyond the device is not passed on.
 * AMD I/O Virtualization Technology (IOMMU) Specification, 48882; PCI Express Base Specification. Disks, bridges, USB and whatever draws sildenOS's screen are refused. */
#include "../vendor/bearssl/inner.h"
#include "vm.h"
#include "pass.h"
#include <lai/host.h>
int xchg_(volatile int *p, int v), xadd_(volatile int *p, int v); void pause_(void); u64 rdtsc_(void); u64 tsc_ms(void); int pci_by_memory(void); void acpi_wait(void); void fb_range(int i, u64 *base, u64 *size); int fb_lead(void), fb_pci(int i);
enum { NDEV = 4, NIRQ = 64, VEC = 0x80 };
enum { MEM = 1, WIDE = 2, PREF = 4 };
typedef struct { u64 host, size, guest; int flags; } Bar;
typedef struct { u64 a; u32 d, ctl; } Msg;
typedef struct {
    int bdf, slot, multi; u32 id; int pcie, pm, msi, msix, msi64, msimask; Bar b[6]; u32 vbar[6]; u16 cmd;
    int msi_on; Msg m; u32 mmask; int nx, xbar; u32 xoff, xctl; Msg *x; int base; int lost;
} Pd;
static struct { int n, up; volatile int shut, quiet, done; int trip; Pd d[NDEV]; char reset[8]; int nirq; u32 cf8; } P; int pass_on;
volatile u32 pass_got[NIRQ / 32]; static u32 came;                            /* how many interrupts there were */
static volatile int clock_, plock;
static void lock(volatile int *l) { while (xchg_(l, 1)) while (*l) pause_(); }
static int try_(volatile int *l, int ms) { u64 e = rdtsc_() + tsc_ms() * ms; while (xchg_(l, 1)) while (*l) { if (rdtsc_() > e) return 0; pause_(); } return 1; }
static int hold(void) { while (xchg_(&plock, 1)) while (plock) { if (P.quiet) return 0; pause_(); } return 1; }      /* 0: whoever has it hangs, and all is over */
void vm_cut(const char *why); static int shy, kept, kept_[NDEV], nkept;                                /* kept: a device stays cut off until the PC is switched off. shy: the IOMMU did not answer: what the device could reach may never be used for something else */
/* fault=hang in pass.cfg, for tests/vm/pass.py: one core stops inside the device for 7 seconds, just when all is to end */
static void keep(void) { int i; kept = 1; for (i = nkept = 0; i < P.n; i++) kept_[nkept++] = P.d[i].bdf; }
int pass_has(int bdf) { int i; if (pass_on) for (i = 0; i < P.n; i++) if (P.d[i].bdf == bdf) return 1; for (i = 0; i < nkept; i++) if (kept_[i] == bdf) return 1; return 0; }      /* it was given away, or is cut off: nobody else may touch it */
static void trip(void) { u64 e; if (!P.trip || ++P.trip != 50) return; e = rdtsc_() + tsc_ms() * 7000; klog("pass: a test: a core hangs\n"); vm_cut("a test: a core hangs in the device"); while (rdtsc_() < e) pause_(); }
static void rest(int ms) { u64 e = rdtsc_() + tsc_ms() * ms; while (rdtsc_() < e) pause_(); }
#define BUS(b) ((b) >> 8), ((b) >> 3 & 31), ((b) & 7)
static u32 cr(int bdf, int o) { return laihost_pci_readd(0, BUS(bdf), (u16)o); }
static void cw(int bdf, int o, u32 v) { laihost_pci_writed(0, BUS(bdf), (u16)o, v); }
static void cw16(int bdf, int o, u32 v) { u32 x = cr(bdf, o & ~3); int s = (o & 2) * 8; cw(bdf, o & ~3, (x & ~(0xffffu << s)) | (v & 0xffff) << s); }      /* only where the other half does not mind */
static const char *name_(int bdf) { static char b[4][12]; static int k; char *o = b[k++ & 3]; snprintf(o, 12, "%02x:%02x.%x", BUS(bdf)); return o; }

/* ---- the IOMMU ---- */
static struct { volatile u8 *r; int flags, on; u64 (*dt)[4]; volatile u64 *cmd, *ev; u64 *pt;                /* pt: its second page stays empty, for a device that shall reach nothing */
    int npt, most; volatile u32 *ir; volatile u64 *seen; u64 count; u32 told; u64 ctl; int shown, nc; } I;      /* nc: how many of its counters count (count_on) */
enum { DT = 65536 * 32, R_DT = 0, R_CMD = 8, R_EV = 0x10, R_CTL = 0x18, R_EX = 0x30, R_CH = 0x2000, R_CT = 0x2008, R_EH = 0x2010, R_ET = 0x2018, R_ST = 0x2020 };
static u64 rr(int o) { return *(volatile u64 *)(I.r + o); } static void rw_(int o, u64 v) { *(volatile u64 *)(I.r + o) = v; }
/* the one that this device goes through, from the table IVRS. 1: found */
static int find(int bdf, u64 *base, int *flags, char *why, int wn) {
    u8 *t = laihost_scan("IVRS", 0), *e, *p; int hit = 0; if (!t) { snprintf(why, wn, "there is no IOMMU, or it is switched off in the firmware's setup (IOMMU, AMD CBS, NBIO)"); return 0; }
    e = t + *(u32 *)(t + 4);
    for (p = t + 48; p + 24 <= e && *(u16 *)(p + 2); p += *(u16 *)(p + 2)) {
        u8 *q, *pe = p + *(u16 *)(p + 2); int from = -1; if (pe > e) break;
        if (p[0] >= 0x20 && p[0] <= 0x22) { int a = *(u16 *)(p + 4), b = *(u16 *)(p + 6); if (p[0] == 0x20 || (p[0] == 0x21 && a == bdf) || (p[0] == 0x22 && bdf >= a && bdf <= b)) { snprintf(why, wn, "the firmware keeps memory for %s that it always needs", name_(bdf)); return 0; } continue; }
        if (p[0] != 0x10 && p[0] != 0x11 && p[0] != 0x40) continue; if (*(u16 *)(p + 16)) continue;
        for (q = p + (p[0] == 0x10 ? 24 : 40); q < pe;) { int ty = q[0], id = *(u16 *)(q + 1), n = ty < 0x40 ? 4 : ty < 0x80 ? 8 : ty == 0xF0 && q + 22 <= pe ? 22 + q[21] : 0; if (!n) break;
            if (ty == 1) hit = 1; else if ((ty == 2 || ty == 0x42 || ty == 0x46) && id == bdf) hit = 1; else if (ty == 3 || ty == 0x43 || ty == 0x47) from = id; else if (ty == 4 && from >= 0) { if (bdf >= from && bdf <= id) hit = 1; from = -1; } q += n; }
        if (hit) { *base = *(u64 *)(p + 8); *flags = p[1]; return 1; } }
    snprintf(why, wn, "no IOMMU says that it looks after %s", name_(bdf)); return 0;
}
static int order(u32 a, u32 b, u64 c) { u64 t = rr(R_CT) & 0x7FFF0; volatile u64 *q = I.cmd + t / 8; q[0] = (u64)b << 32 | a; q[1] = c; rw_(R_CT, (t + 16) & 0xFFF); return 1; }
static int settle(void) {                                                     /* until all orders so far are carried out */
    u64 e = rdtsc_() + tsc_ms() * 1000, n = ++I.count; order((u32)(u64)I.seen | 1, 1u << 28 | (u32)((u64)I.seen >> 32), n); while (*I.seen != n) { if (rdtsc_() > e) return 0; pause_(); } return 1; }
static int forget(void) { int i, r; for (i = 0; i < P.n; i++) order(P.d[i].bdf, 2u << 28, 0), order(P.d[i].bdf, 5u << 28, 0); order(0, 3u << 28 | 1, 0x7FFFFFFFFFFFF000ULL | 3); r = settle(); return r; }
/* pages for the tables: one for each 2 MB, one for each 1 GB, and a few at the top and at the borders. Test: tests/host/pass_pages.py */
static int pt_most(u64 mb) { return (int)(mb / 2 + mb / 1024 + 32); }
static u64 *pt_page(void) { return I.npt < I.most ? I.pt + 512 * I.npt++ : 0; }
int pass_dma(u64 g, u64 h) {                                                  /* 2 MB of Linux's memory: the device may use them. In pages of 4 KB: QEMU 10.2 takes an entry for 2 MB for one of 4 KB */
    u64 *t = I.pt; int l; for (l = 3; l > 0; l--) { u64 *e = &t[g >> (12 + 9 * l) & 511]; if (!*e) { u64 *n = pt_page(); if (!n) return 0; *e = (u64)n | (u64)l << 9 | 3ull << 61 | 1; } t = (u64 *)(*e & 0xFFFFFFFFFF000ULL); } for (l = 0; l < 512; l++) t[l] = (h + l * 4096ull) | 3ull << 61 | 1 | 1ull << 60; return 1;
}
static void iommu_free(void) { if (I.dt) page_free(I.dt, DT); if (I.pt) page_free(I.pt, (u64)I.most * 4096); if (I.cmd) page_free((void *)I.cmd, 4 * 4096); memset(&I, 0, sizeof I); }
static int iommu_room(u64 mb, char *why, int wn) {
    u64 b = 0, x; int i, f; for (i = 0; i < P.n; i++) { if (!find(P.d[i].bdf, &x, &f, why, wn)) return 0; if (i && x != b) { snprintf(why, wn, "the devices go through different IOMMUs"); return 0; } b = x; }
    if (!b || !mapped(b) || !mapped(b + 0x3FFF)) { snprintf(why, wn, "the IOMMU's registers cannot be reached (%llx)", (unsigned long long)b); return 0; } memset(&I, 0, sizeof I); I.r = (u8 *)b; I.flags = f; I.most = pt_most(mb);
    if (rr(R_CTL) & 1) { snprintf(why, wn, "the firmware uses the IOMMU itself (DMA protection in its setup)"); return 0; }
    if (!(I.dt = page_alloc(DT)) || !(I.pt = page_alloc((u64)I.most * 4096)) || !(I.cmd = page_alloc(4 * 4096))) { iommu_free(); snprintf(why, wn, "not enough memory"); return 0; }
    memset(I.dt, 0, DT); memset(I.pt, 0, (u64)I.most * 4096); memset((void *)I.cmd, 0, 4 * 4096); I.npt = 2; I.ev = I.cmd + 512; I.ir = (u32 *)(I.cmd + 1024); I.seen = I.cmd + 1536; return 1;
}
/* The IOMMU can count what a device asks for (AMD 48882, performance counters; the numbers are those of Linux, arch/x86/events/amd/iommu.c). So a start that is refused shows whether the card got anything from memory. Only for a driver of ours */
static const struct { int what; const char *name; } cn[] = { { 5, "translated" }, { 4, "broken off" }, { 1, "not translated" }, { 6, "found" }, { 7, "looked up" }, { 12, "table reads" } };
static int map_add(u64 a, u64 n);
static volatile u32 *cnt(int i, int r) { int per = (int)(rr(0x4000) >> 7 & 15); return (volatile u32 *)(I.r + ((0x40 | i / per) << 12 | (i % per) << 8 | r)); }
static void cput(int i, int r, u64 v) { volatile u32 *p = cnt(i, r); p[0] = (u32)v; p[1] = (u32)(v >> 32); }
static u64 cget(int i) { volatile u32 *p = cnt(i, 0); u64 h = p[1] & 0xffff; return h << 32 | p[0]; }
static void count_on(void) {
    u64 c; int i, n; I.nc = 0; if (pass_on != 2 || !(rr(R_EX) >> 9 & 1)) return; if (!mapped((u64)I.r + 0x4000) || !map_add((u64)I.r + 0x40000, 0x10000)) return; c = rr(0x4000); n = (int)(c >> 7 & 15) * (int)(c >> 12 & 63); if (n > 6) n = 6;
    for (i = 0; i < n; i++) { cput(i, 8, cn[i].what); cput(i, 0x20, (u64)0xffff << 32 | 1u << 31 | (u32)P.d[0].bdf); cput(i, 0x10, 0); cput(i, 0x18, 0); cput(i, 0, 0); } I.nc = n; }
static void counted(char *o, int n) { int i, a = 0; *o = 0; for (i = 0; i < I.nc && a < n - 40; i++) a += snprintf(o + a, n - a, "%s%s %llu", i ? ", " : "", cn[i].name, (unsigned long long)cget(i)); if (!I.nc) snprintf(o, n, "not counted"); }
static int iommu_go(char *why, int wn) {                                      /* devices without an entry here: as before */
    int i; I.ctl = rr(R_CTL);
    for (i = 0; i < P.n; i++) { u64 *d = I.dt[P.d[i].bdf]; d[1] = 1; d[2] = (u64)I.ir | 6 << 1 | 1 | 2ull << 60; d[3] = 0; d[0] = (u64)I.pt | 4 << 9 | 3ull << 61 | 3; } count_on();      /* 4 levels, number 1, 64 interrupts */
    if (i = P.d[0].bdf & ~255) { int e = i + 256; for (; i < e; i++) if (!I.dt[i][0] && (cr(i, 0) & 0xffff) == 0xffff) I.dt[i][1] = 1, I.dt[i][2] = 1, I.dt[i][0] = (u64)(I.pt + 512) | 4 << 9 | 3; }      /* the card might call itself by a number on its bus that nobody has: that reaches nothing */
    rw_(R_DT, (u64)I.dt | (DT / 4096 - 1)); rw_(R_CMD, (u64)I.cmd | 8ull << 56); rw_(R_EV, (u64)I.ev | 8ull << 56); rw_(R_CH, 0); rw_(R_CT, 0); rw_(R_EH, 0); rw_(R_ET, 0);
    { u64 c = (I.ctl & ~(u64)0xF0F) | (I.flags & 1) << 1 | (I.flags >> 1 & 1) << 8 | (I.flags >> 2 & 1) << 9 | (I.flags >> 3 & 1) << 11 | 1 << 10; rw_(R_CTL, c); rw_(R_CTL, c |= 1 << 2 | 1 << 12); rw_(R_CTL, c | 1); } I.on = 1;
    if (!forget()) { snprintf(why, wn, "the IOMMU does not answer (status %x)", (u32)rr(R_ST)); return 0; }
    klog("pass: IOMMU at %llx is on, %d pages of tables, it was %llx before, it can %llx\n", (unsigned long long)I.r, I.npt, (unsigned long long)I.ctl, (unsigned long long)rr(R_EX)); return 1;
}
static void iommu_off(void) { if (I.on) { u64 c = rr(R_CTL); settle(); rw_(R_CTL, c & ~(u64)1); rw_(R_CTL, I.ctl & ~(u64)1); I.on = 0; } iommu_free(); }
void pass_poll(void) {                                                        /* main core: what was refused */
    static const char *const w[] = { "0", "a wrong table entry", "an address outside", "broken tables", "broken tables", "a wrong order", "orders cannot be read", "a device does not answer", "a wrong request", "a wrong request" }; u64 h; if (!pass_on || !I.on) return;
    for (h = rr(R_EH) & 0x7FFF0; h != (rr(R_ET) & 0x7FFF0); h = (h + 16) & 0xFFF) { u64 a = I.ev[h / 8], b = I.ev[h / 8 + 1]; int ty = (int)(a >> 60); if (I.told++ < 20) klog("pass: refused: %s, %s, %llx (%llx)\n", name_((int)(a & 0xffff)), ty < 10 ? w[ty] : "?", (unsigned long long)b, (unsigned long long)a); }
    rw_(R_EH, h); if (rr(R_ST) & 1) { u64 c = rr(R_CTL); rw_(R_CTL, c & ~4ull); rw_(R_ST, 1); rw_(R_EH, 0); rw_(R_ET, 0); rw_(R_CTL, c); }      /* too many at once: it stopped writing them down */
}
u32 pass_refused(void) { return I.told; }

/* ---- interrupts: the device sends number n of our table, the IOMMU makes vector 0x80 + n on a core of Linux out of it, vm_dev (below) notes it, and pass_irqs() hands on what Linux had asked for ---- */
#define S1(n) " .byte 0x6a," #n "\n jmp vm_dev\n .align 8\n"
#define S4(a, b, c, d) S1(a) S1(b) S1(c) S1(d)
asm(".text\n.align 8\n.globl vm_devs\nvm_devs:\n" S4(0,1,2,3) S4(4,5,6,7) S4(8,9,10,11) S4(12,13,14,15) S4(16,17,18,19) S4(20,21,22,23) S4(24,25,26,27) S4(28,29,30,31) S4(32,33,34,35) S4(36,37,38,39) S4(40,41,42,43) S4(44,45,46,47) S4(48,49,50,51) S4(52,53,54,55) S4(56,57,58,59) S4(60,61,62,63)
".globl vm_dev\nvm_dev:\n push %rax\n push %rcx\n push %rdx\n mov 24(%rsp),%rcx\n lea pass_got(%rip),%rax\n .byte 0xf0,0x0f,0xab,0x08\n"              /* lock bts %ecx,(%rax) */
" mov $0x1b,%ecx\n rdmsr\n test $0x400,%eax\n jne 1f\n mov vm_lapic(%rip),%rax\n xor %ecx,%ecx\n mov %ecx,0xb0(%rax)\n jmp 2f\n1:\n mov $0x80b,%ecx\n xor %eax,%eax\n xor %edx,%edx\n wrmsr\n2:\n pop %rdx\n pop %rcx\n pop %rax\n add $8,%rsp\n iretq\n");
extern char vm_devs[];
u64 pass_vector(int v) { return pass_on == 1 && v >= VEC && v < VEC + NIRQ ? (u64)vm_devs + (v - VEC) * 8 : 0; }
static void route(int n, Msg *m) { u32 v = m->a ? 1 | vm_phys((int)(m->a >> 12 & 255), (int)(m->a >> 2 & 1)) << 8 | (VEC + n) << 16 : 0; int i; if (I.ir[n] == v || P.quiet) return; I.ir[n] = v; for (i = 0; i < P.n; i++) order(P.d[i].bdf, 5u << 28, 0); if (!settle()) klog("pass: the IOMMU does not answer\n"); }
void pass_irqs(void) {
    int w, i, k; for (w = 0; w < NIRQ / 32; w++) { u32 b; if (!pass_got[w]) continue; b = (u32)xchg_((volatile int *)&pass_got[w], 0);
        for (i = 0; i < 32; i++) if (b >> i & 1) { int n = w * 32 + i; xadd_((volatile int *)&came, 1); for (k = 0; k < P.n; k++) { Pd *d = &P.d[k]; if (n < d->base || n >= d->base + (d->nx ? d->nx : 1)) continue; if (d->msi_on) vm_msi(d->m.a, d->m.d); else if (d->nx && d->xctl >> 31) vm_msi(d->x[n - d->base].a, d->x[n - d->base].d); } } }
}
static volatile u32 *xt(Pd *d, int k) { return (volatile u32 *)(d->b[d->xbar].host + d->xoff + k * 16); }
static void xput(Pd *d, int k) { volatile u32 *t = xt(d, k); Msg *m = &d->x[k]; lock(&clock_); route(d->base + k, m); clock_ = 0; t[0] = 0xFEE00000; t[1] = 0; t[2] = d->base + k; t[3] = m->ctl & 1; }
static void msi_put(Pd *d) {
    int c = d->msi, o = d->msi64 ? 12 : 8; u32 x = cr(d->bdf, c); if (!d->msi_on) { cw(d->bdf, c, x & ~(1u << 16)); return; } lock(&clock_); route(d->base, &d->m); clock_ = 0;
    cw(d->bdf, c + 4, 0xFEE00000); if (d->msi64) cw(d->bdf, c + 8, 0); cw16(d->bdf, c + o, d->base); if (d->msimask) cw(d->bdf, c + o + 4, d->mmask); cw(d->bdf, c, (x & ~(7u << 20)) | 1 << 16); }

/* ---- back to the first state ---- */
static int cap(int bdf, int id) { int o, n; if (!(cr(bdf, 4) >> 20 & 1)) return 0; for (o = cr(bdf, 0x34) & 0xFC, n = 0; o >= 0x40 && n < 48; n++) { u32 x = cr(bdf, o); if ((x & 255) == (u32)id) return o; o = x >> 8 & 0xFC; } return 0; }
static int ext(int bdf, int id) { int o = 0x100, n; for (n = 0; o && n < 96; n++) { u32 x = cr(bdf, o); if (!x || x == 0xffffffff) return 0; if ((x & 0xffff) == (u32)id) return o; o = x >> 20 & 0xFFC; } return 0; }
static int back(Pd *d, int ms) { int t; rest(100); for (t = 0; t < ms; t += 20) { u32 x = cr(d->bdf, 0); if (x == d->id) return 1; rest(20); } return 0; }
static int bridge(int bus) { int b, s, f; for (b = 0; b < bus; b++) for (s = 0; s < 32; s++) for (f = 0; f < 8; f++) { int x = b << 8 | s << 3 | f; if ((cr(x, 0) & 0xffff) == 0xffff) { if (!f) break; continue; } if ((cr(x, 0xC) >> 16 & 127) == 1 && (int)(cr(x, 0x18) >> 8 & 255) == bus) return x; if (!f && !(cr(x, 0xC) >> 23 & 1)) break; } return -1; }
/* The bridges above the devices have to hand on what those ask of memory (Bus Master Enable, PCI Express Base Specification 7.5.1.1.3), or nothing of it arrives. The firmware only sees to that while a driver of its own has the
 * device, and takes it back when that driver goes (seen on a B650E EAGLE with an RTX 5080: 0003, and the card refused every start with 0x177). Linux does the same for all of them (pci_enable_bridge) */
static void way_up(void) { int i, b, n; u32 c; for (i = 0; i < P.n; i++) for (b = P.d[i].bdf, n = 0; b >> 8 && n < 8 && (b = bridge(b >> 8)) >= 0; n++) if (((c = cr(b, 4) & 0xffff) & 6) != 6) cw16(b, 4, c | 6), klog("pass: the bridge %s did not hand on what the card asks of memory (%04x), now it does (%04x)\n", name_(b), c, cr(b, 4) & 0xffff); }
static int first_state(Pd *d, int nd, char *why, int wn) {                    /* nd: that many, one after the other in P.d, for "bus"; otherwise 1 */
    int i, k, how = !strcmp(P.reset, "off") ? 0 : !strcmp(P.reset, "bus") ? 2 : 1, ok = 1; struct { u32 h[16], p[5]; int rb; u32 r[6]; } s[NDEV]; static const u8 po[5] = { 8, 0x10, 0x28, 0x30, 0x18 };
    if (how == 1 && !(d->pcie && cr(d->bdf, d->pcie + 4) >> 28 & 1)) { klog("pass: %s has no reset of its own\n", name_(d->bdf)); how = 0; } if (how == 2 && nd < P.n) return 1; if (!how) { for (i = 0; i < nd; i++) cw16(d[i].bdf, 4, 0x400); return 1; }
    for (i = 0; i < nd; i++) { int b = d[i].bdf; for (k = 0; k < 16; k++) s[i].h[k] = cr(b, k * 4); for (k = 0; k < 4; k++) s[i].p[k] = d[i].pcie ? cr(b, d[i].pcie + po[k]) & 0xffff : 0; if ((s[i].rb = ext(b, 0x15))) for (k = 0; k < 6; k++) s[i].r[k] = cr(b, s[i].rb + 8 + k * 8); cw16(b, 4, 0x400); }
    if (how == 1) { int t; for (t = 0; t < 100 && cr(d->bdf, d->pcie + 8) >> 21 & 1; t++) rest(1); cw(d->bdf, d->pcie + 8, (cr(d->bdf, d->pcie + 8) & 0xffff) | 0x8000); }
    else { int br = bridge(d->bdf >> 8); u32 x; if (br < 0) { snprintf(why, wn, "no slot was found for %s", name_(d->bdf)); return 0; } x = cr(br, 0x3C); cw(br, 0x3C, x | 1 << 22); rest(5); cw(br, 0x3C, x & ~(1u << 22)); }
    for (i = 0; i < nd; i++) { int b = d[i].bdf; if (!back(&d[i], 4000)) { d[i].lost = 1; ok = 0; klog("pass: %s does not come back after a reset. The PC has to be switched off and on\n", name_(b)); snprintf(why, wn, "%s does not come back after a reset; switch the PC off and on", name_(b)); continue; }
        if (s[i].rb) { int n = cr(b, s[i].rb + 8) >> 5 & 7; for (k = 0; k < n && k < 6; k++) cw(b, s[i].rb + 8 + k * 8, s[i].r[k]); }
        for (k = 15; k >= 3; k--) if (k != 10 && k != 11 && k != 13) cw(b, k * 4, s[i].h[k]); for (k = 0; k < 4; k++) if (d[i].pcie && (k < 2 || (cr(b, d[i].pcie) >> 16 & 15) > 1)) cw(b, d[i].pcie + po[k], s[i].p[k] & (k ? 0xffff : 0x7fff)); cw16(b, 4, 0x400); }
    if (ok) klog("pass: %s was reset (%s)\n", name_(d->bdf), how == 1 ? "flr" : "bus"); return ok;
}

/* For a driver of sildenOS (wifi.c): a card back to its first state without taking its power. how 1: the card's own reset (FLR), 2: the slot's, through the bridge above it, only when nothing else is on that bus.
 * Its settings are put back, but it may not put its line to sleep any more (ASPM). 1 done, 0 not possible here, -1 it did not come back */
int pci_first_state(int bdf, int how, void (*wait)(int ms)) {
    u32 h[16], id = cr(bdf, 0), x; u16 p[4]; static const u8 po[4] = { 8, 0x10, 0x28, 0x30 }; int k, t, br = bridge(bdf >> 8), pc = cap(bdf, 0x10), bc, v2; if ((id & 0xffff) == 0xffff || !pc) return 0;
    if (how == 1 ? !(cr(bdf, pc + 4) >> 28 & 1) : br < 0) return 0; if (how == 2) for (k = 0; k < 256; k++) if (((bdf & ~255) | k) != bdf && (!(k & 7) || cr((bdf & ~255) | (k & ~7), 0xC) >> 23 & 1) && (cr((bdf & ~255) | k, 0) & 0xffff) != 0xffff) return 0;
    for (k = 0; k < 16; k++) h[k] = cr(bdf, k * 4); v2 = (cr(bdf, pc) >> 16 & 15) > 1; for (k = 0; k < 4; k++) p[k] = k < 2 || v2 ? (u16)cr(bdf, pc + po[k]) : 0; p[1] &= ~3;
    cw16(bdf, pc + 0x10, p[1]); if (br >= 0 && (bc = cap(br, 0x10))) cw16(br, bc + 0x10, cr(br, bc + 0x10) & 0xfffc);
    cw16(bdf, 4, 0x400); for (t = 0; t < 100 && cr(bdf, pc + 8) >> 21 & 1; t += 5) wait(5);
    if (how == 1) cw(bdf, pc + 8, (cr(bdf, pc + 8) & 0xffff) | 0x8000); else { x = cr(br, 0x3C); cw(br, 0x3C, x | 1 << 22); wait(10); cw(br, 0x3C, x & ~(1u << 22)); }
    wait(120); for (t = 0; cr(bdf, 0) != id; t += 20) { if (t > 3000) return -1; wait(20); }
    for (k = 15; k >= 3; k--) if (k != 10 && k != 11 && k != 13) cw(bdf, k * 4, h[k]); for (k = 0; k < 4; k++) if (k < 2 || v2) cw16(bdf, pc + po[k], p[k] & (k ? 0xffff : 0x7fff)); cw16(bdf, 4, h[1] & 0xffff); wait(20); return 1;
}

/* ---- what Linux sees of its settings ---- */
static int bar_of(u64 a, Pd **pd) { int i, k; for (i = 0; i < P.n; i++) for (k = 0; k < 6; k++) { Bar *b = &P.d[i].b[k]; if (b->size && P.d[i].cmd & 2 && a >= b->guest && a - b->guest < b->size) { *pd = &P.d[i]; return k; } } return -1; }
static void bar_moved(Pd *d, int k) { Bar *b = &d->b[k]; u64 g = d->vbar[k] & ~15u; if (b->flags & WIDE) g |= (u64)d->vbar[k + 1] << 32; if (g == b->guest) return; vm_unmap(b->guest, b->size); b->guest = g; }
static u32 cfg_r(Pd *d, int o) {
    u32 x; int k; if (P.quiet) return 0xffffffff; if (o >= 0x10 && o < 0x28) return d->vbar[(o - 0x10) / 4]; if (o == 0x28 || o == 0x30 || o == 0x38 || o == 0x3C) return 0; x = cr(d->bdf, o);
    if (o == 4) return (x & 0xffff0000 & ~(1u << 19)) | d->cmd; if (o == 0xC) return (x & 0x007fff00) | (d->multi ? 1 << 23 : 0) | (x & 255);
    if (d->msi && o >= d->msi) { int w = d->msi64; k = o - d->msi; if (!k) return (x & ~(0x7Fu << 16)) | d->msi_on << 16; if (k == 4) return (u32)d->m.a; if (w && k == 8) return (u32)(d->m.a >> 32); if (k == (w ? 12 : 8)) return d->m.d; if (d->msimask && k == (w ? 16 : 12)) return d->mmask; }
    if (d->msix && o == d->msix) return (x & 0xffff) | (d->xctl & 0xC0000000) | (d->nx - 1) << 16;
    if (o >= 0x100) { int id = x & 0xffff; if (id == 0x15 || id == 0x10 || id == 0x0F || id == 0x13 || id == 0x1B || id == 0x0D) { int at = 0x100, n; for (n = 0; at && n < 96 && at != o; n++) at = cr(d->bdf, at) >> 20 & 0xFFC; if (at == o) return x & 0xffff0000; } }      /* sizes of windows, further functions, translations of its own: not offered */
    return x;
}
static void cfg_w(Pd *d, int o, u32 v, u32 mask) {
    int k; u32 x; if (P.quiet) return;
    if (o == 4) { if (mask & 0xffff) { u16 was = d->cmd; d->cmd = (u16)(((d->cmd & ~mask) | (v & mask)) & 0x546); if ((was ^ d->cmd) & 2) for (k = 0; k < 6; k++) if (d->b[k].size) vm_unmap(d->b[k].guest, d->b[k].size); cw16(d->bdf, 4, (d->cmd & 0x146) | 0x400); } return; }
    if (o >= 0x10 && o < 0x28) { k = (o - 0x10) / 4; x = (d->vbar[k] & ~mask) | (v & mask); if (d->b[k].size) { Bar *b = &d->b[k]; d->vbar[k] = (x & (u32)~(b->size - 1) & ~15u) | (b->flags & WIDE ? 4 : 0) | (b->flags & PREF ? 8 : 0); bar_moved(d, k); } else if (k && d->b[k - 1].flags & WIDE) d->vbar[k] = x & (u32)(~(d->b[k - 1].size - 1) >> 32), bar_moved(d, k - 1); return; }
    if (d->msi && o >= d->msi) { int w = d->msi64; k = o - d->msi; x = (cfg_r(d, o) & ~mask) | (v & mask); if (!k) { if (mask >> 16 & 1) d->msi_on = x >> 16 & 1, msi_put(d); return; } if (k == 4 || (w && k == 8) || k == (w ? 12 : 8) || (d->msimask && k == (w ? 16 : 12))) { if (k == 4) d->m.a = (d->m.a & ~0xffffffffULL) | x; else if (w && k == 8) d->m.a = (u32)d->m.a | (u64)x << 32; else if (k == (w ? 12 : 8)) d->m.d = x & 0xffff; else d->mmask = x; if (d->msi_on) msi_put(d); return; } }
    if (d->msix && o == d->msix) { if (mask >> 24) { d->xctl = v & mask & 0xC0000000; if (d->xctl >> 31) for (k = 0; k < d->nx; k++) xput(d, k); x = cr(d->bdf, o); cw(d->bdf, o, (x & 0x3FFFFFFF) | d->xctl); } return; }
    if (d->pm && o == d->pm + 4) { if (mask & 3) { x = cr(d->bdf, o); cw(d->bdf, o, (x & 0x7ffc) | (v & 3)); if (!(v & 3) && x & 3) rest(10); } return; }
    if (d->pcie && o == d->pcie + 8) { if (v & mask & 0x8000 && strcmp(P.reset, "off")) { char w[120]; d->msi_on = 0; d->xctl = 0; d->cmd = 0; for (k = 0; k < 6; k++) if (d->b[k].size) vm_unmap(d->b[k].guest, d->b[k].size); if (!strcmp(P.reset, "flr")) first_state(d, 1, w, sizeof w); } return; }
}                                                                             /* everything else stays as it is */
void pass_port(int p, int write, int size, u32 *x) {                          /* the way of 1992: address in CF8, value in CFC; bits 24 to 27 are AMD's addition for the settings above 255 */
    int bus, fn, o, i; Pd *d = 0; u32 mask = size == 4 ? 0xffffffff : (1u << size * 8) - 1, sh = (p & 3) * 8;
    if (p < 0xCFC) { if (p == 0xCF8 && size == 4) { if (write) P.cf8 = *x; else *x = P.cf8; } else if (!write) *x = mask; return; }
    bus = P.cf8 >> 16 & 255; fn = P.cf8 >> 8 & 255; o = (P.cf8 & 0xFC) | (P.cf8 >> 16 & 0xF00); if (!write) *x = mask; if (!(P.cf8 >> 31) || bus) return;
    if (!fn) { if (!write) { u32 v = o == 0 ? 0x53491234 : o == 8 ? 0x06000000 : 0; *x = v >> sh & mask; } return; }      /* a bridge, so that Linux believes in all of it */
    for (i = 0; i < P.n; i++) if (P.d[i].slot == fn) d = &P.d[i]; if (!d || !hold()) return; trip(); if (write) cfg_w(d, o, *x << sh, mask << sh); else *x = cfg_r(d, o) >> sh & mask; plock = 0;
}
/* Linux touched an address of the device. 0: none of ours. 1: *host is there, may be mapped (*large: 2 MB of it). 2: we have to look at it */
int pass_at(u64 a, u64 *host, int *large) {
    Pd *d; int k = bar_of(a, &d); Bar *b; u64 pg, big; if (k < 0) return (a >= PASS_LOW && a < 0xFE000000) || a >= PASS_HIGH ? 2 : 0; b = &d->b[k]; pg = (a - b->guest) & ~4095ULL;
    if (b->size < 4096 || (d->nx && k == d->xbar && pg + 4096 > d->xoff && pg < d->xoff + d->nx * 16)) return 2; big = (a & ~0x1FFFFFULL) - b->guest; *host = b->host + pg; *large = 0;
    if (!((b->guest ^ b->host) & 0x1FFFFF) && a - b->guest >= (a & 0x1FFFFF) && big + 0x200000 <= b->size && !(d->nx && k == d->xbar && big + 0x200000 > d->xoff && big < d->xoff + d->nx * 16)) *host = b->host + big, *large = 1; return 1;
}
void pass_mmio(u64 a, int write, int size, u64 *v) {
    Pd *d; int k; volatile u8 *h; u64 o; if (!hold()) { if (!write) *v = ~0ULL; return; } k = P.quiet ? -1 : bar_of(a, &d); if (k < 0) { if (!write) *v = ~0ULL; plock = 0; return; } o = a - d->b[k].guest; h = (volatile u8 *)d->b[k].host + o;
    if (d->nx && k == d->xbar && o >= d->xoff && o < d->xoff + d->nx * 16) { int n = (int)(o - d->xoff) / 16, w = (int)(o - d->xoff) & 15; Msg *m = &d->x[n]; u8 t[16]; memcpy(t, &m->a, 8); memcpy(t + 8, &m->d, 4); memcpy(t + 12, &m->ctl, 4);
        if (w + size <= 16) { if (!write) { *v = 0; memcpy(v, t + w, size); } else { memcpy(t + w, v, size); memcpy(&m->a, t, 8); memcpy(&m->d, t + 8, 4); memcpy(&m->ctl, t + 12, 4); if (d->xctl >> 31) xput(d, n); } } plock = 0; return; }
    if (write) switch (size) { case 1: *h = (u8)*v; break; case 2: *(volatile u16 *)h = (u16)*v; break; case 4: *(volatile u32 *)h = (u32)*v; break; default: *(volatile u64 *)h = *v; }
    else switch (size) { case 1: *v = *h; break; case 2: *v = *(volatile u16 *)h; break; case 4: *v = *(volatile u32 *)h; break; default: *v = *(volatile u64 *)h; } plock = 0;
}

/* ---- beginning and end ---- */
static int let_go(int bdf) {                                                  /* the firmware's driver */
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 n = 0, i; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) return 1;
    for (i = 0; i < n; i++) { struct { void *a[14]; EFI_STATUS (*Where)(void *, u64 *, u64 *, u64 *, u64 *); } *p = proto(h[i], g); u64 s, b, d, f; if (p && !EFI_ERR(p->Where(p, &s, &b, &d, &f)) && !s && (int)(b << 8 | d << 3 | f) == bdf) BS->DisconnectController(h[i], 0, 0); } BS->FreePool(h); return 1;
}
static int ours; static u32 on_it;                                            /* ours: for sildenOS's own driver; on_it: the firmware's screens that look() found in the windows of the card then */
static int look(Pd *d, char *why, int wn) {                                   /* what it is, and its windows */
    int b = d->bdf, k, i, cl; u32 x = cr(b, 0), c; if (x != d->id) { snprintf(why, wn, "at %s is %04x:%04x, not what pass.cfg says", name_(b), x & 0xffff, x >> 16); return 0; }
    cl = cr(b, 8) >> 24; if (cr(b, 0xC) >> 16 & 127 || (cl != 0 && cl != 2 && cl != 3 && cl != 4 && cl != 0xff)) { snprintf(why, wn, "%s is a disk, a bridge or something else (%02x) that sildenOS does not give away", name_(b), cl); return 0; }
    for (k = 0; k < 8; k++) { int o = (b & ~7) | k, in = 0; if (k && !(cr(b & ~7, 0xC) >> 23 & 1)) break; if ((cr(o, 0) & 0xffff) == 0xffff) continue; for (i = 0; i < P.n; i++) in |= P.d[i].bdf == o; if (!in) { snprintf(why, wn, "%s belongs to the same card: it has to be in pass.cfg too", name_(o)); return 0; } if (o != b) d->multi = 1; }
    d->pcie = cap(b, 0x10); d->pm = cap(b, 1); d->msi = cap(b, 5); d->msix = cap(b, 0x11); if (d->pm && cr(b, d->pm + 4) & 3) cw(b, d->pm + 4, cr(b, d->pm + 4) & 0x7ffc), rest(20);
    if (d->msi) x = cr(b, d->msi) >> 16, d->msi64 = x >> 7 & 1, d->msimask = x >> 8 & 1;
    c = cr(b, 4) & 0xffff; cw16(b, 4, c & ~7u);
    for (k = 0; k < 6; k++) { u32 lo = cr(b, 0x10 + k * 4), hi = 0, m; u64 s; Bar *r = &d->b[k]; cw(b, 0x10 + k * 4, 0xffffffff); m = cr(b, 0x10 + k * 4); cw(b, 0x10 + k * 4, lo); if (!m || lo & 1) continue; r->flags = MEM | (lo >> 1 & 3) / 2 * WIDE | (lo >> 3 & 1) * PREF; s = 0xffffffff00000000ULL | (m & ~15u);
        if (r->flags & WIDE) { hi = cr(b, 0x14 + k * 4); cw(b, 0x14 + k * 4, 0xffffffff); m = cr(b, 0x14 + k * 4); cw(b, 0x14 + k * 4, hi); s = (u64)m << 32 | (u32)s; } r->size = ~s + 1; r->host = (u64)hi << 32 | (lo & ~15u); if (!r->host) { cw16(b, 4, c); snprintf(why, wn, "the firmware gave %s no addresses", name_(b)); return 0; }
        for (i = 0; i < 4; i++) { u64 fb, fs; fb_range(i, &fb, &fs); if (fb && fb < r->host + r->size && fb + fs > r->host) { if (ours) { on_it |= 1u << i; continue; } cw16(b, 4, c); snprintf(why, wn, "%s draws the screen of sildenOS", name_(b)); return 0; } } if (r->flags & WIDE) k++; }
    cw16(b, 4, c);
    if (d->msix) { u32 t = cr(b, d->msix + 4); d->nx = (cr(b, d->msix) >> 16 & 0x7ff) + 1; d->xbar = t & 7; d->xoff = t & ~7u; if (d->xbar > 5 || !d->b[d->xbar].size) d->msix = d->nx = 0; }
    return 1;
}
static u64 place_(u64 *at, u64 size) { u64 a = (*at + size - 1) & ~(size - 1); *at = a + (size < 4096 ? 4096 : size); return a; }
static void config(void) {
    char *t = read_file("/system/linux/pass.cfg", 0), *s; P.n = 0; P.reset[0] = 0; if (!t) return; cfg_get(t, "reset", P.reset, sizeof P.reset); { char f[8] = ""; cfg_get(t, "fault", f, sizeof f); P.trip = !strcmp(f, "hang"); }
    for (s = t; (s = strstr(s, "device=")) && P.n < NDEV; s++) { u32 v[5]; int i; char *q = s + 7; if (s > t && s[-1] != '\n') continue; for (i = 0; i < 5; i++) { char *e; v[i] = (u32)strtol(q, &e, 16); if (e == q) break; q = e + 1; } if (i < 5 || v[0] > 255 || v[1] > 31 || v[2] > 7) continue; memset(&P.d[P.n], 0, sizeof(Pd)); P.d[P.n].bdf = v[0] << 8 | v[1] << 3 | v[2]; P.d[P.n++].id = v[4] << 16 | v[3]; if (!P.reset[0] && v[3] == 0x10de) strcpy(P.reset, "off"); }
    if (!P.reset[0]) strcpy(P.reset, "flr"); free(t);
}
int pass_vendor(int v) { char *t = read_file("/system/linux/pass.cfg", 0), *s = t; int r = 0; while (s && !r && (s = strstr(s, "device="))) { char *e; strtol(s + 7, &e, 16); s = strchr(s, ' '); r = s && strtol(s, &e, 16) == v; } free(t); return r; }      /* is one of this maker named in it? */
int pass_wanted(int steam) { char *t, v[8] = ""; int r; if (exists("/system/linux/pass.cfg") != 1) return 0; t = read_file("/system/linux/pass.cfg", 0); if (!t) return 0; cfg_get(t, "steam", v, sizeof v); r = strstr(t, "device=") && (!steam || !strcmp(v, "on")); free(t); return r; }
/* before Linux gets its memory: 1 when all of the devices may go to it */
int pass_ready(u64 mb, char *why, int wn) {
    if (pass_on == 2) { snprintf(why, wn, "sildenOS itself uses the card just now: gpu native screens off"); return 0; }
    int i, k, ns = 0; u64 low = PASS_LOW, low2 = 0xE0000000, high = PASS_HIGH; if (kept) { snprintf(why, wn, "a device was not given back properly. Switch the PC off, wait 30 seconds, and switch it on again"); return 0; } memset(&P, 0, sizeof P); config(); if (!P.n) { snprintf(why, wn, "/system/linux/pass.cfg names no device"); return 0; }
    acpi_wait(); if (!pci_by_memory()) { snprintf(why, wn, "this PC's PCI settings cannot be reached through memory"); return 0; }
    for (i = 0; i < P.n; i++) if (!look(&P.d[i], why, wn)) { P.n = 0; return 0; }
    for (i = 0; i < P.n; i++) { Pd *d = &P.d[i]; int left = NIRQ - P.nirq - (P.n - i - 1); for (k = 0; k < i && (P.d[k].bdf ^ d->bdf) >> 3; k++); d->slot = (k < i ? P.d[k].slot >> 3 : ++ns) << 3 | (d->bdf & 7); d->base = P.nirq; if (d->nx > 32) d->nx = 32; if (d->nx > left) d->nx = left; P.nirq += d->nx ? d->nx : 1; if (d->nx && !(d->x = calloc(d->nx, sizeof(Msg)))) return 0; for (k = 0; k < d->nx; k++) d->x[k].ctl = 1; if (d->nx && !mapped(d->b[d->xbar].host + d->xoff)) { snprintf(why, wn, "the interrupts of %s cannot be reached", name_(d->bdf)); return 0; }
        for (k = 0; k < 6; k++) { Bar *b = &d->b[k]; u64 t; if (!b->size) continue; if (b->flags & WIDE && b->flags & PREF) b->guest = place_(&high, b->size); else if ((t = low, place_(&t, b->size)) && t <= 0xD0000000) b->guest = place_(&low, b->size); else b->guest = place_(&low2, b->size); if (low2 > 0xFE000000) { snprintf(why, wn, "the windows of the devices are too large"); return 0; } d->vbar[k] = (u32)b->guest | (b->flags & WIDE ? 4 : 0) | (b->flags & PREF ? 8 : 0); if (b->flags & WIDE) d->vbar[k + 1] = (u32)(b->guest >> 32); } }
    if (!iommu_room(mb, why, wn)) return 0;
    for (i = 0; i < P.n; i++) let_go(P.d[i].bdf); if (!strcmp(P.reset, "bus")) { for (i = 1; i < P.n; i++) if ((P.d[i].bdf ^ P.d[0].bdf) >> 8) { snprintf(why, wn, "reset=bus needs all devices in one slot"); iommu_free(); return 0; } if (!first_state(P.d, P.n, why, wn)) { iommu_free(); return 0; } } else for (i = 0; i < P.n; i++) if (!first_state(&P.d[i], 1, why, wn)) { iommu_free(); return 0; }
    pass_got[0] = pass_got[1] = came = 0; shy = 0; pass_on = 1; return 1;
}
int pass_begin(char *why, int wn) { int i, k; if (!iommu_go(why, wn)) return 0; way_up(); P.up = 1; klog("pass: reset=%s\n", P.reset); for (i = 0; i < P.n; i++) { Pd *d = &P.d[i]; klog("pass: %s (%04x:%04x) goes to Linux as 00:%02x.%x, %d interrupts\n", name_(d->bdf), d->id & 0xffff, d->id >> 16, d->slot >> 3, d->slot & 7, d->nx ? d->nx : d->msi != 0); for (k = 0; k < 6; k++) if (d->b[k].size) klog("pass:   window %d: %llx, %llx bytes, for Linux %llx\n", k, (unsigned long long)d->b[k].host, (unsigned long long)d->b[k].size, (unsigned long long)d->b[k].guest); } return 1; }
/* from the first core that stops, before it can be interrupted by the device no more: it becomes silent. A core may hang inside the device and hold the lock: it is not waited for long. The others wait until all is done */
static void empty(void) { int i; for (i = 0; i < NIRQ; i++) I.ir[i] = 0; for (i = 0; i < P.n; i++) I.dt[P.d[i].bdf][0] = (u64)(I.pt + 512) | 4 << 9 | 3; }
void pass_quiet(void) {
    int i, a, b; if (!pass_on) return; if (xchg_(&P.shut, 1)) { u64 e = rdtsc_() + tsc_ms() * 3000; while (!P.done && rdtsc_() < e) pause_(); return; }
    P.quiet = 1; a = try_(&plock, 100); if (!a) klog("pass: a core hangs in the device: it is cut off all the same\n");
    for (i = 0; i < P.n; i++) { Pd *d = &P.d[i]; if (d->lost) continue; cw16(d->bdf, 4, 0x400); if (d->msi) cw(d->bdf, d->msi, cr(d->bdf, d->msi) & ~(1u << 16)); if (d->msix) cw(d->bdf, d->msix, cr(d->bdf, d->msix) & 0x7fffffff); }
    if (I.on) { b = try_(&clock_, 1200); empty(); if (!forget()) shy = 1; if (b) clock_ = 0; } P.done = 1; if (a) plock = 0; }
/* sildenOS has crashed: without waiting for anything */
void pass_cut(void) { int i; if (!pass_on || !P.up) return; P.shut = P.quiet = 1; for (i = 0; i < P.n; i++) if (!P.d[i].lost) cw16(P.d[i].bdf, 4, 0x400); if (I.on) { try_(&clock_, 5); empty(); for (i = 0; i < P.n; i++) order(P.d[i].bdf, 2u << 28, 0), order(P.d[i].bdf, 5u << 28, 0); order(0, 3u << 28 | 1, 0x7FFFFFFFFFFFF000ULL | 3); } P.done = 1; }
void pass_end(void) {                                                         /* main core, all cores are back, and before the memory is given away */
    int i; char w[120]; if (pass_on != 1) return; pass_quiet(); pass_poll(); if (P.up) { if (!strcmp(P.reset, "bus")) first_state(P.d, P.n, w, sizeof w); else for (i = 0; i < P.n; i++) if (!P.d[i].lost) first_state(&P.d[i], 1, w, sizeof w); klog("pass: the devices are back, %u accesses were refused, %u interrupts came\n", I.told, came); }
    if (P.up && (shy || (!strcmp(P.reset, "off") && gpu_dirty()))) keep(), klog("pass: the devices stay cut off until the PC is switched off\n"); else iommu_off();      /* nobody knows what the card still does: it keeps its empty table */
    for (i = 0; i < P.n; i++) free(P.d[i].x); memset(&P, 0, sizeof P); pass_on = 0;
}

/* ---- windows of a device, for a driver of ours (nv.c). The firmware's tables need not lead to all of a large one: what is missing is added, uncached, in pieces of 2 MB. Main core ---- */
u64 cr0_(void); void cr0_set(u64); u64 cr3_(void); u64 cr4_(void); u64 rdmsr_(u32 m); int page_walk(u64 a, u64 *e);
#define PTE_ADDR 0x000FFFFFFFFFF000ULL
static int map_add(u64 a, u64 n) {
    u64 from = a, e = a + n, c0; int ok = 1, l, i, k = 0; if (!n || e >> 47) return 0; for (a &= ~0x1FFFFFULL; a < e && ok; a += 0x200000) { u64 *t = (u64 *)(cr3_() & PTE_ADDR), *p = 0; int big = 0;
        for (l = cr4_() >> 12 & 1 ? 5 : 4; l > 1 && ok && !big; l--) { p = &t[a >> (12 + 9 * (l - 1)) & 511]; if (*p & 1) { big = *p >> 7 & 1; t = (u64 *)(*p & PTE_ADDR); continue; }
            if (l > 2) { u64 *q = page_alloc(4096); if (!q) { ok = 0; break; } memset(q, 0, 4096); c0 = cr0_(); cr0_set(c0 & ~((u64)1 << 16)); *p = (u64)q | 3; cr0_set(c0); t = q; } else { c0 = cr0_(); cr0_set(c0 & ~((u64)1 << 16)); *p = a | 0x9B; cr0_set(c0); big = 1; } k++; }
        if (ok && !big) for (i = 0; i < 512; i++) if (!(t[i] & 1) && a + i * 4096ull + 4096 > from && a + i * 4096ull < e) c0 = cr0_(), cr0_set(c0 & ~((u64)1 << 16)), t[i] = (a + i * 4096ull) | 0x1B, cr0_set(c0), k++; }
    if (k) klog("memory: %d places of the page tables were filled in for %llx\n", k, (unsigned long long)from); return ok;
}
/* how the processor treats an address: 0 uncached, 1 writes are collected, others: through its cache. From the page table (PAT) and the firmware's list of ranges (MTRR); AMD64 Manual 2, 7.8 */
static int mem_kind(u64 a) {
    u64 e[5], v; int l = page_walk(a, e), pat, m, i, n; if (!l) return 15; v = e[l - 1]; pat = (int)(rdmsr_(0x277) >> ((v >> 3 & 3) | (v >> (l == 1 ? 7 : 12) & 1) << 2) * 8 & 7); if (pat < 2) return pat;
    v = rdmsr_(0x2FF); if (!(v >> 11 & 1)) return 0; m = -1; n = (int)(rdmsr_(0xFE) & 255); for (i = 0; i < n; i++) { u64 b = rdmsr_(0x200 + i * 2), k = rdmsr_(0x201 + i * 2); if (k >> 11 & 1 && !((a ^ b) & k & PTE_ADDR)) { int t = (int)(b & 7); m = m < 0 || t < m ? t : m; } } if (m < 0) m = (int)(v & 7);
    return pat == 7 ? m == 1 : m < 2 ? m : pat; }
/* ---- a card for a driver inside sildenOS (nv.c), without a Linux. The same IOMMU, the same first state and the same end, but its table starts empty: it gets page after page as the driver asks for it, and loses it again.
 * The driver works on a core of its own, and a guard on another one may call pass_quiet() at any moment: from then on nothing of this does anything any more ---- */
/* The tables for our own driver: two pages (the entries, and how many times each was asked for) for every 2 MB that the card was ever shown. They are not given back before its end, and a game's memory can lie anywhere, so there is room for all memory of the PC, one 250th of it.
 * With room for 4 GB only, the card got nothing more after a while. Less when there is no such piece any more */
static int own_room(char *why, int wn) { u64 mb = sys.mem_total >> 19; if (mb < 8192) mb = 8192; for (;; mb /= 2) { if (iommu_room(mb, why, wn)) return 1; if (mb <= 8192) return 0; } }
static int owner(u64 a, u64 *from);
static u32 drawn(int card) { u32 r = 0; int i, by, in; u64 fb, fs, at; for (i = 0; i < 5; i++) { by = fb_pci(i); fb_range(i, &fb, &fs); if (!fb && by < 0) continue; in = fb ? owner(fb, &at) : -1; if ((by >= 0 && !((by ^ card) >> 3)) || (in >= 0 && !((in ^ card) >> 3))) r |= 1u << i; } return r; }      /* which of the firmware's screens are on it: the same two witnesses as in pass_check() */
/* a display device of this maker whose chip is one of these (the upper byte of its number)? For the start of the PC: only looks */
int pass_card(int vendor, int chip) { int b, s; acpi_wait(); if (!pci_by_memory()) return 0; for (b = 0; b < 256; b++) for (s = 0; s < 32; s++) { u32 id = cr(b << 8 | s << 3, 0); if ((int)(id & 0xffff) == vendor && (int)(id >> 24) == chip && cr(b << 8 | s << 3, 8) >> 24 == 3) return 1; } return 0; }
int screens_leave(u32 which);
/* what the card and the slot above it say about the connection: orders, state, errors since the PC was switched on (PCI Express, capability 10h and Advanced Error Reporting) */
static void link_note(const char *when) {
    int b[2], i; b[0] = P.d[0].bdf; b[1] = bridge(b[0] >> 8); for (i = 0; i < 2; i++) { int p, a; if (b[i] < 0 || !(p = cap(b[i], 0x10))) continue; a = ext(b[i], 1);
        klog("pass: %s, %s: orders %04x, device %08x, link %08x, second %08x, errors %08x, mended %08x\n", when, name_(b[i]), cr(b[i], 4) & 0xffff, cr(b[i], p + 8), cr(b[i], p + 0x10), cr(b[i], p + 0x28), a ? cr(b[i], a + 4) : 0, a ? cr(b[i], a + 0x10) : 0); } }
int pass_own(char *why, int wn) {
    int i, k; if (pass_on || P.up) { snprintf(why, wn, "the card is in use"); return 0; } if (kept) { snprintf(why, wn, "a device was not given back properly. Switch the PC off, wait 30 seconds, and switch it on again"); return 0; }
    memset(&P, 0, sizeof P); config(); if (!P.n) { snprintf(why, wn, "/system/linux/pass.cfg names no device"); return 0; } acpi_wait(); if (!pci_by_memory()) { snprintf(why, wn, "this PC's PCI settings cannot be reached through memory"); P.n = 0; return 0; }
    ours = 1; on_it = 0; for (i = 0; i < P.n; i++) if (!look(&P.d[i], why, wn)) { ours = 0; P.n = 0; return 0; } ours = 0; if (P.d[0].bdf & 7) { snprintf(why, wn, "the first device in pass.cfg has to be the card itself (.0)"); P.n = 0; return 0; }
    for (k = 0; k < 6; k++) { Bar *b = &P.d[0].b[k]; int kind; if (!b->size) continue; if (!map_add(b->host, b->size)) { snprintf(why, wn, "window %d of the card cannot be reached", k); P.n = 0; return 0; } kind = mem_kind(b->host) | mem_kind(b->host + b->size - 1) << 4;      /* 0: every access goes to the card, 1: writes may be collected */
        if (k ? kind & ~0x11 : kind) { snprintf(why, wn, "the processor would keep window %d of the card in its cache (%x)", k, kind); P.n = 0; return 0; } }
    if (!own_room(why, wn)) { P.n = 0; return 0; } { u32 d = drawn(P.d[0].bdf) | on_it; link_note("while the firmware has the card"); if (d && !screens_leave(d)) { strcpy(why, "the firmware's screen on the card cannot be given up"); goto bad; } } for (i = 0; i < P.n; i++) let_go(P.d[i].bdf); for (i = 0; i < P.n; i++) if (!first_state(&P.d[i], 1, why, wn)) goto bad; pass_on = 2; shy = 0; if (!iommu_go(why, wn)) { iommu_off(); pass_on = 0; goto bad; }
    way_up(); link_note("before the driver"); P.up = 1; klog("pass: %s (%04x:%04x) belongs to sildenOS's own driver, reset=%s. It reaches no memory yet\n", name_(P.d[0].bdf), P.d[0].id & 0xffff, P.d[0].id >> 16, P.reset); return 1;
bad: iommu_free(); memset(&P, 0, sizeof P); return 0;
}
void pass_own_card(int *bdf, u32 *id, u32 *sub, u64 *at, u64 *size) { Pd *d = &P.d[0]; int k; *bdf = d->bdf; *id = d->id; *sub = cr(d->bdf, 0x2C); for (k = 0; k < 6; k++) at[k] = d->b[k].host, size[k] = d->b[k].size; cw16(d->bdf, 4, 0x406); }      /* from here on it answers, and may ask for memory. Never INTx */
static u64 *leaf(u64 a, int make) {                                           /* the entry of one page; 512 further is how many times it was asked for */
    u64 *t = I.pt; int l; for (l = 3; l > 0; l--) { u64 *e = &t[a >> (12 + 9 * l) & 511]; if (!*e) { u64 *n; if (!make || I.npt + 2 > I.most) return 0; n = pt_page(); if (l == 1) pt_page(); *e = (u64)n | (u64)l << 9 | 3ull << 61 | 1; } t = (u64 *)(*e & 0xFFFFFFFFFF000ULL); } return &t[a >> 12 & 511]; }
void pass_sum(const void *p, u64 n, char *o) { br_sha256_context c; u8 h[32]; int k; br_sha256_init(&c); br_sha256_update(&c, p, n); br_sha256_out(&c, h); for (k = 0; k < 8; k++) sprintf(o + k * 2, "%02x", h[k]); }
/* n pages from there: on 1 the card may read them, 2 write, 3 both; 0 this one time not any more; -1 not at all any more. 1: it is so, and the IOMMU has said that it knows. For -1 also: nobody still had them */
int pass_own_dma(u64 at, u64 n, int on) {
    u64 i, *p; int ok = 1, any = 0, was = 0; if (!P.up || at & 4095 || n > 1 << 24 || (at + n * 4096) >> 47) return 0; if (!try_(&clock_, 1500)) { if (on <= 0) shy = 1; return 0; } if (P.quiet) { clock_ = 0; return on <= 0; }
    for (i = 0; i < n; i++) { if (!(p = leaf(at + i * 4096, on > 0))) { if (on <= 0) continue; ok = 0; break; } if (on > 0) p[512]++, *p |= (at + i * 4096) | (u64)(on & 3) << 61 | 1ull << 60 | 1, any = 1; else if (p[512]) { was++; if (on) ok = 0; p[512] = on ? 0 : p[512] - 1; if (!p[512]) *p = 0, any = 1; } }
    if (!ok && on > 0) while (i--) if ((p = leaf(at + i * 4096, 0)) && !--p[512]) *p = 0;
    if (any) { order(0, 3u << 28 | 1, 0x7FFFFFFFFFFFF000ULL | 3); if (!settle()) shy = 1, ok = 0; } i = (on > 0 ? n : was) > 3 && I.shown < 60; if (i) I.shown++; clock_ = 0;
    if (i) { char t[200], h[20] = ""; counted(t, sizeof t); if (on <= 0 && n <= 1024) pass_sum((void *)at, n * 4096, h);
        klog("pass: %s %llx, %d pages, kind %d%s%s; accesses so far: %s\n", on > 0 ? "the card may reach" : "taken back from the card:", (unsigned long long)at, (int)n, mem_kind(at), *h ? ", sum " : "", h, t); } return ok;      /* a start that was refused: could the card read its program at all? (gspFmcSysmemOffset in the log) */
}
int pass_own_shy(void) { return shy; }
/* the driver's look at the settings of PCI devices. It may read all, but write only to its own card, and nothing there that moves its windows, sends interrupts, lets it translate addresses itself or resets it */
int pass_own_cfg(int write, int bdf, int o, int n, u32 *v) {
    static int told; int i, c = 0, id = 0, r = o & ~3, sh = (o & 3) * 8; Pd *d = 0; u32 m = (n == 4 ? 0xffffffff : (1u << n * 8) - 1) << sh, x, y; if (!P.up || o < 0 || o + n > 4096 || (o & 3) + n > 4 || bdf >> 16) return 0; for (i = 0; i < P.n; i++) if (P.d[i].bdf == bdf) d = &P.d[i];
    if (!write) { *v = d && P.quiet ? m >> sh : (cr(bdf, r) & m) >> sh; return 1; } if (!d || !hold()) goto no; if (P.quiet) goto shut; x = cr(bdf, r); y = (x & ~m) | (*v << sh & m);
    if (r == 4) { cw16(bdf, 4, (y & 0x146) | 0x400); plock = 0; return 1; } if (r == 0x30 && !(y & 1)) { plock = 0; return 1; }      /* its ROM is off already */
    if (r < 0x100) { int k = cr(bdf, 0x34) & 0xFC, q; for (q = 0; k >= 0x40 && q < 48; q++) { u32 h = cr(bdf, k); if (k <= r && k > c) c = k, id = h & 255; k = h >> 8 & 0xFC; } if (r != 0xC && !c) goto shut; }
    else { int k = 0x100, q; for (q = 0; k && q < 96; q++) { u32 h = cr(bdf, k); if (!h || h == 0xffffffff) break; if (k <= r && k > c) c = k, id = h & 0xffff; k = h >> 20 & 0xFFC; } if (!c || id == 0x0D || id == 0x0F || id == 0x10 || id == 0x13 || id == 0x15 || id == 0x1B) goto shut; id = 0; }
    if (id == 5 && r == c) y &= ~(1u << 16); if (id == 0x11 && r == c) y &= 0x3fffffff; if (id == 0x10) { if (r == c + 8 && y & 0x8000) goto shut; if (!(m >> 16)) y &= 0xffff; }      /* above are marks that go away when a 1 is written */
    cw(bdf, r, y); plock = 0; return 1;
shut: plock = 0; no: if (told++ < 20) klog("pass: the driver may not write %x to %03x of %s\n", *v, o, name_(bdf)); return 0;
}
/* main core, the driver's core has ended or was stopped. good: the driver has let go of the card. Otherwise it stays behind its empty table until the PC is switched off */
void pass_own_end(int good) {
    int i; char w[200]; if (!pass_on) return; counted(w, sizeof w); klog("pass: accesses of the card in all: %s\n", w); link_note("after the driver"); pass_quiet(); pass_poll(); if (shy) good = 0; if (good) for (i = 0; i < P.n; i++) if (!P.d[i].lost) first_state(&P.d[i], 1, w, sizeof w);
    klog("pass: %s, %u accesses were refused\n", good ? "the card is back" : "the card stays cut off until the PC is switched off", I.told); if (good) iommu_off(); else keep(); memset(&P, 0, sizeof P); pass_on = 0;
}

/* ---- "gpu check" (gpu.c): is this PC ready for it? Only reads; nothing is written to any device, not even to find out how large its windows are. The number of obstacles, and the lines for pass.cfg ---- */
/* Does the bridge above that bus hand this address down (PCI-to-PCI Bridge 1.2, 3.2.5)? */
static int handed(int bus, u64 a) {
    int b, s, f; for (b = 0; b < bus; b++) for (s = 0; s < 32; s++) for (f = 0; f < 8; f++) { int x = b << 8 | s << 3 | f; u32 m, p; u64 lo, hi; if ((cr(x, 0) & 0xffff) == 0xffff) { if (!f) break; continue; }
        if ((cr(x, 0xC) >> 16 & 127) == 1 && (int)(cr(x, 0x18) >> 8 & 255) == bus) { m = cr(x, 0x20); p = cr(x, 0x24); if (a >= (u64)(m & 0xfff0) << 16 && a <= (m & 0xfff00000 | 0xfffff)) return 1; lo = (u64)(p & 0xfff0) << 16; hi = p & 0xfff00000 | 0xfffff; if ((p & 15) == 1) lo |= (u64)cr(x, 0x28) << 32, hi |= (u64)cr(x, 0x2C) << 32; return a >= lo && a <= hi; }
        if (!f && !(cr(x, 0xC) >> 23 & 1)) break; }
    return 0;
}
/* In whose window is this address? How large a window is cannot be read without writing, so: the one that begins nearest below it, and only when the bridge above hands the address down. On a processor with
 * graphics of its own the picture can lie in the PC's memory, in no window at all; the nearest one is that of anybody then */
static int owner(u64 a, u64 *from) {
    int b, s, f, k, r = -1; u64 best = 0; for (b = 0; b < 256; b++) for (s = 0; s < 32; s++) for (f = 0; f < 8; f++) { int x = b << 8 | s << 3 | f; if ((cr(x, 0) & 0xffff) == 0xffff) { if (!f) break; continue; }
        if (!(cr(x, 0xC) >> 16 & 127)) for (k = 0; k < 6; k++) { u32 lo = cr(x, 0x10 + k * 4); u64 w; if (!lo || lo & 1) continue; w = lo & ~15u; if ((lo >> 1 & 3) == 2) w |= (u64)cr(x, 0x14 + ++k * 4) << 32; if (w && w <= a && w > best && (b ? handed(b, a) : a - w < 1 << 30)) best = w, r = x; } if (!f && !(cr(x, 0xC) >> 23 & 1)) break; }
    *from = best; return r; }
/* for sildenOS's own driver: that the firmware has made a screen on the card is no obstacle, for its driver can be stopped (screens_leave) */
static int brief;                                                             /* only what is wrong is said */
static int say_(int ok, const char *f, ...) { char t[300]; va_list a; if (brief && ok) return 0; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); printf("%s %s\n", ok > 0 ? T_OK "  yes " T_TEXT : ok < 0 ? T_SUB "      " T_TEXT : T_BAD "  no  " T_TEXT, t); return !ok; }
u32 pass_chip(void) { u32 r = 0; if (!pass_on) config(), r = P.n ? P.d[0].id : 0, memset(&P, 0, sizeof P); return r; }      /* what pass.cfg names first */
/* the same for the card in pass.cfg, before sildenOS's own driver gets it: only what is wrong is said */
int pass_check(const char *want, char *cfg, int cn); int pass_own_check(void) { char t[12]; int r; config(); if (!P.n) return 1; snprintf(t, sizeof t, "%02x:%02x.0", P.d[0].bdf >> 8, P.d[0].bdf >> 3 & 31); memset(&P, 0, sizeof P); brief = ours = 1; r = pass_check(t, 0, 0); brief = ours = 0; return r; }
int pass_check(const char *want, char *cfg, int cn) {
    int vm_able(char *why, int n); char why[300]; int bad = 0, b, s, f, i, card = -1, n = 0, up, draws = -1; u64 fb, fs, at, base = 0; int fl; if (cfg) cfg[0] = 0; if (P.up) { printf("The card is in use just now.\n"); return 1; }
    if (!brief) bad += say_(vm_able(why, sizeof why), "a virtual machine is possible%s%s", vm_able(why, sizeof why) ? "" : ": ", vm_able(why, sizeof why) ? "" : why); acpi_wait(); if (!pci_by_memory()) return bad + say_(0, "the settings of the PCI devices can be read (they cannot, so nothing else can be said)");
    if (want) { u32 v[3]; char *e; const char *q = want; for (i = 0; i < 3; i++) { v[i] = (u32)strtol(q, &e, 16); if (e == q) break; q = e + 1; } if (i < 3 || v[0] > 255 || v[1] > 31) { printf("usage: gpu check [bus:slot.0]\n"); return 1; } card = v[0] << 8 | v[1] << 3; }
    for (b = 0; b < 256; b++) for (s = 0; s < 32; s++) { int x = b << 8 | s << 3; if ((cr(x, 0) & 0xffff) == 0xffff) continue; for (f = 0; f < 8; f++) { u32 id = cr(x | f, 0); if ((id & 0xffff) == 0xffff) continue; if (cr(x | f, 8) >> 24 == 3) { say_(-1, "graphics %s  %04x:%04x%s", name_(x | f), id & 0xffff, id >> 16, (id & 0xffff) == 0x10de ? "  NVIDIA" : (id & 0xffff) == 0x1002 ? "  AMD" : ""); if (card < 0 && (id & 0xffff) == 0x10de) card = x; } if (!f && !(cr(x, 0xC) >> 23 & 1)) break; } }
    if (card < 0 || (cr(card, 0) & 0xffff) == 0xffff) return bad + say_(0, "there is an NVIDIA card");
    for (i = 0; i < 4; i++) { int by = fb_pci(i), in; fb_range(i, &fb, &fs); if (!fb && by < 0) continue; in = fb ? owner(fb, &at) : -1; b = by >= 0 ? by : in;      /* two witnesses: the firmware's name for the screen, and where the picture lies. One of them is enough to refuse the card */
        if (b < 0) say_(-1, "screen %d of sildenOS is at %llx, of no PCI device", i + 1, (unsigned long long)fb); else say_(-1, "screen %d of sildenOS%s is drawn by %s (%04x:%04x), at %llx%s", i + 1, i == fb_lead() ? ", the one with this text," : "", name_(b), cr(b, 0) & 0xffff, cr(b, 0) >> 16, (unsigned long long)fb, in < 0 ? ", in no card's window" : "");
        if (in >= 0 && (in ^ b) >> 3) say_(-1, "  but that place is a window of %s (%04x:%04x)", name_(in), cr(in, 0) & 0xffff, cr(in, 0) >> 16); if ((by >= 0 && !((by ^ card) >> 3)) || (in >= 0 && !((in ^ card) >> 3))) draws = i; }
    if (draws >= 0 && ours) say_(1, "the firmware's screen on the card %s is given up first", name_(card)); else if (draws < 0) say_(1, "sildenOS does not draw on the card %s", name_(card)); else bad += say_(0, draws == fb_lead() ? "sildenOS draws on the card %s, so it cannot be given away: in the firmware's setup the processor's own graphics has to be the first" : "the firmware has made a screen on the card %s, so it is not free: pull the cable of its monitor before the PC is switched on", name_(card));
    for (f = 0; f < 8; f++) { int x = card | f; u32 id = cr(x, 0), cl = cr(x, 8) >> 16; int pc, rb, k; char more[120] = ""; if ((id & 0xffff) == 0xffff) continue; if (f && !(cr(card, 0xC) >> 23 & 1)) break; n++; pc = cap(x, 0x10); k = cap(x, 1);
        if ((rb = ext(x, 0x15))) for (i = 0; i < (int)(cr(x, rb + 8) >> 5 & 7) && i < 6; i++) { u32 c = cr(x, rb + 8 + i * 8); snprintf(more + strlen(more), sizeof more - strlen(more), ", window %d %d MB", c & 7, 1 << (c >> 8 & 31)); }
        i = cl >> 8 == 3 || cl >> 8 == 4 || cl >> 8 == 2 || cl >> 8 == 0 || cl >> 8 == 0xff; bad += say_(i, "%s  %04x:%04x  %s%s%s%s", name_(x), id & 0xffff, id >> 16, cl >> 8 == 3 ? "graphics" : cl >> 8 == 4 ? "sound" : i ? "a helper" : "something that is not given away", pc && cr(x, pc + 4) >> 28 & 1 ? ", can reset itself" : ", no reset of its own", k && cr(x, k + 4) & 3 ? ", asleep" : "", more);
        if (cfg && (int)strlen(cfg) < cn - 40) snprintf(cfg + strlen(cfg), cn - strlen(cfg), "device=%s %04x:%04x\n", name_(x), id & 0xffff, id >> 16); }
    if (n > NDEV) bad += say_(0, "at most %d parts", NDEV);
    for (f = 0, i = 1; f < 8 && i; f++) { u64 one; if ((cr(card | f, 0) & 0xffff) == 0xffff || (f && !(cr(card, 0xC) >> 23 & 1))) continue; if (!find(card | f, &one, &fl, why, sizeof why)) i = 0; else if (base && one != base) i = 0, strcpy(why, "its parts go through different IOMMUs"); else base = one; }
    bad += say_(i, "the IOMMU looks after it%s%s", i ? "" : ": ", i ? "" : why); if (i) { int m = mapped(base) && mapped(base + 0x3FFF); snprintf(why, sizeof why, "%llx", (unsigned long long)base); bad += say_(m, "the IOMMU's registers can be read (%s)", why); if (m) bad += say_(!(*(volatile u64 *)(base + R_CTL) & 1), "the IOMMU is free (otherwise: switch off DMA protection before the start in the firmware's setup)"); }
    /* who else is behind the same IOMMU entry: other devices on its bus, and on the way up those that a switch could connect directly */
    for (n = 0, s = 0; s < 32; s++) { int x = (card & ~255) | s << 3; if (x == card || (cr(x, 0) & 0xffff) == 0xffff) continue; n++; say_(-1, "on the same bus: %s (%04x:%04x)", name_(x), cr(x, 0) & 0xffff, cr(x, 0) >> 16); } if (!(card >> 8)) say_(-1, "it is built into the first bus, not in a slot");
    for (up = card >> 8 ? bridge(card >> 8) : -1; up >= 0; up = up >> 8 ? bridge(up >> 8) : -1) { int pc = cap(up, 0x10), ty = pc ? cr(up, pc) >> 20 & 15 : -1, ac = ext(up, 0x0D), on = ac ? cr(up, ac + 4) >> 16 & 0x1D : 0; say_(-1, "on the way: %s (%04x:%04x), %s, %s", name_(up), cr(up, 0) & 0xffff, cr(up, 0) >> 16, ty == 4 ? "a slot of the processor or chipset" : ty == 5 || ty == 6 ? "a switch" : "a bridge", ac ? on == 0x1D ? "keeps devices apart (ACS on)" : "could keep devices apart (ACS, not switched on)" : "no ACS"); if ((ty == 5 || ty == 6) && on != 0x1D) n++; }
    bad += say_(!n, n ? "other devices are beside the card, and it could reach them past the IOMMU" : "the card is alone behind its slot, it shares nothing"); return bad;
}
