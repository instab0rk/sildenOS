/* src/kernel/dcn.c with dock.c and atom.c against a graphics chip and a dock made of paper: does it find the right transmitter, train the line (also when the other side wants it stronger, or cannot
 * read the slower one), and leave the registers as the DisplayPort line and a 1920 x 1080 picture need them; and does it clean up when it fails. The laptop's own pipe must stay as it is.
 * gcc -w -O1 -fsanitize=address,undefined -Isrc/kernel -o /tmp/dc tests/host/dcn_test.c && /tmp/dc */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64;
#define T_HI ""
#define T_BAD ""
#define T_OK ""
#define T_TEXT ""
#define T_SUB ""
#define DOCK_TEST
#define DCN_TEST
#define ATOM_TEST
#define O 0x34C0
static u32 R[0x20000]; static u8 dpcd[0x100000], ed[256], fifo[32], rep[32]; static int at, rat, nrep, off, want, onlyfast, never, errors; static u64 clock_; static u32 was[0x20000]; enum { B = O + 0x1F50 + 3 * 0x1C };
static int mst_, trig; static u8 table[64];
#define D dpcd
#define bad pbad
#include "paper_dock.h"
#undef bad
#undef D
static void udelay(u64 u) { if (wait_ > 0) { wait_ -= (int)(u / 1000); if (wait_ <= 0) wait_ = 0; }  clock_ += u; R[O + 0x1B4C + 0x80] = R[O + 0x1B41 + 0x80] & 1 ? (u32)(clock_ / 16667) : 0; } static u64 ticks_ms(void) { return clock_ / 1000; }
/* the transmitter: its program leaves what it was told at 0xF010 */
static int strong(void) { return (R[0xF010] >> 8 & 255) == 11 ? R[0xF010] >> 16 & 255 : 0; }
static void line(void) {
    int pat = (dpcd[0x102] & 15) == 7 ? 4 : dpcd[0x102] & 3, hw = R[O + 0x2518] & 3, tr = !(R[O + 0x2508] & 16), i, n = dpcd[0x101] & 31, act = R[0xF010] >> 8 & 255, good = (act == 1 || act == 11) && !never && (!onlyfast || dpcd[0x100] == 0x14) && (int)R[0xF011] == dpcd[0x100] * 2700; u8 lanes = 0;
    dpcd[0x204] = 0; if (!good) { dpcd[0x202] = 0; return; } if (pat == 1 && tr && hw == 0 && strong() >= want) lanes = 1; else if (pat > 1 && tr && hw == pat - 1 && strong() >= want) lanes = 7; else if (!pat && !tr) lanes = 7;
    dpcd[0x202] = 0; for (i = 0; i < n; i++) dpcd[0x202] |= lanes << i * 4; if (lanes == 7) dpcd[0x204] = 1; dpcd[0x206] = (want & 3) * 0x11 | (want >> 3) * 0x44; dpcd[0x205] = R[O + 0x250C] & 1 && lanes == 7 && R[O + 0x24AF] >> 8 & 16;      /* on the Yoga 6 the transmitter's program lets go of the stream (let_go) */
}
static void answer(void) {
    int n = R[B + 1] >> 16 & 31, cmd = fifo[0] >> 4, len = n > 3 ? fifo[3] + 1 : 0, i; u32 a = (fifo[0] & 15) << 16 | fifo[1] << 8 | fifo[2]; if (!(R[B + 2] & 0x10000)) errors++;
    if (cmd == 9) { if (a >= 0x200 && a < 0x210) line(); if (alen && !asent && !wait_) next(); rep[0] = 0; for (i = 0; i < len; i++) rep[1 + i] = dpcd[a + i]; nrep = 1 + len; } else if (cmd == 8) { if (a >= 0x1000 || a == 0x201) dock_wrote(a, fifo + 4, len); else if (a == 0x2C0) dpcd[a] &= ~fifo[4] & 0xFC; else for (i = 0; i < len; i++) dpcd[a + i] = fifo[4 + i]; if (a == 0x1C0) { for (i = 0; i < fifo[6] && fifo[5] + i < 64; i++) table[fifo[5] + i] = fifo[4]; if (fifo[5] + fifo[6] > 64) errors++; dpcd[0x2C0] |= 1; } rep[0] = 0; nrep = 1; }
    else if (a != 0x50) { rep[0] = 0x40; nrep = 1; } else if (cmd & 1) { rep[0] = 0; for (i = 0; i < len; i++) rep[1 + i] = ed[off++ & 255]; nrep = 1 + len; } else { off = fifo[4]; rep[0] = 0; nrep = 1; }
    R[B + 4] = 1 | nrep << 24;
}
static void let_go(void) { static u32 was_; u32 a = R[0xF010] >> 8 & 255; if (a == 1 && was_ != 1) R[O + 0x24AF] &= ~0x7F00u; was_ = a; }
static u32 chip_g(u32 r) { u32 v; let_go(); v = R[r]; if (r == B + 6) return (u32)(rat < nrep ? rep[rat++] : 0) << 8; if (r == B + 2 && v & 0x10000) v |= 4; if (r == O + 0x1ACF + 16) v |= (v & 2) << 1; if (r == O + 0x1B86 + 0x80) v |= (v & 1) << 8; if (r == O + 0x250C) v |= (v & 1 && R[O + 0x24AF] >> 8 & 16) << 16; { int f; for (f = 1; f < 4; f++) if (r == O + 0x210C + f * 0x100) v |= (v & 1 && R[O + 0x24AF] >> 8 & 1 << f) << 16; } return v; }
/* the transmitter changes over to another table: it has to be the one that the dock has */
static void sat(void) { u8 t[64]; int i, k, at = 1, id = 1; memset(t, 0, 64); for (i = 0; i < 4; i++) { u32 v = R[O + 0x253A + i / 2] >> (i & 1) * 16 & 0xFFFF; for (k = 0; k < v >> 8 && at < 64; k++) t[at++] = (u8)id; if (v >> 8) id++; } R[O + 0x253D] = 0; if (!R[O + 0x253A]) memset(table, 0, 64); if (memcmp(t, table, 64)) errors++, printf("the tables differ\n"); if ((R[O + 0x24AF] >> 16 & 7) != 5) errors++, printf("not in the mode for several\n"); dpcd[0x2C0] |= 2; }
static void chip_s(u32 r, u32 v) {
    let_go();
    if (r == B + 6) { if (v >> 31) at = 0, rat = v >> 16 & 31; if (v & 1) { rat = 0; return; } if (v >> 31 || at) { if (at < 32) fifo[at++] = v >> 8; } return; } if (r == B + 3 && v & 2) R[B + 4] &= ~1u; if (r == B) { R[r] = v & 16 ? v | 32 : v & ~32u; return; }
    if (r >= O && r < O + 0x4000 && (r < B || r > B + 6) && r != O + 0x28DC) { u32 q = r - O; if ((q >= 0x5E5 && q < 0x6C1) || (q >= 0xCC5 && q < 0xE30) || (q >= 0x1B2A && q < 0x1BAA) || (q >= 0x2068 && q < 0x2168) || (q >= 0x1271 && q < 0x128C) || q == 0x1385 || q == 0x528) { errors++; printf("wrote to the laptop's own pipe: %x\n", q); } }
    if (r >= 0xC0 + 0x80 && r < 0xC0 + 0x84) errors++; R[r] = v; if (r == O + 0x253D && v & 1) sat(); if (r == B + 1 && v & 1) { answer(); R[r] &= ~1u; }
}
#define rd(r) chip_g(O + (r))
#define wr(r, v) chip_s(O + (r), v)
#include "dock.c"
#define EDID_TEST
typedef long long i64;
#include "edid.c"
#include "dcn.h"
#include "mst.h"
#undef rd
#undef wr
#undef REG
static int dock_hold(volatile u32 *r, int i) { return hold(i); } static void dock_let(void) { let(); } static int dock_get(u32 a, u8 *b, int n) { return get(a, b, n); } static int dock_put(u32 a, u8 *b, int n) { return ask(NATIVE, a, b, n); } static int dock_edid(u8 *e) { return edid(e); } static int dock_edid_more(u8 *e) { return edid_(e, 128); }
#define at atom_at
#include "atom.c"
#undef at
#define g chip_g
#define s chip_s
#include "dcn.c"
#define MST_TEST
#define block mst_block
#include "mst.c"
#undef block
#undef g
#undef s
static u8 bios[0x2000]; static void w16(int a, int v) { bios[a] = v; bios[a + 1] = v >> 8; }
static void firmware(void) {
     int p; memset(bios, 0, sizeof bios); w16(0x48, 0x100); memcpy(bios + 0x104, "ATOM", 4); w16(0x11E, 0x200); w16(0x120, 0x400); w16(0x204 + 2 * 76, 0x800); w16(0x404 + 44, 0x600);
    bios[0x804] = 0; bios[0x805] = 36; p = 0x806;
#define E(x) bios[p++] = (x)
    E(58); w16(p, 0xF000); p += 2;                                    /* registers from 0xF000 on */
    E(1); E(1); w16(p, 0x10); p += 2; E(0);  E(1); E(1); w16(p, 0x11); p += 2; E(1);  E(1); E(1); w16(p, 0x12); p += 2; E(2);
    E(91);
    bios[0x602] = 1; bios[0x603] = 4; bios[0x606] = 3; { static const u16 t[3][3] = {{ 0x3114, 0x211E, 1 }, { 0x3113, 0x2220, 3 }, { 0x3213, 0x2121, 4 }}; int i; for (i = 0; i < 3; i++) { w16(0x608 + i * 16, t[i][0]); w16(0x60A + i * 16, 0x80 + i * 16); w16(0x60C + i * 16, t[i][1]); p = 0x680 + i * 16; E(1); E(4); E(0x90 + i); E(0); E(2); E(4); E(t[i][2]); E(1); E(255); } }
}
static int run(const char *name, int expect) {
    static char say[4000]; static DcnPic o[DCN_PICS]; int i, w = 0, h = 0, k, bad_ = 0; memset(o, 0, sizeof o); memset(R, 0, sizeof R); memset(dpcd, 0, sizeof dpcd); clock_ = 0; errors = 0; { static const u8 c[] = { 0x12, 0x14, 0xc2, 0x81, 1, 0x11, 1, 0x83, 0x2a, 0x3f, 4, 0, 0, 0, 0x84, 0 }; memcpy(dpcd, c, 16); }
    memset(ed, 0, 256); memset(ed + 1, 255, 6); { static const u8 t[18] = { 0x02, 0x96, 0x80, 0x96, 0x70, 0x38, 0x2D, 0x40, 0x30, 0x20, 0x35, 0, 0, 0, 0, 0, 0, 0x1A }; memcpy(ed + 54, t, 18); } for (k = i = 0; i < 127; i++) k += ed[i]; ed[127] = -k; firmware();
    R[O + 0x1F50 + 3 * 0x1C] = 1 | 3 << 20; R[O + 0x1F50] = 1; for (i = 0; i < 0xDC; i++) R[O + 0x5E5 + i] = 0x5000 + i; for (i = 0; i < 0x16B; i++) R[O + 0xCC5 + i] = 0x9000 + i; R[O + 0x1B41] = 0x10001; R[O + 0x1B87] = 24; R[0x141] = 154760000; R[0x142] = 598875000; R[O + 0x65F] = 162600; R[O + 0x5F3] = 0x2000; R[O + 0x2CA6] = 0x183333; R[0x160] = 1; R[O + 0xCEC] = 0;
    i = dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 9 << 20, o, 1, say, sizeof say); w = o->w; h = o->h; if (i != expect) bad_ = 1; if (errors) bad_ = 2; if (dcn_seen != expect) bad_ = 7; if (i != expect) { printf("FAIL %s: %s", name, say); return 1; }
#define T(r, v) if (R[r] != (u32)(v)) { bad_ = 3; printf("  %05x is %08x, not %08x\n", r, R[r], (u32)(v)); }
    if (expect) { T(O + 0x1BAA, 2199) T(O + 0x1BAF, 1124) T(O + 0x1BAB, 2112 | 192 << 16) T(O + 0x1BB6, 1121 | 41 << 16) T(0x145, 148500000) T(0x146, 598875000) T(0x144, 16) T(O + 0x6E7, 0xF4) T(O + 0x6E6, 0xA00000) T(O + 0x6C6, 1920 | 1080 << 16) T(O + 0x24AF, 3 << 28 | 0x1000) T(O + 0x2468, 0x111)
        T(O + 0x2554, 0) T(O + 0x254C, 2200 << 16 | 1125) T(O + 0x254D, 192 << 16 | 41) T(O + 0x254E, 44 << 16 | 5) T(O + 0x254F, 1920 << 16 | 1080) T(O + 0x250B, 1) T(O + 0x2511, 0x8000) T(O + 0x2512, 0x8000ULL * 148500 / (dpcd[0x100] * 27000)) T(O + 0x250C, 1) T(O + 0x1BC2, 0) T(O + 0x73B, 162600ULL * 154760 / 148500)
        T(O + 0x6CF, 0x2010) T(O + 0x1389, 1) T(O + 0x128C, 1) T(O + 0x128D, 15) if (dpcd[0x101] != 0x82 || dpcd[0x102] || dpcd[0x600] != 1 || w != 1920 || h != 1080) bad_ = 4; }
    else if (R[O + 0x1BC1] & 1 || R[O + 0x250C] & 1) bad_ = 5; if (R[O + 0x28DC] & 0x10000) bad_ = 6;
    if (expect && !bad_) { dcn_dark(); if (R[O + 0x1BC1] & 1 || R[O + 0x250C] & 1) bad_ = 8; R[O + 0x24B0] |= 1; if (dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 9 << 20, o, 1, say, sizeof say) != 1 || errors) bad_ = 9; dcn_dark(); }      /* pulled out and plugged in again; the line still counts as in use */
    printf("%s %s (%d)\n%s", bad_ ? "FAIL" : "ok  ", name, bad_, bad_ ? say : ""); return bad_;
}
/* another rate, from the second part of the monitor's description: 1920 x 1080 with 50 */
static int slower(void) {
    static char say[4000]; static DcnPic o[1]; int i, k, w, h, ok; memset(o, 0, sizeof o); errors = 0; ed[126] = 1; ed[128] = 2; ed[129] = 3; ed[130] = 6; ed[132] = 0x41; ed[133] = 31; for (k = i = 0; i < 127; i++) k += ed[i]; ed[127] = -k; for (k = 0, i = 128; i < 255; i++) k += ed[i]; ed[255] = -k; o->want.w = 1920; o->want.h = 1080; o->want.hz = 500;
    ok = dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 9 << 20, o, 1, say, sizeof say) == 1 && !errors && o->w == 1920 && o->h == 1080 && R[O + 0x1BAA] == 2639 && R[O + 0x1BAF] == 1124 && R[0x145] == 148500000 && o->hz == 500; dcn_dark(); o->want.hz = 1440; ok &= dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 9 << 20, o, 1, say, sizeof say) == 1 && R[O + 0x1BAA] == 2199 && o->hz == 600; dcn_dark();
    printf("%s 50 pictures a second, and what it does not list gives its own mode\n%s", ok ? "ok  " : "FAIL", ok ? "" : say); return !ok;
}
/* four monitors behind a dock, three engines for them, and a line that is too narrow for all at 60 */
static int several_(int n, int want_n) {
    static char say[6000]; static DcnPic o[DCN_PICS]; int i, bad_ = 0, sum = 0, k; memset(o, 0, sizeof o); memset(table, 0, 64); errors = pbad = 0; memset(given, 0, sizeof given); dpcd[0x21] = 1; dpcd[14] |= 0x80; memcpy(dpcd + 0x2200, dpcd, 16); dpcd[0x2201] = 30; dpcd[0x2203] |= 0x80; R[O + 0x20B0] = 1; R[O + 0x20AF] = 0x100; mst_ = 1;
    i = dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 64 << 20, o, n, say, sizeof say); if (i != want_n || errors || pbad) bad_ = 1; for (i = 1; i < 64; i++) sum += table[i] != 0; if (table[0] || sum < 40) bad_ = 2;
    if (o[0].w != 3840 || o[0].h != 1080 || o[1].w != 1920 || o[1].hz != 600 || o[2].w != 1920 || o[0].pitch != 3840 || o[1].off < 3840 * 1080 * 4) bad_ = 3; if (gport[1] != 1 || gport[2] != 2 || gport[3] != 24 || given[2] != 532) bad_ = 4; if (dpcd[0x100] != 30 || (R[O + 0x24AF] >> 8 & 0x7F) != (16 | 2 | 4) || !(dpcd[0x111] & 1)) bad_ = 5;
    for (k = 0; k < 3; k++) { u32 fe = "\4\1\2"[k], r = R[O + 0x2137 + fe * 0x100], p = O + 0x1BC1 + k * 0x80; double x = (r >> 26) + (r & 0x3FFFFFF) / 67108864.0, w = on_[k].m.khz * 24.0 * 128 / (432000.0 * 30 * 2); if (!(R[p] & 1) || x < w || x > w + 0.0001 || (R[O + 0x2068 + fe * 0x100] & 0x177) != (0x100 | (k + 1) * 0x11) || !(R[O + 0x210C + fe * 0x100] & 1)) bad_ = 6; if ((R[O + 0x607 + (k + 1) * 0xDC] & 0x3FFF) != o[k].pitch - 1 || R[O + 0x60A + (k + 1) * 0xDC] != 0xA00000 + o[k].off) bad_ = 7; }
    dcn_dark(); if (errors || dpcd[0x111] & 1 || R[O + 0x253A] || R[O + 0x1BC1] & 1 || R[O + 0x1C41] & 1 || R[O + 0x1CC1] & 1) bad_ = 8; i = dcn_light(R, 0x20000, bios, sizeof bios, 3, 0xF400A00000ULL, 64 << 20, o, n, say, sizeof say); if (i != want_n || errors) bad_ = 9; dcn_dark(); dpcd[0x21] = 0; mst_ = 0;
    printf("%s several monitors (%d, %d wrong)\n%s", bad_ ? "FAIL" : "ok  ", bad_, errors + pbad, bad_ ? say : ""); return bad_;
}
int main(void) { int b = 0; b |= run("a dock with a monitor", 1); want = 0x02; b |= slower(); b |= run("it wants more", 1); want = 0x0A; b |= run("and more emphasis", 1); want = 0; onlyfast = 1; b |= run("only at the higher speed", 1); onlyfast = 0; never = 1; b |= run("never in step", 0); never = 0; b |= several_(3, 3); puts(b ? "FAILED" : "ALL PASSED"); return b; }
