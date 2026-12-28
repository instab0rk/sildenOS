/* What a monitor says about itself: which sizes it can show, and how often a second. EDID 1.4 (128 bytes), with the parts that may follow it: CTA-861 (most
 * TVs, HDMI) and DisplayID 1.3 and 2.0, where fast and wide monitors list their best modes. Numbers: VESA E-EDID, CTA-861-H, and Linux, drm_edid.c.
 * Nothing in here touches the monitor. Test: tests/host/edid_test.c */
#ifndef EDID_TEST
#include "kernel.h"
#endif
#include "edid.h"
/* the well-known modes that CTA-861 only gives a number: number, width, height, pictures a second * 10, kHz, width and height with borders, front and length of the two signals. 0 kHz: only that it exists */
static const struct { u8 vic; u16 w, h, hz; int khz; u16 W, H, hf, hs; u8 vf, vs; } vics[] = {
    { 1, 640, 480, 599, 25175, 800, 525, 16, 96, 10, 2 }, { 2, 720, 480, 599, 0 }, { 4, 1280, 720, 600, 74250, 1650, 750, 110, 40, 5, 5 }, { 16, 1920, 1080, 600, 148500, 2200, 1125, 88, 44, 4, 5 }, { 17, 720, 576, 500, 0 },
    { 19, 1280, 720, 500, 74250, 1980, 750, 440, 40, 5, 5 }, { 31, 1920, 1080, 500, 148500, 2640, 1125, 528, 44, 4, 5 }, { 32, 1920, 1080, 240, 74250, 2750, 1125, 638, 44, 4, 5 }, { 33, 1920, 1080, 250, 74250, 2640, 1125, 528, 44, 4, 5 }, { 34, 1920, 1080, 300, 74250, 2200, 1125, 88, 44, 4, 5 },
    { 41, 1280, 720, 1000, 148500, 1980, 750, 440, 40, 5, 5 }, { 47, 1280, 720, 1200, 148500, 1650, 750, 110, 40, 5, 5 }, { 63, 1920, 1080, 1200, 297000, 2200, 1125, 88, 44, 4, 5 }, { 64, 1920, 1080, 1000, 297000, 2640, 1125, 528, 44, 4, 5 },
    { 89, 2560, 1080, 500, 0 }, { 90, 2560, 1080, 600, 0 }, { 91, 2560, 1080, 1000, 0 }, { 92, 2560, 1080, 1200, 0 }, { 93, 3840, 2160, 240, 0 }, { 94, 3840, 2160, 250, 0 }, { 95, 3840, 2160, 300, 0 }, { 96, 3840, 2160, 500, 0 }, { 97, 3840, 2160, 600, 0 }, { 101, 4096, 2160, 500, 0 }, { 102, 4096, 2160, 600, 0 },
    { 117, 3840, 2160, 1000, 0 }, { 118, 3840, 2160, 1200, 0 }, { 124, 5120, 2160, 300, 0 }, { 125, 5120, 2160, 500, 0 }, { 126, 5120, 2160, 600, 0 }, { 127, 5120, 2160, 1000, 0 } };
static int sum0(const u8 *p, int n) { u8 s = 0; while (n--) s += *p++; return !s; }
static int add(MonMode *o, int n, int max, MonMode m) {
    int i; if (m.w < 640 || m.h < 400 || m.w > 16384 || m.h > 16384 || m.hz < 200 || m.hz > 10000) return n;
    for (i = 0; i < n; i++) if (o[i].w == m.w && o[i].h == m.h && abs(o[i].hz - m.hz) < 5) { if (!o[i].khz && m.khz) { m.first |= o[i].first; o[i] = m; } else o[i].first |= m.first; return n; }
    if (n < max) o[n++] = m; return n;
}
static int rate_of(int khz, int W, int H) { return W && H ? (int)(((u64)(u32)khz * 20000 / ((u64)W * H) + 1) / 2) : 0; }
/* a "detailed timing": 18 bytes, in the first part and in CTA-861 */
static int detailed(const u8 *t, MonMode *m) {
    memset(m, 0, sizeof *m); if (!(m->khz = (t[0] | t[1] << 8) * 10) || t[17] & 0x80) return 0; m->w = t[2] | (t[4] & 0xF0) << 4; m->W = m->w + (t[3] | (t[4] & 15) << 8); m->h = t[5] | (t[7] & 0xF0) << 4; m->H = m->h + (t[6] | (t[7] & 15) << 8);
    m->hf = t[8] | (t[11] & 0xC0) << 2; m->hs = t[9] | (t[11] & 0x30) << 4; m->vf = t[10] >> 4 | (t[11] & 12) << 2; m->vs = (t[10] & 15) | (t[11] & 3) << 4; m->hneg = !(t[17] & 2); m->vneg = !(t[17] & 4); if ((t[17] & 0x18) != 0x18) m->hneg = m->vneg = 0;
    m->hz = rate_of(m->khz, m->W, m->H); return 1;
}
/* the same in DisplayID: 20 bytes, one less than the number each. unit: kHz of one step of the clock */
static int did_timing(const u8 *t, int unit, MonMode *m) {
    memset(m, 0, sizeof *m); if (t[3] & 0x10) return 0; m->khz = ((t[0] | t[1] << 8 | t[2] << 16) + 1) * unit; m->first = t[3] >> 7; m->w = (t[4] | t[5] << 8) + 1; m->W = m->w + (t[6] | t[7] << 8) + 1; m->hf = ((t[8] | t[9] << 8) & 0x7FFF) + 1; m->hneg = !(t[9] & 0x80); m->hs = (t[10] | t[11] << 8) + 1;
    m->h = (t[12] | t[13] << 8) + 1; m->H = m->h + (t[14] | t[15] << 8) + 1; m->vf = ((t[16] | t[17] << 8) & 0x7FFF) + 1; m->vneg = !(t[17] & 0x80); m->vs = (t[18] | t[19] << 8) + 1; m->hz = rate_of(m->khz, m->W, m->H); return 1;
}
static int displayid(const u8 *p, const u8 *e, MonMode *o, int n, int max) {
    MonMode m; while (p + 3 <= e && p + 3 + p[2] <= e && (p[0] || p[2])) { const u8 *t = p + 3, *z = t + p[2]; if (p[0] == 3 || p[0] == 0x22) for (; t + 20 <= z; t += 20) if (did_timing(t, p[0] == 3 ? 10 : 1, &m)) n = add(o, n, max, m); p = z; } return n;
}
static int by_number(int v, MonMode *o, int n, int max) {
    int i; MonMode m; if (v > 128 && v < 193) v &= 127; for (i = 0; i < (int)(sizeof vics / sizeof *vics); i++) if (vics[i].vic == v) { memset(&m, 0, sizeof m); m.w = vics[i].w; m.h = vics[i].h; m.hz = vics[i].hz; m.khz = vics[i].khz; m.W = vics[i].W; m.H = vics[i].H; m.hf = vics[i].hf; m.hs = vics[i].hs; m.vf = vics[i].vf; m.vs = vics[i].vs; m.hneg = m.vneg = v < 4; n = add(o, n, max, m); } return n;
}
static int cta(const u8 *b, MonMode *o, int n, int max) {
    int i, k, d = b[2]; MonMode m; if (d >= 4 && d <= 127) { for (i = 4; i < d; i += 1 + (b[i] & 31)) { int tag = b[i] >> 5, len = b[i] & 31; if (i + 1 + len > d) break;
            if (tag == 2) for (k = 1; k <= len; k++) n = by_number(b[i + k], o, n, max);
            if (tag == 7 && len > 21 && b[i + 1] == 0x22 && did_timing(b + i + 3, 1, &m)) n = add(o, n, max, m); }
        for (i = d; i + 18 <= 127 && (b[i] | b[i + 1]); i += 18) if (detailed(b + i, &m)) n = add(o, n, max, m); }
    return n;
}
/* all that the monitor lists, the largest first, and of one size the fastest first. size: how many bytes there are of its description */
int edid_modes(const u8 *e, int size, MonMode *o, int max) {
    static const struct { u8 at, bit; u16 w, h, hz; } old[] = { { 35, 5, 640, 480, 599 }, { 35, 0, 800, 600, 603 }, { 36, 6, 800, 600, 750 }, { 36, 3, 1024, 768, 600 }, { 36, 1, 1024, 768, 750 }, { 36, 0, 1280, 1024, 750 } };
    int n = 0, i, k, b; MonMode m; if (size < 128 || e[0] || e[1] != 255 || e[7]) return 0;
    for (i = 54; i < 126; i += 18) if (detailed(e + i, &m)) { m.first = i == 54; n = add(o, n, max, m); }
    for (b = 1; b <= e[126] && (b + 1) * 128 <= size; b++) { const u8 *x = e + b * 128; if (!sum0(x, 128)) continue; if (x[0] == 2) n = cta(x, o, n, max); else if (x[0] == 0x70 && x[2] <= 121) n = displayid(x + 5, x + 5 + x[2], o, n, max); }
    memset(&m, 0, sizeof m); for (i = 38; i < 54; i += 2) if (e[i] > 1 && (e[i] != 1 || e[i + 1] != 1)) { static const u8 a[] = { 10, 3, 4, 9 }, c[] = { 16, 4, 5, 16 }; int r = e[i + 1] >> 6; m.w = (e[i] + 31) * 8; m.h = r == 0 && e[19] < 3 ? m.w : m.w * a[r] / c[r]; m.hz = ((e[i + 1] & 63) + 60) * 10; n = add(o, n, max, m); }
    for (i = 0; i < 6; i++) if (e[old[i].at] >> old[i].bit & 1) { m.w = old[i].w; m.h = old[i].h; m.hz = old[i].hz; n = add(o, n, max, m); }
    for (i = 1; i < n; i++) { m = o[i]; for (k = i; k && ((i64)o[k - 1].w * o[k - 1].h < (i64)m.w * m.h || (o[k - 1].w == m.w && o[k - 1].h == m.h && o[k - 1].hz < m.hz)); k--) o[k] = o[k - 1]; o[k] = m; } return n;
}
static int alike(int w, int h, int a, int b) { i64 x = (i64)w * b, y = (i64)a * h; x -= y; if (x < 0) x = -x; return x * 40 < y; }      /* the same shape, within 2.5 % */
/* The size it is made for. The first mode of the list is what the maker prefers, but over HDMI some wide monitors put a half one there for old devices, so a larger one of the same shape wins */
int edid_native(const u8 *e, int size, int *w, int *h) {
    static MonMode m[64]; int i, n = edid_modes(e, size, m, 64), f = -1; for (i = 0; i < n; i++) if (m[i].first && (f < 0 || !m[f].khz)) f = i; if (f < 0) return 0; *w = m[f].w; *h = m[f].h;
    for (i = 0; i < n; i++) if (m[i].khz && m[i].w > *w && alike(m[i].w, m[i].h, *w, *h)) *w = m[i].w, *h = m[i].h; return 1;
}
/* the fastest it can follow, from its limits (0: it does not say) */
int edid_fastest(const u8 *e, int size) { int i; if (size >= 128) for (i = 54; i < 126; i += 18) if (!e[i] && !e[i + 1] && e[i + 3] == 0xFD) return e[i + 6] + (e[i + 4] & 2 ? 255 : 0); return 0; }
/* From the sizes that the graphics firmware offers (s: width, height, ...): the best for a monitor made for w x h. Itself; else the largest of the same shape that fits; else the largest that fits. -1: none */
int edid_pick(const int *s, int n, int w, int h) {
    int i, r, best = -1; for (r = 0; r < 3 && best < 0; r++) for (i = 0; i < n; i++) { int a = s[i * 2], b = s[i * 2 + 1]; if (a <= 0 || b <= 0 || a > w || b > h || (r == 0 && (a != w || b != h)) || (r == 1 && !alike(a, b, w, h)) || (r == 1 && (i64)a * b * 4 < (i64)w * h)) continue; if (best < 0 || (i64)a * b > (i64)s[best * 2] * s[best * 2 + 1]) best = i; } return best;
}
