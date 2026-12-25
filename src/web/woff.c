/* Fonts from the web: WOFF (zlib) and WOFF2 (Brotli, with the outlines taken apart) -> the TrueType file they were made of. */
#include "web.h"
typedef struct { const u8 *p, *e; int bad; } Rd;
static u32 r8(Rd *r) { if (r->p >= r->e) { r->bad = 1; return 0; } return *r->p++; } static u32 r16(Rd *r) { u32 a = r8(r); return a << 8 | r8(r); } static u32 r32(Rd *r) { u32 a = r16(r); return a << 16 | r16(r); }
static u32 r128(Rd *r) { u32 v = 0; int i; for (i = 0; i < 5; i++) { u32 b = r8(r); v = v << 7 | (b & 127); if (!(b & 128)) return v; } r->bad = 1; return 0; }
static u32 r255(Rd *r) { u32 c = r8(r); return c == 253 ? r16(r) : c == 255 ? r8(r) + 253 : c == 254 ? r8(r) + 506 : c; }
static void w16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; } static void w32(u8 *p, u32 v) { w16(p, v >> 16); w16(p + 2, v); }
typedef struct { char tag[5]; u32 len, tlen; int ver; const u8 *src; u8 *out; u32 olen; int own; } Tbl;
static const char tags_[] = "cmapheadhheahmtxmaxpnameOS/2postcvt fpgmglyflocaprepCFF VORGEBDTEBLCgasphdmxkernLTSHPCLTVDMXvheavmtxBASEGDEFGPOSGSUBEBSCJSTFMATHCBDTCBLCCOLRCPALSVG sbixacntavarbdatblocbslncvarfdscfeatfmtxfvargvarhstyjustlcarmortmorxopbdproptrakZapfSilfGlatGlocFeatSill";
static u8 *build(Tbl *t, int n, u32 flavor, int *on) {              /* the tables behind each other, with a directory */
    u32 at = 12 + 16 * n, sz = at; int i; u8 *o; for (i = 0; i < n; i++) sz += (t[i].olen + 3) & ~3u; if (sz > 60000000) return 0; o = calloc(sz + 4, 1); if (!o) return 0; w32(o, flavor); w16(o + 4, n);
    for (i = 0; i < n; i++) { u8 *d = o + 12 + 16 * i; memcpy(d, t[i].tag, 4); w32(d + 8, at); w32(d + 12, t[i].olen); memcpy(o + at, t[i].out, t[i].olen); at += (t[i].olen + 3) & ~3u; } *on = sz; return o;
}
static int sgn(int f, int v) { return f & 1 ? v : -v; }
static int outlines(Tbl *g, Tbl *l, Tbl *head) {
    Rd h = { g->src, g->src + g->tlen }, s[7]; u32 ng, i, sz[7], opt; const u8 *p, *bm; u8 *o, *loca; u32 cap, k = 0; int j; r16(&h); opt = r16(&h); ng = r16(&h); r16(&h); for (j = 0; j < 7; j++) sz[j] = r32(&h); if (h.bad) return 0; (void)opt; p = h.p; for (j = 0; j < 7; j++) { if (sz[j] > (u32)(g->src + g->tlen - p)) return 0; s[j].p = p; s[j].e = p += sz[j]; s[j].bad = 0; }     /* contours, points, flags, glyphs, composites, boxes, instructions */
    bm = s[5].p; s[5].p += ((ng + 31) >> 5) * 4; if (s[5].p > s[5].e) return 0; cap = g->len * 2 + 65536; o = malloc(cap); loca = malloc((ng + 1) * 4);
    for (i = 0; i < ng; i++) {
        int nc = (short)r16(&s[0]), box = bm[i >> 3] >> (7 - (i & 7)) & 1; u32 np = 0, c, start = k; w32(loca + i * 4, k); if (s[0].bad) goto bad; if (!nc) continue;
#define ROOM(x) do { if (k + (x) > cap) { u8 *t_ = realloc(o, cap = cap * 2 + (x)); if (!t_) goto bad; o = t_; } } while (0)
        ROOM(70000); w16(o + k, nc); if (box) for (j = 0; j < 8; j++) o[k + 2 + j] = r8(&s[5]); else memset(o + k + 2, 0, 8); k += 10;
        if (nc < 0) { int more = 1, ins = 0; while (more && !s[4].bad) { u32 f = r16(&s[4]); int n; w16(o + k, f); k += 2; n = 2 + (f & 1 ? 4 : 2) + (f & 8 ? 2 : f & 0x40 ? 4 : f & 0x80 ? 8 : 0); ROOM(100); while (n--) o[k++] = r8(&s[4]); more = f & 0x20; ins |= f & 0x100; } if (ins) { u32 n = r255(&s[3]); ROOM(n + 10); w16(o + k, n); k += 2; while (n--) o[k++] = r8(&s[6]); } }
        else {
            u32 fl, xs, ys, n; int x = 0, y = 0, x0 = 1 << 20, y0 = 1 << 20, x1 = -x0, y1 = -y0, px = 0, py = 0; for (c = 0; c < (u32)nc; c++) { np += r255(&s[1]); w16(o + k, np - 1); k += 2; ROOM(100); } if (np > 60000 || s[1].bad) goto bad; ROOM(np * 5 + 100); { const u8 *fp = s[2].p; Rd gs = s[3]; if (np > (u32)(s[2].e - fp)) goto bad;
              /* first the points, then how long the instructions are: that stands behind them */
              short *pt = malloc(np * 4 + 4); for (c = 0; c < np; c++) { int f = fp[c] & 127, dx, dy, a, b, d, q; if (f < 10) a = r8(&gs), dx = 0, dy = sgn(f, ((f & 14) << 7) + a); else if (f < 20) a = r8(&gs), dx = sgn(f, (((f - 10) & 14) << 7) + a), dy = 0; else if (f < 84) q = f - 20, a = r8(&gs), dx = sgn(f, 1 + (q & 0x30) + (a >> 4)), dy = sgn(f >> 1, 1 + ((q & 12) << 2) + (a & 15)); else if (f < 120) q = f - 84, a = r8(&gs), b = r8(&gs), dx = sgn(f, 1 + ((q / 12) << 8) + a), dy = sgn(f >> 1, 1 + (((q % 12) >> 2) << 8) + b); else if (f < 124) a = r8(&gs), b = r8(&gs), d = r8(&gs), dx = sgn(f, (a << 4) + (b >> 4)), dy = sgn(f >> 1, ((b & 15) << 8) + d); else a = r8(&gs), b = r8(&gs), d = r8(&gs), q = r8(&gs), dx = sgn(f, (a << 8) + b), dy = sgn(f >> 1, (d << 8) + q); pt[c * 2] = dx; pt[c * 2 + 1] = dy; x += dx; y += dy; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
              n = r255(&gs); s[3] = gs; if (gs.bad || n > (u32)(s[6].e - s[6].p)) { free(pt); goto bad; } w16(o + k, 0); k += 2; s[6].p += n; (void)px; (void)py; fl = k; xs = fl + np; ys = xs + np * 2; for (c = 0; c < np; c++) { o[fl + c] = fp[c] & 128 ? 0 : 1; w16(o + xs + c * 2, pt[c * 2]); w16(o + ys + c * 2, pt[c * 2 + 1]); } k = ys + np * 2; s[2].p += np; free(pt); }        /* the instructions are left out: nobody here runs them */
            if (!box && np) { w16(o + start + 2, x0); w16(o + start + 4, y0); w16(o + start + 6, x1); w16(o + start + 8, y1); } }
        while (k & 3) o[k++] = 0; }
    w32(loca + ng * 4, k); g->out = o; g->olen = k; g->own = 1; l->out = loca; l->olen = (ng + 1) * 4; l->own = 1; if (head->olen >= 54) w16(head->out + 50, 1); return 1;
bad: free(o); free(loca); return 0;
}
int unzip_(u8 *o, int cap, const u8 *in, int n);
/* 0: not a font. The result is malloc'ed (a plain TrueType file is copied) */
u8 *font_unpack(const u8 *d, int n, int *on) {
    Rd r = { d, d + n }; u32 sig, flavor; Tbl t[64]; int nt, i, j; u8 *o = 0, *all = 0; memset(t, 0, sizeof t); if (n < 48) return 0; sig = r32(&r);
    if (sig == 0x00010000 || sig == 0x4F54544F || sig == 0x74727565) { o = malloc(n + 4); memcpy(o, d, n); *on = n; return o; }
    if (sig == 0x774F4646) { flavor = r32(&r); r32(&r); nt = r16(&r); if (nt > 60) return 0; r.p = d + 44; for (i = j = 0; i < nt; i++) { u32 off, cl, ol; Tbl *q = &t[j]; memcpy(q->tag, r.p, 4); r32(&r); off = r32(&r); cl = r32(&r); ol = r32(&r); r32(&r); if (r.bad || off > (u32)n || cl > (u32)n - off || ol > 30000000) goto out; q->out = malloc(ol + 4); q->olen = ol; q->own = 1; j++; if (cl == ol) memcpy(q->out, d + off, ol); else if (unzip_(q->out, ol, d + off, cl) != (int)ol) goto out; } nt = j; o = build(t, nt, flavor, on); goto out; }
    if (sig == 0x774F4632) {
        u32 comp, tot = 0; int an; Tbl *g = 0, *l = 0, *h = 0, *hh = 0, *hm = 0, *mp = 0; const u8 *p; flavor = r32(&r); r32(&r); nt = r16(&r); r16(&r); r32(&r); comp = r32(&r); r.p = d + 48; if (nt > 60 || flavor == 0x74746366) return 0;
        for (i = 0; i < nt; i++) { u32 f = r8(&r); Tbl *q = &t[i]; if ((f & 63) == 63) { for (j = 0; j < 4; j++) q->tag[j] = r8(&r); } else memcpy(q->tag, tags_ + (f & 63) * 4, 4); q->ver = f >> 6; q->len = q->tlen = r128(&r); { int gl = !memcmp(q->tag, "glyf", 4) || !memcmp(q->tag, "loca", 4); if (gl ? q->ver != 3 : q->ver != 0) q->tlen = r128(&r), q->ver = 9; else q->ver = 0; } if (q->len > 40000000 || q->tlen > 40000000) return 0; tot += q->tlen; }
        if (r.bad || comp > (u32)(r.e - r.p) || tot > 60000000) return 0; all = brotli(r.p, comp, &an, tot + 16); if (!all || (u32)an < tot) goto out; p = all; for (i = 0; i < nt; i++) { Tbl *q = &t[i]; q->src = p; p += q->tlen; q->out = (u8 *)q->src; q->olen = q->tlen; if (!memcmp(q->tag, "glyf", 4)) g = q; else if (!memcmp(q->tag, "loca", 4)) l = q; else if (!memcmp(q->tag, "head", 4)) h = q; else if (!memcmp(q->tag, "hhea", 4)) hh = q; else if (!memcmp(q->tag, "hmtx", 4)) hm = q; else if (!memcmp(q->tag, "maxp", 4)) mp = q; }
        if (g && g->ver == 9) { if (!l || !h || !outlines(g, l, h)) goto out; }
        if (hm && hm->ver == 9 && hh && mp && hh->olen >= 36 && mp->olen >= 6) { u32 nh = hh->out[34] << 8 | hh->out[35], ng = mp->out[4] << 8 | mp->out[5]; if (ng < nh || 1 + nh * 2 > hm->tlen) goto out; hm->olen = nh * 4 + (ng - nh) * 2; hm->out = calloc(hm->olen + 4, 1); hm->own = 1; for (i = 0; i < (int)nh; i++) memcpy(hm->out + i * 4, hm->src + 1 + i * 2, 2); }      /* the left bearings are not used */
        o = build(t, nt, flavor, on); }
out: for (i = 0; i < 64; i++) if (t[i].own) free(t[i].out); free(all); return o;
}
