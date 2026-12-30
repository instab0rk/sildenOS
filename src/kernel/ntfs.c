/* NTFS, the file system of Windows: only read. There is no line in here that writes, on purpose: a drive that Windows has not let go of properly (fast startup), or that it wants to repair, stays as it is.
 * ntfs_open() gives an EFI_FILE, the root folder, as exfat.c does. After the description of NTFS in the Linux-NTFS project's documentation. Test: tests/host/ntfs_test.sh, tests/vm/drives.py
 *
 * Everything on such a drive is a file, also the list of the files: the MFT, with a record of mostly 1 KB for each. A record holds attributes: names, times, and the contents ($DATA), which are in the
 * record itself when they are short, and otherwise in runs of clusters somewhere on the drive. When a record is too small, a list says which other records have the rest. A folder is an index of names in
 * blocks of mostly 4 KB. What the drive says is checked before it is used: it may be damaged, or made to do harm. */
#ifdef NTFS_TEST
#include "stdfs_host.h"
typedef void *EFI_HANDLE; static void *proto(EFI_HANDLE h, EFI_GUID g);
#define G_BLK {0x964e5b21,0x6459,0x11d2,{0x8e,0x39,0x00,0xa0,0xc9,0x69,0x72,0x3b}}
#else
#include "kernel.h"
#endif
typedef struct { u64 vcn, lcn, n; } Run;                          /* lcn NONE: a hole, all zeros */
typedef struct { Run *r; int n, cap; u8 *res; u64 size, valid; u32 unit; int bad; } Str;      /* res: it was in the record. unit: compressed, in pieces of so many clusters */
enum { NB = 64, BS_ = 4096, BIG = 1 << 20, UNIT = 65536 };
typedef struct { u64 at; u8 *p; u32 used; int ok; } Blk;
typedef struct Vol { EFI_HANDLE h; EFI_BLK *b; u32 mid, ss, cs, rs, clock; u64 size, ncl, nfree; Str mft; Blk c[NB]; u8 *mem, *big, *cu; u64 cu_of, cu_at; u16 *up, label[34]; int bad, open, over, dirty; } Vol;
typedef struct { u64 ref, t[3], size; u32 attr, tag; int l; u16 name[256]; } Ent;
typedef struct { Str root, all, map; u32 bs, off, end; u64 blk; int in; u8 *buf; } Dir;      /* where a listing is: in: 0 the root part, 1 the blocks */
typedef struct { EFI_FILE f; Vol *v; Ent me; int dir; Str s; u64 pos, id; Dir d; } H;
#define E_(n) (0x8000000000000000ULL | (n))
#define NONE (~(u64)0)
#define R16(p) (*(u16 *)(p))
#define R32(p) (*(u32 *)(p))
#define R64(p) (*(u64 *)(p))
#define NO(ref) ((ref) & 0xffffffffffffULL)

/* ---- the drive ---- */
/* pulled out: the firmware throws its part for the drive away, also in the middle of our work. So it is asked for by its handle each time, and never looked into when it is another one, or none */
static int here(Vol *v) { static const EFI_GUID g = G_BLK; if (!v->bad && proto(v->h, g) != (void *)v->b) v->bad = 1; return !v->bad && v->b->Media->Present && v->b->Media->MediaId == v->mid; }
static int io(Vol *v, u64 at, u32 n, void *p) {
    u64 t; if (v->over || at > v->size || n > v->size - at || !here(v)) return 0; t = ticks_ms();
    if (EFI_ERR(v->b->Read(v->b, v->mid, at / v->ss, n, p))) { t = ticks_ms() - t; klog("ntfs: reading %d bytes failed after %d ms\n", n, (int)t); if (t > 500) v->bad = 1; return 0; } return 1;
}
static u8 *meta(Vol *v, u64 off) {
    u64 at = off & ~(u64)(BS_ - 1); int i, k = 0; if (at >= v->size) return 0; for (i = 0; i < NB; i++) if (v->c[i].ok && v->c[i].at == at) { k = i; goto have; }
    for (i = 0; i < NB; i++) { if (!v->c[i].ok) { k = i; break; } if (v->c[i].used < v->c[k].used) k = i; }
    v->c[k].ok = 0; if (!io(v, at, v->size - at < BS_ ? (u32)(v->size - at) : BS_, v->c[k].p)) return 0; v->c[k].at = at; v->c[k].ok = 1;
have: v->c[k].used = ++v->clock; return v->c[k].p + (off - at);
}
static int bytes(Vol *v, u64 at, u64 n, u8 *p) {                   /* any place, any length */
    while (n) {
        u32 m; u8 *q; if (at >= v->size) return 0; if (!(at % v->ss) && n >= BS_) { m = n > BIG ? BIG : (u32)n; m -= m % v->ss; if (!io(v, at, m, v->big)) return 0; memcpy(p, v->big, m); }
        else { m = BS_ - (u32)(at & (BS_ - 1)); if (m > n) m = (u32)n; if (!(q = meta(v, at))) return 0; memcpy(p, q, m); }
        p += m; at += m; n -= m;
    }
    return 1;
}

/* ---- contents ---- */
static void s_free(Str *s) { free(s->r); free(s->res); memset(s, 0, sizeof *s); }
static Run *run_at(Str *s, u64 vcn) { int a = 0, b = s->n - 1; while (a <= b) { int m = (a + b) / 2; Run *r = &s->r[m]; if (vcn < r->vcn) b = m - 1; else if (vcn >= r->vcn + r->n) a = m + 1; else return r; } return 0; }
static int plain(Vol *v, Str *s, u64 pos, u64 n, u8 *p) {           /* as it stands on the drive */
    while (n) { u64 vcn = pos / v->cs, off = pos % v->cs, m; Run *r = run_at(s, vcn); if (!r) return 0; m = (r->vcn + r->n - vcn) * v->cs - off; if (m > n) m = n; if (r->lcn == NONE) memset(p, 0, m); else if (!bytes(v, (r->lcn + vcn - r->vcn) * v->cs + off, m, p)) return 0; p += m; pos += m; n -= m; } return 1;
}
/* LZNT1: pieces of 4 KB, each either as it is or with "copy so many letters from so far back" in between */
static int unpack(const u8 *s, u32 n, u8 *o, u32 room) {
    u32 i = 0, at = 0; memset(o, 0, room);
    while (i + 2 <= n && at < room) {
        u32 h = R16(s + i), len = (h & 0xfff) + 1, end, from = at, k; if (!h) break; i += 2; if (len > n - i) return 0; end = i + len;
        if (!(h & 0x8000)) { k = len > room - at ? room - at : len; memcpy(o + at, s + i, k); at = from + 4096; i = end; continue; }
        while (i < end) {
            u32 flags = s[i++], b; for (b = 0; b < 8 && i < end; b++, flags >>= 1) {
                if (!(flags & 1)) { if (at >= room || at - from >= 4096) return 0; o[at++] = s[i++]; continue; }
                { u32 w, bits = 4, d = at - from, dist, l; if (i + 2 > end || !d) return 0; w = R16(s + i); i += 2; while (bits < 12 && d > 1u << bits) bits++; dist = (w >> (16 - bits)) + 1; l = (w & ((1u << (16 - bits)) - 1)) + 3; if (dist > d || l > room - at || l > 4096 - d) return 0; while (l--) o[at] = o[at - dist], at++; }
            }
        }
        at = from + 4096;
    }
    return 1;
}
static int packed(Vol *v, Str *s, u64 id, u64 pos, u64 n, u8 *p) {  /* compressed: 16 clusters at a time, of which only the first are there. The last such piece is kept */
    u32 us = s->unit * v->cs; if (!v->cu && !(v->cu = malloc(2 * UNIT))) return 0; if (us > UNIT) return 0;
    while (n) {
        u64 k = pos / us, off = pos % us, m = us - off; if (m > n) m = n;
        if (v->cu_of != id || v->cu_at != k) {
            u32 have = 0; int hole = 0; u64 c; v->cu_of = NONE; for (c = k * s->unit; c < (k + 1) * s->unit; c++) { Run *r = run_at(s, c); if (r && r->lcn != NONE && !hole) have++; else hole = 1; }
            if (!have) memset(v->cu, 0, us); else if (have == s->unit) { if (!plain(v, s, k * us, us, v->cu)) return 0; } else if (!plain(v, s, k * us, (u64)have * v->cs, v->cu + UNIT) || !unpack(v->cu + UNIT, have * v->cs, v->cu, us)) return 0;
            v->cu_of = id; v->cu_at = k;
        }
        memcpy(p, v->cu + off, m); p += m; pos += m; n -= m;
    }
    return 1;
}
static int s_read(Vol *v, Str *s, u64 id, u64 pos, u64 n, u8 *p) {  /* id: whose it is, for what packed() keeps */
    u64 a; if (pos > s->size || n > s->size - pos) return 0; if (s->res) { memcpy(p, s->res + pos, n); return 1; } a = pos < s->valid ? s->valid - pos : 0; if (a > n) a = n; if (n > a) memset(p + a, 0, n - a);
    return !a || (s->unit ? packed(v, s, id, pos, a, p) : plain(v, s, pos, a, p));
}

/* ---- records and their attributes ---- */
/* the last two bytes of every 512 were put aside when it was written, with a number in their place: so half a record is noticed */
static int fixup(u8 *p, u32 n, const char *magic) {
    u32 o = R16(p + 4), c = R16(p + 6), i; if (memcmp(p, magic, 4) || o & 1 || c != n / 512 + 1 || o + c * 2 > n) return 0;
    for (i = 1; i < c; i++) { u8 *q = p + i * 512 - 2; if (R16(q) != R16(p + o)) return 0; R16(q) = R16(p + o + i * 2); } return 1;
}
static int record(Vol *v, u64 no, u8 *p) { return no < v->mft.size / v->rs && s_read(v, &v->mft, NONE, no * v->rs, v->rs, p) && fixup(p, v->rs, "FILE") && R16(p + 22) & 1; }
static u8 *attr(Vol *v, u8 *rec, u32 *at) {                         /* the next one from *at on (0: the first), whole and inside the record */
    u32 o = *at ? *at : R16(rec + 20), l; u8 *a = rec + o; if (o & 7 || o + 24 > v->rs || R32(a) == 0xffffffff) return 0; l = R32(a + 4); if (l < 24 || l & 7 || l > v->rs - o || (u32)a[9] * 2 + R16(a + 10) > l) return 0;
    if (a[8] ? l < 64 : (R16(a + 20) > l || R32(a + 16) > l - R16(a + 20))) return 0; *at = o + l; return a;
}
static int named(const u8 *a, const char *n) { int i, l = (int)strlen(n); if (a[9] != l) return 0; for (i = 0; i < l; i++) if (R16(a + R16(a + 10) + i * 2) != (u8)n[i]) return 0; return 1; }
static int runs(Vol *v, Str *s, const u8 *a) {                      /* the runs of an attribute, behind those that are there */
    u32 l = R32(a + 4), o = R16(a + 32); u64 vcn = R64(a + 16), lcn = 0; if (vcn != (s->n ? s->r[s->n - 1].vcn + s->r[s->n - 1].n : 0)) return 0;
    while (o < l && a[o]) {
        u32 nl = a[o] & 15, no = a[o] >> 4, i; u64 n = 0, d = 0; if (!nl || nl > 8 || no > 8 || o + 1 + nl + no > l) return 0; for (i = 0; i < nl; i++) n |= (u64)a[o + 1 + i] << i * 8; for (i = 0; i < no; i++) d |= (u64)a[o + 1 + nl + i] << i * 8; if (no && no < 8 && a[o + nl + no] & 0x80) d |= NONE << no * 8;
        o += 1 + nl + no; if (!n || n > 1ULL << 44 || vcn > 1ULL << 44) return 0; if (no) { lcn += d; if (lcn >= v->ncl || n > v->ncl - lcn) return 0; }
        if (s->n == s->cap) { Run *r = realloc(s->r, (s->cap = s->cap ? s->cap * 2 : 8) * sizeof *r); if (!r) return 0; s->r = r; } s->r[s->n].vcn = vcn; s->r[s->n].lcn = no ? lcn : NONE; s->r[s->n++].n = n; vcn += n;
    }
    return 1;
}
static int take(Vol *v, Str *s, const u8 *a) {
    if (!a[8]) { if (s->n || s->res || !(s->res = malloc(R32(a + 16) + 8))) return 0; s->size = s->valid = R32(a + 16); memcpy(s->res, a + R16(a + 20), s->size); return 1; } if (s->res) return 0;
    if (!R64(a + 16)) { u32 c = R16(a + 34); if (R64(a + 48) >> 60 || R64(a + 56) > R64(a + 48)) return 0; s->size = R64(a + 48); s->valid = R64(a + 56); if (c > 8 || R16(a + 12) & 0x4000) s->bad = 1; else if (c && R16(a + 12) & 0xff) s->unit = 1u << c; } return runs(v, s, a);      /* 4000: encrypted */
}
/* the attribute of that kind and name of file no. 1: there; 0: not, or damaged */
static int get(Vol *v, u64 no, u32 type, const char *name, Str *s) {
    u8 *rec = malloc(v->rs), *r2 = 0, *a, *l = 0; Str ls; u32 at = 0; int ok = 0; memset(s, 0, sizeof *s); memset(&ls, 0, sizeof ls); if (!rec || !record(v, no, rec)) goto out;
    while ((a = attr(v, rec, &at))) if (R32(a) == 0x20) { if (!take(v, &ls, a) || ls.size > 1 << 20 || !(l = malloc(ls.size + 8)) || !s_read(v, &ls, NONE, 0, ls.size, l)) goto out; break; }
    if (!l) { at = 0; while ((a = attr(v, rec, &at))) if (R32(a) == type && named(a, name)) { ok = take(v, s, a); break; } }
    else { u32 o = 0; u64 had = NONE; if (!(r2 = malloc(v->rs))) goto out;
        while (o + 26 <= ls.size) { u8 *e = l + o; u32 n = R16(e + 4); u64 in = NO(R64(e + 16)); if (n < 26 || n > ls.size - o || e[7] + (u32)e[6] * 2 > n) break; o += n; if (R32(e) != type) continue; { int i, k = (int)strlen(name); if (e[6] != k) continue; for (i = 0; i < k && R16(e + e[7] + i * 2) == (u8)name[i]; i++); if (i < k) continue; }
            if (in != had) { if (!record(v, in, r2)) { ok = 0; break; } had = in; } at = 0; ok = 0; while ((a = attr(v, r2, &at))) if (R32(a) == type && named(a, name) && (!a[8] || R64(a + 16) == R64(e + 8))) { ok = take(v, s, a); break; } if (!ok) break; } }
    if (ok && !s->res && s->valid && !s->n) ok = 0;
out: free(rec); free(r2); free(l); s_free(&ls); if (!ok) s_free(s); return ok;
}

/* ---- folders ---- */
static void d_free(Dir *d) { s_free(&d->root); s_free(&d->all); s_free(&d->map); free(d->buf); memset(d, 0, sizeof *d); }
static void d_first(Dir *d) { d->in = 0; d->blk = 0; d->off = 16 + R32(d->root.res + 16); d->end = 16 + R32(d->root.res + 20); }
static int d_open(Vol *v, u64 no, Dir *d) {
    memset(d, 0, sizeof *d); if (!get(v, no, 0x90, "$I30", &d->root) || !d->root.res || d->root.size < 32) goto bad; d->bs = R32(d->root.res + 8); if (d->bs < 512 || d->bs > 65536 || d->bs & (d->bs - 1)) goto bad;
    if (R32(d->root.res + 16) > d->root.size || R32(d->root.res + 20) > d->root.size - 16) goto bad;
    if (d->root.res[28] & 1 && (!get(v, no, 0xA0, "$I30", &d->all) || !get(v, no, 0xB0, "$I30", &d->map) || !(d->buf = malloc(d->bs)))) goto bad; d_first(d); return 1;
bad: d_free(d); return 0;
}
/* the next name, in the order they stand on the drive. 1, 0: no more, -1: damaged */
static int d_next(Vol *v, Dir *d, u64 no, Ent *e) {
    for (;;) {
        u8 *p = d->in ? d->buf : d->root.res, *k; u32 n, kl;
        if (d->off + 16 <= d->end) { p += d->off; n = R16(p + 8); if (n < 16 || n > d->end - d->off) return -1; if (!(R16(p + 12) & 2)) {
            d->off += n; kl = R16(p + 10); k = p + 16; if (kl < 66 || kl > n - 16 || 66 + (u32)k[64] * 2 > kl) return -1; if (k[65] == 2 || NO(R64(p)) < 24) continue;      /* 2: only the short name for DOS; the first 24 are NTFS' own */
            e->ref = R64(p); e->t[0] = R64(k + 8); e->t[1] = R64(k + 32); e->t[2] = R64(k + 16); e->size = R64(k + 48); e->attr = R32(k + 56); e->tag = e->attr & 0x400 ? R32(k + 60) : 0; e->l = k[64]; memcpy(e->name, k + 66, e->l * 2); e->name[e->l] = 0; return 1; } }
        if (!d->buf) return 0;
        for (;;) { u64 b = d->in ? d->blk + 1 : 0; u8 m; d->in = 1; d->blk = b; d->off = d->end = 0; if (b >= d->all.size / d->bs) { d->blk = b - 1; return 0; } if (b / 8 >= d->map.size || !s_read(v, &d->map, NONE, b / 8, 1, &m)) return -1; if (!(m >> (b & 7) & 1)) continue;
            if (!s_read(v, &d->all, NONE, b * d->bs, d->bs, d->buf) || !fixup(d->buf, d->bs, "INDX") || R32(d->buf + 24) > d->bs || R32(d->buf + 28) > d->bs - 24) return -1; d->off = 24 + R32(d->buf + 24); d->end = 24 + R32(d->buf + 28); break; }
    }
}
/* a place that leads elsewhere (a link, a junction), or is packed in a way that only Windows knows (WOF, deduplicated) */
static int odd(const Ent *e) { return e->tag == 0xA0000003 || e->tag == 0xA000000C || e->tag == 0x80000017 || e->tag == 0x80000013; }
static int is_dir(const Ent *e) { return e->attr >> 28 & 1 && !odd(e); }
static int same(Vol *v, const u16 *a, const u16 *b, int l) { int i; for (i = 0; i < l; i++) if (v->up[a[i]] != v->up[b[i]]) return 0; return 1; }

/* ---- as the firmware has it ---- */
static void when(EFI_TIME *o, u64 t) {                              /* 1/10 us since 1601, to a date (UTC) */
    u64 s = t / 10000000, z = s / 86400 + 584694, era = z / 146097, d = z - era * 146097, y = (d - d / 1460 + d / 36524 - d / 146096) / 365, q = d - (365 * y + y / 4 - y / 100), m = (5 * q + 2) / 153;
    memset(o, 0, sizeof *o); if (!t || t >> 62) { o->Year = 1980; o->Month = o->Day = 1; return; } o->Day = (u8)(q - (153 * m + 2) / 5 + 1); o->Month = (u8)(m < 10 ? m + 3 : m - 9); o->Year = (u16)(y + era * 400 + (o->Month <= 2)); s %= 86400; o->Hour = (u8)(s / 3600); o->Minute = (u8)(s / 60 % 60); o->Second = (u8)(s % 60);
}
static u64 fill_(const Ent *e, u64 room, EFI_FILE_INFO *o) { u64 n = 80 + 2 * (e->l + 1); if (room < n) return 0; memset(o, 0, 80); o->Size = n; o->FileSize = is_dir(e) ? 0 : e->size; o->PhysicalSize = o->FileSize; o->Attr = (e->attr & 0x26) | 1 | (is_dir(e) ? 0x10 : 0); when(&o->Create, e->t[0]); when(&o->Access, e->t[1]); when(&o->Modify, e->t[2]); memcpy(o->Name, e->name, 2 * (e->l + 1)); return n; }
static void drop(Vol *v) { if (!v->open && v->over) { s_free(&v->mft); if (v->mem) page_free(v->mem, NB * BS_); if (v->big) page_free(v->big, BIG); free(v->cu); free(v->up); free(v); } }
static EFI_STATUS h_close(void *t) { H *h = t; h->v->open--; drop(h->v); s_free(&h->s); d_free(&h->d); free(h); return 0; }
static EFI_STATUS h_delete(void *t) { h_close(t); return 2; }
static EFI_STATUS h_write(void *t, u64 *n, void *p) { (void)t; (void)p; *n = 0; return E_(8); }
static EFI_STATUS h_flush(void *t) { (void)t; return 0; }
static EFI_STATUS h_read(void *t, u64 *n, void *p) {
    H *h = t; Vol *v = h->v; u64 k = *n; if (h->dir) { Ent *e = malloc(sizeof *e); Dir was = h->d; int r; if (!e) return E_(9); r = d_next(v, &h->d, NO(h->me.ref), e); if (r < 1) { free(e); *n = 0; return r < 0 || v->bad ? E_(10) : 0; } k = fill_(e, k, p); free(e); if (!k) { h->d.off = was.off; h->d.end = was.end; if (h->d.blk != was.blk || h->d.in != was.in) { Dir *d = &h->d; d->off = d->in ? 24 + R32(d->buf + 24) : was.off; d->end = d->in ? 24 + R32(d->buf + 28) : was.end; } *n = 700; return E_(5); } *n = k; return 0; }
    if (h->pos >= h->s.size) { *n = 0; return 0; } if (k > h->s.size - h->pos) k = h->s.size - h->pos; if (h->s.bad || !s_read(v, &h->s, h->id, h->pos, k, p)) { *n = 0; return E_(7); } h->pos += k; *n = k; return 0;
}
static EFI_STATUS h_getpos(void *t, u64 *p) { *p = ((H *)t)->pos; return 0; }
static EFI_STATUS h_setpos(void *t, u64 p) { H *h = t; if (h->dir) { if (p) return E_(3); d_first(&h->d); return 0; } h->pos = p == NONE ? h->s.size : p; return 0; }
static EFI_STATUS h_getinfo(void *t, EFI_GUID *g, u64 *n, void *p) {
    static const EFI_GUID a = G_FINFO, b = G_FSINFO; H *h = t; Vol *v = h->v; if (!memcmp(g, &a, 16)) { u64 k = fill_(&h->me, *n, p); if (!k) { *n = 700; return E_(5); } *n = k; return 0; }
    if (!memcmp(g, &b, 16)) { EFI_FS_INFO *i = p; if (*n < 104) { *n = 104; return E_(5); } memset(i, 0, 104); i->Size = 104; i->ReadOnly = 1; i->VolSize = v->ncl * v->cs; i->FreeSpace = v->nfree; i->BlockSize = v->cs; memcpy(i->Label, v->label, 66); *n = 104; return 0; } return E_(3);
}
static EFI_STATUS h_setinfo(void *t, EFI_GUID *g, u64 n, void *p) { (void)t; (void)g; (void)n; (void)p; return E_(8); }
static EFI_STATUS h_open(void *t, EFI_FILE **o, u16 *name, u64 mode, u64 attr);
static u64 ids; static EFI_STATUS handle(Vol *v, const Ent *me, EFI_FILE **o) {
    H *h = calloc(1, sizeof *h); u8 *rec; int ok; if (!h) return E_(9); h->f.Rev = 0x10000; h->f.Open = h_open; h->f.Close = h_close; h->f.Delete = h_delete; h->f.Read = h_read; h->f.Write = h_write; h->f.GetPosition = h_getpos; h->f.SetPosition = h_setpos; h->f.GetInfo = h_getinfo; h->f.SetInfo = h_setinfo; h->f.Flush = h_flush;
    h->v = v; h->me = *me; h->dir = is_dir(me); h->id = ++ids; if (!(rec = malloc(v->rs))) { free(h); return E_(9); } ok = !odd(me) && record(v, NO(me->ref), rec) && (!(me->ref >> 48) || R16(rec + 16) == me->ref >> 48) && !R64(rec + 32) && (R16(rec + 22) >> 1 & 1) == h->dir; free(rec);      /* the number behind the name says whether it is still the same file */
    if (ok) ok = h->dir ? d_open(v, NO(me->ref), &h->d) : get(v, NO(me->ref), 0x80, "", &h->s); if (!ok) { free(h); return odd(me) ? E_(3) : E_(10); } if (!h->dir) h->me.size = h->s.size; v->open++; *o = &h->f; return 0;
}
static void top(Ent *e) { memset(e, 0, sizeof *e); e->ref = 5; e->attr = 0x10000000; }
static EFI_STATUS h_open(void *t, EFI_FILE **o, u16 *p, u64 mode, u64 attr) {
    H *h = t; Vol *v = h->v; Ent *c, *e; EFI_STATUS r = 0; (void)attr; if (v->over) return E_(12); if (mode & 2) return E_(8); if (!(c = malloc(2 * sizeof *c))) return E_(9); e = c + 1; *c = h->me; if (*p == '\\') top(c);
    while (*p && !r) { int l = 0, k; Dir d; if (*p == '\\') { p++; continue; } while (p[l] && p[l] != '\\') l++; if (l == 1 && *p == '.') { p++; continue; } if (l > 255 || !is_dir(c)) { r = E_(14); break; } if (!d_open(v, NO(c->ref), &d)) { r = E_(10); break; } while ((k = d_next(v, &d, NO(c->ref), e)) == 1 && !(e->l == l && same(v, e->name, p, l))); d_free(&d); if (k != 1) r = k ? E_(10) : E_(14); else *c = *e; p += l; }
    if (!r) r = handle(v, c, o); free(c); return r;
}

/* ---- a drive ---- */
/* 0: not NTFS, or too damaged. *dirty: Windows has not let go of it properly, or wants to repair it */
EFI_FILE *ntfs_open(EFI_HANDLE dev, EFI_BLK *b, int *dirty) {
    Vol *v; u8 *s, *rec = 0, *a; int i, k; u32 at = 0; u64 mft, n; Str x; Ent e; EFI_FILE *f; if (b->Media->BlockSize < 512 || b->Media->BlockSize > 4096 || !(v = calloc(1, sizeof *v))) return 0;
    v->h = dev; v->b = b; v->mid = b->Media->MediaId; v->ss = b->Media->BlockSize; v->size = (b->Media->LastBlock + 1) * v->ss; v->cu_of = NONE; v->mem = page_alloc(NB * BS_); v->big = page_alloc(BIG); if (!v->mem || !v->big) goto no; for (i = 0; i < NB; i++) v->c[i].p = v->mem + i * BS_;
    if (!(s = meta(v, 0)) || memcmp(s + 3, "NTFS    ", 8) || R16(s + 510) != 0xAA55) goto no; i = R16(s + 11); if (i < 512 || i > 4096 || i & (i - 1)) goto no; k = s[13]; if (k > 128) { k = 256 - k; if (k > 12) goto no; k = 1 << k; } if (!k || k & (k - 1) || (u64)k * i > 2 << 20) goto no; v->cs = k * i;
    n = R64(s + 40); if (!n || n > v->size / i) goto no; v->ncl = n / k; mft = R64(s + 48); k = (signed char)s[64]; if (k < -16 || !k) goto no; if (k < 0) v->rs = 1u << -k; else if ((u64)k * v->cs > 65536) goto no; else v->rs = k * v->cs; if (v->rs < 512 || v->rs > 65536 || v->rs & (v->rs - 1) || mft >= v->ncl) goto no;
    /* the MFT is its own first file. Where it is in pieces, the list of these may itself be in a later record */
    if (!(rec = malloc(v->rs)) || !bytes(v, mft * v->cs, v->rs, rec) || !fixup(rec, v->rs, "FILE")) goto no; while ((a = attr(v, rec, &at)) && R32(a) != 0x80); if (!a || !a[8] || !take(v, &v->mft, a) || v->mft.unit || v->mft.bad) goto no; if (!get(v, 0, 0x80, "", &x) || x.res) goto no; s_free(&v->mft); v->mft = x;
    if (!(v->up = malloc(131072)) || !get(v, 10, 0x80, "", &x)) goto no; k = x.size == 131072 && s_read(v, &x, NONE, 0, 131072, (u8 *)v->up); s_free(&x); if (!k) goto no;
    if (get(v, 3, 0x60, "", &x)) { if (x.res) memcpy(v->label, x.res, x.size > 64 ? 64 : x.size); s_free(&x); } v->dirty = 1; if (get(v, 3, 0x70, "", &x)) { if (x.res && x.size >= 12) v->dirty = R16(x.res + 10) & 1; s_free(&x); }
    if (get(v, 6, 0x80, "", &x)) { u8 *q = malloc(BIG); u64 o, used = 0, m = (v->ncl + 7) / 8; if (m > x.size) m = x.size; for (o = 0; q && o < m; o += BIG) { u32 j, l = m - o > BIG ? BIG : (u32)(m - o); if (!s_read(v, &x, NONE, o, l, q)) break; if (o + l == (v->ncl + 7) / 8 && v->ncl & 7) q[l - 1] &= (1 << (v->ncl & 7)) - 1; for (; l & 7; l++) q[l] = 0; for (j = 0; j < l; j += 8) { u64 w = R64(q + j); w -= w >> 1 & 0x5555555555555555ULL; w = (w & 0x3333333333333333ULL) + (w >> 2 & 0x3333333333333333ULL); used += ((w + (w >> 4)) & 0x0f0f0f0f0f0f0f0fULL) * 0x0101010101010101ULL >> 56; } } free(q); v->nfree = used < v->ncl ? (v->ncl - used) * v->cs : 0; s_free(&x); }
    top(&e); if (EFI_ERR(handle(v, &e, &f))) goto no; free(rec); *dirty = v->dirty; return f;
no: free(rec); v->over = 1; drop(v); return 0;
}
/* it is gone, or about to: files that are still open only give errors from now on */
void ntfs_shut(EFI_FILE *root) { ((H *)root)->v->over = 1; h_close(root); }
