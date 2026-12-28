/* src/kernel/edid.c: a 5120x1440 monitor with 240 pictures a second (DisplayID), one over HDMI, a 1920x1080 one with 144, a TV, and 300000 damaged ones.
 * gcc -w -O1 -fsanitize=address,undefined -Isrc/kernel -o /tmp/ed tests/host/edid_test.c && /tmp/ed */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef long long i64;
#define EDID_TEST
#include "../../src/kernel/edid.c"
static u8 e[512];
static void dtd(u8 *t, int khz, int w, int W, int h, int H, int hf, int hs, int vf, int vs) { khz /= 10; t[0] = khz; t[1] = khz >> 8; W -= w; H -= h; t[2] = w; t[3] = W; t[4] = w >> 8 << 4 | W >> 8; t[5] = h; t[6] = H; t[7] = h >> 8 << 4 | H >> 8; t[8] = hf; t[9] = hs; t[10] = vf << 4 | vs & 15; t[11] = hf >> 8 << 6 | hs >> 8 << 4 | vf >> 4 << 2 | vs >> 4; t[17] = 0x1E; }
static void did(u8 *t, int khz, int unit, int first, int w, int W, int h, int H, int hf, int hs, int vf, int vs) { int k = khz / unit - 1, i, v[8] = { w - 1, W - w - 1, (hf - 1) | 0x8000, hs - 1, h - 1, H - h - 1, vf - 1, vs - 1 }; t[0] = k; t[1] = k >> 8; t[2] = k >> 16; t[3] = first << 7; for (i = 0; i < 8; i++) t[4 + i * 2] = v[i], t[5 + i * 2] = v[i] >> 8; }
static void base(int ext) { static const u8 h[] = { 0, 255, 255, 255, 255, 255, 255, 0 }; int i; memset(e, 0, sizeof e); memcpy(e, h, 8); e[18] = 1; e[19] = 4; for (i = 38; i < 54; i++) e[i] = 1; e[126] = ext; }
static void sums(void) { int b, i; for (b = 0; b < 4; b++) { u8 s = 0; for (i = 0; i < 127; i++) s += e[b * 128 + i]; e[b * 128 + 127] = -s; } }
static int has(MonMode *m, int n, int w, int h, int hz) { int i; for (i = 0; i < n; i++) if (m[i].w == w && m[i].h == h && abs(m[i].hz - hz) < 6) return i + 1; return 0; }
int main(void) {
    MonMode m[64]; int n, w, h, i, k; setvbuf(stdout, 0, _IONBF, 0); static const int fw[] = { 640, 480, 800, 600, 1024, 768, 1920, 1080, 2560, 1440, 3840, 1080, 5120, 1440 }, fw2[] = { 640, 480, 1024, 768, 1280, 1024, 1920, 1080, 3840, 2160, 2560, 1440, 3840, 1080 }, fw3[] = { 640, 480, 1024, 768, 1920, 1080, 2560, 1440, 3840, 2160 };
    /* the wide one over DisplayPort: a half mode first, because the old way of writing them ends at 4095; the rest in DisplayID 2.0 */
    base(2); dtd(e + 54, 266500, 3840, 4000, 1080, 1111, 48, 32, 3, 10); e[72 + 3] = 0xFD; e[72 + 5] = 48; e[72 + 6] = 240; e[90 + 3] = 0xFC; strcpy((char *)e + 95, "LC49G95T\n");
    e[128] = 2; e[129] = 3; e[130] = 8; e[132] = 0x43; e[133] = 0x90; e[134] = 4; e[135] = 63; e[256] = 0x70; e[257] = 0x20; e[258] = 63; e[261] = 0x22; e[263] = 60; did(e + 264, 969000, 1, 0, 5120, 5280, 1440, 1529, 48, 32, 3, 10); did(e + 284, 2059000, 1, 1, 5120, 5280, 1440, 1625, 48, 32, 3, 10); did(e + 304, 469000, 1, 0, 5120, 5280, 1440, 1481, 48, 32, 3, 10); sums();
    n = edid_modes(e, 384, m, 64); for (i = 0; i < n; i++) printf("  %dx%d %d.%d Hz, %d kHz%s\n", m[i].w, m[i].h, m[i].hz / 10, m[i].hz % 10, m[i].khz, m[i].first ? ", preferred" : "");
    assert(m[0].w == 5120 && m[0].h == 1440 && m[0].hz == 2400 && has(m, n, 5120, 1440, 1200) == 2 && has(m, n, 5120, 1440, 600) == 3 && has(m, n, 3840, 1080, 600) == 4 && has(m, n, 1920, 1080, 1200) && has(m, n, 1920, 1080, 600) && has(m, n, 1280, 720, 600)); assert(edid_native(e, 384, &w, &h) && w == 5120 && h == 1440 && edid_fastest(e, 384) == 240);
    i = has(m, n, 1920, 1080, 600) - 1; assert(m[i].khz == 148500 && m[i].W == 2200 && m[i].H == 1125); assert(edid_pick(fw, 7, w, h) == 6 && edid_pick(fw2, 7, w, h) == 6 && edid_pick(fw3, 5, w, h) == 3); puts("ok   a 5120x1440 monitor with 240 Hz: all its modes, and the best of what the firmware has");
    assert(edid_modes(e, 128, m, 64) == 1 && edid_native(e, 128, &w, &h) && w == 3840); puts("ok   the firmware hands over the first part only");
    /* over HDMI: DisplayID timing inside of CTA-861 */
    base(1); dtd(e + 54, 266500, 3840, 4000, 1080, 1111, 48, 32, 3, 10); e[128] = 2; e[130] = 27; e[132] = 0xF6; e[133] = 0x22; did(e + 135, 469000, 1, 0, 5120, 5280, 1440, 1481, 48, 32, 3, 10); sums(); assert(edid_native(e, 256, &w, &h) && w == 5120 && h == 1440); puts("ok   the same over HDMI");
    /* 1920x1080 with 144 in the old way of DisplayID, standard timings */
    base(1); dtd(e + 54, 148500, 1920, 2200, 1080, 1125, 88, 44, 4, 5); e[36] = 9; e[38] = 129; e[39] = 128 | 0; e[128] = 0x70; e[129] = 0x13; e[130] = 23; e[133] = 3; e[135] = 20; did(e + 136, 325670, 10, 0, 1920, 2000, 1080, 1130, 8, 32, 36, 8); sums(); n = edid_modes(e, 256, m, 64); assert(has(m, n, 1920, 1080, 1441) == 1 && has(m, n, 1920, 1080, 600) == 2 && has(m, n, 1280, 1024, 750) && has(m, n, 1280, 1024, 600) && has(m, n, 1024, 768, 600)); assert(edid_native(e, 256, &w, &h) && w == 1920 && h == 1080); puts("ok   a 1920x1080 monitor with 144 Hz");
    /* a TV: 4096x2160 is not what it is made for */
    base(1); dtd(e + 54, 594000, 3840, 4400, 2160, 2250, 176, 88, 8, 10); e[128] = 2; e[130] = 7; e[132] = 0x42; e[133] = 102; e[134] = 97; sums(); n = edid_modes(e, 256, m, 64); assert(has(m, n, 4096, 2160, 600) == 1 && edid_native(e, 256, &w, &h) && w == 3840); e[200]++; assert(!has(m, edid_modes(e, 256, m, 64), 4096, 2160, 600)); puts("ok   a TV; a damaged part is left out");
    srand(5); for (i = 0; i < 300000; i++) { int z = (rand() % 4 + 1) * 128; u8 *x = malloc(z); for (k = 0; k < z; k++) x[k] = rand(); if (i & 1) { x[0] = x[7] = 0; x[1] = 255; x[126] = rand() % 5; for (k = 1; k < z / 128; k++) { u8 *b = x + k * 128, s = 0; int j; b[0] = i & 2 ? 2 : 0x70; if (b[0] == 0x70 && i & 4) b[5] = i & 8 ? 3 : 0x22; for (j = 0; j < 127; j++) s += b[j]; b[127] = -s; } } n = edid_modes(x, z, m, 64); assert(n >= 0 && n <= 64); edid_native(x, z, &w, &h); edid_fastest(x, z); free(x); }
    puts("ok   300000 damaged ones\nALL PASSED"); return 0;
}
