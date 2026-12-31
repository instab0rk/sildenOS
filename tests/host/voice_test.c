/* The sound of a call (src/kernel/btvoice.h with sbc.c) without USB and without a chip: what is played goes out and comes back as if it were the microphone, whole, in odd pieces, with losses, and as nonsense. tests/host/voice_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include "../../src/kernel/sbc.c"
static i16 *heard; static int nheard, rate_; void mic_put(int from, const i16 *p, int n, int rate) { if (from != 2 || (rate != 16000 && rate != 8000) || n < 1 || n > 160) abort(); rate_ = rate; if (nheard + n < 4000000) memcpy(heard + nheard, p, n * 2), nheard += n; }
#include "../../src/kernel/btvoice.h"
static unsigned r_ = 1; static unsigned R(void) { r_ = r_ * 1103515245 + 12345; return r_ >> 16 & 0x7fff; }
/* how much louder than all the rest the tone f is, in dB, in part a to e; and how loud (peak) */
static double pure(const i16 *p, int n, double f, double hz, double *loud) { double c = 0, s = 0, all = 0, m = 0; int i; for (i = 0; i < n; i++) m += p[i]; m /= n; for (i = 0; i < n; i++) { double w = 2 * M_PI * f * i / hz, x = p[i] - m; c += x * cos(w); s += x * sin(w); all += x * x; } c = (c * c + s * s) * 2 / n; if (loud) *loud = sqrt(c * 2 / n); return 10 * log10(c / (all - c > 1e-9 ? all - c : 1e-9)); }
static void fail(const char *s, double v) { printf("  BAD  %s (%.1f)\n", s, v); exit(1); }
/* secs seconds of a tone through all of it. max: what USB takes in a millisecond; pack: bytes of voice in a packet; lose: so many of 1000 packets are lost, kind: 1 marked by the chip, 2 not even that, 3 a piece of it on USB */
static void through(double secs, int wide, double f, int max, int pack, int lose, int kind, int shift) {
    static i16 in[720]; double t = 0; int ms, k, n, i, slip = 0, hurt = 0; u8 b[80], q[300]; int nq = 0, inside = 0, hit = 0; static u8 str[2000]; int ns = 0; nheard = 0; voice_reset(wide, 0x123, pack); vo_on = 1;
    for (ms = 0; ms < secs * 1000; ms++) {
        while (vo_level() < 6) { i16 o[UNIT]; for (i = 0; i < 360; i++, t++) in[i * 2] = in[i * 2 + 1] = (i16)(8000 * sin(2 * M_PI * f * t / 48000)); down(in, o, wide, 256); vo_put(o); }
        n = bt_voice_out(b, max, 1000); if (n > max || n < 0) abort(); memcpy(q + nq, b, n); nq += n; if (nq < 3 || nq < 3 + q[2]) continue; if (q[0] != 0x23 || q[1] != 1 || q[2] != pack) fail("a bad packet goes out", q[2]); nq = 0;
        if (shift) { memcpy(str + ns, q + 3, pack); ns += pack; if (ns < pack + shift) continue; memcpy(q + 3, str + shift, pack); memmove(str, str + pack, ns - pack); ns -= pack; }      /* the frames do not start where the packets do */
        hit = ms > 500 && (int)(R() % 1000) < lose; if (hit) { hurt++; if (kind == 1) q[1] |= 0x20, memset(q + 3, 0x55, pack); if (kind == 2) continue; }
        for (i = 0; i < pack + 3; i += k) { k = pack + 3 - i > max ? max : pack + 3 - i; if (hit && kind == 3 && i == max) { bt_voice_in(0, 0, 1); continue; } bt_voice_in(q + i, k, 0); } voice_take();
    }
    { double hz = wide ? 16000 : 8000, l, best = 0, p; int from = (int)(hz / 2), len = nheard - from - 200, w = (int)(hz / 10), jump = 0; p = pure(heard + from, len, f, hz, &l); for (i = 0; i + w < len; i += w) { double q_ = pure(heard + from + i, w, f, hz, 0); if (!i || q_ < best) best = q_; } for (i = from + 1; i < nheard; i++) { k = abs(heard[i] - heard[i - 1]); if (k > jump) jump = k; }
      printf("  ok   %s %4.0f Hz, %d bytes a time, packets of %d%s: %d lost (kind %d); %.2f s arrived, tone %.1f dB over the rest, worst tenth %.1f, level %.0f, largest step %d; %u frames, %u filled, %u torn, %u silent\n", wide ? "mSBC" : "plain", f, max, pack, shift ? ", shifted" : "", hurt, lose ? kind : 0, nheard / hz, p, best, l, jump, v_frames, v_holes, v_torn, v_mute);
      if (fabs(nheard / hz - secs) > .08 + (kind == 2 && !wide ? hurt * .003 : 0)) fail("seconds arrived", nheard / hz); if (kind == 2 && !wide) return; if (!lose && p < 40) fail("not clean", p); if (l < 7000 || l > 8800) fail("another level", l); if (lose && p < 12) fail("holes are heard", p); if (jump > (lose ? 6500 : 8000 * 2 * M_PI * f / hz + 300)) fail("it cracks", jump); }
}
int main(int c, char **v) {
    int i, k, n; heard = malloc(8000000 * 2); setvbuf(stdout, 0, _IOLBF, 0); sbc_reset();
    through(10, 1, 440, 63, 60, 0, 0, 0); through(10, 1, 1000, 9, 24, 0, 0, 0); through(5, 1, 3000, 9, 60, 0, 0, 0); through(5, 1, 440, 9, 48, 0, 0, 17); through(5, 1, 440, 63, 60, 0, 0, 31); through(10, 0, 440, 17, 48, 0, 0, 0); through(5, 0, 1000, 33, 24, 0, 0, 0);
    for (k = 1; k < 4; k++) through(20, 1, 440, k == 3 ? 9 : 63, k == 3 ? 24 : 60, 20, k, k == 2 ? 0 : 7), through(20, 0, 440, 17, 48, 20, k, 0);
    /* what the slower rate cannot hold is gone, and does not come back as another tone */
    for (k = 0; k < 2; k++) { i16 in[720], o[UNIT]; double top = 0, t = 0; low_wide = -1; for (n = 0; n < 40; n++) { for (i = 0; i < 360; i++, t++) in[i * 2] = in[i * 2 + 1] = (i16)(20000 * sin(2 * M_PI * (k ? 9000 : 5000) * t / 48000)); down(in, o, k, 256); if (n > 2) for (i = 0; i < (k ? 120 : 60); i++) if (abs(o[i]) > top) top = abs(o[i]); } printf("  ok   %d Hz at %d kHz: %.0f of 20000 is left\n", k ? 9000 : 5000, k ? 16 : 8, top); if (top > 40) fail("another tone", top); }
    /* nonsense */
    for (n = 0; n < 300000; n++) { u8 b[64], o[64]; if (n % 5000 == 0) voice_reset(R() & 1, R() & 0xfff, (int[]){ 24, 48, 60, 240, 72 }[R() % 5]), vo_on = 1, nheard = 0; k = R() % 64; for (i = 0; i < k; i++) b[i] = R(); if (R() % 3 && k > 3) b[0] = v_handle, b[1] = v_handle >> 8 | (R() % 4 ? 0 : R() % 4 << 4), b[2] = R() % 9 ? (int[]){ 24, 48, 60 }[R() % 3] : R(); if (R() % 4 == 0 && k > 8) b[3] = 1, b[4] = h2_[R() & 3], b[5] = 0xAD, b[6] = b[7] = 0; { u8 *e = malloc(k + 1); memcpy(e, b, k); bt_voice_in(e, k, R() % 20 == 0); free(e); } bt_voice_out(o, 1 + R() % 63, 1000); if (R() % 8 == 0) voice_take(); if (nheard > 3000000) nheard = 0; }
    printf("  ok   nonsense\nALL PASSED\n"); return 0;
}
