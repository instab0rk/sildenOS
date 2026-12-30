/* exFAT, the file system of USB drives and SD cards above 32 GB, which the firmware does not know. Reads and writes. To the rest of the system a drive looks like the firmware's own:
 * exfat_open() gives an EFI_FILE, the root folder, with the same functions (fs.c, drives.c). Written after Microsoft's description of exFAT, revision 1.00. Test: tests/vm/drives.py
 *
 * A drive is made of clusters. A file is a chain of them, by the FAT, or simply one after the other ("nofat"). A bitmap says which are in use. A file has 3 to 19 entries of 32 bytes in its folder:
 * the file (85), where it is (C0), and its name (C1 ...). What the drive says is checked before it is used: it may be damaged, or made to do harm. */
#include "kernel.h"
typedef struct { u64 at; u8 *p; u32 used; u8 ok, dirty; } Blk;
typedef struct { u32 first, nofat; u64 len; u32 wi, wc; } Ch;      /* a chain; wi, wc: how far it was followed last time */
typedef struct { u8 e[19 * 32]; int n; u32 at; } Set;             /* the entries of one file, and where they begin in the folder */
typedef struct { Set s; Ch d, c; u64 valid; int dir, top; } Core;   /* d: the folder it is in; c: itself; top: the root folder */
enum { NB = 48, BS_ = 4096, BIG = 1 << 20 };
typedef struct Vol { EFI_HANDLE h; EFI_BLK *b; u32 mid, ss, cs, ncl, mapat, nfree, hint, clock; u64 size, fat, heap, wrote; Ch top; u8 *map, *mem, *big; u16 *up; int ro, marked, bad, open, over; u16 label[12]; Blk c[NB]; } Vol;
typedef struct { EFI_FILE f; Vol *v; Core me, up; u64 pos; u32 di; int wr, dirty; } H;
#define E_(n) (0x8000000000000000ULL | (n))
#define R16(p) (*(u16 *)(p))
#define R32(p) (*(u32 *)(p))
#define R64(p) (*(u64 *)(p))

/* ---- the drive: blocks of 4 KB that are kept, and large pieces past them ---- */
/* pulled out: the firmware throws its part for the drive away, also in the middle of our work. So it is asked for by its handle each time, and never looked into when it is another one, or none */
static int here(Vol *v) { static const EFI_GUID g = G_BLK; if (!v->bad && proto(v->h, g) != (void *)v->b) v->bad = 1; return !v->bad && v->b->Media->Present && v->b->Media->MediaId == v->mid; }
static int io(Vol *v, u64 at, u32 n, void *p, int wr) {
    if (v->over || at + n > v->size || !here(v)) return 0;
    { u64 t = ticks_ms(); if (EFI_ERR(wr ? v->b->Write(v->b, v->mid, at / v->ss, n, p) : v->b->Read(v->b, v->mid, at / v->ss, n, p))) { t = ticks_ms() - t; klog("exfat: %s %d bytes failed after %d ms\n", wr ? "writing" : "reading", n, (int)t); if (wr || t > 500) v->bad = 1; return 0; } } return 1;      /* a drive that is gone lets the firmware wait: it is not asked again */
}
static u32 span(Vol *v, u64 at) { return v->size - at < BS_ ? (u32)(v->size - at) : BS_; }
static int put_to(Vol *v, Blk *k) { if (!k->ok || !k->dirty) return 1; k->dirty = 0; return io(v, k->at, span(v, k->at), k->p, 1); }
static u8 *meta(Vol *v, u64 off, int wr);
static void mark(Vol *v, int on) {                                /* "not in order" while something is being written: other systems check the drive then */
    u8 *p; int i; if (v->marked == on || v->marked == 2 || v->ro) return; v->marked = on; if (!(p = meta(v, 0, 0))) return; p[112] = 0xff; if (on) p[106] |= 2; else p[106] &= ~2; for (i = 0; i < NB; i++) if (v->c[i].ok && !v->c[i].at) v->c[i].dirty = 1, put_to(v, &v->c[i]);
}
static u8 *meta(Vol *v, u64 off, int wr) {
    u64 at = off & ~(u64)(BS_ - 1); int i, k = 0; if (at >= v->size) return 0; if (wr) { mark(v, 1); v->wrote = ticks_ms(); }
    for (i = 0; i < NB; i++) if (v->c[i].ok && v->c[i].at == at) { k = i; goto have; }
    for (i = 0; i < NB; i++) { if (!v->c[i].ok) { k = i; break; } if (v->c[i].used < v->c[k].used) k = i; }
    if (!put_to(v, &v->c[k])) return 0; v->c[k].ok = 0; if (!io(v, at, span(v, at), v->c[k].p, 0)) return 0; v->c[k].at = at; v->c[k].ok = 1; v->c[k].dirty = 0;
have: v->c[k].used = ++v->clock; if (wr) v->c[k].dirty = 1; return v->c[k].p + (off - at);
}
static int straight(Vol *v, u64 at, u32 n, u8 *p, int wr) {          /* whole sectors, at most BIG */
    int i; for (i = 0; i < NB; i++) if (v->c[i].ok && v->c[i].at < at + n && v->c[i].at + BS_ > at) { if (!put_to(v, &v->c[i])) return 0; if (wr) v->c[i].ok = 0; }
    if (wr) { mark(v, 1); v->wrote = ticks_ms(); memcpy(v->big, p, n); return io(v, at, n, v->big, 1); } if (!io(v, at, n, v->big, 0)) return 0; memcpy(p, v->big, n); return 1;
}
static int sync(Vol *v) { int i, ok = 1; for (i = 0; i < NB; i++) if (!put_to(v, &v->c[i])) ok = 0; if (here(v) && EFI_ERR(v->b->Flush(v->b))) ok = 0; return ok && !v->bad; }

/* ---- clusters ---- */
static int good(Vol *v, u32 c) { return c >= 2 && c - 2 < v->ncl; }
static u32 fat_get(Vol *v, u32 c) { u8 *p = good(v, c) ? meta(v, v->fat + (u64)c * 4, 0) : 0; return p ? R32(p) : 0; }
static int fat_set(Vol *v, u32 c, u32 to) { u8 *p = good(v, c) ? meta(v, v->fat + (u64)c * 4, 1) : 0; if (p) R32(p) = to; return p != 0; }
static u64 place(Vol *v, u32 c) { return v->heap + (u64)(c - 2) * v->cs; }
static u32 count(Vol *v, u64 len) { return (u32)((len + v->cs - 1) / v->cs); }
static u32 cl_at(Vol *v, Ch *c, u32 k) {                             /* cluster k of a chain, or 0 */
    u32 i, x; if (!good(v, c->first) || k >= v->ncl) return 0; if (c->nofat) return good(v, c->first + k) ? c->first + k : 0;
    if (c->wc && c->wi <= k) i = c->wi, x = c->wc; else i = 0, x = c->first; for (; i < k; i++) if (!good(v, x = fat_get(v, x))) return 0; c->wi = i; c->wc = x; return x;
}
static int used(Vol *v, u32 c) { return v->map[(c - 2) >> 3] >> ((c - 2) & 7) & 1; }
static int use(Vol *v, u32 c, int on) {
    u32 i = c - 2; u8 *p; if (!good(v, c) || used(v, c) == on) return good(v, c); v->map[i >> 3] ^= 1 << (i & 7); v->nfree += on ? -1 : 1; if (!(p = meta(v, place(v, v->mapat) + (i >> 3), 1))) return 0; *p = v->map[i >> 3]; return 1;
}
static u32 grow(Vol *v, Ch *c, u32 have) {                           /* one more cluster at the end of a chain of so many. Its length is for the caller */
    u32 last = have ? cl_at(v, c, have - 1) : 0, x = 0, i; if (have && !last) return 0;
    if (last && good(v, last + 1) && !used(v, last + 1)) x = last + 1; else for (i = 0; i < v->ncl; i++) { u32 a = (u32)(((u64)v->hint + i) % v->ncl), k = a + 2; if (!(a & 7) && v->map[a >> 3] == 0xff && a + 8 <= v->ncl) { i += 7; continue; } if (!used(v, k)) { x = k; break; } }
    if (!x || !use(v, x, 1)) return 0; v->hint = x - 1; if (!have) { c->first = x; c->nofat = 1; c->wc = 0; return x; }
    if (c->nofat) { if (x == last + 1) return x; for (i = 0; i + 1 < have; i++) if (!fat_set(v, c->first + i, c->first + i + 1)) return 0; c->nofat = 0; c->wc = 0; }      /* no longer in one piece */
    if (!fat_set(v, x, 0xffffffff) || !fat_set(v, last, x)) return 0; return x;
}
static void let_go(Vol *v, Ch *c) { u32 n = count(v, c->len), i, x = c->first; for (i = 0; i < n && good(v, x); i++) { u32 nx = c->nofat ? x + 1 : fat_get(v, x); use(v, x, 0); x = nx; } c->first = 0; c->len = 0; c->wc = 0; }

/* ---- folders ---- */
static u8 *dent(Vol *v, Ch *d, u32 i, int wr) { u64 off = (u64)i * 32; u32 c; if (off + 32 > d->len || !(c = cl_at(v, d, (u32)(off / v->cs)))) return 0; return meta(v, place(v, c) + off % v->cs, wr); }
static int next(Vol *v, Ch *d, u32 *i, Set *s) {                       /* the next file from entry *i on */
    for (;;) {
        u8 *e = dent(v, d, *i, 0); int n, k; if (!e || !e[0]) return 0; if (e[0] != 0x85 || (n = 1 + e[1]) < 3 || n > 19) { ++*i; continue; }
        s->at = *i; s->n = n; for (k = 0; k < n; k++) { if (!(e = dent(v, d, *i + k, 0))) return 0; memcpy(s->e + k * 32, e, 32); } if (s->e[32] != 0xC0 || s->e[64] != 0xC1) { ++*i; continue; } *i += n; return 1;
    }
}
static int name_of(const Set *s, u16 *o) { int l = s->e[35], i; if (l > (s->n - 2) * 15) l = (s->n - 2) * 15; for (i = 0; i < l; i++) o[i] = R16(s->e + 64 + i / 15 * 32 + 2 + i % 15 * 2); o[l] = 0; return l; }
static int same(Vol *v, const u16 *a, const u16 *b) { while (*a && v->up[*a] == v->up[*b]) a++, b++; return v->up[*a] == v->up[*b]; }
static void core(Vol *v, Core *c, const Set *s, const Ch *d) {
    c->s = *s; c->d = *d; c->top = 0; c->dir = s->e[4] >> 4 & 1; c->c.first = R32(s->e + 52); c->c.nofat = s->e[33] >> 1 & 1; c->c.len = R64(s->e + 56); c->c.wi = c->c.wc = 0; c->valid = R64(s->e + 40);
    if (c->c.len > (u64)v->ncl * v->cs) c->c.len = (u64)v->ncl * v->cs; if (c->valid > c->c.len) c->valid = c->c.len; if (c->dir) c->valid = c->c.len;
}
static void stamp(u8 *e, int created) { Clock c = now(); u32 t = (u32)(c.year - 1980) << 25 | c.month << 21 | c.day << 16 | c.hour << 11 | c.min << 5 | c.sec / 2; if (created) R32(e + 8) = t, e[20] = 0, e[22] = 0; R32(e + 12) = t; e[21] = 0; e[23] = 0; R32(e + 16) = t; e[24] = 0; }
static int put_set(Vol *v, Ch *d, Set *s) {
    int i, k; u16 sum = 0; u8 *p; for (i = 0; i < s->n * 32; i++) if (i != 2 && i != 3) sum = (u16)((sum << 15 | sum >> 1) + s->e[i]); R16(s->e + 2) = sum; for (k = 0; k < s->n; k++) { if (!(p = dent(v, d, s->at + k, 1))) return 0; memcpy(p, s->e + k * 32, 32); } return 1;
}
static int commit(Vol *v, Core *c) {                                /* what became of it, into its folder */
    if (c->top) { v->top = c->c; return 1; } c->s.e[33] = c->c.first ? 1 | c->c.nofat << 1 : 1; R32(c->s.e + 52) = c->c.first; R64(c->s.e + 56) = c->c.len; R64(c->s.e + 40) = c->dir ? c->c.len : c->valid; stamp(c->s.e, 0); return put_set(v, &c->d, &c->s);
}
static int naming(Vol *v, Set *s, const u16 *name) {                    /* the entries for a name; the first two are there */
    int l = 0, i; u16 h = 0; while (name[l]) { if (name[l] < 32 || (name[l] < 128 && strchr("\"*/:<>?\\|", name[l]))) return 0; l++; } if (!l || l > 255) return 0;
    s->n = 2 + (l + 14) / 15; memset(s->e + 64, 0, 17 * 32); for (i = 0; i < l; i++) { u16 u = v->up[name[i]]; s->e[64 + i / 15 * 32] = 0xC1; R16(s->e + 64 + i / 15 * 32 + 2 + i % 15 * 2) = name[i]; h = (u16)((h << 15 | h >> 1) + (u & 255)); h = (u16)((h << 15 | h >> 1) + (u >> 8)); }
    s->e[1] = s->n - 1; s->e[35] = l; R16(s->e + 36) = h; return 1;
}
static int clean(Vol *v, u32 c) { u32 i; for (i = 0; i < v->cs; i += BS_) { u32 k, n = v->cs - i < BS_ ? v->cs - i : BS_; for (k = 0; k < n; k += 512) { u8 *p = meta(v, place(v, c) + i + k, 1); if (!p) return 0; memset(p, 0, 512); } } return 1; }
/* room for n entries in folder d, which may become longer. ~0: none */
static u32 slot(Vol *v, Core *d, int n) {
    u32 i, run = 0, tot, x; if (d->top) d->c = v->top; else { u32 at = d->s.at; Set s; if (!next(v, &d->d, &at, &s) || s.at != d->s.at) return ~0u; { Ch in = d->d; core(v, d, &s, &in); } }
    for (;;) {
        tot = (u32)(d->c.len / 32); for (i = run = 0; i < tot; i++) { u8 *e = dent(v, &d->c, i, 0); if (!e) return ~0u; if (e[0] & 0x80) run = 0; else if (++run == (u32)n) return i + 1 - n; }
        if (d->c.len >= 256 << 20 || !(x = grow(v, &d->c, count(v, d->c.len))) || !clean(v, x)) return ~0u; d->c.len += v->cs; if (!commit(v, d)) return ~0u;
    }
}
static void wipe(Vol *v, Ch *d, Set *s) { int k; for (k = 0; k < s->n; k++) { u8 *p = dent(v, d, s->at + k, 1); if (p) p[0] &= 0x7f; } }
static int make(Vol *v, Core *in, const u16 *name, int dir, Core *out) {
    Set s; Ch c; memset(&s, 0, sizeof s); memset(&c, 0, sizeof c); if (!naming(v, &s, name)) return 0; s.e[0] = 0x85; s.e[4] = dir ? 0x10 : 0x20; s.e[32] = 0xC0; s.e[33] = 1; stamp(s.e, 1); if ((s.at = slot(v, in, s.n)) == ~0u) return 0;
    if (dir) { u32 x = grow(v, &c, 0); if (!x || !clean(v, x)) return 0; s.e[33] = 3; R32(s.e + 52) = x; R64(s.e + 40) = R64(s.e + 56) = v->cs; } if (!put_set(v, &in->c, &s)) return 0; core(v, out, &s, &in->c); return 1;
}

/* ---- what is in a file ---- */
static int rw(Vol *v, Ch *c, u64 pos, u64 n, u8 *p, int wr) {
    while (n) {
        u32 k = (u32)(pos / v->cs), off = (u32)(pos % v->cs), x = cl_at(v, c, k), run = 1, m; u64 at; if (!x) return 0; at = place(v, x) + off; m = v->cs - off;
        while (m < n && m < BIG && cl_at(v, c, k + run) == x + run) run++, m += v->cs; if (m > n) m = (u32)n; if (m > BIG) m = BIG;
        if (at % v->ss || m < v->ss) { u32 r = BS_ - (u32)(at & (BS_ - 1)); u8 *q; if (m > r) m = r; if (at % v->ss && m > v->ss - at % v->ss) m = (u32)(v->ss - at % v->ss); if (!(q = meta(v, at, wr))) return 0; if (wr) memcpy(q, p, m); else memcpy(p, q, m); }
        else { m -= m % v->ss; if (!straight(v, at, m, p, wr)) return 0; }
        p += m; pos += m; n -= m;
    }
    return 1;
}

/* ---- as the firmware has it ---- */
static EFI_STATUS h_open(void *t, EFI_FILE **o, u16 *name, u64 mode, u64 attr);
static EFI_STATUS h_flush(void *t) { H *h = t; int ok = 1; if (h->dirty) { h->dirty = 0; ok = commit(h->v, &h->me); } return h->wr && (!sync(h->v) || !ok) ? E_(7) : 0; }
static void drop(Vol *v) { if (!v->open && v->over) { if (v->mem) page_free(v->mem, NB * BS_); if (v->big) page_free(v->big, BIG); free(v->map); free(v->up); free(v); } }
static EFI_STATUS h_close(void *t) { H *h = t; EFI_STATUS r = h->v->over ? 0 : h_flush(t); h->v->open--; drop(h->v); free(h); return r; }
static EFI_STATUS h_delete(void *t) {
    H *h = t; Vol *v = h->v; int ok = h->wr && !h->me.top; if (ok && h->me.dir) { u32 i = 0; Set s; if (next(v, &h->me.c, &i, &s)) ok = 0; } if (ok) { wipe(v, &h->me.d, &h->me.s); let_go(v, &h->me.c); sync(v); ok = !v->bad; h->dirty = 0; } h_close(t); return ok ? 0 : 2;
}
static u64 fill_(Vol *v, Core *c, u64 room, EFI_FILE_INFO *o) {          /* 0: it does not fit */
    u16 nm[260]; int l = c->top ? (nm[0] = 0, 0) : name_of(&c->s, nm), i; u64 n = 80 + 2 * (l + 1); u32 t[3]; EFI_TIME *w[3]; if (room < n) return 0; memset(o, 0, 80); o->Size = n; o->FileSize = c->dir ? 0 : c->c.len; o->PhysicalSize = (u64)count(v, c->c.len) * v->cs; o->Attr = c->top ? 0x10 : c->s.e[4] & 0x37;
    if (!c->top) { t[0] = R32(c->s.e + 8); t[1] = R32(c->s.e + 16); t[2] = R32(c->s.e + 12); w[0] = &o->Create; w[1] = &o->Access; w[2] = &o->Modify; for (i = 0; i < 3; i++) { w[i]->Year = 1980 + (t[i] >> 25); w[i]->Month = t[i] >> 21 & 15; w[i]->Day = t[i] >> 16 & 31; w[i]->Hour = t[i] >> 11 & 31; w[i]->Minute = t[i] >> 5 & 63; w[i]->Second = (t[i] & 31) * 2; } }
    memcpy(o->Name, nm, 2 * (l + 1)); return n;
}
static EFI_STATUS h_read(void *t, u64 *n, void *p) {
    H *h = t; Vol *v = h->v; u64 k = *n, a; if (h->me.dir) { Set s; Core c; u32 was = h->di; if (h->me.top) h->me.c = v->top; if (!next(v, &h->me.c, &h->di, &s)) { *n = 0; return v->bad ? E_(7) : 0; } core(v, &c, &s, &h->me.c); if (!(a = fill_(v, &c, k, p))) { h->di = was; *n = 700; return E_(5); } *n = a; return 0; }
    if (h->pos >= h->me.c.len) { *n = 0; return 0; } if (k > h->me.c.len - h->pos) k = h->me.c.len - h->pos; a = h->pos < h->me.valid ? h->me.valid - h->pos : 0; if (a > k) a = k; if (a && !rw(v, &h->me.c, h->pos, a, p, 0)) { *n = 0; return E_(7); } if (k > a) memset((u8 *)p + a, 0, k - a); h->pos += k; *n = k; return 0;
}
static EFI_STATUS h_write(void *t, u64 *n, void *p) {
    H *h = t; Vol *v = h->v; u64 end = h->pos + *n; u32 have, want; static const u8 zero[4096]; Ch *c = &h->me.c; u64 len = c->len; if (!h->wr || h->me.dir) return E_(8); if (!*n) return 0; have = count(v, c->len); want = count(v, end); h->dirty = 1; if (want > have && want - have > v->nfree) { *n = 0; return E_(11); }
    while (have < want) { if (!grow(v, c, have)) { *n = 0; return E_(11); } have++; c->len = (u64)have * v->cs; } c->len = end > len ? end : len;
    while (h->me.valid < h->pos) { u64 m = h->pos - h->me.valid; if (m > sizeof zero) m = sizeof zero; if (!rw(v, c, h->me.valid, m, (u8 *)zero, 1)) { *n = 0; return E_(7); } h->me.valid += m; }
    if (!rw(v, c, h->pos, *n, p, 1)) { *n = 0; return E_(7); } h->pos = end; if (h->me.valid < end) h->me.valid = end; return 0;
}
static EFI_STATUS h_getpos(void *t, u64 *p) { *p = ((H *)t)->pos; return 0; }
static EFI_STATUS h_setpos(void *t, u64 p) { H *h = t; if (h->me.dir) { if (p) return E_(3); h->di = 0; return 0; } h->pos = p == ~(u64)0 ? h->me.c.len : p; return 0; }
static EFI_STATUS h_getinfo(void *t, EFI_GUID *g, u64 *n, void *p) {
    static const EFI_GUID a = G_FINFO, b = G_FSINFO; H *h = t; Vol *v = h->v; if (!memcmp(g, &a, 16)) { u64 k = fill_(v, &h->me, *n, p); if (!k) { *n = 700; return E_(5); } *n = k; return 0; }
    if (!memcmp(g, &b, 16)) { EFI_FS_INFO *i = p; if (*n < 72) { *n = 72; return E_(5); } memset(i, 0, 36); i->Size = 72; i->ReadOnly = v->ro; i->VolSize = (u64)v->ncl * v->cs; i->FreeSpace = (u64)v->nfree * v->cs; i->BlockSize = v->cs; memcpy(i->Label, v->label, 24); *n = 72; return 0; } return E_(3);
}
static int walk(Vol *v, const Core *from, const u16 *p, Core *out, Core *in, u16 *last) {      /* 2: there, 1: everything but the last name, 0: no */
    Core c = *from; int hit = 2; u16 nm[260]; if (*p == '\\') { memset(&c, 0, sizeof c); c.top = c.dir = 1; } if (in) *in = c;
    while (*p) { int l = 0; u32 i = 0; Set s; if (*p == '\\') { p++; continue; } while (*p && *p != '\\') { if (l > 254) return 0; nm[l++] = *p++; } nm[l] = 0; if (l == 1 && nm[0] == '.') continue; if (hit == 1 || !c.dir) return 0; if (c.top) c.c = v->top; if (in) *in = c; hit = 1; while (next(v, &c.c, &i, &s)) { u16 o[260]; name_of(&s, o); if (same(v, o, nm)) { Ch d = c.c; core(v, &c, &s, &d); hit = 2; break; } } if (last) memcpy(last, nm, 2 * (l + 1)); }
    if (c.top) c.c = v->top; *out = c; return hit;
}
static EFI_STATUS h_setinfo(void *t, EFI_GUID *g, u64 n, void *p) {      /* only another name, or another folder */
    static const EFI_GUID a = G_FINFO; H *h = t; Vol *v = h->v; EFI_FILE_INFO *i = p; Core to, in; Set s; u16 nm[260], old[260]; int r; (void)n; if (memcmp(g, &a, 16)) return E_(3); if (!h->wr || h->me.top) return E_(8);
    r = walk(v, &h->up, i->Name, &to, &in, nm); name_of(&h->me.s, old); if (!r) return E_(14); if (r == 2 && (to.top || to.d.first != h->me.d.first || to.s.at != h->me.s.at)) return E_(15); if (r == 2) { int k; for (k = 0; old[k] && old[k] == nm[k]; k++); if (old[k] == nm[k]) return 0; }
    if (h->dirty && !commit(v, &h->me)) return E_(7); s = h->me.s; if (!naming(v, &s, nm)) return E_(2); if ((s.at = slot(v, &in, s.n)) == ~0u) return E_(11); if (!put_set(v, &in.c, &s) || !sync(v)) return E_(7);       /* the new name first: at worst there are two */
    { Ch d = h->me.d; wipe(v, &d, &h->me.s); } h->me.s = s; h->me.d = in.c; h->up = in; return sync(v) ? 0 : E_(7);
}
static H *handle(Vol *v, const Core *me, const Core *up, int wr) {
    H *h = calloc(1, sizeof *h); if (!h) return 0; h->f.Rev = 0x10000; h->f.Open = h_open; h->f.Close = h_close; h->f.Delete = h_delete; h->f.Read = h_read; h->f.Write = h_write; h->f.GetPosition = h_getpos; h->f.SetPosition = h_setpos; h->f.GetInfo = h_getinfo; h->f.SetInfo = h_setinfo; h->f.Flush = h_flush;
    h->v = v; h->me = *me; h->up = *up; h->wr = wr; v->open++; return h;
}
static EFI_STATUS h_open(void *t, EFI_FILE **o, u16 *name, u64 mode, u64 attr) {
    H *h = t, *k; Vol *v = h->v; Core c, in; u16 nm[260]; int r, wr = (mode & 2) != 0; if (v->over) return E_(12); if (wr && v->ro) return E_(8);
    r = walk(v, &h->me, name, &c, &in, nm); if (!r) return E_(14); if (r == 1) { Core m; if (!(mode >> 63) || !wr) return E_(14); if (!make(v, &in, nm, (attr & 0x10) != 0, &m)) { sync(v); return E_(11); } c = m; }
    if (!(k = handle(v, &c, &in, wr))) return E_(9); *o = &k->f; return 0;
}

/* ---- a drive ---- */
static int table(Vol *v, u32 first, u64 len) {                       /* small letters to large ones; packed: ffff, n means that n letters stay as they are */
    Ch c; u16 *t; u32 i, k; if (len < 2 || len > 131072 || !(v->up = malloc(131072)) || !(t = malloc(131072))) return 0; for (i = 0; i < 65536; i++) v->up[i] = (u16)i; memset(&c, 0, sizeof c); c.first = first; c.len = len;
    if (!rw(v, &c, 0, len, (u8 *)t, 0)) { free(t); return 0; } for (i = k = 0; k < len / 2 && i < 65536; k++) if (t[k] == 0xffff && k + 1 < len / 2) i += t[++k]; else v->up[i++] = t[k]; free(t); return 1;
}
/* 0: not exFAT, or too damaged */
EFI_FILE *exfat_open(EFI_HANDLE dev, EFI_BLK *b, int *ro) {
    Vol *v; u8 *s; int i, ok = 0; u32 k, bits = 0, tab = 0; u64 mapn = 0, tabn = 0; H *h; Core c; if (b->Media->BlockSize < 512 || b->Media->BlockSize > 4096 || !(v = calloc(1, sizeof *v))) return 0;
    v->h = dev; v->b = b; v->mid = b->Media->MediaId; v->ss = b->Media->BlockSize; v->size = (b->Media->LastBlock + 1) * v->ss; v->ro = b->Media->ReadOnly; v->mem = page_alloc(NB * BS_); v->big = page_alloc(BIG); if (!v->mem || !v->big) goto no; for (i = 0; i < NB; i++) v->c[i].p = v->mem + i * BS_;
    if (!(s = meta(v, 0, 0)) || memcmp(s + 3, "EXFAT   ", 8) || R16(s + 510) != 0xAA55 || s[108] < 9 || s[108] > 12 || s[109] > 25 - s[108] || (1u << s[108]) < v->ss) goto no;
    { u32 z = 1u << s[108]; u64 vol = R64(s + 72) * z; v->cs = z << s[109]; v->fat = (u64)R32(s + 80) * z; v->heap = (u64)R32(s + 88) * z; v->ncl = R32(s + 92); k = R32(s + 84); if (s[110] != 1 || s[105] != 1) v->ro = 1; if (s[106] & 2) v->marked = 2; if (vol < v->size) v->size = vol;
      if (!v->ncl || v->ncl > 0xfffffff0 || v->heap + (u64)v->ncl * v->cs > v->size || (u64)k * z < ((u64)v->ncl + 2) * 4 || v->fat + (u64)k * z > v->heap) goto no; v->top.first = R32(s + 96); }
    { u32 x = v->top.first, n = 0; for (; good(v, x) && n < v->ncl && (u64)n * v->cs < 256 << 20; n++) x = fat_get(v, x); v->top.len = (u64)n * v->cs; if (!n) goto no; }
    for (k = 0; (s = dent(v, &v->top, k, 0)) && s[0]; k++) { if (s[0] == 0x81 && !(s[1] & 1)) bits = R32(s + 20), mapn = R64(s + 24); else if (s[0] == 0x82) tab = R32(s + 20), tabn = R64(s + 24); else if (s[0] == 0x83) { i = s[1] > 11 ? 11 : s[1]; memcpy(v->label, s + 2, i * 2); v->label[i] = 0; } }
    if (!good(v, bits) || mapn < ((u64)v->ncl + 7) / 8 || !good(v, tab) || !(v->map = malloc(((u64)v->ncl + 7) / 8 + 8))) goto no; v->mapat = bits;
    { Ch m; memset(&m, 0, sizeof m); m.first = bits; m.len = mapn; for (k = 1; k < count(v, mapn); k++) if (cl_at(v, &m, k) != bits + k) v->ro = 1; if (!rw(v, &m, 0, ((u64)v->ncl + 7) / 8, v->map, 0)) goto no; } for (k = 0; k < v->ncl; k++) v->nfree += !used(v, k + 2); if (!table(v, tab, tabn)) goto no;
    memset(&c, 0, sizeof c); c.top = c.dir = 1; c.c = v->top; if (!(h = handle(v, &c, &c, 1))) goto no; *ro = v->ro; return &h->f;
no: (void)ok; v->over = 1; drop(v); return 0;
}
/* a second after the last writing the drive is in order again. Also before it is pulled out (now) */
void exfat_rest(EFI_FILE *root, int now) { Vol *v = ((H *)root)->v; if (v->marked == 1 && !v->bad && (now || ticks_ms() - v->wrote > 1000) && sync(v)) { mark(v, 0); if (here(v)) v->b->Flush(v->b); } }
/* it is gone, or about to: files that are still open only give errors from now on */
void exfat_shut(EFI_FILE *root) { H *h = (H *)root; Vol *v = h->v; exfat_rest(root, 1); v->over = 1; h_close(root); }
