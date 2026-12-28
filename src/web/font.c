/* Letters: outlines from TrueType files (stb_truetype), smoothed, a quarter of a pixel exact, kept once drawn. */
#include "web.h"
#define STBTT_assert(x) ((void)0)
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "lib/stb_truetype.h"

typedef struct Face { stbtt_fontinfo f; int bold, slant; int ok, asc, desc, gap, upm, xh, up, ut; short adv[0x250]; u16 gi[0x250]; } Face;      /* the first letters are looked up beforehand */
static Face face[4][2][2];
static int set_up(Face *f, const u8 *d, int n) {
    int i, l, x0, y0, x1, y1; if (!d || n < 1000 || !stbtt_InitFont(&f->f, d, 0)) return 0;
    stbtt_GetFontVMetrics(&f->f, &f->asc, &f->desc, &f->gap); f->upm = ttUSHORT((u8 *)d + f->f.head + 18); for (i = 32; i < 0x250; i++) { f->gi[i] = stbtt_FindGlyphIndex(&f->f, i); stbtt_GetGlyphHMetrics(&f->f, f->gi[i], &l, &x0); f->adv[i] = l; }
    if (stbtt_GetCodepointBox(&f->f, 'x', &x0, &y0, &x1, &y1)) f->xh = y1; f->ok = 1; return 1;
}
int font_load(int fam, int bold, int it, const u8 *d, int n) { return set_up(&face[fam][bold][it], d, n); }
static Face *plain(const Style *s) { int b = s->weight >= 600; Face *f = &face[s->family][b][s->italic]; if (f->ok) return f; f = &face[s->family][b][0]; if (f->ok) return f; f = &face[s->family][0][0]; return f->ok ? f : &face[0][0][0]; }
int utf8_get(const char *s, int n, int *c) {
    const u8 *p = (const u8 *)s; int a = *p, k, i; if (a < 0x80) { *c = a; return 1; } k = a >= 0xF0 ? 3 : a >= 0xE0 ? 2 : a >= 0xC0 ? 1 : 0; if (!k || k >= n) { *c = 0xFFFD; return 1; }
    a &= 0x3F >> k; for (i = 1; i <= k; i++) { if ((p[i] & 0xC0) != 0x80) { *c = 0xFFFD; return i; } a = a << 6 | (p[i] & 63); } *c = a; return k + 1;
}
static int silent(int c) { return c == 0xAD || c == 0x200B || c == 0x200C || c == 0x200D || c == 0x2060 || c == 0xFEFF || (c >= 0x200E && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0xFE00 && c <= 0xFE0F) || c < 32; }
/* ---- letters that the page brings along (@font-face) ---- */
static int covers(FontFace *q, int c) { int i; if (!q->nr) return 1; for (i = 0; i < q->nr; i++) if (c >= q->r[i].a && c <= q->r[i].b) return 1; return 0; }
static int away(FontFace *q, const Style *s) { int w = s->weight, d = w < q->w0 ? q->w0 - w : w > q->w1 ? w - q->w1 : 0; if (d && ((w >= 600) != (q->w0 >= 600))) d += 1000; return d + (q->italic != s->italic ? 5000 : 0); }
/* the best one for a letter that has arrived; the best one there is gets wanted */
static Face *web_face(const Style *s, int c, int *g) {
    FontFace *q, *best = 0; Face *f = 0; int d, bd = 1 << 30, hd = 1 << 30; for (q = s->face; q; q = q->next) { if (q->name != s->face->name || q->state == 3 || !covers(q, c)) continue; d = away(q, s); if (d < bd) bd = d, best = q; if (q->state == 2 && d < hd) { Face *t = q->face; int k = c < 0x250 && c >= 32 ? t->gi[c] : stbtt_FindGlyphIndex(&t->f, c); if (k) hd = d, f = t, *g = k; } }
    if (best && !best->state) best->state = 4; return f;
}
static struct { int c, g, w; FontFace *ff; Face *f, *got; } rare[4096];
int font_arrived(FontFace *q, const u8 *d, int n) { int k = 0; Face *f; q->state = 3; q->data = font_unpack(d, n, &k); if (!q->data) return 0; f = calloc(1, sizeof *f); if (!set_up(f, q->data, k)) { free(f); free(q->data); q->data = 0; return 0; } f->bold = q->w1 < 600; f->slant = !q->italic; if (q->w1 > q->w0) f->bold = 1; q->face = f; q->state = 2; memset(rare, 0, sizeof rare); return 1; }
static void gl_flush(void);
void font_forget(FontFace *f) { if (f->face) { gl_flush(); memset(rare, 0, sizeof rare); free(f->face); free(f->data); f->face = 0; f->data = 0; } }
/* the face that has a letter, and its number there. Rare ones come from the symbol font */
static Face *glyph_of(Face *f, const Style *st, int c, int *g) {
    u32 h; Face *s; int w = st->weight * 2 + st->italic; h = ((u32)c * 31 + (u32)(uintptr_t)f / 64 + (u32)(uintptr_t)st->face / 8 + w) % 4096; if (rare[h].c == c && rare[h].f == f && rare[h].ff == st->face && rare[h].w == w) { *g = rare[h].g; return rare[h].got; }
    s = f; *g = 0; if (st->face) { Face *x = web_face(st, c == 0xA0 ? 32 : c, g); if (x) s = x; } if (!*g) { s = f; *g = !f->ok ? 0 : c == 0xA0 ? f->gi[32] : stbtt_FindGlyphIndex(&f->f, c); } if (!*g && face[F_SYMBOLS][0][0].ok) { int k = stbtt_FindGlyphIndex(&face[F_SYMBOLS][0][0].f, c); if (k) *g = k, s = &face[F_SYMBOLS][0][0]; }
    if (!*g && c >= 0xE000 && c <= 0xF8FF) s = 0;                    /* a private sign of a font that is not here: nothing, not a box */
    rare[h].c = c; rare[h].f = f; rare[h].ff = st->face; rare[h].w = w; rare[h].g = *g; rare[h].got = s; return s;
}
static Face *pick(const Style *s) { Face *f = 0, *p; int g; if (!s->face) return plain(s); p = plain(s); f = glyph_of(p, s, 'a', &g); if (f && f != &face[F_SYMBOLS][0][0]) return f; return p; }      /* the one that most of the text is in */
void font_metrics(const Style *s, float *a, float *d, float *xh) { Face *f = pick(s); float k = f->ok ? s->fsize / f->upm : 0; *a = f->ok ? f->asc * k : s->fsize * .8f; *d = f->ok ? -f->desc * k : s->fsize * .2f; if (xh) *xh = f->ok && f->xh ? f->xh * k : s->fsize * .5f; }
static float advance(Face *f, int c, const Style *s, Face **ff, int *gg) {
    int g, a, l; Face *q; if (c < 0x250 && c >= 32 && f->ok && f->gi[c]) { *ff = f; *gg = f->gi[c]; return f->adv[c] * s->fsize / f->upm + s->lspace + (c == ' ' || c == 0xA0 ? s->wspace : 0); }
    if (silent(c)) { *gg = 0; *ff = 0; return 0; } q = glyph_of(s->face ? plain(s) : f, s, c, &g); *ff = q; *gg = g; if (!q) return s->fsize * .6f; if (!q->ok) return s->fsize * .5f; stbtt_GetGlyphHMetrics(&q->f, g, &a, &l); return a * s->fsize / q->upm + s->lspace + (c == ' ' || c == 0xA0 ? s->wspace : 0);
}
float text_width(const Style *s, const char *t, int n) {
    Face *f = pick(s), *q; int i = 0, c, g; float w = 0; if (f->ok) { float k = s->fsize / f->upm; int sum = 0, cnt = 0, sp = 0; for (; i < n && (u8)t[i] < 0x80 && (u8)t[i] >= 32 && f->gi[(u8)t[i]]; i++) sum += f->adv[(u8)t[i]], cnt++, sp += t[i] == ' '; w = sum * k + cnt * s->lspace + sp * s->wspace; }
    while (i < n) { i += utf8_get(t + i, n - i, &c); if (c == '\t') { w += s->fsize * 4; continue; } w += advance(f, c, s, &q, &g); } return w;
}
int text_fit(const Style *s, const char *t, int n, float w) { Face *f = pick(s), *q; int i = 0, c, g, k; float x = 0; while (i < n) { k = utf8_get(t + i, n - i, &c); x += advance(f, c, s, &q, &g); if (x > w) break; i += k; } return i; }

/* ---- drawn letters ---- */
typedef struct Gl { struct Gl *next; Face *f; int g, size, sub, fx, x, y, w, h; u8 *px; } Gl;
static Gl *gt[4096]; static size_t gbytes; static u8 soft[256];
static void gl_flush(void) { int i; Gl *g, *n; for (i = 0; i < 4096; i++) { for (g = gt[i]; g; g = n) { n = g->next; free(g->px); free(g); } gt[i] = 0; } gbytes = 0; }
/* fx: 1 bolder than the font is, 2 leaning */
static void gl_fx(Gl *q, float size, int fx) {
    int add = fx & 1 ? (int)ceilf(size / 30) : 0, lean = fx & 2 ? (int)(q->h * .2f) + 1 : 0, w = q->w + add + lean, r, i; float bold = size / 30; u8 *n = calloc(w + 1, q->h); if (!n) return;
    for (r = 0; r < q->h; r++) { u8 *s = q->px + r * q->w, *d = n + r * w; float sh = lean ? -(q->y + r) * .2f : 0; int k; if (sh < 0) sh = 0; k = (int)sh; { float t = sh - k; for (i = 0; i < q->w; i++) if (s[i]) { int a = i + k, v = s[i]; if (a < w) { v = d[a] + (int)(s[i] * (1 - t)); d[a] = v > 255 ? 255 : v; } if (a + 1 < w) { v = d[a + 1] + (int)(s[i] * t); d[a + 1] = v > 255 ? 255 : v; } } } if (add) for (i = w - 1; i > 0; i--) { int v = d[i], k2; float left = bold; for (k2 = 1; k2 <= add && i - k2 >= 0; k2++, left -= 1) { int u = (int)(d[i - k2] * (left < 1 ? left : 1)); if (u > v) v = u; } d[i] = v; } }
    free(q->px); q->px = n; q->w = w;
}
static Gl *gl_get(Face *f, int g, float size, int sub, int fx) {
    int sz = (int)(size * 16 + .5f); u32 h = ((u32)g * 7919 + sz * 131 + sub * 17 + fx * 5 + (u32)((uintptr_t)f >> 6)) % 4096; Gl *q; float k; for (q = gt[h]; q; q = q->next) if (q->g == g && q->size == sz && q->sub == sub && q->f == f && q->fx == fx) return q;
    if (gbytes > 24000000) gl_flush(); q = calloc(1, sizeof *q); q->f = f; q->g = g; q->size = sz; q->sub = sub; q->fx = fx; k = size / f->upm; { int x0, y0, x1, y1; stbtt_GetGlyphBitmapBoxSubpixel(&f->f, g, k, k, sub / 4.f, 0, &x0, &y0, &x1, &y1); q->x = x0; q->y = y0; q->w = x1 - x0; q->h = y1 - y0;
        if (q->w > 0 && q->h > 0 && q->w < 2000 && q->h < 2000) { q->px = calloc(q->w, q->h); stbtt_MakeGlyphBitmapSubpixel(&f->f, q->px, q->w, q->h, q->w, k, k, sub / 4.f, 0, g); if (fx) gl_fx(q, size, fx); gbytes += q->w * q->h; } else q->w = q->h = 0; } gbytes += sizeof *q;
    q->next = gt[h]; gt[h] = q; return q;
}
void text_draw(Canvas *cv, const Style *s, float x, float base, const char *t, int n, u32 col) {
    extern float g_zoom; Face *f = pick(s), *q; int i = 0, c, g; float z = g_zoom, size = s->fsize * z, X = x * z - cv->ox; int B = (int)floorf(base * z - cv->oy + .5f), al = col >> 24; u32 cr = col >> 16 & 255, cg = col >> 8 & 255, cb = col & 255;
    if (!al || size < 1 || size > 1500) return; if (!soft[255]) for (i = 0; i < 256; i++) soft[i] = (u8)(255 * pow(i / 255., .82) + .5); i = 0;      /* a little heavier than the pure area: letters look thin otherwise */
    if (B + size * 1.5f < cv->y0 || B - size * 1.5f > cv->y1) return;
    while (i < n) {
        float a; i += utf8_get(t + i, n - i, &c); if (c == '\t') { X += size * 4; continue; } a = advance(f, c, s, &q, &g) * z; if (!q || !q->ok || c == ' ' || c == 0xA0) { X += a; continue; }
        if (X > cv->x1) break; if (X + a + size > cv->x0) {
            float fx = floorf(X * 4 + .5f) / 4; int ix = (int)floorf(fx), sub = (int)((fx - ix) * 4) & 3, r, k, x0, x1, y0, y1; Gl *G = gl_get(q, g, size, sub, (q->bold && s->weight >= 600 ? 1 : 0) | (q->slant && s->italic ? 2 : 0)); x0 = ix + G->x; y0 = B + G->y; x1 = x0 + G->w; y1 = y0 + G->h;
            for (r = y0 < cv->y0 ? cv->y0 : y0; r < y1 && r < cv->y1; r++) { u8 *m = G->px + (r - y0) * G->w; u32 *d = cv->px + r * cv->stride; int e = x1 < cv->x1 ? x1 : cv->x1; for (k = x0 < cv->x0 ? cv->x0 : x0; k < e; k++) { u32 v = m[k - x0]; if (!v) continue; v = soft[v] * al / 255; if (v == 255) d[k] = 0xff000000 | (col & 0xffffff); else { u32 o = d[k], or_ = o >> 16 & 255, og = o >> 8 & 255, ob = o & 255; d[k] = 0xff000000 | (or_ + ((int)(cr - or_) * (int)v + 127) / 255) << 16 | (og + ((int)(cg - og) * (int)v + 127) / 255) << 8 | (ob + ((int)(cb - ob) * (int)v + 127) / 255); } } } }
        X += a;
    }
}

/* ---- the letters of the terminal (kernel/letters.c): one font whose letters are all equally wide ---- */
static Face mono_; static float mono_wide, mono_cap, mono_low;
int mono_load(const u8 *d, int n) {
    Face f; int a, l, x0, y0, x1, y1; memset(&f, 0, sizeof f); if (!set_up(&f, d, n)) return 0; stbtt_GetCodepointHMetrics(&f.f, 'M', &a, &l); if (a <= 0 || !stbtt_GetCodepointBox(&f.f, 'H', &x0, &y0, &x1, &y1)) return 0;
    mono_ = f; mono_wide = a; mono_cap = y1; mono_low = stbtt_GetCodepointBox(&f.f, 'g', &x0, &y0, &x1, &y1) ? -y0 : y1 / 4; return 1;
}
/* one of them into a cell of w x h pixels, 0 to 255 for each. The small letters are a whole number of pixels high, so their edges are sharp */
int mono_draw(int c, int w, int h, u8 *o) {
    int g = mono_.ok ? stbtt_FindGlyphIndex(&mono_.f, c) : 0, x0, y0, x1, y1, x, y, gw, gh, base; float kx, ky, r; u8 *t; if (!g) return 0;
    kx = ky = w / mono_wide; if ((mono_cap + mono_low) * ky > h * .96f) ky = h * .96f / (mono_cap + mono_low); r = (float)(int)(mono_.xh * ky + .5f); if (r > 0) ky = r / mono_.xh;
    base = (int)((h - (mono_cap + mono_low) * ky) / 2 + mono_cap * ky + .5f); stbtt_GetGlyphBitmapBox(&mono_.f, g, kx, ky, &x0, &y0, &x1, &y1); gw = x1 - x0; gh = y1 - y0; memset(o, 0, w * h); if (gw < 1 || gh < 1) return 1; if (gw > 400 || gh > 400 || !(t = calloc(gw, gh))) return 0;
    stbtt_MakeGlyphBitmap(&mono_.f, t, gw, gh, gw, kx, ky, g);
    for (y = 0; y < gh; y++) if (base + y0 + y >= 0 && base + y0 + y < h) for (x = 0; x < gw; x++) if (x0 + x >= 0 && x0 + x < w) { int v = t[y * gw + x]; v += v * (255 - v) / 700; o[(base + y0 + y) * w + x0 + x] = v; }
    free(t); return 1;
}
