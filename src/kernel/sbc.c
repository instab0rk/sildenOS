/* SBC, the way in which every Bluetooth headphone understands sound (Advanced Audio Distribution Profile 1.3, appendix B; the names are those of the appendix). Two channels, 16 blocks, 8 subbands, joint
 * stereo, loudness: the best that it has. A frame is 128 samples of each channel. No firmware and no other part of the kernel is needed. Test: tests/host/sbc_test.c, with another program to listen */
#ifdef SBC_TEST
#include <string.h>
#include <math.h>
typedef unsigned char u8; typedef short i16; typedef unsigned u32;
#else
#include "kernel.h"
double cos(double);
#endif
static const float half_[41] = { 0, 1.56575398e-04f, 3.43256425e-04f, 5.54620202e-04f, 8.23919506e-04f, 1.13992507e-03f, 1.47640169e-03f, 1.78371725e-03f, 2.01182542e-03f, 2.10371989e-03f, 1.99454554e-03f, 1.61656283e-03f, 9.02154502e-04f, -1.78805361e-04f, -1.64973098e-03f, -3.49717454e-03f,
    5.65949473e-03f, 8.02941163e-03f, 1.04584443e-02f, 1.27472335e-02f, 1.46525263e-02f, 1.59045603e-02f, 1.62208471e-02f, 1.53184106e-02f, 1.29371806e-02f, 8.85757540e-03f, 2.92408442e-03f, -4.91578024e-03f, -1.46404076e-02f, -2.61098752e-02f, -3.90751381e-02f, -5.31873032e-02f,
    6.79989431e-02f, 8.29847578e-02f, 9.75753918e-02f, 1.11196689e-01f, 1.23264548e-01f, 1.33264415e-01f, 1.40753505e-01f, 1.45389847e-01f, 1.46955068e-01f };
static const signed char loud[2][8] = { { -4, 0, 0, 0, 0, 0, 1, 2 }, { -4, 0, 0, 0, 0, 0, 1, 2 } };      /* 44.1 and 48 kHz */
static float window[80], turn_[8][16], past[2][160]; static int at_, made;      /* past: written twice, 80 apart, so that the last 80 always stand in a row */
void sbc_reset(void) { int i, k; memset(past, 0, sizeof past); at_ = 0; if (made) return; made = 1; for (i = 0; i <= 40; i++) window[i] = half_[i]; for (i = 41; i < 80; i++) window[i] = ((80 - i) / 16 ^ i / 16) & 1 ? -half_[80 - i] : half_[80 - i];
    for (i = 0; i < 8; i++) for (k = 0; k < 16; k++) turn_[i][k] = (float)cos((i + .5) * (k - 4) * 3.14159265358979323846 / 8); }
int sbc_length(int bitpool) { return 12 + (8 + 16 * bitpool + 7) / 8; }
static u8 *o_; static u32 acc; static int nacc;
static void bits_(u32 v, int n) { acc = acc << n | v; nacc += n; while (nacc >= 8) nacc -= 8, *o_++ = (u8)(acc >> nacc); }
static int crc_(int c, int v, int n) { while (n--) { int top = (c >> 7 ^ v >> n) & 1; c = c << 1 & 255; if (top) c ^= 0x1D; } return c; }
/* pcm: 128 times left, right. Gives the length of the frame */
int sbc_frame(const i16 *pcm, int hz, int bitpool, u8 *out) {
    static float s[2][16][8]; int need[2][8], bits[2][8], sf[2][8], join = 0, b, c, i, k, most = -99, count = 0, slice, n = 0, crc; u8 *p = out;
    for (b = 0; b < 16; b++) { at_ = at_ ? at_ - 8 : 72;
        for (c = 0; c < 2; c++) { float y[16], *x = past[c] + at_; for (i = 0; i < 8; i++) x[i] = x[i + 80] = pcm[(b * 8 + 7 - i) * 2 + c];
            for (i = 0; i < 16; i++) y[i] = window[i] * x[i] + window[i + 16] * x[i + 16] + window[i + 32] * x[i + 32] + window[i + 48] * x[i + 48] + window[i + 64] * x[i + 64];
            for (i = 0; i < 8; i++) { float v = 0, *m = turn_[i]; for (k = 0; k < 16; k++) v += m[k] * y[k]; s[c][b][i] = v; } } }
    for (i = 0; i < 8; i++) { float m[4]; int f[4]; m[0] = m[1] = m[2] = m[3] = 0; for (b = 0; b < 16; b++) { float l = s[0][b][i], r = s[1][b][i], v[4]; v[0] = l; v[1] = r; v[2] = (l + r) / 2; v[3] = (l - r) / 2; for (k = 0; k < 4; k++) { if (v[k] < 0) v[k] = -v[k]; if (v[k] > m[k]) m[k] = v[k]; } }
        for (k = 0; k < 4; k++) for (f[k] = 0; f[k] < 15 && (float)(2 << f[k]) <= m[k]; f[k]++); sf[0][i] = f[0]; sf[1][i] = f[1]; if (i < 7 && f[2] + f[3] < f[0] + f[1]) { join |= 0x80 >> i; sf[0][i] = f[2]; sf[1][i] = f[3]; for (b = 0; b < 16; b++) { float l = s[0][b][i], r = s[1][b][i]; s[0][b][i] = (l + r) / 2; s[1][b][i] = (l - r) / 2; } } }
    /* how many bits each gets (12.6.3) */
    for (c = 0; c < 2; c++) for (i = 0; i < 8; i++) { if (!sf[c][i]) need[c][i] = -5; else { k = sf[c][i] - loud[hz == 48000][i]; need[c][i] = k > 0 ? k / 2 : k; } if (need[c][i] > most) most = need[c][i]; }
    slice = most + 1; do { slice--; count += n; n = 0; for (c = 0; c < 2; c++) for (i = 0; i < 8; i++) { k = need[c][i]; if (k > slice + 1 && k < slice + 16) n++; else if (k == slice + 1) n += 2; } } while (count + n < bitpool); if (count + n == bitpool) count += n, slice--;
    for (c = 0; c < 2; c++) for (i = 0; i < 8; i++) { k = need[c][i]; bits[c][i] = k < slice + 2 ? 0 : k - slice > 16 ? 16 : k - slice; }
    for (k = 0; k < 16 && count < bitpool; k++) { c = k & 1; i = k >> 1; if (bits[c][i] >= 2 && bits[c][i] < 16) bits[c][i]++, count++; else if (need[c][i] == slice + 1 && bitpool > count + 1) bits[c][i] = 2, count += 2; }
    for (k = 0; k < 16 && count < bitpool; k++) { c = k & 1; i = k >> 1; if (bits[c][i] < 16) bits[c][i]++, count++; }
    p[0] = 0x9C; p[1] = (u8)((hz == 48000 ? 3 : 2) << 6 | 3 << 4 | 3 << 2 | 1); p[2] = (u8)bitpool; crc = crc_(crc_(crc_(0x0F, p[1], 8), p[2], 8), join, 8); o_ = p + 4; acc = 0; nacc = 0; bits_(join, 8);
    for (c = 0; c < 2; c++) for (i = 0; i < 8; i++) bits_(sf[c][i], 4), crc = crc_(crc, sf[c][i], 4); p[3] = (u8)crc;
    for (b = 0; b < 16; b++) for (c = 0; c < 2; c++) for (i = 0; i < 8; i++) if (bits[c][i]) { int lv = (1 << bits[c][i]) - 1, q = (int)((s[c][b][i] / (2 << sf[c][i]) + 1) * lv / 2); bits_(q < 0 ? 0 : q > lv ? lv : q, bits[c][i]); }
    if (nacc) bits_(0, 8 - nacc); return (int)(o_ - p);
}


/* ---- for calls: mSBC (Hands-Free Profile 1.8, appendix A). One channel at 16 kHz, 15 blocks, bitpool 26, always 57 bytes for 120 samples (7.5 ms); the sums are the same as above. State of its own, for a call
 * and music may change places at any time. Around each frame stand two bytes with a number that counts (H2) and one of nothing, 60 together; bluetooth.c's part for calls (btcall.h) does that ---- */
enum { MBLOCKS = 15, MPOOL = 26 }; static float mpast[160], mback[2 * 160]; static int mat, mbat; static float turned[16][8];
void msbc_reset(void) { int i, k; if (!made) sbc_reset(); memset(mpast, 0, sizeof mpast); memset(mback, 0, sizeof mback); mat = mbat = 0; for (i = 0; i < 16; i++) for (k = 0; k < 8; k++) turned[i][k] = (float)cos((k + .5) * (i + 4) * 3.14159265358979323846 / 8); }
/* how many bits each subband gets: both sides work it out from the loudness of each (12.6.3) */
static void share_(const int *sf, int *bits) {
    static const signed char ld[8] = { -2, 0, 0, 0, 0, 0, 0, 1 }; int need[8], i, k, most = -99, count = 0, slice, n = 0;
    for (i = 0; i < 8; i++) { if (!sf[i]) need[i] = -5; else { k = sf[i] - ld[i]; need[i] = k > 0 ? k / 2 : k; } if (need[i] > most) most = need[i]; }
    slice = most + 1; do { slice--; count += n; n = 0; for (i = 0; i < 8; i++) { k = need[i]; if (k > slice + 1 && k < slice + 16) n++; else if (k == slice + 1) n += 2; } } while (count + n < MPOOL); if (count + n == MPOOL) count += n, slice--;
    for (i = 0; i < 8; i++) { k = need[i]; bits[i] = k < slice + 2 ? 0 : k - slice > 16 ? 16 : k - slice; }
    for (i = 0; i < 8 && count < MPOOL; i++) { if (bits[i] >= 2 && bits[i] < 16) bits[i]++, count++; else if (need[i] == slice + 1 && MPOOL > count + 1) bits[i] = 2, count += 2; } for (i = 0; i < 8 && count < MPOOL; i++) if (bits[i] < 16) bits[i]++, count++;
}
void msbc_pack(const i16 *pcm, u8 *out) {
    float s[MBLOCKS][8]; int sf[8], bits[8], b, i, k, crc = crc_(0x0F, 0, 16);
    for (b = 0; b < MBLOCKS; b++) { float y[16], *x; mat = mat ? mat - 8 : 72; x = mpast + mat; for (i = 0; i < 8; i++) x[i] = x[i + 80] = pcm[b * 8 + 7 - i]; for (i = 0; i < 16; i++) y[i] = window[i] * x[i] + window[i + 16] * x[i + 16] + window[i + 32] * x[i + 32] + window[i + 48] * x[i + 48] + window[i + 64] * x[i + 64]; for (i = 0; i < 8; i++) { float v = 0; for (k = 0; k < 16; k++) v += turn_[i][k] * y[k]; s[b][i] = v; } }
    out[0] = 0xAD; out[1] = out[2] = 0; o_ = out + 4; acc = 0; nacc = 0;
    for (i = 0; i < 8; i++) { float m = 0; for (b = 0; b < MBLOCKS; b++) { float v = s[b][i] < 0 ? -s[b][i] : s[b][i]; if (v > m) m = v; } for (k = 0; k < 15 && (float)(2 << k) <= m; k++); sf[i] = k; bits_(k, 4); crc = crc_(crc, k, 4); } out[3] = (u8)crc; share_(sf, bits);
    for (b = 0; b < MBLOCKS; b++) for (i = 0; i < 8; i++) if (bits[i]) { int lv = (1 << bits[i]) - 1, q = (int)((s[b][i] / (2 << sf[i]) + 1) * lv / 2); bits_(q < 0 ? 0 : q > lv ? lv : q, bits[i]); } if (nacc) bits_(0, 8 - nacc); while (o_ < out + 57) *o_++ = 0;
}
/* p: 57 bytes, or 0 for one that was lost: then only what still rings in the filter comes out. 0: it is damaged, and nothing has changed */
int msbc_good(const u8 *p) { int crc = crc_(0x0F, 0, 16), i; if (p[0] != 0xAD || p[1] || p[2]) return 0; for (i = 0; i < 4; i++) crc = crc_(crc, p[4 + i], 8); return p[3] == crc; }
int msbc_open(const u8 *p, i16 *pcm) {
    int sf[8], bits[8], b, i, k, at = 64; if (p) { if (!msbc_good(p)) return 0; for (i = 0; i < 8; i++) sf[i] = p[4 + i / 2] >> (i & 1 ? 0 : 4) & 15; share_(sf, bits); }
    for (b = 0; b < MBLOCKS; b++) {
        float s[8], *v; for (i = 0; i < 8; i++) { int q = 0; s[i] = 0; if (!p || !bits[i]) continue; for (k = 0; k < bits[i]; k++, at++) q = q << 1 | (p[at >> 3] >> (7 - (at & 7)) & 1); s[i] = ((2 * q + 1) / (float)((1 << bits[i]) - 1) - 1) * (2 << sf[i]); }
        mbat = mbat ? mbat - 16 : 144; v = mback + mbat; for (i = 0; i < 16; i++) { float x = 0; for (k = 0; k < 8; k++) x += turned[i][k] * s[k]; v[i] = v[i + 160] = x; }
        for (i = 0; i < 8; i++) { float x = 0; for (k = 0; k < 5; k++) x += v[k * 32 + i] * window[k * 16 + i] + v[k * 32 + 24 + i] * window[k * 16 + 8 + i]; x *= -8; pcm[b * 8 + i] = (i16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x < 0 ? x - .5f : x + .5f); }
    } return 1;
}
