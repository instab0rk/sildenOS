/* The devices of the pretended PC in vm.c: virtio over memory-mapped registers (the OASIS standard, version 1.2), which Linux has drivers for.
 *
 * A device has queues in Linux's memory: Linux puts requests in, writes "look" into a register, and gets an interrupt when they are done. The
 * registers are answered on the core that asked; all the work is done by the main core, in vmdev_poll(), since the firmware's
 * functions (files, network) may only be called there. */
#include "vm.h"
#include "net.h"
#include "pass.h"
enum { BALLOON, ROOT, DATA, NET, KEYS, PTR, GPU, RNG, SHARE, SOUND, GAMES, SWAPD = GAMES + 4, ND };      /* GAMES: drives of this PC that Steam finds games on, only to read. SWAPD: a part of the swap space (swap.c) */
u8 *share_in(void); u8 *share_ask(u32 n, u32 room, u32 *len); void share_end(void);
static const u8 id_[ND] = { 5, 2, 2, 1, 18, 18, 16, 4, 9, 25, 2, 2, 2, 2, 2 }, irq_[ND] = { 5, 9, 10, 11, 12, 14, 3, 6, 15, 7, 13, 13, 13, 13, 13 }, nq_[ND] = { 3, 1, 1, 2, 2, 2, 2, 1, 1, 4, 1, 1, 1, 1, 1 };
u64 swap_vm_open(void); void swap_vm_close(void); int swap_vm_rw(u64 p, u8 *b, u64 n, int write); void swap_vm_took(u64 t); static u32 grab(volatile u32 *p);
typedef struct { u32 num, ready; u64 desc, avail, used; u16 last, done; } Q;
typedef struct { u32 on, status, fsel, dsel, qsel, gen; volatile u32 isr, kick; u64 drv; Q q[4]; u8 cfg[256]; int sel, sub; } Dev;
static Dev dev[ND]; static int running, scrw, scrh; static volatile int ilock;
typedef struct { u8 *p; u32 n; int w; } Seg;                                 /* a piece of a request; w: Linux wants something written there */
int xchg_(volatile int *p, int v); void pause_(void); u64 rdtsc_(void); void or_(volatile u32 *p, u32 v);

static u64 offered(int i) { u64 f = 1ull << 32; if (i == BALLOON) f |= 1 << 5; if (i == ROOT) f |= 1 << 5 | 1 << 6 | 1 << 2; if (i == DATA) f |= 1 << 6 | 1 << 9 | 1 << 2; if (i == NET) f |= 1 << 5 | 1 << 16; if (i == SHARE) f |= 1; if (i == SWAPD) f |= 1 << 6 | 1 << 2; else if (i >= GAMES) f |= 1 << 5 | 1 << 6 | 1 << 2; return f; }
/* the line of a device; those that share one are quiet when none of them has anything to say. With ilock */
static void line_off(int i) { int k; for (k = GAMES; i >= GAMES && k < ND; k++) if (dev[k].isr) return; vm_line(irq_[i], 0); }
static void interrupt(int i, u32 why) { while (xchg_(&ilock, 1)) pause_(); dev[i].isr |= why; vm_line(irq_[i], 1); ilock = 0; }
/* ---- the registers ---- */
static void input_cfg(int i);
void vmdev_mmio(u64 a, int write, int size, u32 *v) {
    u32 r = (u32)(a - VM_MMIO), i = r >> 9; Dev *d; Q *q; r &= 511; if (i >= ND || !dev[i].on) { if (!write) *v = 0; return; } d = &dev[i]; q = d->qsel < nq_[i] ? &d->q[d->qsel] : 0;
    if (r >= 0x100) { r -= 0x100; if (r + size > 256) return; if (!write) { *v = 0; memcpy(v, d->cfg + r, size); return; } if (id_[i] == 18 && r < 2) { d->cfg[r] = (u8)*v; input_cfg(i); } else if (i == GPU && r == 4) *(u32 *)d->cfg &= ~*v; return; }
    if (!write) switch (r) {
        case 0: *v = 0x74726976; return; case 4: *v = 2; return; case 8: *v = id_[i]; return; case 12: *v = 0x444C4953; return; case 0x10: *v = (u32)(offered(i) >> (d->fsel ? 32 : 0)); if (d->fsel > 1) *v = 0; return;
        case 0x34: *v = q ? 256 : 0; return; case 0x44: *v = q ? q->ready : 0; return; case 0x60: *v = d->isr; return; case 0x70: *v = d->status; return; case 0xFC: *v = d->gen; return; case 0xB0: case 0xB4: case 0xB8: case 0xBC: *v = 0xffffffff; return; default: *v = 0; return; }
    switch (r) {
    case 0x14: d->fsel = *v; return; case 0x24: d->dsel = *v; return; case 0x20: if (d->dsel < 2) d->drv = (d->drv & ~(0xffffffffULL << d->dsel * 32)) | (u64)*v << d->dsel * 32; return; case 0x30: d->qsel = *v; return;
    case 0x50: if (*v < 4) { or_(&d->kick, 1u << *v); or_(&vm_work, 0); { static volatile int l; while (xchg_(&l, 1)) pause_(); vm_work++; l = 0; } } return;
    case 0x64: { int none; while (xchg_(&ilock, 1)) pause_(); d->isr &= ~*v; none = !d->isr; if (none) line_off(i); ilock = 0; return; }
    case 0x70: d->status = *v; if (!*v) { u32 k; for (k = 0; k < 4; k++) memset(&d->q[k], 0, sizeof(Q)); d->isr = d->kick = 0; d->drv = 0; line_off(i); } return; }
    if (!q) return;
    switch (r) { case 0x38: q->num = *v && *v <= 256 && !(*v & (*v - 1)) ? *v : 0; return; case 0x44: q->ready = q->num ? *v & 1 : 0; q->last = q->done = 0; return;
    case 0x80: *(u32 *)&q->desc = *v; return; case 0x84: ((u32 *)&q->desc)[1] = *v; return; case 0x90: *(u32 *)&q->avail = *v; return; case 0x94: ((u32 *)&q->avail)[1] = *v; return; case 0xA0: *(u32 *)&q->used = *v; return; case 0xA4: ((u32 *)&q->used)[1] = *v; return; }
}
/* ---- the queues ---- */
/* the next request: its pieces in s, their number, or -1 when there is none. *head: its name for put_() */
static int take(Q *q, Seg *s, int max, int *head) {
    u16 *av; u32 i, n = 0, hops = 0; u8 *t; if (!q->ready || !(av = (u16 *)vm_mem(q->avail)) || q->last == *(volatile u16 *)(av + 1)) return -1;
    i = *head = av[2 + (q->last++ & (q->num - 1))]; t = vm_mem(q->desc); if (!t || i >= q->num) return 0;
    for (;;) { u8 *e = t + i * 16; u64 a = *(u64 *)e; u32 l = *(u32 *)(e + 8); int f = *(u16 *)(e + 12);
        while (l && (int)n < max) { u32 k = 0x200000 - (u32)(a & 0x1fffff); u8 *p; if (k > l) k = l; if (!(p = vm_mem(a))) return n; if (n && s[n - 1].p + s[n - 1].n == p && s[n - 1].w == (f >> 1 & 1)) s[n - 1].n += k; else s[n].p = p, s[n].n = k, s[n++].w = f >> 1 & 1; a += k; l -= k; }
        if (!(f & 1) || ++hops >= q->num) break; i = *(u16 *)(e + 14); if (i >= q->num) break; }
    return n;
}
static void done(int i, int k, int head, u32 len) { Q *q = &dev[i].q[k]; u8 *u = vm_mem(q->used); u16 x; if (!u) return; x = q->done++ & (q->num - 1); *(u32 *)(u + 4 + x * 8) = head; *(u32 *)(u + 8 + x * 8) = len; *(volatile u16 *)(u + 2) = q->done; { static volatile int all_written; xchg_(&all_written, 0); }      /* before the flag is read: else both sides could miss each other */
    if (!(*(volatile u16 *)vm_mem(q->avail) & 1)) interrupt(i, 1); }
static u32 gather(Seg *s, int n, int w, void *d, u32 at, u32 len) { u32 got = 0; int i; for (i = 0; i < n && got < len; i++) { u32 k; if (s[i].w != w) continue; if (at >= s[i].n) { at -= s[i].n; continue; } k = s[i].n - at; if (k > len - got) k = len - got; if (w) memcpy(s[i].p + at, (u8 *)d + got, k); else memcpy((u8 *)d + got, s[i].p + at, k); got += k; at = 0; } return got; }

/* ---- disks: files of ours. The second one only takes the room that is used: pieces of 1 MB, found through a table at its start ---- */
enum { PIECE = 1 << 20 }; extern int steam_on; static u32 pieces_ = 4096;      /* how large it looks to Linux: 4 GB, for Steam 128 GB (steam_on) */
static EFI_FILE *file[2]; static u32 *table; static u32 npiece; static u64 pos[2];
EFI_FILE *file_open(const char *path, int write);
static int at(int k, u64 p) { if (pos[k] == p) return 1; pos[k] = ~0ULL; if (EFI_ERR(file[k]->SetPosition(file[k], p))) return 0; pos[k] = p; return 1; }
int vm_disk_bad;                                                               /* so often the disk did not do it */
static int rw1(int k, u64 p, u8 *b, u64 n, int write) { u64 l = n; EFI_STATUS r; if (!at(k, p)) { klog("vm: disk %d: no position %llx\n", k, p); return 0; } pos[k] = ~0ULL; { u64 t0 = ticks_ms(); r = file_rw(file[k], &l, b, write); if (EFI_ERR(r) || ticks_ms() - t0 > 700) klog("vm: disk %d %s %x at %llx, %d of %d bytes, %d ms, buffer %llx\n", k, write ? "write" : "read", (unsigned)r, p, (int)l, (int)n, (int)(ticks_ms() - t0), (u64)b); } if (EFI_ERR(r)) { vm_disk_bad++; return 0; } if (l < n) { if (write) return 0; memset(b + l, 0, n - l); } pos[k] = l == n ? p + n : ~0ULL; return 1; }
int fat_map(int m, const char *path); void fat_unmap(int m); void fat_take(int m, int from); u64 fat_size(int m); int fat_read(int m, u64 p, void *to, u64 n); int fat_write(int m, u64 p, void *from, u64 n); int fat_sync(int m); int fat_own(int m, u64 p, u64 n, u64 *l); extern char file_locked[2][64];
/* own: what Linux writes goes straight to its place on the disk (fatmap.c), not through the firmware's file system. by_fw: except for these, not written back yet */
static int own, by_fw; u64 ticks_us(void);
static int rw_file(int k, u64 p, u8 *b, u64 n, int write) {
    while (n) { u64 l = n; int i, ok = 0, d = k == 1 && own && fat_own(1, p, n, &l);
        for (i = 0; i < 4 && !ok; i++) { if (i) BS->Stall(10000 << i); ok = d ? write ? fat_write(1, p, b, l) : fat_read(1, p, b, l) : rw1(k, p, b, l, write); } if (!ok) return 0;          /* a disk may have a bad moment; to Linux an error is final */
        if (write && !d) by_fw = 1; p += l; b += l; n -= l; } return 1; }
/* What Linux reads is kept in memory, in blocks of 256 KB, also after it has ended. A start of Firefox is thousands of small reads all over two large
 * files, and the firmware is slow at those: it looks for every place from the start of the file. Writing goes to the disk at once, as before.
 * The memory is given back, the block not used for longest first, when something else needs it (page_alloc in cpu.c).
 * What Linux writes goes into these blocks too, and from there to the disk a little later, from the start of the file to its end, a few milliseconds at a time
 * (put_out). One by one and all over the file, every write would let the firmware look for its place again, and the whole PC waits for the firmware. Linux
 * says when something has to be on the disk for certain (flush): the answer to that comes when it is */
enum { CB = 1 << 18, NCH = 1024, NCB = 2048 };
typedef struct Blk { struct Blk *next; u8 *m; u32 no, used; int k; u32 lo, hi, born; u64 at; } Blk;      /* lo to hi: not on the disk yet (hi 0: nothing); born: since which write */
static int ndirty, wbad; static u32 dseq, swept; static u64 fend, st_worst; static Blk blk[NCB]; static Blk *chain[NCH]; static int ncb; static u32 ctime_; static u32 st_n[2], st_miss; static u64 st_b, st_ms; static struct { u64 size; u8 mod[16]; } same[2];
#define CH(k, no) (((no) * 2 + (k)) & (NCH - 1))
u64 disk_cached(void) { return (u64)ncb * CB; }
static void blk_void(Blk *b) { Blk **q; if (b->k < 0) return; q = &chain[CH(b->k, b->no)]; while (*q && *q != b) q = &(*q)->next; if (*q) *q = b->next; b->k = -1; }      /* worth nothing now, but its memory stays for the next one: the firmware can be slow with memory */
static void blk_drop(Blk *b) { blk_void(b); page_free(b->m, CB); b->m = 0; ncb--; }
static Blk *blk_oldest(void) { int i; Blk *o = 0; for (i = 0; i < NCB; i++) if (blk[i].m) { if (blk[i].hi) continue; if (blk[i].k < 0) return &blk[i]; if (!o || (int)(blk[i].used - o->used) < 0) o = &blk[i]; } return o; }
static Blk *blk_busy;                                                          /* being filled: not to be given away */
int disk_cache_drop(void) { Blk *o = blk_oldest(); if (!o || o == blk_busy) return 0; blk_drop(o); return 1; }
static Blk *blk_find(int k, u32 no) { Blk *b; for (b = chain[CH(k, no)]; b && (b->no != no || b->k != k); b = b->next); if (b) b->used = ++ctime_; return b; }
static u32 st_direct; static u64 st_us;
static int blk_read(int k, u32 no, u8 *m) { u64 t = ticks_us(); int r; if ((!k && fat_read(0, (u64)no * CB, m, CB)) || (k && own && rw_file(1, (u64)no * CB, m, CB, 0))) st_direct++, r = 1; else r = rw_file(k, (u64)no * CB, m, CB, 0); st_us += ticks_us() - t; return r; }
static Blk *blk_load(int k, u32 no) {
    int i, most = (int)(sys.mem_total / 16 / CB); Blk *b = 0; if (most > NCB) most = NCB; if (most < 64) return 0;
    if (ncb && (b = blk_oldest()) && (b->k < 0 || ncb >= most)) blk_void(b); else { u8 *m = page_alloc(CB); if (!m) return 0; for (i = 0; i < NCB && blk[i].m; i++); if (i == NCB) { page_free(m, CB); return 0; } b = &blk[i]; b->m = m; ncb++; }
    b->no = no; b->k = k; b->used = ++ctime_; b->next = chain[CH(k, no)]; chain[CH(k, no)] = b; blk_busy = b; if (k && (u64)no * CB >= fend) memset(b->m, 0, CB), i = 1; else i = blk_read(k, no, b->m); blk_busy = 0; if (!i) { blk_void(b); return 0; } st_miss++; return b;
}
/* A disk can take half a second for something, and the whole PC waits with it. After a slow moment it is left alone twice as long, so keys and the screen have their time however much Linux writes */
static u64 calm; static int held; static u32 st_w, st_f; static u64 st_wus, st_fus, st_fworst, st_gworst; static u32 st_g;
static void took(u64 us, int flush) { if (flush) { st_f++; st_fus += us; if (us > st_fworst) st_fworst = us; } else { st_w++; st_wus += us; if (us > st_worst) st_worst = us; } if (us > 6000) calm = ticks_us() + (us > 500000 ? 1000000 : us * 2); }
static int resting(void) { return calm && ticks_us() < calm; }
static int waiting_(u32 upto) { int i, n = 0; for (i = 0; i < NCB; i++) if (blk[i].hi && (int)(blk[i].born - upto) <= 0) n++; return n; }
/* to the disk with it: what was written up to number upto, for about ms milliseconds. How many blocks are left. Always onwards from where it was, then again from the start */
static int put_out(u32 upto, int ms) {
    u64 t0 = ticks_us(), t = t0;
    for (;;) { int i, left = 0; Blk *b = 0, *f = 0; u64 p; for (i = 0; i < NCB; i++) if (blk[i].hi && (int)(blk[i].born - upto) <= 0) { left++; if (!f || blk[i].no < f->no) f = &blk[i]; if (blk[i].no >= swept && (!b || blk[i].no < b->no)) b = &blk[i]; }
        if (!left || (ms >= 0 && t - t0 > (u64)ms * 1000)) return left; if (!b) b = f; swept = b->no; p = (u64)b->no * CB + b->lo; if (p > fend && f->no < b->no) b = f, swept = b->no, p = (u64)b->no * CB + b->lo;      /* the file grows from its end only */
        if (!rw_file(1, p, b->m + b->lo, b->hi - b->lo, 1)) wbad = 1, klog("vm: %d bytes at %llx are lost\n", (int)(b->hi - b->lo), p); if (p + b->hi - b->lo > fend) fend = p + b->hi - b->lo; b->hi = 0; ndirty--; { u64 n = ticks_us(); took(n - t, 0); t = n; if (ms >= 0 && resting()) return left - 1; } }
}
static void later(Blk *c, u32 o, u32 l) { l += o & 4095; o &= ~4095u; l = (l + 4095) & ~4095u;      /* whole blocks of any disk; the rest of the block is here too */ if (!c->hi) c->lo = o, c->hi = o + l, c->born = ++dseq, c->at = ticks_ms(), ndirty++; else { if (o < c->lo) c->lo = o; if (o + l > c->hi) c->hi = o + l; } }
static int rw(int k, u64 p, u8 *b, u64 n, int write) {
    u64 t0 = ticks_ms(); int ok = 1; st_n[write]++; st_b += n; if (write && ndirty >= 256) put_out(dseq, -1);
    while (n && ok) { u32 no = (u32)(p / CB), o = (u32)(p % CB); u64 l = CB - o; Blk *c; if (l > n) l = n; c = blk_find(k, no);
        if (write) { if (c || (c = blk_load(k, no))) memcpy(c->m + o, b, l), later(c, o, (u32)l); else { put_out(dseq, -1); if ((c = blk_load(k, no))) memcpy(c->m + o, b, l), later(c, o, (u32)l); else ok = 0; } } else if (c || (c = blk_load(k, no))) memcpy(b, c->m + o, l); else ok = rw_file(k, p, b, l, 0);
        p += l; b += l; n -= l; }
    st_ms += ticks_ms() - t0; return ok;
}
void disk_report(const char *when) { klog("disk of Linux, %s: %u reads, %u writes, %d MB; %u times from the disk itself, %u of them directly, in %d ms; %d ms; writes %u, %d ms, longest %d ms; flushes %u, %d ms, longest %d ms; more room %u times, longest %d ms; %d MB kept\n", when, st_n[0], st_n[1], (int)(st_b >> 20), st_miss, st_direct, (int)(st_us / 1000), (int)st_ms, st_w, (int)(st_wus / 1000), (int)(st_worst / 1000), st_f, (int)(st_fus / 1000), (int)(st_fworst / 1000), st_g, (int)(st_gworst / 1000), ncb / 4); }
/* the same file as when it was last closed? Otherwise what is kept of it is worth nothing */
static void file_same(int k, int closing) {
    u64 b[80], l = sizeof b; EFI_FILE_INFO *f = (void *)b; EFI_GUID g = G_FINFO; int i; memset(b, 0, sizeof b); if (!file[k] || EFI_ERR(file[k]->GetInfo(file[k], &g, &l, f))) f->FileSize = 0;
    if (closing) { same[k].size = f->FileSize; memcpy(&same[k].mod, &f->Modify, 16); return; }
    if (f->FileSize && same[k].size == f->FileSize && !memcmp(&same[k].mod, &f->Modify, 16)) return; for (i = 0; i < NCB; i++) if (blk[i].m && blk[i].k == k) blk_void(&blk[i]);
}
static int data_rw(u64 p, u8 *b, u64 n, int write) {
    while (n) { u32 i = (u32)(p / PIECE), o = (u32)(p % PIECE); u64 k = PIECE - o; if (k > n) k = n; if (i >= pieces_) return 0;
        if (!table[i]) { if (!write) { memset(b, 0, k); goto on; } { static u8 *z; u64 np = pieces_ * 4 + (u64)npiece * PIECE; if (!z) z = calloc(1, PIECE); if (!z || !rw(1, np, z, PIECE, 1)) return 0; table[i] = ++npiece; if (!rw(1, i * 4, (u8 *)&table[i], 4, 1)) return 0; } }
        if (!rw(1, pieces_ * 4 + (u64)(table[i] - 1) * PIECE + o, b, k, write)) return 0;
    on: p += k; b += k; n -= k; } return 1;
}
/* a map counts only when it shows the same as the firmware: at the start, in the middle and at the end of the file. For the disk that is written once is
 * enough, and later it would be wrong: the firmware may remember what was there before */
static const char *dataname; static int proved;
static int proof(int m, u64 size) {
    u8 *a = page_alloc(CB), *b = page_alloc(CB); u64 n = size / CB, no; int i, k = m ? 1 : 0, ok = a && b && n;
    for (i = 0; ok && i < 3; i++) { no = i == 0 ? 0 : i == 1 ? n / 2 : n - 1; memset(a, 1, CB); if (!fat_read(m, no * CB, a, CB) || !rw1(k, no * CB, b, CB, 0) || memcmp(a, b, CB)) ok = 0; }
    if (a) page_free(a, CB); if (b) page_free(b, CB); return ok;
}
/* flushes that Linux waits for: the answer comes when everything written before is on the disk */
enum { NFL = 8 }; static struct { u8 *st; int head; u32 upto; } fl[NFL]; static int nfl;
static int full_; enum { AHEAD = 64 << 20 };
/* Room for what is to come, from the firmware, 64 MB ahead: then the file does not have to grow a little with every write. In steps, since the firmware may fill it with zeros. A piece is cleared when it is taken, whatever is there */
static int roomy(void) {
    u64 b[80], l = sizeof b, size, want; EFI_FILE_INFO *f = (void *)b; EFI_GUID g = G_FINFO; u64 t = ticks_us(); if (full_ || !file[1] || (own && fend + AHEAD <= fat_size(1))) return 0;
    if (!own && fat_size(1)) return 0; if (by_fw && EFI_ERR(file[1]->Flush(file[1]))) return 0; by_fw = 0; if (EFI_ERR(file[1]->GetInfo(file[1], &g, &l, f))) { full_ = 1; return 0; } size = f->FileSize;
    if (fend + AHEAD > size) { want = size + (16 << 20); if (want > 0xFFF00000ULL) want = 0xFFF00000ULL; f->FileSize = want; pos[1] = ~0ULL; if (want <= size || EFI_ERR(file[1]->SetInfo(file[1], &g, l, f)) || EFI_ERR(file[1]->Flush(file[1]))) full_ = 1; }
    if (fat_map(2, dataname)) { if (fat_size(2) >= size && (proved || proof(2, fat_size(2)))) proved = own = 1, fat_take(1, 2); } fat_unmap(2); if (!own) full_ = 1; t = ticks_us() - t; took(t, 0); if (t > st_gworst) st_gworst = t; if (st_g++ && !full_) return 1;
    klog("vm: the disk of Linux: %d MB used, room for %d, %s (%d ms)\n", (int)(fend >> 20), (int)(fat_size(1) >> 20), own ? "written directly" : "written by the firmware", (int)(t / 1000)); return 1;
}
static void disk_later(void) {
    if (resting()) return; if (held) held = 0, or_(&dev[DATA].kick, 1); if (roomy()) return;
    if (nfl) { int i, k; if (put_out(fl[0].upto, 3)) return; for (k = 1; k < nfl && !waiting_(fl[k].upto); k++); { u64 t = ticks_us(); if (by_fw || !own ? EFI_ERR(file[1]->Flush(file[1])) : !fat_sync(1)) wbad = 1; by_fw = 0; took(ticks_us() - t, 1); }      /* one answer for all that waited for the same */
        for (i = 0; i < k; i++) *fl[i].st = wbad ? 1 : 0, done(DATA, 0, fl[i].head, 1); wbad = 0; for (i = k; i < nfl; i++) fl[i - k] = fl[i]; nfl -= k; return; }
    if (ndirty) { static u64 at; u64 t = ticks_ms(); int i, old = ndirty > 128; if (t - at < 20) return; at = t; for (i = 0; i < NCB && !old; i++) if (blk[i].hi && t - blk[i].at > 2000) old = 1; if (old) put_out(dseq, 2); }
}
/* a drive with games, as the firmware shows it: there is no way to write in here. Asked for by its handle each time, since a drive can go */
int drive_raw(int i, EFI_HANDLE *h, EFI_BLK **b, char *name); static struct { EFI_HANDLE h; EFI_BLK *b; u32 mid; char name[24]; } raw_[4];
static int raw_read(int i, u64 p, u8 *to, u64 n) {
    static u8 *big; static const EFI_GUID g = G_BLK; EFI_BLK *b = raw_[i].b; u32 ss, al; if (proto(raw_[i].h, g) != (void *)b || !b->Media->Present || b->Media->MediaId != raw_[i].mid) return 0; ss = b->Media->BlockSize; al = b->Media->IoAlign; if (p % ss || p / ss > b->Media->LastBlock || (n + ss - 1) / ss > b->Media->LastBlock + 1 - p / ss) return 0; if (!big && !(big = page_alloc(PIECE))) return 0;
    while (n) { u64 k = n > PIECE ? PIECE : n, w = (k + ss - 1) / ss * ss; int own_ = w == k && (al < 2 || !((u64)to % al)); if (EFI_ERR(b->Read(b, raw_[i].mid, p / ss, w, own_ ? to : big))) { klog("vm: %s: reading %d KB at %d MB failed\n", raw_[i].name, (int)(k >> 10), (int)(p >> 20)); return 0; } if (!own_) memcpy(to, big, k); p += k; to += k; n -= k; } return 1;
}
static int swap_out(Seg *s, int n, u64 p, int write);
static void disk(int i) {
    static Seg s[300]; int n, head, j, more = 0; u32 h[4]; u64 t0 = ticks_ms(), r0 = rdtsc_();
    for (;;) {
        if (i == DATA && (ndirty >= 200 || nfl == NFL)) { if (ndirty >= 200 && !resting()) put_out(dseq, 4); if (resting()) held = 1; else or_(&dev[i].kick, 1); return; }                          /* faster than the disk: it has to wait */
        if (ticks_ms() - t0 >= 5) { or_(&dev[i].kick, 1); return; }                  /* the rest next time: keys and the screen get their turn, however much Linux reads */
        if ((n = take(&dev[i].q[0], s, 300, &head)) < 0) { u64 e = rdtsc_(); if (i == SWAPD) swap_vm_took(e - r0); if (!more) return; for (e += tsc_ms() * 3 / 20; !dev[i].kick && rdtsc_() < e; ) pause_(); if (!grab(&dev[i].kick)) return; more = 0; r0 = rdtsc_(); continue; }      /* who gets a page back from the swap space wants the next one at once: 150 us for that, instead of a whole round of the main core */
        u8 st = 0; u32 wrote = 0, last; u64 p; if (n < 2 || gather(s, n, 0, h, 0, 16) < 16) { done(i, 0, head, 0); continue; } p = *(u64 *)(h + 2) * 512; last = n - 1;
        if (i == SWAPD && h[0] < 2) { more |= !h[0]; st = !swap_out(s, n, p, h[0]); for (j = 0; j < n && !h[0]; j++) if (s[j].w) wrote += s[j].n; if (wrote) wrote--; } else
        if (h[0] == 0 || h[0] == 1) { u32 skip = h[0] ? 16 : 0; for (j = 0; j < n && !st; j++) { u8 *b = s[j].p; u32 l = s[j].n; if (s[j].w != !h[0]) continue; if (skip) { u32 k = skip > l ? l : skip; b += k; l -= k; skip -= k; } if (j == (int)last && !h[0]) l--; if (!l) continue; if (h[0] && i != DATA) st = 1; else if (!(i == ROOT ? rw(0, p, b, l, 0) : i >= GAMES ? raw_read(i - GAMES, p, b, l) : data_rw(p, b, l, h[0]))) st = 1; p += l; if (!h[0]) wrote += l; } }
        else if (h[0] == 4) { if (i == DATA) { fl[nfl].st = &s[last].p[s[last].n - 1]; fl[nfl].head = head; fl[nfl++].upto = dseq; continue; } } else if (h[0] == 8) gather(s, n, 1, i == SWAPD ? "silden-swap\0\0\0\0\0\0\0\0" : i >= GAMES ? raw_[i - GAMES].name : i == ROOT ? "silden-root\0\0\0\0\0\0\0\0" : "silden-data\0\0\0\0\0\0\0\0", 0, 20); else st = 2;
        s[last].p[s[last].n - 1] = st; done(i, 0, head, wrote + 1); }
}

/* the disk for its swap space: whole pages, which are encrypted on the way */
static int swap_out(Seg *s, int n, u64 p, int write) {
    static u8 *b; u32 all = 0, k, at = write ? 16 : 0; int i; if (!b && !(b = page_alloc(PIECE))) return 0; for (i = 0; i < n; i++) if (s[i].w == !write) all += s[i].n; if (all <= 16) return 0; all -= write ? 16 : 1; if (all & 4095) return 0;
    for (; all; all -= k, p += k, at += k) { k = all > PIECE ? PIECE : all; if (write) { if (gather(s, n, 0, b, at, k) != k || !swap_vm_rw(p, b, k, 1)) return 0; } else { if (!swap_vm_rw(p, b, k, 0)) return 0; gather(s, n, 1, b, at, k); } } return 1;
}

/* ---- network: Linux gets a small network of its own (10.77.0.x), and sildenOS is its router. Out: its packets get our address and a port that is kept
 * for them; in: only what belongs to such a port. So the firewall counts for Linux too, and nobody can call it from outside. ---- */
enum { NNAT = 2048, NAT0 = 50000 };
static const u8 mac_us[6] = { 2, 0x53, 0x44, 0, 0, 1 }, mac_vm[6] = { 2, 0x53, 0x44, 0, 0, 2 };
#define IP_US 0x01004D0AU
#define IP_VM 0x02004D0AU
static struct { u32 dst; u16 port, dport; u8 proto, us; u64 t; } nat[NNAT]; static int nnat; u64 vm_rx, vm_tx;
static u16 be(u16 x) { return x << 8 | x >> 8; }
static u32 sum(const void *p, int n, u32 s) { const u8 *b = p; for (; n > 1; n -= 2, b += 2) s += b[0] << 8 | b[1]; if (n) s += b[0] << 8; return s; }
static u16 fold(u32 s) { while (s >> 16) s = (s & 0xffff) + (s >> 16); return (u16)~s; }
void lxnet_moved(void);      /* something is being fetched: the main core looks after the network all the time */
static void to_linux(const u8 *f, int n) {
    static Seg s[20]; static u8 h[12 + 1600]; int k, head; if (n > 1600) return; memset(h, 0, 12); h[10] = 1; memcpy(h + 12, f, n); if ((k = take(&dev[NET].q[0], s, 20, &head)) < 0) return;
    done(NET, 0, head, gather(s, k, 1, h, 0, 12 + n)); vm_rx += n; lxnet_moved();
}
/* an IP packet to Linux: f has 34 free bytes in front of the n */
static void ip_linux(u32 src, int pr, u8 *f, int n) { static u16 id; u8 *ip = f + 14; memcpy(f, mac_vm, 6); memcpy(f + 6, mac_us, 6); f[12] = 8; f[13] = 0; memset(ip, 0, 20); ip[0] = 0x45; *(u16 *)(ip + 2) = be(20 + n); *(u16 *)(ip + 4) = be(++id); ip[8] = 63; ip[9] = pr; *(u32 *)(ip + 12) = src; *(u32 *)(ip + 16) = IP_VM; *(u16 *)(ip + 10) = be(fold(sum(ip, 20, 0))); to_linux(f, n + 34); }
/* new checksum when 16-bit words change (RFC 1624) */
static void fix(u8 *c, u32 was, u32 is) { u32 s = (u16)~be(*(u16 *)c); s += (u16)~(was >> 16) + (u16)~was + (is >> 16) + (is & 0xffff); while (s >> 16) s = (s & 0xffff) + (s >> 16); *(u16 *)c = be((u16)~s); }
static u32 host(u32 x) { return x << 24 | (x & 0xff00) << 8 | (x >> 8 & 0xff00) | x >> 24; }
static int nat_port(int pr, u32 dst, u16 port, u16 dport, int us) {                      /* us: Linux asked its router, and gets the answer from there */
    int i, old = 0; u64 t = ticks_ms(); for (i = 0; i < NNAT; i++) { if (nat[i].proto == pr && nat[i].port == port && nat[i].dst == dst && nat[i].dport == dport && nat[i].us == us) { nat[i].t = t; return NAT0 + i; } if (!nat[i].proto) { if (nat[old].proto) old = i; } else if (nat[old].proto && nat[i].t < nat[old].t) old = i; }
    nat[old].proto = pr; nat[old].dst = dst; nat[old].port = port; nat[old].dport = dport; nat[old].t = t; nat[old].us = us; return NAT0 + old;
}
static void dhcp(u8 *p, int n) {                                                   /* address, router and name server for the only machine */
    static u8 f[700]; u8 *u = f + 34, *b = u + 8, *o; int i = 240, type = 0; if (n < 244) return; while (i + 2 < n && p[i] != 255) { if (!p[i]) { i++; continue; } if (p[i] == 53) type = p[i + 2]; i += 2 + p[i + 1]; } if (type != 1 && type != 3) return;
    memset(f, 0, sizeof f); memcpy(b, p, 240); b[0] = 2; *(u32 *)(b + 16) = IP_VM; *(u32 *)(b + 20) = IP_US; o = b + 240;
#define OPT(c, l, v) { u32 v_ = (v); *o++ = c; *o++ = l; memcpy(o, &v_, l); o += l; }
    OPT(53, 1, type == 1 ? 2 : 5) OPT(54, 4, IP_US) OPT(51, 4, 0xFFFFFF7FU) OPT(1, 4, 0x00FFFFFF) OPT(3, 4, IP_US) OPT(6, 4, IP_US) *o++ = 255; n = (int)(o - u); if (n < 308) n = 308; *(u16 *)u = be(67); *(u16 *)(u + 2) = be(68); *(u16 *)(u + 4) = be(n); ip_linux(IP_US, 17, f, n);
}
static void refuse(const u8 *ip, const u8 *q) {                                  /* the answer of a closed port to the first packet of a connection */
    static u8 f[60]; u8 *p = f + 34; u32 seq = host(*(u32 *)(q + 4)) + 1, a = *(u32 *)(ip + 16), b = IP_VM; memset(p, 0, 20); memcpy(p, q + 2, 2); memcpy(p + 2, q, 2); *(u32 *)(p + 8) = host(seq); p[12] = 0x50; p[13] = 0x14; *(u16 *)(p + 16) = be(fold(sum(p, 20, sum(&b, 4, sum(&a, 4, 6 + 20))))); ip_linux(a, 6, f, 20);
}
static void from_linux(u8 *f, int n) {
    static u8 o[1700]; u8 *ip = f + 14, *p, *c; int h, len, pr, port; u32 dst; vm_tx += n;
    if (f[12] == 8 && f[13] == 6 && n >= 42) { if (f[21] == 1 && *(u32 *)(f + 38) != IP_VM) { u8 a[60]; memset(a, 0, 60); memcpy(a, f + 6, 6); memcpy(a + 6, mac_us, 6); memcpy(a + 12, f + 12, 10); a[21] = 2; memcpy(a + 22, mac_us, 6); memcpy(a + 28, f + 38, 4); memcpy(a + 32, f + 22, 10); to_linux(a, 60); } return; }
    if (f[12] != 8 || f[13] || n < 34 || ip[0] >> 4 != 4) return; h = (ip[0] & 15) * 4; len = (ip[2] << 8 | ip[3]) - h; if (h < 20 || len < 8 || len + h > n - 14 || (ip[6] & 0x3f) || ip[7]) return; p = ip + h; pr = ip[9]; dst = *(u32 *)(ip + 16);
    if (pr == 17 && p[2] == 0 && p[3] == 67) { dhcp(p + 8, len - 8); return; } if (net.state != 2 || dst == 0xffffffff || (dst & 0xf0) == 0xe0 || len > 1480) return;
    if (dst == IP_US) { if ((pr == 17 || pr == 6) && p[2] == 0 && p[3] == 53) dst = net.dns; else if (pr == 1 && p[0] == 8) { memcpy(o + 34, p, len); o[34] = 0; fix(o + 36, 0x0800, 0); ip_linux(IP_US, 1, o, len); return; } else return; }
    else if ((dst & 0xffffff) == (IP_US & 0xffffff)) return;
    if (pr != 6 && pr != 17 && !(pr == 1 && p[0] == 8)) return; if (pr == 6 && len < 20) return;
    memcpy(o + 34, p, len); p = o + 34; c = pr == 6 ? p + 16 : pr == 17 ? p + 6 : p + 2;
    { u32 was = pr == 1 ? *(u16 *)(p + 4) : *(u16 *)p; port = nat_port(pr, dst, (u16)was, pr == 1 ? 0 : *(u16 *)(p + 2), *(u32 *)(ip + 16) == IP_US); if (pr == 1) *(u16 *)(p + 4) = be(port); else *(u16 *)p = be(port);
      if (pr != 17 || *(u16 *)c) { fix(c, be((u16)was), port); if (pr != 1) { fix(c, host(IP_VM), host(net.ip)); if (dst != *(u32 *)(ip + 16)) fix(c, host(IP_US), host(dst)); } if (pr == 17 && !*(u16 *)c) *(u16 *)c = 0xffff; } }
    if (pr == 6 && p[13] & 2) { int i = 20, e = (p[12] >> 4) * 4; while (i + 3 < e && p[i] && i < len) { if (p[i] == 1) { i++; continue; } if (p[i] == 2 && p[i + 1] == 4) { int m = p[i + 2] << 8 | p[i + 3]; if (m > 1440) { fix(c, m, 1440); p[i + 2] = 1440 >> 8; p[i + 3] = 1440 & 255; } } if (p[i + 1] < 2) break; i += p[i + 1]; } }
    if (pr == 6 && p[13] & 2) { char why[100]; u16 dp = be(*(u16 *)(p + 2)); if (!fw_ask(6, dst, dp, why, sizeof why)) { fw_out(6, dst, p, len); refuse(ip, ip + h); return; } }      /* closed by the firewall: Linux hears so at once */
    nat_send(dst, pr, o, len);
}
int vm_net_in(const u8 *ip, const u8 *q, int len) {
    static u8 o[1700]; int pr = ip[9], i; u32 src = *(u32 *)(ip + 12), from = src; u8 *p = o + 34, *c; u16 is; if (!running || len > 1500 || len < 8 || (pr != 6 && pr != 17 && pr != 1) || (pr == 6 && len < 20)) return 0;
    if (pr == 1 && q[0]) return 0; i = be(pr == 1 ? *(u16 *)(q + 4) : *(u16 *)(q + 2)) - NAT0; if (i < 0 || i >= NNAT || nat[i].proto != pr || nat[i].dst != src || (pr != 1 && nat[i].dport != *(u16 *)q)) return 0;
    if (pr != 1 && !(pr == 17 && !*(u16 *)(q + 6)) && fold(sum(q, len, sum(ip + 12, 8, pr + len)))) return 1; nat[i].t = ticks_ms(); memcpy(p, q, len); c = pr == 6 ? p + 16 : pr == 17 ? p + 6 : p + 2; is = nat[i].port; if (pr != 1 && src == net.dns && nat[i].us) from = IP_US;
    if (pr == 1) *(u16 *)(p + 4) = is; else *(u16 *)(p + 2) = is; if (pr != 17 || *(u16 *)c) { fix(c, NAT0 + i, be(is)); if (pr != 1) { fix(c, host(net.ip), host(IP_VM)); if (from != src) fix(c, host(src), host(from)); } if (pr == 17 && !*(u16 *)c) *(u16 *)c = 0xffff; }
    ip_linux(from, pr, o, len); return 1;
}
static void net_out(void) { static Seg s[40]; static u8 b[1700]; int n, head, k = 0; while (k++ < 128 && (n = take(&dev[NET].q[1], s, 40, &head)) >= 0) { u32 l = gather(s, n, 0, b, 0, sizeof b); done(NET, 1, head, 0); if (l > 12 + 14) from_linux(b + 12, (int)l - 12); } if (k > 128) or_(&dev[NET].kick, 2); }

/* ---- keyboard and pointer ---- */
enum { NEV = 1024 }; static struct { u16 type, code; u32 value; } ev[2][NEV]; static u32 evh[2], evt[2]; static u64 taken_at[NEV];      /* when Linux took it: vm_took() */
static void bit(u8 *b, int k) { b[k >> 3] |= 1 << (k & 7); }
static void input_cfg(int i) {
    Dev *d = &dev[i]; u8 *b = d->cfg + 8; int sel = d->cfg[0], sub = d->cfg[1], n = 0, k; memset(b, 0, 128);
    if (sel == 1 && !sub) { strcpy((char *)b, i == KEYS ? "sildenOS keyboard" : "sildenOS pointer"); n = (int)strlen((char *)b); } else if (sel == 3 && !sub) { b[0] = 6; b[2] = 0x27; b[3] = 6; b[4] = i; n = 8; }
    else if (sel == 0x11 && i == KEYS) { if (sub == 1) { for (k = 1; k < 128; k++) bit(b, k); n = 16; } else if (sub == 0x14) { b[0] = 3; n = 1; } }
    else if (sel == 0x11) { if (sub == 1) { for (k = 0x110; k < 0x115; k++) bit(b, k); bit(b, 125); n = 0x24;      /* and the Start key: linux_pinch() */ } else if (sub == 2) { bit(b, 8); bit(b, 11); bit(b, 6); bit(b, 12); n = 2; } else if (sub == 3) { b[0] = 3; n = 1; } }
    else if (sel == 0x12 && i == PTR && sub < 2) { *(u32 *)(b + 4) = 32767; n = 20; }
    d->cfg[2] = n;
}
extern u64 last_key_at; void vm_inputs(u32 *o) { o[0] = evh[0]; o[1] = evt[0]; o[2] = evh[1]; o[3] = evt[1]; }
void vm_input(int k, int type, int code, int value) { last_key_at = ticks_ms(); /* using Firefox is using the PC: it does not lock */ if (!running || evh[k] - evt[k] >= (type == 1 || !type ? NEV : NEV / 2)) return;  /* when Linux is behind, movements are left out, but not that a key was let go */ ev[k][evh[k] % NEV].type = type; ev[k][evh[k] % NEV].code = code; ev[k][evh[k] % NEV].value = value; evh[k]++; }
static void input_go(int i) { int k = i - KEYS, n, head; Seg s[4]; while (evt[k] != evh[k] && (n = take(&dev[i].q[0], s, 4, &head)) >= 0) { done(i, 0, head, gather(s, n, 1, &ev[k][evt[k] % NEV], 0, 8)); if (!k) taken_at[evt[k] % NEV] = ticks_ms(); evt[k]++; } while ((n = take(&dev[i].q[1], s, 4, &head)) >= 0) done(i, 1, head, 0); }

u64 vm_took(u32 i) { return (int)(evt[0] - i) > 0 && evt[0] - i < NEV ? taken_at[i % NEV] : 0; }
/* ---- the screen ----
 * Linux draws into its own memory and says which part has changed. Nothing is copied but from there to the real screen. The answer to that
 * message comes when it is the picture's turn (vm_news), so Linux never draws more pictures than can be seen. */
enum { NRES = 64 }; typedef struct { u32 id, w, h, fmt, n; struct { u64 a; u32 n, pad; } *e; } Res; static Res res[NRES]; static Res *shown_;
static struct { int head; u32 h[6]; } late_[64]; static int nlate; int vm_y0, vm_y1; u32 vm_frames; static u32 *rowbuf, asked_;
static Res *find_res(u32 id) { int i; for (i = 0; i < NRES; i++) if (res[i].id == id) return &res[i]; return 0; }
u32 *vm_row(int y) {                                                            /* a row of the picture. Its memory is in many pieces; they are mostly asked for from top to bottom */
    static Res *was; static u32 at_i; static u64 at_o; Res *r = shown_; u64 want; u32 left, got = 0; if (!rowbuf) return 0; if (!r || !r->e || y < 0 || y >= (int)r->h || y >= scrh) { memset(rowbuf, 0, scrw * 4); return rowbuf; }
    want = (u64)y * r->w * 4; if (was != r || at_o > want || at_i >= r->n) was = r, at_i = 0, at_o = 0; left = (r->w < (u32)scrw ? r->w : (u32)scrw) * 4; if (left < (u32)scrw * 4) memset(rowbuf, 0, scrw * 4);
    { u32 i = at_i; u64 b = at_o; int first = 1; while (i < r->n && left) { u64 o = want + got, a; u32 k; u8 *p; if (o >= b + r->e[i].n) { b += r->e[i++].n; continue; } if (first) at_i = i, at_o = b, first = 0;
        a = r->e[i].a + (o - b); k = r->e[i].n - (u32)(o - b); if (k > left) k = left; if (k > 0x200000 - (u32)(a & 0x1fffff)) k = 0x200000 - (u32)(a & 0x1fffff); if ((p = vm_mem(a))) memcpy((u8 *)rowbuf + got, p, k); got += k; left -= k; } }
    return rowbuf;
}
void vm_picture(int *w, int *h) { *w = shown_ ? (int)shown_->w : 0; *h = shown_ ? (int)shown_->h : 0; }
void vm_link(int on) { if (!running) return; dev[NET].cfg[6] = on; dev[NET].gen++; interrupt(NET, 2); }                      /* like pulling out the cable: programs notice */
/* Another size: Linux' window manager only asks a screen for its size when it is plugged in. So this one is pulled out, and put in again once Linux has seen that */
static int want_w, want_h; static volatile int gone_; static volatile u64 gone_at; static u64 want_at, back_at; static int tries_;      /* gone_: 1 pulled out, 2 Linux has noticed */
int vm_screen(int *w, int *h) { *w = want_w ? want_w : scrw; *h = want_w ? want_h : scrh; return running && (shown_ != 0 || gone_ || (back_at && ticks_ms() - back_at < 3000)); }
static void gpu_event(void) { *(u32 *)dev[GPU].cfg |= 1; dev[GPU].gen++; interrupt(GPU, 2); }
void vm_size_tick(void) {
    u64 t = ticks_ms(); if (!running) { want_w = gone_ = 0; back_at = 0; return; }
    if (want_w && !gone_ && t - want_at > 150 && (!back_at || t - back_at > 600)) { if (want_w != scrw || want_h != scrh) { u32 *b = calloc(want_w + 16, 4); if (b) { free(rowbuf); rowbuf = b; scrw = want_w; scrh = want_h; tries_ = 0; gone_at = t; gone_ = 1; gpu_event(); } } want_w = 0; }
    if (gone_ && t - gone_at > (gone_ == 2 ? shown_ ? 700 : 60 : 1500)) { klog("firefox: its screen is %d x %d now (%s after %d ms)\n", scrw, scrh, shown_ ? "still used" : "let go", (int)(t - gone_at)); gone_ = 0; back_at = t; gpu_event(); }
    if (!gone_ && back_at && !want_w && t - back_at > 1500) { if (shown_ && (int)shown_->w == scrw && (int)shown_->h == scrh) back_at = 0; else if (tries_++ < 4) { klog("firefox: it did not notice (%d x %d), once more\n", shown_ ? (int)shown_->w : 0, shown_ ? (int)shown_->h : 0); gone_ = 1; gone_at = t; back_at = 0; gpu_event(); } else back_at = 0; }
}
void vm_resize(int w, int h) { w &= ~7; if (!running || w < 64 || h < 64) return; if (w == want_w && h == want_h) return; want_w = w; want_h = h; want_at = ticks_ms(); }
static void gpu(void) {
    static Seg s[300]; static u8 b[16]; int n, head; u32 h[16], a[110], len; Res *r;
    while (nlate < 60 && (n = take(&dev[GPU].q[0], s, 300, &head)) >= 0) {
        memset(h, 0, sizeof h); gather(s, n, 0, h, 0, 64); memset(a, 0, sizeof a); a[0] = 0x1100; len = 24; if (h[1] & 1) a[1] = 1, a[2] = h[2], a[3] = h[3], a[4] = h[4];
        switch (h[0]) {
        case 0x100: a[0] = 0x1101; a[8] = scrw; a[9] = scrh; a[10] = !gone_; if (gone_ == 1) gone_at = ticks_ms(), gone_ = 2; len = 24 + 16 * 24; break;
        case 0x101: if (find_res(h[6]) || !h[6] || !(r = find_res(0)) || h[8] > 8192 || h[9] > 8192) { a[0] = 0x1203; break; } r->id = h[6]; r->fmt = h[7]; r->w = h[8]; r->h = h[9]; break;
        case 0x102: case 0x107: if (h[6] && (r = find_res(h[6]))) { if (shown_ == r) shown_ = 0; free(r->e); r->e = 0; r->n = 0; vm_row(-1); if (h[0] == 0x102) memset(r, 0, sizeof *r); } break;
        case 0x103: if (h[10]) a[0] = 0x1202; else { shown_ = h[11] ? find_res(h[11]) : 0; vm_y0 = 0; vm_y1 = scrh; } break;
        case 0x104: if (h[10] && shown_ && h[10] == shown_->id) { asked_++; int y0 = h[7], y1 = h[7] + h[9]; if (vm_y1 <= vm_y0) vm_y0 = y0, vm_y1 = y1; else { if (y0 < vm_y0) vm_y0 = y0; if (y1 > vm_y1) vm_y1 = y1; } late_[nlate].head = head; memcpy(late_[nlate++].h, a, 24); continue; } break;
        case 0x105: break;
        case 0x106: if (!(r = find_res(h[6])) || !h[6] || h[7] > 16384) { a[0] = 0x1203; break; } free(r->e); r->e = calloc(h[7] + 1, 16); r->n = r->e ? h[7] : 0; gather(s, n, 0, r->e, 32, r->n * 16); break;
        default: a[0] = 0x1200; }
        done(GPU, 0, head, gather(s, n, 1, a, 0, len)); }
    while ((n = take(&dev[GPU].q[1], s, 300, &head)) >= 0) done(GPU, 1, head, 0);      /* the arrow is sildenOS' own */
}
static void gpu_shown(void) { static Seg s[300]; int i; Q *q = &dev[GPU].q[0]; for (i = 0; i < nlate; i++) { u8 *t = vm_mem(q->desc); u32 k = late_[i].head, hops = 0; if (!t) break; for (;;) { u8 *e = t + k * 16; if (*(u16 *)(e + 12) & 2) { u8 *p = vm_mem(*(u64 *)e); if (p) memcpy(p, late_[i].h, 24); break; } if (!(*(u16 *)(e + 12) & 1) || ++hops > 256) break; k = *(u16 *)(e + 14) & 255; } done(GPU, 0, late_[i].head, 24); } if (nlate >= 60) or_(&dev[GPU].kick, 1); nlate = 0; }                         /* 60: gpu() had to stop, there may be more */
void vmdev_state(char *o, int n) {                                              /* for "browser report": what is waiting where */
    static const char *nm[] = { "memory", "system", "disk", "network", "keys", "pointer", "screen", "random", "files", "sound", "games", "games", "games", "games" }; int i, k, l = 0; o[0] = 0; for (i = 0; i < ND; i++) for (k = 0; k < nq_[i]; k++) { Q *q = &dev[i].q[k]; u16 *av, *us; int asked, shown; if (!dev[i].on || !q->ready || !(av = (u16 *)vm_mem(q->avail)) || !(us = (u16 *)vm_mem(q->used))) continue; asked = (u16)(av[1] - q->last); shown = (u16)(q->last - us[1]); if (i == NET && !k || i == KEYS || i == PTR || i == BALLOON || (i == SOUND && k == 1)) asked = 0; if (asked || shown || dev[i].isr) l += snprintf(o + l, n - l, "%s %s: %d not looked at, %d not answered%s", l ? "," : "", nm[i], asked, shown, dev[i].isr ? ", interrupt open" : ""); if (l > n - 80) return; }
}
/* The beat. New rows are shown at most once in vm_every microseconds (linux.c), counted from beat to beat and not from the end of the last picture: otherwise the
 * time for drawing comes on top, and a film with 60 pictures a second loses some. Linux waits for the answer (linux/silden.patch), so this is Firefox' beat too.
 * The answer goes out before the copying, so that both work at the same time: the next picture is made in another buffer, and this one stays until that is shown */
int vm_every = 16667; static u64 slot, began; static struct { u64 at; u32 n, asked; int gap, draw, every; } pace, last_;
static int fresh(void) { return running && (nlate || vm_y1 > vm_y0); }
u64 vm_due(void) { return fresh() ? slot : 0; }                                 /* when the picture that waits may be shown (rdtsc), 0 nothing waits: vm_rest() */
int vm_news(int *y0, int *y1) { u64 t = rdtsc_(); if (!fresh() || t < slot) return 0; began = t; *y0 = vm_y0; *y1 = vm_y1; gpu_shown(); return 1; }      /* asked by whoever draws, then vm_painted() */
void vm_painted(int seen) {                                                      /* seen: somebody looks, so it counts for vm_pace() */
    static u64 was; u64 k = tsc_ms(), per = vm_every * k / 1000, t = rdtsc_(); int gap = (int)((began - was) * 10 / k), draw = (int)((t - began) * 10 / k); slot = began - slot < per ? slot + per : began + per;
    if (seen) { if (began - was > k * 1000 || began - pace.at > k * 5000) { if (began - was <= k * 1000 && pace.at) last_ = pace, last_.at = began - pace.at; memset(&pace, 0, sizeof pace); pace.at = began; } pace.every = vm_every; if (pace.n++ && gap > pace.gap) pace.gap = gap; if (draw > pace.draw) pace.draw = draw; pace.asked += asked_; was = began; } asked_ = 0;
    vm_frames++; vm_y0 = vm_y1 = 0;
}
/* how even it was in the last 5 seconds in which there were pictures */
void vm_pace(char *o, int n) { u64 ms = last_.at / tsc_ms(); if (!last_.n || !ms) { snprintf(o, n, "no pictures lately"); return; } snprintf(o, n, "%d.%d a second shown, %d drawn, longest pause %d ms, drawing up to %d.%d ms, at most %d a second", (int)(last_.n * 10000 / ms / 10), (int)(last_.n * 10000 / ms % 10), (int)(last_.asked * 1000 / ms), last_.gap / 10, last_.draw / 10, last_.draw % 10, (1000000 + last_.every / 2) / last_.every); }

/* ---- memory that Linux does not need, and random numbers ---- */
static void balloon(void) {
    static Seg s[80]; int n, head, i; Q *q = &dev[BALLOON].q[2];
    while (q->ready && q->last != *(volatile u16 *)(vm_mem(q->avail) + 2)) { u8 *t = vm_mem(q->desc); u32 k = *(u16 *)(vm_mem(q->avail) + 4 + (q->last & (q->num - 1)) * 2), hops = 0; q->last++; head = k; for (;;) { u8 *e = t + (k & 255) * 16; vm_memory_back(*(u64 *)e, *(u32 *)(e + 8)); if (!(*(u16 *)(e + 12) & 1) || ++hops > 255) break; k = *(u16 *)(e + 14); } done(BALLOON, 2, head, 0); }
    for (i = 0; i < 2; i++) while ((n = take(&dev[BALLOON].q[i], s, 80, &head)) >= 0) done(BALLOON, i, head, 0);
}
static void rng(void) { Seg s[8]; int n, head, i; while ((n = take(&dev[RNG].q[0], s, 8, &head)) >= 0) { u32 l = 0; for (i = 0; i < n; i++) if (s[i].w) { u32 k = s[i].n > 256 ? 256 : s[i].n; random_bytes(s[i].p, k); l += k; } done(RNG, 0, head, l); } }

/* files of sildenOS and the clipboard: share.c */
static void share(void) {
    static Seg s[300]; int n, head, i, k = 0; while (k++ < 64 && (n = take(&dev[SHARE].q[0], s, 300, &head)) >= 0) { u8 *t = share_in(), *r; u32 room = 0, l = 0, len; for (i = 0; i < n; i++) if (s[i].w) room += s[i].n; else l += s[i].n; if (!t || l > 266000 || room < 11) { done(SHARE, 0, head, 0); continue; } gather(s, n, 0, t, 0, l); r = share_ask(l, room, &len); done(SHARE, 0, head, gather(s, n, 1, r, 0, len)); }
    if (k > 64) or_(&dev[SHARE].kick, 1);
}

/* ---- sound (5.14 of the standard) ----
 * One stream that only plays, 48 kHz, 16 bits, two channels: Linux makes everything else into that. The pieces go to audio.c at once, and Linux gets each
 * one back a fifth of a second before it has been heard, with the number of how much is still to come: so there is more in reserve, and picture and sound stay together. Volume and mute are sildenOS' own. */
int audio_volume(int *mute); void live_reset(int k); void live_play(int k, int on); int live_room(int k); void live_put(int k, const i16 *p, int n); i64 live_heard(int k), live_written(int k);
enum { NPEND = 64, EARLY = 9600 }; static struct { int head; u8 *st; i64 end; } pend[NPEND]; static int npend;
/* Never the whole buffer at once, also when all of it is late: Linux keeps its place as a remainder of the buffer, so a whole one looks like nothing, and it would wait for ever */
static void sound_back(int all) {
    static u64 gave; u64 t = ticks_ms(); int most = all ? NPEND : t - gave >= 15 ? 3 : (int)(t - gave) / 5;
    i64 h = npend ? live_heard(1) : 0; int i = 0, k; while (i < npend && i < most && (all || pend[i].end <= h + EARLY)) { gave = t; if (pend[i].st) *(u32 *)pend[i].st = 0x8000, *(u32 *)(pend[i].st + 4) = pend[i].end > h ? (u32)(pend[i].end - h) * 4 : 0; done(SOUND, 2, pend[i].head, 8); i++; }
    if (i) { for (k = i; k < npend; k++) pend[k - i] = pend[k]; npend -= i; }
}
static void sound_in(int away) {
    static Seg s[140]; static i16 b[16384]; int n, head, i; while (npend < NPEND && (away || live_room(1) >= 8192) && (n = take(&dev[SOUND].q[2], s, 140, &head)) >= 0) { u32 l = gather(s, n, 0, b, 4, sizeof b); if (!away) live_put(1, b, l / 4); pend[npend].st = 0; for (i = 0; i < n; i++) if (s[i].w && s[i].n >= 8) pend[npend].st = s[i].p; pend[npend].head = head; pend[npend++].end = live_written(1); }
}
static void sound(void) {
    Seg s[8]; int n, m, head; u32 h[8], a[10], len;
    while ((n = take(&dev[SOUND].q[0], s, 8, &head)) >= 0) {
        memset(h, 0, sizeof h); memset(a, 0, sizeof a); gather(s, n, 0, h, 0, 32); a[0] = 0x8000; len = 4;
        switch (h[0]) {
        case 0x100: if (h[1] || h[2] != 1) { a[0] = 0x8001; break; } *(u64 *)(a + 3) = 1 << 5; *(u64 *)(a + 5) = 1 << 7; ((u8 *)(a + 7))[1] = ((u8 *)(a + 7))[2] = 2; len = 36; break;      /* what it can: S16, 48000, out, 2 channels */
        case 0x101: { u8 *p = (u8 *)(h + 5); if (h[1] || p[0] != 2 || p[1] != 5 || p[2] != 7) a[0] = 0x8002; break; }
        case 0x102: if (h[1]) { a[0] = 0x8001; break; } sound_back(1); live_reset(1); break; case 0x103: live_play(1, 0); do { sound_in(1); m = npend; sound_back(1); } while (m); live_reset(1); break;
        case 0x104: sound_in(0); live_play(1, 1); break; case 0x105: live_play(1, 0); break; default: a[0] = 0x8002; }
        done(SOUND, 0, head, gather(s, n, 1, a, 0, len)); }
    sound_in(0);
}

static u32 grab(volatile u32 *p) { u32 x = (u32)xchg_((volatile int *)p, 0); return x; }
/* What plays goes on without the main core, which may have to wait for a disk: Linux' own cores come by here all the time (vm.c). Only starting and stopping is the main core's */
static volatile int slock; void audio_pump(void);
int vmdev_sounds(void) { return running && npend; }
void vmdev_sound(void) { static u64 next; u64 t; if (!running || !npend || (t = rdtsc_()) < next || xchg_(&slock, 1)) return; if (running && npend) next = t + tsc_ms() * 3, audio_pump(), sound_back(0), sound_in(0); xchg_(&slock, 0); }
static void sound_main(void) { while (xchg_(&slock, 1)) pause_(); if (grab(&dev[SOUND].kick)) sound(); if (npend) sound_back(0), sound_in(0); xchg_(&slock, 0); }

int vmdev_busy(void) { int i; if (!running) return 0; if (nfl && !resting()) return 1; for (i = 0; i < ND; i++) if (dev[i].kick) return 1; return 0; }
void vmdev_poll(void) {
    static int in; if (!running || in) return; in = 1;
    if (grab(&dev[BALLOON].kick)) balloon(); if (grab(&dev[ROOT].kick)) disk(ROOT); if (grab(&dev[DATA].kick)) disk(DATA); disk_later(); { int i; for (i = GAMES; i < ND; i++) if (grab(&dev[i].kick)) disk(i); } if (grab(&dev[NET].kick)) net_out(); if (grab(&dev[RNG].kick)) rng(); if (grab(&dev[GPU].kick)) gpu(); if (grab(&dev[SHARE].kick)) share(); sound_main();
    grab(&dev[KEYS].kick); grab(&dev[PTR].kick); if (dev[KEYS].on) input_go(KEYS), input_go(PTR); in = 0;
}
static void map_it(const char *path) { u64 t = ticks_ms(); if (!fat_map(0, path)) klog("vm: disk 0 goes through the firmware\n"); else if (!proof(0, *(u64 *)dev[ROOT].cfg * 512)) { fat_unmap(0); klog("vm: the map of disk 0 is not right, so the firmware reads\n"); } else klog("vm: disk 0 is read directly (%d ms to find out)\n", (int)(ticks_ms() - t)); }
int vm_files;                                                                   /* that Linux has something to lay down here: linux/gpu/install */
void vmdev_start(char *cmd, int cn, const char *root, const char *data, int w, int h) {
    int i, n = (int)strlen(cmd); u64 b[80]; memset(dev, 0, sizeof dev); memset(nat, 0, sizeof nat); memset(res, 0, sizeof res); shown_ = 0; nlate = 0; st_n[0] = st_n[1] = st_miss = st_direct = 0; st_us = 0; own = by_fw = full_ = held = 0; calm = st_wus = st_fus = st_worst = st_fworst = 0; st_w = st_f = st_g = 0; st_gworst = 0; fat_unmap(0); fat_unmap(1); st_b = st_ms = 0; evh[0] = evh[1] = evt[0] = evt[1] = 0; vm_y0 = vm_y1 = 0; vm_rx = vm_tx = 0; vm_frames = 0; slot = 0; asked_ = 0; memset(&pace, 0, sizeof pace); last_ = pace; scrw = w &= ~7; scrh = h; pos[0] = pos[1] = ~0ULL;
    dev[BALLOON].on = dev[NET].on = dev[RNG].on = 1; if (pass_on == 1) dev[BALLOON].on = 0; if (w || vm_files) dev[SHARE].on = 1, *(u16 *)dev[SHARE].cfg = 6, memcpy(dev[SHARE].cfg + 2, "silden", 6); if (w) dev[GPU].on = dev[KEYS].on = dev[PTR].on = 1, rowbuf = calloc(w + 16, 4); dev[GPU].cfg[8] = 1; memcpy(dev[NET].cfg, mac_vm, 6); dev[NET].cfg[6] = 1; npend = 0; if (w && audio_volume(0) >= 0) dev[SOUND].on = 1, *(u32 *)(dev[SOUND].cfg + 4) = 1;      /* one stream */
    if (root && (file[0] = file_open(root, 0))) { file_same(0, 0); EFI_FILE_INFO *f = (void *)b; EFI_GUID g = G_FINFO; u64 l = sizeof b; if (!EFI_ERR(file[0]->GetInfo(file[0], &g, &l, f))) { *(u64 *)dev[ROOT].cfg = f->FileSize / 512; dev[ROOT].on = 1; } }
    pieces_ = steam_on ? 131072 : 4096; if (steam_on) full_ = 1, proved = 0;
    if (data && (table = calloc(pieces_, 4)) && (file[1] = file_open(data, 1))) { EFI_FILE_INFO *f = (void *)b; EFI_GUID g = G_FINFO; u64 l = sizeof b, size = EFI_ERR(file[1]->GetInfo(file[1], &g, &l, f)) ? 0 : f->FileSize; int ok = 1; dataname = data; snprintf(file_locked[0], 64, "%s", data); ndirty = nfl = wbad = 0; file_same(1, 0);
        if (size < pieces_ * 4) ok = rw1(1, 0, (u8 *)table, pieces_ * 4, 1) && !EFI_ERR(file[1]->Flush(file[1]));      /* a new one: an empty table, before anything else */
        else { if (fat_map(1, data) && fat_size(1) == size && (proved || proof(1, size))) own = proved = 1; else fat_unmap(1), ok = !proved; ok = ok && rw_file(1, 0, (u8 *)table, pieces_ * 4, 0); }      /* once it was written directly, the firmware may not know what is there */
        for (npiece = 0, i = 0; i < (int)pieces_; i++) if (table[i] > npiece) npiece = table[i]; fend = pieces_ * 4 + (u64)npiece * PIECE; if (size > pieces_ * 4 && npiece > size / PIECE + 1) ok = 0; if (ok) { *(u64 *)dev[DATA].cfg = (u64)pieces_ * PIECE / 512; dev[DATA].on = 1; roomy(); } else klog("vm: the disk of Linux cannot be used\n"); }
    if (dev[ROOT].on) map_it(root);
    if (steam_on) for (i = 0; i < 4 && drive_raw(i, &raw_[i].h, &raw_[i].b, raw_[i].name); i++) { Dev *d = &dev[GAMES + i]; EFI_BLK *b = raw_[i].b; raw_[i].mid = b->Media->MediaId; *(u64 *)d->cfg = (b->Media->LastBlock + 1) * b->Media->BlockSize / 512; *(u32 *)(d->cfg + 12) = 126; *(u32 *)(d->cfg + 20) = b->Media->BlockSize; d->on = 1; klog("vm: %s goes to Steam, only to read\n", raw_[i].name); }
    if (steam_on) { u64 z = swap_vm_open(); if (z) { Dev *d = &dev[SWAPD]; *(u64 *)d->cfg = z / 512; *(u32 *)(d->cfg + 12) = 126; *(u32 *)(d->cfg + 20) = 4096; d->on = 1; klog("vm: Steam gets %d MB of swap space\n", (int)(z >> 20)); } }
    for (i = ROOT; i <= DATA; i++) *(u32 *)(dev[i].cfg + 12) = 126, *(u32 *)(dev[i].cfg + 20) = 512;
    for (i = 0; i < ND; i++) if (dev[i].on) n += snprintf(cmd + n, cn - n, " virtio_mmio.device=512@0x%x:%d", (u32)VM_MMIO + i * 512, irq_[i]); running = 1;
}
void vmdev_stop(void) { int i; if (!running) return; { char t[200]; vm_pace(t, sizeof t); if (last_.n) klog("pictures: %s\n", t); } while (xchg_(&slock, 1)) pause_(); running = 0; npend = 0; xchg_(&slock, 0); share_end(); live_play(1, 0); live_reset(1); for (i = 0; i < 2; i++) if (file[i]) { if (i) { nfl = 0; put_out(dseq, -1); if (wbad) klog("vm: the disk did not take everything\n"); fat_sync(1); file[i]->Flush(file[i]); file_locked[0][0] = 0; own = 0; } file_same(i, 1); file[i]->Close(file[i]); file[i] = 0; } swap_vm_close(); free(table); table = 0; for (i = 0; i < NRES; i++) free(res[i].e); memset(res, 0, sizeof res); shown_ = 0; free(rowbuf); rowbuf = 0; }
