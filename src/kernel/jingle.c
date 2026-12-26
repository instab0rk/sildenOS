/* The start-up jingle: 4.4 seconds like from a synthesizer of the eighties, worked out here from nothing but numbers. A minor, F, G and home again, 136 beats a
 * minute: a quick arpeggio through a filter that opens, a bass in octaves, drums from noise, a tune on top, an echo that goes from side to side.
 * It can be built alone and listened to: tests/host/jingle_test.c. When it plays: audio.c */
#ifndef JINGLE_TEST
#include "kernel.h"
#endif
enum { HZ = 48000, STEP = 5294, NOTES = 24, LEN = 211200 };                     /* STEP: a sixteenth, in frames */
int jingle_length(void) { return LEN; }
static float pitch(int n) { static const float f[12] = { 8.1758f, 8.6620f, 9.1770f, 9.7227f, 10.3009f, 10.9134f, 11.5623f, 12.2499f, 12.9783f, 13.7500f, 14.5676f, 15.4339f }; float v = f[n % 12]; for (n /= 12; n > 0; n--) v *= 2; return v / HZ; }
/* one note into l and r. kind 0 saw, 1 square, 2 narrow pulse; two of them a little out of tune. cut: how open the filter is at first (0 to 1), and how it closes */
static void note(float *l, float *r, int at, int len, int n, int kind, float loud, float pan, float cut, float close, float fade) {
    float f = pitch(n), a = 0, b = .37f, y1 = 0, y2 = 0, z1 = 0, z2 = 0, e = 1, c = cut, shut = cut * .3f; int i, k;
    for (i = 0; i < len && at + i < LEN; i++) {
        float u, v, g = i < 96 ? i / 96.f : len - i < 480 ? (len - i) / 480.f : 1;
        a += f * 1.003f; if (a >= 1) a -= 1; b += f * .997f; if (b >= 1) b -= 1;
        if (kind == 0) u = a * 2 - 1, v = b * 2 - 1; else { float w = kind == 1 ? .5f : .25f; u = a < w ? .8f : -.8f; v = b < w ? .8f : -.8f; }
        y1 += c * (u - y1); y2 += c * (y1 - y2); z1 += c * (v - z1); z2 += c * (z1 - z2); g *= e * loud; e *= fade; c = shut + (c - shut) * close; k = at + i;
        l[k] += (y2 * .7f + z2 * .3f) * g * (1 - pan); r[k] += (y2 * .3f + z2 * .7f) * g * (1 + pan);
    }
}
static u32 seed; static float hiss(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float)(int)seed / 2147483648.f; }
static void kick(float *l, float *r, int at) { float f = 150.f / HZ, p = 0, e = .55f; int i; for (i = 0; i < 9000 && at + i < LEN; i++) { float s = p < .5f ? p * 4 - 1 : 3 - p * 4, g = i < 48 ? i / 48.f : 1; s = s * (1.5f - .5f * s * s); p += f; if (p >= 1) p -= 1; f = 46.f / HZ + (f - 46.f / HZ) * .9992f; e *= .99965f; l[at + i] += s * e * g; r[at + i] += s * e * g; } }
static void noise(float *l, float *r, int at, int len, float loud, float low, float fade) {      /* low: how much of the deep part is taken away */
    float e = loud, h = 0, g = 0; int i; for (i = 0; i < len && at + i < LEN; i++) { float x = hiss(), y = hiss(), k = i < 48 ? i / 48.f : 1; h += low * (x - h); g += low * (y - g); l[at + i] += (x - h) * e * k; r[at + i] += (y - g) * e * k; e *= fade; }
}
/* LEN frames of two channels into out; 0 no memory */
int jingle_make(i16 *out) {
    static const u8 chord[3][4] = { { 57, 60, 64, 69 }, { 53, 57, 60, 65 }, { 55, 59, 62, 67 } }, bass[3] = { 33, 29, 31 }, up[8] = { 0, 1, 2, 3, 2, 3, 1, 2 };      /* A minor, F, G */
    static const u8 tune[NOTES] = { 76, 0, 0, 72, 0, 0, 74, 76,  77, 0, 0, 76, 0, 0, 72, 0,  74, 0, 0, 71, 0, 74, 79, 80 };
    float *l = calloc(LEN * 2, 4), *r = l + LEN, most = 0; int i, k, end = NOTES * STEP; if (!l) return 0; seed = 0x80C64;
    for (i = 0; i < NOTES; i++) {
        int c = i / 8, at = i * STEP; note(l, r, at, STEP * 3 / 2, chord[c][up[i % 8]] + 12, 0, .42f, i & 1 ? .5f : -.5f, .28f + i * .014f, .99985f, .99985f);
        note(l, r, at, STEP - 200, bass[c] + (i & 1 ? 12 : 0), 0, .46f, 0, .20f, .9997f, .9999f);
        if (tune[i]) { for (k = i + 1; k < NOTES && !tune[k]; k++); note(l, r, at, (k - i) * STEP, tune[i], 2, .36f, 0, .55f, .99995f, .99996f); }
        if (i % 4 == 0) kick(l, r, at); if (i % 8 == 4) noise(l, r, at, 9000, .34f, .12f, .9995f); noise(l, r, at, 1500, i % 4 == 2 ? .10f : .05f, .6f, .997f);
    }
    for (i = 20; i < NOTES; i++) noise(l, r, i * STEP, 3000, .10f + (i - 20) * .05f, .12f, .999f);                                   /* the roll into the end */
    kick(l, r, end); noise(l, r, end, 60000, .20f, .35f, .99994f); note(l, r, end, 72000, 33, 0, .36f, 0, .22f, .99993f, .99997f); note(l, r, end, 72000, 45, 0, .34f, 0, .26f, .99993f, .99997f);
    for (i = 0; i < 4; i++) note(l, r, end, 74000, chord[0][i] + 12, 0, .30f, i & 1 ? .6f : -.6f, .50f, .99995f, .99996f);
    note(l, r, end, 72000, 81, 2, .32f, 0, .55f, .99996f, .99996f); for (i = 0; i < 6; i++) note(l, r, end + STEP * (i + 1), STEP / 2, (i % 3 == 0 ? 93 : i % 3 == 1 ? 88 : 84), 1, .20f, i & 1 ? .8f : -.8f, .6f, .9999f, .9999f);      /* and a computer that answers */
    for (i = STEP * 3; i < LEN; i++) { float a = l[i], b = r[i]; l[i] = a + r[i - STEP * 3] * .30f; r[i] = b + l[i - STEP * 3] * .30f; }      /* the echo */
    for (k = 0; k < 2; k++) { float *p = k ? r : l, lo = 0; for (i = 0; i < LEN; i++) lo += .008f * (p[i] - lo), p[i] -= lo; }      /* nothing below about 60 Hz: laptop speakers only rattle there */
    for (i = 0; i < LEN; i++) { float g = LEN - i < 14400 ? (LEN - i) / 14400.f : 1; l[i] *= g; r[i] *= g; for (k = 0; k < 2; k++) { float *p = k ? r + i : l + i, x = *p * .75f; x = x > 1.5f ? 1 : x < -1.5f ? -1 : x - x * x * x * 4 / 27; *p = x; if (x > most) most = x; if (-x > most) most = -x; } }      /* loud parts are bent, not cut */
    if (most < .01f) most = 1; for (i = 0; i < LEN; i++) out[i * 2] = (i16)(l[i] / most * 21000), out[i * 2 + 1] = (i16)(r[i] / most * 21000); free(l); return 1;
}
