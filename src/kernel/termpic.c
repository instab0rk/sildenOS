/* Pictures in a terminal, in kitty's way (sw.kovidgoyal.net/kitty/graphics-protocol), as far as Claude Code and others need it: a program says ESC _ G ... with a picture or the name of its file, and how many cells it
 * covers. Then it writes U+10EEEE for each of these cells, in a colour that is the picture's number, with small signs above it for the row and the column. So the picture moves with the text, and nobody has to follow it.
 * A cell of it has one of the codes PIC0 to PIC1 here, which no letter has; its two colours are the row and the column. vtseq.h finds the sequences, term.c puts the cells, screen.c asks pic_cell() for their pixels.
 * Not here: pictures without such cells (nobody would move them), animations, shared memory. Test: tests/host/termpic_test.sh */
#include "kernel.h"
#include "termpic.h"
#define NPIC 64
#define MOST (32 << 20)                                                       /* bytes of one picture, and of what comes in pieces */
#define ALL (128u << 20)                                                      /* of all of them together; then the one that was not seen for the longest time goes */
int image_fit(const u8 *d, int n, int w, int h, u32 back, u32 *o, int *iw, int *ih);
typedef struct { u32 id; u64 who; int code, fmt, sw, sh, cols, rows, pw, ph, fw, fh, bad, want, bar; u32 ver; u32 back, *px; u8 *src; size_t n; u64 used; } Pic;      /* who: the program it belongs to. fmt: 100 a file of its own kind, 24 and 32 bare pixels. px: made for cells of fw x fh */
static Pic pics[NPIC]; static int codes; static u64 uses;
static struct { u32 ver; int code, fmt, n, sw, sh, w, h, fw, fh; u8 *src; u32 *px, back; } J; static int job = -1;      /* what the other thread works on: its own copy, for the picture may go meanwhile */
typedef struct { u64 who, used; char key[200]; u8 *b; size_t n, cap; } Part; static Part parts[6];      /* those that come in pieces: one for each program, for several may send at the same time */
static Part *part_of(u64 who) { int i, k = 0; for (i = 0; i < 6; i++) if (parts[i].b && parts[i].who == who) { k = i; goto got; } for (i = 0; i < 6; i++) if (!parts[i].b) { k = i; goto got; } for (i = 1; i < 6; i++) if (parts[i].used < parts[k].used) k = i; free(parts[k].b); memset(&parts[k], 0, sizeof parts[k]); got: parts[k].used = ++uses; return &parts[k]; }

static const u32 marks[] = { 0x305, 0x30D, 0x30E, 0x310, 0x312, 0x33D, 0x33E, 0x33F, 0x346, 0x34A, 0x34B, 0x34C, 0x350, 0x351, 0x352, 0x357, 0x35B, 0x363, 0x364, 0x365, 0x366, 0x367, 0x368, 0x369, 0x36A, 0x36B, 0x36C, 0x36D, 0x36E, 0x36F, 0x483, 0x484, 0x485, 0x486, 0x487, 0x592, 0x593, 0x594, 0x595, 0x597, 0x598, 0x599, 0x59C, 0x59D, 0x59E, 0x59F, 0x5A0, 0x5A1, 0x5A8, 0x5A9, 0x5AB, 0x5AC, 0x5AF, 0x5C4, 0x610, 0x611, 0x612, 0x613, 0x614, 0x615, 0x616, 0x617, 0x657, 0x658, 0x659, 0x65A, 0x65B, 0x65D, 0x65E, 0x6D6, 0x6D7, 0x6D8, 0x6D9, 0x6DA, 0x6DB, 0x6DC, 0x6DF, 0x6E0, 0x6E1, 0x6E2, 0x6E4, 0x6E7, 0x6E8, 0x6EB, 0x6EC, 0x730, 0x732, 0x733, 0x735, 0x736, 0x73A, 0x73D, 0x73F, 0x740, 0x741, 0x743, 0x745, 0x747, 0x749, 0x74A, 0x7EB, 0x7EC, 0x7ED, 0x7EE, 0x7EF, 0x7F0, 0x7F1, 0x7F3, 0x816, 0x817, 0x818, 0x819, 0x81B, 0x81C, 0x81D, 0x81E, 0x81F, 0x820, 0x821, 0x822, 0x823, 0x825, 0x826, 0x827, 0x829, 0x82A, 0x82B, 0x82C, 0x82D, 0x951, 0x953, 0x954, 0xF82, 0xF83, 0xF86, 0xF87, 0x135D, 0x135E, 0x135F, 0x17DD, 0x193A, 0x1A17, 0x1A75, 0x1A76, 0x1A77, 0x1A78, 0x1A79, 0x1A7A, 0x1A7B, 0x1A7C, 0x1B6B, 0x1B6D, 0x1B6E, 0x1B6F, 0x1B70, 0x1B71, 0x1B72, 0x1B73, 0x1CD0, 0x1CD1, 0x1CD2, 0x1CDA, 0x1CDB, 0x1CE0, 0x1DC0, 0x1DC1, 0x1DC3, 0x1DC4, 0x1DC5, 0x1DC6, 0x1DC7, 0x1DC8, 0x1DC9, 0x1DCB, 0x1DCC, 0x1DD1, 0x1DD2, 0x1DD3, 0x1DD4, 0x1DD5, 0x1DD6, 0x1DD7, 0x1DD8, 0x1DD9, 0x1DDA, 0x1DDB, 0x1DDC, 0x1DDD, 0x1DDE, 0x1DDF, 0x1DE0, 0x1DE1, 0x1DE2, 0x1DE3, 0x1DE4, 0x1DE5, 0x1DE6, 0x1DFE, 0x20D0, 0x20D1, 0x20D4, 0x20D5, 0x20D6, 0x20D7, 0x20DB, 0x20DC, 0x20E1, 0x20E7, 0x20E9, 0x20F0, 0x2CEF, 0x2CF0, 0x2CF1, 0x2DE0, 0x2DE1, 0x2DE2, 0x2DE3, 0x2DE4, 0x2DE5, 0x2DE6, 0x2DE7, 0x2DE8, 0x2DE9, 0x2DEA, 0x2DEB, 0x2DEC, 0x2DED, 0x2DEE, 0x2DEF, 0x2DF0, 0x2DF1, 0x2DF2, 0x2DF3, 0x2DF4, 0x2DF5, 0x2DF6, 0x2DF7, 0x2DF8, 0x2DF9, 0x2DFA, 0x2DFB, 0x2DFC, 0x2DFD, 0x2DFE, 0x2DFF, 0xA66F, 0xA67C, 0xA67D, 0xA6F0, 0xA6F1, 0xA8E0, 0xA8E1, 0xA8E2, 0xA8E3, 0xA8E4, 0xA8E5, 0xA8E6, 0xA8E7, 0xA8E8, 0xA8E9, 0xA8EA, 0xA8EB, 0xA8EC, 0xA8ED, 0xA8EE, 0xA8EF, 0xA8F0, 0xA8F1, 0xAAB0, 0xAAB2, 0xAAB3, 0xAAB7, 0xAAB8, 0xAABE, 0xAABF, 0xAAC1, 0xFE20, 0xFE21, 0xFE22, 0xFE23, 0xFE24, 0xFE25, 0xFE26, 0x10A0F, 0x10A38, 0x1D185, 0x1D186, 0x1D187, 0x1D188, 0x1D189, 0x1D1AA, 0x1D1AB, 0x1D1AC, 0x1D1AD, 0x1D242, 0x1D243, 0x1D244 };      /* kitty's rowcolumn-diacritics.txt: the first one is 0 */
int pic_mark(u32 c) { int a = 0, b = (int)(sizeof marks / sizeof *marks) - 1; while (a <= b) { int m = (a + b) / 2; if (marks[m] == c) return m; if (marks[m] < c) a = m + 1; else b = m - 1; } return -1; }

static void empty(Pic *p) { free(p->px); free(p->src); p->px = 0; p->src = 0; p->n = 0; p->bad = p->want = 0; }
static size_t weight(Pic *p) { return p->n + (p->px ? (size_t)p->pw * p->ph * 4 : 0); }
static Pic *by_code(int c) { int i; for (i = 0; i < NPIC; i++) if (pics[i].code == c && c) return &pics[i]; return 0; }
static Pic *by_id(u64 who, u32 id) { int i; for (i = 0; i < NPIC; i++) if (pics[i].code && pics[i].id == id && pics[i].who == who) return &pics[i]; return 0; }
static Pic *oldest(Pic *not) { int i; Pic *o = 0; for (i = 0; i < NPIC; i++) if (&pics[i] != not && pics[i].code && (!o || pics[i].used < o->used)) o = &pics[i]; return o; }
static void lighten(Pic *keep) { size_t s; int i; Pic *o; for (;;) { for (s = i = 0; i < NPIC; i++) s += weight(&pics[i]); if (s <= ALL || !(o = oldest(keep))) return; empty(o); o->code = 0; } }
static Pic *make(u64 who, u32 id) {
    Pic *p = by_id(who, id); int i; if (p) return p; for (i = 0; i < NPIC && pics[i].code; i++); p = i < NPIC ? &pics[i] : oldest(0); empty(p); memset(p, 0, sizeof *p);
    do p->code = 0, i = PIC0 + codes++ % (PIC1 - PIC0 + 1); while (by_code(i)); p->code = i; p->id = id; p->who = who; p->used = ++uses; return p; }
/* the code for a cell of that picture. Cells may be written before the picture comes, so there is always one */
int pic_code(u64 who, u32 id) { return make(who, id)->code; }
/* The icon of a program for the top bar, one row high: who gives its file once (it is kept and freed here), and gets the code of its cells from then on, 0 when there is none or it cannot be shown */
#define ICON(n) (~0ULL - (n))
int pic_icon(int n, int cols) { Pic *p = by_id(ICON(n), 1); return p && p->src && !p->bad && p->cols == cols ? p->code : 0; }
void pic_icon_is(int n, int cols, u8 *d, size_t len) { Pic *p = make(ICON(n), 1); empty(p); p->src = d; p->n = len; p->fmt = 100; p->cols = cols; p->rows = 1; p->bar = p->want = 1; p->ver++; }
static u32 behind(Pic *p) { return theme_rgb(p && p->bar ? C_NODE : C_BACK); }
int pic_high(int code, int v) { Pic *p = by_code(code); return p && v ? pic_code(p->who, (p->id & 0xffffff) | (u32)v << 24) : code; }

/* bare pixels, s of them to a row, into the middle of w x h: each is the mean of what lies under it */
static void bare(const u8 *s, int per, int sw, int sh, int w, int h, u32 back, u32 *o) {
    int W = w, H = (int)((i64)sh * w / sw), x, y, i; if (H > h) H = h, W = (int)((i64)sw * h / sh); if (W < 1) W = 1; if (H < 1) H = 1; for (i = 0; i < w * h; i++) o[i] = back;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        int x0 = (int)((i64)x * sw / W), x1 = (int)((i64)(x + 1) * sw / W), y0 = (int)((i64)y * sh / H), y1 = (int)((i64)(y + 1) * sh / H), a, b; u64 r = 0, g = 0, l = 0, t = 0, n = 0; if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
        for (b = y0; b < y1; b++) { const u8 *p = s + ((size_t)b * sw + x0) * per; for (a = x0; a < x1; a++, p += per) { u32 k = per == 4 ? p[3] : 255; r += p[0] * k; g += p[1] * k; l += p[2] * k; t += k; n += 255; } }
        o[(size_t)(y + (h - H) / 2) * w + x + (w - W) / 2] = (u32)((r + (back >> 16 & 255) * (n - t)) / n) << 16 | (u32)((g + (back >> 8 & 255) * (n - t)) / n) << 8 | (u32)((l + (back & 255) * (n - t)) / n); } }
static int work(void *a) { int x, y; if (J.fmt == 100) return image_fit(J.src, J.n, J.w, J.h, J.back, J.px, &x, &y); bare(J.src, J.fmt / 8, J.sw, J.sh, J.w, J.h, J.back, J.px); return 1; }
void termpic_tick(void) {                                                     /* from getkey() */
    int i; Pic *p = 0; if (job >= 0) { int ok; if (!task_done(job)) return; ok = task_join(job) == 1; job = -1; p = by_code(J.code);
        if (p && p->cols * J.fw == J.w && p->rows * J.fh == J.h && p->src) { free(p->px); p->px = 0; if (p->ver == J.ver) p->want = 0; p->bad = !ok; if (ok) p->px = J.px, p->pw = J.w, p->ph = J.h, p->fw = J.fw, p->fh = J.fh, p->back = J.back, J.px = 0; lighten(p); invalidate(); redraw(); }
        free(J.px); free(J.src); J.px = 0; J.src = 0; return; }
    for (i = 0; i < NPIC && !(pics[i].code && pics[i].want && pics[i].src && !pics[i].bad); i++); if (i == NPIC) return; p = &pics[i]; p->want = 0;
    J.ver = p->ver; J.code = p->code; J.fmt = p->fmt; J.n = (int)p->n; J.sw = p->sw; J.sh = p->sh; J.fw = sys.fw; J.fh = sys.fh; J.w = p->cols * sys.fw; J.h = p->rows * sys.fh; J.back = behind(p); if ((size_t)J.w * J.h > 8 << 20) { p->bad = 1; return; }
    J.src = malloc(p->n); J.px = malloc((size_t)J.w * J.h * 4); if (J.src && J.px) { memcpy(J.src, p->src, p->n); if ((job = spawn(work, 0)) >= 0) return; } free(J.src); free(J.px); J.src = 0; J.px = 0; }
/* the pixels of one cell, w numbers to a row. 0: they are not there (yet) */
int pic_cell(u32 *d, int w, int code, int row, int col) {
    Pic *p = by_code(code); int x, y, fw = sys.fw, fh = sys.fh; u32 b = behind(p); if (p && p->src && row < p->rows && col < p->cols) { p->used = ++uses; if (!p->px || p->fw != fw || p->fh != fh || p->back != b) p->want = 1;
        if (p->px) { for (y = 0; y < fh; y++, d += w) { const u32 *s = p->px + (size_t)(row * p->fh + y * p->fh / fh) * p->pw + col * p->fw; if (p->fw == fw) memcpy(d, s, fw * 4); else for (x = 0; x < fw; x++) d[x] = s[x * p->fw / fw]; } return 1; } }
    for (y = 0; y < fh; y++, d += w) for (x = 0; x < fw; x++) d[x] = b; return 0; }

static u32 num(const char *k, char c, u32 no) { for (; *k; k++) { if (k[0] == c && k[1] == '=') { u32 v = 0; for (k += 2; *k >= '0' && *k <= '9'; k++) v = v * 10 + *k - '0'; return v; } while (*k && *k != ',') k++; if (!*k) break; } return no; }
static int sign(const char *k, char c, int no) { for (; *k; k++) { if (k[0] == c && k[1] == '=') return (u8)k[2]; while (*k && *k != ',') k++; if (!*k) break; } return no; }
/* in place. -1: that is not base64 */
static int plain(u8 *s, size_t n) { size_t i, o = 0; u32 v = 0; int b = 0; for (i = 0; i < n && s[i] != '='; i++) { int c = s[i], d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; if (d < 0) return -1; v = v << 6 | d; if ((b += 6) >= 8) b -= 8, s[o++] = (u8)(v >> b); } return (int)o; }
/* One whole sequence, without ESC _ G and its end; it may be changed. read: a file, as the program itself would see it (0: it cannot). What is to be answered goes to o, its length comes back */
int pic_says(u64 who, char *s, size_t n, u8 *(*read)(const char *path, size_t most, size_t *n), char *o, int cap) {
    char key[200], *e = memchr(s, ';', n); size_t k = e ? (size_t)(e - s) : n, m; u8 *d = (u8 *)(e ? e + 1 : s + n), *own = 0; int a, t, f, q, c; u32 id; const char *bad = 0; Pic *p; o[0] = 0; if (k >= sizeof key) return 0; memcpy(key, s, k); key[k] = 0; n = e ? n - k - 1 : 0;
    a = sign(key, 'a', 't'); id = num(key, 'i', 0); q = (int)num(key, 'q', 0);
    if (a == 'q' && sign(key, 'e', 0)) { if (!id) return 0; a = sign(key, 'e', 0); return snprintf(o, cap, a == 'T' || a == 'p' ? "\033_Gi=%u,e=%c%s;OK\033\\" : "\033_Gi=%u;OK\033\\", id, a, num(key, 'U', 0) ? ",U=1" : ""); }      /* what is known here, without a picture */
    Part *pa = part_of(who);
    if (a != 'q' && (pa->b || num(key, 'm', 0))) {                           /* in pieces: only the first one says what it is */
        int more = (int)num(key, 'm', 0), l = plain(d, n); if (!pa->b) { pa->who = who; strcpy(pa->key, key); pa->n = pa->cap = 0; } if (l < 0 || pa->n + l > MOST) { free(pa->b); memset(pa, 0, sizeof *pa); return 0; }
        if (pa->n + l + 1 > pa->cap) { u8 *b = realloc(pa->b, pa->cap = (pa->n + l) * 2 + 4096); if (!b) { free(pa->b); memset(pa, 0, sizeof *pa); return 0; } pa->b = b; } memcpy(pa->b + pa->n, d, l); pa->n += l; if (more) return 0;
        strcpy(key, pa->key); d = own = pa->b; n = pa->n; memset(pa, 0, sizeof *pa); a = sign(key, 'a', 't'); id = num(key, 'i', 0); q = (int)num(key, 'q', 0); }
    else if (a == 't' || a == 'T' || a == 'q') { int l = plain(d, n); if (l < 0) bad = "EINVAL:that is not base64"; else n = l; }
    t = sign(key, 't', 'd'); f = (int)num(key, 'f', 32);
    if (a == 'd') { c = sign(key, 'd', 'a'); if (c == 'a' || c == 'A') { for (c = 0; c < NPIC; c++) if (pics[c].code && pics[c].who == who) empty(&pics[c]); } else if ((c == 'i' || c == 'I') && (p = by_id(who, id))) empty(p); free(own); return 0; }
    if (a == 'p') { p = by_id(who, id); if (!p || !p->src) bad = "ENOENT:there is no such picture"; else if (!num(key, 'U', 0)) bad = "ENOTSUPP:only with U=1"; else { u32 x = num(key, 'c', 0), y = num(key, 'r', 0); if (x && y && x < 256 && y < 256) { if (p->cols != (int)x || p->rows != (int)y) free(p->px), p->px = 0; p->cols = x; p->rows = y; } invalidate(); } goto say; }
    if (a != 't' && a != 'T' && a != 'q') { bad = "ENOTSUPP:not known here"; goto say; } if (bad) goto say;
    if (t == 'f') { char path[3100]; if (n < 1 || n >= sizeof path) bad = "EINVAL:no name"; else { memcpy(path, d, n); path[n] = 0; free(own); own = 0; if (strlen(path) != n || path[0] != '/' || !(own = read(path, MOST, &m))) bad = "EBADF:this file cannot be read"; else d = own, n = m; } } else if (t != 'd') bad = "ENOTSUPP:only t=d and t=f"; if (bad) goto say;
    if (num(key, 'o', 0) || sign(key, 'o', 0)) bad = "ENOTSUPP:nothing compressed"; else if (f != 100) { u32 w = num(key, 's', 0), h = num(key, 'v', 0); if ((f != 24 && f != 32) || !w || !h || w > 8192 || h > 8192) bad = "EINVAL:what kind is that"; else if (n < (size_t)w * h * (f / 8)) bad = "ENODATA:too short"; else n = (size_t)w * h * (f / 8); } else if (n < 16) bad = "ENODATA:too short";
    if (bad || a == 'q' || !id) goto say;
    /* another one under the same number: the old one is seen until the new one is ready, so that a program can show something that moves */
    p = make(who, id); { u32 *was = p->px; p->px = 0; empty(p); p->px = was; p->want = was != 0; p->ver++; } if (!own) { if (!(own = malloc(n))) { bad = "ENOMEM:no memory"; goto say; } memcpy(own, d, n); } p->src = own; own = 0; p->n = n; p->fmt = f; p->sw = (int)num(key, 's', 0); p->sh = (int)num(key, 'v', 0); p->used = ++uses;
    if (a == 'T') { u32 x = num(key, 'c', 0), y = num(key, 'r', 0); if (!num(key, 'U', 0)) bad = "ENOTSUPP:only with U=1"; if (x && y && x < 256 && y < 256) { if (p->cols != (int)x || p->rows != (int)y) free(p->px), p->px = 0; p->cols = x, p->rows = y; } } lighten(p); invalidate();
say: free(own); if (!id || q > 1 || (!bad && q)) return 0; return snprintf(o, cap, "\033_Gi=%u;%s\033\\", id, bad ? bad : "OK"); }
