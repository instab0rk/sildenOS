/* Pictures: PNG, JPEG, GIF (its first image), BMP, WebP and SVG. */
#include "web.h"
#define STBI_NO_SIMD
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_PSD
#define STBI_NO_TGA
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_FAILURE_STRINGS
#define STBI_ASSERT(x) ((void)0)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "lib/stb_image.h"
int unzip_(u8 *o, int cap, const u8 *in, int n) { return stbi_zlib_decode_buffer((char *)o, cap, (const char *)in, n); }      /* for woff.c */
#define SIMPLEWEBP_DISABLE_STDIO
#define SIMPLEWEBP_IMPLEMENTATION
#include "lib/simplewebp.h"
#define NANOSVG_IMPLEMENTATION
#include "lib/nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "lib/nanosvgrast.h"

static u32 *to_argb(u8 *p, int n) { u32 *o = (u32 *)p; int i; for (i = 0; i < n; i++, p += 4) o[i] = (u32)p[3] << 24 | (u32)p[0] << 16 | (u32)p[1] << 8 | p[2]; return o; }
static int svg_size(Image *im, char *t) { NSVGimage *s = nsvgParse(t, "px", 96); if (!s) return 0; im->fw = s->width; im->fh = s->height; im->w = (int)(s->width + .5f); im->h = (int)(s->height + .5f); nsvgDelete(s); return im->w > 0 && im->h > 0; }
int image_decode(Image *im, const u8 *d, int n) {
    int w = 0, h = 0, c; u8 *p = 0; const u8 *q = d; im->px = 0;
    if (n > 12 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WEBP", 4)) {
        simplewebp *s = 0; size_t sw = 0, sh = 0; if (simplewebp_load_from_memory((void *)d, n, 0, &s)) return 0; simplewebp_get_dimensions(s, &sw, &sh); if (sw && sh && sw < 16384 && sh < 16384 && sw * sh < 50000000) { p = malloc(sw * sh * 4); if (p && simplewebp_decode(s, p, 0)) free(p), p = 0; } simplewebp_unload(s); if (!p) return 0; w = (int)sw; h = (int)sh; }
    else {
        while (q < d + n && (isspace(*q) || *q >= 0x80) && q < d + 8) q++;
        if (q < d + n && *q == '<') { char *t; int i, svg = 0; for (i = 0; i + 4 < n && i < 4000; i++) if (!memcmp(d + i, "<svg", 4)) { svg = 1; break; } if (!svg) return 0; im->src = malloc(n + 1); memcpy(im->src, d, n); im->src[n] = 0; im->nsrc = n; t = malloc(n + 1); memcpy(t, im->src, n + 1); im->vector = 1; i = svg_size(im, t); free(t); return i; }
        if (!stbi_info_from_memory(d, n, &w, &h, &c) || (i64)w * h > 50000000) return 0; if (!(p = stbi_load_from_memory(d, n, &w, &h, &c, 4))) return 0; }
    im->w = w; im->h = h; im->fw = (float)w; im->fh = (float)h; im->px = to_argb(p, w * h); return 1;
}
void image_free(Image *i) { free(i->px); free(i->cache); free(i->src); free(i->url); free(i); }
/* the average of all pixels that fall on one, or something in between two when it grows. Colours are weighted with how solid they are */
static u32 *scale(const u32 *s, int sw, int sh, int w, int h) {
    u32 *o = malloc((size_t)w * h * 4); float *row = malloc((size_t)w * 16), *acc = malloc((size_t)w * 16); int x, y, k, last = -1; int *x0 = malloc(w * 8), *x1 = x0 + w; float *wx = malloc(w * 4); double fx = (double)sw / w, fy = (double)sh / h; if (!o || !row || !acc) { free(o); free(row); free(acc); free(x0); free(wx); return 0; }
    for (x = 0; x < w; x++) { if (fx >= 1) { x0[x] = (int)(x * fx); x1[x] = (int)((x + 1) * fx + .999); if (x1[x] <= x0[x]) x1[x] = x0[x] + 1; if (x1[x] > sw) x1[x] = sw; } else { double c = (x + .5) * fx - .5; if (c < 0) c = 0; x0[x] = (int)c; x1[x] = x0[x] + 1 < sw ? x0[x] + 1 : x0[x]; wx[x] = (float)(c - x0[x]); } }
    for (y = 0; y < h; y++) {
        int a, b, r; float wy = 0, inv; if (fy >= 1) { a = (int)(y * fy); b = (int)((y + 1) * fy + .999); if (b <= a) b = a + 1; if (b > sh) b = sh; } else { double c = (y + .5) * fy - .5; if (c < 0) c = 0; a = (int)c; b = a + 2; wy = (float)(c - a); }
        memset(acc, 0, w * 16); inv = 1.f / (b - a);
        for (r = a; r < b; r++) { int rr = r < sh ? r : sh - 1; float f = fy >= 1 ? inv : r == a ? 1 - wy : wy; const u32 *p = s + (size_t)rr * sw; if (f == 0) continue;
            if (last != rr) { last = rr; for (x = 0; x < w; x++) { float A = 0, R = 0, G = 0, B = 0; float *q = row + x * 4; if (fx >= 1) { for (k = x0[x]; k < x1[x]; k++) { u32 c = p[k]; float al = (float)(c >> 24); A += al; R += (c >> 16 & 255) * al; G += (c >> 8 & 255) * al; B += (c & 255) * al; } { float i_ = 1.f / (x1[x] - x0[x]); q[0] = A * i_; q[1] = R * i_; q[2] = G * i_; q[3] = B * i_; } } else { u32 c = p[x0[x]], e = p[x1[x]]; float t = wx[x], ca = (c >> 24) * (1 - t), ea = (e >> 24) * t; q[0] = ca + ea; q[1] = (c >> 16 & 255) * ca + (e >> 16 & 255) * ea; q[2] = (c >> 8 & 255) * ca + (e >> 8 & 255) * ea; q[3] = (c & 255) * ca + (e & 255) * ea; } } }
            for (x = 0; x < w * 4; x++) acc[x] += row[x] * f; }
        for (x = 0; x < w; x++) { float *q = acc + x * 4, A = q[0]; u32 R, G, B, al = (u32)(A + .5f); if (A <= 0) { o[(size_t)y * w + x] = 0; continue; } A = 1 / A; R = (u32)(q[1] * A + .5f); G = (u32)(q[2] * A + .5f); B = (u32)(q[3] * A + .5f); o[(size_t)y * w + x] = (al > 255 ? 255 : al) << 24 | (R > 255 ? 255 : R) << 16 | (G > 255 ? 255 : G) << 8 | (B > 255 ? 255 : B); }
    }
    free(row); free(acc); free(x0); free(wx); return o;
}
static u32 *svg_raster(Image *i, int w, int h) {
    char *t = malloc(i->nsrc + 200), *z; NSVGimage *s; NSVGrasterizer *r; u8 *o; float k; memcpy(t, i->src, i->nsrc + 1); if (!strncmp(t, "<svg xmlns=\"http://www.w3.org/2000/svg\" free=\"1\"", 48) && (z = strstr(t, "><g fill"))) { extern float g_zoom; char hd[200]; int l = snprintf(hd, sizeof hd, "<svg width=\"%g\" height=\"%g\" viewBox=\"0 0 %g %g\"", w / g_zoom, h / g_zoom, w / g_zoom, h / g_zoom); memmove(t + l, z, strlen(z) + 1); memcpy(t, hd, l); }      /* without a viewBox it is as large as its box */ s = nsvgParse(t, "px", 96); free(t); if (!s) return 0; o = calloc((size_t)w * h, 4); r = nsvgCreateRasterizer(); if (o && r && s->width > 0 && s->height > 0) { k = w / s->width < h / s->height ? w / s->width : h / s->height; nsvgRasterize(r, s, (w - s->width * k) / 2, (h - s->height * k) / 2, k, o, w, h, w * 4); } if (r) nsvgDeleteRasterizer(r); nsvgDelete(s); return o ? to_argb(o, w * h) : 0;
}
u32 *image_scaled(Image *i, int w, int h) {
    if (w < 1 || h < 1 || w > 8000 || h > 20000 || (i64)w * h > 40000000) return 0; if (i->vector) { if (i->cache && i->cw == w && i->ch == h) return i->cache; free(i->cache); i->cache = svg_raster(i, w, h); i->cw = w; i->ch = h; return i->cache; }
    if (!i->px) return 0; if (w == i->w && h == i->h) return i->px; if (i->cache && i->cw == w && i->ch == h) return i->cache; free(i->cache); i->cache = scale(i->px, i->w, i->h, w, h); i->cw = w; i->ch = h; return i->cache;
}

/* ---- <svg> in the page: its own text again, with the colours that CSS gives it, and with <use> filled in ---- */
/* for the wallpaper (kernel/wall.c), on another thread: a picture that fills w x h, cut at the sides or at the top and bottom */
int image_cover(const u8 *d, int n, int w, int h, u32 *o) {
    Image im; int W, H, x, y; u32 *s; memset(&im, 0, sizeof im); if (!image_decode(&im, d, n) || im.w < 1 || im.h < 1) return 0; if (!im.px) im.vector = 1;
    if ((i64)im.w * h > (i64)im.h * w) H = h, W = (int)((i64)im.w * h / im.h); else W = w, H = (int)((i64)im.h * w / im.w); if (W < w) W = w; if (H < h) H = h;
    if ((s = image_scaled(&im, W, H))) for (y = 0; y < h; y++) for (x = 0; x < w; x++) o[(size_t)y * w + x] = s[(size_t)(y + (H - h) / 2) * W + x + (W - w) / 2] & 0xffffff;
    free(im.px); if (im.cache != im.px) free(im.cache); free(im.src); return s != 0;
}
/* for the preview in FILES, also on another thread: all of the picture in the middle of w x h, made smaller but never larger. back: behind it */
int image_fit(const u8 *d, int n, int w, int h, u32 back, u32 *o, int *iw, int *ih) {
    Image im; int W, H, x, y, i; u32 *s; for (i = 0; i < w * h; i++) o[i] = back; memset(&im, 0, sizeof im); if (!image_decode(&im, d, n) || im.w < 1 || im.h < 1) return 0; if (!im.px) im.vector = 1; W = *iw = im.w; H = *ih = im.h;
    if (W > w) H = (int)((i64)H * w / W), W = w; if (H > h) W = (int)((i64)W * h / H), H = h; if (W < 1) W = 1; if (H < 1) H = 1;
    if ((s = image_scaled(&im, W, H))) for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        u32 c = s[(size_t)y * W + x], a = c >> 24, *q = o + (size_t)(y + (h - H) / 2) * w + x + (w - W) / 2; if (a == 255) { *q = c & 0xffffff; continue; }
        *q = ((c >> 16 & 255) * a + (back >> 16 & 255) * (255 - a)) / 255 << 16 | ((c >> 8 & 255) * a + (back >> 8 & 255) * (255 - a)) / 255 << 8 | ((c & 255) * a + (back & 255) * (255 - a)) / 255; }
    free(im.px); if (im.cache != im.px) free(im.cache); free(im.src); return s != 0;
}
static const char *find_id(Page *p, const char *id, int n, int *len, char *vb, Node **who) {      /* the inside of the element with that id, in any <svg> of the page */
    Node *q; char pat[2][140]; int k; if (n > 120) return 0; snprintf(pat[0], 140, "id=\"%.*s\"", n, id); snprintf(pat[1], 140, "id='%.*s'", n, id);
    for (q = p->doc; q; q = next_node(q, p->doc)) if (q->type == N_ELEM && q->tag == T_svg && q->text) for (k = 0; k < 2; k++) { const char *s = strstr(q->text, pat[k]), *a, *e, *z; char nm[24], end[30]; int i = 0, d = 1; if (!s) continue; for (a = s; a > q->text && *a != '<'; a--); for (e = a + 1; isalnum((u8)*e) && i < 20; e++) nm[i++] = *e; nm[i] = 0; for (e = s; *e && *e != '>'; e++); if (!*e) return 0;
            vb[0] = 0; { const char *v = strstr(a, "viewBox="); if (v && v < e) { char qc = v[8]; const char *w = strchr(v + 9, qc); if (w && w - v < 100) sprintf(vb, "%.*s", (int)(w - v - 9), v + 9); } }
            *who = q; if (e[-1] == '/' || strcmp(nm, "symbol") && strcmp(nm, "g") && strcmp(nm, "svg")) { if (e[-1] == '/') { *len = (int)(e + 1 - a); return a; } } sprintf(end, "</%s", nm); for (z = e + 1; *z; z++) if (*z == '<') { if (!strncmp(z, end, strlen(end)) && !--d) break; if (!strncmp(z + 1, nm, i) && !isalnum((u8)z[1 + i])) d++; } if (!strcmp(nm, "symbol") || !strcmp(nm, "g") || !strcmp(nm, "svg")) { *len = (int)(z - e - 1); return e + 1; } *len = (int)(strchr(z, '>') ? strchr(z, '>') + 1 - a : z - a); return a; }
    return 0;
}
static int name_at(const char *s, const char *w) { int n = (int)strlen(w); return !strnicmp(s, w, n) && !isalnum((u8)s[n]) && s[n] != '-'; }
char *svg_text(Page *p, Node *n, u32 color, float *w, float *h) {
    int have = n->text ? n->len : 0, cap = have * 2 + 4000, k = 0,      /* one that a script has made has no text, whatever its length says */
        i, depth = 0; char *o = malloc(cap), col[10], vb[128] = "", vb2[128]; const char *s = n->text ? n->text : "", *e = s + have, *av = attr(n, A_viewBox), *f; float vw = 0, vh = 0; int fa = atom("fill", 4), sa = atom("stroke", 6);
    sprintf(col, "#%06x", color & 0xffffff); if (av) snprintf(vb, sizeof vb, "%.100s", av); f = attr(n, fa);
#define ROOM(x) do { if (k + (x) + 300 > cap) o = realloc(o, cap = (k + (x) + 300) * 2); } while (0)
    k = 1000;                                                          /* the head is written last, when the box is known */
    while (s < e) {
        ROOM(200); if (*s == '<' && !strnicmp(s, "<use", 4) && !isalnum((u8)s[4]) && depth < 40) {
            const char *z = s, *id = 0; int nid = 0, len; Node *who; const char *in; char x[20] = "0", y[20] = "0"; while (z < e && *z != '>') { if (!strncmp(z, "href=", 5) && (z[5] == '"' || z[5] == '\'')) { const char *q = strchr(z + 6, z[5]), *hs = q ? memchr(z + 6, '#', q - z - 6) : 0; if (hs) id = hs + 1, nid = (int)(q - hs - 1); } else if (!strncmp(z, " x=", 3) && isxdigit((u8)z[4])) sprintf(x, "%.10g", atof(z + 4)); else if (!strncmp(z, " y=", 3) && isxdigit((u8)z[4])) sprintf(y, "%.10g", atof(z + 4)); z++; }
            depth++; if (id && (in = find_id(p, id, nid, &len, vb2, &who)) && who != n) { ROOM(len + 100); if (!vb[0] && vb2[0]) strcpy(vb, vb2); k += sprintf(o + k, "<g transform=\"translate(%s,%s)\">", x, y); memcpy(o + k, in, len); k += len; k += sprintf(o + k, "</g>"); } s = z < e ? z + 1 : e; continue; }
        if (*s == 'c' && !strnicmp(s, "currentcolor", 12)) { memcpy(o + k, col, 7); k += 7; s += 12; continue; } o[k++] = *s++; }
    ROOM(20); for (i = 1000; i + 12 < k; i++) if (o[i] == 'c' && !strnicmp(o + i, "currentcolor", 12)) { memcpy(o + i, col, 7); memset(o + i + 7, ' ', 5); }
    k += sprintf(o + k, "</svg>"); if (strstr(o + 1000, "var(") && n->st) { char *x = css_vars(p, pstr(p, o + 1000, k - 1000), n->st); if (x) { int l = (int)strlen(x); if (l + 1200 > cap) o = realloc(o, cap = l + 1300); memcpy(o + 1000, x, l + 1); k = 1000 + l; } } if (vb[0]) { char *q = vb; float v[4] = { 0, 0, 0, 0 }; for (i = 0; i < 4; i++) { char *z; while (*q == ' ' || *q == ',') q++; v[i] = (float)strtod(q, &z); q = z; } vw = v[2]; vh = v[3]; }
    { const char *aw = attr(n, A_width), *ah = attr(n, A_height); float W = aw && !strchr(aw, '%') ? (float)atof(aw) : 0, H = ah && !strchr(ah, '%') ? (float)atof(ah) : 0; if (aw && strstr(aw, "em")) W *= n->st ? n->st->fsize : 16; if (ah && strstr(ah, "em")) H *= n->st ? n->st->fsize : 16; if (W <= 0 && H > 0 && vh > 0) W = H * vw / vh; if (H <= 0 && W > 0 && vw > 0) H = W * vh / vw; if (W <= 0) W = vw; if (H <= 0) H = vh; if (W <= 0) W = 300; if (H <= 0) H = 150; *w = W; *h = H; if (vw <= 0) vw = W, vh = H; }
    { char hd[1000], fill[60], st[60] = ""; const char *sv = attr(n, sa), *swv = attr(n, atom("stroke-width", 12)), *lc = attr(n, atom("stroke-linecap", 14)), *lj = attr(n, atom("stroke-linejoin", 15)); u32 c = n->st ? n->st->fill : 0xff000000; int hn;
      if (n->st && n->st->fillset == 1) sprintf(fill, "#%06x", c & 0xffffff); else if (n->st && n->st->fillset == 2) strcpy(fill, "none"); else if (f) snprintf(fill, sizeof fill, "%.50s", !stricmp(f, "currentcolor") ? col : f); else sprintf(fill, "#%06x", c & 0xffffff);
      if (sv) snprintf(st, sizeof st, " stroke=\"%.40s\"", !stricmp(sv, "currentcolor") ? col : sv);
      hn = snprintf(hd, sizeof hd, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%g\" height=\"%g\" viewBox=\"%.100s\"><g fill=\"%s\"%s", *w, *h, vb[0] ? vb : "", fill, st); if (!vb[0]) hn = snprintf(hd, sizeof hd, "<svg xmlns=\"http://www.w3.org/2000/svg\" free=\"1\" width=\"%g\" height=\"%g\" viewBox=\"0 0 %g %g\"><g fill=\"%s\"%s", *w, *h, *w, *h, fill, st);
      if (swv) hn += snprintf(hd + hn, 60, " stroke-width=\"%.20s\"", swv); if (lc) hn += snprintf(hd + hn, 60, " stroke-linecap=\"%.12s\"", lc); if (lj) hn += snprintf(hd + hn, 60, " stroke-linejoin=\"%.12s\"", lj); hd[hn++] = '>'; memcpy(o + 1000 - hn, hd, hn); memmove(o, o + 1000 - hn, k - 1000 + hn); k = k - 1000 + hn; memcpy(o + k - 6, "</g></svg>", 11); }
    return o;
}
