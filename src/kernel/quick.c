/* Quick settings (Start+A): what is changed most often, in one small window under the top bar. The rows are those of SETTINGS (settings.c), so there is one
 * place that knows what they are and how they are changed. */
#include "kernel.h"
int quick_get(int i, char *name, char *val, int *num, int *most, int *onoff); void quick_change(int i, int d); void lock_soon(void); void settings_open(int c); int user_have(int *minutes);
static Rect win; static int sel, n, row[24]; static u64 opened; enum { WIDE = 50 }; static const char *const foot[] = { "SETTINGS", "CALENDAR", "LOCK", "POWER" };
void quick_open(void) { tray_on = 4; spot_on = 0; sel = 0; opened = ticks_ms(); klog("menu: quick settings\n"); }
static Rect button(int i) { static const int x[] = { 2, 14, 26, 34 }, w[] = { 10, 10, 6, 7 }; return rect(win.x + x[i], win.y + win.h - 2, w[i], 1); }
void quick_draw(void) {
    int i, v, most, sw, w = sys.cols - 2 < WIDE ? sys.cols - 2 : WIDE; char a[60], b[100]; n = 0;
    for (i = 0; n < 24 && (v = quick_get(i, a, b, &sw, &most, &sw)) >= 0; i++) if (v) row[n++] = i; if (n > sys.rows - 8) n = sys.rows - 8; if (sel >= n + 4) sel = 0;
    win = rect(sys.cols - w - 1, 1, w, n + 6); fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "QUICK SETTINGS");
    for (i = 0; i < n; i++) {
        int num, on = i == sel, bg = on ? C_INPUT : C_NODE, y = win.y + 2 + i, x = win.x + 19, e, j; quick_get(row[i], a, b, &num, &most, &sw); fill(rect(win.x + 1, y, w - 2, 1), ' ', C_TEXT, bg); text(win.x + 2, y, on ? C_HI : C_TEXT, bg, "%.16s", a);
        if (sw >= 0) { text(x + 2, y, sw ? C_BACK : C_SUB, sw ? C_OK : C_LINE, sw ? "  ON  " : "  OFF "); continue; } put(x, y, 0x25C4, C_HI, bg); put(win.x + w - 3, y, 0x25BA, C_HI, bg);
        if (most > 0) { for (j = 0; j < 20; j++) put(x + 2 + j, y, j < num * 20 / most || !j ? 0x2588 : 0x2591, C_GW, bg); text(x + 23, y, on ? C_HI : C_TEXT, bg, "%d", num); } else { e = win.x + w - 5 - x; text(x + 2, y, on ? C_HI : C_GW, bg, "%.*s", e > 0 ? e : 0, b); }
    }
    for (i = 0; i < 4; i++) { Rect r = button(i); int on = sel == n + i; fill(r, ' ', C_TEXT, on ? C_TEXT : C_LINE); text(r.x + 1, r.y, on ? C_BACK : C_HI, on ? C_TEXT : C_LINE, "%s", foot[i]); }
}
static void press(int i) { int m; void cal_open(void); if (i == 0) tray_on = 0, settings_open(-1); else if (i == 1) cal_open(); else if (i == 2) { tray_on = 0; if (user_have(&m)) lock_soon(); else set_status(C_GW, "No password yet: SETTINGS, User and lock, makes one"); } else power_window(); }
int quick_key(Key k) {
    int i, d = 0; if (k.logo || k.ctrl || (k.key >= K_F1 && k.key <= K_F12)) return 0;
    if (k.key == K_CLICK || k.key == K_DCLICK) {
        if (sys.mx < win.x || sys.my < win.y || sys.mx >= win.x + win.w || sys.my >= win.y + win.h) { if (ticks_ms() - opened > 450) tray_on = 0; return 1; } for (i = 0; i < 4; i++) { Rect r = button(i); if (sys.my == r.y && sys.mx >= r.x && sys.mx < r.x + r.w) { press(i); return 1; } }
        i = sys.my - win.y - 2; if (i < 0 || i >= n) return 1; sel = i; if (sys.mx < win.x + 18) return 1; { char a[60], b[100]; int num, most, sw, x = sys.mx - win.x - 21, t; quick_get(row[i], a, b, &num, &most, &sw); if (sw >= 0) { quick_change(row[i], 1); return 1; } if (most > 0 && x >= 0 && x < 20) { for (t = 0; t < 60; t++) { int was = num, to = (x + 1) * most / 20; if (num == to) break; quick_change(row[i], num < to ? 1 : -1); quick_get(row[i], a, b, &num, &most, &sw); if (num == was || (was < to) != (num < to)) break; } return 1; } quick_change(row[i], x < 0 ? -1 : 1); } return 1;
    }
    if (k.key == K_UP || k.key == K_WHEELUP || (k.ch == 9 && k.shift)) { sel = sel ? sel - 1 : n + 3; return 1; } if (k.key == K_DOWN || k.key == K_WHEELDOWN || k.ch == 9) { sel = (sel + 1) % (n + 4); return 1; }
    if (k.key == K_LEFT) d = -1; else if (k.key == K_RIGHT) d = 1; else if (k.ch == '\n' || k.ch == ' ') { if (sel >= n) { press(sel - n); return 1; } d = 1; } else return 0;
    if (sel >= n) sel = n + (sel - n + d + 4) % 4; else quick_change(row[sel], d); return 1;
}
