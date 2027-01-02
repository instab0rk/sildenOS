/* Pictures in a terminal (src/kernel/termpic.c with term's vt.h and vtseq.h), on the PC that builds: what Claude Code sends, in pieces of any size, the cells that come of it, and the pixels. tests/host/termpic_test.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "termpic.h"
typedef struct { u16 ch; u8 fg, pad; } TC;
#define LINES 4000
#define MAXC 400
enum { TEXT = 2 }; static TC buf[LINES * MAXC]; static u16 len[LINES]; static u8 cont[LINES]; static int cy, cx, fg = TEXT, W = 40, H = 12, in_seq;
#define C_TEXT TEXT
#define L(y) (buf + ((y) % LINES) * MAXC)
#define LEN(y) len[(y) % LINES]
static int width(void) { return W; } static int rows_(void) { return H; } static void term_clear(void);
#include "../../src/kernel/vt.h"
static void term_clear(void) { memset(len, 0, sizeof len); memset(cont, 0, sizeof cont); cy = cx = bot = 0; }
static void term_where(int *y, int *x) { *y = cy + 1; *x = cx + 1; }
static int next_(const char **s) { const u8 *p = (const u8 *)*s; int c = *p++, n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (n) c &= 0x3F >> n; while (n-- && *p) c = c << 6 | (*p++ & 63); *s = (const char *)p; return c; }
static void con_write(const char *s, int n) { char t[2000]; const char *p = t; memcpy(t, s, n); t[n] = 0; while (p < t + n) { if (in_seq) { in_seq = 0; fg = *p++ - 'a'; } else if (*p == 1) in_seq = 1, p++; else putch(next_(&p)); } }
static char said[9000]; static int nsaid; static void typed(const char *s, int n) { memcpy(said + nsaid, s, n); nsaid += n; said[nsaid] = 0; }
static void vt_mode(int n, int on) {} static u8 seq[64]; static int nseq, marks_; static u32 pen_;
#define VT_NAME "\033P>|kitty(test)\033\\"
static char *g; static size_t ng, cg; static u64 who = 7;
static u8 *file_(const char *p, size_t most, size_t *n) { FILE *f = fopen(p, "rb"); u8 *b; if (!f) return 0; b = malloc(most > 1 << 20 ? 1 << 20 : most); *n = fread(b, 1, 1 << 20, f); fclose(f); return b; }
void term_pic(int code); void term_pic_at(int n, int v);
static void gfx_cell(void) { term_pic(pic_code(who, pen_)); }
static void gfx_byte(int c) { if (ng + 2 > cg) g = realloc(g, cg = cg * 2 + 4096); g[ng++] = (char)c; }
static void gfx_end(void) { char o[200]; int k; size_t n = ng; if (n > 1 && g[0] == 'G') { n--; if (g[n - 1] == 27) n--; if ((k = pic_says(who, g + 1, n - 1, file_, o, sizeof o)) > 0) typed(o, k); } ng = 0; }
static void vt_pixels(int w, int *a, int *b) { *a = w == 16 ? 10 : w == 14 ? 400 : 40; *b = w == 16 ? 20 : w == 14 ? 240 : 12; }
#include "../../src/kernel/vtseq.h"
@TERM@
static int bad; static void is(const char *what, int ok) { printf("%s %s\n", ok ? "ok  " : "BAD ", what); bad += !ok; }
static void fresh(void) { term_clear(); nsaid = 0; said[0] = 0; vt = alt = 0; }
static void feed(const char *s, size_t n, size_t piece) { size_t i, k; for (i = 0; i < n; i += k) { k = n - i < piece ? n - i : piece; shown((const u8 *)s + i, (u32)k); } }
static void f(const char *s) { feed(s, strlen(s), 3); }
#define PH "\xF4\x8E\xBB\xAE"
#define R0 "\xCC\x85"
#define R1 "\xCC\x8D"
int main(int c, char **v) {
    static char rec[1 << 20]; int per = c > 2 ? atoi(v[2]) : 8; size_t n; FILE *r; int i, x, y, k, code; u32 px[200], *q = px; extern int fake_runs; char t[300]; size_t sizes[] = { 1, 7, 4096 };
    if (c > 1 && (r = fopen(v[1], "rb"))) { n = fread(rec, 1, sizeof rec, r); fclose(r); W = 160; H = 50; for (i = 0; i < 3; i++) { int cells_ = 0, good = 1, first = 0; fresh(); who = 100 + i; feed(rec, n, sizes[i]);
            for (y = 0; y <= END; y++) for (x = 0; x < LEN(y); x++) if (IS_PIC(L(y)[x].ch)) { TC *t = L(y) + x; if (!cells_) first = t->ch; if (t->ch != first || t->pad != cells_ % per || t->fg != cells_ / per) good = 0; cells_++; } sprintf(t, "what Claude Code sent, in pieces of %d: %d cells, in order", (int)sizes[i], cells_); is(t, cells_ >= 24 && cells_ % 24 == 0 && good); is("  its questions are answered", strstr(said, "_Gi=31;OK") && strstr(said, ";OK")); if (first) { int lit = 0; for (k = 0; k < 2; k++) { for (y = 0; y <= END; y++) for (x = 0; x < LEN(y); x++) if (L(y)[x].ch == first) lit += pic_cell(px, 10, first, L(y)[x].fg, L(y)[x].pad); termpic_tick(); termpic_tick(); } is("  and every cell has its pixels", lit == cells_); } } W = 40; H = 12; }
    who = 7; fresh(); f("\033_Ga=q,i=31,s=1,v=1,f=24,t=d;AAAA\033\\"); is("a question: yes", !strcmp(said, "\033_Gi=31;OK\033\\")); fresh(); f("\033_Ga=q,i=5,s=2,v=2,f=32,t=d;AAAA\033\\"); is("too short: no", strstr(said, "ENODATA") != 0); fresh(); f("\033_Ga=q,i=5,t=f,f=100;L25vd2hlcmU=\033\\"); is("no such file: no", strstr(said, "EBADF") != 0); fresh(); f("\033_Ga=q,i=5,t=s,f=32,s=1,v=1;L3g=\033\\"); is("shared memory: no", strstr(said, "ENOTSUPP") != 0);
    fresh(); f("\033_Ga=q,i=3,e=T,U=1,C=1\033\\"); is("what is known: cells of letters", !strcmp(said, "\033_Gi=3,e=T,U=1;OK\033\\")); fresh(); f("\033[16t\033[>0q"); is("the size of a cell, and the name", !strcmp(said, "\033[6;20;10t\033P>|kitty(test)\033\\"));
    /* 2 x 1 pixels: red, and half green. In two pieces */
    fresh(); f("\033_Ga=T,U=1,q=2,i=258,f=32,s=2,v=1,c=2,r=1,m=1;/wAA\033\\"); f("\033_Gm=0;/wD/AIA=\033\\"); is("in pieces, and quiet", !nsaid); f("x\033[38;2;0;1;2m" PH R0 R0 PH "\033[39my"); is("two cells between letters", L(0)[0].ch == 'x' && L(0)[3].ch == 'y' && LEN(0) == 4 && IS_PIC(L(0)[1].ch) && L(0)[2].ch == L(0)[1].ch && !L(0)[1].pad && L(0)[2].pad == 1); code = L(0)[1].ch;
    is("no pixels yet, and then", !pic_cell(px, 10, code, 0, 0)); termpic_tick(); termpic_tick(); k = pic_cell(px, 10, code, 0, 0); is("  red", k && px[105] == 0xff0000); pic_cell(px, 10, code, 0, 1); is("  half green on what is behind it", px[105] == 0x088807 + 0 || ((px[105] >> 8 & 255) > 0x80 && (px[105] >> 8 & 255) < 0x95)); is("  a cell outside", !pic_cell(px, 10, code, 1, 0) && !pic_cell(px, 10, code, 0, 2));
    f("\n\033[38;5;9m" PH R1 "a" PH R1 R1 "\033[m" PH); is("only a row, both, and another number", L(1)[0].fg == 1 && !L(1)[0].pad && L(1)[1].ch == 'a' && L(1)[2].fg == 1 && L(1)[2].pad == 1 && L(1)[3].ch != L(1)[2].ch); f("\n\033[38;5;9m" PH R0 R0 "\xCC\x8E"); is("the fourth byte of the number", IS_PIC(L(2)[0].ch) && L(2)[0].ch != L(1)[0].ch);
    f("\ne\xCC\x81z"); is("signs on letters stay as they were", L(3)[0].ch == 'e' && L(3)[1].ch == 'z'); f("\033_Ga=d,d=i,i=258\033\\"); is("taken away", !pic_cell(px, 10, code, 0, 0));
    f("\033_Ga=p,U=1,i=258\033\\"); is("placed, but it is gone", strstr(said, "ENOENT") != 0); fresh(); who = 8; f("\033_Ga=T,U=1,q=1,i=258,f=32,s=1,v=1,c=1,r=1;AAD//w==\033\\\033[38;2;0;1;2m" PH); is("another program's number is another picture", L(0)[0].ch != code);
    { fresh(); who = 9; f("\033_Ga=T,U=1,q=2,i=5,f=24,s=1,v=1,c=1,r=1;/wAA\033\\\033[38;5;5m" PH R0 R0); code = L(0)[0].ch; pic_cell(px, 10, code, 0, 0); termpic_tick(); termpic_tick(); is("something that moves: the first picture", pic_cell(px, 10, code, 0, 0) && px[105] == 0xff0000);
      f("\033_Ga=T,U=1,q=2,i=5,f=24,s=1,v=1,c=1,r=1;AP8A\033\\"); is("  it stays until the second one is ready", pic_cell(px, 10, code, 0, 0) && px[105] == 0xff0000); termpic_tick(); f("\033_Ga=T,U=1,q=2,i=5,f=24,s=1,v=1,c=1,r=1;AAD/\033\\"); termpic_tick(); is("  the second one", pic_cell(px, 10, code, 0, 0) && px[105] == 0x00ff00); termpic_tick(); termpic_tick(); is("  and the third, which came meanwhile", pic_cell(px, 10, code, 0, 0) && px[105] == 0x0000ff); who = 8; fresh(); f("\033_Ga=T,U=1,q=1,i=258,f=32,s=1,v=1,c=1,r=1;AAD//w==\033\\\033[38;2;0;1;2m" PH); }
    { fresh(); who = 20; f("\033_Ga=T,U=1,q=2,i=4,f=24,s=2,v=1,c=1,r=1,m=1;/wAA\033\\"); who = 21; f("\033_Ga=T,U=1,q=2,i=4,f=24,s=2,v=1,c=1,r=1,m=1;AP8A\033\\"); who = 22; f("\033_Ga=d,d=i,i=9\033\\"); who = 20; f("\033_Gm=0;/wAA\033\\\033[38;5;4m" PH R0 R0); who = 21; f("\033_Gm=0;AP8A\033\\\033[38;5;4m" PH R0 R0);
      k = L(0)[0].ch; code = L(0)[1].ch; pic_cell(px, 10, k, 0, 0); pic_cell(px, 10, code, 0, 0); for (i = 0; i < 4; i++) termpic_tick(); is("two programs send pieces at the same time: the first", pic_cell(px, 10, k, 0, 0) && px[105] == 0xff0000); is("  and the second", pic_cell(px, 10, code, 0, 0) && px[105] == 0x00ff00); who = 8; fresh(); f("\033_Ga=T,U=1,q=1,i=258,f=32,s=1,v=1,c=1,r=1;AAD//w==\033\\\033[38;2;0;1;2m" PH); }
    { int first = L(0)[0].ch; for (i = 0; i < 200; i++) { sprintf(t, "\033_Ga=T,U=1,q=1,i=%d,f=32,s=1,v=1,c=1,r=1;AAD//w==\033\\", 1000 + i); f(t); } termpic_tick(); is("200 more: the first ones go, and no cell shows a wrong one", !pic_cell(px, 10, first, 0, 0)); pic_cell(px, 10, pic_code(8, 1199), 0, 0); termpic_tick(); termpic_tick(); is("  the last one is there", pic_cell(px, 10, pic_code(8, 1199), 0, 0) && (px[105] & 0xff) == 0xff); }
    fresh(); for (i = 0; i < 30000; i++) { static const char z[] = "\033_Gaqtdfi=;,m1/+A[]\\\007\xF4\x8E\xBB\xAE\xCC\x85x38;5;2m"; char b = z[(i * 7919u + i / 13) % (sizeof z - 1)]; shown((u8 *)&b, 1); } is("30000 random bytes", 1);
    printf(bad ? "%d WRONG\n" : "all ok\n", bad); return bad != 0;
}
