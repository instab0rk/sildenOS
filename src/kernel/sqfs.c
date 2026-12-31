/* Reads a squashfs 4.0 image packed with zstd: the Linux programs and libraries in /system/linux/system.img (Documentation/filesystems/squashfs.rst in Linux
 * describes the format), those of "tools" in tools.img, and those for games in games.img, which lie over it. The lists of files and folders are unpacked once, at the start, and stay in memory; of the files' contents the last pieces of
 * 128 KB are kept. Everything that the image says is checked against its size before it is used. */
#ifndef SQ_TEST
#include "kernel.h"
#endif
#include "sqfs.h"
i64 zstd_unpack(const u8 *p, i64 n, u8 *out, i64 cap); int (*sq_raw)(int im, u64 at, void *b, u64 n);
typedef struct { u8 *d; u32 n, *at; int blocks; u64 disk; } Meta;            /* a table: unpacked, and where on the disk each of its pieces of 8 KB began */
typedef struct { Meta i, d; u64 *frag; u32 nfrag; u64 total, root; int mounted; } Image; static Image im_[SQ_IMAGES], *I = im_; static u32 bsize; enum { NUMBERS = 500000 };      /* I: the image that is being read. Its files have numbers of their own: NUMBERS more for each one above */
#define mi I->i
#define md I->d
#define frag_ I->frag
#define nfrag I->nfrag
#define total I->total
#define root_ I->root
#define mounted I->mounted
static int now_(int im) { I = &im_[im]; return im; }
enum { KEEP = 1024, HASH = 4096 }; static struct { u8 *d; u64 at; u32 n, used; } kept[KEEP];      /* at: with the image in the upper bits */ static u16 slot_[HASH]; static int nkeep;      /* pieces that are unpacked already: 128 MB, less in a small PC. Firefox needs 850 of them to start, and finds them here the next time */ static u32 clock_; static u8 *packed;

static i64 piece(u64 at, u8 *o, u64 *next) {                                 /* one piece of a table: a length, then at most 8 KB */
    u8 h[2], t[8192]; int n, raw; i64 r; if (at + 2 > total || !sq_raw((int)(I - im_), at, h, 2)) return -1; n = h[0] | (h[1] & 127) << 8; raw = h[1] >> 7; *next = at + 2 + n; if (!n || n > 8192 || *next > total || !sq_raw((int)(I - im_), at + 2, t, n)) return -1;
    if (raw) { memcpy(o, t, n); return n; } r = zstd_unpack(t, n, o, 8192); return r;
}
static int table_read(Meta *m, u64 from, u64 to) {
    u64 p = from, q; int cap = 0; i64 r; memset(m, 0, sizeof *m); m->disk = from;
    while (p < to) { if (m->blocks == cap) { cap = cap ? cap * 2 : 64; m->at = realloc(m->at, cap * 4); m->d = realloc(m->d, (u64)cap * 8192); if (!m->at || !m->d) return 0; } if ((r = piece(p, m->d + m->n, &q)) < 0 || (r != 8192 && q < to)) return 0; m->at[m->blocks++] = (u32)(p - from); m->n += (u32)r; p = q; } return p == to;
}
static i64 place(const Meta *m, u32 block, u32 off) { int a = 0, b = m->blocks - 1; while (a <= b) { int c = (a + b) / 2; if (m->at[c] == block) { u64 x = (u64)c * 8192 + off; return x < m->n ? (i64)x : -1; } if (m->at[c] < block) a = c + 1; else b = c - 1; } return -1; }
#define G16(p) (*(u16 *)(p))
#define G32(p) (*(u32 *)(p))
#define G64(p) (*(u64 *)(p))
void sq_drop(int im) { int i; now_(im); free(mi.d); free(mi.at); free(md.d); free(md.at); free(frag_); for (i = 0; i < KEEP; i++) if ((int)(kept[i].at >> 60) == im) free(kept[i].d), memset(&kept[i], 0, sizeof kept[i]); memset(I, 0, sizeof *I); }
int sq_mounted(int im) { now_(im); return mounted; }
int sq_mount(int im) {
    u8 s[96], t[8192]; u64 it, dt, ft, first, next; u32 i, k; now_(im); if (mounted) return 1; total = 96; if (!sq_raw((int)(I - im_), 0, s, 96) || G32(s) != 0x73717368 || G16(s + 28) != 4 || G16(s + 20) != 6) return 0;      /* 6: zstd */
    k = G32(s + 12); if (im && k != bsize) return 0; if (!packed || k != bsize) { free(packed); if (!(packed = malloc(k <= 1 << 20 ? k : 1))) return 0; } bsize = k; if (G32(s + 4) >= NUMBERS) return 0; nfrag = G32(s + 16); root_ = G64(s + 32); total = G64(s + 40); it = G64(s + 64); dt = G64(s + 72); ft = G64(s + 80); if (bsize < 4096 || bsize > 1 << 20 || bsize & (bsize - 1) || it >= dt || dt >= ft || ft >= total || nfrag > 1 << 20) return 0;
    first = ft; if (nfrag && (!sq_raw((int)(I - im_), ft, &first, 8) || first <= dt || first > ft)) return 0; if (!(frag_ = malloc(nfrag * 16 + 16))) goto bad;
    for (i = 0; i < nfrag; i += 512) { u64 p; i64 r; if (!sq_raw((int)(I - im_), ft + i / 512 * 8, &p, 8) || (r = piece(p, t, &next)) < 0) goto bad; k = nfrag - i > 512 ? 512 : nfrag - i; if (r < k * 16) goto bad; memcpy(frag_ + i * 2, t, k * 16); }
    if (!table_read(&mi, it, dt) || !table_read(&md, dt, first)) goto bad; mounted = 1; return 1;
bad: sq_drop(im); return 0;
}
static int node_at(u64 ref, SqNode *o) {
    i64 at = place(&mi, (u32)(ref >> 16), (u32)(ref & 0xffff)); u8 *p; int ty; static const u16 kind[] = { 0, 0040000, 0100000, 0120000, 0060000, 0020000, 0010000, 0140000 }; if (at < 0 || at + 56 > (i64)((u64)mi.blocks * 8192) || at + 24 > mi.n) return 0; p = mi.d + at; ty = G16(p); memset(o, 0, sizeof *o);
    if (ty < 1 || ty > 14) return 0; o->ref = ref; o->type = ty > 7 ? ty - 7 : ty; o->mode = (G16(p + 2) & 07777) | kind[o->type]; o->mtime = G32(p + 8); o->im = (int)(I - im_); o->no = G32(p + 12) + o->im * NUMBERS; o->frag = ~0u;
    switch (ty) {
    case 1: o->dirat = G32(p + 16); o->size = G16(p + 24); o->diroff = G16(p + 26); break; case 8: o->size = G32(p + 20); o->dirat = G32(p + 24); o->diroff = G16(p + 34); break;
    case 2: o->start = G32(p + 16); o->frag = G32(p + 20); o->fragoff = G32(p + 24); o->size = G32(p + 28); o->list = (u32)at + 32; break;
    case 9: o->start = G64(p + 16); o->size = G64(p + 24); o->frag = G32(p + 44); o->fragoff = G32(p + 48); o->list = (u32)at + 56; break;
    case 3: case 10: o->size = G32(p + 20); o->list = (u32)at + 24; if (o->list + o->size > mi.n) return 0; break; }
    if (o->type == 2) { u64 n = o->size / bsize + (o->frag == ~0u && o->size % bsize != 0); if (n > mi.n || o->list + n * 4 > mi.n || (o->frag != ~0u && o->frag >= nfrag)) return 0; } return 1;
}
static int find_(const SqNode *dir, const char *name, int len, SqNode *o); static int low_(const SqNode *dir, int im, SqNode *o) { if (im == dir->im) { *o = *dir; return 1; } now_(im); return im < dir->im && dir->low[im] && mounted && node_at(dir->low[im] - 1, o); }
/* all: with what lies in the images above the first one. Without it nobody notices that there are others */
int sq_root(SqNode *n, int all) { SqNode a; int i, k = 0; for (i = all ? SQ_IMAGES - 1 : 0; i >= 0; i--) { now_(i); if (!mounted || !node_at(root_, &a)) { if (!i) return 0; continue; } if (!k++) *n = a; else n->low[i] = a.ref + 1; } return k > 0; }
static int list_(const SqNode *dir, u32 *at, char *name, int *type, u32 *no) {    /* *at: upper part the place, and the entries left under this head in the lower one */
    i64 b = place(&md, dir->dirat, dir->diroff), e; static struct { u64 ref; u32 at, left; u32 head; int im; } c; u32 left, head; u8 *p; int n; if (dir->type != 1 || dir->size < 4 || b < 0) return 0; e = b + dir->size - 3; if (e > md.n) e = md.n;
    if (*at && c.ref == dir->ref && c.im == dir->im && c.at == *at) left = c.left, head = c.head; else { u32 want = *at, x = 0; left = head = 0; while (x < want) { if (!left) { if (b + x + 12 > e) return 0; left = G32(md.d + b + x) + 1; head = x; x += 12; } else { if (b + x + 8 > e) return 0; x += 9 + G16(md.d + b + x + 6); left--; } } if (x != want) return 0; }
    b += *at; if (!left) { if (b + 12 > e) return 0; left = G32(md.d + b) + 1; head = *at; b += 12; *at += 12; if (left > 256) return 0; }
    p = md.d + b; if (b + 8 > e) return 0; n = G16(p + 6) + 1; if (n > 256 || b + 8 + n > e) return 0; memcpy(name, p + 8, n); name[n] = 0; *type = G16(p + 4); { u8 *h = md.d + place(&md, dir->dirat, dir->diroff) + head; *no = G32(h + 8) + (i16)G16(p + 2) + dir->im * NUMBERS; }
    *at += 8 + n; c.ref = dir->ref; c.im = dir->im; c.at = *at; c.left = left - 1; c.head = head; return 1;
}
int sq_list(const SqNode *dir, u32 *at, char *name, int *type, u32 *no) {    /* first the names of the uppermost image, then (the two highest bits of *at) what only those below have */
    enum { PLACE = (1u << 30) - 1 }; SqNode d, x; for (;;) {
        int im = dir->im - (int)(*at >> 30), k, r; u32 a = *at & PLACE; if (im < 0) return 0; r = low_(dir, im, &d); if (r) { now_(im); r = list_(&d, &a, name, type, no); } if (!r) { if (!im) return 0; *at = (u32)(dir->im - im + 1) << 30; continue; } *at = a | (u32)(dir->im - im) << 30;
        for (k = dir->im; k > im; k--) if (low_(dir, k, &d) && (now_(k), find_(&d, name, (int)strlen(name), &x))) break; if (k == im) return 1; }
}
int sq_find(const SqNode *dir, const char *name, int len, SqNode *o) {
    SqNode d, x; int im, k = 0; for (im = dir->im; im >= 0; im--) { if (!low_(dir, im, &d)) continue; now_(im); if (!find_(&d, name, len, k ? &x : o)) continue; if (!k++) { if (o->type != 1) return 1; } else if (x.type != 1) return 1; else o->low[im] = x.ref + 1; } return k > 0;
}
static int find_(const SqNode *dir, const char *name, int len, SqNode *o) {
    i64 b = place(&md, dir->dirat, dir->diroff), e; if (dir->type != 1 || dir->size < 4 || b < 0) return 0; e = b + dir->size - 3; if (e > md.n) e = md.n;
    while (b + 12 <= e) { u32 k = G32(md.d + b) + 1, start = G32(md.d + b + 4); b += 12; if (k > 256) return 0; while (k--) { u8 *p = md.d + b; int n; if (b + 8 > e) return 0; n = G16(p + 6) + 1; if (b + 8 + n > e) return 0; if (n == len && !memcmp(p + 8, name, n)) return node_at((u64)start << 16 | G16(p), o); b += 8 + n; } } return 0;
}
int sq_link(const SqNode *n, char *o, int cap) { int k = (int)n->size; now_(n->im); if (n->type != 3 || k >= cap) return 0; memcpy(o, mi.d + n->list, k); o[k] = 0; return k; }
u64 sq_t; u32 sq_n;                                                        /* how much of the time went into unpacking */
static u8 *block_at(u64 at_, u32 word, u32 *n) {                              /* a piece of the files' contents, unpacked */
    int i, b = 0; u32 k = word & 0xFFFFFF; u64 t, at = at_ | (u64)(I - im_) << 60; i64 r; u32 h = (u32)((at ^ at >> 12) * 2654435761u >> 20) % HASH; i = slot_[h]; if (i < KEEP && kept[i].d && kept[i].n && kept[i].at == at) { kept[i].used = ++clock_; *n = kept[i].n; return kept[i].d; }      /* slot_: the last one with this number; two of the same take turns, seldom */
    if (!nkeep) nkeep = sys.mem_total >= 7ULL << 30 ? KEEP : sys.mem_total >= 3ULL << 30 ? 384 : 96; for (i = 0; i < nkeep; i++) { if (kept[i].d && kept[i].n && kept[i].at == at) { slot_[h] = (u16)i; kept[i].used = ++clock_; *n = kept[i].n; return kept[i].d; } if (kept[i].used < kept[b].used) b = i; }
    if (!k || k > bsize || at_ + k > total) return 0; if (!kept[b].d && !(kept[b].d = malloc(bsize))) return 0; kept[b].n = 0; if (word >> 24 & 1) { if (!sq_raw((int)(I - im_), at_, kept[b].d, k)) return 0; r = k; } else { if (!sq_raw((int)(I - im_), at_, packed, k) || (t = rdtsc_(), r = zstd_unpack(packed, k, kept[b].d, bsize), sq_t += rdtsc_() - t, sq_n++, r) < 1) return 0; }
    slot_[h] = (u16)b; kept[b].at = at; kept[b].n = *n = (u32)r; kept[b].used = ++clock_; return kept[b].d;
}
i64 sq_read(const SqNode *f, u64 at, void *to, u64 len) {
    u8 *o = to, *d; u64 done = 0, whole, pos = 0, disk = f->start; u32 *w, n; if (f->type != 2) return -1; now_(f->im); w = (u32 *)(mi.d + f->list); if (at >= f->size) return 0; if (len > f->size - at) len = f->size - at; whole = f->size / bsize + (f->frag == ~0u && f->size % bsize != 0);
    { u64 i, k = at / bsize; for (i = 0; i < k && i < whole; i++) disk += w[i] & 0xFFFFFF; pos = k; }
    while (done < len) { u64 off = (at + done) % bsize, k = bsize - off; if (k > len - done) k = len - done;
        if (pos < whole) { u32 x = w[pos++]; if (!(x & 0xFFFFFF)) memset(o + done, 0, k); else { if (!(d = block_at(disk, x, &n)) || off + k > n) return -1; memcpy(o + done, d + off, k); disk += x & 0xFFFFFF; } }
        else { u64 *g = frag_ + f->frag * 2; if (f->frag >= nfrag || !(d = block_at(g[0], (u32)g[1], &n)) || f->fragoff + off + k > n) return -1; memcpy(o + done, d + f->fragoff + off, k); }
        done += k; }
    return (i64)done;
}
