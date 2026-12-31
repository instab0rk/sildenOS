/* Pages of programs for Linux go to the swap space (swap.c) when memory gets short, and come back when they are touched.
 *
 * Which: only what belongs to one program alone (private memory that nobody shares after a fork, one user of the page), and has not been used for a while. The processor marks each page that is used; a
 * hand goes round over all programs, takes the mark away, and what has none when the hand comes by again goes out. Files of the image, shared memory and page tables stay. A page of nothing but zeros is
 * given up without writing. One that came back and was not changed keeps its place on the disk: when it goes again, nothing is written.
 *
 * When: pager_need() is called where nobody holds a page in his hands: before a call of a program, and at the start of a page fault. It keeps some pages free, so that whatever happens in between has
 * enough. As long as the firmware has more than low_() left, it gives the pages; only then the hand moves.
 *
 * Who: everything here belongs to whoever has the lock of lx.c, on any core; but only the main core may touch the disk. Between the two are buffers, each with a state that only one side changes at a time:
 * out: filled (encrypted) by a helper, written by main, free again. As long as one is not written, its pages are read from it. in: a thread that needs a page asks for the 64 KB around it and goes to sleep,
 * without the lock; main reads and wakes a helper, and the thread touches the page again. Only in the middle of a call that cannot be left, the helper itself waits for main, as it does for files. */
#include "lx.h"
#include "swap.h"
enum { NOUT = 12, NIN = 32, WIN = 16, RUN = 8, RES = 640, GOAL = 1536, PACK = 256 }; enum { B_FREE, B_ASKED, B_BUSY, B_DONE, B_BAD };      /* RES: so many pages have to be free (2.5 MB), GOAL: so many are made. RUN: so many windows are read at once */
typedef struct { volatile int state; u32 seq, n, slot[PACK]; u8 *d; } Out;
typedef struct { volatile int state; u32 seq, base, gen[WIN]; u64 at; u8 *d; } In;      /* base: the first slot. gen: what was on the disk when it was asked; 0: nothing worth reading */
static Out out_[NOUT]; static In in_[NIN + 1]; static u8 *where_; static u32 seq_, next_; static Mm *hm; static u64 ha; volatile int pager_work, pager_here; int pager_wait; static u8 *mem_, *run_; static u32 last_[4], nlast_; static u64 rest_; static int dry_; u32 pager_n[8];      /* where_: which out buffer has the newest state of a slot. The last in_ is for reading at once. next_: where to look for a free slot. hm, ha: the hand. last_: the windows that were asked for last, to see who reads one after the other */
int xchg_(volatile int *p, int v); int xadd_(volatile int *p, int v); int on_main(int (*fn)(void *), void *arg); void lx_lock(void), lx_unlock(void), lx_nudge(void); int thread_id(void); u64 rdtsc_(void); void pause_(void); void smp_serve(void);
#define ADDR 0x000FFFFFFFFFF000ULL
#define NX (1ULL << 63)
static u64 low_(void) { u64 l = sys.mem_total / 14; return l < 256ULL << 20 ? 256ULL << 20 : l; }      /* stays with the firmware: sildenOS itself needs room, and Firefox thinks that memory is short when less than 5% are free */
u64 mem_low(void) { return low_(); }

int pager_start(void) {
    u32 i; if (!mem_ && !(mem_ = page_alloc((NOUT * PACK + (NIN + 1 + RUN) * WIN) * 4096))) return 0; if (!(where_ = page_alloc((u64)sw.n * PIECE_SLOTS))) return 0; memset(where_, 0, (u64)sw.n * PIECE_SLOTS); memset(out_, 0, sizeof out_); memset(in_, 0, sizeof in_); next_ = 0; pager_work = pager_here = 0;
    for (i = 0; i < NOUT; i++) out_[i].d = mem_ + i * PACK * 4096; for (i = 0; i <= NIN; i++) in_[i].d = mem_ + (NOUT * PACK + i * WIN) * 4096; run_ = in_[NIN].d + WIN * 4096; memset(last_, 255, sizeof last_); return 1;
}
void pager_free(void) { if (where_) page_free(where_, (u64)sw.n * PIECE_SLOTS); where_ = 0; if (mem_) page_free(mem_, (NOUT * PACK + (NIN + 1 + RUN) * WIN) * 4096); mem_ = 0; }

/* ---- slots ---- */
static u32 slot_new(void) { u32 n = sw.lim * PIECE_SLOTS, i; if (sw.used >= n) return ~0u; for (i = 0; i < n; i++) { u32 s = next_ + i; if (s >= n) s -= n; if (s < n && !sw.refs[s]) { next_ = s + 1 == n ? 0 : s + 1; sw.refs[s] = 1; sw.used++; return s; } } return ~0u; }
void pager_drop(u32 s) { if (sw.refs && sw.refs[s] && !--sw.refs[s]) sw.used--; }
void pager_share(u32 s) { sw.refs[s]++; }

/* ---- main: the disk ---- */
static void out_write(Out *o) {
    u32 i, k; int ok = 1; for (i = 0; i < o->n && ok; i = k) { for (k = i + 1; k < o->n && o->slot[k] == o->slot[k - 1] + 1 && o->slot[k] % PIECE_SLOTS; k++); ok = swap_io(o->slot[i], k - i, o->d + (u64)i * 4096, 1); if (ok) sw.out += k - i; }
    if (!ok) sw.bad = 1, klog("swap: the disk does not take it; what has gone out stays in memory\n"); o->state = ok ? B_DONE : B_BAD;      /* a bad one keeps its pages until nobody needs them */
}
static void in_read(In *b) { b->state = swap_io(b->base, WIN, b->d, 0) ? B_DONE : B_BAD; }
/* one that waits, and those that lie behind it on the disk, at once */
static int in_reads(int i) {
    In *r[RUN]; u32 n = 1, j; int k; r[0] = &in_[i]; while (n < RUN && (r[0]->base + n * WIN) % PIECE_SLOTS) { for (k = 0; k < NIN && (in_[k].state != B_ASKED || in_[k].base != r[0]->base + n * WIN); k++); if (k == NIN) break; r[n++] = &in_[k]; }
    for (j = 0; j < n; j++) r[j]->state = B_BUSY; xadd_(&pager_work, -(int)n); sw.in += n * WIN; if (n == 1 || !swap_io(r[0]->base, n * WIN, run_, 0)) { for (j = 0; j < n; j++) in_read(r[j]); return n; } for (j = 0; j < n; j++) memcpy(r[j]->d, run_ + j * WIN * 4096, WIN * 4096), r[j]->state = B_DONE; return n;
}
/* what waits: first those who read, because somebody sleeps until then; of the others one at a time, in their order: a slot may be in two of them */
void pager_main(void) {
    static int in; int i, k, any, t = 0; if (in || !pager_work || !sw.on) return; in = 1;
    do { any = 0; for (i = 0; i < NIN; i++) if (in_[i].state == B_ASKED) in_reads(i), any = 1; if (any) { xchg_(&pager_here, 1); lx_nudge(); } } while (any && ++t < 4);      /* not for ever: main has other things to do as well */
    for (k = -1, i = 0; i < NOUT; i++) if (out_[i].state == B_ASKED && (k < 0 || (int)(out_[i].seq - out_[k].seq) < 0)) k = i; if (k >= 0) { out_[k].state = B_BUSY; xadd_(&pager_work, -1); out_write(&out_[k]); } in = 0;
}
static int do_flush(void *x) { int i, k; for (;;) {      /* x: only the oldest */
        for (k = -1, i = 0; i < NOUT; i++) if (out_[i].state == B_ASKED && (k < 0 || (int)(out_[i].seq - out_[k].seq) < 0)) k = i; if (k < 0) return 1; out_[k].state = B_BUSY; xadd_(&pager_work, -1); out_write(&out_[k]); if (x) return 1; } }
static int do_read(void *x) { In *b = x; in_read(b); sw.in += WIN; return b->state == B_DONE; }
static void ask_main(void) { xadd_(&pager_work, 1); xadd_((volatile int *)&lx_work, 1); }

/* ---- out ---- */
static void out_free(int i) { Out *o = &out_[i]; u32 k; for (k = 0; k < o->n; k++) if (where_[o->slot[k]] == i + 1) where_[o->slot[k]] = 0; o->n = 0; o->state = B_FREE; }
static int out_get(void) {
    int i, t; if (sw.bad) return -1; for (t = 0; t < 2; t++) { int k = -1; for (i = 0; i < NOUT; i++) { if (out_[i].state == B_FREE) return i; if (out_[i].state == B_DONE && (k < 0 || (int)(out_[i].seq - out_[k].seq) < 0)) k = i; } if (k >= 0) { out_free(k); return k; } pager_n[5]++; on_main(do_flush, (void *)1); if (sw.bad) return -1; } return -1;
}
static int blank(const void *p) { const u64 *q = p; int i; for (i = 0; i < 512; i++) if (q[i]) return 0; return 1; }
/* the next page tables' last level at or behind a, inside of e. 0: none. *a: where that is */
static u64 *leaf(Mm *m, u64 *at, u64 e) { u64 a = *at; while (a < e) { u64 *t = m->top; int s; for (s = 39; s > 12; s -= 9) { u64 x = t[a >> s & 511]; if (!x) { a = (a | ((1ull << s) - 1)) + 1; break; } t = (u64 *)(x & ADDR); } if (s == 12) { *at = a; return t; } } *at = e; return 0; }
/* want pages out of the programs, or as many as there are. most: so many are looked at. The number that became free. dry_: more is not to be had, however long one looks */
static u32 pager_out(u32 want, u32 most) {
    static u64 *pick[PACK]; static u8 filed[PACK]; u32 got = 0, seen = 0; int laps = 0, cur_o = -1, full = 0; dry_ = 0;
    while (got < want && seen < most && laps < 3 && !full && !sw.bad) {
        u32 n = 0, i; Mm *m = hm; int k; if (!m) { if (!(m = hm = mm_first)) { dry_ = 1; return got; } ha = 0; }
        /* the hand moves on through this program until it has a pack */
        for (k = mm_after(m, ha); n < PACK && seen < most; ) {
            Vma *v; u64 a, *t; if (k >= m->nv) { ha = UTOP; break; } v = &m->v[k]; if (ha < v->s) ha = v->s; if (v->flags & 1) { ha = v->e; k++; continue; } a = ha; if (!(t = leaf(m, &a, v->e))) { ha = v->e; k++; continue; }
            do { u64 *q = &t[a >> 12 & 511]; a += 4096; seen++; if (!(*q & 1) || pg_refs(*q & ADDR) != 1) continue; if (*q & 0x20) *q &= ~0x20ULL; else filed[n] = v->node != 0, pick[n++] = q; } while (a < v->e && a >> 12 & 511 && n < PACK); ha = a; if (ha >= v->e) k++;
        }
        if (n) { mm_out(m);                                                   /* nobody runs in there any more, and who comes back finds the new tables */
            for (i = 0; i < n; i++) { u64 *q = pick[i], p = *q & ADDR; u32 s = pg_slot(p); if (*q & 0x20) continue; if (s && *q & 0x40) pg_slot_set(p, 0), pager_drop(s - 1), s = 0;      /* changed since it came back */
                if (s) { pg_slot_set(p, 0); *q = SWAPPED(s - 1); pg_free(p); got++; pager_n[1]++; continue; } if (!filed[i] && blank((void *)p)) { *q = 0; pg_free(p); got++; pager_n[2]++; continue; }
                if (cur_o < 0 && (cur_o = out_get()) < 0) { full = 1; break; } if ((s = slot_new()) == ~0u) { full = 1; pager_n[6]++; break; }
                { Out *o = &out_[cur_o]; swap_seal(s, (void *)p, o->d + (u64)o->n * 4096); o->slot[o->n++] = s; where_[s] = (u8)(cur_o + 1); *q = SWAPPED(s); pg_free(p); got++; pager_n[0]++; if (o->n == PACK) o->seq = ++seq_, o->state = B_ASKED, ask_main(), cur_o = -1; } } }
        if (ha >= UTOP) { hm = m->nx; ha = 0; if (!hm) laps++; }
    }
    if (cur_o >= 0) { Out *o = &out_[cur_o]; if (o->n) o->seq = ++seq_, o->state = B_ASKED, ask_main(); else o->state = B_FREE; } dry_ = full || laps >= 3; return got;
}
void pager_gone(Mm *m) { if (hm == m) hm = m->nx, ha = 0; }
void pager_need(void) {
    u32 have = pg_left(), got; if (have >= RES) return; if (mem_left() > low_() + (68ULL << 20) || pg_spare()) { pg_more(); return; } if (!sw.on || sw.bad || !sw.lim || (rest_ && now_ns() < rest_)) return; rest_ = 0;
    { u64 t = rdtsc_(); got = pager_out(GOAL - have, have > RES / 2 ? 1 << 15 : ~0u); pager_n[3] += got; t = (rdtsc_() - t) * 1000 / tsc_ms(); if (t > pager_n[7]) pager_n[7] = (u32)t; if (dry_ && got < 64) rest_ = now_ns() + 50000000; }      /* nothing more to be had, or the swap space is full: not again at every call. The firmware gives the rest */
}
void pager_reset(void) { int i; if (!sw.on) return; on_main(do_flush, 0); for (i = 0; i < NOUT; i++) if (out_[i].state != B_BAD) out_free(i); for (i = 0; i <= NIN; i++) while (in_[i].state == B_ASKED || in_[i].state == B_BUSY) pause_(); hm = 0; ha = rest_ = 0; memset(sw.refs, 0, (u64)sw.lim * PIECE_SLOTS * 2); sw.used = 0; pager_here = 0; }      /* a new world begins, perhaps after a crash: nothing of the last one is left */

/* ---- in ---- */
/* where slot s can be read from now: an out buffer that has it still, or an in buffer. 0: nowhere */
static u8 *here_(u32 s) { int i; if (where_[s]) { Out *o = &out_[where_[s] - 1]; u32 k; for (k = o->n; k--; ) if (o->slot[k] == s) return o->d + (u64)k * 4096; } for (i = 0; i <= NIN; i++) if (in_[i].state == B_DONE && in_[i].base == (s & ~(WIN - 1u)) && in_[i].gen[s % WIN] == sw.gen[s]) return in_[i].d + (u64)(s % WIN) * 4096; return 0; }
static void in_for(In *b, u32 s) { int i; b->base = s & ~(WIN - 1u); b->seq = ++seq_; b->at = now_ns(); for (i = 0; i < WIN; i++) b->gen[i] = where_[b->base + i] || !sw.refs[b->base + i] ? 0 : sw.gen[b->base + i]; }
int pager_come(u64 key) { In *b = &in_[key >> 8]; return (key & 255) == 2 && b->state != B_ASKED && b->state != B_BUSY; }      /* is there what a thread with this key waits for? */
/* one page: into a page of its own. 0: it could not be read, or no memory */
static int bring(Mm *m, Vma *v, u64 *t, u32 s, const u8 *from, int used) {
    u64 p = pg_new(0); if (!p) return 0; if (!swap_unseal(s, from, (void *)p)) { pg_free(p); return -1; }
    if (sw.refs[s] == 1 && sw.used < sw.lim * PIECE_SLOTS / 4 * 3) pg_slot_set(p, s + 1); else pager_drop(s); *t = p | (v->prot ? 5 : 1) | (v->prot & 4 ? 0 : NX) | (v->prot & 2 ? 2 : 0) | (used ? 0x20 : 0); m->pages++; pager_n[4]++; return 1;
}
/* who asks for one window after the other gets the next ones as well, as far as buffers are free */
static void ahead(u32 w, u64 n) {
    int i, k, j; for (i = 0; i < 4 && last_[i] != w - WIN; i++); if (i == 4) { last_[nlast_++ & 3] = w; return; }
    for (j = 1; j < RUN; j++) { u32 x = w + WIN; In *b = 0; if (x >= sw.lim * PIECE_SLOTS || !sw.refs[x] || where_[x]) break; for (k = 0; k < NIN; k++) if (in_[k].base == x && in_[k].state != B_FREE && in_[k].gen[0] == sw.gen[x]) break; if (k == NIN) { for (k = 0; k < NIN && !b; k++) if (in_[k].state == B_FREE || (in_[k].state == B_DONE && n - in_[k].at > 30000000)) b = &in_[k]; if (!b) break; in_for(b, x); b->state = B_ASKED; ask_main(); } w = x; }
    last_[i] = w;
}
/* the page at a is in the swap space; t: its place in the page tables. 0: it cannot be had, 1: it is here, 2: the thread has to sleep, *key says for what (only with pager_wait) */
u64 pager_key; int pager_in(Mm *m, Vma *v, u64 a, u64 *t) {
    u32 s = SLOT_OF(*t); u8 *f; int i, r, k = -1, now_ = !pager_wait; u64 x;
    for (k = 0; k < NIN; k++) if (in_[k].state == B_BAD) { if (in_[k].base == (s & ~(WIN - 1u))) now_ = 1; in_[k].state = B_FREE; }      /* that did not work: once more, and then it is final */
    for (i = 0; ; i++) {
        if (!(f = here_(s))) { u64 n = now_ns(); In *b = 0; if (!now_) { for (k = 0; k < NIN; k++) if ((in_[k].state == B_ASKED || in_[k].state == B_BUSY) && in_[k].base == (s & ~(WIN - 1u)) && in_[k].gen[s % WIN] == sw.gen[s]) { pager_key = 2 | (u64)k << 8; return 2; }
                for (k = 0; k < NIN; k++) { In *c = &in_[k]; if (c->state == B_FREE) { b = c; break; } if (c->state == B_DONE && n - c->at > 30000000 && (!b || c->at < b->at)) b = c; } if (b) { in_for(b, s); b->state = B_ASKED; ask_main(); pager_key = 2 | (u64)(b - in_) << 8; ahead(b->base, n); return 2; } }
            b = &in_[NIN]; in_for(b, s); if (!on_main(do_read, b)) { klog("swap: slot %u cannot be read\n", s); return 0; } f = b->d + (u64)(s % WIN) * 4096; }
        if ((r = bring(m, v, t, s, f, 1)) >= 0) break; if (i) { klog("swap: what comes back from slot %u is not what went there\n", s); return 0; } for (k = 0; k <= NIN; k++) if (in_[k].state == B_DONE && in_[k].base == (s & ~(WIN - 1u))) in_[k].state = B_FREE; now_ = 1;      /* once more from the disk */
    }
    if (!r) return 0; if (sw.used >= sw.lim * PIECE_SLOTS / 4 * 3 || pg_left() < RES / 2) return 1;
    /* what went out together was side by side, and will be wanted together: its neighbours, as far as they have come along. They have no mark, so what nobody uses goes again without writing */
    for (x = a & ~(u64)0xFFFF; x < (a | 0xFFFF); x += 4096) { u64 *q = t - (a >> 12 & 511) + (x >> 12 & 511); u32 z; if (x < v->s || x >= v->e || *q & 1 || !IS_SWAPPED(*q)) continue; z = SLOT_OF(*q); if ((z & ~(WIN - 1u)) == (s & ~(WIN - 1u)) && (f = here_(z))) bring(m, v, q, z, f, 0); }
    for (k = 0; k < NIN; k++) if (in_[k].state == B_DONE && in_[k].base == (s & ~(WIN - 1u))) in_[k].at = 0; return 1;      /* used: the next one may have the buffer */
}

/* ---- main: all of it back into memory, before the swap space is closed. In slices, so that programs go on meanwhile ---- */
int pager_back(char *why, int n) {
    int laps, k = 0, bad = 0; lx_lock(); if (sw.used && (u64)sw.used * 4096 + (low_() >> 1) > mem_left() + pg_spare() + (u64)pg_left() * 4096) { snprintf(why, n, "%d MB of Firefox and other programs are in there, and the memory has no room for them. Close some and try again", (int)(sw.used >> 8)); lx_unlock(); return 0; }
    sw.lim = 0;                                                               /* from now on nothing goes out: there is no slot */
    for (laps = 0; laps < 4 && !bad; laps++) {                                /* more than once: a program may have started another one, or moved its memory, while the lock was open */
        for (hm = mm_first, ha = 0; hm && !bad; ) {
            Mm *m = hm; int i = mm_after(m, ha); Vma *v; u64 *t; if (i >= m->nv) { hm = m->nx; ha = 0; continue; } v = &m->v[i]; if (ha < v->s) ha = v->s; if (v->flags & 1 || !(t = leaf(m, &ha, v->e))) { ha = v->e; continue; }
            do { u64 *q = &t[ha >> 12 & 511], p = *q & ADDR; u32 s; u8 *f; ha += 4096; if (*q & 1) { if ((s = pg_slot(p))) pg_slot_set(p, 0), pager_drop(s - 1); continue; } if (!IS_SWAPPED(*q)) continue; s = SLOT_OF(*q);
                if (!(f = here_(s))) { In *b = &in_[NIN]; in_for(b, s); if (do_read(b)) f = b->d + (u64)(s % WIN) * 4096; } if (!f || bring(m, v, q, s, f, 0) <= 0) bad = 1; else k++; } while (!bad && ha < v->e && ha >> 12 & 511);
            if (k >= 512) { k = 0; lx_unlock(); smp_serve(); lx_lock(); } } if (!sw.used) break; }
    if (!bad) pg_slots_clear(); if (bad || sw.used) { sw.lim = sw.n; snprintf(why, n, "Not everything could be read back; see log"); lx_unlock(); return 0; }
    do_flush(0); hm = 0; ha = 0; sw.on = 0; lx_unlock(); return 1;
}
