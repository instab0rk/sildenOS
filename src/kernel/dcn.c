/* Lights a second screen on AMD's display engine DCN 2.1 (Ryzen 4000 to 7030) without the firmware, which shows its picture on the laptop only. The order of things, and what every register means:
 * Linux, amd/display/dc (dcn10_link_encoder.c, dcn21_link_encoder.c, dcn10_optc.c, dcn20_stream_encoder.c, link_dp_training.c; AMD, MIT licence) and the DisplayPort standard for the line itself.
 * The second pipe is made as a copy of the first one, which shows the laptop's picture: the same kind of picture memory, the same clocks. Only what has to do with size and time is worked out anew.
 * The transmitter is started by the graphics firmware's own programs (atom.c). Test, with a chip and a dock made of paper: tests/host/dcn_test.c */
#ifndef DCN_TEST
#include "kernel.h"
#include "edid.h"
#include "dcn.h"
#include "mst.h"
static volatile u32 *mm; static u32 g(u32 r) { return mm[r]; } static void s(u32 r, u32 v) { mm[r] = v; }
int atom_open(u8 *bios, u32 n, volatile u32 *regs, u32 nregs); int atom_run(int table, u32 *ps, int nps); int atom_errors(void);
int dock_hold(volatile u32 *r, int i); void dock_let(void); int dock_get(u32 at, u8 *b, int n); int dock_put(u32 at, u8 *b, int n); int dock_edid(u8 *e); int dock_edid_more(u8 *e);
#endif
#define C(r) (0xC0 + (r))                                                                   /* clocks */
#define D(r) (0x34C0 + (r))                                                                 /* everything else */
static void up(u32 r, u32 mask, u32 v) { s(r, (g(r) & ~mask) | v); }
static int till(u32 r, u32 mask, u32 v, int us) { for (; us > 0; us -= 10) { if ((g(r) & mask) == v) return 1; udelay(10); } return 0; }
static char *out_; static int out_n; static void tell(const char *f, ...) { va_list a; int n = (int)strlen(out_); va_start(a, f); vsnprintf(out_ + n, out_n - n, f, a); va_end(a); }
static int ours_;                                                    /* transmitters that were lit here before; the firmware's program may leave them marked as in use */
static int con, tx, obj, pipe_, lanes, rate, lit_; static struct { int w, h, W, H, hf, hs, vf, vs, hneg, vneg, khz; } t_;
static u32 dig, dp, fdig, fdp, otg, odm, hubp, dpp, opp, mpcc, phy;      /* dig, dp: the end that sends; fdig, fdp: the one that makes the stream of a picture. Several of these can go to one that sends */
/* which transmitter the connector hangs on (display_object_info_table_v1_4) */
static int wiring(u8 *v, u32 n) {
    u32 h = *(u16 *)(v + 0x48), d, o, i, k, r; u8 *p; if (h + 40 > n || (d = *(u16 *)(v + h + 32)) + 60 > n || !(o = *(u16 *)(v + d + 4 + 22 * 2)) || o + 8 > n) return 0; p = v + o; if (p[2] != 1 || p[3] != 4) return 0;
    for (i = 0; i < p[6] && o + 24 + i * 16 <= n; i++) { u16 *q = (u16 *)(p + 8 + i * 16); r = o + q[1]; if (!q[0] || !q[1]) continue;
        for (k = 0; k < 8 && r + 4 <= n && v[r] != 255 && v[r + 1]; k++, r += v[r + 1]) if (v[r] == 2 && v[r + 2] == con + 1) { int id = q[2] & 255, e = (q[2] >> 8 & 15) - 1; obj = q[0] & 255; tx = (id == 0x1E ? 0 : id == 0x20 ? 2 : id == 0x21 ? 4 : 99) + e; return e >= 0 && e < 2 && tx < 5; } }
    return 0;
}
/* the program for transmitters (dig_transmitter_control_parameters_v1_6). what: 0 off, 1 on, 7 prepare, 11 how strong */
static int transmitter(int what, int mode) { u32 ps[64]; memset(ps, 0, sizeof ps); ps[0] = (u32)tx | (u32)what << 8 | (u32)mode << 16 | (u32)(what == 7 ? 4 : lanes) << 24; ps[1] = what == 7 ? 0 : (u32)rate * 2700; ps[2] = (u32)(con + 1) | (u32)obj << 16; if (atom_run(76, ps, 64)) return 1; tell("the transmitter's program %d stopped: %x\n", what, atom_errors()); return 0; }
/* what the line carries: 0 to 2 the patterns for training, -1 the picture */
static void pattern(int n) {
    if (n >= 0) { s(dp + 16, n); up(dp, 16, 0); } else { s(dp + 7, 0); up(dp + 11, 0x1103FFFF, 0x10002000); up(dp + 22, 0x3FF00, 0x1FF00); up(dp, 16, 16); }
    up(dp + 15, 1 << 16, 0); up(dp + 21, 1, 0);
}
/* How a DisplayPort line is set up: patterns are sent, and the other side says whether it can read them and how strong it wants them (DisplayPort 1.2, 3.5.1.2) */
static int train(u8 *cap) {
    u8 b[8], set[4], st[8]; int i, k, tries, same = 0, ok = 0, eq = rate == 30 && cap[3] & 0x80 ? 3 : cap[2] & 0x40 ? 2 : 1, wait = (cap[14] & 127) * 4000; u32 all = 0; static const char *const step[] = { "no answer", "it cannot read the first pattern", "it cannot read the second pattern", "in step" };
    if (wait < 400) wait = 400; memset(st, 0, 8); memset(set, 0, 4); b[0] = cap[3] & 1 ? 0x10 : 0; b[1] = 1; if (dock_put(0x107, b, 2) < 0) goto end; b[0] = (u8)rate; b[1] = (u8)(lanes | (cap[2] & 0x80)); if (dock_put(0x100, b, 2) < 0) goto end;
    pattern(0); if (!transmitter(11, 0)) return 0;
    ok = 1; b[0] = 0x21; for (i = 0; i < lanes; i++) b[1 + i] = 0; dock_put(0x102, b, 1 + lanes);
    for (tries = 0; tries < 80; tries++) {
        udelay(ok == 1 ? 500 : wait); if (dock_get(0x202, st, 6) < 6) { ok = 0; break; }
        for (all = i = 0; i < lanes; i++) if (st[i >> 1] >> (i & 1) * 4 & 1) all |= 1 << i;
        if (ok == 1 && all == (1u << lanes) - 1) { ok = 2; tries = 0; same = 0; pattern(eq); b[0] = (u8)(eq == 3 ? 7 : 0x20 | (eq + 1)); for (i = 0; i < lanes; i++) b[1 + i] = set[i]; dock_put(0x102, b, 1 + lanes); continue; }
        if (ok == 2) { if (all != (1u << lanes) - 1) break; for (k = i = 0; i < lanes; i++) if ((st[i >> 1] >> (i & 1) * 4 & 7) == 7) k++; if (k == lanes && st[2] & 1) { ok = 3; break; } if (tries > 8) break; }
        for (k = i = 0; i < lanes; i++) { int a = st[4 + (i >> 1)] >> (i & 1) * 4 & 15, x = a & 3, e = a >> 2; if (x + e > 3) e = 3 - x; if ((set[i] & 3) != x) k = 1; set[i] = (u8)(x | (x == 3 ? 4 : 0) | e << 3 | (x + e == 3 ? 32 : 0)); }
        if (ok == 1 && (same = k ? 0 : same + 1) > 5) break;
        for (k = i = 0; i < lanes; i++) if ((set[i] & 0x1B) > k) k = set[i] & 0x1B; if (!transmitter(11, k)) return 0; dock_put(0x103, set, lanes);
    }
end: b[0] = 0; dock_put(0x102, b, 1); tell("line %d lanes, %d.%02d Gbit/s: %s  %02x %02x %02x %02x %02x %02x, strength %02x %02x\n", lanes, rate * 27 / 100, rate * 27 % 100, step[ok], st[0], st[1], st[2], st[3], st[4], st[5], set[0], set[1]); return ok == 3;
}
static void copy(u32 to, u32 from, u32 a, u32 b) { u32 r; for (r = a; r <= b; r++) s(to + r - a, g(from + r - a)); }
/* the second pipe: clock and time first (dcn20_enable_stream_timing), dark */
static void timing(void) {
    int hb = t_.W - t_.hf, vb = t_.H - t_.vf, start; u32 mod = g(C(0x82)), hz = (u32)t_.khz * 1000; if (mod < 100000000) mod = 600000000;
    up(odm + 5, 3, 3); till(odm + 5, 4, 4, 1000); up(otg + 0x5C, 3, 3); till(otg + 0x5C, 256, 256, 1000);
    s(C(0x81 + pipe_ * 4), hz); s(C(0x82 + pipe_ * 4), mod); up(C(0x80 + pipe_ * 4), 0x33, 0x10);
    s(otg, t_.W - 1); s(otg + 2, (u32)t_.hs << 16); s(otg + 1, (u32)hb | (u32)(hb - t_.w) << 16); up(otg + 3, 1, t_.hneg); s(otg + 5, t_.H - 1); s(otg + 6, t_.H - 1); s(otg + 7, t_.H - 1); s(otg + 9, 0); s(otg + 13, (u32)t_.vs << 16); s(otg + 12, (u32)vb | (u32)(vb - t_.h) << 16); up(otg + 14, 1, t_.vneg); s(otg + 0x1A, 0);
    s(D(0x528 + pipe_), 0); up(otg + 0x17, 0x3000, 0x1000); copy(otg + 0x5D, D(0x1B87), 0, 2); start = (int)(g(D(0x1B87)) & 1023); start = vb - t_.h - start + 1; s(D(0x528 + pipe_), (u32)(start < 0 ? -start : 0) | (u32)vb << 16);
    s(odm + 1, (u32)pipe_ << 8 | 0xF000); s(otg + 4, 0); s(odm + 6, 0); up(odm + 2, 3, 0); up(otg + 0x31, 0x3010000, 0x2010000);
    s(opp + 0x50, 1); s(opp + 0x48, t_.w); s(opp + 0x49, g(D(0x1885))); s(opp + 0x4A, g(D(0x1886))); s(opp + 0x4D, g(D(0x1889))); s(opp + 3, 0); s(opp + 4, 0); s(opp + 5, 0); s(opp + 9, 0); s(opp + 13, 0);
    up(otg + 0x18, 0x10100, 0x100); s(D(0x528 + pipe_), g(D(0x528 + pipe_)) | 1u << 31); up(otg + 0x17, 0x301, 0x301); udelay(20000);
}
/* and the picture: memory, size, position (dcn20_program_pipe). at: where it is in the graphics chip's memory */
static void plane(u64 at, int pitch) {
    u32 v, r0 = g(D(0x65F)), p0 = g(C(0x81)) / 1000, r; int hb = t_.W - t_.hf, vb = t_.H - t_.vf, he = hb - t_.w, ve = vb - t_.h; if (p0 < 25000) p0 = t_.khz; r = (u32)((u64)r0 * p0 / t_.khz);      /* how many of the memory's clocks fall on one point, times 2^19 */
    s(hubp + 15, g(D(0x5F4)) & 0xF); v = g(D(0x5F3)); up(hubp + 14, 0x1001, 0x1001); copy(hubp, D(0x5E5), 0x5E5, 0x5F2); s(hubp + 16, g(D(0x5F5))); s(hubp + 18, g(D(0x5F7))); s(hubp + 5, (u32)t_.w | (u32)t_.h << 16); s(hubp + 4, 0);
    copy(hubp + 0x22, D(0x607), 0x607, 0x609); if (pitch) up(hubp + 0x22, 0x3FFF, (u32)pitch - 1); copy(hubp + 0x47, D(0x62C), 0x62C, 0x638); copy(hubp + 0x60, D(0x645), 0x645, 0x661); copy(hubp + 0x80, D(0x665), 0x665, 0x66A); copy(hubp + 0x87, D(0x66C), 0x66C, 0x66D); copy(hubp + 0x8A, D(0x66F), 0x66F, 0x670); s(hubp + 0x93, 0);
    if (pitch) { int w0 = (int)(g(D(0x5EA)) & 0x3FFF); u32 q; if (!w0) w0 = 1920;      /* a wider or faster picture asks the memory more often: how long a row, and one request, may take (dcn21, dml21_rq_dlg_get_dlg_reg) */
        for (r = 0; r < 2; r++) { q = g(hubp + 0x77 + r) & 0x1FFF; q = (u32)((u64)q * p0 * t_.w / ((u64)t_.khz * w0)); up(hubp + 0x77 + r, 0x1FFF, q > 0x1FFF ? 0x1FFF : q); q = g(hubp + 0x4A + r) & 0x7FFFFF; q = (u32)((u64)q * p0 / t_.khz); up(hubp + 0x4A + r, 0x7FFFFF, q > 0x7FFFFF ? 0x7FFFFF : q); } }
    r = (u32)((u64)r0 * p0 / t_.khz);
    s(hubp + 0x7A, r); s(hubp + 0x61, ((u32)((u64)he * r >> 19) & 0x1FFF) | (u32)ve << 16); s(hubp + 0x62, (u32)vb * 4); s(hubp + 0x63, (u32)((u64)t_.W * r >> 11));
    s(hubp + 0x35, g(D(0x61A))); s(hubp + 0x36, g(D(0x61B)) & ~0x101u); s(hubp + 0x37, g(D(0x61C))); s(hubp + 0x2E, 0); s(hubp + 0x2D, 0); s(hubp + 0x26, (u32)(at >> 32)); s(hubp + 0x25, (u32)at);
    s(dpp, g(D(0xCC5))); copy(dpp + 10, D(0xCCF), 0xCCF, 0xCDB); s(dpp + 24, g(D(0xCDD))); s(dpp + 27, 0); r = g(D(0xCEC)); copy(dpp + 0x28, D(0xCED), 0xCED, 0xCFB); s(dpp + 0x27, (r & 7) == 6 ? 6 : 0); s(dpp + 0x39, 0); s(dpp + 0x3A, 0); s(dpp + 0x3B, (u32)hb | (u32)he << 16); s(dpp + 0x3C, (u32)vb | (u32)ve << 16);
    s(dpp + 0x3D, 0); s(dpp + 0x3E, (u32)t_.w | (u32)t_.h << 16); s(dpp + 0x3F, (u32)t_.w | (u32)t_.h << 16); copy(dpp + 0x40, D(0xD05), 0xD05, 0xD06); s(dpp + 0x43, g(D(0xD08))); copy(dpp + 0x45, D(0xD0A), 0xD0A, 0xD0B); s(dpp + 0x55, 1);
    s(mpcc + 5, pipe_); s(mpcc, pipe_); s(mpcc + 1, 15); s(mpcc + 2, pipe_); s(mpcc + 3, (g(D(0x1274)) & ~3u) | 1); s(mpcc + 4, 0); copy(mpcc + 6, D(0x1277), 0x1277, 0x127C); s(D(0x13AE + pipe_ * 0x41), 0); copy(D(0x1386 + pipe_ * 4), D(0x1386), 0x1386, 0x1388); s(D(0x1385 + pipe_ * 4), pipe_);
    s(hubp + 14, (v & 0x0300E300u) | (u32)pipe_ << 4 | 1u << 31); up(hubp + 14, 1u << 31, 0);
}
int dcn_seen;                                                          /* the other end says that it gets a picture. A dock says nothing, though the monitor behind it shows one */
static MonMode own_want; static int dcn_hz;                              /* what somebody chose, and how fast the picture is that is shown, a second * 10 */
static int easy(MonMode *m) { return m->khz >= 25000 && m->khz <= 170000 && m->w <= 1920 && m->h <= 1200 && m->H > m->h + m->vf + m->vs && m->W > m->w + m->hf + m->hs && m->hf > 0 && m->hs > 0 && m->vs > 0; }
/* of all that the monitor lists: what the line and the engine carry without effort. Full HD at 60 is always among them */
static int wide_modes(const u8 *e, int size, MonMode *o, int max);
int dcn_modes(const u8 *e, int size, MonMode *o, int max, int many) {
    if (many) return wide_modes(e, size, o, max); {
    static const MonMode fhd = { 1920, 1080, 600, 148500, 2200, 1125, 88, 44, 4, 5 }; int i, k = 0, n = edid_modes(e, size, o, max - 1), had = 0; for (i = 0; i < n; i++) if (easy(&o[i])) { had |= o[i].w == 1920 && o[i].h == 1080 && o[i].hz > 590 && o[i].hz < 610; o[k++] = o[i]; }
    if (!had) { for (i = 0; i < k && o[i].w * o[i].h > 1920 * 1080; i++); for (n = k++; n > i; n--) o[n] = o[n - 1]; o[i] = fhd; } return k; }
}
/* A mode that a monitor does not list with all its numbers: narrow borders, as modern screens take them (VESA CVT 1.1, reduced blanking) */
static MonMode narrow(int w, int h, int hz) { MonMode m; int v = (int)(460LL * h / (1000000 / hz - 460)) + 1; memset(&m, 0, sizeof m); if (v < 19) v = 19; m.w = w; m.h = h; m.W = w + 160; m.H = h + v; m.hf = 48; m.hs = 32; m.vf = 3; m.vs = 10; m.vneg = 1; m.khz = (int)((u64)m.W * m.H * hz / 250000) * 250; m.hz = (int)((u64)m.khz * 10000 / ((u64)m.W * m.H)); return m; }
static int wide(MonMode *m) { return m->khz >= 25000 && m->khz <= 300000 && m->w <= 3840 && m->h <= 1600 && m->hz <= 1010 && m->H > m->h + m->vf + m->vs && m->W > m->w + m->hf + m->hs && m->hf > 0 && m->hs > 0 && m->vs > 0; }
/* several behind a dock: larger and faster ones too, up to 300 MHz. The monitor's own size is always there */
static int wide_modes(const u8 *e, int size, MonMode *o, int max) {
    int i, j, k = 0, w = 0, h = 0, had = 0, n = edid_modes(e, size, o, max - 2); MonMode m; for (i = 0; i < n; i++) if (wide(&o[i])) o[k++] = o[i]; if (!edid_native(e, size, &w, &h) || w > 3840 || h > 1600 || w < 640) w = 1920, h = 1080;
    for (j = 0; j < 2; j++) { for (had = i = 0; i < k; i++) had |= o[i].w == w && o[i].h == h && o[i].hz > 590 && o[i].hz < 610; if (!had) { m = narrow(w, h, 60); for (i = 0; i < k && ((i64)o[i].w * o[i].h > (i64)w * h || (o[i].w == w && o[i].h == h && o[i].hz > m.hz)); i++); for (n = k++; n > i; n--) o[n] = o[n - 1]; o[i] = m; } w = 1920; h = 1080; } return k;
}
static int time_of_(u8 *e) {                                            /* the monitor's own resolution when the line and the engine carry it without effort, else Full HD at 60 */
    static const u8 fhd[18] = { 0x02, 0x3A, 0x80, 0x18, 0x71, 0x38, 0x2D, 0x40, 0x58, 0x2C, 0x45, 0, 0, 0, 0, 0, 0, 0x1E }; u8 *t = e + 54; int k, W, w; k = (t[0] | t[1] << 8) * 10; w = t[2] | (t[4] & 0xF0) << 4; W = w + (t[3] | (t[4] & 15) << 8); if (k < 25000 || k > 170000 || w > 1920 || (t[17] & 0x98) != 0x18) { t = (u8 *)fhd; k = 148500; w = 1920; W = 2200; }
    t_.khz = k; t_.w = w; t_.W = W; t_.h = t[5] | (t[7] & 0xF0) << 4; t_.H = t_.h + (t[6] | (t[7] & 15) << 8); t_.hf = t[8] | (t[11] & 0xC0) << 2; t_.hs = t[9] | (t[11] & 0x30) << 4; t_.vf = t[10] >> 4 | (t[11] & 12) << 2; t_.vs = (t[10] & 15) | (t[11] & 3) << 4; t_.hneg = !(t[17] & 2); t_.vneg = !(t[17] & 4); if (t_.vf < 2) t_.vf = 2; return t_.H > t_.h + t_.vf + t_.vs && W > w + t_.hf + t_.hs;
}
static void use_time(const MonMode *q) { t_.khz = q->khz; t_.w = q->w; t_.W = q->W; t_.h = q->h; t_.H = q->H; t_.hf = q->hf; t_.hs = q->hs; t_.vf = q->vf < 2 ? 2 : q->vf; t_.vs = q->vs; t_.hneg = q->hneg; t_.vneg = q->vneg; }
static int time_of(u8 *e) {
    static MonMode m[64]; int i, n, ok = time_of_(e); if (own_want.w) { n = dcn_modes(e, e[126] ? 256 : 128, m, 64, 0); for (i = 0; i < n; i++) if (m[i].w == own_want.w && m[i].h == own_want.h && abs(m[i].hz - own_want.hz) < 5) { MonMode *q = &m[i]; use_time(q); ok = 1; break; } }
    dcn_hz = ok ? (int)((u64)t_.khz * 10000 / ((u64)t_.W * t_.H)) : 0; return ok;
}
/* the part that makes the stream -> the part that sends it. After the line is set up: the firmware's program for the transmitter takes this away again */
static int many_; static u32 feeds_;                                   /* the line is in the mode for several; which parts feed it */
static void join(void) { up(dig + 0x47, 0x70077F00, (u32)con << 28 | feeds_ << 8 | (many_ ? 5u << 16 : 0)); }
static void stream(void) {                                             /* what the line says about the picture, and off it goes (enc1_stream_encoder_dp_set_stream_attribute, enc2_stream_encoder_dp_unblank) */
    u32 m = (u32)(0x8000ULL * t_.khz / ((u32)rate * 27000));
    up(fdp + 4, 1, 0); till(fdp + 4, 1 << 16, 0, 50000); up(fdp + 8, 256, 0); s(fdp + 9, 0x8000); s(fdp + 10, m); up(fdp + 8, 0xD00, 256); up(fdig, 1024, 1024); udelay(1); up(fdig, 1024, 0); up(fdp + 5, 1, 1); udelay(10); up(fdp + 5, 1, 0); udelay(100); up(fdp + 4, 1, 1);
}
/* what is on: for each picture the engine that reads it, the part that makes its stream, and its times */
static struct { int pipe, fe; MonMode m; } on_[DCN_PICS]; static int npic;
static void engine(int p, int fe) { pipe_ = p; otg = D(0x1B2A + p * 0x80); odm = D(0x1ACA + p * 16); hubp = D(0x5E5 + p * 0xDC); dpp = D(0xCC5 + p * 0x16B); opp = D(0x183C + p * 0x5A); mpcc = D(0x1271 + p * 0x1B); fdig = D(0x2068 + fe * 0x100); fdp = D(0x2108 + fe * 0x100); }
static void pic(int i) { engine(on_[i].pipe, on_[i].fe); use_time(&on_[i].m); }
static void slots(int k, int *n);
static void dark_(void) {
    u8 b = 2; int i, none[DCN_PICS] = { 0 }; for (i = 0; i < npic; i++) { pic(i); up(fdp + 4, 1, 0); till(fdp + 4, 1 << 16, 0, 50000); up(fdp + 5, 1, 1); } if (many_) slots(0, none); transmitter(0, many_ ? 5 : 0); if (many_) mst_end(); dock_put(0x600, &b, 1);
    for (i = 0; i < npic; i++) { pic(i); up(hubp + 14, 0x1001, 0x1001); up(otg + 0x17, 0x301, 0x300); } udelay(40000); for (i = 0; i < npic; i++) { pic(i); s(D(0x528 + pipe_), 0); s(mpcc, 15); s(mpcc + 2, 15); s(D(0x1385 + pipe_ * 4), 15); } if (many_) up(dig + 0x47, 0x77F00, 0); lit_ = npic = many_ = 0;
}
/* the stream of this picture, before the line is set up */
static void describe(void) {
    up(fdig, 0x177, (u32)pipe_ | (u32)pipe_ << 4 | 0x100); up(fdp + 1, 0x7000007, 0x1000000); s(fdp + 2, 0x20u << 24); up(fdp + 6, 0xC0, 0); s(fdp + 0x44, (u32)t_.W << 16 | (u32)t_.H); s(fdp + 0x45, (u32)(t_.W - t_.w - t_.hf) << 16 | (u32)(t_.H - t_.h - t_.vf));
    s(fdp + 0x46, (u32)t_.hs << 16 | (u32)t_.hneg << 31 | (u32)t_.vs | (u32)t_.vneg << 15); s(fdp + 0x47, (u32)t_.w << 16 | (u32)t_.h); up(fdp + 0x28, 1, 0); s(fdp + 0x4A, 0);
}
static void show(void) { udelay(40000); up(otg + 0x18, 0x10100, 0); up(odm, 0x1000, 0x1000); up(odm, 0x1000, 0); up(hubp + 14, 1u << 31, 1u << 31); up(hubp + 14, 1u << 31, 0); }
/* the transmitter runs, and the other side reads it */
static int line_up(u8 *cap) {
    u8 b = 1; if (obj == 0x13) { up(phy, 1 << 18, 0); udelay(40); } up(phy, 1 << 19, 1 << 19); s(dp + 3, lanes - 1); up(dp + 22, 16, 16); if (!transmitter(1, many_ ? 5 : 0)) return -1; if (g(C(0xA0)) & 1) up(C(0xA0 + tx), 1, 1);
    if (many_) join(); dock_put(0x600, &b, 1); udelay(1000); b = train(cap); pattern(-1); return b;
}
/* ---- several behind a dock (MST): the line carries 64 places over and over, the first is taken, and each picture has some of the others. dcn10_link_encoder.c, dcn10_stream_encoder.c, link_dpms.c ---- */
static int need(int khz) { return (int)(((u64)khz * 24 * 64 * 1006 + 431999999ULL) / 432000000ULL); }      /* in units of 54/64 MB a second, with 0.6 % to spare */
static int places(int khz) { return (need(khz) * 2 + rate * lanes - 1) / (rate * lanes); }
/* the first k pictures get their places: into the table of the transmitter, which tells the dock when it changes over */
static void slots(int k, int *n) {
    u32 v[4]; int i; for (i = 0; i < 4; i++) v[i] = i < k ? (u32)on_[i].fe | (u32)n[i] << 8 : 0; s(dp + 0x32, v[0] | v[1] << 16); s(dp + 0x33, v[2] | v[3] << 16); s(dp + 0x34, 0); up(dp + 0x35, 3, 1); for (i = 0; i < 100; i++) { udelay(10); if (!(g(dp + 0x35) & 0x103)) break; }
}
void (*dcn_ask)(DcnPic *p, int k); static MstPort port[8], had_[8]; static int nhad; int dcn_many(void) { return many_; }
static int several(u8 *cap, MstPort *p, int n, u64 at, u64 room, DcnPic *o) {
    static MonMode m[64]; static const int all[] = { 6, 10, 20, 30 }; int i, k, j, sum, used, cut = 0, r, top = cap[1], got[DCN_PICS], start = 1, done = 0; u32 fes = 0; u8 more[16]; many_ = 1; npic = 0;
    if (cap[14] & 0x80 && dock_get(0x2200, more, 16) >= 15 && more[1] >= cap[1]) memcpy(cap, more, 16), top = cap[1]; if (top > 30) top = 30;      /* what is new since DisplayPort 1.3 stands there */
    for (i = 0; i < 5; i++) if (i != tx && g(D(0x20B0 + i * 0x100)) & 1) fes |= g(D(0x20AF + i * 0x100)) >> 8 & 0x7F; feeds_ = 0;
    for (i = k = 0, j = 1; i < n && k < DCN_PICS; i++) { int fe, q, l; if (!p[i].size) continue; for (; j < 4 && (g(D(0x1B41 + j * 0x80)) & 0x10001 || g(D(0x81 + j * 4)) >> 30 || g(D(0x83 + j * 4)) >> 30); j++); fe = fes >> tx & 1 || feeds_ >> tx & 1 ? 0 : tx; if (fe != tx) for (; fe < 5 && (fes | feeds_) >> fe & 1; fe++); if (j == 4 || fe == 5) break;
        p[k] = p[i]; memcpy(o[k].ed, p[i].ed, 256); o[k].size = p[i].size; if (dcn_ask) dcn_ask(&o[k], k); q = wide_modes(o[k].ed, o[k].size, m, 64); l = -1; if (o[k].want.w) for (r = 0; r < q; r++) if (m[r].w == o[k].want.w && m[r].h == o[k].want.h && (l < 0 || abs(m[r].hz - o[k].want.hz) < abs(m[l].hz - o[k].want.hz))) l = r;
        if (l < 0) { int w, h; if (!edid_native(o[k].ed, o[k].size, &w, &h) || w > 3840 || h > 1600) w = 1920, h = 1080; for (r = 0; r < q; r++) if (m[r].w == w && m[r].h == h && m[r].hz > 590 && m[r].hz < 610) l = r; } if (l < 0) continue; on_[k].m = m[l]; on_[k].pipe = j++; on_[k].fe = fe; feeds_ |= 1u << fe; k++; }
    if (!(n = k)) { tell("no picture engine is free, or no monitor says what it is\n"); return 0; }
    /* what the line carries: less, when it is too much */
    for (;; cut++) { rate = top; for (sum = i = 0; i < n; i++) sum += places(on_[i].m.khz); if (sum <= 63) break; if (cut > 11) { n--; feeds_ &= ~(1u << on_[n].fe); cut = 0; continue; } for (k = 0, i = 1; i < n; i++) if (on_[i].m.khz > on_[k].m.khz) k = i; { MonMode *q = &on_[k].m; *q = q->hz > 510 ? narrow(q->w, q->h, 50) : q->w > 1920 ? narrow(1920, 1080, 60) : narrow(q->w, q->h, 30); } }
    for (used = i = 0; i < n; i++) { MonMode *q = &on_[i].m; o[i].w = q->w; o[i].h = q->h; o[i].hz = q->hz; o[i].pitch = (q->w + 255) & ~255; o[i].off = done; if (done + (u64)o[i].pitch * q->h * 4 > room) break; done += (o[i].pitch * q->h * 4 + 0xFFFFF) & ~0xFFFFF; } while (n > i) n--, feeds_ &= ~(1u << on_[n].fe); if (!n) { tell("no room for a picture\n"); return 0; } npic = n;
    if (!transmitter(7, 0)) return 0; lit_ = 1; ours_ |= 1 << tx; for (i = 0; i < n; i++) { pic(i); tell("picture %d: engine %d, stream %d, %d x %d, %d kHz, %d.%d a second\n", i + 1, pipe_, on_[i].fe, t_.w, t_.h, t_.khz, on_[i].m.hz / 10, on_[i].m.hz % 10); timing(); describe(); } join();
    for (r = i = 0; i < 4 && r < 1; i++) { if ((rate = all[i]) > top) break; for (sum = k = 0; k < n; k++) sum += places(on_[k].m.khz); if (sum > 63) continue; if (used++) transmitter(0, 5), udelay(10000); if ((r = line_up(cap)) < 0) return 0; } if (r < 1) return 0; join();
    for (i = 0; i < n; i++) { u64 a, d; pic(i); got[i] = places(t_.khz); plane(at + o[i].off, o[i].pitch); r = mst_payload(&p[i], i + 1, start, got[i]); slots(i + 1, got); k = mst_act(); j = mst_allocate(&p[i], i + 1, need(t_.khz)); a = (u64)t_.khz * 24 * 128; d = 432000ULL * rate * lanes; { u32 x = (u32)(a / d), y = (u32)(((a % d << 26) + d - 1) / d); if (y >> 26) x++, y = 0; s(fdp + 0x2F, x << 26 | y); till(fdp + 0x31, 1, 0, 1000); }
        tell("  places %d to %d: table %s, change %s, hubs %s\n", start, start + got[i] - 1, r ? "ok" : "no", k ? "ok" : "no", j ? "ok" : mst_error()); start += got[i]; stream(); show(); }
    udelay(60000); for (i = 0; i < n; i++) { u32 f; pic(i); f = g(otg + 0x22); udelay(100000); tell("  %d: %u pictures in 0.1 s, stream %08x fe %08x fifo %08x rate %08x otg %08x odm %08x hubp %08x\n", i + 1, g(otg + 0x22) - f, g(fdp + 4), g(fdig), g(fdp + 5), g(fdp + 0x2F), g(otg + 0x17), g(odm), g(hubp + 14)); }
    { u8 st[4]; memset(st, 0, 4); dock_get(0x202, st, 4); tell("line %02x %02x %02x %02x, be %08x %08x, table %08x %08x now %08x\n", st[0], st[1], st[2], st[3], g(dig + 0x47), g(dig + 0x48), g(dp + 0x32), g(dp + 0x33), g(dp + 0x3F)); } return n;
}
/* Lights what hangs on connector c: one monitor, or several behind a dock. How many are on; o: their sizes and descriptions (o[i].want is asked). at, room: the chip's memory for their pictures; say: what happened, a line each */
int dcn_light(volatile u32 *r, u32 nregs, u8 *bios, u32 nb, int c, u64 at, u64 room, DcnPic *o, int max, char *say, int n) {
    u8 cap[16], b, *e = o[0].ed; int i, free_, ok = 0; u32 f1, f2;
#ifndef DCN_TEST
    mm = r;
#endif
    out_ = say; out_n = n; say[0] = 0; con = c; many_ = npic = 0; if (!wiring(bios, nb)) { tell("connector %d is not in the firmware's table\n", c); return 0; }
    dig = D(0x2068 + tx * 0x100); dp = D(0x2108 + tx * 0x100); phy = D(0x2946 + tx * 0xD8); for (i = 1; i < 4 && g(D(0x1B41 + i * 0x80)) & 0x10001; i++); if (i == 4 || !(g(D(0x1B41)) & 1)) { tell("no picture engine is free\n"); return 0; } engine(free_ = i, tx);
    if (g(D(0x81 + pipe_ * 4)) >> 30 || g(D(0x83 + pipe_ * 4)) >> 30) { tell("picture engine %d has no power\n", pipe_); return 0; } if (g(dig + 0x48) & 1 && !(ours_ >> tx & 1)) { tell("transmitter %d is in use\n", tx); return 0; }
    if (!atom_open(bios, nb, r, nregs)) { tell("the graphics firmware has no programs\n"); return 0; }
    if (!dock_hold(r, c)) { tell("connector %d: its side channel is in use\n", c); dock_let(); return 0; }
    b = 1; dock_put(0x600, &b, 1); udelay(20000); memset(cap, 0, 16); if (dock_get(0, cap, 16) < 15) { tell("no monitor to be seen behind connector %d\n", c); goto end; }
    lanes = cap[2] & 31; f1 = g(phy); if (lanes > 4) lanes = 4; if (obj == 0x13 && f1 & 1 << 17) { tell("the USB-C port is not switched to video  %08x\n", f1); goto end; } if (lanes > 2 && !(f1 >> 16 & 1) && f1 & 3 << 19) lanes = 2;
    b = 0; if (max > 1 && dock_get(0x21, &b, 1) == 1 && b & 1) { i = mst_find(port, 8); if (i > 0) { u8 was[16]; memcpy(had_, port, sizeof port); nhad = i; memcpy(was, cap, 16); tell("connector %d, transmitter %d: a dock with %d monitor%s, phy %08x, %d lines\n", c, tx, i, i > 1 ? "s" : "", f1, lanes); ok = several(cap, port, i, at, room, o); if (ok) goto end; if (lit_) dark_(); mst_end(); many_ = 0; memcpy(cap, was, 16); tell("one alone, then\n"); engine(free_, tx); } else mst_end(); }
    if (dock_edid(e) != 1 || (e[126] && dock_edid_more(e + 128) != 1 && (memset(e + 128, 0, 128), 0))) { tell("no monitor to be seen behind connector %d\n", c); goto end; } o[0].size = e[126] ? 256 : 128; if (dcn_ask) dcn_ask(o, 0); own_want = o[0].want; if (!time_of(e)) { tell("its modes make no sense\n"); goto end; }
    b = 0; dock_put(0x111, &b, 1);
    rate = 10; if (cap[1] < 10 || t_.khz * 24ULL > (u64)rate * 27000 * 8 * lanes) rate = cap[1]; if (t_.khz * 24ULL > (u64)rate * 27000 * 8 * lanes) { tell("the line is too slow for %d x %d\n", t_.w, t_.h); goto end; }
    tell("connector %d, transmitter %d, engine %d, phy %08x: %d x %d, %d kHz\n", c, tx, pipe_, f1, t_.w, t_.h, t_.khz);
    on_[0].pipe = pipe_; on_[0].fe = tx; { MonMode *q = &on_[0].m; q->khz = t_.khz; q->w = t_.w; q->W = t_.W; q->h = t_.h; q->H = t_.H; q->hf = t_.hf; q->hs = t_.hs; q->vf = t_.vf; q->vs = t_.vs; q->hneg = t_.hneg; q->vneg = t_.vneg; } npic = 1; feeds_ = 1u << tx;
    lit_ = 1; ours_ |= 1 << tx; if (!transmitter(7, 0)) goto end; timing(); join(); describe();
    for (i = 0; i < 2 && !ok; i++) { if (i) { if (rate >= cap[1]) break; transmitter(0, 0); rate = cap[1]; udelay(10000); } if ((ok = line_up(cap)) < 0) { ok = 0; goto end; } }
    if (ok) { plane(at, 0); join(); stream(); show(); }
    f1 = g(otg + 0x22); udelay(100000); f2 = g(otg + 0x22); b = 0; for (i = 0; i < 4; i++) { if (dock_get(0x205, &b, 1) == 1 && b & 1) break; udelay(50000); } dcn_seen = ok && b & 1 && g(fdp + 4) & 1 << 16; { u8 st[3]; memset(st, 0, 3); dock_get(0x202, st, 3); tell("%u pictures in 0.1 s, line %02x %02x %02x, monitor %02x, ", f2 - f1, st[0], st[1], st[2], b); }
    tell("be %08x %08x %08x fe %08x fifo %08x dp %08x %08x %08x phy %08x clk %x %x otg %08x odm %08x hubp %08x mpc %x\n", g(dig + 0x47), g(dig + 0x48), g(dig + 0x79), g(dig), g(dig + 6), g(dp), g(dp + 4), g(dp + 5), g(phy), g(C(0xA0)), g(C(0xA0 + tx)), g(otg + 0x17), g(odm), g(hubp + 14), g(mpcc + 14));
    o[0].w = t_.w; o[0].h = t_.h; o[0].hz = dcn_hz; o[0].pitch = 0; o[0].off = 0;
end: if (lit_ && !ok) dark_(); dock_let(); return ok;
}
void dcn_dark(void) { if (!lit_) return; dock_hold(0, con); dark_(); dock_let(); }      /* also when nothing hangs there any more */
/* 1: something was plugged in behind the dock, or pulled out there */
int dcn_moved(void) { int r = 0; if (!lit_ || !many_ || !dock_hold(0, con)) { dock_let(); return 0; } r = mst_changed(had_, nhad); dock_let(); return r; }
