/* src/kernel/gesture.c with pretend fingers.  gcc -w -O1 -Isrc/kernel -DKERNEL_H -o /tmp/gt tests/host/gesture_test.c && /tmp/gt */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint64_t u64; typedef int64_t i64;
#include "../../src/kernel/gesture.c"
static u64 T = 10000; static int mx, my, down, clicks[8], sc, zooms, most_step, events, late_sc; static int fails;
void pad_move(int dx, int dy) { mx += dx; my += dy; events++; if (iabs(dx) > most_step) most_step = iabs(dx); }
void pad_buttons(int b) { if (b && !down) clicks[b]++; down = b; events++; }
void pad_scroll(int dy, int v) { sc += dy; events++; if (!nf) late_sc += dy; }
static int steps(int r) { int n = 0; double x = r / 1000.0; for (; x >= 1.22; x /= 1.22) n++; for (; x <= 1 / 1.22; x *= 1.22) n--; return n; } static int p_end, s_end;
void pad_pinch(int r) { if (r) zooms = steps(r); else p_end++; events++; }
static int swipes, soft[5]; void pad_swipe(int w) { swipes += w; events++; }
static struct { int contact, tap, hold, drag, drop, sc, zoom, x, y, dx; } g;
void scr_contact(void) { g.contact++; } void scr_tap(int x, int y) { g.tap++; g.x = x; g.y = y; } void scr_hold(int x, int y) { g.hold++; g.x = x; g.y = y; } void scr_drag(int x, int y) { g.drag++; g.dx = x; } void scr_drop(void) { g.drop++; }
void scr_scroll(int dy, int x, int y) { g.sc += dy; } void scr_pinch(int r, int x, int y) { if (r) g.zoom = steps(r); else s_end++; }
static void clear(void) { int i; for (i = 0; i < 300; i++) gesture_tick(T += 8); mx = my = sc = zooms = events = most_step = late_sc = swipes = 0; memset(soft, 0, sizeof soft); memset(clicks, 0, sizeof clicks); T += 1000; }
static double noise(void) { return (rand() % 1000 - 500) / 100.0; }                      /* up to 0.05 mm */
static Touch h[5]; static double P[5][2], V[5][2];
/* n fingers for ms milliseconds at their speeds (mm/s) */
static void go(int n, int ms, int press) { int i, t; for (t = 0; t < ms; t += 8) { for (i = 0; i < n; i++) { P[i][0] += V[i][0] * .8; P[i][1] += V[i][1] * .8; h[i].id = i + 1; h[i].x = (int)(P[i][0] + noise()); h[i].y = (int)(P[i][1] + noise()); h[i].palm = soft[i]; } gesture_frame(T, h, n, press); gesture_tick(T); T += 8; } }
static void tgo(int n, int ms) { int i, t; for (t = 0; t < ms; t += 8) { for (i = 0; i < n; i++) { P[i][0] += V[i][0] * .8; P[i][1] += V[i][1] * .8; h[i].id = i; h[i].x = (int)(P[i][0] + noise()); h[i].y = (int)(P[i][1] + noise()); } touch_frame(T, h, n); touch_tick(T); T += 8; } }
static void tup(void) { touch_frame(T, h, 0); T += 8; }
#define TOK(c, ...) do { int c_ = (c); printf(c_ ? "  ok    " : "  FAIL  "); printf(__VA_ARGS__); if (!c_) { printf("   [tap %d hold %d drag %d drop %d scroll %d zoom %d]", g.tap, g.hold, g.drag, g.drop, g.sc, g.zoom); fails++; } printf("\n"); { int q; for (q = 0; q < 700; q++) touch_tick(T += 8); } memset(&g, 0, sizeof g); T += 1000; } while (0)
static void at(int i, double x, double y, double vx, double vy) { P[i][0] = x * 100; P[i][1] = y * 100; V[i][0] = vx; V[i][1] = vy; }
static void up(void) { gesture_frame(T, h, 0, 0); T += 8; }
#define OK(c, ...) do { int c_ = (c); printf(c_ ? "  ok    " : "  FAIL  "); printf(__VA_ARGS__); if (!c_) { printf("   [move %d,%d scroll %d late %d zoom %d clicks %d %d %d]", mx, my, sc, late_sc, zooms, clicks[1], clicks[2], clicks[4]); fails++; } printf("\n"); clear(); } while (0)
int main(void) {
    int i; gesture_size(11000, 7000); clear();
    at(0, 30, 30, 100, 0); go(1, 400, 0); up(); OK(mx > 3700 && mx < 4100 && iabs(my) < 30 && !clicks[1], "one finger 40 mm to the right: the pointer goes along (%d.%02d mm)", mx / 100, mx % 100);
    at(0, 50, 30, 0, 0); go(1, 2000, 0); up(); OK(mx == 0 && my == 0 && !clicks[1], "a resting, trembling finger: nothing moves, no click");
    at(0, 50, 30, 3, 0); go(1, 2000, 0); up(); OK(mx > 480 && mx < 620, "very slow, 6 mm in 2 s: still exact (%d.%02d mm)", mx / 100, mx % 100);
    at(0, 50, 30, 2, 2); go(1, 80, 0); up(); OK(clicks[1] == 1 && !clicks[2] && !mx && !my, "a tap: one left click, and the pointer stays where it is");
    at(0, 50, 30, 0, 0); go(1, 60, 0); up(); T += 80; go(1, 60, 0); up(); OK(clicks[1] == 2, "two quick taps: two clicks (a double click)");
    at(0, 45, 30, 0, 0); at(1, 65, 32, 0, 0); go(1, 16, 0); go(2, 70, 0); go(1, 16, 0); up(); OK(clicks[2] == 1 && !clicks[1] && !mx, "two fingers tapping, not quite together: one right click");
    at(0, 35, 30, 0, 0); at(1, 50, 28, 0, 0); at(2, 65, 30, 0, 0); go(3, 80, 0); up(); OK(clicks[4] == 1 && !clicks[1] && !clicks[2], "three fingers tapping: middle click");
    at(0, 50, 30, 0, 0); go(1, 500, 0); up(); OK(!clicks[1], "touching for half a second is not a tap");
    at(0, 45, 60, 1, -60); at(1, 65, 58, 0, -58); go(2, 500, 0); V[0][1] = V[1][1] = 0; go(2, 200, 0); up();
    OK(sc < -2500 && sc > -3000 && !zooms && !mx && !my && !clicks[1] && !clicks[2] && !late_sc, "two fingers 29 mm up, then stopped: scrolled that far, no zoom, no movement, no gliding");
    at(0, 45, 60, 0, -200); at(1, 65, 60, 0, -200); go(2, 150, 0); go(1, 16, 0); up(); i = sc; { u64 a = T; while (gesture_active() && T - a < 5000) gesture_tick(T += 8); OK(late_sc < -3000 && late_sc > -9000 && T - a < 3000 && !mx, "a flick up: glides on for %d mm in %d ms after the fingers left", -late_sc / 100, (int)(T - a)); }
    at(0, 45, 60, 0, -200); at(1, 65, 60, 0, -200); go(2, 150, 0); up(); T += 100; gesture_tick(T); at(0, 50, 30, 0, 0); i = sc; go(1, 80, 0); i = sc - i; up(); OK(i == 0 && !clicks[1], "touching the pad stops the gliding, and that touch is no click");
    at(0, 45, 60, 0, -200); at(1, 65, 60, 0, -200); go(2, 150, 0); up(); i = sc; gesture_typed(T); gesture_tick(T += 50); OK(sc == i, "typing stops it too");
    at(0, 45, 35, -40, 20); at(1, 60, 25, 40, -20); go(2, 500, 0); up(); OK(zooms >= 4 && zooms <= 9 && !sc && !mx, "two fingers apart, 18 to 62 mm: zoom in (%d steps)", zooms);
    at(0, 25, 45, 40, -20); at(1, 65, 25, -40, 20); go(2, 420, 0); up(); OK(zooms <= -4 && zooms >= -9 && !sc && !mx, "together again: zoom out (%d steps)", zooms);
    at(0, 45, 55, 0, 0); at(1, 60, 40, 40, -40); go(2, 500, 0); up(); OK(zooms >= 3 && !sc, "pinching with the thumb held still, only the other finger moving: zoom (%d steps)", zooms);
    at(0, 45, 30, 0, 55); at(1, 65, 32, 3, 70); go(2, 500, 0); up(); OK(sc > 2500 && !zooms, "scrolling with one finger faster than the other: scroll only");
    at(0, 45, 20, 0, 50); at(1, 47, 45, 0, 52); go(2, 400, 0); up(); OK(sc > 1700 && !zooms, "fingers above each other, moving down: scroll only");
    at(0, 45, 66, 0, 0); at(1, 60, 30, 100, 0); go(1, 100, 0); go(2, 400, 0); up(); OK(mx > 3600 && !sc && !zooms, "a thumb resting at the bottom: the other finger still moves the pointer");
    at(0, 50, 30, 100, 0); go(1, 200, 0); at(1, 70, 30, 0, -80); V[0][0] = 0; V[0][1] = -80; go(2, 300, 0); i = mx; go(1, 100, 0); up(); OK(sc < -1800 && mx == i && iabs(my) < 40, "pointing, a second finger joins: scrolls; the last finger leaving does not move the pointer");
    at(0, 50, 30, 0, 0); go(1, 100, 0); V[0][0] = 5; go(1, 100, 1); V[0][0] = 0; go(1, 50, 0); up(); OK(clicks[1] == 1 && !clicks[2] && !mx, "the pad pressed down: a left click, although the finger slips a little");
    at(0, 90, 65, 0, 0); go(1, 50, 0); go(1, 100, 1); go(1, 50, 0); up(); OK(clicks[2] == 1 && !clicks[1], "pressed at the bottom right: a right click");
    at(0, 45, 30, 0, 0); at(1, 65, 32, 0, 0); go(2, 50, 0); go(2, 100, 1); go(2, 50, 0); up(); OK(clicks[2] == 1 && !clicks[1], "pressed with two fingers: a right click");
    at(0, 20, 62, 0, 0); at(1, 75, 25, 0, 0); go(2, 50, 0); go(2, 100, 1); go(2, 50, 0); up(); OK(clicks[1] == 1 && !clicks[2], "pressed with the thumb while a finger rests far away: a left click");
    gesture_typed(T); T += 100; at(0, 50, 30, 0, 0); go(1, 80, 0); up(); OK(!clicks[1] && !mx, "a touch right after typing: no click");
    at(0, 50, 30, 0, 0); go(1, 80, 1); T += 1000; gesture_tick(T); OK(!down && !gesture_active(), "the \"lifted\" report got lost: let go after a moment");
    at(0, 50, 30, 0, 0); go(1, 300, 0); at(0, 90, 60, 0, 0); go(1, 100, 0); up(); OK(most_step < 30 && mx < 60, "a finger that jumps across the pad in one report does not throw the pointer");
    at(0, 30, 30, 50, 0); at(1, 45, 30, 50, 0); at(2, 60, 30, 50, 0); at(3, 75, 35, 50, 0); go(4, 300, 0); up(); OK(!mx && !sc && !zooms && !clicks[4], "four fingers or a palm: nothing");
    at(0, 50, 30, 0, 0); go(1, 60, 0); up(); T += 80; V[0][0] = 80; go(1, 400, 0); i = down; up(); OK(i == 1 && !down && clicks[1] == 2 && mx > 2600, "a tap, back at once and moving: the button is held while it moves (%d mm), let go when lifted", mx / 100);
    at(0, 20, 62, 0, 0); at(1, 75, 25, 0, 0); go(2, 50, 0); go(2, 60, 1); V[1][0] = -80; go(2, 300, 1); i = down; go(2, 30, 0); up(); OK(i == 1 && mx < -2000 && !sc && !zooms && clicks[1] == 1, "pressed with the thumb while another finger moves: drags %d mm", mx / 100);
    at(0, 35, 30, -80, 0); at(1, 50, 28, -80, 3); at(2, 65, 30, -80, 0); go(1, 24, 0); go(2, 24, 0); go(3, 300, 0); go(2, 30, 0); go(1, 30, 0); up(); OK(swipes == 1 && iabs(mx) < 100 && !sc && !zooms && !clicks[4], "three fingers to the left: the next workspace, once, and nothing else");
    at(0, 35, 30, 80, 0); at(1, 50, 28, 80, 0); at(2, 65, 30, 80, 0); go(3, 300, 0); up(); OK(swipes == -1 && !mx && !sc && !clicks[4], "to the right: the one before");
    at(0, 35, 30, 0, 80); at(1, 50, 28, 0, 80); at(2, 65, 30, 0, 80); go(3, 300, 0); up(); OK(!swipes && !mx && !sc, "three fingers down: nothing");
    at(0, 45, 60, 0, -60); at(1, 65, 58, 0, -58); go(2, 400, 0); at(2, 90, 60, 0, 0); go(3, 300, 0); up(); OK(sc < -3000 && !swipes, "a palm that comes to two scrolling fingers: goes on scrolling");
    at(0, 50, 40, 60, 10); go(1, 60, 0); soft[0] = 1; go(1, 300, 0); soft[0] = 0; go(1, 60, 0); up(); OK(mx < 400 && !clicks[1], "the pad calls it a palm after a moment: from then on nothing, until it is lifted");
    at(0, 50, 40, 0, 0); soft[0] = 1; go(1, 80, 1); up(); OK(!clicks[1] && !clicks[2], "a palm that presses the pad down: no click");
    at(0, 45, 60, 0, -60); at(1, 65, 58, 0, -58); go(2, 200, 0); soft[0] = 1; go(2, 300, 0); up(); OK(sc < -2400, "a thumb that lies flat while two scroll: goes on");
    at(0, 3, 40, 0, 0); go(1, 90, 0); up(); at(0, 107, 40, 5, 5); go(1, 90, 0); up(); at(0, 107, 40, 0, 20); go(1, 600, 0); up(); OK(!clicks[1] && !mx && !my, "a hand at the edge: no click, no movement");
    at(0, 107, 40, -80, 0); go(1, 500, 0); up(); OK(mx < -2500 && !clicks[1], "a finger that comes in from the edge moves the pointer");
    at(0, 107, 40, 0, 0); go(1, 50, 0); go(1, 100, 1); go(1, 50, 0); up(); OK(clicks[1] == 1, "pressing the pad at the edge clicks");
    at(0, 90, 30, 0, 60); at(1, 106, 32, 0, 60); go(2, 500, 0); up(); OK(sc > 2500 && !mx, "two fingers scroll at the edge too");
    gesture_typed(T); gesture_typed(T += 150); T += 350; at(0, 40, 50, 20, 0); go(1, 300, 0); gesture_typed(T); go(1, 300, 0); up(); at(0, 40, 50, 0, 0); go(1, 90, 0); up(); OK(!mx && !clicks[1], "a hand that lands while somebody types: nothing");
    gesture_typed(T); gesture_typed(T += 150); T += 200; at(0, 40, 50, 0, 0); go(1, 600, 0); V[0][0] = 80; go(1, 400, 0); up(); OK(mx > 1500 && !clicks[1], "a finger that waited there and goes far afterwards moves the pointer");
    gesture_typed(T); gesture_typed(T += 150); T += 200; at(0, 40, 50, 0, 0); go(1, 40, 0); go(1, 90, 1); go(1, 40, 0); up(); OK(clicks[1] == 1, "pressing the pad right after typing clicks");
    printf("touch screen\n");
    at(0, 100, 80, 5, 5); tgo(1, 120); tup(); TOK(g.tap == 1 && !g.sc && !g.hold && iabs(g.x - 10000) < 30, "a tap, where the finger landed");
    at(0, 100, 120, 0, -100); tgo(1, 400); V[0][1] = 0; tgo(1, 120); tup(); { int a = g.sc; for (i = 0; i < 100; i++) touch_tick(T += 8); TOK(a < -3500 && a > -4100 && g.sc == a && !g.tap, "dragged 40 mm up and stopped: the page follows (%d mm) and stands still", -a / 100); }
    at(0, 100, 120, 0, -300); tgo(1, 150); tup(); { int a = g.sc, n = 0; while (touch_active() && n++ < 1000) touch_tick(T += 8); TOK(g.sc < a - 5000 && n < 500, "a flick: glides on for %d mm", (a - g.sc) / 100); }
    at(0, 100, 120, 0, -300); tgo(1, 150); tup(); touch_tick(T += 40); { int a; at(0, 90, 60, 0, 0); tgo(1, 80); a = g.sc; tup(); touch_tick(T += 50); TOK(g.sc == a && !g.tap, "touching stops the gliding, and is no tap"); }
    at(0, 100, 80, 0, 0); tgo(1, 600); V[0][0] = 60; tgo(1, 300); tup(); TOK(g.hold == 1 && g.drag > 5 && g.drop == 1 && !g.sc && !g.tap && g.dx > 11500, "resting, then moving: highlights");
    at(0, 100, 80, 0, 0); touch_frame(T, h, 0); h[0].id = 0; h[0].x = 5000; h[0].y = 5000; touch_frame(T, h, 1); for (i = 0; i < 80; i++) touch_tick(T += 8); tup(); TOK(g.hold == 1 && g.drop == 1 && !g.tap, "a resting finger that sends no reports is noticed too");
    at(0, 100, 80, -60, 0); at(1, 130, 80, 60, 0); tgo(2, 500); tgo(1, 60); tup(); TOK(g.zoom >= 4 && !g.sc && !g.tap && !g.hold, "two fingers apart: zoom in (%d steps), lifting them does nothing more", g.zoom);
    at(0, 60, 80, 60, 0); at(1, 150, 80, -60, 0); tgo(2, 500); tup(); TOK(g.zoom <= -3 && !g.sc, "together: zoom out (%d steps)", g.zoom);
    at(0, 100, 120, 0, -80); at(1, 130, 118, 0, -80); tgo(1, 30); tgo(2, 400); tup(); TOK(g.sc < -2000 && !g.zoom && !g.tap, "two fingers the same way: scrolls");
    at(0, 100, 80, 0, 0); at(1, 120, 85, 0, 0); at(2, 135, 95, 0, 0); tgo(3, 300); tup(); TOK(!g.tap && !g.hold && !g.sc && !g.zoom, "a hand on the glass: nothing");
    at(0, 200, 80, -120, 0); at(1, 215, 82, -120, 0); at(2, 230, 84, -120, 0); tgo(1, 16); tgo(3, 400); tgo(1, 30); tup(); i = swipes; swipes = 0; TOK(i == 1 && !g.tap && !g.sc && !g.zoom, "three fingers to the left: the next workspace");
    at(0, 100, 80, 70, 0); at(1, 130, 82, 70, 0); at(2, 160, 84, 70, 0); tgo(3, 130); tgo(2, 20); tgo(3, 130); tup(); i = swipes; swipes = 0; TOK(i == -1 && !g.tap && !g.sc && !g.zoom, "18 mm to the right, with one of them lost for a moment: the one before, once (%d)", i);
    at(0, 100, 80, 0, 0); at(1, 130, 82, 0, 0); at(2, 160, 84, 0, 0); tgo(3, 60); at(3, 230, 90, 0, 0); tgo(4, 100); tgo(3, 60); tup(); i = swipes; swipes = 0; TOK(!i, "a fourth that comes and goes moves nothing");
    { extern int glass_draw; glass_draw = 1; at(0, 100, 80, 40, 0); tgo(1, 100); tup(); glass_draw = 0; TOK(g.hold == 1 && g.drag > 5 && g.drop == 1 && !g.tap && !g.sc, "while drawing on the screen a finger draws at once"); }
    printf(fails ? "SOME FAILED\n" : "ALL PASSED\n"); return fails != 0;
}
