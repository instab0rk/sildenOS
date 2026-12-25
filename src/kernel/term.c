/* Terminal: scrollback buffer, coloured output, line editor with history and completion. */
#include "kernel.h"
#define LINES 4000
#define MAXC 400
typedef struct { u16 ch; u8 fg, pad; } TC;
static TC *buf; static u16 *len; static u8 cont[LINES];               /* cont: this row goes on where the one above was full */
static int cux, cuy;
static int cy, cx, top_off, fg = C_TEXT;                       /* cy counts up forever; line = cy % LINES */
static int cur_on, cap_on; static char *cap_buf; static size_t cap_n, cap_max;
static u64 last; static int in_seq;
static int s_on, s_y0, s_x0, s_y1, s_x1, s_w; static int map_y[200], map_o[200], map_n;      /* map: which line, and from where, is on each row of the screen */
u32 term_out;
int utf8_next(const char **s); void tab_key(Tab *t, Key k);
static void u8put(char **o, int c);
#define L(y) (buf + ((y) % LINES) * MAXC)
#define LEN(y) len[(y) % LINES]

void term_init(void) { buf = page_alloc(LINES * MAXC * sizeof(TC)); len = calloc(LINES, 2); }
static int width(void) { int w = sys.view.w > 0 ? sys.view.w : 80; return w < MAXC ? w : MAXC; }
static void newline(void) { cy++; cx = 0; LEN(cy) = 0; cont[cy % LINES] = 0; }
static void wrap(void) { newline(); cont[cy % LINES] = 1; }
static void putch(int c) {
    TC *l; int i;
    if (c == '\n') { newline(); return; }
    if (c == '\r') { cx = 0; return; }
    if (c == 8) { if (cx) cx--; return; }
    if (c == 9) { do putch(' '); while (cx & 7); return; }
    if (cx >= width()) wrap();
    l = L(cy);
    for (i = LEN(cy); i < cx; i++) l[i].ch = ' ', l[i].fg = C_TEXT;
    l[cx].ch = c; l[cx].fg = fg; cx++;
    if (cx > LEN(cy)) LEN(cy) = cx;
}
static u64 lastfull, drawn; static int at_prompt;                /* read_line() is waiting for a key */
static void refresh(void) { if (ticks_ms() - lastfull > 500) { lastfull = ticks_ms(); redraw(); } else if (sys.tab == 0) { term_draw(sys.view); flush(); } last = ticks_ms(); }
void con_write(const char *s, size_t n) {
    char t[256]; const char *p, *e;
    if (smp_write(s, n)) return;                      /* printed on another processor thread */
    if (!cap_on) term_out++;
    if (cap_on) {
        if (cap_n + n + 1 > cap_max) { cap_max = (cap_n + n) * 2 + 256; cap_buf = realloc(cap_buf, cap_max); }
        for (; n; n--, s++) { if (in_seq) { in_seq = 0; continue; } if (*s == 1) { in_seq = 1; continue; } cap_buf[cap_n++] = *s; }
        cap_buf[cap_n] = 0; return;
    }
    if (at_prompt) { at_prompt = 0; if (cx) { cx = LEN(cy); newline(); } }              /* a message while somebody types: on a line of its own */
    while (n) {
        size_t k = n > 250 ? 250 : n;
        while (k < n && k < 254 && (s[k] & 0xC0) == 0x80) k++;
        memcpy(t, s, k); t[k] = 0; s += k; n -= k;
        for (p = t, e = t + k; p < e; ) {
            int c;
            if (in_seq) { in_seq = 0; fg = *p++ - 'a'; if (fg < 0 || fg >= C_COUNT) fg = C_TEXT; continue; }
            if (*p == 1) { in_seq = 1; p++; continue; }
            if (*p == 0) { p++; continue; }
            { const char *s0 = p; c = utf8_next(&p); putch(c); klog("%.*s", (int)(p - s0), s0); }
        }
    }
    top_off = 0;
    if (ticks_ms() - last > 40) refresh();
    check_break();
}
void capture(char **b, size_t *n) { if (b) { *b = cap_buf; *n = cap_n; cap_on = 0; } else { cap_buf = malloc(256); cap_buf[0] = 0; cap_n = 0; cap_max = 256; cap_on = 1; } }
void capture_stop(void) { if (cap_on) { cap_on = 0; free(cap_buf); } }
/* The buffer is wrapped for the width there was when the text came. It is wrapped again for the width there is now:
 * rows that belong together (cont) make one line, and that takes tall() rows on the screen. */
static int first_row(void) { return cy >= LINES ? cy - LINES + 1 : 0; }
static int begin(int y) { while (y > first_row() && cont[y % LINES]) y--; return y; }                              /* the row a line begins at */
static int ended(int y) { while (y < cy && cont[(y + 1) % LINES]) y++; return y; }
static int size(int a, int b) { int n = 0; for (; a <= b; a++) n += LEN(a); return n; }
static int tall(int a, int b, int w) {
    int n = size(a, b);
    if (cur_on && cuy >= a && cuy <= b) { int c = size(a, cuy - 1) + cux + 1; if (c > n) n = c; }                    /* room for the cursor at the end */
    return n ? (n + w - 1) / w : 1;
}
void term_scroll(int d) {
    int w = width(), h = sys.view.h > 0 ? sys.view.h : 25, y, a, n = 0;
    top_off += d; if (top_off < 0) top_off = 0;
    if (d > 0) { for (y = cy; y >= first_row() && n < top_off + h; y = a - 1) n += tall(a = begin(y), y, w); if (n < top_off + h) top_off = n > h ? n - h : 0; }
}
void term_clear(void) { int i; for (i = 0; i < sys.view.h; i++) newline(); cy -= sys.view.h - 1; if (cy < 0) cy = 0; memset(len, 0, LINES * 2); memset(cont, 0, sizeof cont); s_on = 0; cy = 0; cx = 0; top_off = 0; }
/* ---- highlighting: from one place in the buffer (row, column) to another ---- */
static void s_order(int *ay, int *ax, int *by, int *bx) { int f = s_y0 < s_y1 || (s_y0 == s_y1 && s_x0 <= s_x1); *ay = f ? s_y0 : s_y1; *ax = f ? s_x0 : s_x1; *by = f ? s_y1 : s_y0; *bx = f ? s_x1 : s_x0; }
static int s_in(int y, int x) { int ay, ax, by, bx; if (!s_on) return 0; s_order(&ay, &ax, &by, &bx); return (y > ay || (y == ay && x >= ax)) && (y < by || (y == by && x <= bx)); }
/* the place in the buffer that a cell of the screen shows */
static void place(int cx_, int cy_, int *y, int *x) {
    int r = cy_ - sys.view.y, o, a, e; if (r < 0) r = 0; if (r >= map_n) r = map_n - 1; if (r < 0) { *y = cy; *x = 0; return; }
    o = map_o[r] + (cx_ < sys.view.x ? 0 : cx_ - sys.view.x >= s_w ? s_w - 1 : cx_ - sys.view.x);
    if (cy_ - sys.view.y >= map_n) o = 1 << 20;
    for (a = map_y[r], e = ended(a); a < e && o >= LEN(a); a++) o -= LEN(a);
    *y = a; *x = o > LEN(a) ? LEN(a) : o;
}
void term_unselect(void) { s_on = 0; }
int term_select(Key k) {
    int y, x;
    if (k.key == K_DCLICK || k.key == K_HOLD) {                    /* the word there */
        TC *l; place(sys.mx, sys.my, &y, &x); l = L(y); s_on = 0;
        if (x >= LEN(y) || l[x].ch == ' ' || !l[x].ch) { s_y0 = s_y1 = y; s_x0 = s_x1 = x; return 0; }
        for (s_x0 = x; s_x0 > 0 && l[s_x0 - 1].ch != ' '; s_x0--); for (s_x1 = x; s_x1 < LEN(y) - 1 && l[s_x1 + 1].ch != ' '; s_x1++);
        s_y0 = s_y1 = y; s_on = 1; return 1;
    }
    if (!s_on) { place(sys.sx, sys.sy, &s_y0, &s_x0); s_on = 1; }
    else if (sys.my <= sys.view.y) term_scroll(2); else if (sys.my >= sys.view.y + sys.view.h - 1 && top_off) term_scroll(-2);
    place(sys.mx, sys.my, &s_y1, &s_x1); return 1;
}
char *term_selected(void) {
    int ay, ax, by, bx, y, x, n = 0; char *t, *o;
    if (!s_on) return 0; s_order(&ay, &ax, &by, &bx); if (ay < first_row()) ay = first_row(), ax = 0; if (by > cy) by = cy, bx = LEN(cy);
    for (y = ay; y <= by; y++) n += LEN(y) * 3 + 1;
    o = t = malloc(n + 1);
    for (y = ay; y <= by; y++) {
        for (x = y == ay ? ax : 0; x < LEN(y) && (y < by || x <= bx); x++) u8put(&o, L(y)[x].ch ? L(y)[x].ch : ' ');
        if (y < by && !cont[(y + 1) % LINES]) { while (o > t && o[-1] == ' ') o--; *o++ = '\n'; }
    }
    *o = 0; return t;
}
int term_used(void) { return map_n; }                                                /* rows of the view that have text */
void term_draw(Rect v) {
    int w = v.w > 0 ? v.w : 1, y, a = cy, e, n = 0, skip, x, i;
    for (y = cy; y >= first_row() && n < v.h * 3 + top_off; y = a - 1) n += tall(a = begin(y), y, w);
    skip = n - v.h - top_off; if (skip < 0) skip = 0;
    scroll_begin(v, (1 << 24) - top_off, (1 << 24) - top_off - skip, 1 << 24); s_w = w; map_n = 0;
    for (y = -skip; y <= v.h && a <= cy; a = e + 1) {
        int o = 0, t; e = ended(a); t = tall(a, e, w);
        for (i = 0; i < t; i++) if (y + i >= 0 && y + i < v.h && y + i < 200) map_y[y + i] = a, map_o[y + i] = i * w, map_n = y + i + 1;
        for (i = a; i <= e; i++) {
            TC *l = L(i);
            for (x = 0; x < LEN(i); x++, o++) if (y + o / w >= -1 && y + o / w <= v.h) { int h = s_on && s_in(i, x); put(v.x + o % w, v.y + y + o / w, l[x].ch, h ? C_BACK : l[x].fg, h ? C_HI : C_BACK); }
        }
        if (cur_on && !top_off && cuy >= a && cuy <= e && cursor_shown()) {
            o = size(a, cuy - 1) + cux;
            if (y + o / w >= 0 && y + o / w < v.h) put(v.x + o % w, v.y + y + o / w, cux < LEN(cuy) ? L(cuy)[cux].ch : ' ', C_BACK, C_TEXT);
        }
        y += t;
    }
    scroll_end(); if (!cur_on) scroll_off();                       /* a program runs: fingers and the wheel are for it */
    if (top_off) text(v.x + v.w - 26, v.y, C_BACK, C_GW, " scrolled back %5d lines ", top_off);
}

/* ---- line editor ---- */
static char *hist[200]; static int nhist;
static u16 lb[1024]; static int ln, lp;
int prompt_again;                                            /* set when something printed while a prompt was open */
static void u8put(char **o, int c) { char *p = *o; if (c < 0x80) *p++ = c; else if (c < 0x800) *p++ = 0xC0 | c >> 6, *p++ = 0x80 | c & 63; else *p++ = 0xE0 | c >> 12, *p++ = 0x80 | c >> 6 & 63, *p++ = 0x80 | c & 63; *o = p; }
static void to8(char *o) { int i; for (i = 0; i < ln; i++) u8put(&o, lb[i]); *o = 0; }
static void from8(const char *s) { ln = 0; while (*s && ln < 1000) lb[ln++] = utf8_next(&s); lp = ln; }

/* Ctrl+Z in the command line: the line as it was before. Letters typed in one go count as one step. */
static struct { u16 *t; int n, p; } un[60]; static int nun, run;
static void keep(int typing) {
    if (typing && run) return; run = typing;
    if (nun == 60) { free(un[0].t); memmove(un, un + 1, 59 * sizeof *un); nun--; }
    un[nun].t = malloc(ln * 2 + 2); memcpy(un[nun].t, lb, ln * 2); un[nun].n = ln; un[nun++].p = lp;
}
static void undo(void) { if (!nun) return; nun--; ln = un[nun].n; lp = un[nun].p; memcpy(lb, un[nun].t, ln * 2); free(un[nun].t); run = 0; }
static void undo_forget(void) { while (nun) free(un[--nun].t); run = 0; }
/* the clipboard goes in at the cursor; its lines become commands separated by ; and nothing runs before Enter */
void term_paste(void) {
    const char *s = clipboard(); int c, gap = 0; keep(0); top_off = 0;
    while (*s && ln < 1000) {
        c = utf8_next(&s); if (c == '\r') continue; if (c == '\n') { gap = 1; continue; } if (c == 9) c = ' '; if (c < 32) continue;
        if (gap && lp && ln < 998) { memmove(lb + lp + 2, lb + lp, (ln - lp) * 2); lb[lp++] = ';'; lb[lp++] = ' '; ln += 2; } gap = 0;
        memmove(lb + lp + 1, lb + lp, (ln - lp) * 2); lb[lp++] = c; ln++;
    }
}
int wren_tick(void);
char *read_line(const char *prompt) {
    static char out[3100]; int sy, sx, h = nhist, i; char *save = 0;
    ln = lp = 0; undo_forget();
again:
    prompt_again = 0;
    if (cx) newline();
    printf("%s" T_TEXT, prompt); sy = cy; sx = cx;
    for (;;) {
        Key k; int px = 0, py = 0; u32 out;
        /* repaint the line from the end of the prompt */
        for (i = sy + 1; i <= cy; i++) LEN(i) = 0;
        cy = sy; cx = sx; LEN(cy) = sx; fg = C_HI;
        for (i = 0; i <= ln; i++) { if (cx >= width()) wrap(); if (i == lp) px = cx, py = cy; if (i < ln) putch(lb[i]); }
        fg = C_TEXT; cux = px; cuy = py; cur_on = 1;
        /* Keys that are already waiting are handled before the screen is drawn again, so a held arrow key
           never falls behind; the screen still updates at least every 40 ms. */
        if (ticks_ms() - drawn < 40 && ((k = getkey(0)).ch || k.key)) ;
        else { int w; u64 t0 = ticks_ms(); redraw(); slow_step("drawing", t0); t0 = drawn = ticks_ms(); w = wren_tick(); slow_step("a program's timer", t0); out = term_out; at_prompt = 1; k = getkey(w); at_prompt = 0; if (term_out != out && !k.ch && !k.key) goto again; }      /* a message came: the prompt goes below it */
        cur_on = 0;
        if (!k.ch && !k.key) { zoom_tick(); if (sys.tick) sys.tick(); continue; }
        if (!sys.confirmed) snap_confirm();
        if (handle_global_key(k)) { if (prompt_again) goto again; continue; }
        if (sys.tab != 0) {
            Tab *t = &sys.tabs[sys.tab];
            tab_key(t, k);
            if (prompt_again) goto again;
            continue;
        }
        if (k.key == K_PGUP) { term_scroll(sys.view.h / 2); continue; }
        if (k.key == K_PGDN) { term_scroll(-sys.view.h / 2); continue; }
        if (k.key == K_WHEELUP || k.key == K_WHEELDOWN) { term_scroll(k.key == K_WHEELUP ? sys.lines : -sys.lines); continue; }
        if (k.key >= K_CLICK) continue;                            /* clicks do nothing in the terminal */
        top_off = 0;
        if (k.ctrl && k.ch == 'z') { undo(); continue; }
        if (k.key == K_LEFT || k.key == K_RIGHT || k.key == K_HOME || k.key == K_END) run = 0;
        if (k.key == K_LEFT) { if (lp) lp--; }
        else if (k.key == K_RIGHT) { if (lp < ln) lp++; }
        else if (k.key == K_HOME || (k.ctrl && k.ch == 'a')) lp = 0;
        else if (k.key == K_END || (k.ctrl && k.ch == 'e')) lp = ln;
        else if (k.key == K_UP || k.key == K_DOWN) {
            keep(0);
            if (h == nhist) { free(save); to8(out); save = strdup(out); }
            h += k.key == K_UP ? -1 : 1;
            if (h < 0) h = 0; if (h > nhist) h = nhist;
            from8(h == nhist ? save : hist[h]);
        }
        else if (k.key == K_DEL) { if (lp < ln) { keep(0); memmove(lb + lp, lb + lp + 1, (ln - lp - 1) * 2); ln--; } }
        else if (k.ctrl && k.ch == 'c') { cx = LEN(cy); printf("^C\n"); ln = lp = 0; undo_forget(); goto again; }
        else if (k.ctrl && k.ch == 'l') { term_clear(); goto again; }
        else if (k.ctrl && k.ch == 'u') { keep(0); ln = lp = 0; }
        else if (k.ch == 8) { if (lp) { keep(0); memmove(lb + lp - 1, lb + lp, (ln - lp) * 2); lp--; ln--; } }
        else if (k.ch == 9) {
            char b[3100]; int l, p; keep(0);
            to8(b); l = strlen(b); { int sv = ln; ln = lp; to8(out); ln = sv; } p = strlen(out);
            i = complete_line(b, &l, &p, sizeof b);
            { char c = b[p]; from8(b); b[p] = 0; { const char *q = b; lp = 0; while (*q) utf8_next(&q), lp++; } b[p] = c; }
            if (i) goto again;
        }
        else if (k.ch == '\n') break;
        else if (k.ch >= 32 && !k.ctrl && ln < 1000) { keep(k.ch != ' '); memmove(lb + lp + 1, lb + lp, (ln - lp) * 2); lb[lp++] = k.ch; ln++; }
    }
    cx = LEN(cy); putch('\n'); free(save);
    to8(out); klog("%s\n", out);
    if (*out && (!nhist || strcmp(hist[nhist - 1], out))) { if (nhist == 200) { free(hist[0]); memmove(hist, hist + 1, 199 * sizeof *hist); nhist--; } hist[nhist++] = strdup(out); }
    redraw();
    return out;
}

/* the terminal and the command history survive sleep */
void term_save(const char *p) {
    int first = cy - 300 > 0 ? cy - 300 : 0, y, n = 0; u8 *b = malloc(310 * (MAXC * 4 + 2) + 8), *o = b + 4;
    if (first <= cy - LINES) first = cy - LINES + 1;
    for (y = first; y < cy; y++) { u16 l = LEN(y); memcpy(o, &l, 2); memcpy(o + 2, L(y), l * sizeof(TC)); o += 2 + l * sizeof(TC); n++; }
    memcpy(b, &n, 4); write_file(p, b, o - b); free(b);
}
void term_restore(const char *p) {
    size_t z; u8 *b = (u8 *)read_file(p, &z), *o, *e; int n, i;
    if (!b || z < 4) { free(b); return; }
    memcpy(&n, b, 4); o = b + 4; e = b + z;
    for (i = 0; i < n && o + 2 <= e; i++) { u16 l; memcpy(&l, o, 2); if (l > MAXC || o + 2 + l * sizeof(TC) > e) break; memcpy(L(cy), o + 2, l * sizeof(TC)); LEN(cy) = l; o += 2 + l * sizeof(TC); newline(); }
    free(b); klog("resume: terminal %d lines\n", i); printf(T_SUB "--- %s ---" T_TEXT "\n", "before sleep");
}
void hist_save(void) { int i, n = 0, k = 1; char *b; for (i = 0; i < nhist; i++) k += strlen(hist[i]) + 1; b = malloc(k); for (i = 0; i < nhist; i++) n += sprintf(b + n, "%s\n", hist[i]); write_file("/silden/session.hist", b, n); free(b); }
void hist_load(void) { char *t = read_file("/silden/session.hist", 0), *p, *e; if (!t) return; for (p = t; *p && nhist < 200; p = e) { if ((e = strchr(p, '\n'))) *e++ = 0; else e = p + strlen(p); if (*p) hist[nhist++] = strdup(p); } free(t); }
