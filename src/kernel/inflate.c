/* Unpacking compressed web pages: deflate (RFC 1951) inside gzip (RFC 1952) or zlib (RFC 1950) wrapping.
 * Huffman codes are decoded with a 9-bit lookup table and a slow path for longer codes. */
#ifndef INFLATE_TEST
#include "kernel.h"
#endif

typedef struct { const u8 *in; size_t n, pos; u32 bits; int nb; u8 *out; size_t on, cap, limit; int err; } Z;
#define FAST 9
typedef struct { short count[16], sym[320]; u16 fast[1 << FAST]; } Huff;      /* fast: symbol << 4 | length, 0 = slow path */

static int need(Z *z, int k) {
    while (z->nb < k) { if (z->pos >= z->n) { z->err = 1; return 0; } z->bits |= (u32)z->in[z->pos++] << z->nb; z->nb += 8; }
    return 1;
}
static u32 getbits(Z *z, int k) { u32 v; if (!k) return 0; if (!need(z, k)) return 0; v = z->bits & ((1u << k) - 1); z->bits >>= k; z->nb -= k; return v; }
static int emit(Z *z, int c) {
    if (z->on == z->cap) { size_t nc = z->cap ? z->cap * 2 : 65536; u8 *p; if (z->limit && nc > z->limit) nc = z->limit; if (nc <= z->on) { z->err = 2; return 0; } p = realloc(z->out, nc); if (!p) { z->err = 2; return 0; } z->out = p; z->cap = nc; }
    z->out[z->on++] = (u8)c; return 1;
}
static int build(Huff *h, const u8 *len, int n) {
    short offs[16]; int i, left = 1, code, sym, l;
    memset(h->count, 0, sizeof h->count); memset(h->fast, 0, sizeof h->fast);
    for (i = 0; i < n; i++) h->count[len[i]]++;
    if (h->count[0] == n) return 0;
    for (l = 1; l < 16; l++) { left <<= 1; left -= h->count[l]; if (left < 0) return -1; }
    offs[1] = 0; for (l = 1; l < 15; l++) offs[l + 1] = offs[l] + h->count[l];
    for (i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (short)i;
    /* the lookup table: codes up to FAST bits, stored bit-reversed as they arrive */
    code = 0; sym = 0;
    for (l = 1; l <= FAST; l++) {
        for (i = 0; i < h->count[l]; i++, code++, sym++) {
            int r = 0, b, c = code;
            for (b = 0; b < l; b++) { r = r << 1 | (c & 1); c >>= 1; }
            for (b = r; b < (1 << FAST); b += 1 << l) h->fast[b] = (u16)(h->sym[sym] << 4 | l);
        }
        code <<= 1;
    }
    return left;
}
static int decode(Z *z, const Huff *h) {
    int code = 0, first = 0, index = 0, l;
    { int e = z->err; need(z, FAST); z->err = e; }                /* near the end there may be fewer bits: fine */
    if (z->nb > 0) { u16 f = h->fast[z->bits & ((1 << FAST) - 1)]; if (f && (f & 15) <= z->nb) { z->bits >>= f & 15; z->nb -= f & 15; return f >> 4; } }
    for (l = 1; l < 16; l++) {
        code |= (int)getbits(z, 1); if (z->err) return -1;
        if (code - h->count[l] < first) return h->sym[index + (code - first)];
        index += h->count[l]; first += h->count[l]; first <<= 1; code <<= 1;
    }
    return -1;
}
static const short lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const short lext[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const short dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const short dext[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
static int codes(Z *z, const Huff *lc, const Huff *dc) {
    for (;;) {
        int s = decode(z, lc);
        if (s < 0) return -1;
        if (s < 256) { if (!emit(z, s)) return -1; continue; }
        if (s == 256) return 0;
        s -= 257; if (s >= 29) return -1;
        { int len = lbase[s] + (int)getbits(z, lext[s]), d = decode(z, dc); size_t dist;
          if (d < 0 || d >= 30) return -1;
          dist = dbase[d] + getbits(z, dext[d]);
          if (z->err || dist > z->on) return -1;
          while (len--) if (!emit(z, z->out[z->on - dist])) return -1; }
    }
}
static int inflate_raw(Z *z) {
    static Huff fl, fd; static int fixed_ready; int last;
    if (!fixed_ready) { u8 l[288]; int i; for (i = 0; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8; build(&fl, l, 288); for (i = 0; i < 30; i++) l[i] = 5; build(&fd, l, 30); fixed_ready = 1; }
    do {
        int type; last = (int)getbits(z, 1); type = (int)getbits(z, 2); if (z->err) return -1;
        if (type == 0) {                                           /* stored */
            u32 n; z->bits = 0; z->nb = 0;
            if (z->pos + 4 > z->n) return -1;
            n = z->in[z->pos] | z->in[z->pos + 1] << 8; if ((n ^ 0xffff) != (u32)(z->in[z->pos + 2] | z->in[z->pos + 3] << 8)) return -1;
            z->pos += 4; if (z->pos + n > z->n) return -1;
            while (n--) if (!emit(z, z->in[z->pos++])) return -1;
        } else if (type == 1) { if (codes(z, &fl, &fd)) return -1; }
        else if (type == 2) {
            static const u8 order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            u8 len[320]; Huff *lc = malloc(sizeof *lc), *dc = malloc(sizeof *dc); int nlen = (int)getbits(z, 5) + 257, ndist = (int)getbits(z, 5) + 1, ncode = (int)getbits(z, 4) + 4, i, r = -1;
            Huff *ch = malloc(sizeof *ch);
            if (nlen > 286 || ndist > 30) goto out;
            memset(len, 0, sizeof len);
            for (i = 0; i < ncode; i++) len[order[i]] = (u8)getbits(z, 3);
            if (z->err || build(ch, len, 19) != 0) goto out;
            for (i = 0; i < nlen + ndist; ) {
                int s = decode(z, ch), rep = 0, v = 0;
                if (s < 0) goto out;
                if (s < 16) { len[i++] = (u8)s; continue; }
                if (s == 16) { if (!i) goto out; v = len[i - 1]; rep = 3 + (int)getbits(z, 2); }
                else if (s == 17) rep = 3 + (int)getbits(z, 3); else rep = 11 + (int)getbits(z, 7);
                if (i + rep > nlen + ndist) goto out;
                while (rep--) len[i++] = (u8)v;
            }
            if (!len[256]) goto out;
            if (build(lc, len, nlen) < 0 || build(dc, len + nlen, ndist) < 0) goto out;
            r = codes(z, lc, dc);
          out:
            free(lc); free(dc); free(ch); if (r) return -1;
        } else return -1;
    } while (!last);
    return 0;
}
/* gzip, zlib or raw deflate. 1: done; 0: not valid (message in why). The result is 0-terminated. */
int inflate_any(const u8 *in, size_t n, u8 **out, size_t *outn, size_t limit, char *why, int wn) {
    Z z; memset(&z, 0, sizeof z); z.in = in; z.n = n; z.limit = limit;
    if (n >= 18 && in[0] == 0x1f && in[1] == 0x8b) {                 /* gzip */
        int f = in[3]; z.pos = 10;
        if (in[2] != 8) { snprintf(why, wn, "unknown gzip method"); return 0; }
        if (f & 4) { if (z.pos + 2 > n) goto bad; z.pos += 2 + (in[z.pos] | in[z.pos + 1] << 8); }
        if (f & 8) { while (z.pos < n && in[z.pos]) z.pos++; z.pos++; }
        if (f & 16) { while (z.pos < n && in[z.pos]) z.pos++; z.pos++; }
        if (f & 2) z.pos += 2;
        if (z.pos >= n) goto bad;
    } else if (n >= 2 && (in[0] & 15) == 8 && ((in[0] << 8) | in[1]) % 31 == 0) { if (in[1] & 32) { snprintf(why, wn, "zlib with a dictionary"); return 0; } z.pos = 2; }
    if (inflate_raw(&z)) goto bad;
    if (!emit(&z, 0)) goto bad;
    *out = z.out; *outn = z.on - 1; return 1;
bad:
    free(z.out); snprintf(why, wn, z.err == 2 ? "the unpacked page is too large" : "the compressed page is damaged"); return 0;
}
#ifndef INFLATE_TEST
/* raw deflate of which the size is known, as in a zip file (zip.c). How many bytes came out, or -1. May run on another core */
i64 inflate_into(const u8 *in, size_t n, u8 *out, size_t size) {
    Z z; if (!size) return 0; memset(&z, 0, sizeof z); z.in = in; z.n = n; z.out = out; z.cap = z.limit = size; return inflate_raw(&z) ? -1 : (i64)z.on;
}
#endif
