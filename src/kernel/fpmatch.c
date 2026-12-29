/* Are two pictures of the small fingerprint reader the same skin? Ours from the ground up; nothing here knows about the reader or the lock (fingerprint.c). A picture shows about ten ridges, too few for
 * the endings and forks that others count, so the skin itself is compared: one picture is laid over the other in every place and at every angle that is likely (as bits, ridge or valley, 64 at a time), and the
 * best places are looked at again in grey. Two strangers whose ridges run the same way fit well too, but then they fit nearly as well a little further along the ridges. So it counts by how much
 * the best place is better than all others (edge), not only how good it is (same). Test, with fingers made by a computer: tests/host/fpmatch_test.py */
#include "fpmatch.h"
#ifdef FP_HOST
#include <string.h>
#include <math.h>
#include <stdlib.h>
#else
#include "kernel.h"
#include <math.h>
#endif
enum { W = FP_W, H = FP_H, N = W * H, PAD = 28, DY = 26, DX = 32, ROT = 7, STEP = 3 };                     /* up to 32 and 26 points aside, 21 degrees to each side */
typedef unsigned long long U; typedef struct { U b[H][2], m[H][2]; signed char g[N]; } Turned;
static Turned T[2 * ROT + 1];

static void evened(const int *a, int *o, int r) {                                 /* the mean around each point, r to each side */
    static int s[(W + 1) * (H + 1)]; int x, y; memset(s, 0, sizeof s);
    for (y = 0; y < H; y++) { int q = 0; for (x = 0; x < W; x++) q += a[y * W + x], s[(y + 1) * (W + 1) + x + 1] = s[y * (W + 1) + x + 1] + q; }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) { int x0 = x < r ? 0 : x - r, y0 = y < r ? 0 : y - r, x1 = x + r + 1 > W ? W : x + r + 1, y1 = y + r + 1 > H ? H : y + r + 1; o[y * W + x] = (s[y1 * (W + 1) + x1] - s[y0 * (W + 1) + x1] - s[y1 * (W + 1) + x0] + s[y0 * (W + 1) + x0]) / ((x1 - x0) * (y1 - y0)); }
}
/* Takes the reader's own pattern out, and light and pressure: what is left is ridge (+) and valley (-) of the same strength everywhere, FP_NONE where no skin is. Returns how much is skin, in percent */
int fp_prepare(const unsigned char *raw, const unsigned char *flat, signed char *o) {
    static int a[N], b[N], c[N]; int i, n = 0; for (i = 0; i < N; i++) a[i] = ((int)raw[i] - flat[i]) * 16; evened(a, b, 1); for (i = 0; i < N; i++) a[i] = (a[i] + b[i]) / 2;
    evened(a, b, 5); for (i = 0; i < N; i++) a[i] -= b[i], c[i] = a[i] * a[i] / 16; evened(c, b, 6);
    for (i = 0; i < N; i++) { int d = (int)sqrt((double)b[i] * 16), v; if (d < 7 * 16) { o[i] = FP_NONE; continue; } v = a[i] * 48 / d; o[i] = v > 120 ? 120 : v < -120 ? -120 : v; n++; } return n * 100 / N;
}
static void bits(const signed char *g, U b[H][2], U m[H][2]) { int x, y; memset(b, 0, sizeof(U) * 2 * H); memset(m, 0, sizeof(U) * 2 * H); for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (g[y * W + x] != FP_NONE) { m[y][x >> 6] |= 1ULL << (x & 63); if (g[y * W + x] > 0) b[y][x >> 6] |= 1ULL << (x & 63); } }
static void turn(const signed char *g, double deg, signed char *o) {
    double c = cos(deg * 0.017453292519943295), s = sin(deg * 0.017453292519943295); int x, y, cc = (int)(c * 4096), ss = (int)(s * 4096);
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        int u = (x * 2 - W + 1) * cc - (y * 2 - H + 1) * ss + (W - 1) * 4096, v = (x * 2 - W + 1) * ss + (y * 2 - H + 1) * cc + (H - 1) * 4096, xi = u >> 13, yi = v >> 13, fx = u & 8191, fy = v & 8191; const signed char *p = g + yi * W + xi; o[y * W + x] = FP_NONE;
        if (xi < 0 || yi < 0 || xi >= W - 1 || yi >= H - 1 || p[0] == FP_NONE || p[1] == FP_NONE || p[W] == FP_NONE || p[W + 1] == FP_NONE) continue;
        fx >>= 5; fy >>= 5; o[y * W + x] = (signed char)(((p[0] * (256 - fx) + p[1] * fx) * (256 - fy) + (p[W] * (256 - fx) + p[W + 1] * fx) * fy) >> 16);
    }
}
static signed char probe_[N];
void fp_probe(const signed char *g) { int r; memcpy(probe_, g, N); for (r = 0; r <= 2 * ROT; r++) { turn(g, (r - ROT) * STEP, T[r].g); bits(T[r].g, T[r].b, T[r].m); } }
static unsigned char pop_[65536]; static void pops(void) { int i; if (!pop_[1]) for (i = 1; i < 65536; i++) pop_[i] = (i & 1) + pop_[i >> 1]; }
#define POP(v) (pop_[(v) & 65535] + pop_[(v) >> 16 & 65535] + pop_[(v) >> 32 & 65535] + pop_[(v) >> 48])
static int grey(const signed char *p, const signed char *t, int dx, int dy, int *n) {         /* how alike, -1000 to 1000, where p moved by dx, dy lies on t */
    int x, y, k = 0, x0 = dx > 0 ? dx : 0, x1 = dx < 0 ? W + dx : W, y0 = dy > 0 ? dy : 0, y1 = dy < 0 ? H + dy : H; long long sp = 0, st = 0, pp = 0, tt = 0, pt = 0; double d;
    for (y = y0; y < y1; y++) { const signed char *a = p + (y - dy) * W - dx, *b = t + y * W; int rp = 0, rt = 0, rpp = 0, rtt = 0, rpt = 0; for (x = x0; x < x1; x++) { int u = a[x], v = b[x]; if (u == FP_NONE || v == FP_NONE) continue; k++; rp += u; rt += v; rpp += u * u; rtt += v * v; rpt += u * v; } sp += rp; st += rt; pp += rpp; tt += rtt; pt += rpt; }
    *n = k; if (k < 200) return 0; d = ((double)pp * k - (double)sp * sp) * ((double)tt * k - (double)st * st); return d <= 0 ? 0 : (int)(1000 * ((double)pt * k - (double)sp * st) / sqrt(d));
}
/* the picture given to fp_probe() against a kept one */
void fp_compare(const signed char *t, FpHit *h) {
    enum { NX = 2 * DX + 1, NY = 2 * DY + 1, LEAST = N * 35 / 100 }; static short sc[(2 * ROT + 1) * NX * NY]; static U b[H][2], m[H][2], lb[H][4], lm[H][4]; int r, dx, dy, y, i, j, k; struct { int s, r, x, y; } best[6]; memset(best, 0, sizeof best); memset(h, 0, sizeof *h); pops(); bits(t, b, m);
    for (dx = -DX; dx <= DX; dx++) {
        for (y = 0; y < H; y++) { if (dx >= 0) { lb[y][0] = dx ? b[y][0] >> dx | b[y][1] << (64 - dx) : b[y][0]; lb[y][1] = b[y][1] >> dx; lm[y][0] = dx ? m[y][0] >> dx | m[y][1] << (64 - dx) : m[y][0]; lm[y][1] = m[y][1] >> dx; } else { lb[y][1] = b[y][1] << -dx | b[y][0] >> (64 + dx); lb[y][0] = b[y][0] << -dx; lm[y][1] = m[y][1] << -dx | m[y][0] >> (64 + dx); lm[y][0] = m[y][0] << -dx; } }
        for (r = 0; r <= 2 * ROT; r++) for (dy = -DY; dy <= DY; dy++) {
            int n = 0, e = 0, s = 0, y0 = dy > 0 ? dy : 0, y1 = dy < 0 ? H + dy : H; for (y = y0; y < y1; y++) { U *pb = T[r].b[y - dy], *pm = T[r].m[y - dy], q = pm[0] & lm[y][0], z = pm[1] & lm[y][1] & 63, d; n += POP(q); if (z) n += pop_[z]; d = (pb[0] ^ lb[y][0]) & q; e += POP(d); if (z) e += pop_[(pb[1] ^ lb[y][1]) & z]; }
            if (n >= LEAST) { s = (int)((n - 2 * e) * 100 / sqrt((double)n)); if (s < 0) s = 0; } sc[(r * NY + dy + DY) * NX + dx + DX] = (short)s;
        } }
    for (r = 0; r <= 2 * ROT; r++) for (dy = 0; dy < NY; dy++) for (dx = 0; dx < NX; dx++) {              /* the six best places, 3 points or more apart */
        int s = sc[(r * NY + dy) * NX + dx]; if (s <= best[5].s) continue; for (k = 0; k < 6; k++) if (best[k].s && abs(best[k].x - dx) < 3 && abs(best[k].y - dy) < 3) break;
        if (k < 6) { if (best[k].s >= s) continue; } else k = 5; best[k].s = s; best[k].r = r; best[k].x = dx; best[k].y = dy; while (k && best[k].s > best[k - 1].s) { __typeof__(best[0]) q = best[k]; best[k] = best[k - 1]; best[--k] = q; } }
    for (k = 0; k < 6 && best[k].s; k++) { static signed char p[N]; int n, v, a, top = 0, bx = 0, by = 0, br = 0, bn = 0;
        for (a = -1; a <= 1; a++) { turn(probe_, (best[k].r - ROT) * STEP + a * 1.5, p); for (i = -1; i <= 1; i++) for (j = -1; j <= 1; j++) { v = grey(p, t, best[k].x - DX + i, best[k].y - DY + j, &n); if (n >= LEAST && v > top) top = v, bx = best[k].x - DX + i, by = best[k].y - DY + j, br = (best[k].r - ROT) * 2 + a, bn = n; } }
        if ((int)(top * sqrt((double)bn / N)) > h->rank) { h->rank = (int)(top * sqrt((double)bn / N)); h->same = top; h->dx = bx; h->dy = by; h->turn = br * 3 / 2; h->over = bn * 100 / N; h->bits = best[k].s; } }
    for (k = r = 0; r <= 2 * ROT; r++) for (dy = 0; dy < NY; dy++) for (dx = 0; dx < NX; dx++) if (abs(dx - DX - h->dx) > 3 || abs(dy - DY - h->dy) > 3) { int s = sc[(r * NY + dy) * NX + dx]; if (s > k) k = s; } h->edge = h->bits - k;
}
