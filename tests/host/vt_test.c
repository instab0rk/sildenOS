/* The terminal for programs that move about in it (src/kernel/vt.h, vtseq.h), on the PC that builds: reads what a program writes, and prints the rows it shows, the cursor and the answers. tests/host/vt_test.py compares that with another terminal.
 *     vt_test <columns> <rows> < text        */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef struct { u16 ch; u8 fg, pad; } TC;
#define LINES 4000
#define MAXC 400
enum { C_TEXT = 2 }; static TC buf[LINES * MAXC]; static u16 len[LINES]; static u8 cont[LINES]; static int cy, cx, fg = C_TEXT, W, H, in_seq;
#define L(y) (buf + ((y) % LINES) * MAXC)
#define LEN(y) len[(y) % LINES]
static int width(void) { return W; } static int rows_(void) { return H; }
static void term_clear(void);
#include "../../src/kernel/vt.h"
static void term_clear(void) { memset(len, 0, sizeof len); memset(cont, 0, sizeof cont); cy = cx = bot = 0; }
static void term_where(int *y, int *x) { vt_keep(); *y = cy - vtop() + 1; *x = cx >= width() ? width() : cx + 1; }
static int utf8_next(const char **s) { const u8 *p = (const u8 *)*s; int c = *p++, n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (n) c &= 0x3F >> n; while (n-- && *p) c = c << 6 | (*p++ & 63); *s = (const char *)p; return c; }
static void con_write(const char *s, int n) { char t[2000]; const char *p = t; memcpy(t, s, n); t[n] = 0; while (p < t + n) { if (in_seq) { in_seq = 0; fg = *p++ - 'a'; } else if (*p == 1) in_seq = 1, p++; else putch(utf8_next(&p)); } }
static char said[4000]; static int nsaid; static void typed(const char *s, int n) { if (nsaid + n < 4000) memcpy(said + nsaid, s, n), nsaid += n; }
static void vt_mode(int n, int on) {}
static u8 seq[64]; static int nseq, marks_; static u32 pen_;
#define VT_NAME ""
static void gfx_cell(void) {} static void gfx_byte(int c) {} static void gfx_end(void) {} static int pic_mark(int c) { return -1; } static void term_pic_at(int n, int v) {} static void vt_pixels(int w, int *a, int *b) { *a = *b = 0; }      /* pictures: termpic_test.sh */
#include "../../src/kernel/vtseq.h"
int main(int c, char **v) {
    static u8 in[1 << 20]; int n, i, x, y, t, piece = c > 3 ? atoi(v[3]) : 1 << 20; W = atoi(v[1]); H = atoi(v[2]); n = fread(in, 1, sizeof in, stdin); for (i = 0; i < n; ) { int k = n - i < piece ? n - i : piece; shown(in + i, k); i += k; }
    vt_keep(); t = vtop(); for (y = t; y < t + H; y++) { for (x = 0; x < W; x++) { int ch = y <= END && x < LEN(y) ? L(y)[x].ch : ' '; char b[4]; if (ch < 128) putchar(ch); else if (ch < 2048) printf("%c%c", 0xC0 | ch >> 6, 0x80 | (ch & 63)); else printf("%c%c%c", 0xE0 | ch >> 12, 0x80 | (ch >> 6 & 63), 0x80 | (ch & 63)); } putchar('\n'); }
    printf("%d %d\n", cy - t, cx >= W ? W - 1 : cx); for (i = 0; i < nsaid; i++) printf("%02x", (u8)said[i]); putchar('\n'); return 0;
}
