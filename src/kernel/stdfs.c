/* STDfs, the Silden Technology Drive file system: what sildenOS keeps /home on. Made for SSDs, and for a PC that is switched off at any moment.
 *
 * Nothing that is in use is ever written over. A change goes to free blocks, and so does everything that points to it, up to the root; then the drive is told to finish, and one block, the head,
 * says where the new root is (a commit). Whoever pulls the plug finds the state of the last commit, all of it. Every block has a checksum (CRC-32C), and it stands where the pointer is, not beside
 * the data: so a block that was never written, or landed in the wrong place, is noticed too.
 *
 * Blocks of 4 KB. 8 to 15: heads, used in turn, and once more at the end of the drive. From 16 on: the map of what is in use, each piece twice, used in turn. The rest: nodes of the tree, and data.
 * One tree (B+) has everything, sorted by a number and a kind:
 *   (file, 1)         what it is: size, dates, its folder          (folder, 2, hash of a name)   what is in a folder
 *   (file, 3, block)  where up to 128 blocks are, and their sums   (file, 4)                     what is in it, up to 1 KB: such files need no block of their own
 *   (0, 5, n)         sums of the map
 * Large and small letters are the same in names, as on FAT. To the rest of the system it looks like the firmware's own file system (EFI_FILE), as exfat.c does.
 * What the drive says is checked before it is used. Test: tests/host/stdfs_test.c, with thousands of power cuts, and tests/vm/stdfs.py */
#ifdef STDFS_TEST
#include "stdfs_host.h"
#else
#include "kernel.h"
#endif
enum { B = 4096, HEADS = 8, HEAD0 = 8, MAP0 = 16, LEAF = 1900, INL = 1024, RUN = 128, BIG = 1 << 20, HASH = 4096, KEEP = 3000, MANY = 4096, DEEP = 12, RA = 256 << 10, LEND = 256 };
enum { K_INODE = 1, K_NAME, K_EXT, K_DATA, K_MAP }; enum { MAGIC = 0x736e4453, VERSION = 1, ROOT = 1 };
typedef struct { u64 id, x; } TKey;                                  /* x: the kind in the top 8 bits, then the place */
typedef struct { TKey k; u64 at; u32 crc, gen; } Ptr;
typedef struct { TKey k; u16 off, len; u32 rest; } Slot;
typedef struct { u32 magic, tag; u64 at, gen; u16 level, n, low, rest; } Top;      /* the beginning of a node. low: where the values begin, which grow from the end */
typedef struct Node { u64 at; u8 *p; u32 used; int dirty; struct Node *next; } Node;
typedef struct { char magic[8]; u32 version, need; u8 uuid[16]; u64 gen, blocks, next_id, used, root; u32 root_crc, root_gen, level, rest; char label[64]; } Head;
typedef struct { u64 size, up; u8 dir, attr; u16 rest; u32 gen; u8 made[8], changed[8]; u64 rest2[3]; } Inode;
typedef struct { u64 at; u32 n, gen, crc[RUN]; } Ext;
typedef struct Ino { u64 id, size, had; Inode d; int refs, gone, touched; u8 *wb; u64 wpos; u32 wn; u8 *rb; u64 rpos; u32 rn; struct Ino *next; } Ino;      /* a file that is open. had: the size that the tree knows; wb: written, but not yet on its way; rb: read ahead */
typedef struct Stv { EFI_BLK *b; u32 mid, ss, tag; u64 base, blocks, nmap, first, nfree, waiting, hint, mhint, id, gen, wrote, done; int drains; u8 *map, *busy, *mdirty, *mdone, *big; u32 *mcrc; u8 *mslot; Node *h[HASH]; int nnode, ndirty, ro, bad, open, over, changed; u32 clock; Head hd; Ino *files;
    struct { u64 at, n; } *pend; int npend, cpend; char why[80]; u32 commits, sums, moves; u64 *lent; u32 nlent; } Stv;      /* map: in use after the next commit. busy: free then, but not before. lent: free on the drive, but not to be had (stdfs_lend) */
typedef struct { Node *n; int i; } Step;
typedef struct { EFI_FILE f; Stv *v; Ino *i; u64 up, pos; TKey next; int wr; u16 name[260]; } Hd;
#define E_(n) (0x8000000000000000ULL | (n))
static TKey key_(u64 id, int kind, u64 place) { TKey k; k.id = id; k.x = (u64)kind << 56 | place; return k; }
static int cmp_(TKey a, TKey b) { return a.id != b.id ? a.id < b.id ? -1 : 1 : a.x != b.x ? a.x < b.x ? -1 : 1 : 0; }

/* ---- the sum: CRC-32C, for which processors have an instruction since 2008 ---- */
static u32 ctab[256]; static int chard = -1;
static u32 sum_(const void *d, u64 n) {
    const u8 *p = d; u32 c = ~0u; int i, k; if (chard < 0) { u32 a = 1, b, cc, dd; for (i = 0; i < 256; i++) { u32 x = i; for (k = 0; k < 8; k++) x = x & 1 ? x >> 1 ^ 0x82F63B78 : x >> 1; ctab[i] = x; } __asm__ __volatile__("cpuid" : "+a"(a), "=b"(b), "=c"(cc), "=d"(dd)); chard = cc >> 20 & 1; }
    if (chard) { u64 q = n >> 3, r = c; if (q) __asm__ __volatile__("1:\n.byte 0xF2,0x48,0x0F,0x38,0xF1,0x06\nadd $8,%%rsi\ndec %%rcx\njnz 1b\n" : "+a"(r), "+S"(p), "+c"(q) : : "memory", "cc"); c = (u32)r; n &= 7; }      /* crc32q (%rsi),%rax */
    while (n--) c = c >> 8 ^ ctab[(c ^ *p++) & 255]; return ~c;
}
/* of n blocks. Three at a time: the instruction takes three cycles, but a new one can begin in each. That is 8 against 24 GB/s, and the drive should be what one waits for */
static void sums_(const u8 *p, u32 n, u32 *o) {
    if (chard < 0) sum_(p, 0);
    for (; chard && n >= 3; n -= 3, p += 3 * B, o += 3) { u64 q = B / 8, x = ~0u, y = ~0u, z = ~0u; const u8 *s = p; __asm__ __volatile__("1:\n.byte 0xF2,0x48,0x0F,0x38,0xF1,0x06\n.byte 0xF2,0x48,0x0F,0x38,0xF1,0x96,0,0x10,0,0\n.byte 0xF2,0x48,0x0F,0x38,0xF1,0xBE,0,0x20,0,0\nadd $8,%%rsi\ndec %%rcx\njnz 1b\n" : "+a"(x), "+d"(y), "+D"(z), "+S"(s), "+c"(q) : : "memory", "cc"); o[0] = ~(u32)x; o[1] = ~(u32)y; o[2] = ~(u32)z; }      /* crc32q (%rsi),%rax; 4096(%rsi),%rdx; 8192(%rsi),%rdi */
    for (; n; n--, p += B) *o++ = sum_(p, B);
}

/* ---- the drive ---- */
static int broken(Stv *v, const char *why) { if (!v->bad) { v->bad = 1; snprintf(v->why, sizeof v->why, "%s", why); klog("stdfs: %s. Nothing more is written\n", why); } return 0; }
/* Who reads a large file from one end to the other gets 4 MB, and while that is checked and handed over, the drive already brings the next 4 MB (nvme.c; the firmware cannot do that). on: 1 on their way, 2 here. Not trusted more than anything else: the sums
 * are compared as always, and when somebody writes to one of these blocks, it is thrown away */
enum { FAR_ = 1024 }; static struct { Stv *v; u64 at; u32 n; int on; u8 *buf; } ah; static u64 ah_id, ah_pos; static u32 ah_used; int ssd_begin(EFI_BLK *b, u64 lba, u64 n, void *p); int ssd_end(void);
static void ah_off(void) { if (ah.on == 1) ssd_end(); ah.on = 0; }
/* n blocks at p: copied to d, if that is another place, and their sums. A quarter of a megabyte on each core: 4 MB took a millisecond on one, nearly as long as the drive needs for them */
void parallel(void (*f)(void *, int), void *a, int n); int parallel_free(void); static struct { const u8 *p; u8 *d; u32 n, *o; } cs; static void cs_band(void *a, int i) { u32 b = (u32)i * 64, m = cs.n - b > 64 ? 64 : cs.n - b; (void)a; if (cs.d != cs.p) memcpy(cs.d + (u64)b * B, cs.p + (u64)b * B, (u64)m * B); sums_(cs.d + (u64)b * B, m, cs.o + b); }
static void sums_all(const u8 *p, u8 *d, u32 n, u32 *o) { if (chard < 0) sum_(p, 0); cs.p = p; cs.d = d; cs.n = n; cs.o = o; if (n >= 256 && parallel_free()) parallel(cs_band, 0, (int)((n + 63) / 64)); else { if (d != p) memcpy(d, p, (u64)n * B); sums_(d, n, o); } }
static const u8 *ah_get(Stv *v, u64 at, u32 n) { if (!ah.on || ah.v != v || at < ah.at || at + n > ah.at + ah.n) return 0; if (ah.on == 1) { if (!ssd_end()) { ah.on = 0; return 0; } ah.on = 2; } if (at + n == ah.at + ah.n) ah.on = 0; ah_used++; return ah.buf + (at - ah.at) * B; }
static int io(Stv *v, u64 at, u32 n, void *p, int wr) {
    if (wr && ah.on && ah.v == v && at < ah.at + ah.n && at + n > ah.at) ah_off();
    u64 a; if (v->over || at + n > v->blocks || v->b->Media->MediaId != v->mid || (wr && v->bad)) return 0; a = v->base + at * (B / v->ss); if (!EFI_ERR(wr ? v->b->Write(v->b, v->mid, a, (u64)n * B, p) : v->b->Read(v->b, v->mid, a, (u64)n * B, p))) return 1; klog("stdfs: %s %d blocks at %d failed\n", wr ? "writing" : "reading", n, (int)at); return wr ? broken(v, "the drive does not take what is written") : 0;
}
static int aligned(Stv *v, const void *p) { u32 a = v->b->Media->IoAlign; return !((u64)p & 3) && (a < 2 || !((u64)p & (a - 1))); }

/* ---- what is free ---- */
static int bit(const u8 *m, u64 i) { return m[i >> 3] >> (i & 7) & 1; }
static void bits(u8 *m, u64 i, u64 n, int on) { while (n) { if (!(i & 7) && n >= 8) { m[i >> 3] = on ? 255 : 0; i += 8; n -= 8; } else { if (on) m[i >> 3] |= 1 << (i & 7); else m[i >> 3] &= ~(1 << (i & 7)); i++; n--; } } }
static void altered(Stv *v, u64 at, u64 n) { u64 c; v->moves++; for (c = at >> 15; c <= (at + n - 1) >> 15; c++) v->mdirty[c] = 1; v->changed = 1; }
static u64 spare(Stv *v) { u64 r = v->blocks / 100; return r < 600 ? 600 : r > 65536 ? 65536 : r; }      /* kept for the tree, so that deleting works on a full drive */
/* up to want blocks in a row, 0: none */
static u64 take(Stv *v, u32 want, u32 *got, int tree) {
    u64 i, at = tree ? v->mhint : v->hint, n = 0, run = 0, from = 0, best = 0, bat = 0, end = v->blocks - HEADS; if (v->nfree <= (tree ? 0 : spare(v))) return 0; if (at < v->first || at >= end) at = v->first; i = at;
    while (n <= end - v->first) {
        if (i >= end) { i = v->first; run = 0; }
        if (!(i & 63) && i + 64 <= end) { u64 w = *(u64 *)(v->map + (i >> 3)) | *(u64 *)(v->busy + (i >> 3)); if (w == ~(u64)0) { run = 0; i += 64; n += 64; continue; } if (!w && run + 64 < want) { if (!run) from = i; run += 64; i += 64; n += 64; if (run > best) best = run, bat = from; continue; } }
        if (bit(v->map, i) || bit(v->busy, i)) run = 0; else { if (!run) from = i; if (++run > best) best = run, bat = from; if (run >= want) break; } i++; n++; if (best >= 64 && n > 1 << 20) break;
    }
    if (!best) return 0; if (best > want) best = want; bits(v->map, bat, best, 1); altered(v, bat, best); v->nfree -= best; if (tree) v->mhint = bat + best; else v->hint = bat + best; *got = (u32)best; return bat;
}
static void give(Stv *v, u64 at, u32 n, int now) {                    /* now: nothing on the drive has pointed to it yet */
    u32 i; if (!n || at < v->first || at + n > v->blocks - HEADS) return; for (i = 0; i < n; i++) if (!bit(v->map, at + i)) { broken(v, "a block was given back twice"); return; } bits(v->map, at, n, 0); altered(v, at, n); if (now) { v->nfree += n; return; }
    if (v->npend == v->cpend) { int c = v->cpend ? v->cpend * 2 : 256; void *q = realloc(v->pend, c * sizeof *v->pend); if (!q) { broken(v, "no memory"); return; } v->pend = q; v->cpend = c; } v->pend[v->npend].at = at; v->pend[v->npend++].n = n; bits(v->busy, at, n, 1); v->waiting += n;
}

/* ---- nodes ---- */
#define T(n) ((Top *)(n)->p)
#define PTR(n) ((Ptr *)((n)->p + sizeof(Top)))
#define SLOT(n) ((Slot *)((n)->p + sizeof(Top)))
enum { PTRS = (B - 32) / 32 };
static int room(Node *n) { return T(n)->low - 32 - T(n)->n * 24; }
static int filled(Node *n) { return T(n)->level ? T(n)->n * 32 : B - 32 - room(n); }
static Node *cached(Stv *v, u64 at) { Node *n = v->h[at % HASH]; while (n && n->at != at) n = n->next; return n; }
static void unhook(Stv *v, Node *n) { Node **q = &v->h[n->at % HASH]; while (*q && *q != n) q = &(*q)->next; if (*q) *q = n->next; }
static void hook(Stv *v, Node *n) { n->next = v->h[n->at % HASH]; v->h[n->at % HASH] = n; }
static Node *blank_(Stv *v, u64 at) { Node *n = calloc(1, sizeof *n); if (!n || !(n->p = malloc(B))) { free(n); broken(v, "no memory"); return 0; } n->at = at; n->used = ++v->clock; hook(v, n); v->nnode++; return n; }
static void forget_(Stv *v, Node *n) { unhook(v, n); v->nnode--; v->ndirty -= n->dirty; free(n->p); free(n); }
static int sane(Stv *v, const u8 *p, u64 at, u32 gen, int level) {
    const Top *t = (const Top *)p; int i; if (t->magic != MAGIC || t->tag != v->tag || t->at != at || (u32)t->gen != gen || t->level != level) return 0;
    if (level) { const Ptr *q = (const Ptr *)(p + 32); if (!t->n || t->n > PTRS) return 0; for (i = 0; i < t->n; i++) if (q[i].at < v->first || q[i].at >= v->blocks - HEADS || (i > 1 && cmp_(q[i - 1].k, q[i].k) >= 0)) return 0; return 1; }
    { const Slot *s = (const Slot *)(p + 32); if (t->low > B || 32 + t->n * 24 > t->low) return 0; for (i = 0; i < t->n; i++) if (s[i].off < t->low || s[i].off + s[i].len > B || s[i].len > LEAF || (i && cmp_(s[i - 1].k, s[i].k) >= 0)) return 0;
      { u8 had[B / 8]; int j; memset(had, 0, sizeof had); for (i = 0; i < t->n; i++) for (j = 0; j < s[i].len; ) { int b = s[i].off + j; if (!(b & 7) && s[i].len - j >= 8) { if (had[b >> 3]) return 0; had[b >> 3] = 255; j += 8; } else { if (bit(had, b)) return 0; had[b >> 3] |= 1 << (b & 7); j++; } } } } return 1;      /* no two values share a byte */
}
static Node *load(Stv *v, u64 at, u32 crc, u32 gen, int level) {
    Node *n = cached(v, at); int k; if (n) { n->used = ++v->clock; return T(n)->level == level ? n : 0; } if (level < 0 || level >= DEEP) return 0;
    for (k = 0; k < 2; k++) if (io(v, at, 1, v->big, 0) && sum_(v->big, B) == crc && sane(v, v->big, at, gen, level)) { if (!(n = blank_(v, at))) return 0; memcpy(n->p, v->big, B); return n; }
    v->sums++; broken(v, "a part of the index is damaged"); return 0;
}
static Node *root_(Stv *v) { return load(v, v->hd.root, v->hd.root_crc, v->hd.root_gen, v->hd.level); }
static Node *fresh_(Stv *v, int level) { u32 g; u64 at = take(v, 1, &g, 1); Node *n; if (!at) { broken(v, "no room left for the index"); return 0; } if ((n = cached(v, at))) forget_(v, n); if (!(n = blank_(v, at))) return 0; memset(n->p, 0, B); T(n)->magic = MAGIC; T(n)->tag = v->tag; T(n)->at = at; T(n)->gen = v->gen; T(n)->level = level; T(n)->low = B; n->dirty = 1; v->ndirty++; return n; }
static int own_(Stv *v, Node *n) {                                    /* before it is changed: a place of its own */
    u32 g; u64 at, was = n->at; Node *o; if (n->dirty) return 1; if (!(at = take(v, 1, &g, 1))) return broken(v, "no room left for the index"); if ((o = cached(v, at))) forget_(v, o); unhook(v, n); n->at = at; hook(v, n); T(n)->at = at; T(n)->gen = v->gen; n->dirty = 1; v->ndirty++; give(v, was, 1, 0); return !v->bad;
}
static void trim(Stv *v) {                                          /* between two operations: old nodes go */
    int i; u32 lim; Node *n, *x; if (v->nnode - v->ndirty < KEEP) return; lim = v->clock - KEEP / 2; for (i = 0; i < HASH; i++) for (n = v->h[i]; n; n = x) { x = n->next; if (!n->dirty && (int)(n->used - lim) < 0) forget_(v, n); }
}

/* ---- the tree ---- */
static int child_(Node *n, TKey k) { int a = 0, b = T(n)->n - 1; while (a < b) { int m = (a + b + 1) / 2; if (cmp_(PTR(n)[m].k, k) <= 0) a = m; else b = m - 1; } return a; }
static int place_(Node *n, TKey k, int *hit) { int a = 0, b = T(n)->n; while (a < b) { int m = (a + b) / 2; if (cmp_(SLOT(n)[m].k, k) < 0) a = m + 1; else b = m; } *hit = a < T(n)->n && !cmp_(SLOT(n)[a].k, k); return a; }
static Node *below(Stv *v, Node *n, int i) { Ptr *p = &PTR(n)[i]; return load(v, p->at, p->crc, p->gen, T(n)->level - 1); }
static void point(Node *n, int i, Node *c) { PTR(n)[i].at = c->at; PTR(n)[i].gen = (u32)T(c)->gen; PTR(n)[i].crc = 0; }
static void ptr_in(Node *n, int i, TKey k, Node *c) { memmove(&PTR(n)[i + 1], &PTR(n)[i], (T(n)->n - i) * sizeof(Ptr)); T(n)->n++; PTR(n)[i].k = k; point(n, i, c); }
static void ptr_out(Node *n, int i) { T(n)->n--; memmove(&PTR(n)[i], &PTR(n)[i + 1], (T(n)->n - i) * sizeof(Ptr)); }
static void slot_out(Node *n, int i) { Slot *s = SLOT(n); int o = s[i].off, l = s[i].len, k; memmove(n->p + T(n)->low + l, n->p + T(n)->low, o - T(n)->low); for (k = 0; k < T(n)->n; k++) if (s[k].off < o) s[k].off += l; T(n)->low += l; for (k = 0; k < T(n)->n; k++) if (k != i && !s[k].len) s[k].off = T(n)->low; T(n)->n--; memmove(&s[i], &s[i + 1], (T(n)->n - i) * sizeof(Slot)); }
static void slot_in(Node *n, int i, TKey k, const void *d, int l) { Slot *s = SLOT(n); memmove(&s[i + 1], &s[i], (T(n)->n - i) * sizeof(Slot)); T(n)->n++; T(n)->low -= l; s[i].k = k; s[i].off = T(n)->low; s[i].len = l; s[i].rest = 0; if (l) memcpy(n->p + T(n)->low, d, l); }
static int taller(Stv *v) { Node *r = root_(v), *n; TKey z = { 0, 0 }; if (!r || !own_(v, r) || v->hd.level + 2 >= DEEP || !(n = fresh_(v, v->hd.level + 1))) return 0; ptr_in(n, 0, z, r); v->hd.root = n->at; v->hd.root_gen = (u32)v->gen; v->hd.level++; return 1; }
/* the way to a key. wr: every node on it may be changed, and has room for one more pointer. Gives the number of steps, 0: an error */
static int down(Stv *v, TKey k, Step *s, int wr) {
    Node *n = root_(v), *c; int d = 0; if (!n) return 0; if (wr) { if (T(n)->level && T(n)->n == PTRS) { if (!taller(v)) return 0; n = root_(v); } if (!own_(v, n)) return 0; v->hd.root = n->at; v->hd.root_gen = (u32)T(n)->gen; }
    for (;;) {
        int i; s[d].n = n; s[d].i = 0; if (!T(n)->level) return d + 1; s[d].i = i = child_(n, k); if (!(c = below(v, n, i))) return 0;
        if (wr) { if (!own_(v, c)) return 0; point(n, i, c); if (T(c)->level && T(c)->n == PTRS) { Node *r = fresh_(v, T(c)->level); int h = PTRS / 2; if (!r) return 0; T(r)->n = T(c)->n - h; memcpy(PTR(r), &PTR(c)[h], T(r)->n * sizeof(Ptr)); T(c)->n = h; ptr_in(n, i + 1, PTR(r)[0].k, r); if (cmp_(PTR(r)[0].k, k) <= 0) c = r, s[d].i++; } }
        n = c; d++;
    }
}
static const void *look(Stv *v, TKey k, int *len) { Step s[DEEP]; int d = down(v, k, s, 0), i, hit; Node *n; if (!d) return 0; n = s[d - 1].n; i = place_(n, k, &hit); if (!hit) return 0; if (len) *len = SLOT(n)[i].len; return n->p + SLOT(n)[i].off; }
/* the first one from k on, whose key goes to *k */
static const void *next_(Stv *v, TKey *k, int *len) {
    Step s[DEEP]; int d = down(v, *k, s, 0), i, hit; Node *n; if (!d) return 0; n = s[--d].n; i = place_(n, *k, &hit);
    while (i == T(n)->n) { do if (--d < 0) return 0; while (++s[d].i >= T(s[d].n)->n); while (T(n = s[d].n)->level) { Node *c = below(v, n, s[d].i); if (!c) return 0; s[++d].n = c; s[d].i = 0; } i = 0; }
    if (cmp_(SLOT(n)[i].k, *k) < 0) { broken(v, "the index is out of order"); return 0; } *k = SLOT(n)[i].k; *len = SLOT(n)[i].len; return n->p + SLOT(n)[i].off;
}
static int put_(Stv *v, TKey k, const void *d, int l) {
    Step s[DEEP]; int n, i, hit, t; if (l > LEAF) return broken(v, "an entry is too long"); v->changed = 1;
    for (t = 0; t < 8; t++) {
        Node *f, *r, *up; int h, z; if (v->bad || !(n = down(v, k, s, 1))) return 0; f = s[n - 1].n; i = place_(f, k, &hit); if (hit && SLOT(f)[i].len == l) { memcpy(f->p + SLOT(f)[i].off, d, l); return 1; } if (hit) slot_out(f, i); if (room(f) >= l + 24) { slot_in(f, i, k, d, l); return 1; }
        if (n == 1) { if (!taller(v)) return 0; continue; } up = s[n - 2].n; if (!(r = fresh_(v, 0))) return 0; if (i == T(f)->n) { ptr_in(up, s[n - 2].i + 1, k, r); slot_in(r, 0, k, d, l); return 1; }      /* at the end: files grow there, and the nodes stay full */
        for (h = 0, z = 0; h < T(f)->n - 1 && z < filled(f) / 2; h++) z += SLOT(f)[h].len + 24; if (!h) h = 1; while (T(f)->n > h) { Slot x = SLOT(f)[T(f)->n - 1]; slot_in(r, 0, x.k, f->p + x.off, x.len); slot_out(f, T(f)->n - 1); } if (!T(r)->n) { ptr_in(up, s[n - 2].i + 1, i ? k : SLOT(f)[0].k, r); if (!i) { Slot x = SLOT(f)[0]; slot_in(r, 0, x.k, f->p + x.off, x.len); slot_out(f, 0); } } else ptr_in(up, s[n - 2].i + 1, SLOT(r)[0].k, r);
    }
    return broken(v, "the index does not come to an end");
}
static int del_(Stv *v, TKey k) {
    Step s[DEEP]; int n, i, hit; Node *f; if (!look(v, k, 0)) return 0; if (!(n = down(v, k, s, 1))) return 0; v->changed = 1; f = s[n - 1].n; i = place_(f, k, &hit); if (!hit) return 0; slot_out(f, i);
    while (--n > 0) {                                                   /* one that is nearly empty joins its neighbour */
        Node *up = s[n - 1].n, *a, *b; int j = s[n - 1].i, x; f = s[n].n; if (!T(f)->n) { u64 at = f->at; ptr_out(up, j); forget_(v, f); give(v, at, 1, 1); if (T(up)->n) continue; continue; } if (filled(f) > B / 3) break; if (T(up)->n < 2) continue;
        x = j + 1 < T(up)->n ? j : j - 1; if (!(a = below(v, up, x)) || !(b = below(v, up, x + 1))) return 0; if (filled(a) + filled(b) > B - 32) break; if (!own_(v, a)) return 0; point(up, x, a);
        if (T(a)->level) { int c = T(a)->n; memcpy(&PTR(a)[c], PTR(b), T(b)->n * sizeof(Ptr)); PTR(a)[c].k = PTR(up)[x + 1].k; T(a)->n += T(b)->n; } else { int q; for (q = 0; q < T(b)->n; q++) slot_in(a, T(a)->n, SLOT(b)[q].k, b->p + SLOT(b)[q].off, SLOT(b)[q].len); }
        ptr_out(up, x + 1); { u64 at = b->at; int fr = b->dirty; forget_(v, b); give(v, at, 1, fr); }
    }
    for (;;) { Node *r = root_(v), *c; if (!r) return 0; if (!T(r)->level) break; if (!T(r)->n) { T(r)->level = 0; T(r)->low = B; v->hd.level = 0; break; } if (T(r)->n > 1) break; if (!(c = below(v, r, 0))) return 0; { u64 at = r->at; int fr = r->dirty; v->hd.root = c->at; v->hd.root_crc = PTR(r)[0].crc; v->hd.root_gen = PTR(r)[0].gen; v->hd.level--; forget_(v, r); give(v, at, 1, fr); } }
    return 1;
}

/* ---- a commit ---- */
static int by_at(const void *a, const void *b) { const Node *x = *(Node *const *)a, *y = *(Node *const *)b; return x->at < y->at ? -1 : x->at > y->at; }
static void settle_(Stv *v, u64 at, u32 *crc, Node **l, int *nl) { Node *n = cached(v, at); int i; if (!n || !n->dirty) return; if (T(n)->level) for (i = 0; i < T(n)->n; i++) settle_(v, PTR(n)[i].at, &PTR(n)[i].crc, l, nl); *crc = sum_(n->p, B); l[(*nl)++] = n; }
static int head_out(Stv *v) { Head *h = (Head *)v->big; u64 s = v->hd.gen % HEADS; memset(h, 0, B); *h = v->hd; *(u32 *)(v->big + B - 4) = sum_(v->big, B - 4); return io(v, HEAD0 + s, 1, v->big, 1) && io(v, v->blocks - HEADS + s, 1, v->big, 1); }
static int commit_(Stv *v) {
    u64 c, g; int again, nl = 0, i, k; u32 moves; Node **l; if (v->bad || v->ro) return 0; if (!v->changed) return 1; memset(v->mdone, 0, (v->nmap + 127) / 128);
    do { again = 0; for (c = 0; c < v->nmap; c++) if (v->mdirty[c] && !v->mdone[g = c / 128]) { Step s[DEEP]; v->mdone[g] = 1; again = 1; if (!down(v, key_(0, K_MAP, g), s, 1)) return 0; } } while (again);      /* the sums of the map are in the tree, and the tree is in the map: so first everything finds its place, then it is summed up */
    for (c = 0; c < v->nmap; c++) if (v->mdirty[c]) { memcpy(v->big, v->map + c * B, B); v->mslot[c] ^= 1; v->mcrc[c] = sum_(v->big, B); if (!io(v, MAP0 + c * 2 + v->mslot[c], 1, v->big, 1)) return 0; }
    moves = v->moves; for (g = 0; g < (v->nmap + 127) / 128; g++) if (v->mdone[g]) { u64 e[128]; u32 *q; memset(e, 0, sizeof e); for (i = 0; i < 128 && g * 128 + i < v->nmap; i++) q = (u32 *)&e[i], q[0] = v->mcrc[g * 128 + i], q[1] = v->mslot[g * 128 + i]; if (!put_(v, key_(0, K_MAP, g), e, sizeof e)) return 0; }
    if (moves != v->moves) return broken(v, "the map has changed while it was written");
    if (!(l = malloc((v->ndirty + 1) * sizeof *l))) return broken(v, "no memory"); settle_(v, v->hd.root, &v->hd.root_crc, l, &nl); if (nl != v->ndirty) { free(l); return broken(v, "a part of the index has got lost"); } qsort(l, nl, sizeof *l, by_at);
    for (i = 0; i < nl; i = k) { for (k = i; k < nl && k - i < BIG / B && l[k]->at == l[i]->at + (k - i); k++) memcpy(v->big + (k - i) * B, l[k]->p, B); if (!io(v, l[i]->at, k - i, v->big, 1)) { free(l); return 0; } }
    if (EFI_ERR(v->b->Flush(v->b))) { free(l); return broken(v, "the drive does not finish writing"); } v->hd.gen = v->gen; v->hd.next_id = v->id; v->hd.used = v->blocks - v->nfree - v->waiting - (u64)v->nlent * LEND;
    if (!head_out(v)) { free(l); return 0; } if (EFI_ERR(v->b->Flush(v->b))) { free(l); return broken(v, "the drive does not finish writing"); }
    for (i = 0; i < nl; i++) l[i]->dirty = 0; free(l); v->ndirty = 0; memset(v->mdirty, 0, v->nmap); for (i = 0; i < v->npend; i++) bits(v->busy, v->pend[i].at, v->pend[i].n, 0); v->npend = 0; v->nfree += v->waiting; v->waiting = 0; v->changed = 0; v->gen++; v->commits++; v->done = ticks_ms(); trim(v);
#ifdef STDFS_TEST
    committed(v->gen - 1);
#endif
    return 1;
}

/* ---- what is in a file ---- */
static u64 blocks_(u64 n) { return (n + B - 1) / B; }
static int ext_ok(Stv *v, const Ext *e, int l) { return l >= 20 && e->n && e->n <= RUN && l == (int)(16 + e->n * 4) && e->at >= v->first && e->at + e->n <= v->blocks - HEADS; }
static int punch(Stv *v, u64 id, u64 b, u64 n) {                       /* these blocks of the file are no longer needed */
    TKey k = key_(id, K_EXT, b < RUN ? 0 : b - RUN + 1); int l; const Ext *q; Ext e, x; u64 o, a, z;
    while ((q = next_(v, &k, &l)) && k.id == id && k.x >> 56 == K_EXT && (o = k.x << 8 >> 8) < b + n) {
        if (!ext_ok(v, q, l)) return broken(v, "a file's list of blocks is damaged"); if (o + q->n <= b) { k.x++; continue; } memcpy(&e, q, l); a = o < b ? b - o : 0; z = o + e.n > b + n ? b + n - o : e.n; if (!del_(v, k)) return 0;
        if (a) { x = e; x.n = (u32)a; if (!put_(v, k, &x, 16 + x.n * 4)) return 0; } if (z < e.n) { x.at = e.at + z; x.n = (u32)(e.n - z); x.gen = e.gen; memcpy(x.crc, e.crc + z, x.n * 4); if (!put_(v, key_(id, K_EXT, o + z), &x, 16 + x.n * 4)) return 0; }
        give(v, e.at + a, (u32)(z - a), e.gen == (u32)v->gen); k = key_(id, K_EXT, o + z); trim(v);
    } return !v->bad;
}
static int read_(Stv *v, u64 id, u64 b, u64 n, u8 *p) {                /* whole blocks */
    enum { MOST = 1024 }; static u32 crc[MOST + RUN], is[MOST + RUN]; u32 once = aligned(v, p) ? MOST : BIG / B;      /* 4 MB at once: a fast drive gives nearly twice as much that way as with 1 MB. Through the buffer big only what fits into it */
    while (n) {
        TKey k = key_(id, K_EXT, b < RUN ? 0 : b - RUN + 1); int l, j, t; const Ext *q; u64 o = 0, at = 0, m = 0, c = n < once ? n : once; trim(v);
        while ((q = next_(v, &k, &l)) && k.id == id && k.x >> 56 == K_EXT) { u64 s; if (!ext_ok(v, q, l)) return broken(v, "a file's list of blocks is damaged"); o = k.x << 8 >> 8; if (o + q->n <= b + m) { k.x++; continue; } if (m && (o > b + m || q->at + (b + m - o) != at + m)) break; if (o > b) { if (!m) break; } s = b + m - o; if (!m) at = q->at + s; for (; s < q->n && m < c; s++) crc[m++] = q->crc[s]; if (m >= c) break; k.x++; }
        if (v->bad && !q) return 0; if (!m) { u64 z = q && k.id == id && k.x >> 56 == K_EXT && o - b < n ? o - b : n; memset(p, 0, z * B); p += z * B; b += z; n -= z; continue; }      /* never written */
        for (t = 0; ; t++) { u8 *d = aligned(v, p) ? p : v->big; const u8 *got = t ? 0 : ah_get(v, at, (u32)m); if (!got && !io(v, at, (u32)m, d, 0)) return 0; sums_all(got ? got : d, d, (u32)m, is); for (j = 0; j < (int)m && is[j] == crc[j]; j++); if (j < (int)m) { v->sums++; klog("stdfs: file %d, block %d: the sum is wrong\n", (int)id, (int)(b + j)); if (t) return 0; continue; } if (d != p) memcpy(p, d, m * B); break; } p += m * B; b += m; n -= m;
    } return 1;
}
/* begins to read what comes from block b of the file on, as far as it lies in one piece */
static void ah_next(Stv *v, u64 id, u64 b, u64 n) {
    TKey k = key_(id, K_EXT, b < RUN ? 0 : b - RUN + 1); int l; const Ext *q; u64 at = 0, m = 0, c = n < FAR_ ? n : FAR_; if (ah.on == 1) return; ah.on = 0; if (!ah.buf && !(ah.buf = page_alloc(FAR_ * B))) return;
    while ((q = next_(v, &k, &l)) && k.id == id && k.x >> 56 == K_EXT) { u64 o = k.x << 8 >> 8, s; if (!ext_ok(v, q, l)) return; if (o + q->n <= b + m) { k.x++; continue; } if (o > b + m || (m && q->at + (b + m - o) != at + m)) break; s = b + m - o; if (!m) at = q->at + s; m += q->n - s; if (m >= c) { m = c; break; } k.x++; }
    if (m < 64 || !ssd_begin(v->b, v->base + at * (B / v->ss), m * B, ah.buf)) return; ah.v = v; ah.at = at; ah.n = (u32)m; ah.on = 1;
}
static int write_(Stv *v, u64 id, u64 b, u64 n, const u8 *p, u64 have) {      /* whole blocks. have: so many the file has already */
    while (n) {
        u32 got, i, m; u64 at; Ext e; const u8 *d = p; int l; m = aligned(v, p) ? n < FAR_ ? (u32)n : FAR_ : n < BIG / B ? (u32)n : BIG / B; if (!(at = take(v, m, &got, 0))) return 0;      /* a drive takes 4 MB at once four times as fast as 1 MB after another */ if (!aligned(v, p)) memcpy(v->big, p, (u64)got * B), d = v->big; if (!io(v, at, got, (void *)d, 1)) return 0;
        if (b < have && !punch(v, id, b, got)) return 0;
        for (i = 0; i < got; ) {
            const Ext *q; TKey k; u32 o = (u32)((b + i) % RUN), j, c = RUN - o; if (c > got - i) c = got - i; k = key_(id, K_EXT, b + i); if (o) { TKey kk = key_(id, K_EXT, b + i - o); q = look(v, kk, &l); if (q && ext_ok(v, q, l) && q->n == o && q->at + o == at + i && q->gen == (u32)v->gen) { memcpy(&e, q, l); sums_(p + (u64)i * B, c, e.crc + o); e.n = o + c; if (!put_(v, kk, &e, 16 + e.n * 4)) return 0; i += c; continue; } }
            e.at = at + i; e.n = c; e.gen = (u32)v->gen; sums_(p + (u64)i * B, c, e.crc); if (!put_(v, k, &e, 16 + c * 4)) return 0; i += c; }
        p += (u64)got * B; b += got; n -= got; trim(v);
    } return 1;
}
static void stamp(u8 *t) { Clock c = now(); t[0] = (u8)c.year; t[1] = (u8)(c.year >> 8); t[2] = c.month; t[3] = c.day; t[4] = c.hour; t[5] = c.min; t[6] = c.sec; t[7] = 0; }
static int note(Stv *v, Ino *i) { i->d.size = i->had; i->touched = 0; return put_(v, key_(i->id, K_INODE, 0), &i->d, sizeof i->d); }
/* What was written to a file waits in its buffer (wb), up to 1 MB. A commit has to have all of that, or something later would be there after a power cut and something earlier not. So whoever commits empties the buffers first, and there is always
 * room enough kept for it: held_ is how much (step_). drains: one is being emptied just now, and then a commit only comes when there is really no other way */
static int drain(Stv *v, Ino *i); static u64 held_(Stv *v) { Ino *i; u64 n = 0; for (i = v->files; i; i = i->next) if (i->wn && !i->gone) n += i->wn / B + 3; return n; }
static int room_for(Stv *v, Ino *me, u64 need) { Ino *i; if (!v->drains) { for (i = v->files; i; i = i->next) if (i != me && !drain(v, i)) return 0; } else if (need + 3 + spare(v) <= v->nfree) return 1; return commit_(v); }
static int store(Stv *v, Ino *i, u64 pos, const u8 *p, u64 n) {
    u64 end = pos + n, size = end > i->had ? end : i->had, have = blocks_(i->had); static u8 *tmp; int l; if (!tmp && !(tmp = page_alloc(B))) return 0; if (v->bad || v->ro) return 0; i->rn = 0; stamp(i->d.changed);
    if (n / B + 300 + held_(v) + spare(v) > v->nfree && v->waiting && !room_for(v, i, n / B)) return 0; if (n / B + 3 + spare(v) > v->nfree) return 0;      /* only here, between two whole steps */
    if (size <= INL) { const void *q = look(v, key_(i->id, K_DATA, 0), &l); memset(tmp, 0, INL); if (q && l <= INL) memcpy(tmp, q, l); memcpy(tmp + pos, p, n); i->had = size; return put_(v, key_(i->id, K_DATA, 0), tmp, (int)size) && note(v, i); }
    if (i->had && i->had <= INL) { const void *q = look(v, key_(i->id, K_DATA, 0), &l); memset(tmp, 0, B); if (q && l <= INL) memcpy(tmp, q, l); if (!write_(v, i->id, 0, 1, tmp, 0)) return 0; if (q) del_(v, key_(i->id, K_DATA, 0)); have = 1; }
    while (n) {
        u32 off = (u32)(pos % B), m; if (off || n < B) { m = B - off; if (m > n) m = (u32)n; if (pos / B < have) { if (!read_(v, i->id, pos / B, 1, tmp)) return 0; if (i->had / B == pos / B && i->had % B) memset(tmp + i->had % B, 0, B - i->had % B); } else memset(tmp, 0, B); memcpy(tmp + off, p, m); if (!write_(v, i->id, pos / B, 1, tmp, have)) return 0; } else { m = (u32)(n > FAR_ * B ? FAR_ * B : n) & ~(B - 1); if (!write_(v, i->id, pos / B, m / B, p, have)) return 0; }
        pos += m; p += m; n -= m; if (pos > i->had) i->had = pos;
    } return note(v, i);
}
static int drain(Stv *v, Ino *i) { u32 n = i->wn; int ok; i->wn = 0; if (n && !i->gone) { v->drains++; ok = store(v, i, i->wpos, i->wb, n); v->drains--; if (!ok) { i->size = i->had; return 0; } } return 1; }
static int fetch(Stv *v, Ino *i, u64 pos, u64 n, u8 *p) {               /* inside of the file */
    static u8 *one; int l; if (!one && !(one = page_alloc(B))) return 0; if (i->had <= INL) { const u8 *q = look(v, key_(i->id, K_DATA, 0), &l); u64 k = q && pos < (u64)l ? l - pos : 0; if (v->bad && !q) return 0; if (k > n) k = n; if (k) memcpy(p, q + pos, k); if (k < n) memset(p + k, 0, n - k); return 1; }
    while (n) { u32 off = (u32)(pos % B); u64 m; if (off || n < B) { m = B - off; if (m > n) m = n; if (!read_(v, i->id, pos / B, 1, one)) return 0; memcpy(p, one + off, m); } else { m = n & ~(u64)(B - 1); if (!read_(v, i->id, pos / B, m / B, p)) return 0; } p += m; pos += m; n -= m; } return 1;
}
static int sync_(Stv *v) { Ino *i; int ok = 1; for (i = v->files; i; i = i->next) if (!drain(v, i)) ok = 0; return commit_(v) && ok; }
int stdfs_hold;      /* a file is being replaced: not in the middle of that (fs.c) */
static int step_(Stv *v) { trim(v); return !stdfs_hold && (v->ndirty > MANY || v->npend > 200000 || (v->waiting && v->nfree < held_(v) + 2 * (BIG / B) + 600 + spare(v))) ? sync_(v) : !v->bad; }      /* before something new begins: not too much at once */

/* ---- names ---- */
static int fold(int c) { return c < 'A' ? c : c <= 'Z' ? c + 32 : c < 0xC0 ? c : c <= 0xDE ? c == 0xD7 ? c : c + 32 : c >= 0x100 && c < 0x130 ? c | 1 : c >= 0x14A && c < 0x178 ? c | 1 : c >= 0x391 && c <= 0x3A9 ? c + 32 : c >= 0x410 && c <= 0x42F ? c + 32 : c >= 0x400 && c <= 0x40F ? c + 80 : c; }
static int name8(const u16 *s, u8 *o) { int n = 0; for (; *s; s++) { int c = *s; if (c < 0x80) o[n++] = c; else if (c < 0x800) o[n++] = 0xC0 | c >> 6, o[n++] = 0x80 | (c & 63); else o[n++] = 0xE0 | c >> 12, o[n++] = 0x80 | (c >> 6 & 63), o[n++] = 0x80 | (c & 63); } return n; }
static int name16(const u8 *p, int l, u16 *o) { int n = 0, i = 0; while (i < l && n < 255) { int c = p[i++]; if (c >= 0xE0 && i + 1 < l) c = (c & 15) << 12 | (p[i] & 63) << 6 | (p[i + 1] & 63), i += 2; else if (c >= 0xC0 && i < l) c = (c & 31) << 6 | (p[i] & 63), i++; o[n++] = c ? c : '?'; } o[n] = 0; return n; }
static u64 hash_(Stv *v, const u16 *s) { u64 h = 0xcbf29ce484222325ULL ^ *(u64 *)v->hd.uuid; for (; *s; s++) { h = (h ^ (u64)fold(*s)) * 0x100000001b3ULL; h ^= h >> 29; } h *= 0xff51afd7ed558ccdULL; return (h ^ h >> 33) & 0x00ffffffffffffffULL; }
static int alike(const u16 *a, const u16 *b) { while (*a && fold(*a) == fold(*b)) a++, b++; return *a == *b; }
typedef struct { u64 id; u8 dir, rest; u16 len; } Dent;
/* a name in a folder. Gives where it is in the value, -1: not there */
static int dfind(const u8 *q, int l, const u16 *name, Dent *d) { int o = 0; while (o + 12 <= l) { u16 nm[260]; memcpy(d, q + o, 12); if (!d->len || o + 12 + d->len > l) break; name16(q + o + 12, d->len, nm); if (!name || alike(nm, name)) return o; o += 12 + d->len; } return -1; }
static u64 find_(Stv *v, u64 dir, const u16 *name) { int l; Dent d; const u8 *q = look(v, key_(dir, K_NAME, hash_(v, name)), &l); return q && dfind(q, l, name, &d) >= 0 ? d.id : 0; }
static int name_in(Stv *v, u64 dir, const u16 *name, u64 id, int isdir) { u8 b[LEAF], *n8 = b; TKey k = key_(dir, K_NAME, hash_(v, name)); int l = 0; const u8 *q = look(v, k, &l); Dent d; if (q) memcpy(b, q, l); else l = 0; if (l + 12 + 765 > LEAF) return 0; d.id = id; d.dir = isdir; d.rest = 0; d.len = name8(name, n8 + l + 12); memcpy(b + l, &d, 12); return put_(v, k, b, l + 12 + d.len); }
static int name_out(Stv *v, u64 dir, const u16 *name) { u8 b[LEAF]; TKey k = key_(dir, K_NAME, hash_(v, name)); int l, o, z; const u8 *q = look(v, k, &l); Dent d; if (!q || (o = dfind(q, l, name, &d)) < 0) return 0; memcpy(b, q, l); z = 12 + d.len; memmove(b + o, b + o + z, l - o - z); return l == z ? del_(v, k) : put_(v, k, b, l - z); }
static int inode_(Stv *v, u64 id, Inode *d) { int l; const void *q = look(v, key_(id, K_INODE, 0), &l); if (!q || l != sizeof *d) return 0; memcpy(d, q, sizeof *d); return 1; }
static void touch_(Stv *v, u64 dir) { Inode d; Ino *i; if (!inode_(v, dir, &d)) return; stamp(d.changed); put_(v, key_(dir, K_INODE, 0), &d, sizeof d); for (i = v->files; i; i = i->next) if (i->id == dir) i->d = d; }
static int empty_(Stv *v, u64 dir) { TKey k = key_(dir, K_NAME, 0); int l; const void *q = next_(v, &k, &l); return !v->bad && !(q && k.id == dir && k.x >> 56 == K_NAME); }
static int within(Stv *v, u64 id, u64 top) { Inode d; int n = 0; while (id != ROOT && n++ < 4096) { if (id == top) return 1; if (!inode_(v, id, &d)) return 1; id = d.up; } return n >= 4096; }

/* ---- as the firmware has it ---- */
static Ino *ino_get(Stv *v, u64 id) { Ino *i; for (i = v->files; i; i = i->next) if (i->id == id && !i->gone) { i->refs++; return i; } if (!(i = calloc(1, sizeof *i))) return 0; i->id = id; if (!inode_(v, id, &i->d)) { free(i); return 0; } i->size = i->had = i->d.size; i->refs = 1; i->next = v->files; v->files = i; return i; }
static void ino_put(Stv *v, Ino *i) { Ino **q; if (--i->refs) return; for (q = &v->files; *q && *q != i; q = &(*q)->next); if (*q) *q = i->next; if (i->wb) page_free(i->wb, BIG); if (i->rb) page_free(i->rb, RA); free(i); }
static EFI_STATUS s_open(void *t, EFI_FILE **o, u16 *name, u64 mode, u64 attr);
static void drop(Stv *v) { int i; if (v->open || !v->over) return; if (ah.v == v) ah_off(); for (i = 0; i < HASH; i++) while (v->h[i]) forget_(v, v->h[i]); if (v->big) page_free(v->big, BIG); if (v->map) page_free(v->map, v->nmap * B); if (v->busy) page_free(v->busy, v->nmap * B); free(v->mdirty); free(v->mdone); free(v->mcrc); free(v->mslot); free(v->pend); free(v->lent); free(v); }
/* lazy: a program made a file, gave it another name ... Nobody has to wait for the drive: all changes become true in one step, in their order, a second later at most (stdfs_rest). To have each of them on the drive at once took 0.6 ms, and a program makes thousands */
int stdfs_lazy;
static EFI_STATUS s_flush(void *t) { Hd *h = t; if (h->v->over) return E_(7); if (!h->wr || (stdfs_lazy && !h->v->bad)) return 0; return sync_(h->v) ? 0 : E_(h->v->bad ? 7 : 11); }
static EFI_STATUS s_close(void *t) { Hd *h = t; Stv *v = h->v; EFI_STATUS r = 0; if (!v->over && h->wr && !drain(v, h->i)) r = E_(v->bad ? 7 : 11); if (h->wr) v->wrote = ticks_ms(); ino_put(v, h->i); v->open--; free(h); drop(v); return r; }
static EFI_STATUS s_delete(void *t) {
    Hd *h = t; Stv *v = h->v; Ino *i = h->i; int ok = !v->over && h->wr && i->id != ROOT && !v->bad && !v->ro && !i->gone; if (ok) step_(v); if (ok && i->d.dir && !empty_(v, i->id)) ok = 0;
    if (ok) { i->wn = 0; ok = name_out(v, h->up, h->name) && punch(v, i->id, 0, blocks_(i->had) + 1); if (ok) { if (i->had && i->had <= INL) del_(v, key_(i->id, K_DATA, 0)); ok = del_(v, key_(i->id, K_INODE, 0)); i->gone = 1; touch_(v, h->up); } if (!ok) broken(v, "a file could not be deleted completely"); v->wrote = ticks_ms(); }
    s_close(t); return ok ? 0 : 2;
}
static void when(const u8 *b, EFI_TIME *t) { t->Year = b[0] | b[1] << 8; t->Month = b[2]; t->Day = b[3]; t->Hour = b[4]; t->Minute = b[5]; t->Second = b[6]; }
static u64 fill_(const Inode *d, u64 size, const u16 *name, u64 room, EFI_FILE_INFO *o) { int l = 0; u64 n; while (name[l]) l++; n = 80 + 2 * (l + 1); if (room < n) return 0; memset(o, 0, 80); o->Size = n; o->FileSize = d->dir ? 0 : size; o->PhysicalSize = d->dir || size <= INL ? 0 : blocks_(size) * B; o->Attr = d->dir ? 0x10 | (d->attr & 7) : d->attr & 0x27; when(d->made, &o->Create); when(d->changed, &o->Modify); o->Access = o->Modify; memcpy(o->Name, name, 2 * (l + 1)); return n; }
static EFI_STATUS s_read(void *t, u64 *n, void *p) {
    Hd *h = t; Stv *v = h->v; Ino *i = h->i; u64 k = *n; if (v->over || i->gone) { *n = 0; return E_(7); } trim(v);
    if (i->d.dir) {                                                   /* h->next: behind the last one that was given; its low bits count those with the same hash */
        for (;;) { int l, o = 0, c = (int)h->pos; const u8 *q; Dent d; Inode e; u16 nm[260]; TKey f = h->next; u64 a; q = next_(v, &f, &l); if (!q || f.id != i->id || f.x >> 56 != K_NAME) { *n = 0; return v->bad && !q ? E_(7) : 0; } if (cmp_(f, h->next)) c = 0; h->next = f; while (c-- && o + 12 <= l) { memcpy(&d, q + o, 12); o += 12 + d.len; }
            if (o + 12 > l) { h->next.x++; h->pos = 0; continue; } memcpy(&d, q + o, 12); if (!d.len || o + 12 + d.len > l) { h->next.x++; h->pos = 0; continue; } name16(q + o + 12, d.len, nm); if (!inode_(v, d.id, &e)) { h->pos++; continue; } { Ino *x; a = e.size; for (x = v->files; x; x = x->next) if (x->id == d.id) a = x->size; } if (!(a = fill_(&e, a, nm, k, p))) { *n = 700; return E_(5); } h->pos++; *n = a; return 0; }
    }
    if (h->pos >= i->size) { *n = 0; return 0; } if (k > i->size - h->pos) k = i->size - h->pos; if (i->wn && !drain(v, i)) { *n = 0; return E_(7); }
    if (k < RA / 4 && i->size > INL) { if (!(i->rn && h->pos >= i->rpos && h->pos + k <= i->rpos + i->rn)) { u64 a = h->pos & ~(u64)(B - 1), m = i->size - a; if (!i->rb && !(i->rb = page_alloc(RA))) goto plain; if (h->pos != i->rpos + i->rn && h->pos) m = m > 32768 ? 32768 : m; if (m > RA) m = RA; if (a + m < h->pos + k) m = h->pos + k - a; i->rn = 0; if (!fetch(v, i, a, m, i->rb)) { *n = 0; return E_(7); } i->rpos = a; i->rn = (u32)m; } memcpy(p, i->rb + (h->pos - i->rpos), k); }      /* small pieces, one after the other: more is read at once */
    else { plain: if (!fetch(v, i, h->pos, k, p)) { *n = 0; return E_(7); } } { int on = k >= (1 << 20) && i->id == ah_id && h->pos == ah_pos; h->pos += k; *n = k; if (k >= (1 << 20)) ah_id = i->id, ah_pos = h->pos; if (on && !(h->pos % B) && h->pos < i->had) ah_next(v, i->id, h->pos / B, (i->had - h->pos + B - 1) / B); } return 0;
}
static EFI_STATUS s_write(void *t, u64 *n, void *p) {
    Hd *h = t; Stv *v = h->v; Ino *i = h->i; u64 k = *n, done = 0; if (v->over || !h->wr || i->d.dir || i->gone || v->ro || v->bad) { *n = 0; return E_(8); } if (!k) return 0; if (h->pos + k > (u64)1 << 50) { *n = 0; return E_(2); } step_(v); if (k / B + 8 + held_(v) + spare(v) > v->nfree + v->waiting) { *n = 0; return E_(11); }      /* with what still waits in the buffers: who was told that it is written has it */ v->wrote = ticks_ms();
    while (done < k) {
        u64 m = k - done, e = BIG - (h->pos & (BIG - 1)); if (e == BIG && m >= 2 * BIG && !i->wn) e = m >= FAR_ * B ? FAR_ * B : m & ~(u64)(BIG - 1); if (m > e) m = e; if (i->wn && (h->pos != i->wpos + i->wn || i->wn + m > BIG)) if (!drain(v, i)) goto no; if (!i->wn && m >= BIG) { if (!store(v, i, h->pos, (u8 *)p + done, m)) goto no; } else { if (!i->wb && !(i->wb = page_alloc(BIG))) goto no; if (!i->wn) i->wpos = h->pos; memcpy(i->wb + i->wn, (u8 *)p + done, m); i->wn += (u32)m; if (!((h->pos + m) & (BIG - 1)) && !drain(v, i)) goto no; }
        i->rn = 0; h->pos += m; done += m; if (h->pos > i->size) i->size = h->pos; if (v->ndirty > MANY) sync_(v);
    } return 0;
no: *n = done; i->size = i->had; return E_(v->bad ? 7 : 11);
}
static EFI_STATUS s_getpos(void *t, u64 *p) { *p = ((Hd *)t)->pos; return 0; }
static EFI_STATUS s_setpos(void *t, u64 p) { Hd *h = t; if (h->i->d.dir) { if (p) return E_(3); h->pos = 0; h->next = key_(h->i->id, K_NAME, 0); return 0; } h->pos = p == ~(u64)0 ? h->i->size : p; return 0; }
static EFI_STATUS s_getinfo(void *t, EFI_GUID *g, u64 *n, void *p) {
    static const EFI_GUID a = G_FINFO, b = G_FSINFO; Hd *h = t; Stv *v = h->v; if (v->over) return E_(7); if (!memcmp(g, &a, 16)) { u64 k = fill_(&h->i->d, h->i->size, h->name, *n, p); if (!k) { *n = 700; return E_(5); } *n = k; return 0; }
    if (!memcmp(g, &b, 16)) { EFI_FS_INFO *i = p; u64 f = v->nfree + v->waiting, r = spare(v); int k; if (*n < 72) { *n = 72; return E_(5); } memset(i, 0, 72); i->Size = 72; i->ReadOnly = v->ro || v->bad; i->VolSize = v->blocks * B; i->FreeSpace = f > r ? (f - r) * B : 0; i->BlockSize = B; for (k = 0; k < 15 && v->hd.label[k]; k++) i->Label[k] = (u8)v->hd.label[k]; *n = 72; return 0; } return E_(3);
}
static int walk(Stv *v, u64 from, u64 up, const u16 *p, u64 *id, u64 *in, u16 *last) {      /* 2: there, 1: everything but the last name, 0: no */
    u64 c = from; int hit = 2; Inode d; if (*p == '\\') c = ROOT, up = ROOT, last[0] = 0; *in = up;
    while (*p) { int l = 0; u16 nm[260]; if (*p == '\\') { p++; continue; } while (*p && *p != '\\') { if (l > 254) return 0; if (*p < 32 || (*p < 128 && strchr("\"*/:<>?|", *p))) return 0; nm[l++] = *p++; } nm[l] = 0; if (l == 1 && nm[0] == '.') continue; if (l == 2 && nm[0] == '.' && nm[1] == '.') return 0; if (hit == 1 || !inode_(v, c, &d) || !d.dir) return 0; *in = c; memcpy(last, nm, (l + 1) * 2); { u64 x = find_(v, c, nm); if (v->bad && !x) return 0; if (x) c = x; else hit = 1; } }
    *id = c; return hit;
}
static void real_name(Stv *v, u64 dir, u16 *name) { int l, o; Dent d; const u8 *q = look(v, key_(dir, K_NAME, hash_(v, name)), &l); if (q && (o = dfind(q, l, name, &d)) >= 0) name16(q + o + 12, d.len, name); }      /* as it was given, not as it was asked for */
/* shorter than it was. What is behind the end in the last block becomes zeros: the file may grow again */
static int shorten(Stv *v, Ino *i, u64 size) {
    static u8 *one; u64 had; if (!one && !(one = page_alloc(B))) return 0; if (!drain(v, i)) return 0; i->rn = 0; had = i->had; if (size >= had) return 1; if (4 + spare(v) > v->nfree && v->waiting && !sync_(v)) return 0; if (4 + spare(v) > v->nfree) return 0; memset(one, 0, B);
    if (size && size <= INL && !fetch(v, i, 0, size, one)) return 0;
    if (had <= INL) { if (!del_(v, key_(i->id, K_DATA, 0))) return 0; } else if (size <= INL) { if (!punch(v, i->id, 0, blocks_(had))) return 0; }
    else { if (size % B) { if (!read_(v, i->id, size / B, 1, one)) return 0; memset(one + size % B, 0, B - size % B); if (!write_(v, i->id, size / B, 1, one, blocks_(had))) return 0; } if (blocks_(had) > blocks_(size) && !punch(v, i->id, blocks_(size), blocks_(had) - blocks_(size))) return 0; }
    if (size && size <= INL && !put_(v, key_(i->id, K_DATA, 0), one, (int)size)) return 0; i->had = i->size = size; stamp(i->d.changed); return note(v, i);
}
static EFI_STATUS s_setinfo(void *t, EFI_GUID *g, u64 n, void *p) {      /* another length, another name, or another folder */
    static const EFI_GUID a = G_FINFO; Hd *h = t; Stv *v = h->v; EFI_FILE_INFO *i = p; u64 to, in; u16 nm[260]; int r, k; (void)n; if (v->over || memcmp(g, &a, 16)) return E_(3); if (!h->wr || h->i->id == ROOT || h->i->gone || v->bad || v->ro) return E_(8); step_(v); if (!h->i->d.dir && i->FileSize < h->i->size && !shorten(v, h->i, i->FileSize)) return E_(v->bad ? 7 : 11);
    if (!h->i->d.dir && i->FileSize > h->i->size) { u64 was = h->pos, one = 1; u8 z = 0; EFI_STATUS e; h->pos = i->FileSize - 1; e = s_write(h, &one, &z); h->pos = was; if (EFI_ERR(e)) return e; }      /* longer: zeros, which need no room until they are written */
    nm[0] = 0; r = walk(v, h->up, h->up, i->Name, &to, &in, nm); if (!r || !nm[0]) return E_(14); if (r == 2 && to != h->i->id) return E_(15); for (k = 0; nm[k] && nm[k] == h->name[k]; k++); if (in == h->up && nm[k] == h->name[k]) return 0; if (h->i->d.dir && within(v, in, h->i->id)) return E_(2);
    if (!drain(v, h->i)) return E_(11); if (!name_out(v, h->up, h->name) || !name_in(v, in, nm, h->i->id, h->i->d.dir)) { broken(v, "a file could not be renamed"); return E_(7); } h->i->d.up = in; if (!note(v, h->i)) return E_(7); if (h->up != in) touch_(v, h->up); touch_(v, in); h->up = in; memcpy(h->name, nm, sizeof nm); return stdfs_lazy ? v->bad ? E_(7) : 0 : sync_(v) ? 0 : E_(7);
}
static Hd *handle(Stv *v, u64 id, u64 up, const u16 *name, int wr) {
    Hd *h = calloc(1, sizeof *h); int k; if (!h) return 0; if (!(h->i = ino_get(v, id))) { free(h); return 0; } h->f.Rev = 0x10000; h->f.Open = s_open; h->f.Close = s_close; h->f.Delete = s_delete; h->f.Read = s_read; h->f.Write = s_write; h->f.GetPosition = s_getpos; h->f.SetPosition = s_setpos; h->f.GetInfo = s_getinfo; h->f.SetInfo = s_setinfo; h->f.Flush = s_flush;
    h->v = v; h->up = up; for (k = 0; k < 259 && name[k]; k++) h->name[k] = name[k]; h->wr = wr; h->next = key_(id, K_NAME, 0); v->open++; return h;
}
static int make_(Stv *v, u64 in, const u16 *name, int dir, int attr, u64 *id) { Inode d; memset(&d, 0, sizeof d); d.up = in; d.dir = dir; d.attr = attr & 0x27; d.gen = (u32)v->gen; stamp(d.made); stamp(d.changed); *id = v->id++; if (!put_(v, key_(*id, K_INODE, 0), &d, sizeof d) || !name_in(v, in, name, *id, dir)) return broken(v, "a new file found no place in the index"); touch_(v, in); return 1; }
static EFI_STATUS s_open(void *t, EFI_FILE **o, u16 *name, u64 mode, u64 attr) {
    Hd *h = t, *k; Stv *v = h->v; u64 id, in; u16 nm[260]; int r, wr = (mode & 2) != 0; if (v->over || h->i->gone) return E_(12); if (wr && (v->ro || v->bad)) return E_(8); step_(v); memcpy(nm, h->name, sizeof nm);
    if (!(r = walk(v, h->i->id, h->up, name, &id, &in, nm))) return E_(14); if (r == 1) { if (!(mode >> 63) || !wr) return E_(14); if (v->nfree + v->waiting < 300) return E_(11); if (!make_(v, in, nm, (attr & 0x10) != 0, (int)attr, &id)) return E_(7); v->wrote = ticks_ms(); } else if (id != ROOT) real_name(v, in, nm); if (!(k = handle(v, id, in, nm, wr))) return E_(9); *o = &k->f; return 0;
}

/* ---- a drive ---- */
static u64 maps(u64 blocks) { return (blocks + 32767) / 32768; }
static Stv *vol_(EFI_BLK *b, u64 base, u64 blocks) {
    Stv *v = calloc(1, sizeof *v); u64 m = maps(blocks); if (!v) return 0; v->b = b; v->mid = b->Media->MediaId; v->ss = b->Media->BlockSize; v->base = base; v->blocks = blocks; v->nmap = m; v->first = MAP0 + 2 * m; v->big = page_alloc(BIG); v->map = page_alloc(m * B); v->busy = page_alloc(m * B); v->mdirty = calloc(1, m); v->mdone = calloc(1, m / 128 + 1); v->mcrc = calloc(m, 4); v->mslot = calloc(1, m);
    if (!v->big || !v->map || !v->busy || !v->mdirty || !v->mdone || !v->mcrc || !v->mslot) { v->over = 1; drop(v); return 0; } memset(v->map, 0, m * B); memset(v->busy, 0, m * B); v->mhint = v->first; v->hint = v->first + (blocks - v->first) / 64; return v;
}
static int fits(EFI_BLK *b, u64 base, u64 blocks) { u32 s = b->Media->BlockSize; return s >= 512 && s <= B && !(s & (s - 1)) && blocks >= 2048 && blocks < (u64)1 << 34 && base + blocks * (B / s) <= b->Media->LastBlock + 1; }
/* makes one out of so many blocks of 4 KB, from the drive's own block base on. What was there is lost */
int stdfs_make(EFI_BLK *b, u64 base, u64 blocks, const u8 *uuid, const char *label) {
    Stv *v; Node *r; u64 g, c; int ok = 0; Inode d; if (!fits(b, base, blocks) || b->Media->ReadOnly || !(v = vol_(b, base, blocks))) return 0; memcpy(v->hd.magic, "STDfs\0\0\1", 8); v->hd.version = VERSION; memcpy(v->hd.uuid, uuid, 16); snprintf(v->hd.label, sizeof v->hd.label, "%s", label); v->hd.blocks = blocks; v->tag = *(u32 *)uuid ^ *(u32 *)(uuid + 8); v->gen = 1; v->id = 16;
    memset(v->big, 0, BIG); if (!io(v, 0, MAP0, v->big, 1) || !io(v, blocks - HEADS, HEADS, v->big, 1)) goto out;      /* no head of an earlier one may stay */
    bits(v->map, 0, v->first, 1); bits(v->map, blocks - HEADS, HEADS, 1); if (blocks & 32767) bits(v->map, blocks, v->nmap * 32768 - blocks, 1); v->nfree = blocks - HEADS - v->first; for (c = 0; c < v->nmap; c++) v->mdirty[c] = 1;
    if (!(r = fresh_(v, 0))) goto out; v->hd.root = r->at; v->hd.root_gen = 1; v->hd.level = 0; { static const u64 z[128]; for (g = 0; g < (v->nmap + 127) / 128; g++) if (!put_(v, key_(0, K_MAP, g), z, sizeof z)) goto out; }
    memset(&d, 0, sizeof d); d.dir = 1; d.up = ROOT; stamp(d.made); stamp(d.changed); if (!put_(v, key_(ROOT, K_INODE, 0), &d, sizeof d)) goto out; v->changed = 1; ok = commit_(v);
out: v->over = 1; drop(v); return ok;
}
/* the root folder, or 0 and why */
EFI_FILE *stdfs_open(EFI_BLK *b, u64 base, u64 blocks, int ro, char *why, int nwhy) {
    Stv *v = 0; u8 *q; Head best; int i, k, any = 0, l; u64 g, c; Hd *h; static const u16 none[1]; memset(&best, 0, sizeof best); snprintf(why, nwhy, "there is no STDfs"); if (!fits(b, base, blocks) || !(q = page_alloc(HEADS * B))) return 0;
    for (k = 0; k < 2; k++) { if (EFI_ERR(b->Read(b, b->Media->MediaId, base + (k ? blocks - HEADS : HEAD0) * (B / b->Media->BlockSize), HEADS * B, q))) { snprintf(why, nwhy, "the drive cannot be read"); continue; } for (i = 0; i < HEADS; i++) { Head *x = (Head *)(q + i * B); if (memcmp(x->magic, "STDfs\0\0\1", 8) || *(u32 *)(q + (i + 1) * B - 4) != sum_(x, B - 4)) continue; if (x->gen > best.gen) best = *x, any = 1; } } page_free(q, HEADS * B); if (!any) return 0;
    if (best.version > VERSION || best.need) { snprintf(why, nwhy, "a newer version of sildenOS made it"); return 0; } if (best.blocks != blocks || !(v = vol_(b, base, blocks))) { snprintf(why, nwhy, "its size is not right"); return 0; }
    v->hd = best; v->hd.label[63] = 0; v->tag = *(u32 *)best.uuid ^ *(u32 *)(best.uuid + 8); v->gen = best.gen + 1; v->id = best.next_id; v->ro = ro || b->Media->ReadOnly; snprintf(why, nwhy, "its index is damaged"); if (best.root < v->first || best.root >= blocks - HEADS || best.level >= DEEP || !root_(v)) goto no;
    for (g = 0; g < (v->nmap + 127) / 128; g++) { const u32 *e = look(v, key_(0, K_MAP, g), &l); if (!e || l != 1024) goto no; for (i = 0; i < 128 && g * 128 + i < v->nmap; i++) v->mcrc[g * 128 + i] = e[i * 2], v->mslot[g * 128 + i] = e[i * 2 + 1] & 1; }
    for (c = 0; c < v->nmap; ) { u32 n = v->nmap - c > BIG / B / 2 ? BIG / B / 2 : (u32)(v->nmap - c); if (!io(v, MAP0 + c * 2, n * 2, v->big, 0)) goto no; for (i = 0; i < (int)n; i++) { u8 *m = v->big + (i * 2 + v->mslot[c + i]) * B; if (sum_(m, B) != v->mcrc[c + i]) { snprintf(why, nwhy, "its map is damaged"); goto no; } memcpy(v->map + (c + i) * B, m, B); } c += n; }
    for (c = 0; c < v->nmap * 512; c++) { u64 w = ((u64 *)v->map)[c]; if (w == ~(u64)0) continue; if (!w) { v->nfree += 64; continue; } for (i = 0; i < 64; i++) v->nfree += !(w >> i & 1); } if (!(h = handle(v, ROOT, ROOT, none, 1))) goto no; if (!h->i->d.dir) { s_close(&h->f); goto no; } why[0] = 0; return &h->f;
no: v->over = 1; drop(v); return 0;
}
/* from time to time: a second after the last writing, all of it is on the drive. now: at once */
int stdfs_rest(EFI_FILE *root, int now_) { Stv *v = ((Hd *)root)->v; Ino *i; int any = v->changed; for (i = v->files; i; i = i->next) any |= i->wn != 0; if (!any || v->bad || v->ro || (!now_ && ticks_ms() - v->wrote < 1000 && ticks_ms() - v->done < 5000)) return !v->bad;      /* a second after the last change, and every five while something writes all the time */ return sync_(v); }
void stdfs_shut(EFI_FILE *root) { Hd *h = (Hd *)root; Stv *v = h->v; stdfs_rest(root, 1); v->over = 1; s_close(root); }
const char *stdfs_facts(EFI_FILE *root, u64 *o) { Stv *v = ((Hd *)root)->v; o[0] = v->blocks * B; o[1] = (v->nfree + v->waiting) * B; o[2] = v->hd.gen; o[3] = v->commits; o[4] = v->sums; o[5] = v->hd.level + 1; o[6] = v->nnode; o[7] = v->ro; return v->bad ? v->why : ""; }

/* ---- room lent to swap.c. Pieces of 1 MB that are free on the drive, now and in every state that a start could find, are kept out of what take() gives. The drive never hears of it: nothing about them
 * is written into the map or the tree. So reading and writing them needs neither, no commit goes on around them, no copy is made of them, and after a power cut they are simply free, whatever is in them ---- */
/* up to want pieces, with those that are lent already, as long as so many bytes stay free. How many there are now */
u32 stdfs_lend(EFI_FILE *root, u32 want, u64 leave) {
    Stv *v = ((Hd *)root)->v; u64 c, w, n = v->nmap * 32768 / LEND, *l; if (v->over || v->bad || v->ro || want <= v->nlent || !(l = realloc(v->lent, (u64)want * 8))) return v->nlent; v->lent = l; leave = leave / B + spare(v);
    for (c = v->hint / LEND, w = 0; w < n && v->nlent < want && v->nfree >= leave + LEND; w++, c++) { const u64 *m, *b; if (c >= n) c = 0; m = (u64 *)v->map + c * 4; b = (u64 *)v->busy + c * 4; if (m[0] | m[1] | m[2] | m[3] | b[0] | b[1] | b[2] | b[3] || c * LEND < v->first || (c + 1) * LEND > v->blocks - HEADS) continue; bits(v->busy, c * LEND, LEND, 1); v->nfree -= LEND; v->lent[v->nlent++] = c * LEND; }
    if (!v->nlent) free(v->lent), v->lent = 0; return v->nlent;
}
/* only the first n stay lent, the others are free room again */
void stdfs_lend_less(EFI_FILE *root, u32 n) { Stv *v = ((Hd *)root)->v; while (v->nlent > n) bits(v->busy, v->lent[--v->nlent], LEND, 0), v->nfree += LEND; }
void stdfs_lend_end(EFI_FILE *root) { Stv *v = ((Hd *)root)->v; u32 i; for (i = 0; i < v->nlent; i++) bits(v->busy, v->lent[i], LEND, 0); v->nfree += (u64)v->nlent * LEND; v->nlent = 0; free(v->lent); v->lent = 0; }
/* n blocks from block at of a piece on. Nobody waits for the drive to finish: what is in there is worth nothing after a start */
int stdfs_lent_io(EFI_FILE *root, u32 piece, u32 at, u32 n, void *p, int wr) { Stv *v = ((Hd *)root)->v; u64 a; if (v->over || piece >= v->nlent || at + n > LEND || at + n < at || !aligned(v, p) || v->b->Media->MediaId != v->mid) return 0; a = v->base + (v->lent[piece] + at) * (B / v->ss); return !EFI_ERR(wr ? v->b->Write(v->b, v->mid, a, (u64)n * B, p) : v->b->Read(v->b, v->mid, a, (u64)n * B, p)); }

EFI_BLK *stdfs_blk(EFI_FILE *root) { return ((Hd *)root)->v->b; }      /* the drive it is on */
/* the longest row of lent pieces that lie behind each other: its first block on the drive, how many pieces */
u32 stdfs_lent_row(EFI_FILE *root, u64 *lba) { Stv *v = ((Hd *)root)->v; u32 i, j, best = 0; for (i = 0; i < v->nlent; i = j) { for (j = i + 1; j < v->nlent && v->lent[j] == v->lent[j - 1] + LEND; j++); if (j - i > best) best = j - i, *lba = v->base + v->lent[i] * (B / v->ss); } return best; }
u32 stdfs_sum(const void *page) { u32 s; sums_(page, 1, &s); return s; }

/* ---- is everything in order? ---- */
typedef struct { Stv *v; u8 *seen; u64 used, files, dirs, names, bytes; int deep, wrong; char *say; int nsay; } Chk;
static void oops(Chk *c, const char *f, u64 a) { if (!c->wrong++) snprintf(c->say, c->nsay, f, (int)a); klog("stdfs: check: "); klog(f, (int)a); klog("\n"); }
static void claim(Chk *c, u64 at, u32 n) { u32 i; for (i = 0; i < n; i++) { if (bit(c->seen, at + i)) { oops(c, "block %d is used twice", at + i); return; } bits(c->seen, at + i, 1, 1); c->used++; } }
static void visit(Chk *c, u64 at, u32 crc, u32 gen, int level, TKey lo, TKey hi, int last) {
    Stv *v = c->v; Node *n; int i; u8 *p; if (c->wrong > 20) return; claim(c, at, 1); if (!(n = load(v, at, crc, gen, level))) { oops(c, "the index is damaged at block %d", at); return; } if (!(p = malloc(B))) return; memcpy(p, n->p, B); { Top *t = (Top *)p; if (level) { Ptr *q = (Ptr *)(p + 32); for (i = 0; i < t->n; i++) { TKey a = i ? q[i].k : lo; int z = i + 1 == t->n; if (i && (cmp_(a, lo) < 0 || (!last && cmp_(a, hi) >= 0))) oops(c, "the index is out of order at block %d", at); visit(c, q[i].at, q[i].crc, q[i].gen, level - 1, a, z ? hi : q[i + 1].k, z && last); trim(v); } free(p); return; }
      { Slot *s = (Slot *)(p + 32); for (i = 0; i < t->n; i++) { int kind = (int)(s[i].k.x >> 56); u8 *d = p + s[i].off; if (cmp_(s[i].k, lo) < 0 || (!last && cmp_(s[i].k, hi) >= 0)) oops(c, "an entry is in the wrong place at block %d", at);
          if (kind == K_INODE) { Inode *e = (Inode *)d; if (s[i].len != sizeof *e) { oops(c, "file %d is not described", s[i].k.id); continue; } if (e->dir) c->dirs++; else c->files++, c->bytes += e->size; }
          else if (kind == K_EXT) { Ext *e = (Ext *)d; Inode f; u64 b = s[i].k.x << 8 >> 8; u32 j; if (!ext_ok(v, e, s[i].len)) { oops(c, "the list of blocks of file %d is damaged", s[i].k.id); continue; } claim(c, e->at, e->n); if (!inode_(v, s[i].k.id, &f)) oops(c, "blocks belong to file %d, which is not there", s[i].k.id); else if (b + e->n > blocks_(f.size) || f.size <= INL) oops(c, "file %d has blocks behind its end", s[i].k.id); if (c->deep) { if (!io(v, e->at, e->n, v->big, 0)) oops(c, "file %d cannot be read", s[i].k.id); else for (j = 0; j < e->n; j++) if (sum_(v->big + j * B, B) != e->crc[j]) { oops(c, "what is in file %d has changed on the drive", s[i].k.id); break; } } }
          else if (kind == K_NAME) { int o = 0; while (o + 12 <= s[i].len) { Dent e; Inode f; u16 nm[260]; memcpy(&e, d + o, 12); if (!e.len || o + 12 + e.len > s[i].len) { oops(c, "folder %d is damaged", s[i].k.id); break; } c->names++; name16(d + o + 12, e.len, nm); if (hash_(v, nm) != s[i].k.x << 8 >> 8) oops(c, "a name in folder %d is in the wrong place", s[i].k.id); if (!inode_(v, e.id, &f)) oops(c, "a name leads to file %d, which is not there", e.id); else if (f.up != s[i].k.id || f.dir != e.dir) oops(c, "file %d is in another folder than it says", e.id); o += 12 + e.len; } }
          else if (kind == K_DATA) { Inode f; if (!inode_(v, s[i].k.id, &f) || f.size != s[i].len) oops(c, "file %d is not as long as it says", s[i].k.id); } else if (kind != K_MAP) oops(c, "something unknown at block %d", at); } } }
    free(p);
}
/* 0: all is well. deep: the data is read too. o: files, folders, bytes, blocks in use */
int stdfs_check(EFI_FILE *root, int deep, u64 *o, char *say, int nsay) {
    Stv *v = ((Hd *)root)->v; Chk c; u64 i; TKey lo = { 0, 0 }; say[0] = 0; if (!v->ro && !sync_(v)) { snprintf(say, nsay, "%s", v->why[0] ? v->why : "it cannot be written to"); return 1; } memset(&c, 0, sizeof c); c.v = v; c.deep = deep; c.say = say; c.nsay = nsay; if (!(c.seen = page_alloc(v->nmap * B))) { snprintf(say, nsay, "not enough memory"); return 1; } memset(c.seen, 0, v->nmap * B);
    bits(c.seen, 0, v->first, 1); bits(c.seen, v->blocks - HEADS, HEADS, 1); if (v->blocks & 32767) bits(c.seen, v->blocks, v->nmap * 32768 - v->blocks, 1); visit(&c, v->hd.root, v->hd.root_crc, v->hd.root_gen, v->hd.level, lo, lo, 1); if (!c.wrong) { for (i = 0; i < v->nmap * B; i++) if (c.seen[i] != v->map[i]) { oops(&c, "the map is wrong at block %d", i * 8); break; } if (c.names + 1 != c.files + c.dirs) oops(&c, "%d files have no name", c.files + c.dirs - c.names - 1); if (c.used + v->nfree + (u64)v->nlent * LEND + v->first + HEADS != v->blocks) oops(&c, "%d blocks are counted wrongly", v->nfree); }
    page_free(c.seen, v->nmap * B); o[0] = c.files; o[1] = c.dirs - 1; o[2] = c.bytes; o[3] = c.used; return c.wrong;
}
