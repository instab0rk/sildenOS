/* Pictures of the screen, saved as PNG in /home/pictures: Print Screen or Start+S takes all of it, Start+Shift+S lets you draw a frame around a part.
 * The picture is made from the grid of characters and Firefox's picture (screen.c), so the pointer is not in it. */
#include "kernel.h"
int screen_picture(u32 *to); void screen_part(int y, int h, u32 *p); void screen_line(u32 *to, int y); int pointer_pixel(int *x, int *y); extern int screen_hold, ev_x, ev_y, ev_sx, ev_sy; void hotspot_clear(void);

/* ---- PNG. The picture is cut in bands of rows, which the processor's threads pack at the same time ---- */
enum { ROWS = 32, HASH = 4096 };
typedef struct { u8 *o; u64 bits; int n; } Out;
typedef struct { const u32 *p; int stride, w, h; u8 *raw, *out; u32 *len; int *hash; size_t room; } Png;
static void bits(Out *o, u32 v, int n) { o->bits |= (u64)v << o->n; o->n += n; while (o->n >= 8) *o->o++ = (u8)o->bits, o->bits >>= 8, o->n -= 8; }
static u32 turned(u32 v, int n) { u32 r = 0; while (n--) r = r << 1 | (v & 1), v >>= 1; return r; }
static u16 lcode[288]; static u8 lbits[288], dcode[30];
static const u16 lbase[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, dbase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static void tables(void) {                                           /* the fixed codes of RFC 1951, 3.2.6 */
    int i; for (i = 0; i < 288; i++) { int n = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; lbits[i] = n; lcode[i] = turned(i < 144 ? 0x30 + i : i < 256 ? 0x190 + i - 144 : i < 280 ? i - 256 : 0xC0 + i - 280, n); } for (i = 0; i < 30; i++) dcode[i] = turned(i, 5);
}
static void pack(Out *o, const u8 *s, int n, int *head) {
    int i = 0, k, l, d, c; memset(head, 0xff, HASH * sizeof *head); bits(o, 2, 3);
    while (i < n) {
        l = 0; if (i + 4 <= n) { u32 h = (*(u32 *)(s + i) * 2654435761u) >> 20; k = head[h]; head[h] = i; if (k >= 0 && i - k <= 32768) { int most = n - i > 258 ? 258 : n - i; while (l < most && s[k + l] == s[i + l]) l++; d = i - k; } }
        if (l < 4) { bits(o, lcode[s[i]], lbits[s[i]]); i++; continue; }
        for (c = 28; lbase[c] > l; c--); bits(o, lcode[257 + c], lbits[257 + c]); if (c >= 8 && c < 28) bits(o, l - lbase[c], (c - 4) / 4);
        for (c = 29; dbase[c] > d; c--); bits(o, dcode[c], 5); if (c >= 4) bits(o, d - dbase[c], (c - 2) / 2); i += l;
    }
    bits(o, lcode[256], lbits[256]); bits(o, 0, 3); if (o->n) bits(o, 0, 8 - o->n); *o->o++ = 0; *o->o++ = 0; *o->o++ = 0xff; *o->o++ = 0xff;       /* an empty part, so that the next band starts at a whole byte */
}
static void band(void *a, int b) {
    Png *g = a; int line = g->w * 3 + 1, y, y1 = (b + 1) * ROWS, i; Out o; if (y1 > g->h) y1 = g->h;
    for (y = b * ROWS; y < y1; y++) {
        const u32 *p = g->p + (size_t)y * g->stride, *u = p - g->stride; u8 *r = g->raw + (size_t)y * line; int up = 0, left = 0; *r++ = 0;
        if (y) for (i = 1; i < g->w; i += 3) up += p[i] != u[i], left += p[i] != p[i - 1];                                   /* what is more alike: the row above, or the pixel before? */
        if (y && up <= left) { r[-1] = 2; for (i = 0; i < g->w; i++, r += 3) { u32 x = p[i], q = u[i]; r[0] = (x >> 16) - (q >> 16); r[1] = (x >> 8) - (q >> 8); r[2] = x - q; } }
        else { u32 q = 0; r[-1] = 1; for (i = 0; i < g->w; i++, r += 3) { u32 x = p[i]; r[0] = (x >> 16) - (q >> 16); r[1] = (x >> 8) - (q >> 8); r[2] = x - q; q = x; } }
    }
    o.o = g->out + b * g->room; o.bits = 0; o.n = 0; pack(&o, g->raw + (size_t)b * ROWS * line, (y1 - b * ROWS) * line, g->hash + b * HASH); g->len[b] = (u32)(o.o - (g->out + b * g->room));
}
static u8 *be(u8 *o, u32 v) { o[0] = v >> 24; o[1] = v >> 16; o[2] = v >> 8; o[3] = v; return o + 4; }
static u8 *chunk(u8 *o, const char *name, u32 n) { be(o, n); memcpy(o + 4, name, 4); return be(o + 8 + n, crc32(0, o + 4, n + 4)); }      /* what is in it is there already */
int png_save(const char *path, const u32 *p, int stride, int w, int h) {
    Png g; int nb = (h + ROWS - 1) / ROWS, i, ok = 0; size_t raw = (size_t)h * (w * 3 + 1), n = 0, k; u8 *f = 0, *o; u32 a = 1, b = 0;
    if (w < 1 || h < 1) return 0; tables(); g.p = p; g.stride = stride; g.w = w; g.h = h; g.room = (size_t)ROWS * (w * 3 + 1) * 9 / 8 + 64; g.raw = malloc(raw); g.out = malloc(nb * g.room); g.len = calloc(nb, 4); g.hash = malloc((size_t)nb * HASH * sizeof(int));
    if (g.raw && g.out && g.len && g.hash) {
        parallel(band, &g, nb); for (i = 0; i < nb; i++) n += g.len[i];
        for (k = 0; k < raw; ) { size_t e = k + 5552 < raw ? k + 5552 : raw; for (; k < e; k++) a += g.raw[k], b += a; a %= 65521; b %= 65521; }
        if ((f = malloc(n + 100))) {
            memcpy(f, "\x89PNG\r\n\x1a\n", 8); o = f + 8; be(o + 8, w); be(o + 12, h); o[16] = 8; o[17] = 2; o[18] = o[19] = o[20] = 0; o = chunk(o, "IHDR", 13);
            { u8 *d = o + 8; *d++ = 0x78; *d++ = 1; for (i = 0; i < nb; i++) memcpy(d, g.out + i * g.room, g.len[i]), d += g.len[i]; memcpy(d, "\1\0\0\xff\xff", 5); d = be(d + 5, b << 16 | a); o = chunk(o, "IDAT", (u32)(d - o - 8)); }
            o = chunk(o, "IEND", 0); ok = write_file(path, f, o - f);
        }
    }
    free(f); free(g.raw); free(g.out); free(g.len); free(g.hash); return ok;
}

/* ---- taking one ---- */
static int keep(u32 *p, int x, int y, int w, int h, const char *path) {
    char f[600]; Clock c = now(); u64 t = ticks_ms(); int W = sys.cols * sys.fw; if (path) abs_path(f, path); else { make_dir("/home/pictures"); snprintf(f, sizeof f, "/home/pictures/screen-%04d-%02d-%02d-%02d%02d%02d.png", c.year, c.month, c.day, c.hour, c.min, c.sec); { int i, l = (int)strlen(f) - 4; for (i = 2; exists(f) && i < 100; i++) sprintf(f + l, "-%d.png", i); } }
    if (sys.readonly || !png_save(f, p + (size_t)y * W + x, W, w, h)) { notify(C_BAD, "", "Screenshot", sys.readonly ? "This disk is read-only, so it cannot be saved" : "It could not be saved: is the disk full?"); return 0; }
    klog("screenshot: %s, %d x %d, %d ms\n", f, w, h, (int)(ticks_ms() - t)); { char o[610]; snprintf(o, sizeof o, "open:%s", f); notify(C_OK, strlen(o) < 420 ? o : "", "Screenshot", "%s, %d x %d", f, w, h); } return 1;
}
static u32 *take(void) { u32 *p; if (screen_hold || !(p = malloc((size_t)sys.cols * sys.fw * sys.rows * sys.fh * 4))) return 0; if (!screen_picture(p)) { free(p); return 0; } return p; }
int shot_all(const char *path) { u32 *p = take(); int ok; if (!p) { set_status(C_BAD, "No picture of the screen: not enough memory"); return 0; } ok = keep(p, 0, 0, sys.cols * sys.fw, sys.rows * sys.fh, path); free(p); return ok; }

/* a part: everything gets darker, except what is inside the frame. The rows y0 to y1 are put together again and shown */
static u32 *pic, *hint, *strip; static int W, H, hh, x0, y0_, x1, y1_, cx, cy;
static void show(int a, int b) {
    int y, x, n; if (a < 0) a = 0; if (b > H) b = H;
    for (; a < b; a += n) {
        n = b - a > ROWS ? ROWS : b - a;
        for (y = a; y < a + n; y++) {
            u32 *o = strip + (size_t)(y - a) * W, *s = pic + (size_t)y * W; int in = y >= y0_ && y < y1_ && x1 > x0;
            if (y >= H - hh && !in) memcpy(o, hint + (size_t)(y - (H - hh)) * W, W * 4); else for (x = 0; x < W; x++) o[x] = s[x] >> 1 & 0x7f7f7f;
            if (in) memcpy(o + x0, s + x0, (x1 - x0) * 4);
            if (x1 > x0 && y >= y0_ - 2 && y < y1_ + 2) { u32 c = 0xffffff; if (!in) for (x = x0 - 2; x < x1 + 2; x++) { if (x >= 0 && x < W) o[x] = c; } else { for (x = 1; x < 3; x++) { if (x0 - x >= 0) o[x0 - x] = c; if (x1 + x - 1 < W) o[x1 + x - 1] = c; } } }
            if (cx >= 0 && y >= cy - 14 && y <= cy + 14) for (x = cx - 14; x <= cx + 14; x++) if (x >= 0 && x < W && (abs(x - cx) <= 1 || abs(y - cy) <= 1)) o[x] = abs(x - cx) == 0 || y == cy ? 0xffffff : 0;
        }
        screen_part(a, n, strip);
    }
}
void shot_area(void) {
    int go = 1, done = 0, a, b; Key k; if (tray_on == 3) return; if (!(pic = take())) { set_status(C_BAD, "No picture of the screen: not enough memory"); return; }
    W = sys.cols * sys.fw; H = sys.rows * sys.fh; hh = sys.fh; hint = malloc((size_t)W * hh * 4); strip = malloc((size_t)W * ROWS * 4); x0 = x1 = y0_ = y1_ = 0; cx = cy = -1; if (!hint || !strip) go = 0;
    if (go) {
        fill(rect(0, sys.rows - 1, sys.cols, 1), ' ', C_HI, C_NODE); text(1, sys.rows - 1, C_HI, C_NODE, "%.*s", sys.cols - 2, "Draw a frame with the pointer. Enter takes the whole screen, Esc stops"); screen_line(hint, sys.rows - 1);
        spot_on = 0; tray_on = 3; hotspot_clear(); screen_hold = 1; flush_keys(); show(0, H); klog("screenshot: a part\n");
    }
    while (go) {
        int ox = cx, oy = cy, m0 = y0_, m1 = y1_; k = getkey(15); if (k.key == K_ESC || (k.ctrl && k.ch == 'c') || k.key == K_RCLICK) break; if (k.ch == '\n') { x0 = y0_ = 0; x1 = W; y1_ = H; done = 1; break; }
        if (k.key == K_DRAG) { x0 = ev_x < ev_sx ? ev_x : ev_sx; x1 = ev_x < ev_sx ? ev_sx : ev_x; y0_ = ev_y < ev_sy ? ev_y : ev_sy; y1_ = ev_y < ev_sy ? ev_sy : ev_y; }
        if (x0 < 0) x0 = 0; if (y0_ < 0) y0_ = 0; if (x1 > W) x1 = W; if (y1_ > H) y1_ = H; if (k.key == K_DROP) { if (x1 - x0 >= 8 && y1_ - y0_ >= 8) { done = 1; break; } x0 = x1 = y0_ = y1_ = 0; }
        if (!pointer_pixel(&cx, &cy)) cx = cy = -1; if (cx == ox && cy == oy && m0 == y0_ && m1 == y1_ && k.key != K_DRAG && k.key != K_DROP) continue;
        a = H; b = 0; if (m1 > m0) a = m0 - 2, b = m1 + 2; if (y1_ > y0_) { if (y0_ - 2 < a) a = y0_ - 2; if (y1_ + 2 > b) b = y1_ + 2; } if (oy >= 0) { if (oy - 14 < a) a = oy - 14; if (oy + 15 > b) b = oy + 15; } if (cy >= 0) { if (cy - 14 < a) a = cy - 14; if (cy + 15 > b) b = cy + 15; }
        show(a, b);
    }
    if (tray_on == 3) tray_on = 0; if (go) { screen_hold = 0; invalidate(); } if (done) keep(pic, x0, y0_, x1 - x0, y1_ - y0_, 0); free(pic); free(hint); free(strip); pic = hint = strip = 0;
}
int shot_key(Key k) {
    if (k.key == K_PRINT) { if (k.shift) shot_area(); else shot_all(0); return 1; }
    if (k.logo && !k.ctrl && !k.alt && (k.ch == 's' || k.ch == 'S')) { if (k.shift || k.ch == 'S') shot_area(); else shot_all(0); return 1; } return 0;
}
int c_screenshot(int c, char **v) { if (c == 2 && !strcmp(v[1], "area")) { shot_area(); return 0; } if (c > 2 || (c == 2 && v[1][0] == '-')) { printf("usage: screenshot               the whole screen, into /home/pictures (Print Screen or Start+S)\n       screenshot area          a part of it (Start+Shift+S)\n       screenshot <file.png>    the whole screen, into that file\n"); return 1; } return !shot_all(c == 2 ? v[1] : 0); }
