/* What hangs on a DisplayPort connector, asked over its slow side channel (AUX): a monitor or a dock, how fast the line to it may be, and the monitor behind it. For "monitor report"
 * on AMD's display engine DCN 2.1. The way to ask: Linux, dce_aux.c; what the answers mean: drm_dp.h and the EDID standard. Two small things are written to the other side: "wake up",
 * and "one monitor, please" when it was left in the mode for several (MST), in which it does not show us a monitor. Test: tests/host/dock_test.c */
#ifndef DOCK_TEST
#include "kernel.h"
static volatile u32 *regs;
static u32 rd(u32 r) { return regs[0x34C0 + r]; }
static void wr(u32 r, u32 v) { regs[0x34C0 + r] = v; }
#endif
enum { A_CTL, A_SW, A_ARB, A_INT, A_STAT, A_DATA = 6, NATIVE = 8, READ = 1, MOT = 4 };
static u32 A, last_;                                                  /* the first register of this AUX engine; its state after the last question */
static int until(u32 r, u32 bit, int on) { int i; for (i = 0; i < 500; i++) { if (!(rd(r) & bit) == !on) return 1; udelay(10); } return 0; }
/* One question of at most 16 bytes. Back comes the number of bytes, -1 no answer, -2 "no", -3 "later" */
static int once(int cmd, u32 at, u8 *b, int n) {
    int i, w = !(cmd & READ), k; u32 s, c;
    wr(A + A_INT, rd(A + A_INT) | 2); if (!until(A + A_STAT, 1, 0)) return -1;
    c = rd(A + A_SW) & ~0x1F00F1u; wr(A + A_SW, c | (u32)((n ? 4 : 3) + (w ? n : 0)) << 16);
    wr(A + A_DATA, 0x80000000u | ((u32)cmd << 4 | (at >> 16 & 15)) << 8); wr(A + A_DATA, (at >> 8 & 255) << 8); wr(A + A_DATA, (at & 255) << 8); if (n) wr(A + A_DATA, (u32)(n - 1) << 8);
    for (i = 0; w && i < n; i++) wr(A + A_DATA, (u32)b[i] << 8);
    wr(A + A_SW, rd(A + A_SW) | 1); k = until(A + A_STAT, 1, 1); s = last_ = rd(A + A_STAT); if (!k || s & 0xD042F0) return -1;      /* unplugged, too late, or not to be understood */
    if (!(k = s >> 24 & 31)) return -1;
    wr(A + A_DATA, 0); wr(A + A_DATA, 0x80000000u); wr(A + A_DATA, 0x80000001u); s = rd(A + A_DATA) >> 12 & 15; if (s) return (s & 3) == 1 || (s & 12) == 4 ? -2 : -3;
    if (--k > n) return -1; for (i = 0; i < k; i++) { u8 x = (u8)(rd(A + A_DATA) >> 8); if (!w) b[i] = x; } return w ? n : k;
}
static int ask(int cmd, u32 at, u8 *b, int n) { int i, r = -1, no = 0; for (i = 0; i < 32; i++) { r = once(cmd, at, b, n); if (r >= 0 || r == -2) return r; if (r == -1 && ++no == 4) return r; udelay(500); } return r; }
static int get(u32 at, u8 *b, int n) { int k = 0, r; while (k < n) { r = ask(NATIVE | READ, at + k, b + k, n - k > 16 ? 16 : n - k); if (r <= 0) return k ? k : r ? r : -1; k += r; } return k; }
static int take(void) {                                               /* the engine is shared with a small processor in the graphics chip: ask for it first */
    if ((rd(A + A_ARB) >> 2 & 3) == 2) return 0;
    if (!(rd(A + A_CTL) & 1)) { u32 v = rd(A + A_CTL) | 1; wr(A + A_CTL, v | 16); until(A + A_CTL, 32, 1); wr(A + A_CTL, v & ~16u); until(A + A_CTL, 32, 0); }
    wr(A + A_ARB, rd(A + A_ARB) | 0x10000); return (rd(A + A_ARB) >> 2 & 3) == 1;
}
static void give(void) { wr(A + A_ARB, (rd(A + A_ARB) & ~0x10000u) | 0x20000); }
static int edid_(u8 *e, int from) {                                    /* the monitor's own description, 128 bytes of it */
    int k = 0, r = 0, z = 0; u8 at = (u8)from; if ((r = ask(MOT, 0x50, &at, 1)) >= 0) while (k < 128) { r = ask(READ | (k + 16 >= 128 ? 0 : MOT), 0x50, e + k, 128 - k > 16 ? 16 : 128 - k); if (r < 0 || (!r && ++z > 20)) break; k += r; }
    if (k < 128) { ask(READ, 0x50, 0, 0); return r < 0 ? r : -1; } for (r = z = 0; r < 128; r++) z += e[r]; return (!from && (e[0] || e[1] != 255 || e[7])) || z & 255 ? 0 : 1;
}
static int edid(u8 *e) { return edid_(e, 0); }
static const char *why(int r) { return r == -2 ? "it says no" : r == -3 ? "it says later, again and again" : "no answer"; }
static void dock_ask(int i) {
    static const char *const kind[] = { "DisplayPort", "VGA", "DVI or HDMI", "something else" }; u8 c[16], s[16], e[128], x, m = 0; int r, k; u32 hz;
    printf(T_HI "     asked over its side channel: "); if ((r = get(0, c, 16)) < 16) { printf(T_BAD "%s" T_TEXT "  state %08x pad %08x arb %08x\n", why(r), last_, rd(0x28D0 + i * 4), rd(A + A_ARB)); return; }
    printf(T_TEXT "DisplayPort %d.%d, %d.%02d Gbit/s on %d lines, %s\n      ", c[0] >> 4, c[0] & 15, c[1] * 27 / 100, c[1] * 27 % 100, c[2] & 31, c[5] & 1 ? kind[c[5] >> 1 & 3] : "a monitor itself"); for (k = 0; k < 16; k++) printf(" %02x", c[k]); printf("\n");
    get(0x21, &m, 1); x = 0; get(0x111, &x, 1); memset(s, 0, 16); get(0x200, s, 8); printf("      %s (%02x %02x), %d behind it, line %02x %02x %02x %02x", m & 1 ? "can feed several monitors" : "one monitor only", m, x, (s[0] & 63) | (s[0] >> 1 & 64), s[2], s[3], s[4], s[5]);
    memset(s, 0, 16); get(0x100, s, 2); get(0x600, s + 2, 1); get(0x500, s + 3, 9); s[12] = 0; for (k = 6; k < 12; k++) if (s[k] < 32 || s[k] > 126) s[k] = s[k] ? '?' : 0; printf(", set to %02x %02x, power %02x, maker %02x%02x%02x %s\n", s[0], s[1], s[2], s[3], s[4], s[5], (char *)s + 6);
    memset(s, 0, 16); r = get(0xF0000, s, 8); if (r == 8 && s[0]) { printf("      an amplifier in between:"); for (k = 0; k < 8; k++) printf(" %02x", s[k]); printf("\n"); }
    if (x) { x = 0; ask(NATIVE, 0x111, &x, 1); udelay(20000); } x = 1; ask(NATIVE, 0x600, &x, 1); udelay(5000);
    if ((r = edid(e)) < 1) { printf(T_BAD "      no monitor to be seen behind it: %s" T_TEXT "\n", r ? why(r) : "its description is damaged"); return; }
    { u8 *t = e + 54; char n[14] = "no name"; int w = t[2] | (t[4] & 0xF0) << 4, h = t[5] | (t[7] & 0xF0) << 4, W = w + (t[3] | (t[4] & 15) << 8), H = h + (t[6] | (t[7] & 15) << 8), j; hz = (u32)(t[0] | t[1] << 8) * 10;
      for (k = 54; k < 126; k += 18) if (!e[k] && !e[k + 1] && e[k + 3] == 0xFC) { for (j = 0; j < 13 && e[k + 5 + j] > 31; j++) n[j] = e[k + 5 + j] < 127 ? (char)e[k + 5 + j] : '?'; n[j] = 0; }
      printf(T_OK "      monitor %s" T_TEXT ": %d x %d, %u.%u a second, %u MHz, %d x %d with borders\n", n, w, h, W && H ? (u32)((u64)hz * 1000 / (W * H)) : 0, W && H ? (u32)((u64)hz * 10000 / (W * H) % 10) : 0, hz / 1000, W, H); }
}
/* wakes what hangs there and looks whether a monitor is behind it. o: how the line stands. 1: a monitor, 0: none, -1: no answer */
static int dock_wake_(char *o) { u8 x = 0, s[8], e[128]; int r = -1; memset(s, 0, 8); if (get(0, s, 1) == 1) { ask(NATIVE, 0x111, &x, 1); x = 1; ask(NATIVE, 0x600, &x, 1); udelay(20000); r = edid(e) == 1; get(0x100, s, 2); get(0x202, s + 2, 3); }
    snprintf(o, 60, "%s, set to %02x %02x, line %02x %02x %02x", r < 0 ? "no answer" : r ? "a monitor" : "no monitor", s[0], s[1], s[2], s[3], s[4]); return r; }
static u32 pad_; static int eng_;
static int hold(int i) {                                              /* the engine that belongs to connector i, switched on and ours */
    int k; for (k = 0; k < 5; k++) { A = 0x1F50 + k * 0x1C; if (rd(A) & 1 && (int)(rd(A) >> 20 & 7) == i) break; } if (k == 5) k = i, A = 0x1F50 + k * 0x1C;
    eng_ = k; pad_ = rd(0x28D0 + k * 4); if (!(pad_ & 0x10000)) wr(0x28D0 + k * 4, pad_ | 0x10000); return take();
}
static void let(void) { give(); if (!(pad_ & 0x10000)) wr(0x28D0 + eng_ * 4, pad_); }
static int with(int i, char *o) {                                     /* o: 0 a report on the screen, else dock_wake_ */
    int r = -1; if (hold(i)) { if (o) r = dock_wake_(o); else dock_ask(eng_), r = 0; } else if (o) strcpy(o, "in use"); else printf(T_BAD "     its side channel is in use by the graphics chip  %08x" T_TEXT "\n", rd(A + A_ARB)); let(); return r; }
static void dock_say_(int i) { with(i, 0); }
#ifndef DOCK_TEST
void dock_say(volatile u32 *r, int i) { regs = r; dock_say_(i); }
int dock_wake(volatile u32 *r, int i, char *o) { regs = r; return with(i, o); }
/* for dcn.c: the side channel for as long as it takes */
int dock_hold(volatile u32 *r, int i) { if (r) regs = r; return hold(i); }
void dock_let(void) { let(); }
int dock_get(u32 at, u8 *b, int n) { return get(at, b, n); }
int dock_put(u32 at, u8 *b, int n) { return ask(NATIVE, at, b, n); }
int dock_edid(u8 *e) { return edid(e); }
int dock_edid_more(u8 *e) { return edid_(e, 128); }
#endif
