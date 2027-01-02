/* Smooth letters: they come from an outline font (JetBrains Mono, or one of your own) and are drawn once for each size, as a cell with 0 to 255 for every pixel:
 * how much of it the letter covers. screen.c mixes the two colours with that. Lines, corners and blocks are drawn here, so that they meet at every size, and the
 * corners are round. What the font does not have comes from the pixel letters, which are also what the boot manager and safe mode use. */
#include "kernel.h"
#define FONT "/system/fonts/JetBrainsMono-Medium.ttf"
int mono_load(const u8 *data, int n), mono_draw(int c, int w, int h, u8 *o); void pixel_cell(int ch, u8 *o), pane_forget(void), scan_use(void); extern int scan_wish;
enum { SIZES = 12, SIGNS = 0x2800 };
static struct { int w, h; u8 *g[SIGNS]; } *set[SIZES]; static u8 *data; static int on; static char want[300] = "smooth";

/* how much of a pixel lies inside a line that is t wide and d away from its middle */
static int cover(float d, float t) { float c = t / 2 + .5f - (d < 0 ? -d : d); return c <= 0 ? 0 : c >= 1 ? 255 : (int)(c * 255); }
static void area(u8 *o, int w, int h, int x0, int y0, int x1, int y1, int v) { int x, y; for (y = y0 < 0 ? 0 : y0; y < y1 && y < h; y++) for (x = x0 < 0 ? 0 : x0; x < x1 && x < w; x++) o[y * w + x] = v; }
static void stroke(u8 *o, int w, int h, float ax, float ay, float bx, float by, float t) {
    int x, y; float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy; for (y = 0; y < h; y++) for (x = 0; x < w; x++) { float px = x + .5f - ax, py = y + .5f - ay, k = l > 0 ? (px * dx + py * dy) / l : 0; int v; k = k < 0 ? 0 : k > 1 ? 1 : k; px -= k * dx; py -= k * dy; v = cover((float)sqrt(px * px + py * py), t); if (v > o[y * w + x]) o[y * w + x] = v; }
}
/* the lines of frames: which sides of the cell they go to. 1 up, 2 right, 4 down, 8 left */
static int ways(int c) {
    static const struct { u16 c; u8 w; } l[] = { { 0x2500, 10 }, { 0x2502, 5 }, { 0x250C, 6 }, { 0x2510, 12 }, { 0x2514, 3 }, { 0x2518, 9 }, { 0x256D, 6 }, { 0x256E, 12 }, { 0x2570, 3 }, { 0x256F, 9 }, { 0x251C, 7 }, { 0x2524, 13 }, { 0x252C, 14 }, { 0x2534, 11 }, { 0x253C, 15 } };
    int i; for (i = 0; i < (int)(sizeof l / sizeof *l); i++) if (l[i].c == c) return l[i].w; return 0;
}
int letters_line(int h) { return h < 28 ? 1 : h < 44 ? 2 : 3; }
static int lines(int c, int w, int h, u8 *o) {
    int k = ways(c), t = letters_line(h), x0 = (w - t) / 2, y0 = (h - t) / 2, x, y; if (!k) return 0; memset(o, 0, w * h);
    if (k == 6 || k == 12 || k == 3 || k == 9) {                     /* a corner: a quarter of a circle, and the rest of the longer side */
        int right = k & 2, down = k & 4; float cx = x0 + t / 2.f, cy = y0 + t / 2.f, r = right ? w - cx : cx, mx = right ? cx + r : cx - r, my = down ? cy + r : cy - r;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) { float px = x + .5f, py = y + .5f, dx = px - mx, dy = py - my; if (down ? py > my : py < my) { if (x >= x0 && x < x0 + t) o[y * w + x] = 255; } else if (right ? px <= mx : px >= mx) o[y * w + x] = cover((float)sqrt(dx * dx + dy * dy) - r, t); }
        return 1;
    }
    if (k & 1) area(o, w, h, x0, 0, x0 + t, y0 + t, 255); if (k & 4) area(o, w, h, x0, y0, x0 + t, h, 255); if (k & 8) area(o, w, h, 0, y0, x0 + t, y0 + t, 255); if (k & 2) area(o, w, h, x0, y0, w, y0 + t, 255); return 1;
}
static int blocks(int c, int w, int h, u8 *o) {
    if (c < 0x2580 || c > 0x2593) return 0; memset(o, 0, w * h);
    if (c == 0x2580) area(o, w, h, 0, 0, w, h / 2, 255); else if (c <= 0x2588) area(o, w, h, 0, h - (h * (c - 0x2580) + 4) / 8, w, h, 255); else if (c <= 0x258F) area(o, w, h, 0, 0, (w * (0x2590 - c) + 4) / 8, h, 255); else if (c == 0x2590) area(o, w, h, w / 2, 0, w, h, 255);
    else area(o, w, h, 0, 0, w, h, (c - 0x2590) * 64); return 1;
}
static int signs(int c, int w, int h, u8 *o) {
    float t = w / 9.f, m = w / 2.f, s = h * .17f, l = w * .22f, r = w * .78f, a = h * .345f, b = h * .655f; if (c != 0x16D2) return 0; if (t < 1.1f) t = 1.1f; memset(o, 0, w * h);      /* Bluetooth */
    stroke(o, w, h, m, s, m, h - s, t); stroke(o, w, h, m, s, r, a, t); stroke(o, w, h, r, a, l, b, t); stroke(o, w, h, m, h - s, r, b, t); stroke(o, w, h, r, b, l, a, t); return 1;
}
/* the cell of a letter in the size that the screen has now; 0: use the pixel letters. Only the main core draws new ones: the helpers find them there (letters_ready) */
u8 *letter(int c) {
    int i, w = sys.fw, h = sys.fh; u8 *o; if (!on || c >= SIGNS) return 0; for (i = 0; i < SIZES && set[i] && set[i]->h != h; i++); if (i == SIZES) return 0; if (set[i] && (o = set[i]->g[c])) return o; if (thread_id()) return 0;
    if (!set[i]) { if (!(set[i] = calloc(1, sizeof *set[i]))) return 0; set[i]->w = w; set[i]->h = h; } if (!(o = malloc(w * h + 16))) return 0;
    if (!lines(c, w, h, o) && !blocks(c, w, h, o) && !signs(c, w, h, o) && !mono_draw(c, w, h, o)) pixel_cell(c, o); return set[i]->g[c] = o;
}
int letters_on(void) { return on; }
static void forget(void) { int i, k; for (i = 0; i < SIZES; i++) if (set[i]) { for (k = 0; k < SIGNS; k++) free(set[i]->g[k]); free(set[i]); set[i] = 0; } }
/* what: smooth, pixel, or a font file. 0: that is no font for this */
int letters_use(const char *what) {
    char p[512]; u8 *d = 0; size_t n; int own = strcmp(what, "smooth") && strcmp(what, "pixel");
    if (own) abs_path(p, what); if (strcmp(what, "pixel")) { if (!(d = (u8 *)read_file(own ? p : FONT, &n)) || !mono_load(d, (int)n)) { free(d); return 0; } }
    if (d || !on) { free(data); data = d; } on = d != 0; forget(); snprintf(want, sizeof want, "%s", own ? p : what); scan_use(); pane_forget(); invalidate(); return 1;
}
const char *letters_word(void) { return want; }
void letters_load(const char *what) { if (!letters_use(what && *what ? what : "smooth") && !letters_use("smooth")) klog("letters: %s is not there, so they are made of pixels\n", FONT); }
int c_letters(int c, char **v) {
    if (c < 2) { printf("The letters are " T_HI "%s" T_TEXT ".\nletters smooth | pixel | <font.ttf>   smooth ones, those of an old terminal, or a font of your own with letters of the same width\n", want); return 0; }
    if (!letters_use(v[1])) { printf(T_BAD "%s is not a font that sildenOS can use" T_TEXT " (TrueType, .ttf)\n", v[1]); return 1; } settings_save(); return 0;
}
int bar_mid;                                                       /* what stands in the top bar stays in the middle of a wide screen (ui.wren) */
int c_topbar(int c, char **v) { if (c < 2 || (strcmp(v[1], "centered") && strcmp(v[1], "edges"))) { printf("topbar centered | edges   where the top bar of a wide screen has what stands in it. Now: %s\n", bar_mid ? "centered" : "edges"); return c > 1; } bar_mid = *v[1] == 'c'; settings_save(); invalidate(); redraw(); return 0; }
int c_scanlines(int c, char **v) {
    if (c < 2 || (strcmp(v[1], "on") && strcmp(v[1], "off"))) { printf("scanlines on | off   the dark lines of an old screen. Now: %s\n", scan_wish ? "on" : "off"); return c > 1; } scan_wish = v[1][1] == 'n'; scan_use(); invalidate(); settings_save(); return 0;
}
