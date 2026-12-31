/* The sound of a call with a headset (Hands-Free Profile 1.8), a part of bluetooth.c: from what the chip hands over to samples and back, holes filled, and what is played brought down to 16 or 8 kHz. Nothing in here knows
 * about USB or the chip, so tests/host/voice_test.c runs it alone. Wide: mSBC (sbc.c), frames of 60 bytes for 7.5 ms, that lie anywhere in what comes. Narrow: the chip makes CVSD itself and hands over 16 bits at 8 kHz */
void mic_put(int from, const i16 *p, int n, int rate);
#ifdef MIC_TEST                                                        /* tests/vm/bluetooth.py talks: micstub.c */
void mic_test(const i16 *p, int n, int rate);
#else
#define mic_test(p, n, rate)
#endif
static void heard_(const i16 *p, int n, int rate) { mic_put(2, p, n, rate); mic_test(p, n, rate); }
void msbc_reset(void), msbc_pack(const i16 *pcm, u8 *out); int msbc_good(const u8 *p), msbc_open(const u8 *p, i16 *pcm); double sin(double), cos(double);
enum { UNIT = 120, VPAST = 640 }; static const u8 h2_[4] = { 0x08, 0x38, 0xC8, 0xF8 };      /* 7.5 ms: 120 samples at 16 kHz in, or as many bytes at 8 kHz */

/* ---- holes. What was heard last goes on, in steps of its own pitch, and fades away; when there is sound again, one passes into the other. A lost packet is not heard that way, and a longer hole gets quiet instead of buzzing ---- */
static struct { i16 past[VPAST], again[320]; int lag, at, lost; } pl;
static int go_on(int wide) { int v = pl.again[pl.at], full = wide ? 160 : 80, end = wide ? 800 : 400, f = pl.lost < full ? 256 : pl.lost >= end ? 0 : 256 * (end - pl.lost) / (end - full); if (++pl.at == pl.lag) pl.at = 0; pl.lost++; return v * f >> 8; }
static void pitch(int wide) {                                          /* the length after which the last sound repeats itself best */
    int lo = wide ? 40 : 20, hi = wide ? 320 : 160, w = wide ? 200 : 100, l, i, best = hi; float most = -1; i16 *e = pl.past + VPAST - w; for (l = lo; l <= hi; l++) { float xy = 0, yy = 1; for (i = 0; i < w; i += 1 + wide) { float y = e[i - l]; xy += e[i] * y; yy += y * y; } if (xy > 0 && (xy = xy * xy / yy) > most * 1.0001f) most = xy, best = l; } pl.lag = best; pl.at = 0; memcpy(pl.again, pl.past + VPAST - best, best * 2);
}
static u32 v_said, v_holes, v_peak; static int v_wide;
static void hand_on(i16 *p, int n, int gap) {                          /* gap: p says nothing, it was lost */
    int i, hold = v_wide ? 32 : 0, fade = v_wide ? 64 : 24; if (gap) { v_holes++; if (!pl.lost) pitch(v_wide); for (i = 0; i < n; i++) p[i] = (i16)go_on(v_wide); }
    else if (pl.lost) { for (i = 0; i < n && i < hold + fade; i++) { int f = i < hold ? 0 : (i - hold) * 256 / fade, o = go_on(v_wide); p[i] = (i16)((o * (256 - f) + p[i] * f) >> 8); } pl.lost = 0; }
    memmove(pl.past, pl.past + n, (VPAST - n) * 2); memcpy(pl.past + VPAST - n, p, n * 2); for (i = 0; i < n; i++) { u32 a = p[i] < 0 ? -p[i] : p[i]; if (a > v_peak) v_peak = a; } v_said += n; heard_(p, n, v_wide ? 16000 : 8000);
}

/* ---- what comes in ---- */
static struct { u8 b[240], hurt[240]; int n, seq, since; } vi; static u32 v_frames, v_torn;      /* hurt: these bytes are not what was sent. A frame's own check only covers its head */
static int h2(const u8 *p) { int i; if (p[0] != 1) return -1; for (i = 0; i < 4; i++) if (p[1] == h2_[i]) return i; return -1; }
static void gap_(int n) { i16 p[UNIT]; int rate = v_wide ? 120 : 60; while (n-- > 0) { if (v_wide) msbc_open(0, p); hand_on(p, rate, 1); } }
static void wide_in(const u8 *p, int n, int hurt) {
    while (n > 0) {
        int k = 240 - vi.n, at, s = -1; if (k > n) k = n; memcpy(vi.b + vi.n, p, k); memset(vi.hurt + vi.n, hurt, k); vi.n += k; p += k; n -= k;
        while (vi.n >= 59) {
            for (at = 0; at < 60 && at + 59 <= vi.n; at++) if ((s = h2(vi.b + at)) >= 0 && msbc_good(vi.b + at + 2)) break;
            if (at < 60 && at + 59 <= vi.n) { i16 o[UNIT]; int miss = vi.seq < 0 ? 0 : (s - vi.seq - 1 - vi.since) & 3; if (miss == 3 && vi.since) miss = 0; if (at > 1) v_torn++; gap_(miss); { int i, h = 0; for (i = 2; i < 59; i++) h |= vi.hurt[at + i]; if (h) gap_(1); else msbc_open(vi.b + at + 2, o), hand_on(o, UNIT, 0), v_frames++; } vi.seq = s; vi.since = 0; at += 59; }
            else if (vi.n < 119) break; else { at = 60; if (vi.seq >= 0) gap_(1), vi.since++; }      /* one that is not to be found: its time passes all the same */
            vi.n -= at; memmove(vi.b, vi.b + at, vi.n); memmove(vi.hurt, vi.hurt + at, vi.n);
        }
    }
}
static void narrow_in(const u8 *p, int n, int bad) { i16 o[UNIT]; int k, i; for (n /= 2; n > 0; n -= k) { k = n > 60 ? 60 : n; for (i = 0; i < k; i++) o[i] = bad ? 0 : (i16)(p[i * 2] | p[i * 2 + 1] << 8); if (!bad) p += k * 2, v_frames++; hand_on(o, k, bad); } }

/* ---- what goes out ---- */
enum { TAPS = 240 }; static float low[TAPS]; static float line_[TAPS + 360]; static int low_wide = -1;
/* 360 times left, right at 48 kHz become 120 at 16 kHz, or 60 at 8 kHz. What the slower rate cannot hold is taken out first (a sinc under Blackman's window), or it would come back as other tones. gain: 0 to 256 */
static void down(const i16 *in, i16 *o, int wide, int gain) {
    int by = wide ? 3 : 6, taps = wide ? 120 : 240, i, k; if (low_wide != wide) { double sum = 0, f = wide ? 7050. / 48000 : 3450. / 48000; low_wide = wide; for (i = 0; i < taps; i++) { double x = i - (taps - 1) / 2., a = 2 * 3.14159265358979 * (i + .5) / taps, s = sin(2 * 3.14159265358979 * f * x) / x * (.42 - .5 * cos(a) + .08 * cos(2 * a)); low[i] = (float)s; sum += s; } for (i = 0; i < taps; i++) low[i] /= (float)sum; memset(line_, 0, sizeof line_); }
    memmove(line_, line_ + 360, TAPS * sizeof(float)); for (i = 0; i < 360; i++) line_[TAPS + i] = (float)((in[i * 2] + in[i * 2 + 1]) * gain) / 512;
    for (i = 0; i < 360 / by; i++) { float x = 0, *q = line_ + TAPS + i * by + by - taps; for (k = 0; k < taps; k++) x += q[k] * low[k]; o[i] = (i16)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); }
}
/* made ahead by the main core, fetched by the timer of the USB driver, which never waits: where nothing is ready it says silence */
enum { VOUT = 32 }; static u8 vo[VOUT][UNIT], quiet_[57]; static volatile int vo_w, vo_r, vo_on; static struct { u8 pk[250], f[UNIT]; int n, at, fn, fat, seq, left; } vt; static volatile int v_pack, v_handle; static volatile u32 v_out, v_mute; static volatile int v_ahead;      /* v_pack: bytes of voice in a packet; v_ahead: bytes that went out more than came in */
static int vo_level(void) { return (vo_w - vo_r + VOUT) % VOUT; }
static void vo_put(const i16 *p) { if (vo_level() == VOUT - 1) return; if (v_wide) msbc_pack(p, vo[vo_w]); else memcpy(vo[vo_w], p, UNIT); vo_w = (vo_w + 1) % VOUT; }
static void vt_fill(void) {
    int have = vo_r != vo_w; vt.fat = 0; if (v_wide) { vt.f[0] = 1; vt.f[1] = h2_[vt.seq++ & 3]; memcpy(vt.f + 2, have ? vo[vo_r] : quiet_, 57); vt.f[59] = 0; vt.fn = 60; } else { if (have) memcpy(vt.f, vo[vo_r], UNIT); else memset(vt.f, 0, UNIT); vt.fn = UNIT; }
    if (have) vo_r = (vo_r + 1) % VOUT; else v_mute++;
}
/* what the device gets in the next time of us microseconds. The voice flows evenly: 8 bytes a millisecond for mSBC, 16 for plain samples; where a packet is more than that needs, the time after it stays empty */
int bt_voice_out(u8 *o, int max, int us) {
    int k, rate = v_wide ? 8 : 16; static int turn; if (!vo_on || !v_pack) return 0; vt.left += rate * us; if (vt.left > v_pack * 2000) vt.left = v_pack * 2000;
    if (vt.at >= vt.n) {
        if (++turn >= 200) { turn = 0; if (v_ahead > 5 * v_pack + 60 || v_ahead < -5 * v_pack - 60) v_ahead = 0; else if (v_ahead > v_pack + 60) { vt.left -= rate * us; v_ahead -= rate * us / 1000; } else if (v_ahead < -v_pack - 60) { vt.left += rate * us; v_ahead += rate * us / 1000; } }      /* the clocks of the PC and of the chip are not the same: now and then one time is left out, or comes early. Much at once is no clock but something that was lost */
        if (vt.left < v_pack * 1000) return 0; vt.left -= v_pack * 1000; vt.pk[0] = (u8)v_handle; vt.pk[1] = (u8)(v_handle >> 8 & 15); vt.pk[2] = (u8)v_pack; vt.n = v_pack + 3; vt.at = 0; for (k = 3; k < vt.n; ) { int m; if (vt.fat >= vt.fn) vt_fill(); m = vt.fn - vt.fat; if (m > vt.n - k) m = vt.n - k; memcpy(vt.pk + k, vt.f + vt.fat, m); vt.fat += m; k += m; } v_out++; v_ahead += v_pack;
    }
    k = vt.n - vt.at; if (k > max) k = max; memcpy(o, vt.pk + vt.at, k); vt.at += k; return k;
}

/* ---- the packets of the chip: a number of the line, how sure it is of what it heard, a length (Bluetooth Core 5.4, volume 4, part E, 5.4.3). They come in pieces, and a piece may be missing ---- */
enum { VIN = 128 }; static struct { u8 how, n, d[240]; } vq[VIN]; static volatile int vq_w, vq_r; static u8 vp[244]; static int vp_n, vp_torn, vp_len, vp_same; static volatile u32 v_in, v_unsure, v_strange, v_full;
static int vp_head(const u8 *p) { return (p[0] | (p[1] & 15) << 8) == v_handle && p[2] && p[2] <= 240; }
static void vq_add(int how, int n, const u8 *d) { if ((vq_w + 1) % VIN == vq_r) { v_full++; return; } vq[vq_w].how = (u8)how; vq[vq_w].n = (u8)n; if (d) memcpy(vq[vq_w].d, d, n); else memset(vq[vq_w].d, 0, n); vq_w = (vq_w + 1) % VIN; v_ahead -= n; }
void bt_voice_in(const u8 *p, int n, int bad) {                       /* TPL 8. bad: a time went by in which something may have come */
    if (!vo_on) return; if (bad) { vp_torn = 1; return; }
    if (vp_torn && vp_n && n >= 3 && vp_head(p) && p[2] == vp_len) { vq_add(3, vp_len, 0); vp_n = 0; } if (!vp_n) vp_torn = 0;      /* the rest of the last one never came, this is the next */
    while (n > 0) { int need = vp_n < 3 ? 3 : 3 + vp[2], k = need - vp_n; if (k > n) k = n; memcpy(vp + vp_n, p, k); vp_n += k; p += k; n -= k; if (vp_n < 3) return; if (vp_n == 3 && k) { if (!vp_head(vp)) { vp_n = 0; v_strange++; return; } if (n > 0 || !k) continue; return; } if (vp_n < 3 + vp[2]) return;
        { int how = vp[1] >> 4 & 3, len = vp[2]; v_in++; if (how) v_unsure++; vq_add(vp_torn ? 3 : how, len, vp + 3); if (len == vp_len) { if (++vp_same == 3 && len >= 24 && len != v_pack) v_pack = len; } else vp_len = len, vp_same = 0; vp_n = vp_torn = 0; } }      /* what goes out has the size of what comes in: some chips insist on it */
}
/* the main core: everything that has come. A packet of which the chip only says that it may be wrong counts as wrong, unless it says so all the time. Gives how many packets */
static int voice_take(void) { int k = 0; while (vq_r != vq_w) { int how = vq[vq_r].how, n = vq[vq_r].n; u8 *d = vq[vq_r].d; if (!v_wide) narrow_in(d, n, how > 1); else wide_in(d, n, how > 1 || (how && v_unsure * 4 < v_in)); vq_r = (vq_r + 1) % VIN; k++; } return k; }
static void voice_reset(int wide, int handle, int pack) {
    int i; i16 z[UNIT]; memset(z, 0, sizeof z); vo_on = 0; v_wide = wide; v_handle = handle; v_pack = pack; v_said = v_holes = v_peak = v_frames = v_torn = 0; v_out = v_mute = v_in = v_unsure = v_strange = v_full = 0; v_ahead = 0; memset(&pl, 0, sizeof pl); pl.lag = 100; memset(&vi, 0, sizeof vi); vi.seq = -1; memset(&vt, 0, sizeof vt); vq_w = vq_r = vo_w = vo_r = vp_n = vp_torn = vp_len = vp_same = 0; low_wide = -1;
    if (wide) { msbc_reset(); for (i = 0; i < 4; i++) msbc_pack(z, quiet_); msbc_reset(); }
}
