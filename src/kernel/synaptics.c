/* Synaptics touchpads on the PS/2 port, as in ThinkPads (the T14 of 2020 has one). Until they are asked in their own way they pretend to be a simple mouse:
 * one finger moves the pointer, and nothing is known about the others. Here they are asked for the places of the fingers, which go to gesture.c as those of
 * the touchpads in newer laptops (touchpad.c) do. The TrackPoint and its three buttons hang on the touchpad and come through it.
 *
 * kbd.c has the port. It calls syn_start() when it found one, syn_byte() for every byte (from its timer), and syn_end(). What was understood waits in a
 * queue for the main program, syn_poll(). How they talk was learned from Linux' drivers/input/mouse/synaptics.c.
 * tests/host/synaptics_test.c has a pretend one.
 */
#include "kernel.h"
#include "gesture.h"
int touchpad_wanted(void); int aux_send(int c); int aux_answer(int *v); void mouse_input(int dx, int dy, int wheel, int b);
static struct { u32 id, model, caps, ext, ext0c, ext10; int x0, x1, y0, y1, rx, ry, on, image; } S;
static int syn_use = 1, syn_frames, syn_guest, syn_far;

/* a question or an order is a byte, sent in four parts as if they were settings of a mouse */
static int sliced(int c) { int i; if (!aux_send(0xE6)) return 0; for (i = 6; i >= 0; i -= 2) if (!aux_send(0xE8) || !aux_send(c >> i & 3)) return 0; return 1; }
static int ask(int c, u32 *v) { int a[3], i; if (!sliced(c) || !aux_send(0xE9)) return 0; for (i = 0; i < 3; i++) if (!aux_answer(&a[i])) return 0; *v = (u32)a[0] << 16 | a[1] << 8 | a[2]; return 1; }
static int order(int c, int kind) { return sliced(c) && aux_send(0xF3) && aux_send(kind); }      /* 14: how it works, C8: more than one finger, 28: for the TrackPoint */
static int full(void) { return (S.id & 15) << 8 | (S.id >> 16 & 255); }                          /* its version, 7.5 is 705 */

/* with the port to ourselves. 1: it tells where the fingers are now. 0: it is a mouse, as before */
int syn_start(void) {
    u32 v; int more; memset(&S, 0, sizeof S); if (!ask(0, &v) || (v >> 8 & 255) != 0x47) return 0; S.id = v;
    if (!ask(3, &S.model) || !(S.model & 0x80) || full() < 0x705) return 0;                        /* older ones speak otherwise */
    if (ask(1, &v) && v >> 17 & 1) ask(0x10, &S.ext10);
    if (!ask(2, &S.caps) || !(S.caps >> 23 & 1)) return 0; more = S.caps >> 20 & 7;
    if (more >= 1 && ask(9, &S.ext) && (S.ext >> 12 & 15) > 8) S.ext &= ~0xF000u; if (more >= 4) ask(0x0C, &S.ext0c);
    S.x0 = 1472; S.x1 = 5472; S.y0 = 1408; S.y1 = 4448; S.rx = 42; S.ry = 42;
    if (ask(8, &v) && v >> 16 && v & 255 && v & 0x8000) S.rx = v >> 16, S.ry = v & 255;           /* units in a millimetre */
#define PLACE(x, y) x = (int)(v >> 16) << 5 | (v >> 8 & 15) << 1, y = (int)(v & 255) << 5 | (v >> 8 & 0xF0) >> 3
    if (more >= 5 && S.ext0c >> 17 & 1 && ask(0x0D, &v)) PLACE(S.x1, S.y1); if (S.ext0c >> 13 & 1 && (more >= 7 || full() == 0x801) && ask(0x0F, &v)) PLACE(S.x0, S.y0);
    if (S.x1 < S.x0 + 1000 || S.y1 < S.y0 + 500) S.x0 = 1472, S.x1 = 5472, S.y0 = 1408, S.y1 = 4448;
    S.image = S.ext0c >> 11 & 1; if (!S.image && !(S.ext0c >> 19 & 1)) return 0;                    /* knows only one finger: as a mouse it scrolls at least */
    if (!order(0xC1, 0x14) || !order(3, 0xC8)) { order(0, 0x14); return 0; }                        /* places, 80 times a second, with the width of the finger */
    order(0xF4, 0x28); S.on = 1; return 1;                                                         /* the TrackPoint behind it may speak too */
}
void syn_end(void) { if (S.on) order(0, 0x14); S.on = 0; }                                         /* a mouse again, for the firmware */
int syn_on(void) { return S.on; }

/* ---- what it says: six bytes at a time ---- */
typedef struct { Touch t[4]; int n, press; u32 at; } Frame; static Frame fq[32]; static volatile int fqh, fqt; static u8 pk[6]; static int pn, bad, was;
static struct { int x, y, z, got; } other; static int count, stick, extra, phys, down_, touching; static struct { int id, x, y; } slot[2]; static int ids;
static void buttons_(void) { mouse_input(0, 0, 0, stick | extra | phys); }
static int dist(int a, int b, int c, int d) { a -= c; b -= d; return (a < 0 ? -a : a) + (b < 0 ? -b : b); }
/* the touchpad says where two fingers are, but not which is which: the nearest to where they were */
static void who(Touch *t, int n) {
    int i, a, b, near_ = 1200, u[2] = { -1, -1 };
    if (n == 2 && slot[0].id && slot[1].id) { a = dist(t[0].x, t[0].y, slot[0].x, slot[0].y) + dist(t[1].x, t[1].y, slot[1].x, slot[1].y); b = dist(t[0].x, t[0].y, slot[1].x, slot[1].y) + dist(t[1].x, t[1].y, slot[0].x, slot[0].y); u[0] = b < a; u[1] = !u[0]; }
    else if (slot[0].id || slot[1].id) { int k = slot[0].id && slot[1].id ? (dist(t[0].x, t[0].y, slot[0].x, slot[0].y) <= dist(t[0].x, t[0].y, slot[1].x, slot[1].y) ? 0 : 1) : slot[0].id ? 0 : 1; if (n == 1) u[0] = k; else { i = dist(t[0].x, t[0].y, slot[k].x, slot[k].y) <= dist(t[1].x, t[1].y, slot[k].x, slot[k].y) ? 0 : 1; u[i] = k; u[!i] = !k; } }
    else u[0] = 0, u[1] = 1;
    for (i = 0; i < n; i++) { int s = u[i]; if (!slot[s].id || dist(t[i].x, t[i].y, slot[s].x, slot[s].y) > near_) slot[s].id = ++ids; t[i].id = slot[s].id; slot[s].x = t[i].x; slot[s].y = t[i].y; } if (n == 1) slot[!u[0]].id = 0;
}
static int across(int x) { x = (x - S.x0) * 100 / S.rx; return x < 0 ? 0 : x; } static int downw(int y) { y = (S.y1 - y) * 100 / S.ry; return y < 0 ? 0 : y; }      /* 1/100 mm from the top left; it counts from the bottom */
static void place(Touch *t, int x, int y) { if (x > 6143) x = x == 6143 ? S.x1 : x - 8192; if (y > 6143) y = y == 6143 ? S.y1 : y - 8192; t->x = across(x); t->y = downw(y); t->palm = 0; }
static void packet(void) {
    int w = (pk[0] & 0x30) >> 2 | (pk[0] & 4) >> 1 | (pk[3] & 4) >> 2, x, y, z, n, i, all; Frame f;
    if ((pk[0] & 0xFC) == 0x84 && (pk[3] & 0xCC) == 0xC4) {                                         /* from the TrackPoint: a packet of a mouse, wrapped */
        int b = pk[1]; if (!(b & 8) || b & 0xC0) return; stick = b & 7; syn_guest++; mouse_input(pk[4] - (b << 4 & 0x100), -(pk[5] - (b << 3 & 0x100)), 0, stick | extra | phys); return; }
    if (w == 2) { int k = pk[5] >> 4 & 3; if (k == 1) other.x = ((pk[4] & 15) << 8 | pk[1]) << 1, other.y = ((pk[4] & 0xF0) << 4 | pk[2]) << 1, other.z = ((pk[3] & 0x30) | (pk[5] & 15)) << 1, other.got = 1; else if (k == 2) count = pk[1]; return; }      /* the second finger, or how many there are */
    x = (pk[3] & 0x10) << 8 | (pk[1] & 15) << 8 | pk[4]; y = (pk[3] & 0x20) << 7 | (pk[1] & 0xF0) << 4 | pk[5]; z = pk[2]; syn_frames++;
    /* buttons: the pad itself pressed down, and in the ThinkPads those above it, which belong to the TrackPoint */
    f.press = 0; all = stick | extra | phys; if (S.ext0c >> 20 & 1 || S.ext0c >> 8 & 1) f.press = (pk[0] ^ pk[3]) & 1; else { phys = pk[0] & 3; if (S.caps >> 18 & 1) phys |= ((pk[0] ^ pk[3]) & 1) << 2; }
    if ((i = S.ext >> 12 & 15)) { int bits = (i + 1) >> 1, mask = (1 << bits) - 1, e; if ((pk[0] ^ pk[3]) & 2) { e = (pk[4] & mask) | (pk[5] & mask) << bits; extra = (e & 1) | (e >> 2 & 1) << 1 | (e >> 1 & 1) << 2; } else if (full() != 0x801 && full() != 0x802) extra = 0; }
    if ((stick | extra | phys) != all) buttons_();
    /* fingers */
    if (z >= 30) touching = 1; else if (z < 25) touching = 0; n = !touching ? 0 : w >= 4 ? 1 : w == 0 ? 2 : w == 1 ? (count > 2 ? count : 3) : 1; if (n > 4) n = 4; if (n < 2) other.got = 0, count = 0; else if (!other.got) n = 1;
    if (n) { place(&f.t[0], x, y); f.t[0].palm = w >= 10 && z >= 200; if (n > 1) { place(&f.t[1], other.x, other.y); if (!S.image) { int a0 = f.t[0].x, b0 = f.t[1].x, a1 = f.t[0].y, b1 = f.t[1].y; f.t[0].x = a0 < b0 ? a0 : b0; f.t[1].x = a0 < b0 ? b0 : a0; f.t[0].y = a1 < b1 ? a1 : b1; f.t[1].y = a1 < b1 ? b1 : a1; } }
        who(f.t, n > 1 ? 2 : 1); for (i = 2; i < n; i++) { f.t[i].x = (f.t[0].x + f.t[1].x) / 2; f.t[i].y = (f.t[0].y + f.t[1].y) / 2 + (i - 2) * 100; f.t[i].palm = 0; f.t[i].id = 1000000 + i; } }      /* the third is somewhere between them; it does not say where */
    else slot[0].id = slot[1].id = 0;
    if (!n && !was && f.press == down_) return; was = n; down_ = f.press; f.n = n; f.at = (u32)ticks_ms(); i = (fqh + 1) & 31; if (i == fqt) { fqh = (fqh + 31) & 31; i = (fqh + 1) & 31; } fq[fqh] = f; fqh = i;      /* full: the newest counts */
}
/* 1: it has lost its way, or started anew by itself, and has to be told everything again */
int syn_byte(int b) {
    static int last; int ok = pn == 0 ? (b & 0xC8) == 0x80 : pn == 3 ? (b & 0xC8) == 0xC0 : 1, again = last == 0xAA && !b && !pn; last = b;
    if (!ok) { pn = 0; syn_far++; if ((b & 0xC8) == 0x80) pk[pn++] = b; bad++; if (bad > 60 || again) { bad = 0; last = 0; return 1; } return 0; }
    pk[pn++] = b; if (pn == 6) pn = 0, bad = 0, packet(); return 0;
}
void syn_fresh(void) { pn = bad = 0; other.got = count = stick = extra = phys = down_ = touching = was = 0; slot[0].id = slot[1].id = 0; }
void syn_late(void) { pn = 0; }
/* from the main program (pointer.c) */
void syn_poll(int gestures) {
    static u32 at; static int first = 1; if (!S.on) return; if (first) first = 0, syn_use = touchpad_wanted(); if (fqt == fqh) { u32 t = (u32)ticks_ms(); if (gesture_active() && t - at > 1000 && was) was = 0, slot[0].id = slot[1].id = 0, gesture_frame(t, 0, 0, 0); gesture_tick(ticks_ms()); return; }
    gesture_size(across(S.x1), downw(S.y0));
    while (fqt != fqh) { Frame f = fq[fqt]; fqt = (fqt + 1) & 31; at = (u32)ticks_ms(); if (syn_use) gesture_frame(f.at, f.t, gestures || f.n < 1 ? f.n : 1, f.press); }
}
void syn_set(int on) { syn_use = on; gesture_reset(); }
int syn_reports(void) { return syn_frames; }
const char *syn_status(void) {
    static char b[200]; if (!S.on) return 0; if (!syn_use) return "Synaptics on the PS/2 port, switched off (mouse touchpad on)";
    snprintf(b, sizeof b, "Synaptics %d.%d on the PS/2 port, %d x %d mm, %s; %d reports, TrackPoint %d, lost %d", S.id & 15, (int)(S.id >> 16 & 255), across(S.x1) / 100, downw(S.y0) / 100, S.image ? "up to five fingers" : "two fingers", syn_frames, syn_guest, syn_far); return b;
}
