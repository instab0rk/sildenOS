/* A pretend Synaptics touchpad with a TrackPoint behind it, as in a ThinkPad T14 of 2020, for src/kernel/synaptics.c, with the real gesture.c.
 * gcc -w -O1 -Isrc/kernel -DKERNEL_H -o /tmp/st tests/host/synaptics_test.c && /tmp/st */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int64_t i64;
static u64 T = 100000; u64 ticks_ms(void) { return T; } int touchpad_wanted(void) { return 1; }
#include "../../src/kernel/gesture.c"
#undef PLACE
#include "../../src/kernel/synaptics.c"
static int fails, mx, my, clicks[8], down, sc, zoom, swipes, sx, sy, sb;
void pad_move(int dx, int dy) { mx += dx; my += dy; } void pad_buttons(int b) { if (b && !down) clicks[b]++; down = b; } void pad_scroll(int dy, int v) { sc += dy; } void pad_pinch(int r) { if (r) zoom = r; } void pad_swipe(int w) { swipes += w; }
void scr_contact(void) {} void scr_tap(int x, int y) {} void scr_hold(int x, int y) {} void scr_drag(int x, int y) {} void scr_drop(void) {} void scr_scroll(int d, int x, int y) {} void scr_pinch(int r, int x, int y) {}
void mouse_input(int dx, int dy, int w, int b) { sx += dx; sy += dy; sb = b; }
/* the touchpad: answers questions put in four parts */
static int arg, parts, waitrate, mode, agm, guest, ans[8], na, ga, plain, old; static u32 answer(int q) {
    switch (q) { case 0: return old ? 0x024707 & 0 | 0x024706 : 0x104708; case 1: return 0x020000 | 0x0100; case 2: return 0xF0A3 << 8 | 0x80 ; case 3: return 0x9EB180; case 8: return 42 << 16 | 0x8000 | 42; case 9: return 0x003000; case 0x0C: return 0x132800 | 0x8000 * 0; case 0x0D: return (5676 >> 5) << 16 | ((5676 >> 1 & 15) | (4758 >> 1 & 15) << 4) << 8 | 4758 >> 5; case 0x0F: return (1266 >> 5) << 16 | ((1266 >> 1 & 15) | (1094 >> 1 & 15) << 4) << 8 | 1094 >> 5; case 0x10: return 0x010000; } return 0; }
int aux_send(int c) {
    if (parts < 0) { parts = 0; }
    if (waitrate == 1) { waitrate = 0; if (c == 0x14) mode = arg; else if (c == 0xC8 && arg == 3) agm = 1; else if (c == 0x28) guest = arg; arg = 0; return 1; }
    if (waitrate == 2) { waitrate = 0; arg = (arg << 2 | c & 3) & 255; return 1; }
    if (c == 0xE8) waitrate = 2; else if (c == 0xF3) waitrate = 1; else if (c == 0xE6) arg = 0; else if (c == 0xE9) { u32 v = plain ? 0x000064 : answer(arg); ans[0] = v >> 16; ans[1] = v >> 8 & 255; ans[2] = v & 255; na = 3; ga = 0; } return 1;
}
int aux_answer(int *v) { if (ga >= na) return 0; *v = ans[ga++]; return 1; }
static int again; static void six(int a, int b, int c, int d, int e, int f) { int p[6] = { a, b, c, d, e, f }, i; for (i = 0; i < 6; i++) again |= syn_byte(p[i]); }
static int press, ext;
static void one(int w, int x, int y, int z) { int b0 = 0x80 | (w & 12) << 2 | (w & 2) << 1, b3 = 0xC0 | (w & 1) << 2 | (x >> 12 & 1) << 4 | (y >> 12 & 1) << 5 | press; if (ext) { b3 |= 2; x = x & ~3 | ext & 3; y = y & ~3 | ext >> 2; } six(b0, (y >> 8 & 15) << 4 | x >> 8 & 15, z, b3, x & 255, y & 255); }
static void two(int x, int y, int z) { x >>= 1; y >>= 1; z >>= 1; six(0x84, x & 255, y & 255, 0xC0 | z & 0x30, (y >> 8 & 15) << 4 | x >> 8 & 15, 0x10 | z & 15); }
static void many(int n) { six(0x84, n, 0, 0xC0, 0, 0x20); }
static int X(double mm) { return S.x0 + (int)(mm * 42); } static int Y(double mm) { return S.y1 - (int)(mm * 42); }
static double F[5][2]; static void at(int i, double x, double y) { F[i][0] = x; F[i][1] = y; }
static void frame(int n) { if (n >= 3) many(n); if (n >= 2) two(X(F[1][0]), Y(F[1][1]), 60); if (!n) one(0, 0, 0, 0); else one(n == 1 ? 5 : n == 2 ? 0 : 1, X(F[0][0]), Y(F[0][1]), 60); syn_poll(1); T += 12; syn_poll(1); }
static void go(int n, int ms, double v[][2]) { int t, i; for (t = 0; t < ms; t += 12) { for (i = 0; i < n && v; i++) F[i][0] += v[i][0] * .012, F[i][1] += v[i][1] * .012; frame(n); } }
static void rest(void) { int i; frame(0); for (i = 0; i < 200; i++) T += 8, syn_poll(1); T += 1000; mx = my = sc = zoom = swipes = sx = sy = 0; memset(clicks, 0, sizeof clicks); }
static void ok(int c, const char *w) { printf(c ? "  ok    %s\n" : "  FAIL  %s   [move %d,%d scroll %d zoom %d swipes %d clicks %d %d %d, stick %d,%d %d]\n", w, mx, my, sc, zoom, swipes, clicks[1], clicks[2], clicks[4], sx, sy, sb); fails += !c; }
int main(void) {
    int i; plain = 1; ok(!syn_start() && !syn_on(), "an ordinary mouse is left alone"); plain = 0; old = 1; ok(!syn_start(), "one that is too old is left alone"); old = 0;
    ok(syn_start() && mode == 0xC1 && agm == 1 && guest == 0xF4, "told to say where the fingers are, and the TrackPoint to speak"); printf("        %s\n", syn_status()); ok(S.x1 == 5676 && S.y0 == 1094 && across(S.x1) == 10500 && downw(S.y0) == 8723, "how big it is"); rest();
    { double v[1][2] = { { 60, -30 } }; at(0, 50, 40); go(1, 400, v); ok(mx > 1800 && my < -900 && !sc, "one finger moves the pointer, up is up"); } rest();
    at(0, 50, 40); go(1, 60, 0); frame(0); ok(clicks[1] == 1 && !mx, "a tap clicks"); rest(); at(0, 40, 40); at(1, 60, 42); go(2, 60, 0); frame(0); ok(clicks[2] == 1, "two fingers: the right button"); rest();
    { double v[2][2] = { { 0, -80 }, { 0, -80 } }; at(0, 40, 60); at(1, 60, 60); go(2, 400, v); ok(sc < -1500 && !zoom && !mx, "two fingers scroll"); } rest();
    { double v[2][2] = { { -50, 0 }, { 50, 0 } }; at(0, 45, 40); at(1, 60, 40); go(2, 400, v); ok(zoom > 1800 && !sc, "apart: larger"); } rest();
    { double v[3][2] = { { 100, 2 }, { 100, 2 } }; at(0, 20, 40); at(1, 45, 38); go(3, 300, v); ok(swipes == -1 && !sc && !zoom, "three to the right: the workspace before"); } rest();
    { double v[3][2] = { { -100, 2 }, { -100, 2 } }; at(0, 60, 40); at(1, 85, 38); go(3, 300, v); ok(swipes == 1, "three to the left: the next one"); } rest();
    at(0, 30, 40); press = 1; go(1, 100, 0); press = 0; go(1, 50, 0); frame(0); ok(clicks[1] == 1, "the pad pressed down clicks"); rest();
    { double v[2][2] = { { 0, -60 }, { 0, -60 } }; at(0, 40, 60); at(1, 60, 60); go(2, 200, v); at(0, F[1][0], F[1][1]); v[0][1] = 0; i = sc; go(1, 200, v); ok(!mx && !my, "the first of two lifted: the other one does not make the pointer jump"); } rest();
    six(0x84 | 0, 0x08, 0, 0xC4, 5, 3); ok(sx == 5 && sy == -3 && !sb, "the TrackPoint moves the pointer"); six(0x84, 0x38, 0, 0xC4, 0xFB, 0xFD); ok(sx == 0 && sy == 0, "and back"); six(0x84, 0xFA, 0, 0xC4, 0xFA, 0xFA); ok(sx == 0, "its answers are no movements"); rest();
    ext = 1; one(0, 0, 0, 0); ok(sb == 1, "left button above the pad"); ext = 2; one(0, 0, 0, 0); ok(sb == 4, "middle button"); six(0x84, 0x08, 0, 0xC4, 0, 9); ok(sb == 4 && sy == -9, "still held while the TrackPoint moves"); ext = 0; one(0, 0, 0, 0); ok(!sb, "let go"); ext = 4; one(0, 0, 0, 0); ok(sb == 2, "right button"); ext = 0; one(0, 0, 0, 0); rest();
    syn_byte(0x12); syn_byte(0x9A); { double v[1][2] = { { 60, 0 } }; at(0, 30, 40); go(1, 300, v); ok(mx > 1000 && abs(my) < 100 && !again, "finds its way again after a lost byte"); } rest();
    syn_byte(0xAA); ok(syn_byte(0), "it started anew by itself: noticed"); syn_end(); ok(!mode && !syn_on(), "given back as a mouse");
    { u32 r = 7; syn_start(); syn_fresh(); for (i = 0; i < 3000000; i++) { r = r * 1103515245 + 12345; syn_byte(i % 6 == 0 ? 0x80 | r >> 16 & 0x37 : i % 6 == 3 ? 0xC0 | r >> 16 & 0x37 : r >> 16 & 255); if (!(i % 50)) T += 10, syn_poll(1); } ok(1, "nonsense does no harm"); }
    printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails); return fails != 0;
}
