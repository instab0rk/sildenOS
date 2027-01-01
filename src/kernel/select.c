/* Highlighting text with the mouse, the touchpad or a finger, and the clipboard.
 *
 * The terminal and the editor know their own text and highlight it themselves (term_select() and ed_key()), so there a
 * selection may be longer than the screen. Everywhere else it is what is on the screen: from the cell where the button
 * went down to where it is now, inside the pane it began in (up to the lines around it). It goes away when the tab
 * scrolls or a key is pressed.
 *
 *   Ctrl+C    copies when something is highlighted (otherwise it stops a program, as always)
 *   Ctrl+V    pastes into the command line, the editor, or the tab, which gets the key "paste"
 *   right click, or a finger that rests on the screen: a small menu with COPY and PASTE
 */
#include "kernel.h"
static char *clip; static int on, x0, y0, x1, y1, px0, px1, py0, py1;       /* x0,y0: where it began; px, py: the pane */
static int pop, pop_x, pop_y, pop_copy, pop_paste;

const char *clipboard(void) { return clip ? clip : ""; }
u32 clip_count;                                                                  /* changes, for whoever wants to notice (linux.c) */
/* the clipboard holds one thing: text, or a picture as a PNG file */
static u8 *pic_; static int pic_n;
void set_clipboard(const char *t) { char *n = strdup(t); free(clip); clip = n; free(pic_); pic_ = 0; pic_n = 0; clip_count++; }
const u8 *clip_image(int *n) { *n = pic_n; return pic_; }
int is_png(const u8 *d, int n) { return d && n > 24 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8); }
void set_clip_image(u8 *png, int n) { if (!is_png(png, n)) { free(png); return; } free(clip); clip = 0; free(pic_); pic_ = png; pic_n = n; clip_count++; }          /* takes it: from malloc */

/* ---- what is on the screen ---- */
static int side(int c) { return c == 0x2502 || c == 0x250c || c == 0x2510 || c == 0x2514 || c == 0x2518 || c == 0x251c || c == 0x2524 || c == 0x2551; }
static int lid(int c) { return c == 0x2500 || c == 0x2550 || c == 0x250c || c == 0x2510 || c == 0x2514 || c == 0x2518; }
static int blank(int c) { return c == 0 || c == ' ' || c == 0xA0; }
static void pane(int x, int y) {
    for (px0 = x; px0 > 0 && !side(cell_at(px0 - 1, y)); px0--); for (px1 = x; px1 < sys.cols - 1 && !side(cell_at(px1 + 1, y)); px1++);
    for (py0 = y; py0 > 0 && !lid(cell_at(x, py0 - 1)); py0--); for (py1 = y; py1 < sys.rows - 1 && !lid(cell_at(x, py1 + 1)); py1++);
}
static void order(int *ax, int *ay, int *bx, int *by) { int f = y0 < y1 || (y0 == y1 && x0 <= x1); *ax = f ? x0 : x1; *ay = f ? y0 : y1; *bx = f ? x1 : x0; *by = f ? y1 : y0; }
int select_row(int y, int *a, int *b) {
    int ax, ay, bx, by; if (!on) return 0;
    order(&ax, &ay, &bx, &by); if (y < ay || y > by) return 0;
    *a = y == ay ? ax : px0; *b = y == by ? bx : px1; return 1;
}
void select_clear(void) { on = 0; term_unselect(); page_unselect(); }
static char *grid_text(void) {
    int ax, ay, bx, by, y, x, a, b, ind = 999; char *t, *o;
    order(&ax, &ay, &bx, &by);
    for (y = ay + 1; y <= by; y++) { select_row(y, &a, &b); for (x = a; x <= b && blank(cell_at(x, y)); x++); if (x <= b && x - a < ind) ind = x - a; }    /* the pane's margin */
    if (ind == 999) ind = 0;
    o = t = malloc((by - ay + 1) * (sys.cols * 3 + 1) + 1);
    for (y = ay; y <= by; y++) {
        select_row(y, &a, &b); if (y > ay) a += ind; else while (y == ay && by > ay && a <= b && blank(cell_at(a, y))) a++;
        while (b >= a && blank(cell_at(b, y))) b--;
        for (x = a; x <= b; x++) { int c = cell_at(x, y); if (!c) c = ' '; if (c < 0x80) *o++ = c; else if (c < 0x800) *o++ = 0xC0 | c >> 6, *o++ = 0x80 | (c & 63); else *o++ = 0xE0 | c >> 12, *o++ = 0x80 | (c >> 6 & 63), *o++ = 0x80 | (c & 63); }
        if (y < by) *o++ = '\n';
    }
    *o = 0; return t;
}
static int word(int x, int y) {
    pane(x, y); if (blank(cell_at(x, y)) || lid(cell_at(x, y)) || side(cell_at(x, y))) return 0;
    for (x0 = x; x0 > px0 && !blank(cell_at(x0 - 1, y)); x0--); for (x1 = x; x1 < px1 && !blank(cell_at(x1 + 1, y)); x1++);
    y0 = y1 = y; return on = 1;
}

/* ---- the menu ---- */
int tab_find(const char *n);
static int in(Rect r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }
static int editor(void) { return !strcmp(sys.tabs[sys.tab].name, "EDITOR"); }
static char *selected(void) { char *t; return on ? grid_text() : canvas_shown() && sys.tab == tab_find("WEB") ? page_selected() : (t = sys.tab == 0 ? term_selected() : editor() ? ed_selected() : 0) ? t : 0; }
static void open_menu(void) {
    char *t = selected(); pop_copy = t && *t; free(t); pop_paste = *clipboard() || pic_;
    if (!pop_copy && !pop_paste) return;
    pop = 1; pop_x = sys.mx; pop_y = sys.my;
}
static Rect pop_r; void popup_close(void) { pop = tray_on = 0; }
int popup_at(int x, int y) { return pop && in(pop_r, x, y); }
void popup_draw(void) {                                                     /* at the end of redraw() */
    int w = (pop_copy ? 8 : 0) + (pop_paste ? 9 : 0), x, y; if (!pop) return;
    x = pop_x - w / 2; if (x > sys.cols - w - 1) x = sys.cols - w - 1; if (x < 1) x = 1;
    y = pop_y - 4; if (y < 1) y = pop_y + 2; if (y > sys.rows - 4) y = sys.rows - 4;
    pop_r = rect(x - 1, y, w + 1, 3); fill(pop_r, ' ', C_BACK, C_GW);                         /* three rows high: easy to hit with a finger */
    if (pop_copy) { text(x, y + 1, C_BACK, C_GW, "  COPY  "); hotspot(rect(x - 1, y, 9, 3), K_COPY); x += 8; }
    if (pop_paste) { if (pop_copy) { put(x - 1, y, 0x2502, C_BACK, C_GW); put(x - 1, y + 1, 0x2502, C_BACK, C_GW); put(x - 1, y + 2, 0x2502, C_BACK, C_GW); } text(x, y + 1, C_BACK, C_GW, "  PASTE  "); hotspot(rect(x, y, 9, 3), K_PASTE); }
}

/* ---- keys: called before the tab sees them. 1 = done with it ---- */
static int chars(const char *t) { int n = 0; for (; *t; t++) if ((*t & 0xC0) != 0x80) n++; return n; }
static void copy(void) {
    char *t = selected(); int n;
    if (t && *t) { set_clipboard(t); n = chars(t); set_status(C_OK, "Copied %d character%s. Ctrl+V pastes.", n, n == 1 ? "" : "s"); }
    free(t); select_clear();
}
int select_key(Key k) {
    int c = k.ctrl && !k.alt ? k.ch : 0, was = pop, mine; static int target;    /* 1 terminal, 2 editor, 3 the screen */
    if (!target && (k.key == K_DRAG || k.key == K_DROP) && !strcmp(sys.tabs[sys.tab].name, "SYSTEM") && system_key(k)) return 1;      /* the screens in SETTINGS are moved about */
    if (k.key == K_COPY) { pop = 0; copy(); return 1; }
    if (k.key == K_PASTE || c == 'v') {
        Key p; pop = 0; memset(&p, 0, sizeof p); p.key = K_PASTE; on = 0;
        if (sys.tab == 0 && (!clip || !*clip) && !pic_) { set_status(C_SUB, "Nothing to paste: highlight something and press Ctrl+C first"); return 1; }
        if (sys.tab == 0) term_paste(); else tab_key(&sys.tabs[sys.tab], p);
        return 1;
    }
    if ((k.key == K_RCLICK || k.key == K_HOLD) && !on && !strcmp(sys.tabs[sys.tab].name, "FILES") && in(sys.view, sys.mx, sys.my)) { if (k.key == K_HOLD) target = 5; return 0; }      /* it has a menu of its own */
    if (k.key == K_RCLICK) { open_menu(); return 1; }
    if (was && (k.key == K_CLICK || k.key == K_DCLICK)) { pop = 0; select_clear(); return 1; }     /* beside the menu: only closes it */
    pop = 0;
    if (c == 'c') {
        char *t = selected(); mine = t && *t; free(t);
        if (mine) { copy(); return 1; }
        return 0;
    }
    if (k.key == K_DRAG || k.key == K_HOLD) {
        int x = k.key == K_DRAG ? sys.sx : sys.mx, y = k.key == K_DRAG ? sys.sy : sys.my;
        if (k.key == K_HOLD || !target) {                                     /* it begins */
            on = 0; target = canvas_over(x, y) ? 4 : sys.tab == 0 && in(sys.view, x, y) ? 1 : editor() && ed_text_at(x, y) ? 2 : 3;
            if (target != 1) term_unselect();
            if (target == 3 && k.key == K_DRAG) { pane(x, y); x0 = x; y0 = y; on = 1; }
            if (target == 3 && k.key == K_HOLD) word(x, y);
        }
        if (target == 5) ; else if (target == 4) page_select(k); else if (target == 1) term_select(k); else if (target == 2) tab_key(&sys.tabs[sys.tab], k);
        else if (k.key == K_DRAG && on) { x1 = sys.mx < px0 ? px0 : sys.mx > px1 ? px1 : sys.mx; y1 = sys.my < py0 ? py0 : sys.my > py1 ? py1 : sys.my; }
        return 1;
    }
    if (k.key == K_DROP) {
        if (target && target < 5) { char *t; if (sys.touch) open_menu(); t = selected(); if (t && *t && !sys.touch) set_status(C_TEXT, "%d characters highlighted: Ctrl+C copies", chars(t)); free(t); }
        target = 0; return 1;
    }
    if (k.key == K_DCLICK && sys.tab == 0 && in(sys.view, sys.mx, sys.my)) { on = 0; term_select(k); return 1; }
    { int canvas_over(int x, int y); if (k.key == K_DCLICK && !canvas_at(sys.mx, sys.my) && canvas_over(sys.mx, sys.my)) return 0; } if (k.key == K_DCLICK && canvas_at(sys.mx, sys.my)) { on = 0; page_select(k); return 1; }
    if (k.key == K_CLICK) { select_clear(); target = 0; return 0; }
    if (k.key == K_ESC && on) { on = 0; return 1; }
    if (k.key || k.ch) { on = 0; if (k.key != K_WHEELUP && k.key != K_WHEELDOWN && k.key != K_ZOOMIN && k.key != K_ZOOMOUT) term_unselect(); if (k.key == K_ESC) page_unselect(); }
    return 0;
}
