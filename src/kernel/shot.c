/* Pictures of the screen, saved as PNG in /home/pictures and put on the clipboard: Print Screen or Start+S takes all of it, Start+Shift+S lets you draw a frame around a
 * part. Start+Shift+D: draw on the screen first (the second half of this file).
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
/* for zip.c: packs n bytes (at most 1 MB) as one part of a stream; o needs n * 9 / 8 + 64 bytes. How many it became */
u32 deflate_part(const u8 *s, int n, u8 *o) { Out b; int *head = malloc(HASH * sizeof *head); if (!head) return 0; if (!lbits[0]) tables(); b.o = o; b.bits = 0; b.n = 0; pack(&b, s, n, head); free(head); return (u32)(b.o - o); }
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
static u8 *png_make(const u32 *p, int stride, int w, int h, size_t *len) {      /* 0: no memory. The caller frees it */
    Png g; int nb = (h + ROWS - 1) / ROWS, i; *len = 0; size_t raw = (size_t)h * (w * 3 + 1), n = 0, k; u8 *f = 0, *o; u32 a = 1, b = 0;
    if (w < 1 || h < 1) return 0; tables(); g.p = p; g.stride = stride; g.w = w; g.h = h; g.room = (size_t)ROWS * (w * 3 + 1) * 9 / 8 + 64; g.raw = malloc(raw); g.out = malloc(nb * g.room); g.len = calloc(nb, 4); g.hash = malloc((size_t)nb * HASH * sizeof(int));
    if (g.raw && g.out && g.len && g.hash) {
        parallel(band, &g, nb); for (i = 0; i < nb; i++) n += g.len[i];
        for (k = 0; k < raw; ) { size_t e = k + 5552 < raw ? k + 5552 : raw; for (; k < e; k++) a += g.raw[k], b += a; a %= 65521; b %= 65521; }
        if ((f = malloc(n + 100))) {
            memcpy(f, "\x89PNG\r\n\x1a\n", 8); o = f + 8; be(o + 8, w); be(o + 12, h); o[16] = 8; o[17] = 2; o[18] = o[19] = o[20] = 0; o = chunk(o, "IHDR", 13);
            { u8 *d = o + 8; *d++ = 0x78; *d++ = 1; for (i = 0; i < nb; i++) memcpy(d, g.out + i * g.room, g.len[i]), d += g.len[i]; memcpy(d, "\1\0\0\xff\xff", 5); d = be(d + 5, b << 16 | a); o = chunk(o, "IDAT", (u32)(d - o - 8)); }
            o = chunk(o, "IEND", 0); *len = o - f;
        }
    }
    free(g.raw); free(g.out); free(g.len); free(g.hash); return f;
}
int png_save(const char *path, const u32 *p, int stride, int w, int h) { size_t n; u8 *f = png_make(p, stride, w, h, &n); int ok = f && write_file(path, f, n); free(f); return ok; }

/* ---- taking one ---- */
static int keep(u32 *p, int x, int y, int w, int h, const char *path) {
    char f[600]; u8 *d; size_t n; Clock c = now(); u64 t = ticks_ms(); int W = sys.cols * sys.fw; if (path) abs_path(f, path); else { make_dir("/home/pictures"); snprintf(f, sizeof f, "/home/pictures/screen-%04d-%02d-%02d-%02d%02d%02d.png", c.year, c.month, c.day, c.hour, c.min, c.sec); { int i, l = (int)strlen(f) - 4; for (i = 2; exists(f) && i < 100; i++) sprintf(f + l, "-%d.png", i); } }
    if (!(d = png_make(p + (size_t)y * W + x, W, w, h, &n))) { notify(C_BAD, "", "Screenshot", "Not enough memory"); return 0; }
    if (sys.readonly || !write_file(f, d, n)) { char m[200]; const char *home_bad(void), *w = home_bad(); snprintf(m, sizeof m, "It could not be saved%s%s, but it is on the clipboard", w[0] ? ": " : " to the disk", w); set_clip_image(d, (int)n); notify(C_BAD, "", "Screenshot", "%s", sys.readonly ? "This disk is read-only, so it is on the clipboard only" : m); return 0; }
    set_clip_image(d, (int)n);
    klog("screenshot: %s, %d x %d, %d ms\n", f, w, h, (int)(ticks_ms() - t)); { char o[610]; snprintf(o, sizeof o, "open:%s", f); notify(C_OK, strlen(o) < 420 ? o : "", "Screenshot", "%s, %d x %d. Also on the clipboard: Ctrl+V in Firefox", f, w, h); } return 1;
}
static u32 *take(void) { u32 *p; if (screen_hold || !(p = malloc((size_t)sys.cols * sys.fw * sys.rows * sys.fh * 4))) return 0; if (!screen_picture(p)) { free(p); return 0; } return p; }
u8 *shot_png(size_t *n) { u32 *p = take(); u8 *d; if (!p) return 0; d = png_make(p, sys.cols * sys.fw, sys.cols * sys.fw, sys.rows * sys.fh, n); free(p); return d; }      /* for testlink.c */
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
/* the row at the bottom: words, over the picture */
static int start_(void) { if (tray_on == 3) return 0; if (!(pic = take())) { set_status(C_BAD, "No picture of the screen: not enough memory"); return 0; } W = sys.cols * sys.fw; H = sys.rows * sys.fh; hh = sys.fh; hint = malloc((size_t)W * hh * 4); strip = malloc((size_t)W * ROWS * 4); cx = cy = -1; return hint && strip; }
static void hold_(void) { tray_on = 3; hotspot_clear(); screen_hold = 1; flush_keys(); }
static void end_(int held) { if (tray_on == 3) tray_on = 0; if (held) { screen_hold = 0; invalidate(); } free(pic); free(hint); free(strip); pic = hint = strip = 0; }
static void frame_bar(const char *t) { fill(rect(0, sys.rows - 1, sys.cols, 1), ' ', C_HI, C_NODE); text(1, sys.rows - 1, C_HI, C_NODE, "%.*s", sys.cols - 2, t); screen_line(hint, sys.rows - 1); }
/* 1: there is a frame, x0 to y1_; 0: Esc */
static int frame(void) {
    int a, b; Key k; x0 = x1 = y0_ = y1_ = 0; show(0, H);
    for (;;) {
        int ox = cx, oy = cy, m0 = y0_, m1 = y1_; k = getkey(15); if (k.key == K_ESC || (k.ctrl && k.ch == 'c') || k.key == K_RCLICK) return 0; if (k.ch == '\n') { x0 = y0_ = 0; x1 = W; y1_ = H; return 1; }
        if (k.key == K_DRAG) { x0 = ev_x < ev_sx ? ev_x : ev_sx; x1 = ev_x < ev_sx ? ev_sx : ev_x; y0_ = ev_y < ev_sy ? ev_y : ev_sy; y1_ = ev_y < ev_sy ? ev_sy : ev_y; }
        if (x0 < 0) x0 = 0; if (y0_ < 0) y0_ = 0; if (x1 > W) x1 = W; if (y1_ > H) y1_ = H; if (k.key == K_DROP) { if (x1 - x0 >= 8 && y1_ - y0_ >= 8) return 1; x0 = x1 = y0_ = y1_ = 0; }
        if (!pointer_pixel(&cx, &cy)) cx = cy = -1; if (cx == ox && cy == oy && m0 == y0_ && m1 == y1_ && k.key != K_DRAG && k.key != K_DROP) continue;
        a = H; b = 0; if (m1 > m0) a = m0 - 2, b = m1 + 2; if (y1_ > y0_) { if (y0_ - 2 < a) a = y0_ - 2; if (y1_ + 2 > b) b = y1_ + 2; } if (oy >= 0) { if (oy - 14 < a) a = oy - 14; if (oy + 15 > b) b = oy + 15; } if (cy >= 0) { if (cy - 14 < a) a = cy - 14; if (cy + 15 > b) b = cy + 15; }
        show(a, b);
    }
}
void shot_area(void) {
    int go = start_(); if (!pic) return; if (go) { hold_(); frame_bar("Draw a frame with the pointer. Enter takes the whole screen, Esc stops"); klog("screenshot: a part\n"); go = 2 + frame(); }
    if (go) { screen_hold = 0; if (go == 3) keep(pic, x0, y0_, x1 - x0, y1_ - y0_, 0); } end_(go);
}

/* ---- drawing on the screen: Start+Shift+D. The picture stands still, and what is drawn goes on top of it, until a screenshot is taken of both or Esc puts it away ----
 * base: the screen as it was; under: with everything that is finished; pic: with the line that is being drawn as well */
enum { PEN, LINE_, ARROW, BOX, MARKER, NTOOL }; enum { UNDO_ = 20, CLEAR_, WHOLE_, PART_, CLOSE_, THIN_, THICK_, COLOUR_ = 40 };
typedef struct { u8 tool, wide; u32 col; int n, cap; i16 *p; } Stroke;      /* p: x, y, x, y ... */
static Stroke *st; static int nst, room, tool, colour, wide = 4; static u32 *base, *under; static u8 zone[400]; extern int glass_draw; static int da, db;       /* da, db: the rows that changed */
static const u32 ink[] = { 0xff3b30, 0xff9500, 0xffe600, 0x34e06a, 0x36c5ff, 0xff5fd2, 0xffffff, 0x000000 }; enum { NINK = sizeof ink / sizeof *ink };
static void rows(int a, int b) { if (a < 0) a = 0; if (b > H) b = H; if (a < da) da = a; if (b > db) db = b; }
/* a straight piece with round ends. The marker is seen through; it always starts from what was there before, so that it does not get darker where it crosses itself */
static void piece(const Stroke *s, int ax, int ay, int bx, int by) {
    double r = s->tool == MARKER ? s->wide * 2.5 : s->wide / 2.0, dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, l = sqrt(l2), in = r > .5 ? (r - .5) * (r - .5) : 0, out = (r + .5) * (r + .5); int m = (int)r + 2, y0 = (ay < by ? ay : by) - m, y1 = (ay < by ? by : ay) + m, x0 = (ax < bx ? ax : bx) - m, x1 = (ax < bx ? bx : ax) + m, x, y;
    if (y0 < 0) y0 = 0; if (y1 >= H) y1 = H - 1; if (x0 < 0) x0 = 0; if (x1 >= W) x1 = W - 1; rows(y0, y1 + 1);
    for (y = y0; y <= y1; y++) {
        int a = x0, b = x1; u32 *o = pic + (size_t)y * W, *u = under + (size_t)y * W;
        if (dy > .5 || dy < -.5) { double c = ax + (y - ay) * dx / dy, w = (r + 1) * l / (dy < 0 ? -dy : dy) + 1; if (c - w > a) a = c - w > x1 ? x1 + 1 : (int)(c - w); if (c + w < b) b = c + w < x0 ? x0 - 1 : (int)(c + w); }      /* only near the line: a long one across the screen is cheap too */
        for (x = a; x <= b; x++) {
            double px = x - ax, py = y - ay, t = l2 > 0 ? (px * dx + py * dy) / l2 : 0, d; int k; u32 q, c = s->col; if (t < 0) t = 0; if (t > 1) t = 1; px -= t * dx; py -= t * dy; d = px * px + py * py; if (d >= out) continue; if (d <= in) k = 256; else { d = r + .5 - sqrt(d); k = d >= 1 ? 256 : d <= 0 ? 0 : (int)(d * 256); if (!k) continue; }
            if (s->tool == MARKER) { if (k < 128) continue; k = 110; q = u[x]; } else q = o[x];
            o[x] = ((q & 0xff00ff) * (256 - k) + (c & 0xff00ff) * k) >> 8 & 0xff00ff | ((q >> 8 & 0xff) * (256 - k) + (c >> 8 & 0xff) * k) & 0xff00;
        }
    }
}
static void whole_(const Stroke *s) {
    int i, ax = s->p[0], ay = s->p[1], bx = s->p[s->n * 2 - 2], by = s->p[s->n * 2 - 1];
    if (s->tool == PEN || s->tool == MARKER) { if (s->n == 1) piece(s, ax, ay, ax, ay); for (i = 1; i < s->n; i++) piece(s, s->p[i * 2 - 2], s->p[i * 2 - 1], s->p[i * 2], s->p[i * 2 + 1]); return; }
    if (s->tool == BOX) { piece(s, ax, ay, bx, ay); piece(s, bx, ay, bx, by); piece(s, bx, by, ax, by); piece(s, ax, by, ax, ay); return; }
    piece(s, ax, ay, bx, by); if (s->tool == ARROW) { double dx = bx - ax, dy = by - ay, l = sqrt(dx * dx + dy * dy), h = 12 + s->wide * 3; if (l < 2) return; if (h > l) h = l; dx *= h / l; dy *= h / l; piece(s, bx, by, (int)(bx - dx * .87 - dy * .5), (int)(by - dy * .87 + dx * .5)); piece(s, bx, by, (int)(bx - dx * .87 + dy * .5), (int)(by - dy * .87 - dx * .5)); }
}
static void copy_rows(u32 *to, const u32 *from, int a, int b) { if (a < 0) a = 0; if (b > H) b = H; if (b > a) memcpy(to + (size_t)a * W, from + (size_t)a * W, (size_t)(b - a) * W * 4); }
static void again_(void) { int i; copy_rows(pic, base, 0, H); copy_rows(under, base, 0, H); for (i = 0; i < nst; i++) whole_(&st[i]), copy_rows(under, pic, 0, H); rows(0, H); }
static void add(Stroke *s, int x, int y) { if (s->n && s->p[s->n * 2 - 2] == x && s->p[s->n * 2 - 1] == y) return; if (s->n == s->cap) { i16 *q = realloc(s->p, (size_t)(s->cap + 256) * 4); if (!q) return; s->p = q; s->cap += 256; } s->p[s->n * 2] = x; s->p[s->n * 2 + 1] = y; s->n++; }
static Stroke *begin(int x, int y) { Stroke *s; if (nst == room) { s = realloc(st, (size_t)(room + 64) * sizeof *st); if (!s) return 0; st = s; room += 64; } s = &st[nst]; memset(s, 0, sizeof *s); s->tool = tool; s->wide = wide; s->col = ink[colour]; add(s, x, y); if (!s->n) return 0; nst++; return s; }
static void go_to(Stroke *s, int x, int y) {
    if (s->tool == PEN || s->tool == MARKER) { int k = s->n; add(s, x, y); if (s->n > k) piece(s, s->p[k * 2 - 2], s->p[k * 2 - 1], x, y); return; }
    { int a = da, b = db; da = H; db = 0; whole_(s); copy_rows(pic, under, da, db); if (a < da) da = a; if (b > db) db = b; s->n = 1; add(s, x, y); whole_(s); }      /* a shape: away with the old one, then the new one */
}
static void forget(void) { while (nst) free(st[--nst].p); free(st); st = 0; room = 0; }
/* the tools, in the row at the bottom. zone: what a click at each column does */
static void tools_bar(void) {
    static const char *const name[] = { "PEN", "LINE", "ARROW", "BOX", "MARKER" }; static const struct { const char *s; int z; } act[] = { { "UNDO", UNDO_ }, { "CLEAR", CLEAR_ }, { "WHOLE SCREEN", WHOLE_ }, { "PART", PART_ }, { "CLOSE", CLOSE_ } };
    int y = sys.rows - 1, x = 1, i, k, sw[NINK]; memset(zone, 0, sizeof zone); fill(rect(0, y, sys.cols, 1), ' ', C_HI, C_NODE);
    for (i = 0; i < NTOOL; i++) { int n = (int)strlen(name[i]) + 2, on = i == tool; if (x + n >= sys.cols) break; text(x, y, on ? C_BACK : C_HI, on ? C_HI : C_NODE, " %s ", name[i]); for (k = 0; k < n; k++) zone[x + k] = i + 1; x += n; } x++;
    for (i = 0; i < NINK; i++) { sw[i] = x; if (x + 3 >= sys.cols) { sw[i] = -1; continue; } for (k = 0; k < 3; k++) zone[x + k] = COLOUR_ + i; x += 3; } x++;
    if (x + 8 < sys.cols) { text(x, y, C_HI, C_NODE, " - %2d + ", wide); zone[x] = zone[x + 1] = zone[x + 2] = THIN_; zone[x + 5] = zone[x + 6] = zone[x + 7] = THICK_; x += 9; }
    for (i = 0; i < 5; i++) { int n = (int)strlen(act[i].s) + 2; if (x + n >= sys.cols) break; text(x, y, C_HI, C_NODE, " %s ", act[i].s); for (k = 0; k < n; k++) zone[x + k] = act[i].z; x += n; }
    screen_line(hint, y);
    for (i = 0; i < NINK; i++) if (sw[i] >= 0) { int a = sw[i] * sys.fw + 3, b = (sw[i] + 3) * sys.fw - 3, u, v; for (v = 2; v < hh - 2; v++) for (u = a; u < b; u++) { int edge = v < 4 || v >= hh - 4 || u < a + 2 || u >= b - 2; hint[(size_t)v * W + u] = edge ? i == colour ? 0xffffff : 0x606060 : ink[i]; } }
    rows(H - hh, H);
}
static void draw_show(int a, int b) {
    int y, x, n, r = (tool == MARKER ? wide * 5 : wide) / 2 + 1; if (a < 0) a = 0; if (b > H) b = H;
    for (; a < b; a += n) {
        n = b - a > ROWS ? ROWS : b - a;
        for (y = a; y < a + n; y++) {
            u32 *o = strip + (size_t)(y - a) * W; memcpy(o, y >= H - hh ? hint + (size_t)(y - (H - hh)) * W : pic + (size_t)y * W, W * 4);
            if (cx >= 0 && y >= cy - r - 1 && y <= cy + r + 1) for (x = cx - r - 1; x <= cx + r + 1; x++) if (x >= 0 && x < W) { int d = (x - cx) * (x - cx) + (y - cy) * (y - cy); if (d >= r * r && d < (r + 1) * (r + 1) + 1) o[x] = y >= H - hh || ((x + y) & 2) ? 0xffffff : 0; }
        }
        screen_part(a, n, strip);
    }
}
void draw_screen(void) {
    int go = start_(), taken = 0; Stroke *s = 0; u64 shown = 0; Key k; if (!pic) return; base = go ? malloc((size_t)W * H * 4) : 0; under = base ? malloc((size_t)W * H * 4) : 0;
    if (!under) { set_status(C_BAD, "Not enough memory to draw on the screen"); go = 0; }
    if (go) { copy_rows(base, pic, 0, H); copy_rows(under, pic, 0, H); hold_(); glass_draw = 1; da = H; db = 0; tools_bar(); rows(0, H); klog("draw: on the screen\n"); }
    while (go) {
        int ox = cx, oy = cy, act = 0, x, y, more; k = getkey(db > da ? 1 : 15); if (keys_change(0, &k)) memset(&k, 0, sizeof k); more = k.key || k.ch; x = ev_x; y = ev_y; if (!pointer_pixel(&cx, &cy)) cx = cy = -1; { int g = wide * 3 + 4; if (cx != ox || cy != oy) { if (oy >= 0) rows(oy - g, oy + g); if (cy >= 0) rows(cy - g, cy + g); } }
        if (k.key == K_CLICK || k.key == K_DCLICK || k.key == K_HOLD) { if (y >= H - hh) { int c = x / sys.fw; act = c >= 0 && c < sys.cols && c < (int)sizeof zone ? zone[c] : 0; } else { if (s) copy_rows(under, pic, 0, H); if ((s = begin(x, y))) { whole_(s); if (k.key != K_HOLD) copy_rows(under, pic, y - 60, y + 60), s = 0; } } }
        else if (k.key == K_DRAG) { if (!s && ev_sy < H - hh) { s = begin(ev_sx, ev_sy); if (s) whole_(s); } if (s) go_to(s, x, y); }
        else if (k.key == K_DROP) { if (s) copy_rows(under, pic, 0, H); s = 0; }
        else if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) act = CLOSE_; else if (k.key == K_RCLICK || k.ch == 8 || (k.ctrl && k.ch == 'z')) act = UNDO_; else if (k.key == K_DEL) act = CLEAR_; else if (k.ch == '\n') act = WHOLE_;
        else if (k.key == K_PRINT) act = k.shift ? PART_ : WHOLE_; else if (k.logo && (k.ch == 's' || k.ch == 'S')) act = k.shift || k.ch == 'S' ? PART_ : WHOLE_; else if (k.logo && (k.ch == 'd' || k.ch == 'D')) act = CLOSE_;
        else if (k.logo || k.ctrl || k.alt) ; else if (k.ch >= '1' && k.ch < '1' + NINK) act = COLOUR_ + k.ch - '1'; else if (k.ch == '+') act = THICK_; else if (k.ch == '-') act = THIN_;
        else if (k.ch) { static const char key[] = "plabm"; const char *q = strchr(key, tolower(k.ch)); if (q) act = (int)(q - key) + 1; }
        if (act >= COLOUR_) colour = act - COLOUR_; else if (act && act <= NTOOL) tool = act - 1; else if (act == THIN_) wide = wide > 12 ? wide - 4 : wide > 2 ? wide - 2 : 2; else if (act == THICK_) wide = wide >= 12 ? wide < 32 ? wide + 4 : 32 : wide + 2;
        else if (act == UNDO_ && nst) { free(st[--nst].p); s = 0; again_(); } else if (act == CLEAR_) { while (nst) free(st[--nst].p); s = 0; again_(); }
        else if (act == CLOSE_) break; else if (act == WHOLE_) { taken = 1; x0 = y0_ = 0; x1 = W; y1_ = H; break; }
        else if (act == PART_) { s = 0; copy_rows(under, pic, 0, H); glass_draw = 0; frame_bar("Draw a frame with the pointer. Enter takes the whole screen, Esc goes back to drawing"); klog("screenshot: a part\n"); if (frame()) { taken = 1; break; } glass_draw = 1; rows(0, H); }
        if (act) tools_bar(); if (db > da && (!more || ticks_ms() - shown >= 12)) { draw_show(da, db); da = H; db = 0; shown = ticks_ms(); }
    }
    glass_draw = 0; if (go) screen_hold = 0; if (taken) keep(pic, x0, y0_, x1 - x0, y1_ - y0_, 0); if (go) klog("draw: %d on it, %s\n", nst, taken ? "taken" : "put away"); forget(); free(base); free(under); base = under = 0; end_(go);
}
int c_draw(int c, char **v) { draw_screen(); return 0; }
int shot_key(Key k) {
    if (k.key == K_PRINT) { if (k.shift) shot_area(); else shot_all(0); return 1; }
    if (k.logo && !k.ctrl && !k.alt && (k.ch == 'D' || (k.shift && k.ch == 'd'))) { draw_screen(); return 1; }
    if (k.logo && !k.ctrl && !k.alt && (k.ch == 's' || k.ch == 'S')) { if (k.shift || k.ch == 'S') shot_area(); else shot_all(0); return 1; } return 0;
}
/* screenshot themes: the herring and the top bar in every theme, one picture each, for the README. With nothing about who you are in it: another name, and none of the network's */
extern int showcase; void hello(void), term_clear(void);
static int themes_(void) {
    extern char user_name[]; char was[40], name[40], p[120]; int i, n = theme_count(), k = 0; u64 t; snprintf(was, sizeof was, "%s", sys.theme); snprintf(name, sizeof name, "%s", user_name); strcpy(user_name, "you"); showcase = 1; make_dir("/home/pictures"); make_dir("/home/pictures/themes");
    for (i = 0; i < n && !interrupted(); i++) { u32 *q; set_theme(theme_name(i)); term_clear(); hello(); set_status(C_TEXT, "Ready"); invalidate(); for (t = ticks_ms(); ticks_ms() - t < 900; ) { redraw(); getkey(40); } if (!(q = take())) break; snprintf(p, sizeof p, "/home/pictures/themes/%s.png", theme_name(i)); k += png_save(p, q, sys.cols * sys.fw, sys.cols * sys.fw, sys.rows * sys.fh); free(q); }
    strcpy(user_name, name); showcase = 0; set_theme(was); term_clear(); invalidate(); redraw(); printf("%d pictures are in /home/pictures/themes.\n", k); return k != n;
}
int c_screenshot(int c, char **v) { if (c == 2 && !strcmp(v[1], "themes")) return themes_(); if (c == 2 && !strcmp(v[1], "area")) { shot_area(); return 0; } if (c > 2 || (c == 2 && v[1][0] == '-')) { printf("usage: screenshot               the whole screen, into /home/pictures (Print Screen or Start+S)\n       screenshot area          a part of it (Start+Shift+S)\n       screenshot themes        this terminal in every theme, into /home/pictures/themes\n       screenshot <file.png>    the whole screen, into that file\n"); return 1; } return !shot_all(c == 2 ? v[1] : 0); }
