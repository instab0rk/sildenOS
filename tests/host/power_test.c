/* The rule that keeps the laptop cool (src/kernel/power.c) against a laptop made of numbers.   gcc -o t tests/host/power_test.c -lm && ./t */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#define POWER_TEST
#include "../../src/kernel/power.c"
static int fails; static void ok(int c, const char *f, double a, double b, double d) { printf(c ? "  ok    " : "  FAIL  "); printf(f, a, b, d); printf("\n"); fails += !c; }
/* 6 cores, 46 / 81 / 166: 1.1, 2.0 and 4.5 GHz (boost). Watts grow with speed times voltage squared; the body warms slowly, the chip above it at once */
typedef struct { double body, chip, w, ghz; int limit, soft, past[8], i; } L; static double TAU = 45, FAST = .55; static int full_min, full_max;
static double run(L *s, int mode, double sec, double load, double r, double *hi, double *lo) {
    int k, top = mode == FULL ? 100 : mode == QUIET ? 29 * 6 / 10 : 29 + 71 / 2; double sum = 0; *hi = 0; *lo = 999;
    for (k = 0; k < sec * 2; k++) {
        double perf = s->limit >= 0 ? 46 + 120.0 * s->limit / 100 : 46 + 30.0 * s->limit / 30, v = .65 + .6 * pow(perf / 166, 1.3), f = perf / 81 * 2; int raw;
        s->ghz = f; s->w = 3 + load * 6 * 1.35 * f * v * v; s->body += (28 + s->w * r - s->body) / (TAU * 2); s->chip = s->body + s->w * FAST + (rand() % 5 - 2);
        raw = (int)s->chip; s->soft = s->soft ? s->soft + (raw * 8 - s->soft) / 4 : raw * 8; { int old = s->past[s->i]; s->past[s->i] = s->soft; s->i = (s->i + 1) & 7; s->limit = power_step(s->limit, top, s->soft / 8, old ? (s->soft - old) / 8 : 0, raw, power_target(mode, 0)); } sum += f; if (k == (int)sec) full_min = full_max = s->limit; if (s->limit < full_min) full_min = s->limit; if (s->limit > full_max) full_max = s->limit;
        if (k > sec) { if (s->chip > *hi) *hi = s->chip; if (s->chip < *lo) *lo = s->chip; } }
    return sum / (sec * 2);
}
int main(void) {
    L s; double hi, lo, g; int m; srand(1);
    { double w = 3 + 6 * 1.35 * 4.1 * 1.25 * 1.25, t = 28 + w * 1.9 + w * .55; ok(t > 95, "without a limit: %.0f W and %.0f degrees, more than it can bear", w, t, 0); }
    for (m = 0; m < 3; m++) { static const int most[] = { 63, 74, 92 }; s = (L){ 45, 45, 0, 0, 50, 0 }; g = run(&s, m, 900, 1, 1.9, &hi, &lo); ok(hi <= most[m] && hi - lo < 9, m == 0 ? "quiet, everything busy for 15 minutes: at most %.0f degrees, at least %.0f, %.1f GHz" : m == 1 ? "auto: at most %.0f degrees, at least %.0f, %.1f GHz" : "full: at most %.0f degrees, at least %.0f, %.1f GHz", hi, lo, g); if (m == 1) ok(g > 1.6, "auto is still quick: %.1f GHz", g, 0, 0); }
    s = (L){ 45, 45, 0, 0, 50, 0 }; run(&s, AUTO, 900, 1, 3.6, &hi, &lo); ok(hi <= 80, "auto with a fan that does not turn: at most %.0f degrees", hi, 0, 0);
    { static const double tau[] = { 4, 8, 15, 90 }, r[] = { 3, 3, 2.4, 1.9 }, fast[] = { .1, 0, .3, .8 }; int j; for (j = 0; j < 4; j++) { TAU = tau[j]; FAST = fast[j]; s = (L){ 45, 45, 0, 0, 64, 0 }; run(&s, AUTO, 600, 1, r[j], &hi, &lo); ok(hi <= 74 && full_max - full_min <= 14, "a laptop that warms in %.0f s: at most %.0f degrees, the limit moves by %.0f", tau[j], hi, full_max - full_min); } TAU = 45; FAST = .55; }
    s = (L){ 45, 45, 0, 0, 50, 0 }; g = run(&s, AUTO, 600, .12, 1.9, &hi, &lo); ok(hi < 60 && s.limit == 29 + 35, "a little to do: %.0f degrees, and all of its speed (%.1f GHz)", hi, s.ghz, 0);
    run(&s, AUTO, 900, 1, 1.9, &hi, &lo); g = run(&s, AUTO, 300, .05, 1.9, &hi, &lo); ok(s.limit == 64, "after hard work the speed comes back (%.1f GHz)", s.ghz, 0, 0);
    ok(power_step(-30, 50, 99, 0, 99, 68) == -30 && power_step(10, 50, 60, 0, 96, 68) == -15, "very hot: down at once", 0, 0, 0); printf(fails ? "SOME FAILED\n" : "ALL PASSED\n"); return fails != 0;
}
