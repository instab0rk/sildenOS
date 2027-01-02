/* Windows as tiles, and workspaces.
 *
 * A window is a terminal or a tab (shell.c). Each workspace has a list of them, and a screen shows one workspace: its windows fill the screen as tiles, in columns.
 * Nobody has to say where a window goes: a new one comes last and the others make room. One window has the keys. sys.tab is its tab, 0 for a terminal, DESK2 when the workspace is empty.
 *
 * The rest of sildenOS opens something by setting sys.tab, as it did when a tab filled the screen. tiles_sync(), before anything is drawn, sees that and goes to that window, or makes one.
 * Screens beside each other (screen.c): `mine` is what the screen with the keys shows, `rest` what the others do. tiles_swap() changes one of them over.
 * Each screen has nine workspaces of its own, a block of nine in sp: s / SPACES says which block, s % SPACES + 1 is the number that one reads. The windows of a screen that goes off come to the one that stays (gather), and go back when it is there again.
 *
 * A window can also float above the tiles (Start+V): it has a place and a size of its own (fl, r), and stands behind all tiles in the list, so that it is drawn after them.
 *
 * Widths and heights are weights, a hundred to a character when somebody has changed them (Start and the right button). They stay while the number of columns, or of windows in the column, does. */
#include "kernel.h"
enum { SPACES = 9, SIDES = 4, ALL = SPACES * (SIDES + 1), MOST = 12, EVEN = 1000 };
typedef struct { int term; char name[16]; u32 used; int fl; Rect r; int back; } Win;          /* back: the workspace of a screen that is off, from 1, where it goes back to. term: the number that a terminal keeps (term.c), 0: a tab. used: the higher, the later it had the keys */
static struct { Win w[MOST]; int n, at, full, c, m[MOST], cw[MOST], rh[MOST]; } sp[ALL];
static int mine, rest[SIDES], nrest, seen, seen2[SIDES], sig, sig2[SIDES], said, pend;            /* mine: the workspace that this screen shows, rest: the others. seen: the workspace that this screen showed last. pend: this terminal gets the keys as soon as the shell can change over */
int no_slide, slide_way; int slide_from(void); void slide_to(int dir); void snap_refresh(void); int is_program(void *owner); extern int tray_on; void firefox_rest(void); int program_close(void *owner), linux_tab(void), steam_tab(void);
int term_index(int id), term_id(int i), term_focus(int i), term_current(void); void term_tile(int i, Rect r, int front, int many); void term_wheel(int i, Key k); void tab_draw_one(void); void desk_empty(Rect v);
int tab_find(const char *n); int firefox_tab(void), linux_close(void); const char *linux_window(const char *tab, int most);
/* for screen.c, input.c and linux.c while a tile is drawn: nothing gets out of tile_clip. tile_back: it does not have the keys. tile_real: the tab that has them */
int tile_on, tile_back, tile_real; Rect tile_clip, tile_now;

static int same(const Win *a, const Win *b) { return a->term == b->term && (a->term || !strcmp(a->name, b->name)); }
static Win of_tab(int t) { Win w; memset(&w, 0, sizeof w); if (!t) w.term = term_id(term_current()); else if (t != DESK2) strcpy(w.name, sys.tabs[t].name); return w; }
static int find(const Win *w, int *s, int *i) { for (*s = 0; *s < ALL; ++*s) for (*i = 0; *i < sp[*s].n; ++*i) if (same(&sp[*s].w[*i], w)) return 1; return 0; }
static int other(int s) { int k; for (k = 0; k < nrest; k++) if (rest[k] == s) return k + 1; return 0; }      /* which of the other screens shows this workspace, from 1; 0: none */
static int owner(int s) { int k; for (k = 0; k < nrest; k++) if (rest[k] / SPACES == s / SPACES) return k + 1; return 0; }      /* which of the others it belongs to, whether it shows it or not */
static int first_of(int s) { return s / SPACES * SPACES; }
static int tiled(int s) { int i, n = 0; for (i = 0; i < sp[s].n; i++) n += !sp[s].w[i].fl; return n; }      /* the floating ones come after these */
static Rect area(void) { return rect(0, 1, sys.cols, sys.rows - 1); }
/* ---- where they lie ---- */
static int columns(int n) {
    i64 w = (i64)sys.cols * sys.fw, h = (i64)(sys.rows - 1) * sys.fh; int c = 1; if (h > w && n < 4) return 1;      /* a screen on its side: one above the other */
    while (c < n && (c * c < n || c * c * h * 2 < n * w)) c++; return c;
}
static void shape(int s) {
    int k, i, first = 0, other = 0, n = tiled(s), c; if (!n) return; c = columns(n); if (c != sp[s].c) { sp[s].c = c; for (k = 0; k < MOST; k++) sp[s].cw[k] = EVEN, sp[s].m[k] = 0; }
    for (k = 0; k < c; k++) { int m = n / c + (k >= c - n % c); if (m != sp[s].m[k]) other = 1; if (other) for (sp[s].m[k] = m, i = first; i < first + m; i++) sp[s].rh[i] = EVEN; first += m; }
}
static int share(const int *w, int from, int n, int i, int all) { i64 a = 0, b = 0; int k; for (k = 0; k < n; k++) { b += w[from + k]; if (k < i) a += w[from + k]; } return b ? (int)(a * all / b) : 0; }
static int column(int s, int i, int *first) { int k; *first = 0; for (k = 0; k < sp[s].c - 1 && i >= *first + sp[s].m[k]; k++) *first += sp[s].m[k]; return k; }
/* full: 1 it has the room of all the windows, 2 a game in Steam (linux.c) has the entire screen, without a frame and without the bars */
static char game_[16];      /* the window of a game, as tiles_play() was told */
static int bare(int s) { const Win *w = &sp[s].w[sp[s].at]; return sp[s].full == 2 && sp[s].n && !w->term && (!strcmp(w->name, "STEAM") || (game_[0] && !strcmp(w->name, game_))); }
static Rect place(int s, int i) {
    Rect a = area(); int f, k, x, y, m; if (bare(s)) return rect(-1, -1, sys.cols + 2, sys.rows + 2); if (sp[s].full) return a; if (sp[s].w[i].fl) { Rect r = sp[s].w[i].r; if (r.w > a.w) r.w = a.w; if (r.h > a.h) r.h = a.h; if (r.x > a.w - r.w) r.x = a.w - r.w; if (r.x < 0) r.x = 0; if (r.y > a.y + a.h - r.h) r.y = a.y + a.h - r.h; if (r.y < a.y) r.y = a.y; return r; } k = column(s, i, &f); m = sp[s].m[k]; i -= f;
    x = share(sp[s].cw, 0, sp[s].c, k, a.w); y = share(sp[s].rh, f, m, i, a.h); return rect(a.x + x, a.y + y, share(sp[s].cw, 0, sp[s].c, k + 1, a.w) - x, share(sp[s].rh, f, m, i + 1, a.h) - y);
}
static Rect nw[MOST], nw2[SIDES][MOST]; static int nnw, nnw2[SIDES];                /* the tiles that are no terminals: the wallpaper is darker there (glyph_wall in screen.c) */
int tiles_wall(int x, int y) { int i; for (i = nnw - 1; i >= 0; i--) if (x >= nw[i].x && y >= nw[i].y && x < nw[i].x + nw[i].w && y < nw[i].y + nw[i].h) return 2 | (x == nw[i].x) << 2 | (x == nw[i].x + nw[i].w - 1) << 3 | (y == nw[i].y) << 4 | (y == nw[i].y + nw[i].h - 1) << 5; return 1; }
/* inside of the frame. A program with a part of its own at the right gets it when there is room */
static Rect inner(const Win *w, Rect r) { int t = w->term ? -1 : tab_find(w->name), side = t >= 0 && r.w >= 120 ? sys.tabs[t].panel : 0; return rect(r.x + 1, r.y + 1, r.w - 2 - side, r.h - 2); }
static int fits(int s, int n) { int c = columns(n), m = (n + c - 1) / c; return n <= MOST && sys.cols / c >= 30 && (sys.rows - 1) / m >= 6; }
static int at_cell(int x, int y) { int i, k, n = sp[mine].n, top = n && sp[mine].w[sp[mine].at].fl; for (k = -top; k < n; k++) { Rect r; i = k < 0 ? sp[mine].at : n - 1 - k; r = place(mine, i); if (sp[mine].full && i != sp[mine].at) continue; if (x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h) return i; } return -1; }
/* ---- who has the keys ---- */
static u32 uses;
static void apply(void) {
    Win *w; pend = 0; if (sp[mine].at >= sp[mine].n) sp[mine].at = sp[mine].n ? sp[mine].n - 1 : 0; if (!sp[mine].n) { sys.tab = DESK2; sys.view = area(); return; }
    w = &sp[mine].w[sp[mine].at]; w->used = ++uses; sys.view = inner(w, place(mine, sp[mine].at)); if (!w->term) { sys.tab = tab_find(w->name); if (sys.tab < 0) sys.tab = DESK2; return; }
    sys.tab = 0; if (term_current() != term_index(w->term) && !term_focus(term_index(w->term))) pend = w->term;
}
/* the shell waits for a command and can change to another terminal: this one, -1 stay */
int tiles_pending(void) { int i = pend ? term_index(pend) : -1; pend = 0; return i; }
static void drop(int s, int i) { for (sp[s].n--; i < sp[s].n; i++) sp[s].w[i] = sp[s].w[i + 1]; }
/* when it had the keys, they go back to the one that had them before */
static void lose(int s, int i) { int k, was = sp[s].at == i; drop(s, i); if (sp[s].at > i) sp[s].at--; if (was) for (sp[s].at = k = 0; k < sp[s].n; k++) if (sp[s].w[k].used > sp[s].w[sp[s].at].used) sp[s].at = k; if (sp[s].n < 2) sp[s].full = 0; shape(s); }
static void add(int s, const Win *w, int front) { int i, p = w->fl ? sp[s].n : tiled(s); if (sp[s].n == MOST) return; for (i = sp[s].n++; i > p; i--) sp[s].w[i] = sp[s].w[i - 1]; sp[s].w[p] = *w; if (front) sp[s].at = p, sp[s].full = 0; else if (sp[s].n > 1 && sp[s].at >= p) sp[s].at++; shape(s); }
/* room on the screen that workspace b belongs to */
static int free_space(int n, int b) { int s, k; for (k = 1; k < 2 * SPACES; k++) { s = first_of(b) + k % SPACES; if (s == mine || other(s)) continue; if (k < SPACES ? sp[s].n < 4 && (n || !sp[s].n) && fits(s, sp[s].n + 1) : fits(s, sp[s].n + 1)) return s; } return -1; }
/* goes to a window, wherever it is; one that is nowhere yet comes to this workspace, or to an empty one when there is no room */
static void show(const Win *w) {
    int s, i; if (find(w, &s, &i)) { sp[s].at = i; if (side_on && owner(s) && s / SPACES != mine / SPACES) rest[owner(s) - 1] = s, side_focus(owner(s) - 1); else mine = s; apply(); return; }
    s = mine; if (!fits(mine, sp[mine].n + 1)) { s = free_space(0, mine); if (s < 0) { set_status(C_GW, "There is no room for one more window"); apply(); return; } set_status(C_TEXT, "No more room there, so it is on workspace %d", s % SPACES + 1); }
    mine = s; add(mine, w, 1); apply();
}
/* before anything is drawn: what is gone, what is new, and what somebody asked for */
void tiles_sync(void) {
    int s, i, lost = 0, t; Win w;
    for (s = 0; s < ALL; s++) for (i = sp[s].n - 1; i >= 0; i--) if (sp[s].w[i].term ? term_index(sp[s].w[i].term) < 0 : tab_find(sp[s].w[i].name) < 0) { if (s == mine && i == sp[s].at) lost = 1; lose(s, i); }
    for (t = 0; t < term_count(); t++) { memset(&w, 0, sizeof w); w.term = term_id(t); if (!find(&w, &s, &i)) add(mine, &w, 0); }
    for (t = 1; t < sys.ntabs; t++) if (t != sys.tab && sys.tabs[t].owner && is_program(sys.tabs[t].owner)) { w = of_tab(t); if (!find(&w, &s, &i)) { s = free_space(1, mine); add(s < 0 ? mine : s, &w, 0); } }      /* opened while nobody looked, at the start for example */
    if (sys.tab == DESK2 || (lost && !sys.tab)) { if (sp[mine].n || sys.tab != DESK2) apply(); }
    else if (!(pend && !sys.tab)) { w = of_tab(sys.tab); if (!sp[mine].n || !same(&w, &sp[mine].w[sp[mine].at])) show(&w); }
}
/* the workspace has changed since the last picture: from which side the new one comes in, 0 not at all */
int tiles_slide(void) { int way = 0; if (seen != mine) { if (!no_slide && slide_from()) way = slide_way ? slide_way : mine > seen ? 1 : -1; seen = mine; } slide_way = 0; return way; }
/* what is where, in one line: *the window with the keys column,row widthxheight */
static void line_of(int s, char *b, int z) { int i, n = snprintf(b, z, "%d:", s % SPACES + 1); for (i = 0; i < sp[s].n && n < z - 60; i++) { Win *w = &sp[s].w[i]; Rect r = place(s, i); n += snprintf(b + n, z - n, " %s", i == sp[s].at ? "*" : ""); if (w->term) n += snprintf(b + n, z - n, "terminal-%d", term_index(w->term) + 1); else n += snprintf(b + n, z - n, "%s", w->name); n += snprintf(b + n, z - n, " %d,%d %dx%d", r.x, r.y, r.w, r.h); } }
int tiles_command(int c, char **v) { if (c > 2 && !strcmp(v[1], "go")) return !tiles_go_to(atoi(v[2]));
    char b[900]; int s; for (s = 0; s < ALL; s++) if (sp[s].n || s == mine) { shape(s); line_of(s, b, sizeof b); printf("%s%s\n", b, s == mine ? T_SUB "  shown" T_TEXT : side_on && other(s) ? T_SUB "  on another screen" T_TEXT : s / SPACES != mine / SPACES ? T_SUB "  on another screen, out of sight" T_TEXT : ""); }
    printf(T_SUB "A window: its name, column and row, width and height; * has the keys. The keys for them: keys" T_TEXT "\n"); return 0;
}
/* ---- drawing ---- */
static void one(int i, int front, int many, Rect own) {
    Win *w = &sp[mine].w[i]; Rect r = place(mine, i); tile_now = tile_clip = bare(mine) ? rect(0, 0, sys.cols, sys.rows) : r; tile_back = !front; tile_on = 1; if (w->fl && many) fill(r, ' ', C_TEXT, C_BACK);      /* the tiles are under it */
    if (w->term) term_tile(term_index(w->term), r, front, many);
    else {
        int t = tab_find(w->name); nw[nnw++] = r; if (t < 0) { tile_on = 0; return; } sys.tab = t; sys.view = many ? inner(w, r) : own;
        if (many) box(rect(sys.view.x - 1, r.y, sys.view.w + 2, r.h), front ? C_TEXT : C_LINE, C_BACK, linux_window(w->name, r.w - 6)); tab_draw_one();
    }
    tile_on = tile_back = 0;
}
void tiles_draw(void) {
    int i, k, n = sp[mine].n, at = sp[mine].at, g = mine + 1, tab = sys.tab, many = (n > 1 || (n && sp[mine].w[0].fl)) && !sp[mine].full, j, m = tiled(mine); Rect own = sys.view, r; nnw = 0; shape(mine); tile_real = tab;
    if (n && !many && !sp[mine].w[at].term && (own.x < 1 || own.y < 2)) own = inner(&sp[mine].w[at], area()); if (bare(mine)) own = rect(0, 0, sys.cols, sys.rows);
    for (i = 0; i < n; i++) if (!sp[mine].full || i == at) { const char *s = sp[mine].w[i].name; r = place(mine, i); g = g * 31 + r.x; g = g * 31 + r.y; g = g * 31 + r.w; g = g * 31 + r.h + sp[mine].w[i].term; while (*s) g = g * 31 + *s++; }
    if (g * 31 + at != said && !tiles_grabbed() && !in_other) { char b[900]; said = g * 31 + at; line_of(mine, b, sizeof b); klog("windows: %s\n", b); }
    if (g != sig) { sig = g; invalidate(); if (many || !n) fill(area(), ' ', C_TEXT, C_BACK); }
    if (!n) { desk_empty(area()); return; }
    for (k = 0; k < n; k++) { int a = k < m ? 0 : m, b = k < m ? m : n; j = at >= a && at < b; i = !j ? k : k == b - 1 ? at : k < at ? k : k + 1; if (sp[mine].full && i != at) continue; one(i, i == at && !in_other, many, own); }      /* first the tiles, then those that float; among each the one with the keys comes last */
    sys.tab = tab; if (many || !sp[mine].w[at].name[0]) sys.view = inner(&sp[mine].w[at], place(mine, at)); else sys.view = own;
}
int tiles_count(void) { return sp[mine].full ? 1 : sp[mine].n == 1 && sp[mine].w[0].fl ? 2 : sp[mine].n; }
Rect tiles_area(void) { return area(); }
/* is this tab to be seen, on one of the screens? here: only on the one with the keys */
int tile_shown(int t, int here) { Win w; int s, i; if (t < 0 || t >= sys.ntabs) return 0; if (!t) return 1; w = of_tab(t); return find(&w, &s, &i) && (s == mine || (!here && side_on && other(s))) && (!sp[s].full || sp[s].at == i); }
int tile_has(const char *name) { Win w; int s, i; memset(&w, 0, sizeof w); snprintf(w.name, 16, "%s", name); return find(&w, &s, &i); }      /* a window on one of the workspaces */
/* number n of all windows, for Alt+Tab. Where: in thousandths of its screen. how: 0 on a workspace that is not shown, 1 behind a window that has all the room, 2 to be seen, 3 in front on its screen, 4 it has the keys */
int side_number(int k);
int tiles_window(int n, int *id, char *name, int cap, int *screen, int *space, int *how, Rect *r, u32 *used) {
    int s, i, o, on; const char *t; Rect p; for (s = 0; s < ALL; s++) { if (s / SPACES != mine / SPACES && !owner(s)) continue; if (n >= sp[s].n) { n -= sp[s].n; continue; } i = n; break; } if (s == ALL) return 0;
    o = s / SPACES == mine / SPACES ? 0 : owner(s); on = s == mine || other(s); *id = s * MOST + i; *screen = side_number(o - 1); *space = s % SPACES + 1; *used = sp[s].w[i].used; *how = !on ? 0 : i == sp[s].at ? s == mine ? 4 : 3 : sp[s].full ? 1 : 2;
    if (sp[s].w[i].term) snprintf(name, cap, "Terminal %d", term_index(sp[s].w[i].term) + 1); else { t = linux_window(sp[s].w[i].name, 60); snprintf(name, cap, "%s", t && *t ? t : sp[s].w[i].name); }
    { int bare_ = bare(s); p = place(s, i); if (bare_) *r = rect(0, 0, 1000, 1000); else *r = rect(p.x * 1000 / sys.cols, (p.y - 1) * 1000 / (sys.rows - 1), p.w * 1000 / sys.cols, p.h * 1000 / (sys.rows - 1)); } return 1;
}
int tiles_go_to(int id) { int s = id / MOST, i = id % MOST; Win w; if (id < 0 || s >= ALL || i >= sp[s].n) return 0; w = sp[s].w[i]; show(&w); invalidate(); klog("windows: Alt+Tab to %s\n", w.term ? "a terminal" : w.name); return 1; }
int tile_front(void) { return tile_on ? tile_real : sys.tab; }
int tile_term(void) { return sp[mine].n && sp[mine].w[sp[mine].at].term && !pend; }      /* a terminal has the keys, and it is the one that writes */
/* number s, from 0, of this screen's own. 0: nothing is there, 1: there are windows, 2: the screen shows it */
int tiles_state(int s) { return s < 0 || s >= SPACES ? -1 : (s += first_of(mine)) == mine ? 2 : sp[s].n > 0; }
/* ---- what the keys do ---- */
static const char *title(const Win *w) { return w->term ? "The terminal" : w->name; }
void tiles_go(int s) {
    if (s < 0 || s >= SPACES) return; mine = first_of(mine) + s; apply(); snap_refresh();
    klog("workspace: %d %s\n", mine % SPACES + 1, sys.tab == DESK2 ? "empty" : sys.tabs[sys.tab].name); set_status(C_TEXT, "Workspace %d", mine % SPACES + 1);
}
/* the next one of this screen, or the one before: all up to the first empty one after those in use */
void tiles_step(int d) { int s, last = 0, b = first_of(mine), at = mine - b; for (s = 0; s < SPACES; s++) if (sp[b + s].n || s == at) last = s; if (last < SPACES - 1 && sp[b + last].n) last++; slide_way = d; tiles_go((at + d + last + 1) % (last + 1)); }
void tiles_send(int s) {
    Win w; int no = s + 1; if (s < 0 || s >= SPACES) return; s += first_of(mine); if (!sp[mine].n) { set_status(C_GW, "There is no window here"); return; } if (s == mine) { set_status(C_TEXT, "It is on workspace %d already", no); return; } if (!fits(s, sp[s].n + 1)) { set_status(C_GW, "There is no room on workspace %d", no); return; }
    w = sp[mine].w[sp[mine].at]; lose(mine, sp[mine].at); w.back = 0; add(s, &w, 1); apply(); klog("workspace: %s to %d\n", title(&w), no); set_status(C_TEXT, "%s is on workspace %d now: Start+%d", title(&w), no, no);
}
/* the neighbour in a direction: the one whose edge is beside ours, at the height of our top or beside it */
static int beside(int key) {
    Rect a = place(mine, sp[mine].at), r; int i, best = -1, far = 1 << 30, side = key == K_LEFT || key == K_RIGHT; if (sp[mine].full) return -1;
    for (i = 0; i < sp[mine].n; i++) {
        int d, off; if (i == sp[mine].at) continue; r = place(mine, i);
        d = key == K_LEFT ? a.x - r.x - r.w : key == K_RIGHT ? r.x - a.x - a.w : key == K_UP ? a.y - r.y - r.h : r.y - a.y - a.h; if (d < 0) continue;
        off = side ? r.y > a.y ? r.y - a.y : a.y >= r.y + r.h ? a.y - r.y : 0 : r.x != a.x ? 10000 : 0; if (off >= 10000) continue;
        if (d * 1000 + off < far) far = d * 1000 + off, best = i;
    }
    return best;
}
static void change(int i, int j) { Win w = sp[mine].w[i]; sp[mine].w[i] = sp[mine].w[j]; sp[mine].w[j] = w; }
/* Start+Shift+arrow at the edge: the window goes over to the screen that stands there, and comes in at the edge that it crossed, so that the next arrow takes it further */
int side_toward(int way, int at); void pointer_center(void);
static void over_edge(int key) {
    int way = key == K_RIGHT ? 0 : key == K_LEFT ? 1 : key == K_UP ? 2 : 3, side = way < 2, from = mine, i = sp[mine].at, k, W = sys.cols * sys.fw, H = sys.rows * sys.fh, fw = sys.fw, fh = sys.fh, at; Win w = sp[mine].w[i]; Rect r = place(mine, i), a;
    at = side ? (r.y * 2 + r.h) * fh / 2 : (r.x * 2 + r.w) * fw / 2; if ((k = side_toward(way, at)) < 0) return; side_focus(k); if (mine == from) return;
    if (sp[mine].n == MOST || (!w.fl && !fits(mine, tiled(mine) + 1))) { side_focus(k); set_status(C_GW, "There is no room for one more window on the other screen"); return; }
    lose(from, i); w.back = 0; if (w.fl) { a = area(); r.w = r.w * fw / sys.fw; r.h = r.h * fh / sys.fh; if (r.w > a.w) r.w = a.w; if (r.h > a.h) r.h = a.h; if (side) r.x = way ? a.w - r.w : 0, r.y = (int)((i64)at * sys.rows / H) - r.h / 2; else r.y = way == 2 ? a.y + a.h - r.h : a.y, r.x = (int)((i64)at * sys.cols / W) - r.w / 2; w.r = r; }
    add(mine, &w, 1); i = sp[mine].at; if (w.fl) sp[mine].w[i].r = place(mine, i); else if (way == 0 || way == 3) { for (w = sp[mine].w[i]; i > 0; i--) sp[mine].w[i] = sp[mine].w[i - 1]; sp[mine].w[0] = w; sp[mine].at = 0; }
    apply(); invalidate(); pointer_center(); snap_refresh();
}
/* Start+arrow at the edge: the keys go over to the screen that stands there, to the window next to where they came in. 0: there is none */
static int look_over(int key) {
    int way = key == K_RIGHT ? 0 : key == K_LEFT ? 1 : key == K_UP ? 2 : 3, side = way < 2, from = mine, i, k, at, len, best = -1, near_ = 1 << 30; Rect r = sp[mine].n && !sp[mine].full ? place(mine, sp[mine].at) : area();
    len = side ? sys.rows * sys.fh : sys.cols * sys.fw; at = side ? (r.y * 2 + r.h) * sys.fh / 2 : (r.x * 2 + r.w) * sys.fw / 2; if ((k = side_toward(way, at)) < 0) return 0; side_focus(k); if (mine == from) return 0;
    if (!sp[mine].full) { Rect a = area(); int m = (int)((i64)at * (side ? sys.rows : sys.cols) / (len > 0 ? len : 1)); for (i = 0; i < sp[mine].n; i++) { int gap, lo, hi, d; r = place(mine, i); gap = way == 0 ? r.x - a.x : way == 1 ? a.x + a.w - r.x - r.w : way == 2 ? a.y + a.h - r.y - r.h : r.y - a.y; lo = side ? r.y : r.x; hi = lo + (side ? r.h : r.w); d = m < lo ? lo - m : m >= hi ? m - hi + 1 : 0; if (gap * 4 + d < near_) near_ = gap * 4 + d, best = i; } if (best >= 0) sp[mine].at = best; }
    apply(); invalidate(); pointer_center(); snap_refresh(); return 1;
}
static u64 game_at; void tiles_look(void);
void tiles_arrow(int key, int carry) {
    if (!carry && bare(mine) && game_[0] && ticks_ms() - game_at < 2000) return;      /* it was meant for what was there before the game came, and would put the game behind another window */
    int j, n = sp[mine].n; Win *w; if (!n) { if (!carry) look_over(key); return; } w = &sp[mine].w[sp[mine].at];
    /* a window alone on the screen: up and down lead to the screen there, if there is one, and the others are gone through to the left and right, over the edge after the last one */
    if (!carry && (sp[mine].full ? key == K_UP || key == K_DOWN || sp[mine].at == (key == K_LEFT ? 0 : n - 1) : beside(key) < 0) && look_over(key)) return;
    if (carry && w->fl && !sp[mine].full) { Rect o = w->r = place(mine, sp[mine].at); w->r.x += key == K_LEFT ? -6 : key == K_RIGHT ? 6 : 0; w->r.y += key == K_UP ? -3 : key == K_DOWN ? 3 : 0; w->r = place(mine, sp[mine].at); if (w->r.x == o.x && w->r.y == o.y) over_edge(key); else apply(); return; }
    if (carry && !sp[mine].full && beside(key) < 0) { over_edge(key); return; }
    if (sp[mine].full) j = (sp[mine].at + (key == K_LEFT || key == K_UP ? n - 1 : 1)) % n, carry = 0; else if ((j = beside(key)) < 0 && w->fl && tiled(mine)) j = 0; if (j < 0 || (carry && sp[mine].w[j].fl)) return; if (carry) change(sp[mine].at, j); sp[mine].at = j; apply(); snap_refresh(); tiles_look(); }
static u64 game_at;      /* when a game came and took the screen */
int tiles_bare(void) { return bare(mine); }
/* a game begins or ends */
int gpu_on(void); extern int steam_game; static int before_;
void tiles_game(int on) { Win w; int s, i; memset(&w, 0, sizeof w); strcpy(w.name, "STEAM"); if (!find(&w, &s, &i)) return; if (on) { if (sp[s].full != 2) before_ = sp[s].full; sp[s].full = 2; show(&w); } else if (sp[s].full == 2) { sp[s].full = sp[s].n > 1 ? before_ : 0; apply(); } }
void tiles_play(const char *name, int on) {
    Win w; int s, i; if (!on) { if (strcmp(name, game_)) return; game_[0] = 0; for (s = 0; s < ALL; s++) if (sp[s].full == 2) sp[s].full = 0; apply(); invalidate(); return; }
    memset(&w, 0, sizeof w); snprintf(w.name, 16, "%s", name); snprintf(game_, 16, "%s", name); if (!find(&w, &s, &i)) return; game_at = ticks_ms(); sp[s].at = i; sp[s].full = 2; show(&w); invalidate(); }
int tiles_big(void) { return sp[mine].full == 2; }                  /* a game has the entire screen, not one window among others */
void tiles_full(void) { if (game_[0] && sp[mine].n && !sp[mine].w[sp[mine].at].term && !strcmp(sp[mine].w[sp[mine].at].name, game_)) { sp[mine].full = sp[mine].full == 2 ? 0 : 2; apply(); invalidate(); set_status(C_TEXT, "Start+F: the game has the whole screen again"); return; } if (steam_game && steam_tab() && !gpu_on()) { if (sp[mine].full == 2) sp[mine].full = 0; else sp[mine].full = 2; apply(); set_status(C_TEXT, "Start+F: the game has the whole screen again"); return; } if (sp[mine].n < 2) return; sp[mine].full = !sp[mine].full; apply(); set_status(C_TEXT, sp[mine].full ? "This window has the whole screen. Start+F: all of them again" : "All windows"); }
/* in the middle, about half as large as the screen, k: a little beside the ones before */
static Rect middle(int k) { Rect a = area(), r; r.h = a.h * 5 / 8; r.w = r.h * sys.fh * 16 / 9 / sys.fw; if (r.w > a.w * 3 / 4) r.w = a.w * 3 / 4; if (r.w < 30) r.w = 30; if (r.h < 8) r.h = 8; r.x = (a.w - r.w) / 2 + k * 4; r.y = a.y + (a.h - r.h) / 2 + k * 2; return r; }
/* Start+V: the window floats above the others, in the middle and about half as large as the screen, or goes back among them */
void tiles_float(void) {
    Win w; int i = sp[mine].at; if (!sp[mine].n) { set_status(C_GW, "There is no window here"); return; } w = sp[mine].w[i]; if (!w.fl && sp[mine].full == 2) return; sp[mine].full = 0;
    if (w.fl && !fits(mine, tiled(mine) + 1)) { set_status(C_GW, "There is no room among the others"); return; } w.fl = !w.fl;
    if (w.fl) w.r = middle((sp[mine].n - tiled(mine)) % 5);
    drop(mine, i); add(mine, &w, 1); apply(); invalidate(); set_status(C_TEXT, w.fl ? "It floats: Start and the left button move it, the right one changes its size. Start+V puts it back" : "It is among the others again");
}
/* Start+Enter: one more terminal, whatever has the keys; on another workspace when there is no room */
void tiles_enter(void) {
    Win w; if (!fits(mine, sp[mine].n + 1) && free_space(0, mine) < 0) { set_status(C_GW, "There is no room for one more terminal"); return; } if (term_new()) w = of_tab(0), show(&w);
}
/* Ctrl+Shift+Esc: a program's window in the middle, above all others; once more puts it away. A game that had the entire screen has it again then */
int run_command(const char *line); void capture(char **t, size_t *n); void free(void *p); static int over_;
void tiles_over(const char *name, const char *cmd) {
    Win w, *q; int s, i; char *t = 0; size_t n; memset(&w, 0, sizeof w); snprintf(w.name, 16, "%s", name);
    if (find(&w, &s, &i) && s == mine && i == sp[s].at && sp[s].w[i].fl && !sp[s].full) { tiles_close(); q = &sp[mine].w[sp[mine].at]; if (over_ == mine + 1 && sp[mine].n && !q->term && game_[0] && !strcmp(q->name, game_)) sp[mine].full = 2, apply(); over_ = 0; invalidate(); return; }
    over_ = sp[mine].full == 2 ? mine + 1 : 0; if (tab_find(name) < 0) { capture(0, 0); run_command(cmd); capture(&t, &n); free(t); if (tab_find(name) < 0) { set_status(C_GW, "%s did not start", name); return; } }
    if (find(&w, &s, &i)) w = sp[s].w[i], lose(s, i); if (sp[mine].n == MOST) { set_status(C_GW, "There is no room for one more window"); tiles_sync(); return; }
    w.fl = 1; w.r = middle(0); add(mine, &w, 1); apply(); invalidate();
}
void tiles_home(void) { Win w = of_tab(0); show(&w); }
void tiles_close(void) {
    Win w; int t, s, i, game_quit(void); if (steam_tab() && game_quit()) return; if (!sp[mine].n) { set_status(C_SUB, "This workspace is empty"); return; } w = sp[mine].w[sp[mine].at];
    if (w.term) { if (pend) { set_status(C_GW, "Another terminal is still at work"); return; } if (!term_close()) return; }
    else { t = tab_find(w.name); if (linux_tab()) { if (linux_close()) return; firefox_rest(); } else if (t > 0 && sys.tabs[t].owner && is_program(sys.tabs[t].owner)) program_close(sys.tabs[t].owner); }
    if (find(&w, &s, &i)) lose(s, i); apply();
}
/* a program has put its own window away: out of sight, its tab stays */
void tiles_away(const char *name) { Win w; int s, i; memset(&w, 0, sizeof w); snprintf(w.name, sizeof w.name, "%s", name); if (find(&w, &s, &i)) lose(s, i), apply(); }
/* a program has opened one more window: it comes beside the one that it has, and gets the keys when that had them */
void tiles_put(const char *name, const char *beside, int front) {
    Win w, b; int s, i; memset(&w, 0, sizeof w); memset(&b, 0, sizeof b); snprintf(w.name, 16, "%s", name); snprintf(b.name, 16, "%s", beside); if (find(&w, &s, &i)) return; if (!find(&b, &s, &i)) s = mine, front = 0; if (s != mine) front = 0;
    if (!fits(s, sp[s].n + 1)) { front = 0; s = free_space(1, s); if (s < 0) return; if (s / SPACES == mine / SPACES) set_status(C_TEXT, "One more window is on workspace %d: Start+%d", s % SPACES + 1, s % SPACES + 1); } if (sp[s].full) front = 0; add(s, &w, front); if (front) apply();
}
/* the window of this tab now belongs to that one, whose own has gone */
void tiles_take(const char *from, const char *to) { Win a, b; int s, i; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); snprintf(a.name, 16, "%s", from); snprintf(b.name, 16, "%s", to); if (find(&b, &s, &i)) lose(s, i); if (find(&a, &s, &i)) strcpy(sp[s].w[i].name, b.name); apply(); }
/* a click, a finger: that window gets the keys */
/* for the log: why a game is not to be seen any more */
static void behind_(void) { static int told; int is = sp[mine].full == 2 && sp[mine].n && game_[0] && strcmp(sp[mine].w[sp[mine].at].name, game_); extern int last_global; if (is && !told) klog("windows: the game is behind another window now; the last key was %x\n", last_global), set_status(C_TEXT, "The game goes on behind this window: Alt+Tab shows all of them"); told = is; }
void tiles_look(void) { behind_(); }
int tiles_touch(int x, int y) { int i = at_cell(x, y); if (i < 0 || i == sp[mine].at) return 0; sp[mine].at = i; apply(); snap_refresh(); return 1; }
/* mouse follow on: the pointer went from one cell to another (x0 -1: it came from another screen). Only coming into a window counts, not moving within it: so Start+arrows, and a window that opens, keep the keys although the pointer lies elsewhere */
int tiles_follow(int x0, int y0, int x, int y) { int i; if (sp[mine].full || (i = at_cell(x, y)) < 0 || i == sp[mine].at || (x0 >= 0 && at_cell(x0, y0) == i)) return 0; return tiles_touch(x, y); }
/* the wheel turns what is under the pointer, whoever has the keys */
int tiles_wheel(Key k) {
    int i = at_cell(sys.mx, sys.my), t, tab = sys.tab; Rect v = sys.view; Win *w; if (i < 0 || i == sp[mine].at) return 0; w = &sp[mine].w[i]; if (w->term) { term_wheel(term_index(w->term), k); return 1; }
    if ((t = tab_find(w->name)) < 0) return 0; sys.tab = t; sys.view = inner(w, place(mine, i)); tab_key(&sys.tabs[t], k); if (sys.tab == t) sys.tab = tab; sys.view = v; return 1;
}
/* ---- Start and a mouse button: the left one takes a window along, the right one moves the edge that is nearest ---- */
static struct { int on, s, col, row, x, y, ca, cb, ra, rb, over; Win w; } g_;
int tiles_grabbed(void) { return g_.on; }
static void grab(int what, int x, int y, int px, int py) {
    int i = at_cell(x, y), f, k, n, j, wide[MOST]; Rect r; g_.on = 0; if (i < 0) return; if (i != sp[mine].at) sp[mine].at = i, apply(); g_.on = what; g_.s = mine; g_.w = sp[mine].w[i]; g_.x = px; g_.y = py; g_.over = i; g_.col = g_.row = -1; if (sp[mine].w[i].fl && !sp[mine].full) { g_.on = what == 1 ? 3 : 4; g_.w.r = place(mine, i); return; } if (what == 1) { set_status(C_TEXT, "It lands in the bright frame. Over another window they change places"); return; }
    if (sp[mine].full || tiled(mine) < 2) { g_.on = 0; return; } r = place(mine, i); k = column(mine, i, &f); n = sp[mine].c;
    for (j = 0; j < n; j++) wide[j] = (share(sp[mine].cw, 0, n, j + 1, sys.cols) - share(sp[mine].cw, 0, n, j, sys.cols)) * 100; for (j = 0; j < n; j++) sp[mine].cw[j] = wide[j];
    if (n > 1) g_.col = (x >= r.x + r.w / 2 && k < n - 1) || !k ? k : k - 1; n = sp[mine].m[k];
    for (j = 0; j < n; j++) wide[j] = (share(sp[mine].rh, f, n, j + 1, sys.rows - 1) - share(sp[mine].rh, f, n, j, sys.rows - 1)) * 100; for (j = 0; j < n; j++) sp[mine].rh[f + j] = wide[j];
    if (n > 1) g_.row = (y >= r.y + r.h / 2 && i - f < n - 1) || i == f ? i : i - 1;
    if (g_.col >= 0) g_.ca = sp[mine].cw[g_.col], g_.cb = sp[mine].cw[g_.col + 1]; if (g_.row >= 0) g_.ra = sp[mine].rh[g_.row], g_.rb = sp[mine].rh[g_.row + 1];
}
static void edge(int *a, int *b, int a0, int b0, int d, int least) { if (a0 + b0 < 2 * least) return; if (a0 + d < least) d = least - a0; if (b0 - d < least) d = b0 - least; *a = a0 + d; *b = b0 - d; }
/* what: 1 the left button went down, 2 the right one, 3 the pointer moved, 4 let go. In characters, and in pixels */
void tiles_mouse(int what, int x, int y, int px, int py) {
    int s, i, j; if (what < 3) { grab(what, x, y, px, py); return; } if (!g_.on) return;
    if (g_.on > 2) {      /* one that floats: it is moved, or its right and lower edges are */
        int dx = (px - g_.x) / sys.fw, dy = (py - g_.y) / sys.fh, on = g_.on; if (what == 4) g_.on = 0; if (!find(&g_.w, &s, &i) || s != mine || !sp[s].w[i].fl) return; sp[s].w[i].r = g_.w.r;
        if (on == 3) sp[s].w[i].r.x += dx, sp[s].w[i].r.y += dy; else { Rect *r = &sp[s].w[i].r; r->w += dx; r->h += dy; if (r->x + r->w > sys.cols) r->w = sys.cols - r->x; if (r->y + r->h > sys.rows) r->h = sys.rows - r->y; if (r->w < 30) r->w = 30; if (r->h < 8) r->h = 8; }
        sp[s].w[i].r = place(s, i); apply(); return;
    }
    if (g_.on == 2) {
        if (mine == g_.s) { if (g_.col >= 0) edge(&sp[mine].cw[g_.col], &sp[mine].cw[g_.col + 1], g_.ca, g_.cb, (px - g_.x) * 100 / sys.fw, 3000); if (g_.row >= 0) edge(&sp[mine].rh[g_.row], &sp[mine].rh[g_.row + 1], g_.ra, g_.rb, (py - g_.y) * 100 / sys.fh, 600); }
        if (what == 4) g_.on = 0; apply(); return;
    }
    g_.over = at_cell(x, y); if (g_.over >= 0 && sp[mine].w[g_.over].fl) g_.over = -1; if (what == 3) return; g_.on = 0; if (!find(&g_.w, &s, &i)) return; j = g_.over;
    if (s == mine) { if (j >= 0 && j != i) change(i, j), sp[mine].at = j; apply(); return; }
    if (!fits(mine, sp[mine].n + 1)) { set_status(C_GW, "There is no room for one more window"); return; } lose(s, i); add(mine, &g_.w, 1); apply();      /* it was taken over to the other screen */
}
/* Start and the left button take a window up: it gets smaller, floats above the others and hangs on the pointer (screen.c draws it: float_to). Where it would land is a bright empty frame (a), from the beginning. Over another window that one
 * is seen to go, with what is in it, to where the first one came from (b). When it is let go it grows into its place. In 256ths of a character; every 5 ms a seventh of the way that is left: fast at first, then slower */
int float_take(Rect r), pointer_pixel(int *x, int *y); void float_to(int on, int x, int y, int w, int h);
static struct { int on, sw, sh, gx, gy, x, y, w, h, tx, ty, tw, th; u64 t, took; } fly;      /* on: 1 held, 2 on its way to its place (from x, y, w, h to tx ...), in pixels */
enum { LIFT = 170, DROP = 190 }; static int ease(u64 t, int all) { int q = t >= (u64)all ? 0 : 1024 - (int)(t * 1024 / all); return 1024 - (int)((i64)q * q / 1024 * q / 1024); }
static void fly_end(void) { if (fly.on) fly.on = 0, float_to(0, 0, 0, 0, 0), invalidate(); }
/* how large it is at the pointer: six sevenths, but at most three quarters of a screen wide */
static void fly_size(int *w, int *h) { int k = 880, e = ease(ticks_ms() - fly.t, LIFT); if ((i64)fly.sw * k / 1024 > sys.xres * 3 / 4) k = (int)((i64)sys.xres * 768 / fly.sw); if ((i64)fly.sh * k / 1024 > sys.yres * 7 / 8) k = (int)((i64)sys.yres * 896 / fly.sh); k = 1024 + (k - 1024) * e / 1024; *w = (int)((i64)fly.sw * k / 1024); *h = (int)((i64)fly.sh * k / 1024); }
static void fly_tick(int held) {
    int s, i, w, h; u64 t = ticks_ms(); Rect r; static int there; if (fly.on && there != mine) invalidate(); there = mine;      /* taken over to another screen: nothing of it stays on the first one */
    if (held) {
        if (find(&g_.w, &s, &i) && s == mine && (!fly.on || t - fly.took > 250)) { r = place(mine, i); if (float_take(r)) { if (fly.on != 1) { fly.on = 1; fly.t = t; fly.gx = (g_.x - r.x * sys.fw) * 1024 / (r.w * sys.fw); fly.gy = (g_.y - r.y * sys.fh) * 1024 / (r.h * sys.fh); } fly.sw = r.w * sys.fw; fly.sh = r.h * sys.fh; fly.took = t; } }
        if (fly.on == 1) fly_size(&w, &h), float_to(2, fly.gx, fly.gy, w, h); return; }
    if (fly.on == 1) { int px = g_.x, py = g_.y; if (!find(&g_.w, &s, &i) || s != mine || (sp[mine].full && sp[mine].at != i)) { fly_end(); return; } r = place(mine, i); fly_size(&fly.w, &fly.h); pointer_pixel(&px, &py); fly.x = px - (int)((i64)fly.gx * fly.w / 1024); fly.y = py - (int)((i64)fly.gy * fly.h / 1024); fly.tx = r.x * sys.fw; fly.ty = r.y * sys.fh; fly.tw = r.w * sys.fw; fly.th = r.h * sys.fh; fly.on = 2; fly.t = t; }
    if (fly.on == 2) { int e = ease(t - fly.t, DROP); if (e >= 1024) { fly_end(); return; }
#define AT(a, b) (fly.a + (fly.b - fly.a) * e / 1024)
        float_to(1, AT(x, tx), AT(y, ty), AT(w, tw), AT(h, th)); }
#undef AT
}
static struct { int on, s, j, far; int a[4], b[4], ta[4], tb[4]; u64 t; char nb[40]; Win wa, wb; } mk;
static void mk_at(int *o, Rect r) { o[0] = r.x << 8; o[1] = r.y << 8; o[2] = (r.x + r.w) << 8; o[3] = (r.y + r.h) << 8; }
static int mk_go(int *c, const int *t, int n) { int i, far = 0; for (; n > 0; n--) for (i = 0; i < 4; i++) c[i] += (t[i] - c[i]) / 7; for (i = 0; i < 4; i++) { int d = t[i] - c[i]; if (d < 0) d = -d; far |= d > 160; } return far; }
static void mk_name(char *o, int n, const Win *w) { if (w->term) snprintf(o, n, "TERMINAL %d", term_index(w->term) + 1); else snprintf(o, n, "%s", w->name); }
/* Both are seen with what is in them, as it is at this moment: everything has just been drawn in its ordinary place, so it is taken from there. Letters are not made smaller: what does not fit is cut off */
void cells_take(Rect r, u32 *o), cells_give(Rect r, const u32 *o, int w, int h), canvas_move(const Rect *a, const int *dx, const int *dy, int n);
static Rect mk_rect(const int *c) { int x = (c[0] + 128) >> 8, y = (c[1] + 128) >> 8; return rect(x, y, ((c[2] + 128) >> 8) - x, ((c[3] + 128) >> 8) - y); }
static void mk_draw(const int *c, const char *name, int front, const Rect *in, const u32 *px) {
    Rect r = mk_rect(c); if (r.w < 4 || r.h < 3) return; fill(r, ' ', C_TEXT, C_BACK); if (px) cells_give(rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2), px, in->w, in->h); box(r, front ? C_HI : C_LINE, C_BACK, name);
}
static void mk_show(void) {
    static u32 *buf; static int cap; Rect in, home; int s, i, n, dx = 0, dy = 0, ok; if (find(&mk.wa, &s, &i) && s == mine) fill(place(mine, i), ' ', C_TEXT, C_BACK);
    ok = mk.j >= 0 && find(&mk.wb, &s, &i) && s == mine; if (ok) { home = place(mine, i); in = rect(home.x + 1, home.y + 1, home.w - 2, home.h - 2); dx = mk_rect(mk.b).x - home.x; dy = mk_rect(mk.b).y - home.y; n = in.w * in.h; if (n > cap) { free(buf); cap = (buf = malloc(n * 4)) ? n : 0; } if (buf) cells_take(in, buf), canvas_move(&in, &dx, &dy, 1); fill(home, ' ', C_TEXT, C_BACK); }
    mk_draw(mk.a, 0, 1, 0, 0); if (ok) { mk_draw(mk.b, mk.nb, 0, &in, buf); if (buf) canvas_move(0, 0, 0, 0); }
}
void tiles_mark(void) {
    int s, i, j, n, held = g_.on == 1; u64 t = ticks_ms(); Rect r; fly_tick(held);
    if (held && g_.s != mine) { mk.on = 0; if (g_.over < 0 || g_.over >= sp[mine].n) return; r = place(mine, g_.over); box(r, C_HI, C_BACK, "comes beside this one"); return; }      /* from another screen */
    if (mk.on && mk.s != mine) mk.on = 0;
    if (held) {
        if (!find(&g_.w, &s, &i) || s != mine || sp[mine].full) { mk.on = 0; return; } j = g_.over; if (j < 0 || j >= sp[mine].n) j = i;
        if (!mk.on) { mk.on = 1; mk.s = mine; mk.j = -1; mk.t = t; mk_at(mk.a, place(mine, i)); mk_at(mk.b, place(mine, i)); mk.wa = g_.w; }
        if (j != i && j != mk.j) mk.j = j, mk_at(mk.b, place(mine, j)), mk_name(mk.nb, sizeof mk.nb, &sp[mine].w[j]), mk.wb = sp[mine].w[j];
        if (mk.j >= sp[mine].n) { mk.on = 0; return; } mk_at(mk.ta, place(mine, j)); mk_at(mk.tb, place(mine, j != i || mk.j < 0 ? i : mk.j));
    } else if (!mk.on) return; else j = i = 0;
    n = (int)((t - mk.t) / 5); if (n > 60) n = 60; mk.t += n == 60 ? t - mk.t : n * 5; s = mk_go(mk.a, mk.ta, n); mk.far = mk_go(mk.b, mk.tb, n) | s;
    if (!mk.far) { if (!held && fly.on != 2) { mk.on = 0; invalidate(); return; }      /* pixels lay elsewhere until now */ memcpy(mk.a, mk.ta, sizeof mk.a); memcpy(mk.b, mk.tb, sizeof mk.b); } mk_show();
}
int tiles_moving(void) { return (mk.on && mk.far) || fly.on == 2 || (fly.on == 1 && ticks_ms() - fly.t < LIFT + 20) || (g_.on == 1 && !fly.on); }
/* while it is only held, what is in the windows still goes on */
void tiles_tick(void) { static u64 at; u64 t = ticks_ms(); if (!tiles_moving() ? fly.on != 1 || t - at < 100 : t - at < 8) return; at = t; redraw(); }
/* ---- several screens. k: which of the others ---- */
int side_tab(int k) { Win *w; int t; if (k >= nrest || !sp[rest[k]].n) return DESK2; w = &sp[rest[k]].w[sp[rest[k]].at]; if (w->term) return 0; t = tab_find(w->name); return t < 0 ? DESK2 : t; }
void tiles_swap(int k) { int t = mine, i; Rect r; mine = rest[k]; rest[k] = t; t = seen; seen = seen2[k]; seen2[k] = t; t = sig; sig = sig2[k]; sig2[k] = t; for (i = 0; i < MOST; i++) r = nw[i], nw[i] = nw2[k][i], nw2[k][i] = r; t = nnw; nnw = nnw2[k]; nnw2[k] = t; }
void tiles_apply(void) { apply(); }
/* the windows of screens that are not there come to this one: what was in sight into an empty workspace in sight, the others to the same number when nothing is there, or to an empty one. Each remembers where it was */
static void fold(int s) { int b = first_of(mine), t = mine, k; Win w; while (sp[s].n) { if (sp[t].n && !sp[b + s % SPACES].n) t = b + s % SPACES; for (k = 0; sp[t].n && k < SPACES; k++) if (!sp[b + k].n) t = b + k; if (sp[t].n && !fits(t, sp[t].n + sp[s].n)) for (k = 0; k < SPACES; k++) if (sp[b + k].n < sp[t].n) t = b + k; if (sp[t].n == MOST) return; for (k = 0; sp[s].n && sp[t].n < MOST; k++) { w = sp[s].w[0]; if (!w.back) w.back = s + 1; drop(s, 0); add(t, &w, 0); } } sp[s].at = sp[s].full = 0; }
static void gather(void) { int s, k; for (k = 0; k < nrest; k++) if (rest[k] / SPACES == mine / SPACES) return; for (s = 0; s < ALL; s++) if (sp[s].n && s / SPACES != mine / SPACES && !owner(s)) fold(s); }
/* one more screen: with the windows that it had when it was there last, otherwise empty */
void tiles_more(void) {
    int s, i, b, r = -1; Win w; if (nrest == SIDES) return; for (b = 0; b == mine / SPACES || owner(b * SPACES); b++);
    for (s = 0; s < ALL; s++) for (i = 0; i < sp[s].n; i++) { int to = sp[s].w[i].back - 1; if (to < 0 || to / SPACES != b || sp[to].n == MOST) continue; w = sp[s].w[i]; w.back = 0; lose(s, i--); add(to, &w, 0); }
    for (i = b * SPACES, s = i; s < i + SPACES && r < 0; s++) if (sp[s].n) r = s; if (r < 0) r = i; rest[nrest] = seen2[nrest] = r; sig2[nrest] = nnw2[nrest] = 0; nrest++; apply();
}
/* one screen again: with what had the keys. Not with an empty workspace, though, while there are windows */
void tiles_one(int keep) { int s, k, r[SIDES], n = nrest, b; for (k = 0; k < n; k++) r[k] = rest[k]; int f = 0, i, had = keep >= 0 && keep < ALL && keep != mine && sp[keep].n; Win w; if (had) { w = sp[keep].w[sp[keep].at]; f = sp[keep].full; } nrest = 0; for (k = 0; k < n; k++) if (sp[r[k]].n) fold(r[k]); gather(); if (had && find(&w, &s, &i)) { mine = s; sp[s].at = i; if (f == 2 || (f && sp[s].n > 1)) sp[s].full = f; } b = first_of(mine); for (s = 0; s < SPACES && !sp[mine].n; s++) if (sp[b + s].n) mine = b + s; seen = mine; sig = 0; apply(); }
int tiles_now(void) { return mine; }
void tiles_exchange(int k) { int t = mine; mine = rest[k]; rest[k] = t; seen = mine; seen2[k] = rest[k]; apply(); }
/* ---- sleep ---- */
void tiles_save(void) {
    static char b[4000]; int s, i, n = snprintf(b, sizeof b, "%d", mine); for (s = 0; s < ALL; s++) for (i = 0; i < sp[s].n && n < 3600; i++) { Win *w = &sp[s].w[i]; n += snprintf(b + n, sizeof b - n, ";%d%c", s, i == sp[s].at ? '*' : ' '); if (w->term) n += snprintf(b + n, sizeof b - n, "#%d", term_index(w->term)); else n += snprintf(b + n, sizeof b - n, "%s", w->name); if (i == sp[s].n - 1) { int k; n += snprintf(b + n, sizeof b - n, ";%d!", s); for (k = 0; k < sp[s].c; k++) n += snprintf(b + n, sizeof b - n, "%d ", sp[s].cw[k]); for (k = 0; k < sp[s].n; k++) n += snprintf(b + n, sizeof b - n, "%d ", sp[s].rh[k]); } }      /* !: how wide and high */
    session_set("windows", b);
}
void tiles_restore(void) {
    const char *t = session_get("windows"), *e; int s, i, k, to; Win w; if (!t) return; to = atoi(t); memset(sp, 0, sizeof sp);
    while ((t = strchr(t, ';'))) { t++; if (*t < '0' || *t > '9') break; s = atoi(t); while (t[1] >= '0' && t[1] <= '9') t++; if (s >= ALL || !t[1]) break;
        if (t[1] == '!') { int c = sp[s].c, all = c + sp[s].n; const char *q = t + 2; shape(s); for (i = 0; i < all && *q >= '0' && *q <= '9'; i++) { k = atoi(q); if (k > 0) *(i < c ? &sp[s].cw[i] : &sp[s].rh[i - c]) = k; while (*q >= '0' && *q <= '9') q++; if (*q == ' ') q++; } continue; }
        memset(&w, 0, sizeof w); e = strchr(t, ';'); i = e ? (int)(e - t) - 2 : (int)strlen(t + 2); if (t[2] == '#') { i = atoi(t + 3); if (i >= term_count()) continue; w.term = term_id(i); } else { if (i < 1 || i > 15) continue; memcpy(w.name, t + 2, i); if (tab_find(w.name) < 1) continue; } add(s, &w, 0); if (t[1] == '*') sp[s].at = sp[s].n - 1; }
    if (to >= 0 && to < ALL && !owner(to)) mine = to; gather(); for (k = -1; k < nrest; k++) { int *m = k < 0 ? &mine : &rest[k], b = first_of(*m); for (s = 0; s < SPACES && !sp[*m].n; s++) if (sp[b + s].n) *m = b + s; } seen = mine; apply();
}
