/* The Bluetooth window (Start+K, or its sign in the top bar): on and off, what is paired, looking for keyboards and mice, and pairing them. bluetooth.c does the work, in the
 * background; here it is only shown and asked for. So the window can be closed meanwhile, and a notification says how it ended. */
#include "kernel.h"
int hotspot_at(int x, int y); int utf8_next(const char **s);
enum { WIDE = 58, SWITCH = 0, DEV, NEAR, LOOKB, STOPB, YESB, NOB }; static struct { int what, n; Rect r; } item[48]; static int nitem, sel, sure = -1, place, before; static Rect win, gone_; static u64 opened, drawn; static char note[100];
static int at_(Rect r) { return sys.mx >= r.x && sys.my >= r.y && sys.mx < r.x + r.w && sys.my < r.y + r.h; }
static const char *kind(int k) { return k == 1 ? "keyboard" : k == 2 ? "mouse" : k == 3 ? "keyboard, mouse" : "device"; }
void bt_window(void) {
    int i; const char *q; if (sys.safemode || sys.installer) { set_status(C_GW, "Bluetooth is not there in this start of sildenOS"); return; } place = -1; for (i = 0; i < sys.cols; i++) if (hotspot_at(i, 0) == K_BARBT) { place = i; break; }
    tray_on = 6; spot_on = 0; before = -1; sel = bt_paired(0, &q, &i) ? 1 : -1; sure = -1; note[0] = 0; nitem = 0; opened = ticks_ms(); klog("menu: Bluetooth\n");      /* -1: LOOK, as soon as it is drawn */
}
static int add(int what, int n, Rect r) { if (nitem == 48) return 0; item[nitem].what = what; item[nitem].n = n; item[nitem].r = r; return nitem++ == sel; }
static void cut(int x, int y, int w, int fg, int bg, const char *s) { const char *e = s; int k = 0; while (*e && k < w) utf8_next(&e), k++; text(x, y, fg, bg, "%.*s", (int)(e - s), s); }
static void button(int what, int x, int y, const char *s) { int w = (int)strlen(s) + 4, on = add(what, 0, rect(x, y, w, 1)); fill(rect(x, y, w, 1), ' ', C_TEXT, on ? C_TEXT : C_LINE); text(x + 2, y, on ? C_BACK : C_HI, on ? C_TEXT : C_LINE, "%s", s); }
void bt_window_draw(void) {
    BtView v; const char *q; int i, k, r, w = sys.cols - 2 < WIDE ? sys.cols - 2 : WIDE, np = 0, nn = 0, most = (sys.rows - 16) / 2, x, y, in = w - 4, on, bg, what = sel >= 0 && sel < nitem ? item[sel].what : sel < 0 ? LOOKB : -1, num = what >= 0 && sel >= 0 ? item[sel].n : 0; char dots[4] = "..."; if (most < 2) most = 2; bt_view(&v); dots[ticks_ms() / 400 % 4] = 0; drawn = ticks_ms();
    while (bt_paired(np, &q, &k)) np++; while (bt_near(nn, &q, &k)) nn++; if (np > most) np = most; if (nn > most) nn = most;
    win = rect(place < 0 ? sys.cols - w - 1 : place - 1, 1, w, v.job == BT_PAIRS ? 13 : 13 + (np ? np : 1) + (nn ? nn : 1)); if (win.x + w > sys.cols) win.x = sys.cols - w; if (win.x < 0) win.x = 0; x = win.x + 2; fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "BLUETOOTH"); nitem = 0; gone_ = rect(0, 0, 0, 0);
    if (v.job == BT_PAIRS) {                                          /* nothing else counts now */
        char b[16]; y = win.y + 2; before = v.job; if (sel < 0 || sel > 1) sel = 0; text(x, y, C_TEXT, C_NODE, "Pairing with"); cut(x + 13, y, in - 13, C_HI, C_NODE, v.name);
        if (v.asked) text(x, y + 2, C_TEXT, C_NODE, "Does it show the same number?"); else if (v.number) text(x, y + 2, C_TEXT, C_NODE, "Type this on the new keyboard, then Enter there:"); else text(x, y + 2, C_SUB, C_NODE, v.talks ? "Asking what it can do %s" : "One moment %s", dots);
        if (v.number || v.asked) { sprintf(b, "%06d", v.number); fill(rect(win.x + (w - 19) / 2, y + 4, 19, 3), ' ', C_BACK, C_TEXT); for (i = 0; i < 6; i++) put(win.x + (w - 19) / 2 + 4 + i * 2, y + 5, b[i], C_BACK, C_TEXT); }
        if (v.asked) { button(YESB, x, y + 8, "YES"); button(NOB, x + 9, y + 8, "NO"); } else button(STOPB, x, y + 8, "STOP"); if (sel >= nitem) sel = 0; return;
    }
    sel = what == SWITCH ? 0 : what == DEV ? 1 + num : what == NEAR ? 1 + np + num : what < 0 ? sel : 1 + np + nn;      /* the same one as before, though there may be more now */
    if (before != v.job) { if (before == BT_LOOKS && nn && what != SWITCH && what != DEV) sel = 1 + np + (what == NEAR ? num : 0); if (before == BT_PAIRS) sel = v.result == 1 ? np : 1 + np + nn; before = v.job; } if (sel > 1 + np + nn) sel = 1 + np + nn;
    y = win.y + 2; on = add(SWITCH, 0, rect(win.x + 1, y, w - 2, 1)); bg = on ? C_INPUT : C_NODE; fill(rect(win.x + 1, y, w - 2, 1), ' ', C_TEXT, bg);
    { char t[220]; if (v.job == BT_STARTS) snprintf(t, sizeof t, "Starting the chip, %d%%", v.percent); else if (v.job == BT_STOPS) strcpy(t, "One moment ..."); else snprintf(t, sizeof t, "%s", v.up ? strstr(v.chip, ", ") ? strstr(v.chip, ", ") + 2 : v.chip[0] ? v.chip : "Ready" : !v.on ? "Switched off" : v.why[0] ? strstr(v.why, "no Bluetooth") ? "no Bluetooth chip found: bluetooth report" : v.why : "Rests until something is paired"); cut(x, y, in - 9, on ? C_HI : !v.up && v.on && v.why[0] && !v.job ? C_GW : C_TEXT, bg, t); }
    text(win.x + w - 8, y, v.on ? C_BACK : C_SUB, v.on ? C_OK : C_LINE, v.on ? "  ON  " : "  OFF "); y += 2;
    text(x, y++, C_SUB, C_NODE, "PAIRED"); if (!np) text(x + 2, y++, C_LINE, C_NODE, "Nothing yet");
    for (i = 0; i < np; i++, y++) {
        r = bt_paired(i, &q, &k); on = add(DEV, i, rect(win.x + 1, y, w - 2, 1)); bg = on ? C_INPUT : C_NODE; fill(rect(win.x + 1, y, w - 2, 1), ' ', C_TEXT, bg); put(x, y, r == 2 ? 0x25CF : 0x25CB, r == 2 ? C_OK : C_LINE, bg); cut(x + 2, y, 26, on ? C_HI : C_TEXT, bg, q); text(x + 29, y, r == 2 ? C_OK : C_SUB, bg, "%s", r == 2 ? kind(k) : "not there");
        if (on) { gone_ = rect(win.x + w - 10, y, 8, 1); text(gone_.x, y, sure == i ? C_BACK : C_HI, sure == i ? C_BAD : C_LINE, sure == i ? " SURE?  " : " FORGET "); }
    }
    y++; text(x, y++, C_SUB, C_NODE, v.job == BT_LOOKS ? "NEARBY  looking around %s" : "NEARBY", dots); if (!nn) text(x + 2, y++, C_LINE, C_NODE, v.job == BT_LOOKS ? "Nothing yet" : "Look for what is in pairing mode");
    for (i = 0; i < nn; i++, y++) { r = bt_near(i, &q, &k); on = add(NEAR, i, rect(win.x + 1, y, w - 2, 1)); bg = on ? C_INPUT : C_NODE; fill(rect(win.x + 1, y, w - 2, 1), ' ', C_TEXT, bg); cut(x + 2, y, 26, on ? C_HI : C_TEXT, bg, q); text(x + 29, y, C_SUB, bg, "%s", r == 2 ? "paired already" : kind(k)); if (on) text(win.x + w - 10, y, C_HI, C_LINE, "  PAIR  "); }
    y++; if (v.job == BT_LOOKS) button(STOPB, x, y, "STOP"); else button(LOOKB, x, y, "LOOK FOR DEVICES");
    { const char *t = note[0] ? note : v.result ? v.said : "Hold its Bluetooth button until a light blinks", *e = t; int c = note[0] ? C_TEXT : v.result == 1 ? C_OK : v.result == 2 ? C_BAD : C_SUB; for (k = 0; k < in && *e; k++) utf8_next(&e); if (*e) { const char *z = e; while (z > t && *z != ' ') z--; if (z > t) e = z + 1; } text(x, y + 2, c, C_NODE, "%.*s", (int)(e - t), t); cut(x, y + 3, in, c, C_NODE, e); }
}
void bt_window_tick(void) { static int was = -1; int s = bt_state(); if ((tray_on == 6 && ticks_ms() - drawn > 200) || s != was) { was = s; drawn = ticks_ms(); redraw(); } }      /* the sign in the top bar too */
static void go(int i, int forget) {
    BtView v; int ok = 1, n; if (i < 0 || i >= nitem) return; n = item[i].n; bt_view(&v); note[0] = 0;
    switch (item[i].what) {
    case SWITCH: ok = bt_do(v.on ? BT_OFF : BT_ON, 0); break;
    case DEV: if (!forget) { const char *q; int k; strcpy(note, bt_paired(n, &q, &k) == 2 ? "It is connected. Del forgets it" : "It comes back when it is used: press a key, or move it"); break; } if (sure != n) { sure = n; return; } ok = bt_do(BT_FORGET, n); if (ok) strcpy(note, "Forgotten"); break;
    case NEAR: ok = bt_do(BT_PAIR, n); break;
    case LOOKB: ok = bt_do(BT_LOOK, 0); break; case STOPB: bt_do(BT_CANCEL, 0); break; case YESB: bt_do(BT_YES, 0); break; case NOB: bt_do(BT_NO, 0); break;
    } sure = -1; if (!ok) strcpy(note, "Something else is still going on: one moment");
}
int bt_window_key(Key k) {                                            /* 1: done with it */
    int i, was = sel; BtView v; if (k.logo || (k.ctrl && k.ch != 'c') || (k.key >= K_F1 && k.key <= K_F12)) return 0; bt_view(&v);
    if (k.key == K_CLICK || k.key == K_DCLICK) {
        if (!at_(win)) { if (v.job != BT_PAIRS && ticks_ms() - opened > 450) { if (v.job == BT_LOOKS) bt_do(BT_CANCEL, 0); tray_on = 0; } return 1; } if (k.key == K_DCLICK) return 1;      /* its first click has done it */
        if (at_(gone_)) { go(sel, 1); return 1; } for (i = 0; i < nitem && !at_(item[i].r); i++); if (i == nitem && sys.touch) for (i = 0; i < nitem; i++) { Rect r = item[i].r; r.y--; r.h = 3; if (at_(r)) break; }      /* a finger is less exact */
        if (i < nitem) { sel = i; note[0] = 0; if (was != i) sure = -1; if (item[i].what != DEV) go(i, 0); } return 1;
    }
    if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { if (v.job == BT_PAIRS) { bt_do(v.asked ? BT_NO : BT_CANCEL, 0); return 1; } if (v.job == BT_LOOKS) bt_do(BT_CANCEL, 0); tray_on = 0; return 1; }
    if (v.asked && (k.ch == 'y' || k.ch == 'n')) { bt_do(k.ch == 'y' ? BT_YES : BT_NO, 0); return 1; }
    if (k.key == K_UP || k.key == K_LEFT || k.key == K_WHEELUP || (k.ch == 9 && k.shift)) sel = sel > 0 ? sel - 1 : nitem - 1; else if (k.key == K_DOWN || k.key == K_RIGHT || k.key == K_WHEELDOWN || k.ch == 9) sel = nitem ? (sel + 1) % nitem : 0; else if (k.ch == '\n' || k.ch == ' ') { go(sel, 0); return 1; } else if (k.key == K_DEL || k.ch == 'd') { if (sel >= 0 && sel < nitem && item[sel].what == DEV) go(sel, 1); return 1; } else return 0;
    note[0] = 0; if (sel != was) sure = -1; return 1;
}
