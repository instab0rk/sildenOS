/* Draws the wallpapers of src/kernel/wall.c on this PC, to look at them:
 *   awk '/^static u32 blend/{p=1} /^.. ---- a picture/{p=0} p' src/kernel/wall.c > part.h; gcc -w -O1 -DWALL='"'$PWD'/part.h"' -o t tests/host/wall_test.c -lm && ./t <folder> [w h] [light]
 * makes <name>.ppm for each */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef long long i64;
enum { C_BACK, C_TEXT, C_GW, C_LINE, C_HI, C_COUNT };
static struct { char name[300]; u8 *d; size_t n; int w, h; u32 *px, c[C_COUNT]; } J;
#include WALL
int main(int c, char **v) {
    static const u32 dark[] = { 0x0c0700, 0xffb000, 0xff7a18, 0x8a5a10, 0xfff0c0 }, pale[] = { 0xf4efe2, 0x2b2620, 0xb4521e, 0xb9ad94, 0x000000 }; int i, k, bad = 0; char p[400];
    J.w = c > 3 ? atoi(v[2]) : 1920; J.h = c > 3 ? atoi(v[3]) : 1080; memcpy(J.c, c > 4 ? pale : dark, sizeof J.c); J.px = malloc((size_t)J.w * J.h * 4 + 64);
    for (i = 0; i < OWN; i++) { clock_t t = clock(); FILE *f; memset(J.px + (size_t)J.w * J.h, 0x5a, 64); memset(J.px, 0x5a, (size_t)J.w * J.h * 4); paint(i); for (k = 0; k < 16; k++) bad |= J.px[(size_t)J.w * J.h + k] != 0x5a5a5a5a; for (k = 0; k < J.w * J.h; k++) bad |= J.px[k] == 0x5a5a5a5a;
        { double s = 0; for (k = 0; k < J.w * J.h; k++) s += lum(J.px[k]); printf("%-9s %4d ms  brightness %.0f\n", own[i].name, (int)((clock() - t) * 1000 / CLOCKS_PER_SEC), s / J.w / J.h); }
        snprintf(p, 400, "%s/%s.ppm", v[1], own[i].name); if (!(f = fopen(p, "wb"))) return 1; fprintf(f, "P6 %d %d 255\n", J.w, J.h); for (k = 0; k < J.w * J.h; k++) { u8 b[3] = { J.px[k] >> 16, J.px[k] >> 8, J.px[k] }; fwrite(b, 3, 1, f); } fclose(f); }
    printf(bad ? "FAILED: written outside, or not everywhere\n" : "ALL PASSED\n"); return bad;
}
