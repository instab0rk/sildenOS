/* Raw pixels with blit(), computed by all processor threads together: parallel() calls row() once for every line.
 * Any key stops it; it then says how many pictures a second were made. */
#include "silden.h"

typedef struct { int w, h, t, *wave; u32 *b, *pal; } Job;

static void row(void *arg, int y) {
    Job *j = arg; u32 *p = j->b + y * j->w; int x, t = j->t, a = j->wave[y * 2 + t & 255];
    for (x = 0; x < j->w; x++) p[x] = j->pal[j->wave[x + t & 255] + a + j->wave[(x + y) / 2 - t & 255] & 255];
}

int main(int argc, char **argv) {
    int w = 640, h = 400, i, n = 0, px = (os()->xres - w) / 2, py = (os()->yres - h) / 2, wave[256]; Key k; Job j;
    u32 *b = malloc(w * h * 4), pal[256], c = theme_rgb(C_TEXT); u64 t0 = ticks_ms();
    for (i = 0; i < 256; i++) {
        double f = (sin(i * 6.2831853 / 256) + 1) / 2;
        wave[i] = (int)(f * 127);
        pal[i] = (u32)((c >> 16 & 255) * f) << 16 | (u32)((c >> 8 & 255) * f) << 8 | (u32)((c & 255) * f);
    }
    j.w = w; j.h = h; j.t = 0; j.wave = wave; j.b = b; j.pal = pal;
    do {
        parallel(row, &j, h);
        blit(px, py, w, h, b);
        j.t += 3; n++; k = getkey(10);
    } while (!k.ch && !k.key);
    free(b);
    printf("%d pictures a second, with %d processor threads\n", (int)(n * 1000 / (ticks_ms() - t0 + 1)), cores());
    return 0;
}
