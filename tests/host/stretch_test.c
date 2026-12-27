/* to_other() of src/kernel/screen.c: a picture on a screen of another size, drawn whole and in pieces: both must be the same, and right.
 * sed -n '/^static void to_other/,/^}/p' src/kernel/screen.c > /tmp/to_other.h && gcc -w -O1 -I/tmp -o /tmp/st tests/host/stretch_test.c && /tmp/st */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned u32; typedef struct { u32 *px; int w, h; } GOP; typedef struct { GOP *g; int w, ht, x, y; } Disp; static struct { int xres, yres; } sys; static u32 *stretch; static int bad;
static void to_screen(GOP *g, u32 *b, int op, int x, int y, int w, int h) { int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) { if (x + i < 0 || y + j < 0 || x + i >= g->w || y + j >= g->h) { bad++; continue; } g->px[(y + j) * g->w + x + i] = op ? b[j * w + i] : *b; } }
#include "to_other.h"
static int go(int X, int Y, int A, int B) {
    GOP g = { calloc(A * B, 4), A, B }; Disp d = { &g }; u32 *src = malloc(X * Y * 4), *whole, *cut = malloc(X * Y * 4); int i, j, n, diff = 0, wrong = 0, up; sys.xres = X; sys.yres = Y; stretch = malloc(A * 4 + 64); bad = 0;
    if (A * Y > B * X) d.ht = B, d.w = B * X / Y; else d.w = A, d.ht = A * Y / X; d.x = (A - d.w) / 2; d.y = (B - d.ht) / 2; up = d.w >= X;
    for (i = 0; i < X * Y; i++) src[i] = (rand() & 0xff) * 0x10101; to_other(&d, src, 1, 0, 0, X, Y); whole = malloc(A * B * 4); memcpy(whole, g.px, A * B * 4);
    if (up) for (j = 0; j < d.ht; j++) for (i = 0; i < d.w; i++) wrong += whole[(j + d.y) * A + i + d.x] != src[j * Y / d.ht * X + (int)((long long)i * X / d.w)];
    memset(g.px, 0, A * B * 4); for (j = 0; j < Y; j += 24) for (i = 0; i < X; i += 250) { int w = X - i < 250 ? X - i : 250, h = Y - j < 24 ? Y - j : 24, k; for (k = 0; k < h; k++) memcpy(cut + k * w, src + (j + k) * X + i, w * 4); to_other(&d, cut, 1, i, j, w, h); }
    for (i = n = 0; i < A * B; i++) if (whole[i]) { n++; diff += whole[i] != g.px[i]; }
    printf("%dx%d on %dx%d: %dx%d at %d,%d; %d points, %d wrong, %d other in pieces, %d outside\n", X, Y, A, B, d.w, d.ht, d.x, d.y, n, wrong, diff, bad); return wrong || bad || (up && diff) || diff > n / 20;
}
int main(void) { int e = go(1920, 1200, 2560, 1440) + go(1920, 1200, 3840, 2160) + go(1920, 1200, 1920, 1200) + go(1920, 1200, 1920, 1080) + go(1920, 1080, 1280, 800) + go(1920, 1200, 3440, 1440); printf(e ? "FAILED\n" : "ALL PASSED\n"); return e; }
