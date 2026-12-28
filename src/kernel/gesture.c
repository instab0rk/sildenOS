/* Fingers on the touchpad -> pointer movement, taps, scrolling and zooming.
 *
 * touchpad.c calls gesture_frame() for every report with the positions of all fingers, in hundredths of a millimetre,
 * and gesture_tick() in between. What comes out goes to pad_move(), pad_buttons(), pad_scroll() and pad_pinch() in
 * pointer.c. The rules, with the numbers to change if something feels wrong:
 *
 *   one finger     moves the pointer. It has to travel HOLD first when it has just landed, so a tap does not shift it.
 *   tap            all fingers up again within TAP_MS without travelling TAP_MOVE: 1 finger left, 2 right, 3 middle click.
 *   tap and drag   a tap, and the finger comes back at once and stays: as if the button were held, to highlight text. The same
 *                  with the pad pressed down, by that finger or by the thumb while another one moves.
 *   two fingers    both the same way: scroll; apart or together: zoom. What it is, is seen from the way each finger goes,
 *                  after SCROLL_AT or PINCH_AT; if they clearly do the other thing later on, it changes over. A finger that
 *                  gets lost for less than LOST_MS, a new number for it, or a palm beside the two does not end it.
 *                  Two fingers going plainly side by side scroll after SCROLL_SOON already, and the way until then is made up
 *                  for. Resting fingers tremble: the text follows STILL behind. Lifted while still moving fast: it glides on;
 *                  the same again within AGAIN_MS: faster.
 *   pressing       the pad itself clicks: with two fingers close together, or at the bottom right, it is a right click.
 *   resting thumb  a finger that rested in the bottom THUMB of the pad before the other one came, and stays there, does not
 *                  count. Two that land within TOGETHER_MS of each other belong together, wherever they are.
 *   three fingers  to the side, SWIPE_AT far: the next workspace, or the one before. Once for every touch.
 *   typing         taps are ignored for TYPE_MS after a key, and so is a finger that landed before that.
 *   palms          see hands(): what is no finger never gets here.
 *
 * The touch screen has its own, simpler rules, as on a phone; see touch_frame() at the end.
 */
#include "kernel.h"
#include "gesture.h"
enum { HOLD = 50, TAP_MS = 200, TAP_MOVE = 130, SCROLL_AT = 150, SCROLL_SOON = 90, STILL = 9, AGAIN_MS = 500, PINCH_AT = 250, THUMB = 900, TYPE_MS = 300, GLIDE_MIN = 25, LOST_MS = 90, TOGETHER_MS = 90, SPEED_MS = 60, GLIDE_END = 8 /* mm per second */, GLIDE_MS = 350, JITTER = 12 };
enum { SWIPE_AT = 1000, SWIPE_MS = 250, EDGE = 600, TOP = 200, BURST_MS = 500, FREE = 800 };
enum { NONE, POINT, TWO, SCROLL, PINCH, REST };                                        /* what the fingers are doing */
typedef struct { int id, x, y, x0, y0, far, hx, hy, on, lx, ly; u64 t0; } Finger;
static Finger f[10]; static int nf, mode, most, tapok, wide = 10500, high = 6500, was_b, button, press_x, press_y, press_free;
static u64 t_down, t_typed, t_frame, t_rest, t_tap; static int tdrag, dragging; static double vel, gl; static u64 t_glide;                                              /* 1/100 mm per ms */
/* two fingers: their numbers, where they were at the start and in the last report, and since when one is missing */
static struct { int a, b, ax, ay, bx, by, lax, lay, lbx, lby, base, off, ratio; u64 lost; } W;
static struct { u64 t; int dy; } sp[32]; static int nsp, spi;                           /* the last movements, for the speed */
static int owed, slack; static double before; static u64 t_before;                      /* owed: scrolling still to be made up for; slack: how far the fingers are from where the text is; before: a glide that was caught */

static u64 since(u64 t, u64 a) { return t > a ? t - a : 0; }
/* every touch that is on the pad, also those that do not count */
enum { COUNTS, EDGED, TYPED, PALM }; static struct { int id, x0, y0, what; u64 t0; } ct[10]; static int nct; static u64 t_burst;
static int iabs(int a) { return a < 0 ? -a : a; }
static int isq(int v) { int r = v > 0 ? v : 0, n = (r + 1) / 2; if (v < 2) return r; while (n < r) { r = n; n = (r + v / r) / 2; } return r; }
static int apart(Finger *a, Finger *b) { return isq((a->x - b->x) / 2 * ((a->x - b->x) / 2) + (a->y - b->y) / 2 * ((a->y - b->y) / 2)) * 2; }
void gesture_size(int w, int h) { wide = w; high = h; }
static int pinching, swiped;
void gesture_reset(void) { if (pinching) { pinching = 0; pad_pinch(0); } if (dragging) { dragging = 0; pad_buttons(0); } nf = 0; nct = 0; swiped = 0; mode = NONE; most = tapok = 0; gl = 0; if (was_b) { was_b = button = 0; pad_buttons(0); } }
void gesture_typed(u64 t) { if (since(t, t_typed) < 1000) t_burst = t; t_typed = t; gl = 0; tapok = 0; }
void gesture_play(void) { t_burst = 0; }                                         /* mouse play, for tests: what was typed for it is no hand on the touchpad */
void gesture_halt(void) { gl = 0; }                                                      /* the end of the text: no gliding on */
const char *gesture_name(void) { static const char *n[] = { "-", "point", "two", "scroll", "zoom", "rest" }; return n[mode]; }
int gesture_active(void) { return nf || gl != 0; }

static double speed_now(u64 t) {                                                        /* over the last SPEED_MS, so one odd report does not matter */
    int i, d = 0; u64 first = t; for (i = 0; i < nsp; i++) { int k = (spi - 1 - i) & 31; if (t - sp[k].t > SPEED_MS) break; d += sp[k].dy; first = sp[k].t; }
    return i < 2 ? 0 : (double)d / (t - first + (double)(t - first) / (i - 1 > 0 ? i - 1 : 1) + .001);
}
static void anchor(Finger *a, Finger *b) { W.a = a->id; W.b = b->id; W.ax = W.lax = a->x; W.ay = W.lay = a->y; W.bx = W.lbx = b->x; W.by = W.lby = b->y; W.lost = 0; }
static void two_begin(Finger *a, Finger *b) { anchor(a, b); nsp = 0; vel = 0; mode = TWO; }
/* zooming starts at 1000 from where the fingers are now; when they are close together it is less sensitive, or it would leap */
static void pinch_from(int d, int ratio) { W.off = d < 2500 ? 2500 - d : 0; W.base = (int)((i64)(d + W.off) * 1000 / ratio); }
static void to_scroll(int way) { mode = SCROLL; nsp = 0; vel = 0; slack = 0; owed = way > SCROLL_SOON ? SCROLL_SOON : way < -SCROLL_SOON ? -SCROLL_SOON : way; }
static void to_pinch(int d) { mode = PINCH; pinch_from(d, 1000); }
static void glide(void) {                                                               /* the fingers left while scrolling */
    if (mode == SCROLL) { vel = speed_now(t_frame); if (nsp && t_frame - sp[(spi - 1) & 31].t < 50 && (vel > GLIDE_MIN / 10.0 || vel < -GLIDE_MIN / 10.0)) { gl = vel; if (before * gl > 0 && since(t_frame, t_before) < AGAIN_MS) gl += before * .6; if (gl > 90) gl = 90; if (gl < -90) gl = -90; t_glide = 0; } before = 0; }
}
static void scroll_by(int dy) { sp[spi & 31].t = t_frame; sp[spi & 31].dy = dy; spi = (spi + 1) & 31; if (nsp < 32) nsp++; vel = speed_now(t_frame);
    slack += dy; dy = slack > STILL ? slack - STILL : slack < -STILL ? slack + STILL : 0; slack -= dy;
    if (dy && owed) { int k = owed / 14; if (!k) k = owed > 0 ? 1 : -1; if ((k ^ dy) < 0) owed = 0; else owed -= k, dy += k; }          /* a little with every report: nothing leaps, and little is lost if it turns out to be a zoom */
    if (dy) pad_scroll(dy, (int)(vel * 1000)); }
/* what two fingers do, from how far each went since the start: 0 not clear yet */
static int kind(int ax, int ay, int bx, int by, int D) {
    int la = isq(ax * ax + ay * ay), lb = isq(bx * bx + by * by), hi = la > lb ? la : lb, lo = la > lb ? lb : la, T = isq((ax + bx) * (ax + bx) + (ay + by) * (ay + by)) / 2; double dot = (double)ax * bx + (double)ay * by;
    if (dot > .85 * la * lb && lo * 10 >= hi * 6 && T >= SCROLL_SOON && T >= D * 4) return SCROLL;
    if (lo * 10 >= hi * 4) {                                                             /* both move */
        if (dot > .4 * la * lb && T >= SCROLL_AT && T >= D * 3) return SCROLL;                 /* plain at once, otherwise wait for a little more */
        if (dot > .4 * la * lb && T >= SCROLL_AT * 2 && T * 10 >= D * 15) return SCROLL;
        if (dot < 0 && D >= PINCH_AT * 8 / 10 && D * 10 >= T * 10) return PINCH;
    } else if (hi >= 300) return D * 10 >= hi * 7 ? PINCH : SCROLL;                      /* one rests: towards or away from it is a zoom */
    return hi >= 600 ? D * 10 > T * 12 ? PINCH : SCROLL : 0;
}
/* two fingers scroll or zoom. Gives 0 when that is over */
static int two_go(u64 t, Finger **u, int live) {
    int i, dy = 0, n = 0, d; Finger *a = 0, *b = 0;
    for (i = 0; i < nf; i++) if (f[i].id == W.a) a = &f[i]; else if (f[i].id == W.b) b = &f[i];
    if (!a || !b) {                                                                      /* one is missing: perhaps it is back under another number */
        if (!W.lost) W.lost = t;
        if (live >= 2) { Finger *c = 0; for (i = 0; i < live; i++) if (u[i] != a && u[i] != b && t - u[i]->t0 < LOST_MS) c = u[i];
            if (c && (a || b)) { if (!a) a = c, W.a = c->id, W.lax = c->x, W.lay = c->y, W.ax += c->x - W.lax; else b = c, W.b = c->id, W.lbx = c->x, W.lby = c->y; if (mode == PINCH) pinch_from(apart(a, b), W.ratio); W.ax = a->x; W.ay = a->y; W.bx = b->x; W.by = b->y; } }
        if ((!a || !b) && (t - W.lost > LOST_MS || (!a && !b))) return 0;
    }
    if (a && b) W.lost = 0;
    if (a) dy += a->y - W.lay, n++, W.lax = a->x, W.lay = a->y;
    if (b) dy += b->y - W.lby, n++, W.lbx = b->x, W.lby = b->y;
    if (mode == SCROLL) { if (n == 2) dy /= 2; if (iabs(dy) > 3000) dy = 0; scroll_by(dy); }
    if (!a || !b) return 1;
    d = apart(a, b);
    if (mode == PINCH) { W.ratio = (int)((i64)(d + W.off) * 1000 / (W.base ? W.base : 1)); if (W.ratio < 100) W.ratio = 100; pinching = 1; pad_pinch(W.ratio >= 1000 ? 1000 + (W.ratio - 1000) * 6 / 5 : 1000000 / (1000 + (1000000 / W.ratio - 1000) * 6 / 5)); }          /* a fifth more, for the way that went by before it was clear */
    {   /* the other thing after all? Only when it is plain: far enough, both fingers taking part */
        int ax = a->x - W.ax, ay = a->y - W.ay, bx = b->x - W.bx, by = b->y - W.by, la = isq(ax * ax + ay * ay), lb = isq(bx * bx + by * by), T = isq((ax + bx) * (ax + bx) + (ay + by) * (ay + by)) / 2, o = (W.ax - W.bx) / 2, q = (W.ay - W.by) / 2, D = iabs(d - isq(o * o + q * q) * 2); double dot = (double)ax * bx + (double)ay * by;
        if (mode == SCROLL && dot <= .3 * la * lb && D >= 350 && D * 10 > T * 14) { to_pinch(d); anchor(a, b); }
        else if (mode == PINCH && dot > 0 && T >= 700 && T * 2 > D * 5 && la > 400 && lb > 400) { to_scroll(0); anchor(a, b); }
        else if (la > 900 || lb > 900) anchor(a, b);
    }
    return 1;
}
static void frame_(u64 t, const Touch *c, int n, int pressed) {
    int i, j, live = 0, fresh = 0; Finger g[10], *u[10]; int landed = nf == 0;
    t_frame = t; if (n > 10) n = 10;
    /* which finger is which */
    for (i = 0; i < n; i++) {
        for (j = 0; j < nf && f[j].id != c[i].id; j++);
        if (j < nf) { g[i] = f[j]; g[i].lx = f[j].x; g[i].ly = f[j].y; g[i].x = c[i].x; g[i].y = c[i].y; }
        else { memset(&g[i], 0, sizeof g[i]); g[i].id = c[i].id; g[i].x = g[i].x0 = g[i].hx = g[i].lx = c[i].x; g[i].y = g[i].y0 = g[i].hy = g[i].ly = c[i].y; g[i].t0 = t; fresh = 1; }
        j = iabs(g[i].x - g[i].x0) + iabs(g[i].y - g[i].y0); if (j > g[i].far) g[i].far = j;
        if (g[i].far > TAP_MOVE) tapok = 0;
    }
    if (landed && n) { t_down = t; most = 0; tapok = gl == 0 && since(t, t_typed) > TYPE_MS; tdrag = t_tap && t - t_tap < 250; if (gl != 0) before = gl, t_before = t; gl = 0; mode = NONE; }      /* a touch also stops the gliding */
    memcpy(f, g, sizeof f); nf = n; if (n > most) most = n;

    /* the pad pressed down */
    if (pressed != was_b) {
        was_b = pressed; tapok = 0;
        if (pressed) {
            button = 1;
            if (n >= 3) button = 4;
            else if (n == 2) { if (iabs(f[0].x - f[1].x) < 4000 && iabs(f[0].y - f[1].y) < 3000) button = 2; }
            else if (n == 1 && f[0].x > wide / 2 && f[0].y > high * 82 / 100) button = 2;
            press_free = 0; if (n) press_x = f[0].x, press_y = f[0].y;
        }
        pad_buttons(pressed ? button : 0);
    }
    if (dragging && n != 1) { dragging = 0; pad_buttons(0); tapok = 0; }
    if (!n) swiped = 0;
    /* three fingers that came together: nothing but a swipe or a tap */
    if (n && swiped) { mode = REST; t_rest = t; return; }
    if (n == 3 && !was_b) {
        int dx = 0, dy = 0, same = 1; u64 a = f[0].t0, b = a; for (i = 0; i < 3; i++) { dx += f[i].x - f[i].x0; dy += f[i].y - f[i].y0; if (f[i].t0 < a) a = f[i].t0; if (f[i].t0 > b) b = f[i].t0; } dx /= 3; dy /= 3;
        for (i = 0; i < 3; i++) if ((i64)(f[i].x - f[i].x0) * dx <= 0 || iabs(f[i].x - f[i].x0) * 3 < iabs(dx)) same = 0;
        if (b - a <= SWIPE_MS) { mode = REST; t_rest = t; if (same && iabs(dx) >= SWIPE_AT && iabs(dx) >= iabs(dy) * 2) { swiped = 1; tapok = 0; pad_swipe(dx < 0 ? 1 : -1); } return; }
    }
    if (!n) {
        if (most && tapok && t - t_down <= TAP_MS + (most > 1 ? 60 : 0) && most <= 3) { int b = most == 1 ? 1 : most == 2 ? 2 : 4; pad_buttons(b); pad_buttons(0); if (b == 1) t_tap = t; }
        glide(); mode = NONE; return;
    }
    /* the pad held down with one finger while another one moves: that one leads the pointer, to highlight with */
    if (was_b && button == 1 && n > 1) {
        Finger *a = &f[0]; int v, w = -1; for (i = 0; i < n; i++) if ((v = iabs(f[i].x - f[i].lx) + iabs(f[i].y - f[i].ly)) > w) w = v, a = &f[i];
        if (w > 5 && w < 2500) pad_move(a->x - a->lx, a->y - a->ly); mode = REST; t_rest = t; return;
    }
    /* fingers that count: not a thumb resting at the bottom beside another one */
    for (i = 0; i < n; i++) { int with = 0; for (j = 0; j < n; j++) if (j != i && iabs((int)(f[i].t0 - f[j].t0)) < TOGETHER_MS) with = 1; if (n == 1 || with || f[i].y0 < high - THUMB || f[i].far > 120) u[live++] = &f[i]; }
    if (!live) u[live++] = &f[0];

    if (mode == SCROLL || mode == PINCH) { if (two_go(t, u, live)) return; }
    if (live == 1) {
        Finger *a = u[0]; int dx = 0, dy = 0;
        if (mode == TWO || mode == SCROLL || mode == PINCH) { glide(); mode = REST; t_rest = t; a->hx = a->x; a->hy = a->y; }       /* the other finger went first */
        if (mode == REST) { if (t - t_rest > 120) gl = 0; if (t - t_rest < 250 || gl != 0) { a->hx = a->x; a->hy = a->y; return; } mode = POINT; a->on = 1; }
        mode = POINT;
        if (!a->on) { if (a->far < HOLD && t - a->t0 < 180) return; if (since(t, t_typed) < TYPE_MS && a->t0 < t_typed) return; a->on = 1; a->hx = a->x; a->hy = a->y; if (tdrag && !was_b && n == 1) { tdrag = 0; dragging = 1; tapok = 0; pad_buttons(1); } return; }
        if (was_b && !press_free) { if (iabs(a->x - press_x) + iabs(a->y - press_y) < 150) { a->hx = a->x; a->hy = a->y; return; } press_free = 1; }    /* pressing makes the finger slip */
        /* a resting finger trembles a little: the pointer follows JITTER behind */
        if (a->x > a->hx + JITTER) dx = a->x - JITTER - a->hx; else if (a->x < a->hx - JITTER) dx = a->x + JITTER - a->hx;
        if (a->y > a->hy + JITTER) dy = a->y - JITTER - a->hy; else if (a->y < a->hy - JITTER) dy = a->y + JITTER - a->hy;
        a->hx += dx; a->hy += dy;
        if (iabs(dx) > 2500 || iabs(dy) > 2500) return;                                 /* 25 mm in one report: not a finger moving */
        if (dx || dy) pad_move(dx, dy);
        return;
    }
    if (live > 2 && mode == TWO) {                                                       /* the two were there first: what comes later is a palm */
        u64 since = 0; for (i = 0; i < live; i++) if ((u[i]->id == W.a || u[i]->id == W.b) && u[i]->t0 > since) since = u[i]->t0;
        for (i = j = 0; i < live; i++) if (!since || u[i]->id == W.a || u[i]->id == W.b || u[i]->t0 <= since + TOGETHER_MS) u[j++] = u[i]; live = j;
    }
    if (live != 2) { mode = REST; t_rest = t; return; }
    {   Finger *a = u[0], *b = u[1], *c; int d = apart(a, b), k, o, q;
        if (mode == TWO && a->id == W.b && b->id == W.a) c = a, a = b, b = c;
        if (mode != TWO || a->id != W.a || b->id != W.b) { two_begin(a, b); return; }
        o = (W.ax - W.bx) / 2; q = (W.ay - W.by) / 2;
        if ((k = kind(a->x - W.ax, a->y - W.ay, b->x - W.bx, b->y - W.by, iabs(d - isq(o * o + q * q) * 2)))) { tapok = 0; if (k == SCROLL) to_scroll((a->y - W.ay + b->y - W.by) / 2); else to_pinch(d); W.ratio = 1000; anchor(a, b); }
    }
}
/* pad_pinch(): how far the fingers are apart, 1000 as at the beginning; 0 when it is over */
/* Which of them are fingers. A palm is what the pad calls one (it often says so only after a moment: then it stays one until it is lifted, unless it is one of
 * two that scroll or zoom, such as a thumb lying flat); what lands while somebody types, until it goes FREE far after that; and what lands alone at the edge at
 * the left, the right or the top, where hands rest, until it leaves the edge or the pad is pressed down */
static int hands(u64 t, const Touch *c, int n, int *pressed, Touch *o, int *late) {
    int i, j, k = 0, real = 0; if (n > 10) n = 10;
    for (i = j = 0; i < nct; i++) { int q; for (q = 0; q < n && c[q].id != ct[i].id; q++); if (q < n) ct[j++] = ct[i]; } nct = j;
    for (i = 0; i < n; i++) {
        int edge = c[i].x < EDGE || c[i].x > wide - EDGE || c[i].y < TOP, m; for (j = 0; j < nct && ct[j].id != c[i].id; j++);
        if (j == nct) { nct++; ct[j].id = c[i].id; ct[j].x0 = c[i].x; ct[j].y0 = c[i].y; ct[j].t0 = t; ct[j].what = c[i].palm ? PALM : t_burst && since(t, t_burst) < BURST_MS ? TYPED : edge ? EDGED : COUNTS; }
        else if (c[i].palm && ct[j].what != PALM && !(ct[j].what == COUNTS && (mode == SCROLL || mode == PINCH))) ct[j].what = PALM;
        m = iabs(c[i].x - ct[j].x0) + iabs(c[i].y - ct[j].y0);
        if (ct[j].what == TYPED && (*pressed || (since(t, t_burst) > BURST_MS && m > FREE))) ct[j].what = COUNTS, *late = 1;
        if (ct[j].what == EDGED) { int w, with = 0; for (w = 0; w < nct; w++) if (w != j && ct[w].what < TYPED && iabs((int)(ct[w].t0 - ct[j].t0)) < TOGETHER_MS) with = 1; if (*pressed || with) ct[j].what = COUNTS; else if (!edge && m > 200) ct[j].what = COUNTS, *late = 1; }
        if (ct[j].what != PALM) real = 1;
        if (ct[j].what == COUNTS) o[k++] = c[i];
    }
    if (n && !real) *pressed = 0; return k;
}
void gesture_frame(u64 t, const Touch *c, int n, int pressed) { Touch o[10]; int late = 0; n = hands(t, c, n, &pressed, o, &late); frame_(t, o, n, pressed); if (late) tapok = 0; if (pinching && mode != PINCH) { pinching = 0; pad_pinch(0); } }
/* between the reports: gliding after a scroll, and fingers whose "lifted" got lost */
void gesture_tick(u64 t) {
    if (pinching && t - t_frame > 1200) { pinching = 0; pad_pinch(0); }
    if (nf && t - t_frame > (mode == SCROLL || mode == PINCH ? 1200 : 400)) { tapok = 0; mode = NONE; nf = 0; if (dragging) { dragging = 0; pad_buttons(0); } if (was_b) { was_b = 0; pad_buttons(0); } }
    if (gl != 0 && !t_glide) t_glide = t - 8;                                                /* the pad's clock is a little behind ours: gliding goes by ours */
    if (gl != 0 && t > t_glide) {
        u64 dt = t - t_glide; static double rest; double go = gl * dt; int n;
        if (dt < 8) return; if (dt > 100) dt = 100;
        t_glide = t; rest += go; n = (int)rest; rest -= n; if (n) pad_scroll(n, (int)(gl * 1000));
        gl -= gl * dt / GLIDE_MS; if (gl < GLIDE_END / 10.0 && gl > -GLIDE_END / 10.0) { gl = 0; rest = 0; }
    }
}

/* ---------------------------------------------------------------- the touch screen
 *   tap            click there
 *   one finger     the page follows it, and glides on when it is let go
 *   resting        for HOLD_MS: highlights the word there; moving on highlights more
 *   two fingers    apart or together: zoom; the same way: scroll
 *   three fingers  to the side: another workspace (four do as well)
 * While something is being drawn on the screen (glass_draw, shot.c) a finger draws from the moment it lands.
 */
int glass_draw;
enum { SLOP = 250, HOLD_MS = 450, TWO_AT = 300, GLASS_SWIPE = 1500 };
enum { T_NONE, T_DOWN, T_MOVE, T_HELD, T_TWO, T_ZOOM, T_OVER };
static Touch q0[2]; static int tn, tmode, tx, ty, tx0, ty0, td, tid; static u64 tt, tt0; static double tv, tg, trest; static u64 tgt;
static int zooming;
static int far2(int ax, int ay, int bx_, int by_) { return isq((ax - bx_) / 2 * ((ax - bx_) / 2) + (ay - by_) / 2 * ((ay - by_) / 2)) * 2; }
int touch_active(void) { return tn || tg != 0; }
void touch_stop(void) { tg = 0; }
static void touch_(u64 t, const Touch *c, int n) {
    int x, y, d, dy; u64 dt = t - tt;
    if (n > 2) {                                                                          /* three: to the side is another workspace. Otherwise a palm */
        static int sx, sy, wx, wy, gone; static u64 last3; int i; for (x = y = i = 0; i < n; i++) x += c[i].x, y += c[i].y; x /= n; y /= n; if (tmode == T_HELD) scr_drop();
        if (tn < 3 && (!tn || t - last3 > 100)) wx = wy = gone = 0; last3 = t; if (tn < 3) ; else if (tn == n && iabs(x - sx) < 3000 && iabs(y - sy) < 3000) wx += x - sx, wy += y - sy;      /* the way, also when one of them is lost for a moment: then only their middle leaps */
        sx = x; sy = y; if (n < 5 && !gone && iabs(wx) >= GLASS_SWIPE && iabs(wx) >= iabs(wy) * 2) gone = 1, pad_swipe(wx < 0 ? 1 : -1);
        tmode = T_OVER; tn = n; tt = t; return; }
    if (!n) {
        if (tmode == T_DOWN) scr_tap(tx0, ty0); else if (tmode == T_HELD) scr_drop();
        else if (tmode == T_MOVE && dt < 60 && (tv > 3 || tv < -3)) { tg = tv; tgt = 0; trest = 0; }
        tmode = T_NONE; tn = 0; tt = t; return;
    }
    x = n == 2 ? (c[0].x + c[1].x) / 2 : c[0].x; y = n == 2 ? (c[0].y + c[1].y) / 2 : c[0].y; d = n == 2 ? far2(c[0].x, c[0].y, c[1].x, c[1].y) : 0;
    if (!tn) { scr_contact(); tmode = tg != 0 ? T_MOVE : T_DOWN; tg = 0; tt0 = t; tx0 = tx = x; ty0 = ty = y; tid = c[0].id; tv = 0; if (glass_draw && n == 1) { tmode = T_HELD; tx = x; ty = y; tn = n; tt = t; scr_hold(x, y); return; } }      /* catching a gliding page is no tap */
    if (n == 2 && tn < 2) { if (tmode == T_HELD) { scr_drop(); tmode = T_OVER; } else { tmode = T_TWO; tx0 = tx = x; ty0 = ty = y; td = d; tv = 0; } }
    if (n == 1 && tn == 2) { tmode = tmode == T_TWO ? T_OVER : T_OVER; }                    /* one of two lifted: wait for the other */
    if (n == 1 && c[0].id != tid && tmode != T_OVER) { tx = x; ty = y; tid = c[0].id; }
    tn = n; dy = y - ty;
    if (tmode == T_DOWN) {
        if (far2(x, y, tx0, ty0) > SLOP) { tmode = T_MOVE; tx = x; ty = y; tt = t; return; }
        if (t - tt0 >= HOLD_MS) { tmode = T_HELD; tx = x; ty = y; scr_hold(tx0, ty0); }
    } else if (tmode == T_HELD) {
        if (far2(x, y, tx, ty) > (glass_draw ? 12 : 80)) { tx = x; ty = y; scr_drag(x, y); }
    } else if (tmode == T_MOVE) {
        if (dt) { double v = (double)dy / dt, k = dt > 40 ? 1 : dt / 40.0; tv += (v - tv) * k; }
        ty = y; tx = x; if (dy && iabs(dy) < 6000) scr_scroll(dy, tx0, ty0);
    } else if (tmode == T_TWO) {
        int T = far2(x, y, tx0, ty0), D = iabs(d - td);
        if (D >= TWO_AT && D * 2 >= T * 3) { tmode = T_ZOOM; if (d < 1500) d = 1500; td = d; }
        else if (T >= TWO_AT && T > D) { ty = y; tmode = T_MOVE; tv = 0; }
    } else if (tmode == T_ZOOM) {
        zooming = 1; scr_pinch(d * 1000 / td, x, y);
    }
    tt = t;
}
void touch_frame(u64 t, const Touch *c, int n) { touch_(t, c, n); if (zooming && tmode != T_ZOOM) { zooming = 0; scr_pinch(0, 0, 0); } }
void touch_tick(u64 t) {
    if (zooming && t - tt > 3000) { zooming = 0; scr_pinch(0, 0, 0); }
    if (tn && tmode == T_DOWN && t - tt0 >= HOLD_MS) { tmode = T_HELD; scr_hold(tx0, ty0); }        /* a finger that keeps still may send nothing */
    if (tn && t - tt > 3000) { if (tmode == T_HELD) scr_drop(); tn = 0; tmode = T_NONE; }
    if (tg != 0 && !tgt) tgt = t - 8;
    if (tg != 0 && t >= tgt + 8) {
        u64 dt = t - tgt; int n; if (dt > 100) dt = 100; tgt = t; trest += tg * dt; n = (int)trest; trest -= n; if (n) scr_scroll(n, tx0, ty0);
        tg -= tg * dt / 450; if (tg < 1 && tg > -1) tg = 0;
    }
}
