/* Unpacks Zstandard (RFC 8878), the format of the pieces in a squashfs image. Only what one whole frame needs: everything that was unpacked so far is still
 * there, so a copy from further back is a copy from the output. No dictionaries. Every length and distance is checked: the data may be damaged. */
#ifndef ZSTD_TEST
#include "kernel.h"
#endif
typedef struct { u8 sym, bits; u16 base; } Fse;                              /* a state of an FSE table: what it stands for, and how to the next one */
typedef struct { u8 sym, bits; } Huf;
typedef struct {
    Fse ll[512], of[256], ml[512]; int lla, ofa, mla;                        /* literal lengths, distances, match lengths; how many bits their states have (-1: none yet) */
    Huf huf[2048]; int hufbits; u32 rep[3]; u8 lit[131072 + 32];
} Zs;
static u16 z16(const u8 *p) { return p[0] | p[1] << 8; }
static u32 z24(const u8 *p) { return p[0] | p[1] << 8 | (u32)p[2] << 16; }
static int hibit(u32 x) { int n = -1; while (x) x >>= 1, n++; return n; }

/* bits read from the end of a piece towards its beginning. "at" may go below 0: then zeros come */
typedef struct { const u8 *p; i64 at, far; } Back;                            /* far: up to this bit 8 bytes can be read at once */
static int back_open(Back *b, const u8 *p, i64 n) { if (n < 1 || !p[n - 1]) return 0; b->p = p; b->at = n * 8 - 8 + hibit(p[n - 1]); b->far = (n - 8) * 8 + 7; return 1; }
#define LOOK(b, a) (*(const u64 *)((b).p + ((a) >> 3)) >> ((a) & 7))          /* from bit a on, at least 57 bits. Only for 0 <= a <= far. This compiler makes no fast code out of small functions */
static u64 back_look(Back *b, int n) {                                       /* the next n bits (at most 56), without taking them */
    i64 a = b->at - n; u64 x = 0; int i, sh; if (!n) return 0; if (a >= 0 && a <= b->far) return LOOK(*b, a) & (((u64)1 << n) - 1); if (a < 0) { if (b->at <= 0) return 0; sh = (int)-a; n = (int)b->at; a = 0; } else sh = 0;
    { const u8 *q = b->p + (a >> 3); int k = (int)(a & 7), m = (k + n + 7) >> 3; for (i = m - 1; i >= 0; i--) x = x << 8 | (i < 8 ? q[i] : 0); x >>= k; } return (x & (((u64)1 << n) - 1)) << sh;
}
static u64 back_get(Back *b, int n) { u64 x = back_look(b, n); b->at -= n; return x; }

/* how often each symbol comes, as the frame writes it; the length of that in bytes, or -1 */
static int counts(const u8 *p, i64 n, i16 *c, int *max, int *log, int maxlog) {
    i64 at = 4, end = n * 8; int left, s = 0, thr, bits; if (n < 1) return -1; *log = (p[0] & 15) + 5; if (*log > maxlog) return -1; left = (1 << *log) + 1; thr = 1 << *log; bits = *log + 1;
#define TAKE(k) ({ u32 v_ = 0; int i_; for (i_ = 0; i_ < (k); i_++) if (at + i_ < end) v_ |= (u32)(p[(at + i_) >> 3] >> ((at + i_) & 7) & 1) << i_; v_; })
    while (left > 1 && s <= *max) {
        int most = 2 * thr - 1 - left, v = (int)TAKE(bits); if ((v & (thr - 1)) < most) v &= thr - 1, at += bits - 1; else { v &= 2 * thr - 1; if (v >= thr) v -= most; at += bits; }
        v--; left -= v < 0 ? -v : v; c[s++] = v; if (at > end) return -1;
        if (!v) { int r; do { r = (int)TAKE(2); at += 2; for (int i = 0; i < r; i++) { if (s > *max) return -1; c[s++] = 0; } } while (r == 3 && at < end); }
        while (left < thr) bits--, thr >>= 1; if (left < 1) return -1;
    }
    if (left != 1) return -1; *max = s - 1; return (int)((at + 7) >> 3);
}
static int fse_build(Fse *t, const i16 *c, int max, int log) {
    int size = 1 << log, hi = size - 1, s, i, pos = 0, step = (size >> 1) + (size >> 3) + 3; u16 next[256];
    for (s = 0; s <= max; s++) if (c[s] == -1) t[hi--].sym = s, next[s] = 1; else next[s] = c[s];
    for (s = 0; s <= max; s++) for (i = 0; i < c[s]; i++) { t[pos].sym = s; do pos = (pos + step) & (size - 1); while (pos > hi); }
    if (pos) return 0; for (i = 0; i < size; i++) { u32 n = next[t[i].sym]++; t[i].bits = log - hibit(n); t[i].base = (n << t[i].bits) - size; } return 1;
}
/* the table for the literals: how long each letter's code is, and from that every code */
static int huf_read(Zs *z, const u8 *p, i64 n) {
    u8 w[256]; int k = 0, used, i, max, log; u32 sum = 0, rank[14]; if (n < 1) return -1; memset(w, 0, sizeof w);
    if (p[0] >= 128) { k = p[0] - 127; used = 1 + (k + 1) / 2; if (used > n) return -1; for (i = 0; i < k; i++) w[i] = i & 1 ? p[1 + i / 2] & 15 : p[1 + i / 2] >> 4; }
    else {
        static const int most = 255; i16 c[256]; Fse t[64]; Back b; int m = most, h, a, e; used = 1 + p[0]; if (used > n || (h = counts(p + 1, p[0], c, &m, &log, 6)) < 0 || !fse_build(t, c, m, log) || !back_open(&b, p + 1 + h, p[0] - h)) return -1;
        a = (int)back_get(&b, log); e = (int)back_get(&b, log); if (b.at < 0) return -1;
        for (;;) { if (k > 253) return -1; w[k++] = t[a].sym; if (b.at < t[a].bits) { w[k++] = t[e].sym; break; } a = t[a].base + (int)back_get(&b, t[a].bits); if (k > 253) return -1; w[k++] = t[e].sym; if (b.at < t[e].bits) { w[k++] = t[a].sym; break; } e = t[e].base + (int)back_get(&b, t[e].bits); }
    }
    for (i = 0; i < k; i++) { if (w[i] > 12) return -1; if (w[i]) sum += 1u << (w[i] - 1); } if (!sum) return -1; max = hibit(sum) + 1; if (max > 11) return -1; i = (1 << max) - sum; if (i & (i - 1)) return -1; w[k++] = hibit(i) + 1;      /* the last one follows from the others */
    { u32 at = 0; int r; memset(rank, 0, sizeof rank); for (r = 1; r <= max; r++) { for (i = 0; i < k; i++) if (w[i] == r) { u32 len = 1u << (r - 1), j; if (at + len > 1u << max) return -1; for (j = 0; j < len; j++) z->huf[at + j].sym = i, z->huf[at + j].bits = max + 1 - r; at += len; } } if (at != 1u << max) return -1; }
    z->hufbits = max; return used;
}
static int huf_stream(Zs *z, const u8 *p, i64 n, u8 *o, i64 k) {
    Back b; int m = z->hufbits; u32 mask = (1u << m) - 1; if (!back_open(&b, p, n)) return 0;
    { const Huf *t = z->huf, *h; i64 at = b.at, a; u64 x; int s = 56 - m;
    while (k >= 4 && (a = at - 56) >= 0 && a <= b.far) {
        x = LOOK(b, a); h = t + (x >> s & mask); o[0] = h->sym; x <<= h->bits; at -= h->bits; h = t + (x >> s & mask); o[1] = h->sym; x <<= h->bits; at -= h->bits;
        h = t + (x >> s & mask); o[2] = h->sym; x <<= h->bits; at -= h->bits; h = t + (x >> s & mask); o[3] = h->sym; at -= h->bits; o += 4; k -= 4; } b.at = at; }
    while (k--) { Huf h = z->huf[back_look(&b, m)]; *o++ = h.sym; b.at -= h.bits; } return b.at == 0;
}
static const u8 *literals(Zs *z, const u8 *p, i64 n, const u8 **lit, i64 *nl) {      /* the letters that are not repeats; returns what is behind them */
    int ty = p[0] & 3, f = p[0] >> 2 & 3, h; i64 r, c = 0; u32 w;
    if (ty < 2) { if (!(f & 1)) h = 1, r = p[0] >> 3; else if (f == 1) { if (n < 2) return 0; h = 2, r = z16(p) >> 4; } else { if (n < 3) return 0; h = 3, r = z24(p) >> 4; }
        if (r > 131072) return 0; *nl = r; if (!ty) { if (h + r > n) return 0; *lit = p + h; return p + h + r; } if (h + 1 > n) return 0; memset(z->lit, p[h], r); *lit = z->lit; return p + h + 1; }
    if (n < 5) return 0; w = z24(p) | (u32)p[3] << 24; if (f < 2) h = 3, r = w >> 4 & 1023, c = w >> 14 & 1023; else if (f == 2) h = 4, r = w >> 4 & 16383, c = w >> 18; else h = 5, r = w >> 4 & 262143, c = w >> 22 | (u32)p[4] << 10;
    if (r > 131072 || h + c > n) return 0; *lit = z->lit; *nl = r; p += h; { const u8 *e = p + c; int u;
      if (ty == 2) { if ((u = huf_read(z, p, c)) < 0) return 0; p += u; } else if (!z->hufbits) return 0; c = e - p;
      if (!f) return huf_stream(z, p, c, z->lit, r) ? e : 0; if (c < 6) return 0; { i64 a = z16(p), b = z16(p + 2), d = z16(p + 4), q = (r + 3) / 4; p += 6; if (a + b + d + 6 > c || q * 3 > r) return 0;
        return huf_stream(z, p, a, z->lit, q) && huf_stream(z, p + a, b, z->lit + q, q) && huf_stream(z, p + a + b, d, z->lit + 2 * q, q) && huf_stream(z, p + a + b + d, c - 6 - a - b - d, z->lit + 3 * q, r - 3 * q) ? e : 0; } }
}
static const i16 ll_def[36] = { 4,3,2,2,2,2,2,2,2,2,2,2,2,1,1,1,2,2,2,2,2,2,2,2,2,3,2,1,1,1,1,1,-1,-1,-1,-1 }, of_def[29] = { 1,1,1,1,1,1,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1 },
    ml_def[53] = { 1,4,3,2,2,2,2,2,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,-1,-1,-1,-1,-1,-1,-1 };
static const u32 ll_base[36] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,18,20,22,24,28,32,40,48,64,128,256,512,1024,2048,4096,8192,16384,32768,65536 }, ml_base[53] = { 3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,39,41,43,47,51,59,67,83,99,131,259,515,1027,2051,4099,8195,16387,32771,65539 };
static const u8 ll_more[36] = { 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,6,7,8,9,10,11,12,13,14,15,16 }, ml_more[53] = { 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,3,3,4,4,5,7,8,9,10,11,12,13,14,15,16 };
static int table(Fse *t, int *log, int mode, const u8 *p, i64 n, const i16 *def, int ndef, int deflog, int max, int maxlog) {      /* bytes used, or -1 */
    if (mode == 0) { *log = deflog; return fse_build(t, def, ndef - 1, deflog) ? 0 : -1; }
    if (mode == 1) { if (n < 1 || p[0] > max) return -1; t[0].sym = p[0]; t[0].bits = 0; t[0].base = 0; *log = 0; return 1; }
    if (mode == 2) { i16 c[256]; int m = max, l, u = counts(p, n, c, &m, &l, maxlog); if (u < 0 || !fse_build(t, c, m, l)) return -1; *log = l; return u; } return *log < 0 ? -1 : 0;
}
static i64 block(Zs *z, const u8 *p, i64 n, u8 *out, i64 at, i64 cap) {      /* one packed block; where the output ends then, or -1 */
    const u8 *e = p + n, *l, *q; i64 nl; int ns, m, u; if (n < 1 || !(q = literals(z, p, n, &l, &nl)) || q >= e) return -1; p = q; ns = *p++;
    if (ns >= 128) { if (ns < 255) { if (p >= e) return -1; ns = (ns - 128) << 8 | *p++; } else { if (e - p < 2) return -1; ns = z16(p) + 0x7F00; p += 2; } }
    if (ns) {
        Back b; u32 a, o, c; if (p >= e) return -1; m = *p++; if (m & 3) return -1;
        if ((u = table(z->ll, &z->lla, m >> 6, p, e - p, ll_def, 36, 6, 35, 9)) < 0) return -1; p += u; if ((u = table(z->of, &z->ofa, m >> 4 & 3, p, e - p, of_def, 29, 5, 31, 8)) < 0) return -1; p += u;
        if ((u = table(z->ml, &z->mla, m >> 2 & 3, p, e - p, ml_def, 53, 6, 52, 9)) < 0) return -1; p += u; if (!back_open(&b, p, e - p)) return -1;
        a = (u32)back_get(&b, z->lla); o = (u32)back_get(&b, z->ofa); c = (u32)back_get(&b, z->mla);
        while (ns--) {
            Fse *L = &z->ll[a], *O = &z->of[o], *C = &z->ml[c]; u64 d; i64 ln, mn, i; const u8 *s; u8 *w;
            int ob = O->sym, mb = ml_more[C->sym], lb = ll_more[L->sym]; i64 a0 = b.at - ob - mb - lb;
            if (ob + mb + lb <= 56 && a0 >= 0 && a0 <= b.far) { u64 x = LOOK(b, a0); b.at = a0; ln = ll_base[L->sym] + (x & (((u64)1 << lb) - 1)); x >>= lb; mn = ml_base[C->sym] + (x & (((u64)1 << mb) - 1)); x >>= mb; d = ((u64)1 << ob) + (x & (((u64)1 << ob) - 1)); }
            else { d = (1ull << O->sym) + back_get(&b, O->sym); mn = ml_base[C->sym] + back_get(&b, ml_more[C->sym]); ln = ll_base[L->sym] + back_get(&b, ll_more[L->sym]); }
            if (d > 3) { d -= 3; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = (u32)d; }
            else { int k = (int)d - 1 + (ln == 0); if (k == 3) d = z->rep[0] - 1; else d = z->rep[k]; if (k) { if (k > 1) z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0]; z->rep[0] = (u32)d; } }
            a0 = b.at - L->bits - C->bits - O->bits;
            if (ns && a0 >= 0 && a0 <= b.far) { u64 x = LOOK(b, a0); b.at = a0; o = O->base + (u32)(x & ((1u << O->bits) - 1)); x >>= O->bits; c = C->base + (u32)(x & ((1u << C->bits) - 1)); x >>= C->bits; a = L->base + (u32)(x & ((1u << L->bits) - 1)); }
            else if (ns) { a = L->base + (u32)back_get(&b, L->bits); c = C->base + (u32)back_get(&b, C->bits); o = O->base + (u32)back_get(&b, O->bits); }
            if (b.at < 0 || ln > nl || ln + mn > cap - at) return -1; if (l >= z->lit && l < z->lit + sizeof z->lit && at + ln + 8 <= cap) for (i = 0; i < ln; i += 8) *(u64 *)(out + at + i) = *(const u64 *)(l + i); else memcpy(out + at, l, ln); l += ln; nl -= ln; at += ln; if (!d || d > (u64)at) return -1;
            s = out + at - d; w = out + at; if (d >= 8) { for (i = 0; i + 8 <= mn; i += 8) *(u64 *)(w + i) = *(u64 *)(s + i); for (; i < mn; i++) w[i] = s[i]; } else for (i = 0; i < mn; i++) w[i] = s[i]; at += mn;
        }
        if (b.at) return -1;
    } else if (p != e) return -1;
    if (nl > cap - at) return -1; memcpy(out + at, l, nl); return at + nl;
}
/* one frame at p, n bytes, into out: how long that is, or -1 */
i64 zstd_unpack(const u8 *p, i64 n, u8 *out, i64 cap) {
    static const u8 ds[4] = { 0, 1, 2, 4 }, fs[4] = { 0, 2, 4, 8 }; Zs *z; const u8 *e = p + n; int d, one, last = 0; i64 at = 0, h;
    if (n < 6 || p[0] != 0x28 || p[1] != 0xB5 || p[2] != 0x2F || p[3] != 0xFD) return -1; d = p[4]; one = d >> 5 & 1; if (d & 8 || d & 3) return -1;      /* a dictionary */
    h = 5 + !one + ds[d & 3] + (d >> 6 ? fs[d >> 6] : one); if (h > n) return -1; p += h; if (!(z = malloc(sizeof *z))) return -1; z->lla = z->ofa = z->mla = -1; z->hufbits = 0; z->rep[0] = 1; z->rep[1] = 4; z->rep[2] = 8;
    while (!last) { u32 b; i64 k; if (e - p < 3) { at = -1; break; } b = z24(p); p += 3; last = b & 1; k = b >> 3;
        if ((b >> 1 & 3) == 0) { if (k > e - p || k > cap - at) { at = -1; break; } memcpy(out + at, p, k); p += k; at += k; } else if ((b >> 1 & 3) == 1) { if (e - p < 1 || k > cap - at) { at = -1; break; } memset(out + at, *p++, k); at += k; }
        else if ((b >> 1 & 3) == 2) { if (k > e - p || (at = block(z, p, k, out, at, cap)) < 0) { at = -1; break; } p += k; } else { at = -1; break; } }
    free(z); return at;
}
