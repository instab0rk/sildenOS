/* The screens (Start+Shift+M, or "monitor window"): a picture of them that can be moved about, what they show, and which is the main one. The same picture is in
 * SETTINGS, Screens. What it stands for is in screen.c; here it is only shown and asked for. */
#include "kernel.h"
extern int screen_turned; void screen_turn(int on);
enum { WIDE = 66, HIGH = 11, KEEPS = 12000 }; enum { PIC, SHOW, MAIN, TURNB, SWAP, FIND, KEEP, BACK };
static struct { int what, n, row; Rect r; } item[16]; static int nitem, sel; static Rect win; static u64 opened, drawn; static char note[100];
static int was_show, was_main; static u64 until;                     /* until: a choice that goes back by itself when nobody says that it is good */

/* ---------------------------------------------------------------- the picture */
static Rect bx[2]; static int nbx, pic_tab; static u64 pic_at; static Rect pic_r;       /* where the laptop and the monitor are in it */
static int hold = -1, hdx, hdy;                                      /* the one that is being moved, and where the pointer has it */
static int in(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static void one(int i, Rect b, const char *name, int w, int h, int what, int bg) {
    char t[60]; int f = what & 4 ? C_HI : what & 8 ? C_TEXT : C_LINE, k = b.w - 4, y = b.y + 1; fill(b, ' ', C_TEXT, hold == i ? C_INPUT : bg); box(b, f, hold == i ? C_INPUT : bg, 0); if (hold == i) bg = C_INPUT;
    text(b.x + 2, y++, f == C_LINE ? C_SUB : f, bg, "%.*s", k, name); if (b.h > 3) { sprintf(t, "%dx%d", w, h); text(b.x + 2, y++, C_SUB, bg, "%.*s", k, t); }
    if (b.h > 4) text(b.x + 2, y, what & 8 ? C_OK : C_LINE, bg, "%.*s", k, !(what & 8) ? "dark" : nbx > 1 && monitor_show == 3 ? what & 2 ? "main screen" : "its own" : nbx > 1 && !monitor_show ? "the same picture" : "");
    if (b.h > 5 && side_on && nbx > 1) { int t_ = what & 4 ? sys.tab : side_tab(); text(b.x + 2, b.y + b.h - 2, C_SUB, bg, "%.*s", k, t_ == DESK2 ? "" : t_ ? sys.tabs[t_].name : "TERMINALS"); }
}
void mon_picture(Rect r, int bg) {
    char n[2][40]; int w[2], h[2], what[2], i, up = monitor_side > 1, W, H, s, x, y, gap = 0; nbx = 0; pic_r = r; pic_tab = sys.tab; pic_at = ticks_ms(); fill(r, ' ', C_TEXT, bg); if (r.w < 20 || r.h < 5) return;
    for (i = 0; i < 2; i++) if (monitor_at(i, n[i], &w[i], &h[i], &what[i])) nbx++; else break; if (!nbx) return;
    if (nbx == 1) W = w[0], H = h[0]; else if (up) W = w[0] > w[1] ? w[0] : w[1], H = h[0] + h[1]; else W = w[0] + w[1], H = h[0] > h[1] ? h[0] : h[1];
    s = W / r.w + 1; if (H / 2 / r.h + 1 > s) s = H / 2 / r.h + 1; if (nbx == 1) s = s * 3 / 2;                  /* pixels to a column; a letter is twice as high as wide */
    for (i = 0; i < nbx; i++) { bx[i].w = w[i] / s; bx[i].h = h[i] / 2 / s; if (bx[i].w < 14) bx[i].w = 14; if (bx[i].h < 3) bx[i].h = 3; }
    if (nbx == 1) { bx[0].x = r.x + (r.w - bx[0].w) / 2; bx[0].y = r.y + (r.h - bx[0].h) / 2; }
    else {
        int a = monitor_side == 0 || monitor_side == 3 ? 0 : 1, b = !a;                                       /* a: the left or the upper one */
        if (up) { y = r.y + (r.h - bx[0].h - bx[1].h - gap) / 2; bx[a].y = y; bx[b].y = y + bx[a].h + gap; for (i = 0; i < 2; i++) bx[i].x = r.x + (r.w - bx[i].w) / 2; }
        else { x = r.x + (r.w - bx[0].w - bx[1].w - gap) / 2; bx[a].x = x; bx[b].x = x + bx[a].w + gap; for (i = 0; i < 2; i++) bx[i].y = r.y + (r.h - bx[i].h) / 2; }
    }
    if (hold >= nbx) hold = -1; for (i = 0; i < nbx; i++) if (i != hold) one(i, bx[i], n[i], w[i], h[i], what[i], bg);
    if (hold >= 0) { Rect b = bx[hold]; b.x = sys.mx - hdx; b.y = sys.my - hdy; if (b.x + b.w > r.x + r.w) b.x = r.x + r.w - b.w; if (b.y + b.h > r.y + r.h) b.y = r.y + r.h - b.h; if (b.x < r.x) b.x = r.x; if (b.y < r.y) b.y = r.y; one(hold, b, n[hold], w[hold], h[hold], what[hold], bg); }
}
/* the side on which screen k is of the other one, when its middle is at x, y */
static int side_at(int k, int x, int y) {
    Rect o = bx[!k], b = bx[k]; int dx = (x * 2 - o.x * 2 - o.w) * 100 / (o.w + b.w), dy = (y * 2 - o.y * 2 - o.h) * 100 / (o.h + b.h); return abs(dx) >= abs(dy) ? dx < 0 : dy < 0 ? 2 : 3;
}
int mon_dragging(void) { return hold >= 0; }
/* 1: that was for the picture. A screen is taken with the pointer or a finger and let go on another side of the other one */
int mon_picture_key(Key k) {
    int i, s; if (k.key == K_DROP && hold >= 0) { i = hold; s = side_at(i, sys.mx - hdx + bx[i].w / 2, sys.my - hdy + bx[i].h / 2); hold = -1; if (!i) s ^= 1; if (s != monitor_side) { klog("screens: the monitor goes %s\n", s == 0 ? "to the right" : s == 1 ? "to the left" : s == 2 ? "above" : "below"); monitor_place(s, -1); } return 1; }
    if (k.key != K_DRAG) return 0; if (hold >= 0) return 1; if (nbx < 2 || pic_tab != sys.tab || ticks_ms() - pic_at > 1500 || !in(pic_r, sys.sx, sys.sy)) return 0;
    for (i = 0; i < 2; i++) if (in(bx[i], sys.sx, sys.sy)) { hold = i; hdx = sys.sx - bx[i].x; hdy = sys.sy - bx[i].y; return 1; } return 0;
}

/* ---------------------------------------------------------------- the window */
void mon_window(void) { tray_on = 7; spot_on = 0; sel = 0; note[0] = 0; hold = -1; opened = ticks_ms(); klog("menu: the screens\n"); }
static int add(int what, int n, int row, Rect r) { if (nitem == 16) return 0; item[nitem].what = what; item[nitem].n = n; item[nitem].row = row; item[nitem].r = r; return nitem++ == sel; }
static int button(int what, int n, int row, int x, int y, const char *s, int lit) { int w = (int)strlen(s) + 2, on = add(what, n, row, rect(x, y, w, 1)); text(x, y, on ? C_BACK : lit ? C_BACK : C_HI, on ? C_TEXT : lit ? C_OK : C_LINE, " %s ", s); return x + w + 1; }
void mon_draw(void) {
    int w = sys.cols - 2 < WIDE ? sys.cols - 2 : WIDE, x, y, e, two, p, q, r, high = HIGH; char name[40]; two = monitor_at(1, name, &p, &q, &r); drawn = ticks_ms(); if (sys.rows < high + 14) high = sys.rows - 14; if (high < 5) high = 5; nitem = 0;
    win = rect((sys.cols - w) / 2, (sys.rows - high - 13) / 2, w, high + (two ? 12 : 8)); if (win.x < 0) win.x = 0; if (win.y < 1) win.y = 1; fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "SCREENS"); x = win.x + 3; y = win.y + 2;
    if (add(PIC, 0, 0, rect(win.x + 2, y, w - 4, high)) && two && !until) { put(win.x + 1, y + high / 2, 0x25BA, C_HI, C_NODE); put(win.x + w - 2, y + high / 2, 0x25C4, C_HI, C_NODE); } mon_picture(rect(win.x + 2, y, w - 4, high), C_NODE); y += high + 1;
    if (until) {
        int left = (int)((until > ticks_ms() ? until - ticks_ms() : 0) / 1000); text(x, y, C_HI, C_NODE, "Is it good like this? It goes back by itself in %d", left); e = button(KEEP, 0, 1, x, y + 2, "KEEP IT", 0); button(BACK, 0, 1, e, y + 2, "GO BACK", 0); if (sel >= nitem || sel < 1) sel = 1; return;
    }
    if (two) {
        text(x, y, C_SUB, C_NODE, "Show"); e = button(SHOW, 3, 1, x + 7, y, "BESIDE EACH OTHER", monitor_show == 3); e = button(SHOW, 0, 1, e, y, "THE SAME", monitor_show == 0); e = button(SHOW, 1, 1, e, y, "LAPTOP", monitor_show == 1); button(SHOW, 2, 1, e, y, "MONITOR", monitor_show == 2); y += 2;
        text(x, y, C_SUB, C_NODE, "Main"); e = button(MAIN, 0, 2, x + 7, y, "LAPTOP", monitor_show == 3 && !monitor_main); e = button(MAIN, 1, 2, e, y, "MONITOR", monitor_show == 3 && monitor_main); if (monitor_show == 3) button(SWAP, 0, 2, e + 2, y, "CHANGE THE WORKSPACES OVER", 0); y += 2;
    }
    e = button(TURNB, 0, 3, x, y, screen_turned ? "LAPTOP IS UPSIDE DOWN" : "TURN THE LAPTOP'S PICTURE", screen_turned); if (!two) button(FIND, 0, 3, e, y, "LOOK FOR A MONITOR", 0); y += 2; if (sel >= nitem) sel = 0;
    text(x, y, note[0] ? C_GW : C_SUB, C_NODE, "%.*s", w - 6, note[0] ? note : !two ? "There is one screen. Plug a monitor in, then look for it" : "Move a screen: pointer, finger or the arrow keys");
    text(x, y + 1, C_SUB, C_NODE, "%.*s", w - 6, two && monitor_show == 3 ? "Start+Tab: the other screen   Start+O: changes them over" : "Tab: next   Enter: use it   Esc: close");
}
static void back(void) { until = 0; monitor_main = was_main; monitor_set(was_show); strcpy(note, "It is as it was before"); sel = 0; klog("screens: back\n"); redraw(); }
void mon_tick(void) {
    if (until && ticks_ms() >= until) { back(); set_status(C_GW, "The screens are as they were before: nobody pressed Keep"); return; }
    if (tray_on == 7 && until && ticks_ms() - drawn > 250) redraw();
}
static void go(int i) {
    static const char *const say[] = { "the same", "laptop", "monitor", "beside" }; if (i < 0 || i >= nitem) return; note[0] = 0;
    switch (item[i].what) {
    case SHOW: if (item[i].n == monitor_show) return; was_show = monitor_show; was_main = monitor_main; klog("screens: shows %s\n", say[item[i].n]); if (!monitor_set(item[i].n)) { strcpy(note, "That screen does not take a picture"); return; } until = ticks_ms() + KEEPS; sel = 1; tray_on = 7; break;
    case MAIN: monitor_place(-1, item[i].n); if (monitor_show != 3) strcpy(note, "It counts when they are beside each other"); klog("screens: main %s\n", item[i].n ? "monitor" : "laptop"); break;
    case TURNB: screen_turn(-1); break; case SWAP: side_exchange(); break; case FIND: tray_on = 0; spot_command("monitor find", 1); break;
    case KEEP: until = 0; monitor_save(); strcpy(note, "Kept, also for the next start"); set_status(C_TEXT, "Ready"); sel = 0; klog("screens: kept\n"); break; case BACK: back(); break;
    }
}
static int row_of(int r, int d) { int i; for (; r >= 0 && r < 4; r += d) for (i = 0; i < nitem; i++) if (item[i].row == r) return i; return -1; }
int mon_key(Key k) {                                                  /* 1: done with it */
    static const int side[] = { [K_UP] = 2, [K_DOWN] = 3, [K_RIGHT] = 0, [K_LEFT] = 1 }; int i; char n[40]; int a; if (k.logo || (k.ctrl && k.ch != 'c') || (k.key >= K_F1 && k.key <= K_F12)) return 0;
    if (k.key == K_DRAG || k.key == K_DROP) { mon_picture_key(k); return 1; }
    if (k.key == K_CLICK || k.key == K_DCLICK) {
        if (!in(win, sys.mx, sys.my)) { if (!until && ticks_ms() - opened > 450) tray_on = 0; return 1; } if (k.key == K_DCLICK) return 1;
        for (i = nitem - 1; i >= 0 && !in(item[i].r, sys.mx, sys.my); i--); if (i < 0 && sys.touch) for (i = nitem - 1; i > 0; i--) { Rect r = item[i].r; r.y--; r.h = 3; if (in(r, sys.mx, sys.my)) break; }      /* a finger is less exact */
        if (i >= 0 && !(until && !i)) { sel = i; go(i); } return 1;
    }
    if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { if (until) back(); else tray_on = 0; return 1; } if (until && (k.ch == 'y' || k.ch == 'n')) { go(k.ch == 'y' ? 1 : 2); return 1; }
    if (k.ch == 9) { do sel = (sel + (k.shift ? nitem - 1 : 1)) % nitem; while (until && !sel); note[0] = 0; return 1; } if (k.ch == '\n' || k.ch == ' ') { if (!sel) sel = nitem > 1; else go(sel); return 1; }
    if (k.key != K_UP && k.key != K_DOWN && k.key != K_LEFT && k.key != K_RIGHT) return 0; note[0] = 0;
    if (!sel) { if (!monitor_at(1, n, &a, &a, &a)) { if (k.key == K_DOWN) sel = 1; return 1; } if (side[k.key] != monitor_side) klog("screens: the monitor goes %s\n", k.key == K_RIGHT ? "to the right" : k.key == K_LEFT ? "to the left" : k.key == K_UP ? "above" : "below"), monitor_place(side[k.key], -1); return 1; }
    if (k.key == K_LEFT || k.key == K_RIGHT) { i = sel + (k.key == K_LEFT ? -1 : 1); if (i > 0 && i < nitem) sel = i; return 1; }
    i = row_of(item[sel].row + (k.key == K_UP ? -1 : 1), k.key == K_UP ? -1 : 1); if (i >= 0 && !(until && !i)) sel = i; return 1;
}
