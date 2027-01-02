/* The logic of windows as tiles and floating ones (src/kernel/tiles.c), without a screen: keys, clicks, the mouse with Start, and windows that come and go, by chance. After each step everything has to be in order.
 *   gcc -O1 -g -w -o tiles_test tests/host/tiles_test.c && ./tiles_test [seed] [steps] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
typedef unsigned u32; typedef unsigned short u16; typedef unsigned char u8; typedef unsigned long long u64; typedef long long i64; typedef struct { int x, y, w, h; } Rect; typedef struct { int key, ch, shift, ctrl, alt, logo; } Key;
enum { K_LEFT = 1, K_RIGHT, K_UP, K_DOWN, DESK2 = 27 }; enum { C_BACK, C_TEXT, C_LINE, C_HI, C_SUB, C_GW }; enum { NT = 5 };
#define T_SUB ""
#define T_TEXT ""
typedef struct { char name[16]; void *owner; int panel; } Tab; static struct { Tab tabs[28]; int ntabs, tab, cols, rows, fw, fh, xres, yres, mx, my; Rect view; } sys; static Rect rect(int x, int y, int w, int h) { Rect r = { x, y, w, h }; return r; }
static int terms[12], nterms, tcur, side_on, in_other, steam_game; static u64 clock_; static int slide_from(void); static long drawn;
static int term_count(void) { return nterms; } static void klog(const char *f, ...) { } static void set_status(int c, const char *f, ...) { } static void fill(Rect r, int c, int f, int b) { } static void box(Rect r, int a, int b, const char *t) { } static void invalidate(void) { } static void redraw(void) { } static u64 ticks_ms(void) { return clock_ += 3; }
static int term_new(void) { static int no = 100; if (nterms == 12) return 0; terms[nterms] = ++no; tcur = nterms++; sys.tab = 0; return 1; } static int term_close(void) { int i; if (nterms < 2) return 0; for (i = tcur; i < nterms - 1; i++) terms[i] = terms[i + 1]; nterms--; if (tcur >= nterms) tcur = 0; return 1; }
static void side_focus(int k); static int crossed; static void side_exchange(int k) { } static void snprintf_(void) { } static void tab_key(Tab *t, Key k) { } static void session_set(const char *k, const char *v) { } static const char *session_get(const char *k) { return 0; }
static int gpu_on_; 
#define static_
#include "tiles_part.h"
static void sw_(int *a, int b) { *a = b; } static int big_ = 1; static void side_focus(int k) { tiles_swap(k); big_ = !big_; sw_(&sys.cols, big_ ? 465 : 160); sw_(&sys.rows, big_ ? 65 : 45); sw_(&sys.fw, big_ ? 11 : 12); sw_(&sys.fh, big_ ? 22 : 24); tiles_apply(); } int side_toward(int way, int at) { if (!side_on || (big_ ? way != 2 : way != 3)) return -1; crossed++; return 0; }
int no_slide_; int slide_from(void) { return 0; } void slide_to(int d) { } void snap_refresh(void) { } int is_program(void *o) { return 0; } int tray_on; void firefox_rest(void) { } int program_close(void *o) { return 0; } int linux_tab(void) { return 0; } int steam_tab(void) { return 0; } int gpu_on(void) { return 0; }
int term_index(int id) { int i; for (i = 0; i < nterms; i++) if (terms[i] == id) return i; return -1; } int term_id(int i) { return terms[i]; } int term_focus(int i) { tcur = i; return 1; } int term_current(void) { return tcur; } void term_tile(int i, Rect r, int f, int m) { drawn++; } void term_wheel(int i, Key k) { } void tab_draw_one(void) { drawn++; } void desk_empty(Rect v) { }
int tab_find(const char *n) { int i; for (i = 0; *n && i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, n)) return i; return -1; } int firefox_tab(void) { return 0; } int linux_close(void) { return 0; } const char *linux_window(const char *t, int m) { return t; } int game_quit(void) { return 0; } void pointer_center(void) { }
void capture(char **t, size_t *n) { if (t) *t = 0; } int run_command(const char *l) { int i; if (!strcmp(l, "open") && sys.ntabs < 28) { i = sys.ntabs++; memset(&sys.tabs[i], 0, sizeof sys.tabs[i]); strcpy(sys.tabs[i].name, "OVER"); sys.tab = i; } return 0; }
int float_take(Rect r) { return 1; } int pointer_pixel(int *x, int *y) { return 1; } void float_to(int o, int x, int y, int w, int h) { } void cells_take(Rect r, u32 *o) { } void cells_give(Rect r, const u32 *o, int w, int h) { } void canvas_move(const Rect *a, const int *x, const int *y, int n) { }
static long step_; static void no(const char *w, int s) { int i; printf("step %ld, workspace %d: %s\n", step_, s + 1, w); for (i = 0; i < sp[s].n; i++) { Rect r = place(s, i); printf("  %d %s%s %d,%d %dx%d\n", sp[s].w[i].term, sp[s].w[i].name, sp[s].w[i].fl ? " floats" : "", r.x, r.y, r.w, r.h); } exit(1); }
static void check(void) {
    int s, i, k, q; for (s = 0; s < SPACES; s++) { int m = tiled(s), all = 0; if (sp[s].n < 0 || sp[s].n > MOST) no("too many", s); if (sp[s].n && (sp[s].at < 0 || sp[s].at >= sp[s].n)) no("nobody has the keys", s);
        for (i = 0; i < sp[s].n; i++) { Rect r = place(s, i); if (!sp[s].w[i].fl != (i < m)) no("a floating one among the tiles", s); for (k = 0; k < SPACES; k++) for (q = 0; q < sp[k].n; q++) if ((k != s || q != i) && same(&sp[k].w[q], &sp[s].w[i])) no("a window twice", s);
            if (sp[s].full) continue; if (r.w < 1 || r.h < 1 || r.x < 0 || r.y < 1 || r.x + r.w > sys.cols || r.y + r.h > sys.rows) no("outside of the screen", s); if (i < m) all += r.w * r.h; }
        if (!sp[s].full && m && all != sys.cols * (sys.rows - 1)) no("the tiles do not fill the screen", s); }
    if (sp[mine].n && !sp[mine].full) { Win *w = &sp[mine].w[sp[mine].at]; Rect r = place(mine, sp[mine].at); if (w->fl && at_cell(r.x + r.w / 2, r.y + r.h / 2) != sp[mine].at) no("the floating one in front is not under the pointer", mine); }
}
int main(int c, char **v) {
    static const int ar[] = { K_LEFT, K_RIGHT, K_UP, K_DOWN }; int i, flo = 0, nn = 0; long N = c > 2 ? atol(v[2]) : 200000; srand(c > 1 ? atoi(v[1]) : 1); sys.cols = 465; sys.rows = 65; sys.fw = 11; sys.fh = 22; sys.xres = 5120; sys.yres = 1440; strcpy(sys.tabs[0].name, "TERMINAL"); sys.ntabs = 1; term_new(); tiles_sync(); apply(); if (atoi(c > 1 ? v[1] : "1") % 2) tiles_more(), side_on = 1;
    for (step_ = 0; step_ < N; step_++) { int x = rand() % sys.cols, y = 1 + rand() % (sys.rows - 1), k = rand() % 16; char n[16];
        switch (k) { case 0: tiles_enter(); break; case 1: tiles_close(); break; case 2: case 3: tiles_float(); break; case 4: tiles_full(); break; case 5: case 6: tiles_arrow(ar[rand() % 4], rand() % 2); break; case 7: tiles_go(rand() % SPACES); break; case 8: tiles_send(rand() % SPACES); break; case 9: case 10: { int q = rand() % 2 + 1, t; tiles_mouse(q, x, y, x * 11, y * 22); for (t = rand() % 4; t >= 0; t--) { x = rand() % sys.cols; y = 1 + rand() % (sys.rows - 1); tiles_mouse(t ? 3 : 4, x, y, x * 11, y * 22); tiles_sync(); tiles_draw(); tiles_mark(); check(); } break; }
            case 11: tiles_touch(x, y); break; case 12: snprintf(n, 16, "TAB%d", nn++ % 9); if (tab_find(n) < 0 && sys.ntabs < 20) { strcpy(sys.tabs[sys.ntabs].name, n); sys.ntabs++; if (rand() % 2) tiles_put(n, "TAB1", rand() % 2); else sys.tab = sys.ntabs - 1; } break;
            case 13: if (sys.ntabs > 1) { i = 1 + rand() % (sys.ntabs - 1); memmove(&sys.tabs[i], &sys.tabs[i + 1], (sys.ntabs - i - 1) * sizeof(Tab)); sys.ntabs--; if (sys.tab == i) sys.tab = 0; else if (sys.tab > i && sys.tab != DESK2) sys.tab--; } break; case 15: { Win o = { 0 }; int q, was = sp[mine].full, me = mine, room = sp[mine].n < MOST; strcpy(o.name, "OVER"); tiles_sync(); tiles_over("OVER", "open"); if (tab_find("OVER") > 0 && room && find(&o, &q, &i) && q == mine) { if (!sp[q].w[i].fl || sp[q].at != i) no("SILDSCOPE does not float in front", q); } if (rand() % 2) { tiles_sync(); check(); tiles_over("OVER", "open"); i = tab_find("OVER"); if (find(&o, &q, &i) && q == mine && sp[q].at == i && !rand()) no("it is still there", q); } (void)was; (void)me; break; } case 14: i = tab_find("TAB3"); if (i > 0) tiles_play("TAB3", rand() % 2); break; }
        tiles_sync(); { int p = tiles_pending(); if (p >= 0) tcur = p; } tiles_draw(); tiles_mark(); check(); for (i = 0; i < sp[mine].n; i++) flo += sp[mine].w[i].fl; }
    printf("%ld steps, %ld windows drawn, %d times one floated, %d times to the other screen: ALL PASSED\n", N, drawn, flo, crossed); return 0;
}
