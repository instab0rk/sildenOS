/* What a program for Linux may do with its terminal besides writing line after line: move about, erase, scroll a part, and take a screen of its own ("alternate"), from which the text before comes back.
 * Part of term.c; tests/host/vt_test.c has it too, and compares it with another terminal. There is no screen apart from the lines of the terminal: it is the last rows_() of them (vtop), and the screen of its own is
 * that many new lines at the end, which go again. bot: the last line, while the cursor is above it; END is the last one in any case.
 * vt: the program moves up and down, so each line is a row and is not wrapped anew. far: it says the row by its number; then the last line stays the last one when it erases, or the numbers would mean other rows. */
static int bot, vt, alt, atop, rt, rb, hid, rev, far, al_y, al_x, al_b, sv_y, sv_x;
#define VTSTATE X(bot) X(vt) X(alt) X(atop) X(rt) X(rb) X(hid) X(rev) X(far) X(al_y) X(al_x) X(al_b) X(sv_y) X(sv_x)
#define END (bot > cy ? bot : cy)
static void wipe(int y) { LEN(y) = 0; cont[y % LINES] = 0; }
static void reach(int y) { while (END < y) { int e = END + 1; wipe(e); bot = e; } }
static int vtop(void) { int t = alt ? atop : END - rows_() + 1; return t > 0 ? t : 0; }
static void vt_keep(void) { bot = END; if (alt) { int e = atop + rows_() - 1; if (bot < e) reach(e); else if (bot > e) { bot = e; if (cy > e) cy = e; } } }      /* the window may have another height now */
static int low_row(void) { return rb ? vtop() + rb - 1 : alt ? atop + rows_() - 1 : END; }                                       /* of the part that scrolls */
static void move_row(int to, int from) { memcpy(L(to), L(from), LEN(from) * sizeof(TC)); LEN(to) = LEN(from); cont[to % LINES] = 0; }
static void part_scroll(int a, int b, int n) {                                                                              /* n > 0: up */
    int i, h = b - a + 1; if (h < 1) return; if (n > h) n = h; if (n < -h) n = -h;
    if (n > 0) { for (i = a; i <= b - n; i++) move_row(i, i + n); for (; i <= b; i++) wipe(i); } else { n = -n; for (i = b; i >= a + n; i--) move_row(i, i - n); for (; i >= a; i--) wipe(i); }
}
/* one row down. 1: it is a new line at the end */
static int down(void) {
    if (alt || rb) { int b; vt_keep(); b = low_row(); if (rb) reach(b); if (cy == b) part_scroll(vtop() + rt, b, 1); else if (cy < vtop() + rows_() - 1) reach(cy + 1), cy++; return 0; }
    if (cy < END) { cy++; return 0; } cy++; wipe(cy); return 1;
}
static void newline(void) { cx = 0; down(); }
static void wrap(void) { cx = 0; if (down() && !alt) cont[cy % LINES] = 1; }
static int wide_(int c) { return c >= 0x1100 && (c <= 0x115F || (c >= 0x2E80 && c <= 0xA4CF && c != 0x303F) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0x1F300 && c <= 0x1F64F) || (c >= 0x1F680 && c <= 0x1F6FF) || (c >= 0x1F900 && c <= 0x1FAFF)); }
static void pad_to(int x) { TC *l = L(cy); int i; for (i = LEN(cy); i < x; i++) l[i].ch = ' ', l[i].fg = C_TEXT, l[i].pad = 0; }
static void putch(int c) {
    TC *l; int d, w = 0;
    if (c == '\n') { newline(); return; }
    if (c == '\r') { cx = 0; return; }
    if (c == 8) { if (cx >= width() && vt) cx = width() - 1; if (cx) cx--; return; }
    if (c == 9) { if (vt) { cx = (cx | 7) + 1; if (cx >= width()) cx = width() - 1; return; } do putch(' '); while (cx & 7); return; }
    if ((c >= 0x300 && c <= 0x36F) || (c >= 0x200B && c <= 0x200F) || c == 0xFE0F || c == 0xFE0E || c == 0xFEFF) return;      /* they belong to the letter before */
    d = wide_(c) ? 2 : 1; if (c > 0xFFFF) c = 0x2022;
    if (cx + d > width()) wrap(), w = 1;
    l = L(cy); if (!cx && !w && vt) cont[cy % LINES] = 0; pad_to(cx);
    l[cx].ch = c; l[cx].fg = fg; l[cx].pad = rev; cx++; if (d == 2) l[cx].ch = ' ', l[cx].fg = fg, l[cx].pad = rev, cx++;
    if (cx > LEN(cy)) LEN(cy) = cx;
}
static void cut_(int x) { if (LEN(cy) > x) LEN(cy) = x; if (!x) cont[cy % LINES] = 0; if (cy < END) cont[(cy + 1) % LINES] = 0; }
static void blank_(int a, int b) { TC *l = L(cy); int i; if (b >= LEN(cy)) { if (LEN(cy) > a) LEN(cy) = a; return; } for (i = a; i < b; i++) l[i].ch = ' ', l[i].fg = C_TEXT, l[i].pad = 0; }
static void row_to(int y) { int t; vt_keep(); t = vtop(); if (y > t + rows_() - 1) y = t + rows_() - 1; if (y < t) y = t; reach(y); bot = END; cy = y; vt = 1; }
static void alt_screen(int on) {
    if (on == alt) return; vt = 1; rt = rb = 0;
    if (on) { bot = END; al_y = cy; al_x = cx; al_b = bot; atop = bot + 1; alt = 1; reach(atop + rows_() - 1); cy = atop; cx = 0; } else { alt = far = 0; cy = al_y; cx = al_x; bot = al_b; }
}
/* what: the letter at the end of a control sequence, and its numbers; 0 where there was none */
void term_edit(int what, int a, int b) {
    int n = a > 0 ? a : 1, w = width(), x = cx, i; if (x >= w && what != 'K' && what != 'J') x = w - 1;
    switch (what) {
    case 'A': case 'F': { int t; vt_keep(); t = vtop(); if (rb && cy >= t + rt) t += rt; i = cy - n; if (i < t) i = cy < t ? cy : t; cx = what == 'F' ? 0 : x; row_to(i); return; }
    case 'B': case 'e': case 'E': vt_keep(); i = cy + n; if (rb && cy <= low_row() && i > low_row()) i = low_row(); cx = what == 'E' ? 0 : x; row_to(i); return;
    case 'C': case 'a': x += n; cx = x >= w ? w - 1 : x; return; case 'D': cx = x > n ? x - n : 0; return; case 'G': case '`': cx = n > w ? w - 1 : n - 1; return;
    case 'H': case 'f': far = 1; vt_keep(); row_to(vtop() + n - 1); n = b > 0 ? b : 1; cx = n > w ? w - 1 : n - 1; return;
    case 'd': far = 1; vt_keep(); cx = x; row_to(vtop() + n - 1); return;
    case 'K': if (a <= 0) cut_(x); else if (a == 1) { if (x >= LEN(cy)) cut_(0); else blank_(0, x + 1); } else cut_(0); return;
    case 'J': if (a == 3) return; if (a == 2) { if (!alt) { term_clear(); return; } for (i = atop; i <= END; i++) wipe(i); return; }
        if (a == 1) { for (i = vtop(); i < cy; i++) wipe(i); term_edit('K', 1, 0); return; }
        for (i = cy + 1; i <= END; i++) wipe(i); cut_(x); if (!alt && !far) bot = cy; return;
    case 'X': if (x < LEN(cy)) blank_(x, x + n); cx = x; return;
    case '@': { TC *l = L(cy); int e = LEN(cy); if (x >= e) return; if (n > w - x) n = w - x; if (e + n > w) e = w - n; if (e > x) memmove(l + x + n, l + x, (e - x) * sizeof(TC)); for (i = x; i < x + n; i++) l[i].ch = ' ', l[i].fg = C_TEXT, l[i].pad = 0; LEN(cy) = e > x ? e + n : x + n; cx = x; return; }
    case 'P': if (x < LEN(cy)) { int l = LEN(cy); if (n > l - x) n = l - x; memmove(L(cy) + x, L(cy) + x + n, (l - x - n) * sizeof(TC)); LEN(cy) = l - n; } cx = x; return;
    case 'L': case 'M': vt_keep(); vt = 1; if (what == 'L' && !alt && !rb) { i = END + n; if (i > vtop() + rows_() - 1) i = vtop() + rows_() - 1; reach(i); } i = low_row(); if (cy > i || cy < vtop() + rt) return; reach(i); part_scroll(cy, i, what == 'M' ? n : -n); cx = 0; return;
    case 'S': case 'T': vt_keep(); vt = 1; if (!alt && !rb) reach(vtop() + rows_() - 1); i = low_row(); reach(i); part_scroll(vtop() + rt, i, what == 'S' ? n : -n); return;
    case 'r': if (b <= 0 || b > rows_()) b = rows_(); if (n >= b) return; vt = far = 1; vt_keep(); reach(vtop() + rows_() - 1); rt = n - 1; rb = b; if (!rt && rb == rows_()) rb = 0; row_to(vtop()); cx = 0; return;
    case 's': vt_keep(); sv_y = cy - vtop(); sv_x = cx; return; case 'u': vt_keep(); row_to(vtop() + sv_y); cx = sv_x < w ? sv_x : w - 1; return;
    case 1: down(); return;                                                                                                   /* ESC D, and ESC M: one row up, which scrolls at the top */
    case 2: vt_keep(); vt = 1; cx = x; if (cy == vtop() + rt) { if (!alt && !rb && END < vtop() + rows_() - 1) reach(END + 1); part_scroll(cy, low_row(), -1); } else if (cy > vtop()) cy--; return;
    case 3: alt_screen(a); return; case 4: hid = a; return; case 5: rev = a; return;
    }
}
int term_alt(void) { return alt; }
/* the program has ended: the text goes on below all of it */
static void vt_end(void) { if (alt) alt_screen(0); if (vt) { int e = END; while (e > 0 && !LEN(e) && !LEN(e - 1)) e--; cy = e; cx = LEN(cy); } bot = vt = alt = rt = rb = hid = rev = far = 0; }
