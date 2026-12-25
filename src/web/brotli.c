/* Brotli (RFC 7932): what web servers and WOFF2 fonts pack their data with. The word list of 122784 bytes, and after it the two
 * tables for contexts, come from a file (fonts/brotli.dict, out of Google's brotli, MIT licence). */
#include "web.h"
static const u8 *dict; void brotli_dictionary(const u8 *d) { dict = d; } int brotli_ready(void) { return dict != 0; }
typedef struct { const u8 *p, *e; u64 v; int n, over; } Bits;
static void need(Bits *b, int k) { while (b->n < k) { if (b->p < b->e) b->v |= (u64)*b->p++ << b->n; else if (++b->over > 16) { b->n += 8; continue; } b->n += 8; } }
static u32 bits(Bits *b, int k) { u32 r; if (!k) return 0; need(b, k); r = (u32)(b->v & (((u64)1 << k) - 1)); b->v >>= k; b->n -= k; return r; }
#define FAST 9
typedef struct { u16 fast[1 << FAST], count[16], *sym; } Huff;   /* fast: length << 12 | symbol does not fit 12 bits only for long alphabets: those go the slow way */
static u16 rev_[1 << FAST]; 
static void huff_make(Huff *h, const u8 *len, int n) {
    int i, l, k = 0, code = 0, off[17]; memset(h->count, 0, sizeof h->count); memset(h->fast, 0, sizeof h->fast); for (i = 0; i < n; i++) h->count[len[i]]++; h->count[0] = 0; off[1] = 0; for (l = 1; l < 16; l++) off[l + 1] = off[l] + h->count[l]; h->sym = malloc((off[16] + 1) * 2); for (i = 0; i < n; i++) if (len[i]) h->sym[off[len[i]]++] = i;
    if (!rev_[1]) for (i = 0; i < 1 << FAST; i++) { int r = 0, j; for (j = 0; j < FAST; j++) r |= (i >> j & 1) << (FAST - 1 - j); rev_[i] = r; }
    for (l = 1; l <= FAST; l++) { for (i = 0; i < h->count[l]; i++, k++, code++) if (h->sym[k] < 4096) { int s = rev_[code << (FAST - l)]; for (; s < 1 << FAST; s += 1 << l) h->fast[s] = l << 12 | h->sym[k]; } code <<= 1; }
}
static void huff_one(Huff *h, int s) { memset(h, 0, sizeof *h); h->sym = malloc(4); h->sym[0] = s; h->count[0] = 1; }       /* a single symbol takes no bits */
static int get(Bits *b, Huff *h) { int code = 0, first = 0, idx = 0, l, f; if (h->count[0]) return h->sym[0]; need(b, 15); f = h->fast[b->v & ((1 << FAST) - 1)]; if (f) { l = f >> 12; b->v >>= l; b->n -= l; return f & 4095; } for (l = 1; l < 16; l++) { code |= (int)(b->v >> (l - 1) & 1); f = h->count[l]; if (code - f < first) { b->v >>= l; b->n -= l; return h->sym[idx + code - first]; } idx += f; first = (first + f) << 1; code <<= 1; } b->over = 100; return 0; }
static int huff_read(Bits *b, Huff *h, int alpha) {
    int skip = bits(b, 2), i, n; u8 *len;
    if (skip == 1) { int s[4], w = 0, t, j; for (t = alpha - 1; t; t >>= 1) w++; n = bits(b, 2) + 1; for (i = 0; i < n; i++) { s[i] = bits(b, w); if (s[i] >= alpha) return 0; } if (n == 1) { huff_one(h, s[0]); return 1; } len = calloc(alpha, 1);
        if (n == 2) len[s[0]] = len[s[1]] = 1; else if (n == 3) len[s[0]] = 1, len[s[1]] = len[s[2]] = 2; else if (bits(b, 1)) len[s[0]] = 1, len[s[1]] = 2, len[s[2]] = len[s[3]] = 3; else for (j = 0; j < 4; j++) len[s[j]] = 2; huff_make(h, len, alpha); free(len); return 1; }
    { static const u8 ord[18] = { 1,2,3,4,0,5,17,6,16,7,8,9,10,11,12,13,14,15 }, pl[16] = { 2,2,2,3,2,2,2,4,2,2,2,3,2,2,2,4 }, pv[16] = { 0,4,3,2,0,4,3,1,0,4,3,2,0,4,3,5 }; u8 cl[18]; int space = 32, num = 0, last = 0, prev = 8, rep = 0, repl = -1, sp = 32768; Huff c; memset(cl, 0, 18);
      for (i = skip; i < 18 && space > 0; i++) { int v; need(b, 4); v = b->v & 15; cl[ord[i]] = pv[v]; b->v >>= pl[v]; b->n -= pl[v]; if (pv[v]) space -= 32 >> pv[v], num++, last = ord[i]; } if (!num || (num > 1 && space != 0)) return 0; if (num == 1) huff_one(&c, last); else huff_make(&c, cl, 18); len = calloc(alpha, 1);
      for (i = 0; i < alpha && sp > 0; ) { int s = get(b, &c); if (b->over > 90) break; if (s < 16) { rep = 0; repl = -1; len[i++] = s; if (s) prev = s, sp -= 32768 >> s; } else { int ex = s - 14, l = s == 16 ? prev : 0, o, d; if (repl != l) rep = 0, repl = l; o = rep; if (rep) rep = (rep - 2) << ex; rep += 3 + bits(b, ex); d = rep - o; if (i + d > alpha) { free(len); free(c.sym); return 0; } while (d--) { len[i++] = l; if (l) sp -= 32768 >> l; } } }
      free(c.sym); if (sp != 0) { free(len); return 0; } for (n = i = 0; i < alpha; i++) n += len[i] != 0; huff_make(h, len, alpha); free(len); return n > 0; }
}
static int varn(Bits *b) { int n; if (!bits(b, 1)) return 1; n = bits(b, 3); return 1 + (1 << n) + bits(b, n); }
static const u16 cb_[26] = { 1,5,9,13,17,25,33,41,49,65,81,97,113,145,177,209,241,305,369,497,753,1265,2289,4337,8433,16625 }; static const u8 cx_[26] = { 2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,6,6,7,8,9,10,11,12,13,24 };
static int blen(Bits *b, Huff *h) { int s = get(b, h); return s < 26 ? cb_[s] + bits(b, cx_[s]) : 1; }
static u8 *ctx_map(Bits *b, int n, int trees) { u8 *m = calloc(n + 1, 1); int rl, i; Huff h; if (trees < 2) return m; rl = bits(b, 1) ? bits(b, 4) + 1 : 0; if (!huff_read(b, &h, trees + rl)) { free(m); return 0; } for (i = 0; i < n && b->over < 90; ) { int s = get(b, &h); if (!s) i++; else if (s <= rl) { i += (1 << s) + bits(b, s); } else m[i++] = s - rl; } free(h.sym); if (bits(b, 1)) { u8 t[256]; for (i = 0; i < 256; i++) t[i] = i; for (i = 0; i < n; i++) { u8 k = m[i], v = t[k]; m[i] = v; for (; k; k--) t[k] = t[k - 1]; t[0] = v; } } return m; }
/* the words, and what can be done to them */
static const char ps_[] = "\1 \2, \10 of the \4 of \2s \1.\5 and \4 in \1\"\4 to \2\">\1\n\2. \1]\5 for \3 a \6 that \1'\6 with \6 from \4 by \1(\6. The \4 on \4 as \4 is \4ing \2\n\t\1:\3ed \2=\"\4 at \3ly \1,\2='\5.com/\7. This \5 not \3er \3al \4ful \4ive \5less \4est \4ize \2\302\240\4ous \5 the \2e ";
static const u8 map_[50] = { 0,2,5,14,19,22,24,30,35,37,42,45,47,50,52,58,62,69,71,78,85,90,92,99,104,109,114,119,122,124,128,131,136,140,142,145,151,159,165,169,173,178,183,189,194,199,202,207,213,216 };
static const u8 tr_[121 * 3] = { 49,0,49,49,0,0,0,0,0,49,12,49,49,10,0,49,0,47,0,0,49,4,0,0,49,0,3,49,10,49,49,0,6,49,13,49,49,1,49,1,0,0,49,0,1,0,10,0,49,0,7,49,0,9,48,0,0,49,0,8,49,0,5,49,0,10,49,0,11,49,3,49,49,0,13,49,0,14,49,14,49,49,2,49,49,0,15,49,0,16,0,10,49,49,0,12,5,0,49,0,0,1,49,15,49,49,0,18,49,0,17,49,0,19,49,0,20,49,16,49,49,17,49,47,0,49,49,4,49,49,0,22,49,11,49,49,0,23,49,0,24,49,0,25,49,7,49,49,1,26,49,0,27,49,0,28,0,0,12,49,0,29,49,20,49,49,18,49,49,6,49,49,0,21,49,10,1,49,8,49,49,0,31,49,0,32,47,0,3,49,5,49,49,9,49,0,10,1,49,10,8,5,0,21,49,11,0,49,10,10,49,0,30,0,0,5,35,0,49,47,0,2,49,10,17,49,0,36,49,0,33,5,0,0,49,10,21,49,10,5,49,0,37,0,0,30,49,0,38,0,11,0,49,0,39,0,11,49,49,0,34,49,11,8,49,10,12,0,0,21,49,0,40,0,10,12,49,0,41,49,0,42,49,11,17,49,0,43,0,10,5,49,11,10,0,0,34,49,10,33,49,0,44,49,11,5,45,0,49,0,0,33,49,10,30,49,11,30,49,0,46,49,11,1,49,10,34,0,10,33,0,11,30,0,11,1,49,11,33,49,11,21,49,11,12,0,11,5,49,11,34,0,11,12,0,10,30,0,11,34,0,10,34 };
static int upc(u8 *p) { if (*p < 0xC0) { if (*p >= 'a' && *p <= 'z') *p ^= 32; return 1; } if (*p < 0xE0) { p[1] ^= 32; return 2; } p[2] ^= 5; return 3; }
static int word(u8 *o, const u8 *w, int len, int t) { const u8 *q = tr_ + t * 3; const char *a = ps_ + map_[q[0]]; int k = 0, n = *a++, ty = q[1], i; while (n--) o[k++] = *a++; if (ty >= 12 && ty <= 20) { i = ty - 11; w += i; len -= i; } else if (ty && ty < 10) len -= ty; { int s = k; for (i = 0; i < len; i++) o[k++] = w[i]; if (ty == 10 && len > 0) upc(o + s); else if (ty == 11) while (len > 0) { i = upc(o + s); s += i; len -= i; } } a = ps_ + map_[q[2]]; n = *a++; while (n--) o[k++] = *a++; return k; }
/* the whole of it at once; *on: its size (its final size is not known before). 0 when it is broken */
u8 *brotli(const u8 *in, int n, int *on, int max) {
    static const u8 sb[25] = { 0,0,0,0,10,10,11,11,10,10,10,10,10,9,9,8,7,7,8,7,7,6,6,5,5 }, cell[11][2] = { {0,0},{0,1},{0,0},{0,1},{1,0},{1,1},{0,2},{2,0},{1,2},{2,1},{2,2} }; static const u16 ib[24] = { 0,1,2,3,4,5,6,8,10,14,18,26,34,50,66,98,130,194,322,578,1090,2114,6210,22594 }, cpb[24] = { 2,3,4,5,6,7,8,9,10,12,14,18,22,30,38,54,70,102,134,198,326,582,1094,2118 }; static const u8 ix[24] = { 0,0,0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,7,8,9,10,12,14,24 }, cpx[24] = { 0,0,0,0,0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,7,8,9,10,24 };
    Bits b = { in, in + n }; u8 *o; int cap = n * 5 + 70000, k = 0, ring[4] = { 16, 15, 11, 4 }, win, last = 0, off[25], i, j; if (!dict) return 0; if (cap > max) cap = max; o = malloc(cap + 1); for (i = j = 0; i < 25; i++) off[i] = j, j += sb[i] ? i << sb[i] : 0;
#define ROOM(x) do { if (k + (x) > cap) { u8 *t_; i64 c_ = (i64)cap * 2 + (x); if (k + (i64)(x) > max) goto bad; if (c_ > max) c_ = max; t_ = realloc(o, c_ + 1); if (!t_) goto bad; o = t_; cap = (int)c_; } } while (0)
    if (!bits(&b, 1)) win = 16; else if ((i = bits(&b, 3))) win = 17 + i; else { i = bits(&b, 3); win = i ? 8 + i : 17; if (i == 1) goto bad; } win = (1 << win) - 16;
    while (!last) {
        int nib, mlen, nt[3], bt[3] = { 0, 0, 0 }, pb[3] = { 1, 1, 1 }, bc[3], np, nd, tl, td, bad = 1; Huff ht[3], hc[3], *hl = 0, *hi = 0, *hd = 0; u8 *mode = 0, *ml = 0, *md = 0; if (b.over > 8) goto bad;
        last = bits(&b, 1); if (last && bits(&b, 1)) break; nib = bits(&b, 2); if (nib == 3) { int sk; if (bits(&b, 1)) goto bad; i = bits(&b, 2); sk = i ? (int)bits(&b, 8 * i) + 1 : 0; bits(&b, b.n & 7); while (sk--) bits(&b, 8); continue; } mlen = bits(&b, 16); if (nib) mlen |= bits(&b, 4 * nib) << 16; mlen++;
        ROOM(mlen); if (!last && bits(&b, 1)) { bits(&b, b.n & 7); while (mlen && b.n) o[k++] = bits(&b, 8), mlen--; if (mlen > b.e - b.p) goto bad; memcpy(o + k, b.p, mlen); k += mlen; b.p += mlen; continue; }
        memset(ht, 0, sizeof ht); memset(hc, 0, sizeof hc); for (i = 0; i < 3; i++) { nt[i] = varn(&b); bc[i] = 1 << 28; if (nt[i] > 1) { if (!huff_read(&b, &ht[i], nt[i] + 2) || !huff_read(&b, &hc[i], 26)) goto end; bc[i] = blen(&b, &hc[i]); } }
        np = bits(&b, 2); nd = bits(&b, 4) << np; mode = malloc(nt[0]); for (i = 0; i < nt[0]; i++) mode[i] = bits(&b, 2); tl = varn(&b); if (!(ml = ctx_map(&b, 64 * nt[0], tl))) goto end; td = varn(&b); if (!(md = ctx_map(&b, 4 * nt[2], td))) goto end;
        hl = calloc(tl, sizeof *hl); hi = calloc(nt[1], sizeof *hi); hd = calloc(td, sizeof *hd); for (i = 0; i < tl; i++) if (!huff_read(&b, &hl[i], 256)) goto end; for (i = 0; i < nt[1]; i++) if (!huff_read(&b, &hi[i], 704)) goto end; for (i = 0; i < td; i++) if (!huff_read(&b, &hd[i], 16 + nd + (48 << np))) goto end;
#define SWITCH(x) do { int s_ = get(&b, &ht[x]), t_ = s_ == 0 ? pb[x] : s_ == 1 ? (bt[x] + 1) % nt[x] : s_ - 2; pb[x] = bt[x]; bt[x] = t_ < nt[x] ? t_ : 0; bc[x] = blen(&b, &hc[x]); } while (0)
        { int stop = k + mlen; while (k < stop) {
            int c, ins, cp, dc, dist, z = 0; const u8 *ce; if (b.over > 8) goto end; if (!bc[1]) SWITCH(1); bc[1]--; c = get(&b, &hi[bt[1]]); ce = cell[c >> 6]; ins = ce[0] * 8 + (c >> 3 & 7); cp = ce[1] * 8 + (c & 7); ins = ib[ins] + bits(&b, ix[ins]); cp = cpb[cp] + bits(&b, cpx[cp]); if (ins > stop - k) goto end;
            while (ins--) { int p1 = k ? o[k - 1] : 0, p2 = k > 1 ? o[k - 2] : 0, cx, m; if (!bc[0]) SWITCH(0); bc[0]--; m = mode[bt[0]]; cx = m == 0 ? p1 & 63 : m == 1 ? p1 >> 2 : m == 2 ? dict[122784 + p1] | dict[122784 + 256 + p2] : dict[122784 + 512 + p1] | dict[122784 + 768 + p2]; o[k++] = get(&b, &hl[ml[bt[0] * 64 + cx]]); }
            if (k >= stop) break;
            if (c < 128) dc = 0; else { if (!bc[2]) SWITCH(2); bc[2]--; dc = get(&b, &hd[md[bt[2] * 4 + (cp > 4 ? 3 : cp - 2)]]); }
            if (dc < 16) { static const u8 ri[16] = { 0,1,2,3,0,0,0,0,0,0,1,1,1,1,1,1 }; static const signed char rd[16] = { 0,0,0,0,-1,1,-2,2,-3,3,-1,1,-2,2,-3,3 }; dist = ring[3 - ri[dc]]; dist += rd[dc]; z = dc == 0; if (dist <= 0) goto end; } else if (dc < 16 + nd) dist = dc - 15; else { int q = dc - nd - 16, h_ = q >> np, nb = 1 + (h_ >> 1), of = ((2 + (h_ & 1)) << nb) - 4; dist = ((of + (int)bits(&b, nb)) << np) + (q & ((1 << np) - 1)) + nd + 1; }
            { int mx = k < win ? k : win; if (dist > mx) { int id = dist - mx - 1, w, t; u8 tmp[80]; if (cp < 4 || cp > 24) goto end; w = id & ((1 << sb[cp]) - 1); t = id >> sb[cp]; if (t > 120) goto end; w = word(tmp, dict + off[cp] + w * cp, cp, t); if (w > stop - k) goto end; memcpy(o + k, tmp, w); k += w; }
              else { u8 *d = o + k, *s = d - dist; if (cp > stop - k) goto end; k += cp; if (dist >= cp) memcpy(d, s, cp); else while (cp--) *d++ = *s++; if (!z) ring[0] = ring[1], ring[1] = ring[2], ring[2] = ring[3], ring[3] = dist; } } } }
        bad = 0;
    end: for (i = 0; i < 3; i++) free(ht[i].sym), free(hc[i].sym); if (hl) for (i = 0; i < tl; i++) free(hl[i].sym); if (hi) for (i = 0; i < nt[1]; i++) free(hi[i].sym); if (hd) for (i = 0; i < td; i++) free(hd[i].sym); free(hl); free(hi); free(hd); free(mode); free(ml); free(md); if (bad) goto bad;
    }
    if (b.over > 8) goto bad; *on = k; o[k] = 0; return o;
bad: free(o); return 0;
}
