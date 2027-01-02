/* A space for a program that was made for another system. It runs at the processor's lowest level (ring 3) on a helper thread, with page tables of its own:
 * it sees its own memory and nothing else, neither sildenOS nor a device. Whatever it wants, it has to ask for with a call, and whatever it does wrong ends as
 * an exception; both come back here. No Linux and no pretended PC is involved, so it starts at once, and Intel processors can do it too.
 *
 * Way in and out: a few pages ("the lock") stand at the same high address in the program's page tables and in a copy of the firmware's, but the program must
 * not touch them. They hold the code that changes from one set of page tables to the other, the tables for exceptions (IDT, GDT, TSS), and the registers.
 * Page tables are changed at every crossing, so the program's processor thread does not even know where the rest of the memory is (as after Meltdown).
 * AMD's manual, volume 2: chapters 4 (segments), 5 (page tables), 6 (syscall), 8 (exceptions) and 12 (tasks). */
#include "box.h"
int smp_threads(void);
u64 rdmsr_(u32 m); void wrmsr_(u32 m, u64 v); u64 cr3_(void), cr4_(void), cs_(void), xgetbv_(void); void cr3_set(u64), cr4_set(u64), xsetbv_(u64), sidt_(void *), pause_(void), fpu_(void), cpuid2(u32 leaf, u32 sub, u32 *out);
void la_w(u32 r, u32 x); u32 la_r(u32 r); extern u64 vm_lapic; void smp_asleep(int on); int thread_id(void);
extern u8 bx_blob[], bx_data[], bx_go[], bx_sys[], bx_sys32[], bx_exc[], bx_idle[], bx_idle_end[]; void bx_ltr(void *gdt, u32 sel), sgdt_(void *), gdt_back(void *gdt, u32 cs, u32 ss); u32 ss_(void);
#define D(x) "bx_data+" #x "(%rip)"
#define SAVE(r, o) " mov %" #r "," D(o) "\n"
#define LOAD(r, o) " mov " D(o) ",%" #r "\n"
asm(".text\n.align 16\n.globl bx_blob\nbx_blob:\n"
".globl bx_go\nbx_go:\n push %rbx\n push %rbp\n push %rdi\n push %rsi\n push %r12\n push %r13\n push %r14\n push %r15\n"
 SAVE(rsp, 176) " mov %cr3,%rax\n" SAVE(rax, 184) " lidt " D(240) "\n lgdt " D(208) "\n" LOAD(rax, 192) " mov %rax,%cr3\n"
/* segments of its own (box_go has looked at them: a wrong one would be a fault of ours), then where fs and gs begin, which loading them has changed */
" cmpl $0," D(304) "\n je 3f\n movzwl " D(312) ",%eax\n .byte 0x8e,0xd8\n movzwl " D(314) ",%eax\n .byte 0x8e,0xc0\n movzwl " D(316) ",%eax\n .byte 0x8e,0xe0\n movzwl " D(318) ",%eax\n .byte 0x8e,0xe8\n"
" mov $0xC0000100,%ecx\n" LOAD(eax, 320) LOAD(edx, 324) " wrmsr\n mov $0xC0000101,%ecx\n" LOAD(eax, 328) LOAD(edx, 332) " wrmsr\n3:\n"
" lea " D(1024) ",%rcx\n" LOAD(eax, 280) " xor %edx,%edx\n test %eax,%eax\n je 1f\n .byte 0x48,0x0f,0xae,0x29\n jmp 2f\n1:\n .byte 0x48,0x0f,0xae,0x09\n2:\n"      /* xrstor64 or fxrstor64 (%rcx) */
" lea " D(136) ",%rsp\n" LOAD(rax, 0) LOAD(rbx, 8) LOAD(rcx, 16) LOAD(rdx, 24) LOAD(rsi, 32) LOAD(rdi, 40) LOAD(rbp, 48) LOAD(r8, 56) LOAD(r9, 64) LOAD(r10, 72) LOAD(r11, 80) LOAD(r12, 88) LOAD(r13, 96) LOAD(r14, 104) LOAD(r15, 112) " iretq\n"
/* the program's call: the processor leaves rsp as it was, so nothing may be pushed before the lock is behind us */
".globl bx_sys32\nbx_sys32:\n" SAVE(rsp, 160) SAVE(rcx, 136) SAVE(r11, 152) SAVE(rax, 0) " mov $0x23,%eax\n" SAVE(rax, 144) " mov $6,%eax\n" SAVE(rax, 120) " jmp bx_keep\n"      /* the same instruction in 32-bit code. Only AMD has it there, so nobody uses it: not a valid one */
".globl bx_sys\nbx_sys:\n" SAVE(rsp, 160) SAVE(rcx, 136) SAVE(r11, 152) SAVE(rax, 0) " mov $0x33,%eax\n" SAVE(rax, 144) " mov $256,%eax\n" SAVE(rax, 120) "bx_keep:\n"
 SAVE(rbx, 8) SAVE(rcx, 16) SAVE(rdx, 24) SAVE(rsi, 32) SAVE(rdi, 40) SAVE(rbp, 48) SAVE(r8, 56) SAVE(r9, 64) SAVE(r10, 72) SAVE(r11, 80) SAVE(r12, 88) SAVE(r13, 96) SAVE(r14, 104) SAVE(r15, 112)
" cmpl $0," D(304) "\n je 3f\n xor %eax,%eax\n .byte 0x8c,0xd8\n mov %ax," D(312) "\n .byte 0x8c,0xc0\n mov %ax," D(314) "\n .byte 0x8c,0xe0\n mov %ax," D(316) "\n .byte 0x8c,0xe8\n mov %ax," D(318) "\n"
" mov $0xC0000100,%ecx\n rdmsr\n" SAVE(eax, 320) SAVE(edx, 324) " mov $0xC0000101,%ecx\n rdmsr\n" SAVE(eax, 328) SAVE(edx, 332) " xor %eax,%eax\n .byte 0x8e,0xd8\n .byte 0x8e,0xc0\n .byte 0x8e,0xe0\n .byte 0x8e,0xe8\n3:\n"
" lea " D(1024) ",%rcx\n" LOAD(eax, 280) " xor %edx,%edx\n test %eax,%eax\n je 1f\n .byte 0x48,0x0f,0xae,0x21\n jmp 2f\n1:\n .byte 0x48,0x0f,0xae,0x01\n2:\n"      /* xsave64, fxsave64 */
 LOAD(rax, 184) " mov %rax,%cr3\n lgdt " D(224) "\n lidt " D(256) "\n" LOAD(rsp, 176) LOAD(eax, 296) " .byte 0x8e,0xd0\n cld\n .byte 0xdb,0xe3\n ldmxcsr " D(288) "\n"
" pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rsi\n pop %rdi\n pop %rbp\n pop %rbx\n ret\n"
/* an exception or interrupt; on the stack: its number, a code, and rip, cs, rflags, rsp, ss */
".globl bx_exc\nbx_exc:\n cmpq $2,(%rsp)\n jne 5f\n testb $3,24(%rsp)\n jne 5f\n push %rax\n lea bx_idle(%rip),%rax\n cmp %rax,24(%rsp)\n jb 4f\n lea bx_idle_end(%rip),%rax\n cmp %rax,24(%rsp)\n jae 4f\n pop %rax\n jmp 5f\n"
"4:\n pop %rax\n add $16,%rsp\n iretq\n"                                       /* an NMI on the way in or out: the helper is only being woken */
"5:\n" SAVE(rax, 0) " pop %rax\n" SAVE(rax, 120) " pop %rax\n" SAVE(rax, 128) " pop %rax\n" SAVE(rax, 136) " pop %rax\n" SAVE(rax, 144) " pop %rax\n" SAVE(rax, 152) " pop %rax\n" SAVE(rax, 160) " pop %rax\n" SAVE(rax, 168)
" mov %cr2,%rax\n" SAVE(rax, 272) " jmp bx_keep\n"
".globl bx_idle\nbx_idle:\n sti\n hlt\n jmp bx_idle\n.globl bx_idle_end\nbx_idle_end:\n .skip 4096-(bx_idle_end-bx_blob)\n.globl bx_data\nbx_data:\n .skip 336\n"
".globl bx_ltr\nbx_ltr:\n sub $16,%rsp\n .byte 0x0f,0x01,0x04,0x24\n lgdt (%rcx)\n mov %edx,%eax\n .byte 0x0f,0x00,0xd8\n .byte 0x0f,0x01,0x14,0x24\n add $16,%rsp\n ret\n"      /* sgdt (%rsp); lgdt; ltr %ax; lgdt (%rsp) */
".globl sgdt_\nsgdt_:\n .byte 0x0f,0x01,0x01\n ret\n.globl ss_\nss_:\n xor %eax,%eax\n .byte 0x8c,0xd0\n ret\n"
".globl gdt_back\ngdt_back:\n lgdt (%rcx)\n mov %r8d,%eax\n .byte 0x8e,0xd0\n pop %rax\n push %rdx\n push %rax\n .byte 0x48,0xcb\n");      /* lretq: back with the old code segment */

enum { LOCK_PAGES = 8, P_DATA = 0x1000, P_GDT = 0x2000, P_TSS = 0x2400, P_SEG = 0x2800, P_IDT = 0x3000, P_IST1 = 0x5000, P_IST2 = 0x4800, P_STUBS = 0x6000, FPU = 1024 };      /* the stacks for exceptions and for NMIs grow down from there; the last two pages are the entries for all 256 numbers */
#define HIGH 0xFFFFFF0000000000ULL                                           /* entry 510 of the highest page table */
typedef struct { u8 *p; u64 high; u64 *host; u64 oldcs, oldss, cr3, cr4, efer, xcr0; struct { u16 lim; u16 b[4]; } gdt; u32 mask, ratio, k; u32 lapic[5]; volatile int on; Mm *volatile in; u64 fs, gs; int tls; } Lock; static Lock locks[65];
#define L_ (&locks[thread_id()])
#define DQ(l, o) (*(u64 *)((l)->p + P_DATA + (o)))
#define ADDR 0x000FFFFFFFFFF000ULL
#define NX (1ULL << 63)
static u64 *high_;                                                         /* the page tables under entry 510: the same for every program and helper, each helper's lock has its place in there */
void lx_lock(void), lx_unlock(void); void smp_ipi(int id, u32 cmd); enum { V_OUT = 0xF1 };
/* Several helpers may run threads of the same program. Before pages are taken away or can no longer be written, all others are sent out of it: every way in loads the page tables anew.
 * Whoever calls this holds the lock (lx_lock), so nobody gets back in meanwhile */
void mm_quiet(Mm *m) { int i, me = thread_id(); if (m->refs < 2) return; for (i = 1; i < 65; i++) if (i != me && locks[i].on && locks[i].in == m) smp_ipi(i, V_OUT | 0x4000); for (i = 1; i < 65; i++) if (i != me && locks[i].on) while (locks[i].in == m) pause_(); }
void mm_out(Mm *m) { int r = m->refs; m->refs = 2; mm_quiet(m); m->refs = r; }      /* the same for somebody else's memory, also when it has only one thread */

int box_able(char *why, int n) {
    u32 c[4]; cpuid2(0x80000001, 0, c); if (!(c[3] >> 20 & 1) || !(c[3] >> 11 & 1)) { snprintf(why, n, "this processor is too old"); return 0; }
    if (cr4_() >> 12 & 1) { snprintf(why, n, "the firmware uses page tables with five levels"); return 0; } if (smp_threads() < 1) { snprintf(why, n, "no other processor thread is free (cores all)"); return 0; } return 1;
}
/* ---- pages. For every page a number says how many use it. They come in units of 2 MB, and those in blocks of 64 MB from the firmware ---- */
#define UNIT 0x200000ULL
static u16 **refs_of; static u32 **slots_of; int pg_failed; static u64 nunits_max, *unit_; static int nunit, unitcap; static u64 free_, used_;      /* free pages hold the address of the next free one */
/* Until 1.84 the firmware was asked for every 2 MB, and to take back the crooked ends each time: three calls for each unit, hundreds of units while Firefox starts, and some firmware needs up to half
 * a second for one. Now it is one call for 64 MB, whose ends stay unused. Units nobody uses are kept for the next program; the main core gives back what is too much, one block now and then */
static u64 *spare_; static int nspare, sparecap; enum { BLOCK_UNITS = 32, KEEP_BLOCKS = 12 }; static struct { u8 *p; u64 n; } blk[4096]; static int nblk; u64 lx_memt; u32 lx_memn;
u64 pg_spare(void) { return nspare * UNIT; }
static int spare_put(u64 a) { if (nspare == sparecap) { u64 *n = realloc(spare_, (sparecap + 256) * 8); if (!n) return 0; spare_ = n; sparecap += 256; } spare_[nspare++] = a; return 1; }
void pg_trim(void) {                                                         /* main, while no program runs: all units are spare then */
    static u64 next; u64 t = ticks_ms(), a, e; int i, k; if (nblk <= KEEP_BLOCKS && (u64)nblk * 8 * BLOCK_UNITS * UNIT <= sys.mem_total || t < next || !nblk) return; nblk--; a = (u64)blk[nblk].p; e = a + blk[nblk].n; for (i = k = 0; i < nspare; i++) if (spare_[i] < a || spare_[i] >= e) spare_[k++] = spare_[i]; nspare = k;
    page_free(blk[nblk].p, blk[nblk].n); next = ticks_ms(); next += (next - t) * 20 + 10;
}
static int block_new(void) {
    int k; u64 a, e, t = rdtsc_(); u8 *p = 0; u64 mem_left(void); if (nblk == 4096 || mem_left() < 64ULL << 20) return 0;      /* sildenOS itself needs something too: the program ends, not the PC */ for (k = BLOCK_UNITS; k; k /= 4) { lx_memn++; if ((p = page_alloc((k + 1) * UNIT - 4096))) break; } lx_memt += rdtsc_() - t; if (!p) return 0;
    blk[nblk].p = p; blk[nblk++].n = (k + 1) * UNIT - 4096; a = ((u64)p + UNIT - 1) & ~(UNIT - 1); e = a + k * UNIT; if (e / UNIT > nunits_max) return 0; while (e > a) spare_put(e -= UNIT); return nspare > 0;
}
static int unit_new(void) {
    u64 a, i; u16 *r; if (!refs_of) { nunits_max = 1 << 19; if (!(refs_of = calloc(nunits_max, 8)) || !(slots_of = calloc(nunits_max, 8))) return 0; }      /* 1 TB */
    if (nunit == unitcap) { u64 *n = realloc(unit_, (unitcap + 64) * 8); if (!n) return 0; unit_ = n; unitcap += 64; } if (!nspare && !block_new()) return 0; if (!(r = calloc(512, 2))) return 0; a = spare_[--nspare];
    refs_of[a / UNIT] = r; unit_[nunit++] = a; for (i = 0; i < 512; i++) *(u64 *)(a + i * 4096) = free_, free_ = a + i * 4096; return 1;
}
#define REFS(p) refs_of[(p) / UNIT][((p) & (UNIT - 1)) >> 12]
u64 pg_new(int zero) { u64 p; if (!free_ && !unit_new()) { pg_failed = 1; return 0; } p = free_; free_ = *(u64 *)p; REFS(p) = 1; used_++; if (zero) memset((void *)p, 0, 4096); return p; }
void pg_ref(u64 p) { REFS(p)++; } u32 pg_refs(u64 p) { return REFS(p); }
u32 pg_slot(u64 p) { u32 *s = slots_of[p / UNIT]; return s ? s[(p & (UNIT - 1)) >> 12] : 0; }
void pg_slot_set(u64 p, u32 slot) { u32 **s = &slots_of[p / UNIT]; if (!*s) { if (!slot) return; if (!(*s = calloc(512, 4))) { pager_drop(slot - 1); return; } } (*s)[(p & (UNIT - 1)) >> 12] = slot; }
int pg_slots_clear(void) { int i, k, n = 0; for (i = 0; i < nunit; i++) { u32 *s = slots_of[unit_[i] / UNIT]; if (!s) continue; for (k = 0; k < 512; k++) if (s[k]) pager_drop(s[k] - 1), n++; free(s); slots_of[unit_[i] / UNIT] = 0; } return n; }
u32 pg_left(void) { return (u32)((u64)nunit * 512 - used_); } int pg_more(void) { return unit_new(); }
void pg_free(u64 p) { if (!--REFS(p)) { u32 s = pg_slot(p); if (s) pg_slot_set(p, 0), pager_drop(s - 1); *(u64 *)p = free_; free_ = p; used_--; } }
u64 pg_used(void) { return used_; }
void pg_drop(void) { while (nunit) { u64 a = unit_[--nunit]; free(refs_of[a / UNIT]); refs_of[a / UNIT] = 0; free(slots_of[a / UNIT]); slots_of[a / UNIT] = 0; spare_put(a); } free_ = used_ = 0; }

/* ---- a program's memory: the page tables, and what is meant to be where. A page comes when it is first touched ---- */
enum { PR = 1, PW = 2, PX = 4 };                                             /* as Linux numbers them */
Mm *mm_first;
Mm *mm_new(void) { Mm *m = calloc(1, sizeof *m); if (!m) return 0; m->refs = 1; if (!(m->top = (u64 *)pg_new(1))) { free(m); return 0; } m->next = 0x7F0000000000ULL; m->nx = mm_first; mm_first = m; return m; }
u64 *mm_pte(Mm *m, u64 a, int make) { u64 *t = m->top; int s; if (a >= UTOP) return 0; for (s = 39; s > 12; s -= 9) { u64 *e = &t[a >> s & 511]; if (!*e) { u64 p; if (!make || !(p = pg_new(1))) return 0; *e = p | 7; } t = (u64 *)(*e & ADDR); } return &t[a >> 12 & 511]; }
static void tables_free(u64 *t, int level) { int i; for (i = 0; i < (level == 4 ? 256 : 512); i++) if (t[i] & 1) { if (level > 1) tables_free((u64 *)(t[i] & ADDR), level - 1); else if (!(t[i] & P_DEV)) pg_free(t[i] & ADDR); } else if (level == 1 && t[i]) pager_drop(SLOT_OF(t[i])); pg_free((u64)t); }
void mm_free(Mm *m) { int i; if (!m || --m->refs) return; { Mm **q; pager_gone(m); for (q = &mm_first; *q && *q != m; q = &(*q)->nx); if (*q) *q = m->nx; } for (i = 0; i < m->nv; i++) node_put(m->v[i].node); tables_free(m->top, 4); free(m->v); free(m); }
static int at_or_after(Mm *m, u64 a) { int lo = 0, hi = m->nv; while (lo < hi) { int c = (lo + hi) / 2; if (m->v[c].e <= a) lo = c + 1; else hi = c; } return lo; }      /* the first one that ends behind a */
int mm_after(Mm *m, u64 a) { return at_or_after(m, a); }
Vma *mm_at(Mm *m, u64 a) { int i = at_or_after(m, a); return i < m->nv && m->v[i].s <= a ? &m->v[i] : 0; }
static int vma_put(Mm *m, int i, Vma x) { if (m->nv == m->cap) { Vma *n = realloc(m->v, (m->cap + 64) * sizeof *n); if (!n) return 0; m->v = n; m->cap += 64; } memmove(m->v + i + 1, m->v + i, (m->nv - i) * sizeof *m->v); m->v[i] = x; m->nv++; return 1; }
static int split(Mm *m, u64 a) { Vma *v = mm_at(m, a), x; if (!v || v->s == a) return 1; x = *v; x.off += a - x.s; x.s = a; if (!vma_put(m, (int)(v - m->v) + 1, x)) return 0; if (x.node) x.node->refs++; m->v[at_or_after(m, a - 1)].e = a; return 1; }
static void pages_out(Mm *m, u64 a, u64 e) { while (a < e) { u64 *t = m->top, *p = 0; int s; for (s = 39; s > 12; s -= 9) { u64 x = t[a >> s & 511]; if (!x) { a = (a | ((1ull << s) - 1)) + 1; break; } t = (u64 *)(x & ADDR); if (s == 21) p = t; } if (!p) continue; do { u64 *q = &p[a >> 12 & 511]; if (*q & P_DEV) ; else if (*q & 1) pg_free(*q & ADDR), m->pages -= m->pages != 0; else if (*q) pager_drop(SLOT_OF(*q)); *q = 0; a += 4096; } while (a < e && a >> 12 & 511); } }
int mm_unmap(Mm *m, u64 a, u64 e) { int i, n; i = at_or_after(m, a); if (i >= m->nv || m->v[i].s >= e) return 1; mm_quiet(m); if (!split(m, a) || !split(m, e)) return 0; i = at_or_after(m, a); for (n = i; n < m->nv && m->v[n].s < e; n++) node_put(m->v[n].node); if (n > i) { memmove(m->v + i, m->v + n, (m->nv - n) * sizeof *m->v); m->nv -= n - i; pages_out(m, a, e); } return 1; }
u64 mm_room(Mm *m, u64 n) { u64 a = m->next; int i; for (;;) { if (a < n + 0x10000) return 0; i = at_or_after(m, a - n); if (i >= m->nv || m->v[i].s >= a) { m->next = a - n; return a - n; } a = m->v[i].s; } }      /* downwards, as Linux does */
u64 mm_low(Mm *m, u64 n) { u64 a = 0x80000000ULL; int i; for (;;) { if (a < n + 0x10000) return 0; i = at_or_after(m, a - n); if (i >= m->nv || m->v[i].s >= a) return a - n; a = m->v[i].s; } }      /* below 2 GB, for 32-bit code (MAP_32BIT) */
u64 mm_map(Mm *m, u64 a, u64 n, int prot, int flags, Node *f, u64 off) {
    Vma x; int i; if (!a && !(a = mm_room(m, n))) return 0; if (a + n > UTOP || a + n < a || !mm_unmap(m, a, a + n)) return 0; i = at_or_after(m, a);
    if (!f && i && m->v[i - 1].e == a && !m->v[i - 1].node && m->v[i - 1].prot == prot && m->v[i - 1].flags == flags) { m->v[i - 1].e = a + n; return a; }
    x.s = a; x.e = a + n; x.off = off; x.prot = prot; x.flags = flags; x.node = f; if (!vma_put(m, i, x)) return 0; if (f) f->refs++; return a;
}
#define SOFT_RO 0x200ULL                                                     /* could be written, but somebody else uses this page too: a copy first */
int mm_protect(Mm *m, u64 a, u64 e, int prot) {
    u64 p; int i; mm_quiet(m); if (!split(m, a) || !split(m, e)) return 0; for (p = a, i = at_or_after(m, a); p < e; i++) { if (i >= m->nv || m->v[i].s > p) return 0; m->v[i].prot = prot; p = m->v[i].e; }
    for (p = a; p < e; p += 4096) { u64 *t = mm_pte(m, p, 0); if (!t) { p |= 0x1FF000; continue; } if (!(*t & 1)) continue; if (!prot) { *t = (*t & ~5ULL) | 1; continue; } if (*t & P_DEV) { *t = (*t & ~(2 | NX)) | 5 | (prot & PX ? 0 : NX) | (prot & PW && !(*t & SOFT_RO) ? 2 : 0); continue; } { Vma *v = mm_at(m, p); u64 x = *t & ADDR; int sh = v->flags & 1; *t = x | 5 | (*t & 0x60) | (prot & PX ? 0 : NX) | (prot & PW ? (sh || pg_refs(x) == 1 ? 2 : SOFT_RO) : 0); } } return 1;
}
/* the program touched a that way. 0: it may not (or there is no memory left) */
int mm_fault(Mm *m, u64 a, int write, int exec) {
    Vma *v; u64 *t, p, x; if (a >= UTOP) return 0; pager_need(); v = mm_at(m, a);
    if (!v) { int i = at_or_after(m, a); if (i < m->nv && m->v[i].flags & 2 && m->v[i].s - (a & ~4095ULL) <= 8 << 20 && m->v[i].e - a < 64 << 20 && (!i || m->v[i - 1].e <= (a & ~4095ULL))) { m->v[i].s = a & ~4095ULL; v = &m->v[i]; } else return 0; }
    if (!v->prot || (write && !(v->prot & PW)) || (exec && !(v->prot & PX))) return 0; a &= ~4095ULL; if (!(t = mm_pte(m, a, 1))) return 0; x = 5 | (v->prot & PX ? 0 : NX); if (v->node && v->node->kind == N_DEV) return (*t & 5) == 5 && (!write || *t & 2); if (IS_SWAPPED(*t)) return pager_in(m, v, a, t);
    if (*t & 1) { p = *t & ADDR; if (write && !(*t & 2)) { if (!(v->flags & 1) && pg_refs(p) > 1) { u64 q = pg_new(0); if (!q) return 0; mm_quiet(m); memcpy((void *)q, (void *)p, 4096); pg_free(p); p = q; } x |= 2; } else x |= *t & (2 | SOFT_RO); *t = p | x | (*t & 0x40) | 0x20; return 1; }
    if (v->node) { if (!(p = node_page(v->node, (v->off + a - v->s) >> 12, v->flags & 1))) return 0;      /* the page of the file itself; who writes to a private one gets a copy */
        if (v->flags & 1) { pg_ref(p); if (v->prot & PW) v->node->dirty = v->node->mapped = 1, x |= 2;
            if (v->node->kind == N_MEM) { u64 k = a >> 12 & 511, i = (v->off + a - v->s) >> 12, e = 16 - (k & 15), j; if (e > (v->e - a) >> 12) e = (v->e - a) >> 12; for (j = 1; j < e && !t[j] && (i + j) * 4096 < v->node->size; j++) { u64 q = node_page(v->node, i + j, 1); if (!q) break; pg_ref(q); t[j] = q | x; m->pages++; } } } else if (write) { u64 q = pg_new(0); if (!q) return 0; memcpy((void *)q, (void *)p, 4096); p = q; x |= 2; } else { u64 k = a >> 12 & 511, i = (v->off + a - v->s) >> 12, e = (v->e - a) >> 12, j; pg_ref(p); if (v->prot & PW) x |= SOFT_RO; if (e > 16) e = 16; if (e > 512 - k) e = 512 - k;
            for (j = 1; j < e && i + j < v->node->npg; j++) { u64 q = v->node->pg[i + j]; if (q && !t[j]) pg_ref(q), t[j] = q | x, m->pages++; } } }      /* and its neighbours, if they are here already: fewer interruptions while a program starts */
    else { if (!(p = pg_new(1))) return 0; if (v->prot & PW) x |= 2;
        if (write && !(v->flags & 3)) { u64 k = a >> 12 & 511, e = 16 - (k & 15), j; if (e > (v->e - a) >> 12) e = (v->e - a) >> 12; for (j = 1; j < e && !t[j]; j++) { u64 q = pg_new(1); if (!q) break; t[j] = q | x; m->pages++; } } }      /* who writes to one page writes to the next ones too: up to 64 KB at once */ m->pages++; *t = p | x | 0x20; return 1;      /* 0x20: used, so that pager.c does not take it before the program has had it */
}
Mm *mm_copy(Mm *m) {                                                          /* for fork: both use the same pages until one of them writes */
    Mm *n; int i; u64 a; pager_need(); if (!(n = mm_new())) return 0; mm_quiet(m); n->brk0 = m->brk0; n->brk = m->brk; n->next = m->next; if (!(n->v = malloc((m->nv + 64) * sizeof(Vma)))) { mm_free(n); return 0; } n->cap = m->nv + 64; n->nv = m->nv; memcpy(n->v, m->v, m->nv * sizeof(Vma)); for (i = 0; i < n->nv; i++) if (n->v[i].node) n->v[i].node->refs++;
    for (i = 0; i < m->nv; i++) if (!m->v[i].node || m->v[i].node->kind != N_DEV) for (a = m->v[i].s; a < m->v[i].e; a += 4096) { u64 *t = mm_pte(m, a, 0), *u; if (!t) { a |= 0x1FF000; continue; } if (IS_SWAPPED(*t)) { if (!(u = mm_pte(n, a, 1))) { mm_free(n); return 0; } pager_share(SLOT_OF(*t)); *u = *t; continue; } if (!(*t & 1)) continue; if (!(m->v[i].flags & 1) && *t & 2) *t = (*t & ~2ULL) | SOFT_RO; if (!(u = mm_pte(n, a, 1))) { mm_free(n); return 0; } pg_ref(*t & ADDR); *u = *t; }
    n->pages = m->pages; return n;
}
/* from the program's memory (out: into it). Pages are brought in as if it had touched them itself */
int ucopy(Mm *m, void *own, u64 a, u64 n, int out) {
    u8 *o = own; if (a + n < a || a + n > UTOP) return 0; while (n) { u64 *t = mm_pte(m, a, 0), k = 4096 - (a & 4095); u8 *p; if (k > n) k = n; if (!t || (*t & 5) != 5 || (out && !(*t & 2))) { if (!mm_fault(m, a, out, 0)) return 0; t = mm_pte(m, a, 0); if (!t || (*t & 5) != 5) return 0; }
        if (*t & P_IO) return 0; p = (u8 *)(*t & ADDR) + (a & 4095); *t |= out ? 0x60 : 0x20; if (out) memcpy(p, o, k); else memcpy(o, p, k); o += k; a += k; n -= k; } return 1;
}
int uget(Mm *m, void *own, u64 a, u64 n) { return ucopy(m, own, a, n, 0); }
int uput(Mm *m, u64 a, const void *own, u64 n) { return ucopy(m, (void *)own, a, n, 1); }
int ustr(Mm *m, char *own, u64 a, int cap) { int i, k; for (i = 0; i < cap; ) { k = 4096 - (int)(a & 4095); if (k > cap - i) k = cap - i; if (!uget(m, own + i, a, k)) return -14; for (; k; k--, i++, a++) if (!own[i]) return i; } return -36; }      /* EFAULT, ENAMETOOLONG */

/* ---- the lock ---- */
/* may a program's page collect its writes (the entry 5 of this core's table of kinds, wc.c)? */
int box_wc(void) { return (rdmsr_(0x277) >> 40 & 255) == 1; }
static void gate(u8 *idt, int n, u64 to, u32 sel, int ist, int dpl) { u64 *g = (u64 *)(idt + n * 16); g[0] = (to & 0xffff) | (u64)sel << 16 | (u64)ist << 32 | (u64)(0x8E | dpl << 5) << 40 | (to >> 16 & 0xffff) << 48; g[1] = to >> 32; }
int box_on(void) {
    int id = thread_id(), i; Lock *l = &locks[id]; u8 *p; u32 c[4]; u64 *g; struct { u16 lim; u16 b[4]; } r, idt; if (!id || l->on) return 0;
    if (!l->p) { l->p = page_alloc(LOCK_PAGES * 4096); l->host = (u64 *)page_alloc(4096); if (!l->p || !l->host) return 0; } if (!high_ && !(high_ = (u64 *)page_alloc(4 * 4096))) return 0; p = l->p; memset(p, 0, LOCK_PAGES * 4096); static int ready; if (!ready) { ready = 1; memset(high_, 0, 16384); high_[512] = (u64)(high_ + 1024) | 3; high_[513] = (u64)(high_ + 1536) | 3; high_[0] = (u64)(high_ + 512) | 3; } l->high = HIGH + id * 0x10000ULL; memcpy(p, bx_blob, 4096);
    /* the firmware's page tables, and the lock */
    l->cr3 = cr3_(); memcpy(l->host, (void *)(l->cr3 & ADDR), 4096); l->host[510] = (u64)high_ | 3; for (i = 0; i < LOCK_PAGES; i++) high_[1024 + (l->high >> 12 & 1023) + i] = (u64)(p + i * 4096) | 3 | (i && i < 6 ? NX : 0);
    /* segments: the firmware's, so that what it left loaded stays valid, and ours behind them */
    sgdt_(&r); l->gdt.lim = r.lim; memcpy(l->gdt.b, r.b, 8); l->oldcs = cs_(); l->oldss = ss_(); if (r.lim > 0x200) return 0; g = (u64 *)(p + P_GDT); memcpy(g, *(void **)r.b, r.lim + 1); i = (r.lim + 8) / 8; if (i & 1) i++; if (i < 16) i = 16; l->k = i * 8;
    g[i] = 0x00AF9B000000FFFFULL; g[i + 1] = 0x00CF93000000FFFFULL; { u64 b = l->high + P_TSS; g[i + 6] = 103 | (b & 0xFFFFFF) << 16 | 0x89ULL << 40 | (b >> 24 & 255) << 56; g[i + 7] = b >> 32; }      /* kernel code, data; the task */
    r.lim = (i + 8) * 8 - 1; { u64 *q = (u64 *)(p + P_SEG); memcpy(q + i, g + i, 64); q[4] = 0x00CFFB000000FFFFULL; q[5] = 0x00CFF3000000FFFFULL; q[6] = 0x00AFFB000000FFFFULL; }      /* the table while a program runs: its 32-bit code, data, code stand where Linux has them, and none of the firmware's */ { u64 h = l->high + P_SEG; *(u16 *)&DQ(l, 208) = r.lim; memcpy((u8 *)&DQ(l, 208) + 2, &h, 8); *(void **)r.b = g; memcpy(&DQ(l, 224), &r, 10); }
    *(u64 *)(p + P_TSS + 36) = l->high + P_IST1; *(u64 *)(p + P_TSS + 44) = l->high + P_IST2; *(u64 *)(p + P_TSS + 4) = l->high + P_IST1; *(u16 *)(p + P_TSS + 102) = 104;
    for (i = 0; i < 256; i++) { u8 *s = p + P_STUBS + i * 16; int err = i == 8 || (i >= 10 && i <= 14) || i == 17 || i == 21 || i == 29 || i == 30, n = 0; if (!err) s[n++] = 0x6A, s[n++] = 0; s[n++] = 0x68; *(u32 *)(s + n) = i; n += 4; s[n++] = 0xE9; *(int *)(s + n) = (int)((bx_exc - bx_blob) - (P_STUBS + i * 16 + n + 4)); gate(p + P_IDT, i, l->high + P_STUBS + i * 16, l->k, i == 2 ? 2 : 1, i == 3 || i == 4 || i == 128 ? 3 : 0); }      /* push 0; push the number; jump */
    sidt_(&idt); memcpy(&DQ(l, 256), &idt, 10); { u64 h = l->high + P_IDT; *(u16 *)&DQ(l, 240) = 4095; memcpy((u8 *)&DQ(l, 240) + 2, &h, 8); } DQ(l, 288) = 0x1F80; DQ(l, 296) = l->k + 8;
    /* this processor thread: calls (syscall) come to bx_sys, with interrupts off */
    l->on = 1; l->cr4 = cr4_(); l->efer = rdmsr_(0xC0000080); cpuid2(1, 0, c); { u64 n = (l->cr4 | 0x600) & ~(u64)(0x80 | 0x100 | 0x10000 | 0x20000); if (c[2] >> 26 & 1) n |= 0x40000; cr4_set(n); } l->mask = 0;
    if (c[2] >> 26 & 1) { l->xcr0 = xgetbv_(); l->mask = c[2] >> 28 & 1 ? 7 : 3; xsetbv_(l->mask); } DQ(l, 280) = l->mask; cr3_set((u64)l->host); wrmsr_(0xC0000080, l->efer | 0x801); wrmsr_(0xC0000081, l->k << 32 | (l->k + 16) << 48); wrmsr_(0xC0000082, l->high + (bx_sys - bx_blob)); wrmsr_(0xC0000083, l->high + (bx_sys32 - bx_blob)); wrmsr_(0xC0000084, 0x47700); wrmsr_(0x174, 0);
    bx_ltr(&DQ(l, 224), (u32)((r.lim + 1) / 8 - 2) * 8); l->fs = l->gs = 0; wrmsr_(0xC0000100, 0); wrmsr_(0xC0000101, 0);
    /* its timer ends a turn */
    vm_lapic = rdmsr_(0x1B) & 0xFFFFFF000ULL; { static const u32 at[] = { 0x320, 0xF0, 0x3E0, 0x350 }; for (i = 0; i < 4; i++) l->lapic[i] = la_r(at[i]); } la_w(0xF0, 0x1FF); la_w(0x350, 0x10000); la_w(0x3E0, 3); la_w(0x320, 0x10000 | 0xF0);
    { u64 a, b; u32 n; la_w(0x380, 0xffffffff); a = rdtsc_(); while ((b = rdtsc_()) - a < tsc_ms()); n = 0xffffffff - la_r(0x390); la_w(0x380, 0); la_w(0x320, 0xF0); l->ratio = n ? (u32)((b - a + n / 2) / n) : 16; if (!l->ratio) l->ratio = 1; } return 1;
}
/* always when a job on this thread has ended, also after a crash (smp.c) */
void box_off(void) {
    int id = thread_id(); Lock *l = &locks[id]; if (!id || !l->on) return; l->on = 0; la_w(0x380, 0); la_w(0x320, l->lapic[0]); la_w(0x3E0, l->lapic[2]); la_w(0x350, l->lapic[3]); la_w(0xF0, l->lapic[1]);
    if (l->mask) xsetbv_(l->xcr0 ? l->xcr0 : 1); cr4_set(l->cr4); wrmsr_(0xC0000080, l->efer); wrmsr_(0xC0000100, 0); wrmsr_(0xC0000101, 0); cr3_set(l->cr3); gdt_back(&l->gdt, (u32)l->oldcs, (u32)l->oldss); fpu_();
}
static void timer(Lock *l, int us) { u64 n = tsc_ms() * us / 1000 / l->ratio; la_w(0x380, n > 0xffffffff ? 0xffffffff : n ? (u32)n : 1); }
static void cross(Lock *l) { ((void (*)(void))(l->high + (bx_go - bx_blob)))(); if (DQ(l, 120) >= 32 && DQ(l, 120) < 256 && DQ(l, 120) != 128) la_w(0xB0, 0); }
/* a segment that a program may load: none, its data, its code, or one of its own that is there. Everything else becomes none */
static u16 seg_ok(Seg *g, u16 s) { int i = s >> 3; return (s & 7) != 3 ? 0 : i >= 4 && i <= 6 ? s : i >= 12 && i <= 14 && g->tls[i - 12] >> 47 & 1 ? s : 0; }
static u64 seg_base(Seg *g, u16 s, u64 b) { u64 d; int i = s >> 3; if (!s) return b; if (i < 12) return 0; d = g->tls[i - 12]; return (d >> 16 & 0xFFFFFF) | (d >> 56) << 24; }
u64 box_addr(void) { return DQ(L_, 272); }                                   /* after a page fault: which address it was about */
/* called with the lock, which is open while the program runs. tid: a program asks for the number of its thread more often than for anything else (Wine, 77000 times a second in a large game), and that
 * answer needs no lock: it goes on at once, for as long as its turn lasts. 0: everything comes back */
int box_tid[65]; u64 rdtsc_(void), tsc_ms(void);
void box_go(Cx *c, void *fpu, u64 *fsbase, u64 *gsbase, Seg *g, Mm *m, int us) {
    if (c->rip >= UTOP) { c->why = 13; c->err = 0; return; }                  /* going back to such an address would be a fault of ours, not of the program */
    Lock *l = L_; u8 *f = l->p + P_DATA + FPU; l->in = m; u64 end = rdtsc_() + (u64)us * tsc_ms() / 1000, left; int tid = us ? box_tid[thread_id()] : 0; lx_unlock();
more: c->cs = c->cs == 0x23 ? 0x23 : 0x33; c->ss = 0x2B; c->rflags = (c->rflags & 0xCD5) | 0x202 | (c->rflags & 0x240100); memcpy(l->p + P_DATA, c, sizeof *c); memcpy(f, fpu, 832); *(u32 *)&DQ(l, 304) = g->on;
    if (g->on) { u16 *q = (u16 *)&DQ(l, 312); q[0] = seg_ok(g, g->ds); q[1] = seg_ok(g, g->es); q[2] = seg_ok(g, g->fs); q[3] = seg_ok(g, g->gs); memcpy(l->p + P_SEG + 96, g->tls, 24); l->tls = 1; DQ(l, 320) = seg_base(g, q[2], *fsbase); DQ(l, 328) = seg_base(g, q[3], *gsbase); }
    else { if (l->tls) memset(l->p + P_SEG + 96, 0, 24), l->tls = 0; if (*fsbase != l->fs) wrmsr_(0xC0000100, l->fs = *fsbase); if (*gsbase != l->gs) wrmsr_(0xC0000101, l->gs = *gsbase); }
   
    m->top[510] = (u64)high_ | 3; DQ(l, 192) = (u64)m->top; if (us) timer(l, us); cross(l); memcpy(c, l->p + P_DATA, sizeof *c); memcpy(fpu, f, 832); if (g->on) { memcpy(&g->ds, &DQ(l, 312), 8); *fsbase = DQ(l, 320); *gsbase = DQ(l, 328); l->fs = l->gs = ~0ULL; }      /* what is in the processor is no longer known: Intel's forget the base with the number, AMD's keep it */
    if (tid && c->why == 256 && c->rax == 186 && (left = rdtsc_()) < end && (us = (int)((end - left) * 1000 / tsc_ms())) > 20) { c->rax = (u64)tid; goto more; }
    l->in = 0; lx_lock();
}
void box_nap(int us) { Lock *l = L_; Cx *c = (Cx *)(l->p + P_DATA); c->rip = l->high + (bx_idle - bx_blob); c->cs = l->k; c->ss = l->k + 8; c->rflags = 2; c->rsp = l->high + P_IST2 - 256; DQ(l, 192) = (u64)l->host; box_fpu(l->p + P_DATA + FPU); timer(l, us); smp_asleep(1); cross(l); smp_asleep(0); }
void box_fpu(void *f) { memset(f, 0, 1024); *(u16 *)f = 0x37F; *(u32 *)((u8 *)f + 24) = 0x1F80; *(u32 *)((u8 *)f + 28) = 0xFFFF; }      /* as a new program finds it */
