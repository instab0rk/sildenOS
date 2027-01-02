/* Terminals: scrollback buffer, coloured output, line editor with history and completion. Up to nine of them share the desktop (the first tab) as
 * tiles. Everything below works on one terminal, the current one, which is also the one that keys go to and that commands print in: what belongs to
 * a terminal lies in the variables listed in STATE, and to() exchanges them for those of another one. One command of sildenOS itself runs at a time;
 * a program for Linux keeps its terminal for itself (job), and the shell goes on in the others (lx.c). */
#include "kernel.h"
#include "termpic.h"
#define LINES 4000
#define MAXC 400
typedef struct { u16 ch; u8 fg, pad; } TC;
static TC *buf; static u16 *len; static u8 *cont;               /* cont: this row goes on where the one above was full */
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
static char *hist[200]; static int nhist;                                /* the commands typed before, in all terminals */
static u16 lb[1024]; static int ln, lp;                                  /* the line that is being typed */
static struct { u16 *t; int n, p; } un[60]; static int nun, run;
static int asked, sy, sx, hpos; static char *hsave;                      /* asked: a prompt is there, its line begins at sy, sx. hpos: where the arrow keys are in hist, hsave: the new line meanwhile */
static int width(void), rows_(void);
#include "vt.h"
#define STATE X(buf) X(len) X(cont) X(cux) X(cuy) X(cy) X(cx) X(top_off) X(fg) X(in_seq) X(s_on) X(s_y0) X(s_x0) X(s_y1) X(s_x1) X(s_w) X(map_y) X(map_o) X(map_n) \
    X(lb) X(ln) X(lp) X(un) X(nun) X(run) X(asked) X(sy) X(sx) X(hpos) X(hsave) X(sys.cwd) VTSTATE
#define MAXT 9
int tiles_pending(void), tile_term(void), tiles_wheel(Key k); extern int tile_back;
static struct { u8 *mem; Rect r; int id, job, said, fresh; } tm[MAXT]; static int nt, cur, may, ids;     /* r: the inside of its tile. id: stays the same, while the others move up when one is closed. may: a shell waits for a command, so another terminal can have the keys */
static int pack(u8 *m, int out) {
    int n = 0;
#define X(v) if (m) { if (out) memcpy(m + n, &v, sizeof v); else memcpy(&v, m + n, sizeof v); } n += sizeof v;
    STATE
#undef X
    return n;
}
static void to(int i) { if (i == cur) return; if (hpos >= nhist) hpos = 1 << 20; pack(tm[cur].mem, 1); cur = i; pack(tm[i].mem, 0); if (hpos > nhist) hpos = nhist; }
/* makes the variables those of an empty terminal; its folder stays the one there was */
static int blank(void) {
    TC *b = page_alloc(LINES * MAXC * sizeof(TC)); u16 *l = calloc(LINES, 2); u8 *c = calloc(LINES, 1), *m = malloc(pack(0, 0));
    if (!b || !l || !c || !m) { if (b) page_free(b, LINES * MAXC * sizeof(TC)); free(l); free(c); free(m); return 0; }
    if (nt) { if (hpos >= nhist) hpos = 1 << 20; pack(tm[cur].mem, 1); } buf = b; len = l; cont = c; cur = nt++; tm[cur].mem = m; tm[cur].id = ++ids; tm[cur].job = tm[cur].said = tm[cur].fresh = 0; tm[cur].r = rect(0, 0, 0, 0);
    cux = cuy = cy = cx = top_off = in_seq = s_on = map_n = ln = lp = nun = run = asked = sy = sx = 0; hsave = 0; hpos = nhist; fg = C_TEXT; bot = vt = alt = atop = rt = rb = hid = rev = far = 0; return 1;
}
void term_init(void) { blank(); }
static int width(void) { int w = tm[cur].r.w > 0 ? tm[cur].r.w : sys.view.w > 0 ? sys.view.w : 80; return w < MAXC ? w : MAXC; }
/* ---- the windows of the terminals; tiles.c says where they lie ---- */
static Rect inside(Rect r) { return rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2); }
static int allowed(void) { if (!may) set_status(C_GW, "This terminal waits for an answer first. Ctrl+C stops it"); return may; }
int term_current(void) { return cur; }
int term_id(int i) { return i >= 0 && i < nt ? tm[i].id : 0; }
int term_index(int id) { int i; for (i = 0; i < nt; i++) if (tm[i].id == id) return i; return -1; }
/* gives the keys to a terminal, if the shell can change over just now */
int term_focus(int i) { if (i == cur) return 1; if (i < 0 || i >= nt || !may) return 0; s_on = 0; to(i); return 1; }
int term_new(void) { if (!allowed()) return 0; if (nt == MAXT) { set_status(C_GW, "There are %d terminals; more are not possible", MAXT); return 0; } if (!blank()) { set_status(C_BAD, "Not enough memory for one more terminal"); return 0; } tm[cur].fresh = 1; return 1; }
static void undo_forget(void);
int term_close(void) {
    int i; if (!allowed()) return 0; if (nt == 1) { set_status(C_SUB, "The last terminal stays. Ctrl+L empties it"); return 0; }
    undo_forget(); free(hsave); page_free(buf, LINES * MAXC * sizeof(TC)); free(len); free(cont); free(tm[cur].mem);
    for (nt--, i = cur; i < nt; i++) tm[i] = tm[i + 1]; if (cur == nt) cur--; pack(tm[cur].mem, 0); if (hpos > nhist) hpos = nhist; return 1;
}
int term_count(void) { return nt; }
extern int *nobreak; static int at_prompt, behind;                /* at_prompt: read_line() is waiting for a key. behind: a program writes in its terminal, which need not be the one with the keys */
/* ---- programs that keep a terminal (lx.c) ---- */
int term_job(void) { return sys.tab ? 0 : tm[cur].job; }                                  /* the one in the terminal that has the keys */
int term_waits(void) { return at_prompt; }                                                  /* read_line() waits for a key, and does not mind to get none */
void term_keep(int j) { tm[cur].job = j; tm[cur].said = 0; }
int term_width(int i, int *h) { Rect r = i >= 0 && i < nt && tm[i].r.w > 10 && tm[i].r.h > 3 ? tm[i].r : sys.view; *h = r.h > 3 ? r.h : 25; return r.w <= 10 ? 80 : r.w < MAXC ? r.w : MAXC; }
/* what is printed from here to term_back() goes to terminal i, whatever is going on in the current one */
static struct { int cur, cap, prompt; u32 out; } from_;
void term_into(int i) { from_.cur = cur; from_.cap = cap_on; from_.prompt = at_prompt; from_.out = term_out; cap_on = at_prompt = 0; behind = 1; (*nobreak)++; to(i); }
void term_done(void) { tm[cur].job = asked = 0; }
void term_back(void) { to(from_.cur); cap_on = from_.cap; at_prompt = from_.prompt; term_out = from_.out; behind = 0; (*nobreak)--; if (tm[cur].job) cux = cx, cuy = cy; }
/* the wheel over terminal i, whose turn it is: a program that fills it gets it, as a mouse when it knows one, otherwise as arrows */
int lx_wheel(int j, int up, int n, int x, int y); void lx_key(int j, Key k);
static int wheeled(int i, Key k) { int up = k.key == K_WHEELUP, j = tm[i].job, n = (sys.lines + 2) / 3; Rect r = tm[i].r; Key a; if (!j || !alt) return 0; if (r.w < 1) r = sys.view; if (lx_wheel(j, up, n < 1 ? 1 : n, sys.mx - r.x + 1, sys.my - r.y + 1)) return 1; memset(&a, 0, sizeof a); a.key = up ? K_UP : K_DOWN; for (n = 0; n < 3; n++) lx_key(j, a); return 1; }
void term_wheel(int i, Key k) { int c = cur; if (i < 0 || i >= nt) return; to(i); if (!wheeled(i, k)) term_scroll(k.key == K_WHEELUP ? sys.lines : -sys.lines); to(c); }
static int rows_(void) { int h; term_width(cur, &h); return h; }
void term_where(int *y, int *x) { vt_keep(); *y = cy - vtop() + 1; *x = cx >= width() ? width() : cx + 1; }
static u64 lastfull, drawn;
static void draw(Rect v, int mine);
static void refresh(void) { if (ticks_ms() - lastfull > (side_terms() ? 150 : 500)) { lastfull = ticks_ms(); redraw(); } else if (sys.tab == 0 && tile_term()) { draw(tm[cur].r, 1); tray_draw(); flush(); } last = ticks_ms(); }
void con_write(const char *s, size_t n) {
    char t[256]; const char *p, *e;
    if (smp_write(s, n)) return;                      /* printed on another processor thread */
    if (!cap_on) term_out++;
    if (cap_on) {
        if (cap_n + n + 1 > cap_max) { cap_max = (cap_n + n) * 2 + 256; cap_buf = realloc(cap_buf, cap_max); }
        for (; n; n--, s++) { if (in_seq) { in_seq = 0; continue; } if (*s == 1) { in_seq = 1; continue; } cap_buf[cap_n++] = *s; }
        cap_buf[cap_n] = 0; return;
    }
    if (at_prompt && !tm[cur].job) { at_prompt = 0; if (cx) { cx = LEN(cy); newline(); } }              /* a message while somebody types: on a line of its own */
    while (n) {
        size_t k = n > 250 ? 250 : n;
        while (k < n && k < 254 && (s[k] & 0xC0) == 0x80) k++;
        memcpy(t, s, k); t[k] = 0; s += k; n -= k;
        for (p = t, e = t + k; p < e; ) {
            int c;
            if (in_seq) { in_seq = 0; fg = *p++ - 'a'; if (fg < 0 || fg >= C_COUNT) fg = C_TEXT; continue; }
            if (*p == 1) { in_seq = 1; p++; continue; }
            if (*p == 0) { p++; continue; }
            { const char *s0 = p; c = utf8_next(&p); putch(c); if (!vt) klog("%.*s", (int)(p - s0), s0); }
        }
    }
    top_off = 0; if (behind) return;
    if (ticks_ms() - last > 40) refresh();
    check_break();
}
/* for programs that write as to a terminal (lx.c): the cursor, and changes inside the line */
void term_end(void) { vt_end(); }
/* a cell of a picture, at the cursor. Its row and column come after it, or go on from the cell before */
void term_pic(int code) { TC *c; putch(' '); c = L(cy) + cx - 1; c->ch = code; if (cx > 1 && c[-1].ch == code) c->fg = c[-1].fg, c->pad = c[-1].pad + 1; else c->fg = c->pad = 0; }
void term_pic_at(int n, int v) { TC *c = L(cy) + cx - 1; if (cx < 1 || !IS_PIC(c->ch) || v > 255) return; if (!n) { c->pad = cx > 1 && c[-1].ch == c->ch && c[-1].fg == v ? c[-1].pad + 1 : 0; c->fg = v; } else if (n == 1) c->pad = v; else if (n == 2) c->ch = pic_high(c->ch, v); }
void term_cursor(int on) { cur_on = on; cux = cx; cuy = cy; }
void capture(char **b, size_t *n) { if (b) { *b = cap_buf; *n = cap_n; cap_on = 0; } else { cap_buf = malloc(256); cap_buf[0] = 0; cap_n = 0; cap_max = 256; cap_on = 1; } }
/* puts away what is being captured, and takes up what was put away: for a fiber that captures (ask.c), while the others print as usual */
void capture_swap(void) { static int on; static char *b; static size_t n, m; int o = cap_on; char *c = cap_buf; size_t x = cap_n, y = cap_max; cap_on = on; cap_buf = b; cap_n = n; cap_max = m; on = o; b = c; n = x; m = y; }
void capture_stop(void) { if (cap_on) { cap_on = 0; free(cap_buf); } }
/* The buffer is wrapped for the width there was when the text came. It is wrapped again for the width there is now:
 * rows that belong together (cont) make one line, and that takes tall() rows on the screen. */
static int first_row(void) { return END >= LINES ? END - LINES + 1 : 0; }
static int begin(int y) { while (y > first_row() && cont[y % LINES]) y--; return y; }                              /* the row a line begins at */
static int ended(int y) { while (y < END && cont[(y + 1) % LINES]) y++; return y; }
static int size(int a, int b) { int n = 0; for (; a <= b; a++) n += LEN(a); return n; }
#define CUX (vt && cux >= width() ? width() - 1 : cux)
static int tall(int a, int b, int w) {
    int n = size(a, b);
    if (cur_on && cuy >= a && cuy <= b) { int c = size(a, cuy - 1) + CUX + 1; if (c > n) n = c; }                    /* room for the cursor at the end */
    return n ? (n + w - 1) / w : 1;
}
void term_scroll(int d) {
    int w = width(), h = tm[cur].r.h > 0 ? tm[cur].r.h : 25, y, a, n = 0;
    top_off += d; if (top_off < 0) top_off = 0;
    if (d > 0) { for (y = END; y >= first_row() && n < top_off + h; y = a - 1) n += tall(a = begin(y), y, w); if (n < top_off + h) top_off = n > h ? n - h : 0; }
}
void term_clear(void) { memset(len, 0, LINES * 2); memset(cont, 0, LINES); s_on = 0; cy = 0; cx = 0; top_off = 0; bot = 0; }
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
static int whole;                                            /* Ctrl+A: what is typed at the prompt is highlighted, in terminal whole - 1 */
void term_unselect(void) { s_on = whole = 0; }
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
    if (!s_on) return 0; s_order(&ay, &ax, &by, &bx); if (ay < first_row()) ay = first_row(), ax = 0; if (by > END) by = END, bx = LEN(by);
    for (y = ay; y <= by; y++) n += LEN(y) * 3 + 1;
    o = t = malloc(n + 1);
    for (y = ay; y <= by; y++) {
        for (x = y == ay ? ax : 0; x < LEN(y) && (y < by || x <= bx); x++) u8put(&o, L(y)[x].ch && !IS_PIC(L(y)[x].ch) ? L(y)[x].ch : ' ');
        if (y < by && !cont[(y + 1) % LINES]) { while (o > t && o[-1] == ' ') o--; *o++ = '\n'; }
    }
    *o = 0; return t;
}
int term_used(void) { return map_n; }                                                /* rows of the view that have text */
/* mine: the current terminal, with the cursor, and the one that scrolls smoothly */
static void draw(Rect v, int mine) {
    int w = v.w > 0 ? v.w : 1, y, a = END, e, n = 0, skip, x, i;
    for (y = END; y >= first_row() && n < v.h * 3 + top_off; y = a - 1) n += tall(a = begin(y), y, w);
    skip = n - v.h - top_off; if (skip < 0) skip = 0;
    if (!mine) fill(v, ' ', C_TEXT, C_BACK); else scroll_begin(v, (1 << 24) - top_off, (1 << 24) - top_off - skip, 1 << 24); s_w = w; map_n = 0;
    for (y = -skip; y <= v.h && a <= END; a = e + 1) {
        int o = 0, t; e = ended(a); t = tall(a, e, w);
        for (i = 0; i < t; i++) if (y + i >= 0 && y + i < v.h && y + i < 200) map_y[y + i] = a, map_o[y + i] = i * w, map_n = y + i + 1;
        for (i = a; i <= e; i++) {
            TC *l = L(i);
            for (x = 0; x < LEN(i); x++, o++) if (y + o / w >= -mine && y + o / w < v.h + mine) { int h = s_on && s_in(i, x); if (IS_PIC(l[x].ch)) { put(v.x + o % w, v.y + y + o / w, l[x].ch, l[x].fg, l[x].pad); continue; } put(v.x + o % w, v.y + y + o / w, l[x].ch, h || l[x].pad ? C_BACK : l[x].fg, h ? C_HI : l[x].pad ? l[x].fg : C_BACK); }
        }
        if (cur_on && !hid && !in_other && !tile_back && !tray_on && !top_off && cuy >= a && cuy <= e && cursor_shown()) {
            o = size(a, cuy - 1) + CUX;
            if (y + o / w >= 0 && y + o / w < v.h) put(v.x + o % w, v.y + y + o / w, CUX < LEN(cuy) ? L(cuy)[CUX].ch : ' ', C_BACK, C_TEXT);
        }
        y += t;
    }
    if (mine) { scroll_end(); if (!cur_on) scroll_off(); }                       /* a program runs: fingers and the wheel are for it */
    if (top_off) text(v.x + v.w - 26, v.y, C_BACK, C_GW, " scrolled back %5d lines ", top_off);
}
/* one of them, with its frame: r. front: it has the keys. many: there are other windows beside it */
void term_tile(int i, Rect r, int front, int many) {
    int c = cur, on = cur_on; char t[300]; if (i < 0 || i >= nt) return; tm[i].r = inside(r); if (i != c) cur_on = 0; to(i);
    snprintf(t, sizeof t, "%d  %.*s", i + 1, r.w - 12, sys.cwd); box(r, front && many ? C_TEXT : C_LINE, C_BACK, front && many ? t : 0); if (front && !many) text(r.x + 2, r.y, C_HI, C_BACK, " TERMINAL "); if (!front) text(r.x + 2, r.y, C_SUB, C_BACK, " %s ", t);
    draw(tm[i].r, front && i == c); to(c); cur_on = on;
}

/* ---- line editor ---- */
int lx_break(int j, Key k); void lx_key(int j, Key k); extern int brk_flag;
int prompt_again;                                            /* set when something printed while a prompt was open */
static void u8put(char **o, int c) { char *p = *o; if (c < 0x80) *p++ = c; else if (c < 0x800) *p++ = 0xC0 | c >> 6, *p++ = 0x80 | c & 63; else *p++ = 0xE0 | c >> 12, *p++ = 0x80 | c >> 6 & 63, *p++ = 0x80 | c & 63; *o = p; }
static void to8(char *o) { int i; for (i = 0; i < ln; i++) u8put(&o, lb[i]); *o = 0; }
static void from8(const char *s) { ln = 0; while (*s && ln < 1000) lb[ln++] = utf8_next(&s); lp = ln; }

/* Ctrl+Z in the command line: the line as it was before. Letters typed in one go count as one step. */
static void keep(int typing) {
    if (typing && run) return; run = typing;
    if (nun == 60) { free(un[0].t); memmove(un, un + 1, 59 * sizeof *un); nun--; }
    un[nun].t = malloc(ln * 2 + 2); memcpy(un[nun].t, lb, ln * 2); un[nun].n = ln; un[nun++].p = lp;
}
static void undo(void) { if (!nun) return; nun--; ln = un[nun].n; lp = un[nun].p; memcpy(lb, un[nun].t, ln * 2); free(un[nun].t); run = 0; }
static void undo_forget(void) { while (nun) free(un[--nun].t); run = 0; }
/* What is marked in the line that is being written: from mark to the cursor. -1: nothing. Shift with the arrows, Home and End marks, with Ctrl a word at a time */
static int mark = -1;
static int letter_(int c) { return c >= 128 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
/* the beginning of the word before p, or of the next one after it */
static int word_back(int p) { while (p && !letter_(lb[p - 1])) p--; while (p && letter_(lb[p - 1])) p--; return p; }
static int word_on(int p) { while (p < ln && letter_(lb[p])) p++; while (p < ln && !letter_(lb[p])) p++; return p; }
static void take_out(int a, int b) { if (a > b) { int t = a; a = b; b = t; } if (a < 0 || b > ln || a == b) return; keep(0); memmove(lb + a, lb + b, (ln - b) * 2); ln -= b - a; lp = a; }
static int marked_(void) { return mark >= 0 && mark <= ln && mark != lp; }
/* 1: something was marked, and is gone */
static int cut_marked(void) { int m = mark, is = marked_(); mark = -1; if (is) take_out(m, lp); return is; }
/* the clipboard goes in at the cursor; its lines become commands separated by ; and nothing runs before Enter */
void term_paste(void) {
    const char *s = clipboard(); int c, gap = 0; const u8 *pic = clip_image(&c); if (pic) { int lx_paste_picture(const u8 *d, int n); if (lx_paste_picture(pic, c) != 1) set_status(C_SUB, "There is a picture on the clipboard, and only letters can be pasted here"); return; } { int lx_paste(const char *); if (lx_paste(s)) return; } keep(0); top_off = 0; cut_marked(); term_unselect();
    while (*s && ln < 1000) {
        c = utf8_next(&s); if (c == '\r') continue; if (c == '\n') { gap = 1; continue; } if (c == 9) c = ' '; if (c < 32) continue;
        if (gap && lp && ln < 998) { memmove(lb + lp + 2, lb + lp, (ln - lp) * 2); lb[lp++] = ';'; lb[lp++] = ' '; ln += 2; } gap = 0;
        memmove(lb + lp + 1, lb + lp, (ln - lp) * 2); lb[lp++] = c; ln++;
    }
}
int wren_tick(void);
static char *shell_prompt(void) { static char p[400]; extern char user_name[]; snprintf(p, sizeof p, T_PC "%s@sildenOS" T_SUB ":" T_TEXT "%s" T_SUB " [%s%s]" T_HI "$ ", user_name, sys.cwd, sys.snapshot, sys.dirty ? "*" : ""); return p; }
int claude_due(void), claude_wait(int w); static int typed_;      /* the command was put there by sildenOS itself, and is done without Enter */
/* prompt 0: a command for the shell, from whichever terminal Enter is pressed in; that one is the current one then */
char *read_line(const char *prompt) {
    static char out[3100]; int i, j, mine = cur; asked = 0; mark = -1;
again:
    if (!prompt && tm[cur].fresh) { void hello_new(void); tm[cur].fresh = 0; if (!tm[cur].job) { redraw(); hello_new(); } }      /* drawn first: now it is known how wide it is */
    if (!asked) { ln = lp = 0; mark = -1; undo_forget(); hpos = nhist; free(hsave); hsave = 0; asked = 1; }
    prompt_again = 0; if (whole) term_unselect(); j = prompt ? 0 : tm[cur].job;      /* j: a program has this terminal, there is no prompt until it ends */
    if (cx && !j) newline();
    if (!j) printf("%s" T_TEXT, prompt ? prompt : shell_prompt()); sy = cy; sx = cx; tm[cur].said = !j;
    for (;;) {
        Key k; int px = 0, py = 0, was, a = -1, b = -1; u32 out; if (mine != cur) mine = cur, mark = -1; if (marked_()) a = mark < lp ? mark : lp, b = mark < lp ? lp : mark;
        if (!prompt && (i = tiles_pending()) >= 0 && i != cur) { s_on = 0; to(i); if (!asked) goto again; }      /* another window has got the keys meanwhile */
        if (!j != !(prompt ? 0 : tm[cur].job)) { if (!j || !tm[cur].said) goto again; j = 0; }      /* from a terminal with a program to one whose prompt is there already: go on in it, without a new one */
        if (j) { cux = cx; cuy = cy; cur_on = 1; } else {
        /* repaint the line from the end of the prompt */
        for (i = sy + 1; i <= cy; i++) LEN(i) = 0;
        cy = sy; cx = sx; LEN(cy) = sx; fg = C_HI;
        for (i = 0; i <= ln; i++) { if (cx >= width()) wrap(); if (i == lp) px = cx, py = cy; if (i == a) s_y0 = cy, s_x0 = cx; if (i == b - 1) s_y1 = cy, s_x1 = cx; if (i < ln) putch(lb[i]); }
        if (a >= 0) s_on = 1, whole = cur + 1; else if (whole == cur + 1) term_unselect();
        fg = C_TEXT; cux = px; cuy = py; cur_on = 1; }
        if (typed_) { typed_ = 0; if (!j && !prompt) break; }
        /* Keys that are already waiting are handled before the screen is drawn again, so a held arrow key
           never falls behind; the screen still updates at least every 40 ms. */
        if (ticks_ms() - drawn < 40 && ((k = getkey(0)).ch || k.key)) ;
        else { int w; u64 t0 = ticks_us(); redraw(); slow_step("drawing", t0); t0 = ticks_us(); drawn = ticks_ms(); w = wren_tick(); slow_step("a program's timer", t0); out = term_out; at_prompt = 1; { int ask_wait(int w); k = getkey(claude_wait(ask_wait(w))); } at_prompt = 0; if (term_out != out && !k.ch && !k.key) goto again; }      /* a message came: the prompt goes below it */
        cur_on = 0; if (j) { brk_flag = 0; if (sys.tab == 0 && lx_break(j, k)) continue; }
        { int ask_key(void); if ((k.ch || k.key) && ask_key()) continue; } if (!k.ch && !k.key) { void ask_tick(void); zoom_tick(); ask_tick(); if (sys.tick) sys.tick(); if (!prompt && !j && !ln && sys.tab == 0 && claude_due()) { from8("claude boot now"); typed_ = 1; } continue; }
        if (!sys.confirmed) snap_confirm();
        was = s_on && whole == cur + 1; may = !prompt; i = handle_global_key(k); may = 0; if (prompt_again || !asked) goto again; if (i) continue;                     /* not asked: a terminal that has no prompt yet */
        if (sys.tab != 0) {
            Tab *t = &sys.tabs[sys.tab];
            tab_key(t, k);
            if (prompt_again) goto again;
            continue;
        }
        if (k.key == K_PGUP && !(j && alt)) { term_scroll(sys.view.h / 2); continue; }
        if (k.key == K_PGDN && !(j && alt)) { term_scroll(-sys.view.h / 2); continue; }
        if (k.key == K_WHEELUP || k.key == K_WHEELDOWN) { if (!j || !wheeled(cur, k)) term_scroll(k.key == K_WHEELUP ? sys.lines : -sys.lines); continue; }
        if (k.key >= K_CLICK) { mark = -1; continue; }             /* clicks do nothing in the terminal */
        top_off = 0; if (j) { lx_key(j, k); continue; }
        if (k.ctrl && k.ch == 'z') { mark = -1; undo(); continue; }
        if (k.ctrl && k.ch == 'a') { if (ln) mark = 0, lp = ln; continue; }      /* everything typed on this line, without the prompt */
        if (k.key == K_LEFT || k.key == K_RIGHT || k.key == K_HOME || k.key == K_END) {
            int to_ = k.key == K_HOME ? 0 : k.key == K_END ? ln : k.key == K_LEFT ? k.ctrl ? word_back(lp) : lp ? lp - 1 : 0 : k.ctrl ? word_on(lp) : lp < ln ? lp + 1 : ln; run = 0;
            if (k.shift) { if (mark < 0) mark = lp; } else { if (marked_() && !k.ctrl && (k.key == K_LEFT || k.key == K_RIGHT)) to_ = (k.key == K_LEFT) == (mark < lp) ? mark : lp; mark = -1; } lp = to_; continue;      /* without Shift an arrow goes to that end of what was marked */
        }
        if (marked_()) {                                           /* what is typed takes its place */
            if (k.ctrl && k.ch == 'x') { char l[3100]; int m0 = mark < lp ? mark : lp, n0 = (mark < lp ? lp : mark) - m0, sv = ln; static u16 all[1000]; memcpy(all, lb, sv * 2); memmove(lb, lb + m0, n0 * 2); ln = n0; to8(l); memcpy(lb, all, sv * 2); ln = sv; set_clipboard(l); cut_marked(); continue; }
            if (k.ch == 8 || k.key == K_DEL) { cut_marked(); continue; } if (!k.ctrl && !k.alt && k.ch >= 32) { cut_marked(); run = 1; }
        }
        if (was && k.ctrl && k.ch == 'c') continue;                /* it was copied */
        if (k.ch || k.key) mark = -1;
        if (k.ctrl && k.ch == 'e') lp = ln;
        else if (k.ctrl && (k.ch == 8 || k.ch == 'w')) take_out(word_back(lp), lp);
        else if (k.ctrl && k.key == K_DEL) take_out(lp, word_on(lp));
        else if (k.key == K_UP || k.key == K_DOWN) {
            keep(0);
            if (hpos == nhist) { free(hsave); to8(out); hsave = strdup(out); }
            hpos += k.key == K_UP ? -1 : 1;
            if (hpos < 0) hpos = 0; if (hpos > nhist) hpos = nhist;
            from8(hpos == nhist ? hsave ? hsave : "" : hist[hpos]);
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
    cx = LEN(cy); putch('\n'); asked = tm[cur].said = 0;
    to8(out); klog("%s\n", out);
    if (*out && (!nhist || strcmp(hist[nhist - 1], out))) { if (nhist == 200) { free(hist[0]); memmove(hist, hist + 1, 199 * sizeof *hist); nhist--; } hist[nhist++] = strdup(out); }
    redraw();
    return out;
}

/* the terminals and the command history survive sleep */
static void save_one(const char *p) {
    int first = cy - 300 > 0 ? cy - 300 : 0, y, n = 0; u8 *b = malloc(310 * (MAXC * 4 + 2) + 8), *o = b + 4;
    if (first <= cy - LINES) first = cy - LINES + 1;
    for (y = first; y < cy; y++) { u16 l = LEN(y); memcpy(o, &l, 2); memcpy(o + 2, L(y), l * sizeof(TC)); { TC *q = (TC *)(o + 2); int x; for (x = 0; x < l; x++) if (IS_PIC(q[x].ch)) q[x].ch = ' ', q[x].fg = C_TEXT, q[x].pad = 0; } o += 2 + l * sizeof(TC); n++; }
    memcpy(b, &n, 4); write_file(p, b, o - b); free(b);
}
static void restore_one(const char *p) {
    size_t z; u8 *b = (u8 *)read_file(p, &z), *o, *e; int n, i;
    if (!b || z < 4) { free(b); return; }
    memcpy(&n, b, 4); o = b + 4; e = b + z;
    for (i = 0; i < n && o + 2 <= e; i++) { u16 l; memcpy(&l, o, 2); if (l > MAXC || o + 2 + l * sizeof(TC) > e) break; memcpy(L(cy), o + 2, l * sizeof(TC)); LEN(cy) = l; o += 2 + l * sizeof(TC); newline(); }
    free(b); klog("resume: terminal %d lines\n", i); printf(T_SUB "--- %s ---" T_TEXT "\n", "before sleep");
}
static char *part(const char *p, int i, char *o) { if (i) sprintf(o, "%.200s%d", p, i + 1); else sprintf(o, "%.200s", p); return o; }
void term_save(const char *p) { int i, c = cur; char f[220], k[20], v[8]; for (i = 0; i < nt; i++) { to(i); save_one(part(p, i, f)); sprintf(k, "folder%d", i + 1); session_set(k, sys.cwd); } to(c); sprintf(v, "%d", nt); session_set("terminals", v); sprintf(v, "%d", c); session_set("terminal", v); }
void term_restore(const char *p) {
    int i, n; char f[220], k[20]; const char *v = session_get("terminals"); n = v ? atoi(v) : 1; if (n < 1 || n > MAXT) n = 1;
    for (i = 0; i < n; i++) { if (i && !blank()) break; sprintf(k, "folder%d", i + 1); if ((v = session_get(k)) && exists(v) == 2) strncpy(sys.cwd, v, 255); restore_one(part(p, i, f)); remove_path(f); }
    v = session_get("terminal"); i = v ? atoi(v) : 0; if (i >= 0 && i < nt) to(i);
}
void hist_save(void) { int i, n = 0, k = 1; char *b; for (i = 0; i < nhist; i++) k += strlen(hist[i]) + 1; b = malloc(k); for (i = 0; i < nhist; i++) n += sprintf(b + n, "%s\n", hist[i]); write_file("/system/session.hist", b, n); free(b); }
void hist_load(void) { char *t = read_file("/system/session.hist", 0), *p, *e; if (!t) return; for (p = t; *p && nhist < 200; p = e) { if ((e = strchr(p, '\n'))) *e++ = 0; else e = p + strlen(p); if (*p) hist[nhist++] = strdup(p); } free(t); }
