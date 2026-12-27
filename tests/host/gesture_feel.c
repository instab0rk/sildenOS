/* How scrolling on the touchpad feels, in numbers: slow starts, flicks, resting fingers, letting go, with fingers that tremble
 * and do not land or lift together. gcc -Isrc/kernel -DKERNEL_H -o t tests/host/gesture_feel.c -lm && ./t
 * LAG: how far the pad's clock is behind ours, as in touchpad.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
typedef uint64_t u64; typedef int64_t i64;
#ifndef GESTURE
#define GESTURE "../../src/kernel/gesture.c"
#endif
#include GESTURE
static double sum, trem, steps[4000]; static int ns, clicks, pin, reversals, lastdir;
void pad_move(int x, int y) {} void pad_buttons(int b) { if (b == 2) clicks++; }
void pad_scroll(int dy, int v) { int a = abs(v) / 100, m = a <= 40 ? 256 : a >= 250 ? 640 : 256 + (a - 40) * 384 / 210; double p = dy * m / 25600.; sum += p; trem += fabs(p); if (ns < 4000) steps[ns++] = p; if (dy) { int d = dy > 0 ? 1 : -1; if (lastdir && d != lastdir) reversals++; lastdir = d; } }
void pad_pinch(int r) { if (r) pin++; } void pad_swipe(int w) {}
void scr_contact(void) {} void scr_tap(int x, int y) {} void scr_hold(int x, int y) {} void scr_drag(int x, int y) {} void scr_drop(void) {} void scr_scroll(int a, int b, int c) {} void scr_pinch(int r, int x, int y) {}
enum { LAG = 25 };
static double R(double a, double b) { return a + (b - a) * (rand() % 10000) / 10000.; }
static u64 T = 100000; static void clr(void) { sum = trem = 0; ns = clicks = pin = reversals = lastdir = 0; }
static void idle(int ms) { int i; for (i = 0; i < ms; i += 8) gesture_tick(T += 8); }
/* two fingers go len mm in ms, then rest hold ms; they land and lift up to stag ms apart. ease: slow at both ends, otherwise still fast when they leave */
static void go(double len, double ms, double hold, int ease, double stag) {
    double land = R(0, stag), l1 = R(0, stag), l2 = R(0, stag), t, x1 = R(45, 50), x2 = x1 + R(14, 28), y1 = R(30, 38), y2 = y1 + R(-6, 6), sh = R(.95, 1.05); u64 t0 = T; Touch c[2] = {{0}};
    for (t = 0; t < land + ms + hold + stag + 8; t += 7.3) {
        double p = (t - land) / ms, e; int n = 0; u64 now; if (p < 0) p = 0; if (p > 1) p = 1; e = ease ? p * p * (3 - 2 * p) : p * p; 
        if (!ease && t > land + ms) e = 1 + 2 * (t - land - ms) / ms;
        now = t0 + (u64)t; while (T + 8 <= now) gesture_tick(T += 8); T = now;
        if (t < land + ms + hold + l1) { c[n].id = 1; c[n].x = (int)(x1 * 100 + R(-3, 3)); c[n].y = (int)((y1 + len * sh * e) * 100 + R(-3, 3)); n++; }
        if (t >= land && t < land + ms + hold + l2) { c[n].id = 2; c[n].x = (int)(x2 * 100 + R(-3, 3)); c[n].y = (int)((y2 + len * (2 - sh) * e) * 100 + R(-3, 3)); n++; }
        gesture_frame(now - LAG, c, n, 0); if (!n) break;
    }
    if (nf) gesture_frame(T - LAG, c, 0, 0);
}
static int bad; static void want(int ok, const char *s) { if (!ok) bad++, printf("  FAIL: %s\n", s); }
int main(void) {
    int i, k, N = 1500; double one = 0; double m, s, x; gesture_size(11000, 7000); srand(4);
    for (k = 0; k < 4; k++) { static const double L[] = { 1.2, 2.5, 5, 10 }; m = s = 0; for (i = 0; i < N; i++) { clr(); go(rand() & 1 ? L[k] : -L[k], L[k] * 100, 60, 1, 40); idle(1500); x = fabs(sum) / L[k]; m += x; s += x * x; } m /= N; printf("slow scroll of %4.1f mm: %3.0f%% of it arrives (+- %.0f%%)\n", L[k], m * 100, sqrt(s / N - m * m) * 100); want(m > (k == 0 ? .25 : k == 1 ? .75 : .9) && m < 1.1, "slow scrolling follows the fingers"); }
    m = s = 0; { double j = 0; int nj = 0, none = 0; for (i = 0; i < N; i++) { int a; double before; clr(); go(18, 110, 0, 0, 30); a = ns; before = sum; idle(3000); x = sum - before; if (x < 5) none++; m += x; s += x * x; if (ns > a + 3) { j += fabs(steps[a]) / fabs(steps[a + 1]); nj++; } } m /= N; printf("flick: glides on for %.0f mm (+- %.0f%%), %.1f%% do not glide; the first step after letting go is %.1f times the next one\n", m, sqrt(s / N - m * m) / m * 100, 100. * none / N, j / nj); want(none == 0 && j / nj < 1.3, "no leap when the fingers let go"); }
    m = 0; { double r = 0; for (i = 0; i < 300; i++) { double a; clr(); go(10, 300, 0, 1, 10); idle(1500); a = trem; clr(); go(10, 300, 1000, 1, 10); r += reversals; idle(1500); m += trem - a; } printf("resting for a second after scrolling: %.2f mm of trembling, %.0f changes of direction\n", m / 300, r / 300); want(m / 300 < .3, "resting fingers keep the text still"); }
    for (k = 1; k <= 6; k += 5) { m = 0; for (i = 0; i < 300; i++) { int q; clr(); for (q = 0; q < k; q++) { go(18, 110, 0, 0, 20); idle(120); } idle(3000); m += sum; } printf("%d flick%s in a row: %.0f mm\n", k, k > 1 ? "s" : "", m / 300); if (k == 1) one = m; else want(m > one * 5, "flicks add up"); }
    { int c = 0, w = 0; for (i = 0; i < N; i++) { clr(); go(R(-.7, .7), 90, 20, 1, 30); idle(1000); c += clicks; w += fabs(sum) > .3; } printf("two-finger tap: %.1f%% are a right click, %.1f%% scroll instead\n", 100. * c / N, 100. * w / N); want(c > N * .97, "a tap with two fingers is a right click"); }
    printf(bad ? "FAILED\n" : "ALL PASSED\n"); return bad != 0;
}
