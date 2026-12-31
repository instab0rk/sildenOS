/* Fast screen memory, for the kernel and the boot manager. */
#include "kernel.h"
/* ---- write-combining framebuffer ----
 * The firmware leaves screen memory uncached: every pixel is a separate trip to the graphics chip, so full-screen
 * updates crawl on real hardware. Linux marks it write-combining. We do the same: PAT slot 5 becomes write-combining
 * and the page table entries for the framebuffer (split to 4 KB pages where needed) point at that slot. */
u64 rdmsr_(u32 m); void wrmsr_(u32 m, u64 v); u64 cr0_(void); void cr0_set(u64); u64 cr3_(void); void cr3_set(u64); u64 cr4_(void); void wbinvd_(void); u32 cpuid1d_(void);
asm(".text\n"
".globl rdmsr_\nrdmsr_:\n rdmsr\n shl $32,%rdx\n or %rdx,%rax\n ret\n"
".globl wrmsr_\nwrmsr_:\n mov %rdx,%rax\n shr $32,%rdx\n wrmsr\n ret\n"
".globl cpuid1d_\ncpuid1d_:\n push %rbx\n mov $1,%eax\n xor %ecx,%ecx\n cpuid\n mov %edx,%eax\n pop %rbx\n ret\n"
".globl cr0_\ncr0_:\n mov %cr0,%rax\n ret\n.globl cr0_set\ncr0_set:\n mov %rcx,%cr0\n ret\n"
".globl cr3_\ncr3_:\n mov %cr3,%rax\n ret\n.globl cr3_set\ncr3_set:\n mov %rcx,%cr3\n ret\n"
".globl cr4_\ncr4_:\n mov %cr4,%rax\n ret\n.globl wbinvd_\nwbinvd_:\n wbinvd\n ret\n");
#define PTE_ADDR 0x000FFFFFFFFFF000ULL
/* the tables for smaller pages are asked for before everything stands still: the firmware gives no memory at the level where video_wc() works */
static u64 *tab_[200]; static int ntab;
/* the entry of the page tables that leads to an address, and its level: 1 for 4 KB, 2 for 2 MB. 0: nothing is there. e: all of them on the way, for the log */
int page_walk(u64 a, u64 *e) { u64 *t = (u64 *)(cr3_() & PTE_ADDR), v; int l = cr4_() >> 12 & 1 ? 5 : 4; for (; l >= 1; l--) { v = t[a >> (12 + 9 * (l - 1)) & 511]; if (e) e[l - 1] = v; if (!(v & 1)) return 0; if (l == 1 || v & 0x80) return l; t = (u64 *)(v & PTE_ADDR); } return 0; }
static int wc_page(u64 a, int levels, int on) {
    u64 *t = (u64 *)(cr3_() & PTE_ADDR), *e = 0; int l, shift;
    for (l = levels; l >= 1; l--) {
        shift = 12 + 9 * (l - 1); e = &t[(a >> shift) & 511];
        if (!(*e & 1)) return 0;
        if (l == 1) { *e = (*e & ~(u64)0x98) | (on ? 0x88 : 0x18); return 1; }           /* 4 KB: PAT(7)=1 PCD=0 PWT=1; or not collected any more: PCD=1 PWT=1 */
        if (*e & 0x80) {                                                                /* large page */
            u64 big = (u64)1 << shift, base = *e & PTE_ADDR & ~(big - 1), flags = *e & ~(PTE_ADDR & ~(big - 1)) & ~((u64)1 << 12), *n; int i;
            if (l > 3) return 0;
            if (!ntab) return 0; n = tab_[--ntab];
            for (i = 0; i < 512; i++) {
                u64 sub = base + (u64)i * (big >> 9), pat = *e >> 12 & 1;
                n[i] = l == 2 ? sub | (flags & ~(u64)0x80) | pat << 7 : sub | flags | pat << 12;   /* 2 MB -> 4 KB moves the PAT bit */
            }
            *e = (u64)n | (*e & 0x8000000000000007ULL & ~((u64)1 << 63)) | 0x7 | 0x60;      /* points at the new table: present, writable, user */
        }
        t = (u64 *)(*e & PTE_ADDR);
    }
    return 0;
}
static int wc_do(const u64 *r, int n, int on) {                                 /* r: address and size of each piece */
    u64 pat, cr0, a, old; int i, k, ok = 1, levels = cr4_() >> 12 & 1 ? 5 : 4;
    if (!(cpuid1d_() >> 16 & 1)) return 0;
    for (i = 0; i < n; i++) for (a = r[i * 2] & ~0x1FFFFFULL; a < r[i * 2] + r[i * 2 + 1]; a += 0x200000) for (k = page_walk(a, 0); k > 1 && ntab < 200; k--) if (!(tab_[ntab] = page_alloc(4096))) break; else ntab++;
    old = BS->RaiseTPL(31);
    cr0 = cr0_(); cr0_set(cr0 & ~((u64)1 << 16));                                   /* page tables may be write-protected */
    cr0_set((cr0 & ~((u64)1 << 16)) | 1u << 30); wbinvd_();                         /* caches off while PAT changes (as the manuals say) */
    pat = rdmsr_(0x277); pat = (pat & ~((u64)0xff << 40)) | (u64)0x01 << 40; wrmsr_(0x277, pat);
    wbinvd_(); cr0_set(cr0 & ~((u64)1 << 16));
    for (i = 0; i < n; i++) for (a = r[i * 2] & ~4095ULL; a < r[i * 2] + r[i * 2 + 1]; a += 4096) if (!wc_page(a, levels, on)) ok = 0;
    cr3_set(cr3_()); wbinvd_(); cr0_set(cr0);
    BS->RestoreTPL(old); while (ntab) page_free(tab_[--ntab], 4096);
    for (i = 0; i < n; i++) for (a = r[i * 2] & ~4095ULL; a < r[i * 2] + r[i * 2 + 1]; a += 4096) if (!page_walk(a, 0)) return 0;      /* is all of it still there? */
    return ok;
}
int video_wc(void) { u64 r[10]; int i, n = 0; for (i = 0; i < 5; i++) { fb_range(i, &r[n * 2], &r[n * 2 + 1]); if (r[n * 2]) n++; } return wc_do(r, n, 1); }
/* a picture in the window of the graphics card (show.c); on 0: its place belongs to the driver again, where every access has to arrive by itself and in order */
int wc_range(u64 base, u64 size, int on) { u64 r[2]; r[0] = base; r[1] = size; return wc_do(r, 1, on); }
