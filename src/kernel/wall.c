/* The wallpaper: a picture behind the terminals. Start+Shift+W takes the next one: those that are drawn here in the colours of the theme, then the
 * pictures in /home/pictures/wallpapers. Another thread draws or unpacks it and makes it calm enough to read text on; screen.c puts it where a cell of
 * the terminals has the ordinary background. */
#include "kernel.h"
#define DIR "/home/pictures/wallpapers"
extern u32 *wall_px; extern int wall_w, wall_h; int image_cover(const u8 *d, int n, int w, int h, u32 *o); extern int locked, screen_hold;      /* screen.c */
static char want[300] = "sunset", *drawn; static int ready, job = -1, again; static u64 at;
static struct { char name[300]; u8 *d; size_t n; int w, h; u32 *px, c[C_COUNT]; } J;                          /* what the other thread works on */

static u32 blend(u32 a, u32 b, int t) { int i; u32 r = 0; if (t < 0) t = 0; if (t > 256) t = 256; for (i = 0; i < 24; i += 8) r |= (((a >> i & 255) * (256 - t) + (b >> i & 255) * t) >> 8 & 255) << i; return r; }
static int lum(u32 c) { return ((c >> 16 & 255) * 77 + (c >> 8 & 255) * 150 + (c & 255) * 29) >> 8; }
/* ---- its own ones, in the colours of the theme ---- */
static float wave[1024]; static float wv(float x) { int i = (int)(x * 1024); return wave[i & 1023]; }           /* a sine that goes round once in 1 */
static u32 rnd(u32 *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static u32 back, ink, warm, line; static int W, H;
static int hash(int a, int b) { u32 s = (u32)a * 73856093u ^ (u32)b * 19349663u ^ 0x9E3779B9u; rnd(&s); rnd(&s); return (int)(rnd(&s) >> 8 & 0xffff); }
static void dot(int x, int y, u32 c, int t) { if (x >= 0 && y >= 0 && x < W && y < H) { u32 *q = J.px + (size_t)y * W + x; *q = blend(*q, c, t); } }
/* a line wd pixels thick with soft edges; t: how strong, of 256 */
static void ln(float x0, float y0, float x1, float y1, float wd, u32 c, int t) {
    float dx = x1 - x0, dy = y1 - y0, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, z, m, k; int flat = ax >= ay, i, j, a, b; if (wd < 1) wd = 1;
    if (!flat) { z = x0; x0 = y0; y0 = z; z = x1; x1 = y1; y1 = z; } if (x0 > x1) { z = x0; x0 = x1; x1 = z; z = y0; y0 = y1; y1 = z; } dx = x1 - x0; dy = y1 - y0; k = dx > .01f ? dy / dx : 0; wd = wd * (float)sqrt(1 + k * k) / 2;
    a = (int)(x0 + .5f); b = (int)(x1 + .5f); if (a < 0) a = 0; if (b > (flat ? W : H) - 1) b = (flat ? W : H) - 1;
    for (i = a; i <= b; i++) { m = y0 + k * (i - x0); for (j = (int)(m - wd - 1); j <= (int)(m + wd + 1); j++) { float d = j - m, f = wd + .5f - (d < 0 ? -d : d); if (f <= 0) continue; if (f > 1) f = 1; if (flat) dot(i, j, c, (int)(t * f)); else dot(j, i, c, (int)(t * f)); } }
}
/* what several of them have: the sky, stars, the sun with its stripes down to the row hor, and the floor of lines below that */
static void sky(int hor, int most) { int x, y; u32 *o = J.px, c; for (y = 0; y < H; y++) { c = y < hor ? blend(back, warm, y * most / hor) : back; for (x = 0; x < W; x++) *o++ = c; } }
static void stars(int n, int low, u32 s) { int i; for (i = 0; i < n; i++) { int b = rnd(&s) % 100, k = b > 96 ? 1 : 0, dx, dy, x = 3 + rnd(&s) % (W - 6), y = 3 + rnd(&s) % (low - 6); for (dy = -k; dy <= k; dy++) for (dx = -k; dx <= k; dx++) dot(x + dx, y + dy, b & 1 ? J.c[C_HI] : ink, (30 + b) >> (abs(dx) + abs(dy))); } }
static void sun(int cx, int cy, int r, int hor, int bars) {
    int x, y, per = r / 6 + 1; for (y = cy - r < 0 ? 0 : cy - r; y < hor && y <= cy + r; y++) { i64 dy = y - cy; int t = (int)(dy + r) * 256 / (2 * r), k = (int)(dy > 0 ? dy % per : per); u32 c = blend(back, blend(ink, warm, t), 92); if (bars && k < (dy > 0 ? (int)(dy / per + 1) * per / 8 : 0)) continue;
        for (x = cx - r < 0 ? 0 : cx - r; x < W && x <= cx + r; x++) { i64 dx = x - cx; if (dx * dx + dy * dy < (i64)r * r) J.px[(size_t)y * W + x] = c; } }
}
static void ground(int hor) {
    int x, y; for (y = hor; y < H; y++) { int d = y - hor + 1, z = H * 1000 / d, g = 1500, near = 2600 / d + 12, row = (z % 900) < 14 + z / 60 / (d / 40 + 1); u32 c = blend(back, line, 20), l = blend(back, line, 40 + 150 * d / (H - hor)), *o = J.px + (size_t)y * W;
        for (x = 0; x < W; x++) { int px = (int)((i64)(x - W / 2) * 1000 / d), fx = ((px % g) + g) % g; o[x] = row || fx < near ? l : c; } }
}
static void sunset(void) { int hor = H * 62 / 100, r = H * 26 / 100; sky(hor, 34); sun(W / 2, hor - r * 55 / 100, r, hor, 1); ground(hor); }
static void dunes(void) {                                            /* hills, one behind the other */
    int x, y, i, *top = malloc(W * 6 * sizeof(int)); u32 *o = J.px; if (!top) return; for (i = 0; i < 6; i++) for (x = 0; x < W; x++) { float u = (float)x / H; top[i * W + x] = (int)(H * (.40f + i * .10f + .045f * wv(u * (.31f + i * .07f) + i * .37f) + .018f * wv(u * (.9f + i * .13f) + i * .61f))); }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) { u32 c = blend(back, warm, 52 - y * 44 / H); for (i = 5; i >= 0; i--) if (y >= top[i * W + x]) { int d = y - top[i * W + x]; c = blend(back, blend(warm, ink, i * 30), 78 - i * 12 - d * 120 / H); break; } *o++ = c; } free(top);
}
static void contours(void) {                                         /* a map with lines of the same height */
    int x, y; u32 *o = J.px; for (y = 0; y < H; y++) for (x = 0; x < W; x++) { float u = (float)x / H, v = (float)y / H, z = wv(u * .45f + .2f * v) + wv(v * .7f - u * .22f + .3f) + .55f * wv(u * .9f + v * .8f + .15f * wv(v * 1.1f)), k = z * 5 + 50, f = k - (int)k, a = f < .5f ? f : 1 - f; int n = (int)(k + .5f); *o++ = a < .045f ? blend(back, n % 5 ? line : warm, n % 5 ? 120 : 110) : blend(back, warm, (int)(z * 6) + 12); }
}
static void milkyway(void) {                                         /* stars, and the milky way */
    int x, y, i; u32 *o = J.px, s = 2463534242u; for (y = 0; y < H; y++) for (x = 0; x < W; x++) { float u = (float)x / H, v = (float)y / H, d = v - .75f + u * .32f + .05f * wv(u * .8f); int m = d < 0 ? (int)(-d * 400) : (int)(d * 400); m = m < 90 ? (int)((90 - m) * (3.5f + wv(u * 1.7f + v)) / 9) : 0; *o++ = blend(back, warm, m + (int)(rnd(&s) & 3)); }
    for (i = 0; i < W * H / 2600; i++) { int b = rnd(&s) % 100, k = b > 97 ? 2 : b > 85 ? 1 : 0, dx, dy; x = 3 + rnd(&s) % (W - 6); y = 3 + rnd(&s) % (H - 6); for (dy = -k; dy <= k; dy++) for (dx = -k; dx <= k; dx++) dot(x + dx, y + dy, b & 1 ? J.c[C_HI] : ink, (40 + b) >> (abs(dx) + abs(dy))); }
}
static void city(void) {                                             /* two rows of houses in front of the sun, with light in some windows */
    int hor = H * 70 / 100, r = H * 27 / 100, k, x, y, n = 0; sky(hor, 40); stars(W * H / 9000, hor * 6 / 10, 77); sun(W / 2, hor - r * 95 / 100, r, hor, 1); ground(hor);
    for (k = 0; k < 2; k++) for (x = -H / 50; x < W; n++) {
        int bw = H / (k ? 22 : 30) + hash(n, 1) % (H / 22), far = abs(x + bw / 2 - W / 2), bh = H * (k ? 7 : 16) / 100 + hash(n, 2) % (H * (k ? 17 : 24) / 100), s = H / 130 + 2, top, i, j; u32 c = k ? blend(back, warm, 12) : blend(back, warm, 44), e = blend(back, warm, k ? 78 : 66);
        if (far < H * 3 / 10) bh = bh * (k ? 45 : 65) / 100; top = hor - bh; for (y = top; y < hor; y++) for (i = x; i < x + bw; i++) dot(i, y, i == x || i == x + bw - 1 || y == top ? e : c, 256);
        if (hash(n, 3) % 3 == 0) ln(x + bw / 2, top - bh / 5 - H / 60, x + bw / 2, top, 1.5f, e, 256);
        for (j = 1; j * s * 2 < bh - s; j++) for (i = 1; i * s * 2 < bw - s; i++) if (hash(n * 97 + i, j + 500 * k) % 100 < (k ? 24 : 12)) { int a, b; for (a = 0; a < s; a++) for (b = 0; b < s; b++) dot(x + (bw - (bw - s) / (2 * s) * 2 * s) / 2 + (i - 1) * s * 2 + b + s / 2, top + j * s * 2 - s / 2 + a, hash(i, n + j) & 1 ? ink : warm, k ? 120 : 70); }
        x += bw + (k ? hash(n, 4) % (H / 40) : 0);
    }
}
static float peak(int i, int k) { float a = i < 0 ? -i : i, v = a < 3 ? 0 : a < 9 ? (a - 3) / 6 : 1; return v * (.25f + .95f * hash(i, k) / 65536); }
static void peaks(void) {                                            /* a valley of lines between mountains, up to the sun */
    int hor = H * 56 / 100, r = H * 24 / 100, k, i, x; float yo[64]; sky(hor, 34); stars(W * H / 8000, hor * 7 / 10, 991); sun(W / 2, hor - r * 60 / 100, r, hor, 1); { u32 c = blend(back, line, 20); int y; for (y = hor; y < H; y++) for (x = 0; x < W; x++) J.px[(size_t)y * W + x] = c; }
    for (k = 0; k < 19; k++) { float z = 18.9f - k, zo = z + 1, f = 1.0f * H, w1 = .5f * f / z, wo = .5f * f / zo; int t = 50 + k * 5, y; u32 c = blend(back, line, t), fill = blend(back, line, 14 + k / 2);
        float yn[64]; for (i = 0; i < 63; i++) yn[i] = hor + f * .52f / z - f * 1.15f * peak(i - 31, k) / z;
        if (k) for (i = 0; i < 63; i++) ln(W / 2 + (i - 31) * wo, yo[i], W / 2 + (i - 31) * w1, yn[i], 1 + k / 9.f, c, 256);
        for (i = 0; i < 62; i++) { float a = W / 2 + (i - 31) * w1; int x1 = (int)(a + w1); if (a + w1 < 0 || a > W) continue; for (x = a < 0 ? 0 : (int)a; x < x1 && x < W; x++) { int y0 = (int)(yn[i] + (yn[i + 1] - yn[i]) * (x - a) / w1); for (y = y0 < 0 ? 0 : y0; y < H && y < y0 + (k ? H / 3 : H); y++) J.px[(size_t)y * W + x] = fill; } ln(a, yn[i], a + w1, yn[i + 1], 1 + k / 9.f, c, 256); }
        memcpy(yo, yn, sizeof yo); }
}
static void planet(void) {                                           /* one with stripes and rings, and its moon */
    float cx = W * .60f, cy = H * .46f, r = H * .25f, ca = .940f, sa = -.342f; int x, y; sky(H, 10); stars(W * H / 3200, H, 4711);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        float dx = (x - cx) / r, dy = (y - cy) / r, u = dx * ca + dy * sa, v = dy * ca - dx * sa, d = dx * dx + dy * dy, e = u * u + v * v * 14; u32 *q = J.px + (size_t)y * W + x; int in = d < 1, ring = e > 1.9f && e < 5.2f && !(e > 3.5f && e < 3.75f);
        if (in) { float b = v * 5 + .35f * wv(u * .35f + v), f = b - (int)(b + 8) + 8, lit = .62f - .55f * (dx * .75f + dy * .45f); int t = (int)(lit * 118); f = f < .5f ? f : 1 - f; *q = blend(back, blend(warm, ink, (int)(f * 420)), t < 8 ? 8 : t > 118 ? 118 : t); }
        if (ring && (!in || v > 0)) { float g = e * 5; int t = 44 + (int)(26 * wv(g * .5f)); if (!in && v < 0 && u * .75f > .4f && d < 1.25f) t /= 2; *q = blend(in ? blend(back, *q, 90) : *q, blend(warm, ink, 90), t + 14); }
    }
    { int mx = W * 24 / 100, my = H * 28 / 100, mr = H * 45 / 1000; for (y = -mr; y <= mr; y++) for (x = -mr; x <= mr; x++) if (x * x + y * y < mr * mr) { int t = 74 - (x * 3 + y * 2) * 16 / mr; dot(mx + x, my + y, blend(back, ink, t < 10 ? 10 : t), 256); } }
}
static void ocean(void) {                                            /* the sun in the water */
    int hor = H * 56 / 100, r = H * 25 / 100, y = hor, k = 0, x, yy; sky(hor, 44); stars(W * H / 9000, hor / 2, 31337); sun(W / 2, hor - r * 30 / 100, r, hor, 0); for (yy = hor; yy < H; yy++) { u32 c = blend(back, line, 34 - 22 * (yy - hor) / (H - hor)); for (x = 0; x < W; x++) J.px[(size_t)yy * W + x] = c; }
    while (y < H) { int d = y - hor, th = 1 + d / 34, i, n = 3 + W / (H / 4 + d); float half = r * (1.0f - .35f * d / (H - hor)) * (.55f + .5f * hash(k, 9) / 65536);
        ln(W / 2 - half + hash(k, 5) % (r / 5 + 1), y, W / 2 + half - hash(k, 6) % (r / 5 + 1), y, th, blend(ink, warm, 60 + d * 196 / (H - hor)), 100 - 45 * d / (H - hor));
        for (i = 0; i < n; i++) { float l = H * (.02f + .05f * hash(i, k) / 65536) * (1 + 3.f * d / H), a = hash(k, i + 40) * (float)W / 65536; ln(a, y + th, a + l, y + th, th * .7f, line, 90); }
        y += th * 2 + 2 + d / 40; k++; }
}
static void palm(float x, float y, float s, float lean) {
    int i, j; float px = x, py = y; u32 c = blend(back, warm, 20), rim = blend(back, warm, 104); for (i = 1; i <= 24; i++) { float t = i / 24.f, nx = x + lean * s * t * t, ny = y - s * t; ln(px, py, nx, ny, s * (.050f - .024f * t), rim, 256); ln(px, py, nx, ny, s * (.050f - .024f * t) - 3, c, 256); px = nx; py = ny; }
    for (j = 0; j < 9; j++) { float a = .5f + (j + .25f) / 18.f + (j > 4 ? .0f : 0), lx = px, ly = py, dx = wv(a + .25f), dy = wv(a), l = s * (.40f + .05f * (j % 3)); for (i = 1; i <= 26; i++) { float t = i / 26.f, nx = px + dx * l * t, ny = py + dy * l * t * .75f + l * .62f * t * t, w = l * .24f * (t < .25f ? t * 4 : 1.15f - t * .75f); ln(lx, ly, nx, ny, 2.4f, rim, 256); ln(nx, ny, nx - dx * w * .15f - w * .18f, ny + w, 1.6f, rim, 215); ln(nx, ny, nx + dx * w * .3f + w * .18f, ny + w * .9f, 1.6f, rim, 215); lx = nx; ly = ny; } }
}
static void highway(void) {                                          /* a road between palms */
    int hor = H * 60 / 100, r = H * 27 / 100, x, y, i; sky(hor, 40); stars(W * H / 9000, hor / 2, 8086); sun(W / 2, hor - r * 60 / 100, r, hor, 1); ground(hor);
    for (y = hor; y < H; y++) { int d = y - hor + 1, half = d * 62 / 100 + 2, e = d / 26 + 1, m = d / 60 + 1, z = H * 1000 / d; u32 c = blend(back, warm, 8), l = blend(back, warm, 70 + 90 * d / (H - hor)); for (x = -half; x <= half; x++) { int a = abs(x); dot(W / 2 + x, y, a > half - e || (a < m && z % 1200 < 600) ? l : c, 256); } }
    for (i = 4; i >= 0; i--) { float z = 1.25f + i * 1.15f, f = H * .40f / z, s = H * .92f / z, o = H * .80f / z + H * .03f; palm(W / 2 - o, hor + f, s, .16f); palm(W / 2 + o, hor + f, s * .96f, -.14f); }
}
static void pyramid(void) {                                          /* made of lines, with a light at the top */
    int hor = H * 66 / 100, i, n = 15; float ax = W * .5f, ay = H * .20f, lx = ax - H * .50f, ly = hor + H * .015f, mx = ax + H * .13f, my = hor + H * .125f, rx = ax + H * .46f, ry = hor - H * .0f; int x, y; sky(hor, 36); stars(W * H / 5000, hor * 9 / 10, 1337); ground(hor);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) { float dx = (x - ax) / H, dy = (y - ay) / H, d = dx * dx + dy * dy; int t = (int)(5.0f / (d * 260 + .10f)); if (t > 0) dot(x, y, warm, t > 60 ? 60 : t); }
    for (y = (int)ay; y < (int)my; y++) { float t = (y - ay) / (my - ay), m = ax + (mx - ax) * t, l = ax - (y - ay) * (ax - lx) / (ly - ay), q = ax + (y - ay) * (rx - ax) / (ry - ay); if (y > ly) l = lx + (y - ly) * (mx - lx) / (my - ly); if (y > ry) q = rx - (y - ry) * (rx - mx) / (my - ry); for (x = (int)l; x < (int)q; x++) dot(x, y, blend(back, warm, x < m ? 40 - (int)(26 * t) : 16 - (int)(8 * t)), 256); }
    for (i = 1; i <= n; i++) { float t = (float)i / n; int s = i == n ? 170 : 96; ln(ax + (lx - ax) * t, ay + (ly - ay) * t, ax + (mx - ax) * t, ay + (my - ay) * t, i == n ? 2.5f : 1.4f, warm, s); ln(ax + (mx - ax) * t, ay + (my - ay) * t, ax + (rx - ax) * t, ay + (ry - ay) * t, i == n ? 2.5f : 1.4f, line, s + 50); }
    ln(ax, ay, lx, ly, 2.5f, warm, 170); ln(ax, ay, mx, my, 2.5f, ink, 170); ln(ax, ay, rx, ry, 2.5f, warm, 150); for (i = -3; i <= 3; i++) ln(ax, 0, ax, ay, (float)(8 - abs(i) * 2), ink, 14);
}
static void tunnel(void) {                                           /* a way of squares into the light */
    int x, y; for (y = 0; y < H; y++) for (x = 0; x < W; x++) { float u = (float)(x - W / 2) / H / 1.5f, v = (float)(y - H / 2) / H, a = u < 0 ? -u : u, b = v < 0 ? -v : v, m = a > b ? a : b, z, s, f, g; int t, on; if (m < .004f) m = .004f; z = .5f / m; s = (a > b ? v : u) / m * 3; f = z * 2.2f; f -= (int)f; g = s + 8; g -= (int)g; if (g > .5f) g = 1 - g; if (f > .5f) f = 1 - f;
        on = f < .012f + .012f * z || g < .010f + .006f * z; t = (int)(150 * (m > .5f ? 1 : m * 2)) + 40; if (z > 11) { J.px[(size_t)y * W + x] = blend(back, ink, 96); continue; } { int glow = (int)(z * z * .8f); J.px[(size_t)y * W + x] = blend(blend(back, a > b ? line : warm, on ? (a > b ? t : t * 6 / 10) : 12), warm, glow > 84 ? 84 : glow); } }
}
static void circuit(void) {                                          /* a board: ways of copper from one chip */
    int g = H / 54, cw = W / g + 1, ch = H / g + 1, i, k, x, y; u8 *used = calloc(cw * ch, 1); u32 s = 6502, base = blend(back, line, 16); if (!used) return; for (i = 0; i < W * H; i++) J.px[i] = base;
    { int hx = 7, hy = 7, mx = cw / 2, my = ch / 2; for (y = my - hy; y <= my + hy; y++) for (x = mx - hx; x <= mx + hx; x++) used[y * cw + x] = 1;
      for (k = 0; k < 900; k++) { static const int dx[] = { 1, 1, 0, -1, -1, -1, 0, 1 }, dy[] = { 0, 1, 1, 1, 0, -1, -1, -1 }; int d, n = 0, px, py, leg = 0, from = k < 4 * 2 * (hx - 1) + 4, hot; u32 c;
        if (from) { int q = k / 4, o = q - hx + 1, side = k & 3; d = side * 2; if (o >= hx) continue; x = side == 0 ? mx + hx : side == 2 ? mx - hx : mx + o; y = side == 1 ? my + hy : side == 3 ? my - hy : my + o; } else { x = rnd(&s) % cw; y = rnd(&s) % ch; d = (rnd(&s) & 3) * 2; if (used[y * cw + x]) continue; }
        hot = from ? k % 5 == 0 : rnd(&s) % 9 == 0; c = hot ? warm : line; px = x; py = y; used[y * cw + x] = 1;
        for (i = 0; i < 70; i++) { int e = d, nx, ny, tr; if (leg-- <= 0 && i) { leg = 3 + rnd(&s) % 9; e = d & 1 ? (d + (rnd(&s) & 1 ? 1 : 7)) & 7 : rnd(&s) & 1 ? (d + (rnd(&s) & 1 ? 1 : 7)) & 7 : d; } for (tr = 0; tr < 3; tr++) { int t = (e + (tr == 1 ? 1 : tr == 2 ? 7 : 0)) & 7; nx = x + dx[t]; ny = y + dy[t]; if (nx < 0 || ny < 0 || nx >= cw || ny >= ch) { tr = 3; break; } if (!used[ny * cw + nx] && !((t & 1) && used[y * cw + nx] && used[ny * cw + x])) { e = t; break; } } if (tr >= 3) break;
          d = e; ln(x * g, y * g, nx * g, ny * g, H / 420.f, c, hot ? 110 : 105); x = nx; y = ny; used[y * cw + x] = 1; n++; }
        if (n || !from) { int r = H / 200 + 1, a, b; for (i = from; i < 2; i++) for (b = -r; b <= r; b++) for (a = -r; a <= r; a++) { int q = a * a + b * b; if (q <= r * r) dot((i ? x : px) * g + a, (i ? y : py) * g + b, q * 3 > r * r ? blend(back, hot ? ink : line, hot ? 130 : 150) : base, 256); } } }
      { int x0 = (mx - hx) * g + g / 3, x1 = (mx + hx) * g - g / 3, y0 = (my - hy) * g + g / 3, y1 = (my + hy) * g - g / 3; for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) dot(x, y, blend(back, warm, 14), 256); ln(x0, y0, x1, y0, 2, warm, 130); ln(x0, y1, x1, y1, 2, warm, 130); ln(x0, y0, x0, y1, 2, warm, 130); ln(x1, y0, x1, y1, 2, warm, 130); sun(mx * g, my * g, 4 * g, my * g + 4 * g, 1); } }
    free(used);
}
static const struct { const char *name; void (*paint)(void); } own[] = { { "sunset", sunset }, { "highway", highway }, { "city", city }, { "peaks", peaks }, { "ocean", ocean }, { "pyramid", pyramid }, { "planet", planet }, { "tunnel", tunnel }, { "circuit", circuit }, { "dunes", dunes }, { "contours", contours }, { "stars", milkyway } }; enum { OWN = sizeof own / sizeof *own };
static void paint(int which) { int i; for (i = 0; i < 1024; i++) wave[i] = (float)sin(i * 6.283185307 / 1024); back = J.c[C_BACK]; ink = J.c[C_TEXT]; warm = J.c[C_GW]; line = J.c[C_LINE]; W = J.w; H = J.h; own[which].paint(); }
/* ---- a picture: as large as the screen, cut at the sides or at the top and bottom, and dark (or, with a light theme, pale) enough ---- */
static int picture(void) {
    int i, n = J.w * J.h, light = lum(J.c[C_BACK]) > 128, k; u64 sum = 0; u32 *o = J.px; if (!image_cover(J.d, (int)J.n, J.w, J.h, o)) return 0;
    for (i = 0; i < n; i += 8) sum += light ? 255 - lum(o[i]) : lum(o[i]); k = (int)(sum / ((n + 7) / 8)); k = k < 1 ? 256 : 44 * 256 / k; if (k > 210) k = 210; if (k < 40) k = 40;          /* on average as bright as 44 of 255 */
    for (i = 0; i < n; i++) o[i] = blend(light ? 0xffffff : 0, o[i], k); return 1;
}
/* after the picture comes a second one, much closer to the background: for behind windows that are full of text */
static int deeper(void) { size_t i, n = (size_t)J.w * J.h; u32 *o = J.px, b = J.c[C_BACK], was = ~0u, now_ = 0; for (i = 0; i < n; i++) { if (o[i] != was) was = o[i], now_ = blend(b, was, 84); o[n + i] = now_; } return 1; }
static int work(void *a) { int i; for (i = 0; i < OWN; i++) if (!strcmp(J.name, own[i].name)) { paint(i); return deeper(); } return picture() && deeper(); }

/* ---- which one ---- */
static int is_own(const char *n) { int i; for (i = 0; i < OWN; i++) if (!strcmp(n, own[i].name)) return 1; return 0; }
static int is_pic(const char *n) { const char *d = strrchr(n, '.'); return d && (!stricmp(d, ".png") || !stricmp(d, ".jpg") || !stricmp(d, ".jpeg") || !stricmp(d, ".webp") || !stricmp(d, ".bmp") || !stricmp(d, ".gif")); }
static void drop(void) { free(wall_px); wall_px = 0; invalidate(); }
/* Each of two screens beside each other has its own (screen.c exchanges wall_px and the rest). wall_n: what it was made for; serial counts up with every other picture or theme */
extern int wall_n; static int serial = 1, made; static void begin(void) { serial++; } static int none(void) { return !strcmp(want, "off") || sys.safemode || sys.installer; }
static void start_(void) {                                           /* for the screen that sys tells about now, when it needs one */
    int i; if (wall_n == serial && (!wall_px || (wall_w == sys.xres && wall_h == sys.yres))) return; if (wall_px && (wall_w != sys.xres || wall_h != sys.yres || none())) drop(); if (none()) { wall_n = serial; return; }
    if (job >= 0) return; strcpy(J.name, want); J.w = sys.xres; J.h = sys.yres; J.d = 0; for (i = 0; i < C_COUNT; i++) J.c[i] = theme_rgb(i); if (!is_own(want) && !(J.d = (u8 *)read_file(want, &J.n))) { klog("wallpaper: %s is not there\n", want); wall_n = serial; return; }
    if (!(J.px = malloc((size_t)J.w * J.h * 8))) { free(J.d); wall_n = serial; return; } at = ticks_ms(); made = serial; job = spawn(work, 0); if (job < 0) { free(J.d); free(J.px); wall_n = serial; }
}
static int good;                                                      /* a new one is ready in J */
static void take_(void) { if (!J.px || made != serial || wall_n == serial || sys.xres != J.w || sys.yres != J.h) return; wall_n = serial; if (!good) { if (wall_px) drop(); return; } free(wall_px); wall_px = J.px; wall_w = J.w; wall_h = J.h; J.px = 0; invalidate(); }
static void keep(void) { if (!sys.readonly) { const char *t = strcmp(want, "off") ? want : "none"; write_file("/system/wallpaper.cfg", t, strlen(t)); } }      /* "off" is from before 1.39, when it was what one began with */
const char *wall_name(void) { const char *s = strrchr(want, '/'); return s ? s + 1 : want; }
void wall_tick(void) {                                               /* from getkey() */
    static char theme[16]; if (sys.safemode || sys.installer || screen_hold || locked) return;
    if (!ready) { char *t = read_file("/system/wallpaper.cfg", 0); ready = 1; if (t) { char *z = strpbrk(t, "\r\n"); if (z) *z = 0; if (*t && strcmp(t, "off")) snprintf(want, sizeof want, "%s", strcmp(t, "none") ? t : "off"); free(t); } strcpy(theme, sys.theme); begin(); }
    if (strcmp(theme, sys.theme)) { strcpy(theme, sys.theme); begin(); }
    if (job >= 0 && task_done(job)) {
        good = task_join(job) == 1; job = -1; free(J.d); J.d = 0; if (made == serial) { if (good) klog("wallpaper: %s, %d ms\n", J.name, (int)(ticks_ms() - at)); else klog("wallpaper: %s cannot be shown\n", J.name), set_status(C_BAD, "%s is not a picture that sildenOS can show", wall_name()); }
        take_(); side_paint(take_); free(J.px); J.px = 0; if (made == serial) redraw();
    }
    if (job < 0) { start_(); if (job < 0) side_paint(start_); }
}
int wall_set(const char *n) { char a[300]; if (!strcmp(n, "off") || is_own(n)) snprintf(want, sizeof want, "%s", n); else { char p[512]; abs_path(p, n); if (exists(p) != 1) { snprintf(p, sizeof p, DIR "/%s", n); if (exists(p) != 1) return 0; } if (strlen(p) > 290) return 0; strcpy(a, p); strcpy(want, a); } ready = 1; keep(); begin(); return 1; }
/* the one after or before: off, the own ones, the pictures in the folder */
void wall_next(int d) {
    Entry *e = 0; int n = list_dir(DIR, &e), i, k = 0, now_ = -1, m; char (*l)[300] = malloc((OWN + 1 + (n > 0 ? n : 0)) * 300); if (!l) { if (n >= 0) free(e); return; }
    strcpy(l[k++], "off"); for (i = 0; i < OWN; i++) strcpy(l[k++], own[i].name); for (i = 0; i < n; i++) if (!e[i].dir && is_pic(e[i].name)) snprintf(l[k++], 300, DIR "/%s", e[i].name);
    for (i = 0; i < k; i++) if (!stricmp(l[i], want)) now_ = i; m = now_ < 0 ? (d > 0 ? 1 : k - 1) : (now_ + d + k) % k; wall_set(l[m]); if (n >= 0) free(e); free(l); set_status(C_TEXT, "Wallpaper: %s", wall_name());
}
int c_wallpaper(int c, char **v) {
    int i; if (c > 1 && (!strcmp(v[1], "next") || !strcmp(v[1], "back"))) { wall_next(v[1][0] == 'n' ? 1 : -1); return 0; }
    if (c > 1) { if (wall_set(v[1])) return 0; printf("%s: there is no such picture\n", v[1]); return 1; }
    printf("The wallpaper is " T_HI "%s" T_TEXT ".\nwallpaper", wall_name()); for (i = 0; i < OWN; i++) printf(" %s%s", i ? "| " : "", own[i].name); printf(" | <picture> | off | next\n" T_SUB "Start+Shift+W takes the next one. Pictures in " DIR " take part." T_TEXT "\n"); return 0;
}
