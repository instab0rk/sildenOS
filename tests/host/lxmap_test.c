/* The memory of programs (src/kernel/box.c, the part that lx_host.sh cuts out) with a device in it: mapping, protection, fork, a move, munmap in the middle, and that sildenOS neither counts nor reads what is not memory.
 *   tests/host/lxmap_test.sh */
#include "kernel.h"
#include "box.h"
typedef unsigned long ul; void *aligned_alloc(ul, ul); int puts(const char *);
#define ADDR 0x000FFFFFFFFFF000ULL
#define NX (1ULL << 63)
Sys sys; static u64 at_; u64 box_addr(void) { return at_; } void *mmap(void *, ul, int, int, int, long); void *page_alloc(size_t n) { static u64 at = 0x200000000ull; void *p = mmap((void *)at, n, 3, 0x100022, -1, 0); at += (n + 0x1fffff) & ~0x1fffffull; return p == (void *)-1 ? 0 : p; } void page_free(void *p, size_t n) { }      /* below 1 TB, as in a PC */ u64 rdtsc_(void) { return 0; } u64 ticks_ms(void) { return 0; } u64 mem_left(void) { return 1ull << 33; } void pager_need(void) { } void pager_gone(Mm *m) { } void pager_drop(u32 s) { } void pager_share(u32 s) { } int pager_in(Mm *m, Vma *v, u64 a, u64 *t) { return 0; } void mm_quiet(Mm *m) { } u64 node_page(Node *n, u64 i, int make) { return 0; }
static int gone_; void node_put(Node *n) { if (n && !--n->refs) gone_++; }
#include "box_mem.c"
#define MUST(x) do { if (!(x)) printf("WRONG in line %d: %s\n", __LINE__, #x), bad++; } while (0)
int main(void) {
    int bad = 0, i; u64 a, io = 0xf800000000ull, *t, one = 7, used; Mm *m, *c; Node d, d2; u8 *own = aligned_alloc(4096, 8 * 4096); memset(own, 5, 8 * 4096); memset(&d, 0, sizeof d); d.refs = 1; d.kind = N_DEV; d2 = d; pg_new(1); used = pg_used(); m = mm_new();
    a = mm_map(m, 0, 16 * 4096, 3, 1, &d, 0); MUST(a); for (i = 0; i < 16; i++) *mm_pte(m, a + i * 4096, 1) = (io + i * 4096) | 7 | 0x88 | P_DEV | P_IO | NX; MUST(d.refs == 2); MUST(m->pages == 0);
    MUST(!uget(m, &one, a, 8)); MUST(!uput(m, a + 5000, &one, 8)); MUST(mm_fault(m, a, 1, 0)); MUST(!mm_fault(m, a, 0, 1)); MUST(*mm_pte(m, a, 0) == (io | 7 | 0x88 | P_DEV | P_IO | NX));
    MUST(mm_protect(m, a, a + 8192, 1)); t = mm_pte(m, a, 0); MUST((*t & 0xfff) == (5 | 0x88 | P_DEV | P_IO) && (*t & ADDR) == io); MUST(!mm_fault(m, a, 1, 0)); MUST(mm_protect(m, a, a + 8192, 0)); MUST(!(*t & 4)); MUST(!mm_fault(m, a, 0, 0)); MUST(mm_protect(m, a, a + 8192, 3)); MUST((*t & 7) == 7 && *t & P_DEV);
    c = mm_copy(m); MUST(c != 0); t = mm_pte(c, a, 0); MUST(!t || !*t); MUST(!mm_fault(c, a, 0, 0)); MUST((*mm_pte(m, a, 0) & 7) == 7); mm_free(c);
    MUST(mm_unmap(m, a + 4 * 4096, a + 6 * 4096)); MUST(!*mm_pte(m, a + 5 * 4096, 0)); MUST(*mm_pte(m, a + 6 * 4096, 0)); MUST(!mm_at(m, a + 4 * 4096)); MUST(mm_at(m, a + 6 * 4096)); MUST(gone_ == 0);
    { u64 b = mm_map(m, 0, 8 * 4096, 3, 1, &d2, 0); for (i = 0; i < 8; i++) *mm_pte(m, b + i * 4096, 1) = ((u64)own + i * 4096) | 7 | P_DEV | NX; one = 0; MUST(uget(m, &one, b + 8 * 4096 - 8, 8) && one == 0x0505050505050505ull); one = 9; MUST(uput(m, b + 4092, &one, 8)); MUST(*(u64 *)(own + 4092) == 9); *mm_pte(m, b, 0) = (u64)own | 5 | 0x200 | P_DEV | NX; MUST(mm_protect(m, b, b + 4096, 1)); MUST(mm_protect(m, b, b + 4096, 3)); MUST(!(*mm_pte(m, b, 0) & 2)); MUST(!uput(m, b, &one, 8)); }
    { u64 x = mm_map(m, 0, 4096 * 4, 3, 0, 0, 0); one = 3; MUST(uput(m, x, &one, 8)); MUST(m->pages > 0); } node_put(&d); node_put(&d2); MUST(gone_ == 0); mm_free(m); MUST(gone_ == 2); MUST(pg_used() == used); printf("%d pages more than before\n", (int)(pg_used() - used)); puts(bad ? "WRONG" : "ALL PASSED"); return bad != 0; }
