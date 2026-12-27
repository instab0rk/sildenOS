/* The start-up jingle: 4.4 seconds of a synthesizer of the eighties, worked out here from nothing but numbers. The warm, hopeful kind that greeted people at their
 * PC twenty years later, but a tune of its own: G, A and home to D, strings that swell, a tune that climbs, a fill on the drums, and bells of glass on top.
 * It can be built alone and listened to: tests/host/jingle_test.c. When it plays: audio.c */
#ifndef JINGLE_TEST
#include "kernel.h"
#endif
enum { HZ = 48000, STEP = 6000, NOTES = 16, LEN = 211200 };                     /* STEP: a sixteenth, in frames */
int jingle_length(void) { return LEN; }
static float pitch(int n) { static const float f[12] = { 8.1758f, 8.6620f, 9.1770f, 9.7227f, 10.3009f, 10.9134f, 11.5623f, 12.2499f, 12.9783f, 13.7500f, 14.5676f, 15.4339f }; float v = f[n % 12]; for (n /= 12; n > 0; n--) v *= 2; return v / HZ; }
/* one note into l and r. kind 0 saw, 1 square, 2 narrow pulse; two of them a little out of tune. cut: how open the filter is at first (0 to 1), and how it closes */
static int swell = 96;                                           /* how long a note takes to be there, in frames */
static void note(float *l, float *r, int at, int len, int n, int kind, float loud, float pan, float cut, float close, float fade) {
    float f = pitch(n), a = 0, b = .37f, y1 = 0, y2 = 0, z1 = 0, z2 = 0, e = 1, c = cut, shut = cut * .3f; int i, k;
    for (i = 0; i < len && at + i < LEN; i++) {
        float u, v, g = (i < swell ? i / (float)swell : 1) * (len - i < 4800 && swell > 96 ? (len - i) / 4800.f : len - i < 480 ? (len - i) / 480.f : 1);
        a += f * 1.003f; if (a >= 1) a -= 1; b += f * .997f; if (b >= 1) b -= 1;
        if (kind == 0) u = a * 2 - 1, v = b * 2 - 1; else { float w = kind == 1 ? .5f : .25f; u = a < w ? .8f : -.8f; v = b < w ? .8f : -.8f; }
        y1 += c * (u - y1); y2 += c * (y1 - y2); z1 += c * (v - z1); z2 += c * (z1 - z2); g *= e * loud; e *= fade; c = shut + (c - shut) * close; k = at + i;
        l[k] += (y2 * .7f + z2 * .3f) * g * (1 - pan); r[k] += (y2 * .3f + z2 * .7f) * g * (1 + pan);
    }
}
/* a bell: a round wave with two higher ones that fade sooner */
static float round_(float p) { float s = p < .5f ? p * 4 - 1 : 3 - p * 4; return s * (1.5f - .5f * s * s); }
static void bell(float *l, float *r, int at, int len, int n, float loud, float pan) {
    float f = pitch(n), a = .25f, b = .25f, c = .25f, e = loud, e2 = loud * .45f, e3 = loud * .30f; int i;
    for (i = 0; i < len && at + i < LEN; i++) { float g = i < 72 ? i / 72.f : len - i < 960 ? (len - i) / 960.f : 1, u = (round_(a) * e + round_(b) * e2 + round_(c) * e3) * g; a += f; if (a >= 1) a -= 1; b += f * 2.002f; if (b >= 1) b -= 1; c += f * 5.01f; if (c >= 1) c -= 1; e *= .99995f; e2 *= .99988f; e3 *= .9994f; l[at + i] += u * (1 - pan); r[at + i] += u * (1 + pan); }
}
static void tom(float *l, float *r, int at, float hz, float pan) { float f = hz * 1.7f / HZ, p = .25f, e = .55f; int i; for (i = 0; i < 9000 && at + i < LEN; i++) { float s = round_(p) * (i < 48 ? i / 48.f : 1) * e; p += f; if (p >= 1) p -= 1; f = hz / HZ + (f - hz / HZ) * .9993f; e *= .9997f; l[at + i] += s * (1 - pan); r[at + i] += s * (1 + pan); } }
static u32 seed; static float hiss(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float)(int)seed / 2147483648.f; }
static void kick(float *l, float *r, int at) { float f = 150.f / HZ, p = 0, e = .55f; int i; for (i = 0; i < 9000 && at + i < LEN; i++) { float s = p < .5f ? p * 4 - 1 : 3 - p * 4, g = i < 48 ? i / 48.f : 1; s = s * (1.5f - .5f * s * s); p += f; if (p >= 1) p -= 1; f = 46.f / HZ + (f - 46.f / HZ) * .9992f; e *= .99965f; l[at + i] += s * e * g; r[at + i] += s * e * g; } }
static void noise(float *l, float *r, int at, int len, float loud, float low, float fade) {      /* low: how much of the deep part is taken away */
    float e = loud, h = 0, g = 0; int i; for (i = 0; i < len && at + i < LEN; i++) { float x = hiss(), y = hiss(), k = i < 48 ? i / 48.f : 1; h += low * (x - h); g += low * (y - g); l[at + i] += (x - h) * e * k; r[at + i] += (y - g) * e * k; e *= fade; }
}
/* LEN frames of two channels into out; 0 no memory */
int jingle_make(i16 *out) {
    static const u8 chord[3][5] = { { 55, 59, 62, 66, 69 }, { 57, 61, 64, 66, 71 }, { 50, 57, 62, 66, 69 } }, bass[3] = { 31, 33, 38 };      /* G with a seventh and ninth, A with a sixth and ninth, D */
    static const u8 tune[NOTES] = { 0, 0, 74, 0, 78, 0, 81, 0,  83, 0, 0, 81, 0, 0, 85, 0 }, glass[8] = { 98, 93, 90, 93, 88, 90, 86, 81 };
    float *l = calloc(LEN * 2, 4), *r = l + LEN, most = 0; int i, k, end = NOTES * STEP; if (!l) return 0; seed = 0x80C64;
    for (k = 0; k < 2; k++) { swell = k ? 9600 : 30000; for (i = 0; i < 5; i++) note(l, r, k * 8 * STEP, 8 * STEP + 4800, chord[k][i], 0, .20f, i & 1 ? .6f : -.6f, k ? .30f : .16f, 1, 1); swell = 4000; note(l, r, k * 8 * STEP, 8 * STEP, bass[k], 0, .36f, 0, .16f, .99998f, 1); }      /* the strings */
    swell = 96;
    for (i = 4; i < NOTES; i++) note(l, r, i * STEP, STEP * 3 / 2, chord[i / 8][(i * 2 + i / 4) % 5] + 12, 1, .05f + i * .007f, i & 1 ? .7f : -.7f, .20f + i * .02f, .9998f, .9998f);      /* small steps between them, louder and louder */
    for (i = 0; i < NOTES; i++) if (tune[i]) { for (k = i + 1; k < NOTES && !tune[k]; k++); note(l, r, i * STEP, (k - i) * STEP + 2400, tune[i], 2, .24f, 0, .45f, .99996f, .99997f); bell(l, r, i * STEP, 30000, tune[i], .26f, 0); }
    for (i = 8; i < 14; i += 2) kick(l, r, i * STEP); noise(l, r, 12 * STEP, 9000, .22f, .12f, .9995f); for (i = 0; i < 4; i++) tom(l, r, 14 * STEP + i * STEP / 2, 196.f - i * 32, .6f - i * .4f);      /* the fill */
    { float e = 0; for (i = 10 * STEP; i < end; i++) { float x = hiss() * e; e += .12f / (end - 10 * STEP); l[i] += x; r[i] += hiss() * e; } }                                          /* a wind that rises */
    kick(l, r, end); noise(l, r, end, 90000, .22f, .4f, .99995f); swell = 600; note(l, r, end, 100000, 26, 0, .30f, 0, .20f, .99997f, .99998f); note(l, r, end, 100000, 38, 0, .32f, 0, .24f, .99997f, .99998f);
    for (i = 0; i < 5; i++) note(l, r, end, 104000, chord[2][i] + 12, 0, .24f, i & 1 ? .7f : -.7f, .50f, .99997f, .99998f); swell = 96;
    note(l, r, end, 90000, 86, 2, .26f, 0, .5f, .99997f, .99997f); bell(l, r, end, 100000, 86, .34f, 0); for (i = 0; i < 8; i++) bell(l, r, end + (i + 1) * STEP * 2 / 3, 40000, glass[i], .20f - i * .012f, i & 1 ? .8f : -.8f);      /* home */
    for (i = STEP * 3; i < LEN; i++) { float a = l[i], b = r[i]; l[i] = a + r[i - STEP * 3] * .30f; r[i] = b + l[i - STEP * 3] * .30f; }      /* the echo */
    for (k = 0; k < 2; k++) { float *p = k ? r : l, lo = 0; for (i = 0; i < LEN; i++) lo += .008f * (p[i] - lo), p[i] -= lo; }      /* nothing below about 60 Hz: laptop speakers only rattle there */
    for (i = 0; i < LEN; i++) { float g = LEN - i < 14400 ? (LEN - i) / 14400.f : 1; l[i] *= g; r[i] *= g; for (k = 0; k < 2; k++) { float *p = k ? r + i : l + i, x = *p * .75f; x = x > 1.5f ? 1 : x < -1.5f ? -1 : x - x * x * x * 4 / 27; *p = x; if (x > most) most = x; if (-x > most) most = -x; } }      /* loud parts are bent, not cut */
    if (most < .01f) most = 1; for (i = 0; i < LEN; i++) out[i * 2] = (i16)(l[i] / most * 21000), out[i * 2 + 1] = (i16)(r[i] / most * 21000); free(l); return 1;
}
