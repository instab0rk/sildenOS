/* The WEB tab's page: gets everything that a page needs, has it laid out and drawn by the engine in src/web, and does what
 * fingers, the mouse and the keyboard ask for. The frame around it, the address bar and the keys are in src/live/web.wren,
 * which uses this through the class Page.
 *
 * The visible part of the page is a picture in memory (V.px). Its rows form a ring, so scrolling only has to draw the strip
 * that comes in; flush() in screen.c takes the rows from page_row(). */
#include "net.h"
#include "http.h"
#include "../web/web.h"
#include "../web/js.h"
int same_site(const char *a, const char *b);
#define MAXJOB 400
enum { J_SHEET = 1, J_IMG, J_FONT };
enum { DO_PAINT = 1, DO_LAYOUT = 2, DO_STYLE = 4 };
typedef struct { HReq *q; int kind; void *what; } Job;
typedef struct Dec { Image *i; u8 *d; int n, id; struct Dec *next; } Dec;
typedef struct { char *url, *post; float at; int doc; } Past;                 /* at: how far down it was, in CSS pixels. doc: entries that a script made belong to one and the same page */
static struct {
    Page *p, *np; HReq *main; char *html; int nhtml; char url[2048], going[2048], *post; int reader, plain, hist, reload; float want_at;      /* np: the page that is on its way; p stays until it can be shown */
    Rect r; int w, h, sy, sx, top, frac, glide; u32 *px; float zoom; int todo; u64 at, html_at, done_at, t0, glided, scrolled;
    Job job[MAXJOB]; int nj; Dec *dec; int ndec, asked, came; u64 bytes; float seen_to; int hx, hy; char over[1024], msg[200]; int msgcol; int hops, hold;                                               /* hold: 1 stay at want_at, 2 at the place that the address names, until everything has come or somebody scrolls */
    Node *caret_of; int caret_on;
    Node *menu; int mx, my, mw, mh, mrow, msel, mtop, mrows; u32 *mpx;
    Past past[60]; int npast, ipast; int ms, sc_n, sc_us, alone;                                       /* alone: a script asked for the page that is coming, and nobody had clicked */
} V;

/* pagejs.c */
static void js_end(Page *p); static void js_begin(Page *p); static int js_live(void); static void js_halt(void); static int js_long(void); static void js_do(const char *type, Node *n, const char *init, int x, int y, Key *k); static int js_turn(u64 t); static void js_over(int x, int y); static void js_picture(Image *im); int js_switch(int on); static void caret_to(Node *n, int x, int y);
static int fonts_ok = -1; static int webtab = -1;

/* ---------------------------------------------------------------- letters */
static const char *fdir[] = { "/system/fonts", 0 };
int page_fonts(void) {
    static const char *fam[] = { "Sans", "Serif", "Mono" }, *st[] = { "Regular", "Bold", "Italic", "BoldItalic" }; int i, j; char p[128]; size_t n; u8 *d; if (fonts_ok >= 0) return fonts_ok; fonts_ok = 0;
    for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) { snprintf(p, sizeof p, "%s/Liberation%s-%s.ttf", fdir[0], fam[i], st[j]); if ((d = (u8 *)read_file(p, &n)) && font_load(i, j & 1, j >> 1, d, (int)n) && !i && !j) fonts_ok = 1; }
    if ((d = (u8 *)read_file("/system/fonts/DejaVuSans.ttf", &n))) font_load(F_SYMBOLS, 0, 0, d, (int)n); if ((d = (u8 *)read_file("/system/fonts/brotli.dict", &n)) && n == 123808) brotli_dictionary(d); return fonts_ok;
}

/* ---------------------------------------------------------------- the picture of the page */
static int maxy(void) { int m = V.p ? (int)(V.p->height * V.p->zoom + .99f) - V.h : 0; return m > 0 ? m : 0; }
static int maxx(void) { int m = V.p ? (int)(V.p->width * V.p->zoom + .5f) - V.w : 0; return m > 2 ? m : 0; }
/* The page's own size: uz times that of the text around it. While two fingers go apart or together, a picture of the page is
 * stretched around the place between them; when they let go it is laid out for the new size, with that place where it was. */
static float uz = 1; static struct { u32 *px; int ax, ay, sig; double k; } Z;
int linux_tab(void); u32 *fox_row(int y);
int firefox_tab(void), fox_wide(void); int page_wide(void) { return firefox_tab() ? fox_wide() : V.w; } u32 *page_row(int y) { if (firefox_tab()) return fox_row(y); if (!V.px || !V.p || y < 0 || y >= V.h) return 0; y += V.top; if (y >= V.h) y -= V.h; return V.px + (u64)y * V.w; }
static void strip(int x0, int y0, int x1, int y1) {                   /* draws this part of the window anew */
    if (Z.px) return;
    Canvas c; int cut = V.h - V.top, k; if (!V.p || !V.px) return; if (y0 < 0) y0 = 0; if (y1 > V.h) y1 = V.h; if (x0 < 0) x0 = 0; if (x1 > V.w) x1 = V.w; if (y0 >= y1 || x0 >= x1) return;
    for (k = 0; k < 2; k++) { c.w = c.stride = V.w; c.h = V.h; c.ox = (float)V.sx; c.oy = (float)V.sy; c.x0 = x0; c.x1 = x1; c.y0 = k ? y0 > cut ? y0 : cut : y0; c.y1 = k ? y1 : y1 < cut ? y1 : cut; c.px = V.px + (i64)(k ? V.top - V.h : V.top) * V.w; if (c.y0 < c.y1) paint(V.p, &c); }
    canvas_dirty(y0, y1);
}
static void all_new(void) { V.top = 0; strip(0, 0, V.w, V.h); }
static int go_to(int y) {                                            /* 1: it moved */
    int m = maxy(), d; if (y > m) y = m; if (y < 0) y = 0; d = y - V.sy; if (!d || !V.px) return 0; V.sy = y;
    if (d >= V.h || d <= -V.h) { all_new(); return 1; } V.top = (V.top + d + V.h) % V.h; if (d > 0) strip(0, V.h - d, V.w, V.h); else strip(0, 0, V.w, -d); canvas_dirty(0, V.h); return 1;
}
int page_scroll(int d) { int n; V.hold = 0; V.scrolled = ticks_ms(); if (V.menu) { int t = V.mtop; V.frac += d; n = V.frac / (V.mrow * 256); if (n) V.frac -= n * V.mrow * 256; V.mtop += n; if (V.mtop > V.mrows - V.mh / V.mrow) V.mtop = V.mrows - V.mh / V.mrow; if (V.mtop < 0) V.mtop = 0; if (V.mtop != t) canvas_dirty(0, V.h); return 1; } V.frac += d; n = V.frac >> 8; V.frac -= n * 256; if (!n) return 1; return go_to(V.sy + n); }
int page_busy(void) { return V.glide != 0; }

/* ---------------------------------------------------------------- lists that open: <select> */
static Style *ui_style(int px_) { static Style s; memset(&s, 0, sizeof s); s.fsize = (float)px_; s.color = 0xff000000; s.family = F_SANS; s.weight = 400; s.opacity = 1; return &s; }
static Node *option_at(Node *sel, int n) { Node *o; for (o = sel->first; o; o = next_node(o, sel)) if (o->type == N_ELEM && o->tag == T_option && !n--) return o; return 0; }
static char *option_text(Node *o, int *n) { char *t = node_text(V.p, o); int l; while (*t && isspace((u8)*t)) t++; l = (int)strlen(t); while (l && isspace((u8)t[l - 1])) l--; *n = l; return t; }
static void menu_close(void) { if (!V.menu) return; V.menu = 0; free(V.mpx); V.mpx = 0; canvas_dirty(0, V.h); }
static void menu_draw(void) {
    Canvas c; int i, n, k = V.mh / V.mrow; Node *o; Style *s = ui_style(1); extern float g_zoom; float z = V.p->zoom, a, d; s->fsize = V.mrow / z * .62f; c.px = V.mpx; c.w = c.stride = V.mw; c.h = V.mh; c.ox = c.oy = 0; c.x0 = c.y0 = 0; c.x1 = V.mw; c.y1 = V.mh; g_zoom = z; font_metrics(s, &a, &d, 0);
    for (i = 0; i < V.mw * V.mh; i++) V.mpx[i] = 0xffffffff; for (i = 0; i < k && (o = option_at(V.menu, V.mtop + i)); i++) { char *t = option_text(o, &n); int on = V.mtop + i == V.msel; if (on) draw_rect(&c, 0, i * V.mrow / z, V.mw / z, V.mrow / z, 0xff0a66d0); text_draw(&c, s, 8 / z * z, (i * V.mrow + V.mrow / 2) / z + (a - d) / 2, t, n, on ? 0xffffffff : 0xff000000); }
    canvas_dirty(0, V.h);
}
static void menu_open(Node *n) {
    float x, y, w, h, z = V.p->zoom; int i, l, k; Style *s = ui_style(1); extern float g_zoom; Node *o; if (!node_rect(n, &x, &y, &w, &h)) return; menu_close(); g_zoom = z; V.mrow = sys.fh * 5 / 4; if (V.mrow < 18) V.mrow = 18; V.mrows = 0; s->fsize = V.mrow / z * .62f; V.mw = (int)(w * z); V.msel = 0;
    for (i = 0; (o = option_at(n, i)); i++) { char *t = option_text(o, &l); int q = (int)(text_width(s, t, l) * z) + 24; if (q > V.mw) V.mw = q; if (o->checked || (attr(o, A_selected) && !o->closed)) V.msel = i; V.mrows++; } if (!V.mrows) return;
    k = V.h / V.mrow - 2; if (k > 14) k = 14; if (k > V.mrows) k = V.mrows; if (k < 1) k = 1; V.mh = k * V.mrow; if (V.mw > V.w - 8) V.mw = V.w - 8; V.mx = (int)(x * z) - V.sx; V.my = (int)((y + h) * z) - V.sy; if (V.my + V.mh > V.h) V.my = (int)(y * z) - V.sy - V.mh; if (V.my < 0) V.my = 0; if (V.mx + V.mw > V.w) V.mx = V.w - V.mw; if (V.mx < 0) V.mx = 0;
    V.mtop = V.msel - k / 2; if (V.mtop > V.mrows - k) V.mtop = V.mrows - k; if (V.mtop < 0) V.mtop = 0; V.mpx = malloc((size_t)V.mw * V.mh * 4); if (!V.mpx) return; V.menu = n; V.frac = 0;
}
static void menu_take(int i) { Node *n = V.menu, *o, *k; if (!n) return; o = option_at(n, i); for (k = n->first; k; k = next_node(k, n)) if (k->type == N_ELEM && k->tag == T_option) k->checked = k == o, k->closed = 1; menu_close(); js_do("picked", n, 0, 0, 0, 0); { float x, y, w, h; if (node_rect(n, &x, &y, &w, &h)) strip(0, (int)(y * V.p->zoom) - V.sy - 4, V.w, (int)((y + h) * V.p->zoom) - V.sy + 4); } }
/* what lies on top of the page: a list, the frame around the link that Tab is at, the bar that shows how far down we are */
void page_over(u32 *d, int x0, int y, int n) {
    int i; if (!V.p || firefox_tab()) return;
    if (V.p->focus && V.p->focus->box && V.hy >= -1) { static Node *of; static Box *ob; static float x, y_, w, h; static int ok; Node *f = V.p->focus; if (of != f || ob != f->box) ok = node_rect(f, &x, &y_, &w, &h), of = f, ob = f->box; if (ok && (f->tag == T_a || f->tag == T_button || f->tag == T_summary || f->tag == T_select || f->tag == T_input)) { float z = V.p->zoom; int a = (int)(x * z) - V.sx - 3, b = (int)(y_ * z) - V.sy - 3, c = (int)((x + w) * z) - V.sx + 3, e = (int)((y_ + h) * z) - V.sy + 3; if (y >= b && y < e) for (i = 0; i < n; i++) { int X = x0 + i; if (X >= a && X < c && (X < a + 2 || X >= c - 2 || y < b + 2 || y >= e - 2)) d[i] = 0xff000000 | theme_rgb(C_GW); } } }
    if (V.p->height * V.p->zoom > V.h + 1) { int bw = sys.fw / 2 + 1, len = (int)((i64)V.h * V.h / (int)(V.p->height * V.p->zoom)), at; if (len < 24) len = 24; at = (int)((i64)V.sy * (V.h - len) / (maxy() > 0 ? maxy() : 1)); if (y >= at + 2 && y < at + len - 2) for (i = 0; i < n; i++) { int X = x0 + i; if (X >= V.w - bw - 2 && X < V.w - 2) { u32 o = d[i]; d[i] = 0xff000000 | ((o >> 1) & 0x7f7f7f) + 0x404040; } } }
    if (V.menu && V.mpx && y >= V.my - 1 && y <= V.my + V.mh) for (i = 0; i < n; i++) { int X = x0 + i - V.mx; if (X >= 0 && X < V.mw && y >= V.my && y < V.my + V.mh) d[i] = V.mpx[(y - V.my) * V.mw + X]; else if (X >= -1 && X <= V.mw) d[i] = 0xff808080; }
}

/* ---------------------------------------------------------------- getting things */
static void say(int col, const char *f, ...) { va_list a; va_start(a, f); vsnprintf(V.msg, sizeof V.msg, f, a); va_end(a); V.msgcol = col; set_status(col, "%s", V.msg); }
static int on_top(void) { return webtab >= 0 && tile_shown(webtab, 0); }
static Page *cur(void) { return V.np ? V.np : V.p; }
static void later(int what) { V.todo |= what; }
static void put_job(int kind, void *what, const char *url, const char *accept, int flags) {
    char ex[1200] = "", u[4100]; Page *p = cur(); HReq *q; if (V.nj >= MAXJOB) return; snprintf(u, sizeof u, "%s", url); if (!strnicmp(u, "http://", 7) && !strnicmp(p->url, "https://", 8)) { memmove(u + 5, u + 4, strlen(u + 4) + 1); u[4] = 's'; }      /* a safe page does not ask for unsafe parts */
    if (!strnicmp(p->url, "http", 4)) { const char *h = strstr(p->url, "://"), *e; if (same_site(p->url, u)) snprintf(ex, sizeof ex, "Referer: %.1000s\r\n", p->url); else { flags |= H_NOCOOKIE; for (e = h + 3; *e && *e != '/'; e++); snprintf(ex, sizeof ex, "Referer: %.*s/\r\n", (int)(e - p->url), p->url); } }
    q = http_start(u, 0, ex[0] ? ex : 0, accept, flags | H_QUIET | H_KEEP | (V.reload ? H_RELOAD : 0)); V.job[V.nj].q = q; V.job[V.nj].kind = kind; V.job[V.nj].what = what; V.nj++; V.asked++;
}
static void drop_jobs(void) { int i; Dec *d; for (i = 0; i < V.nj; i++) http_drop(V.job[i].q); V.nj = 0; while ((d = V.dec)) { V.dec = d->next; task_join(d->id); free(d->d); free(d); } V.ndec = 0; }
/* pictures are unpacked on the other cores. One that is far larger than any screen is made smaller right away */
static int dec_(void *a) { Dec *d = a; Image *i = d->i; int ok = image_decode(i, d->d, d->n); while (ok && i->px && ((i64)i->w * i->h > 9000000 || i->w > 5000)) { int w = i->w / 2, h = i->h / 2; u32 *s; if (h < 1 || !(s = image_scaled(i, w, h))) break; if (s == i->cache) { free(i->px); i->px = s; i->cache = 0; i->cw = i->ch = 0; i->w = w; i->h = h; } else break; } return ok; }
static void decode(Image *i, u8 *d, int n) { Dec *q = calloc(1, sizeof *q); q->i = i; q->d = d; q->n = n; i->state = 1; q->id = spawn(dec_, q); if (q->id < 0) { i->state = dec_(q) ? 2 : 3; free(d); free(q); later(DO_LAYOUT); return; } q->next = V.dec; V.dec = q; V.ndec++; }
static void sheet_text(Page *p, int i, char *t, int n) { char *c = pstr(p, t, n); p->sheet[i].text = c; p->sheet[i].n = n; p->sheet[i].state = 2; sheet_imports(p, i); }
static void ask_sheets(Page *p) { int i, n; char ty[64]; for (i = 0; i < p->nsheet; i++) if (!p->sheet[i].state) { if (!strncmp(p->sheet[i].url, "data:", 5)) { u8 *d = data_url(p->sheet[i].url, &n, ty, sizeof ty); if (d) sheet_text(p, i, (char *)d, n), free(d); else p->sheet[i].state = 3; i = -1; continue; } if (strnicmp(p->sheet[i].url, "http", 4)) { size_t k; char *f = !strncmp(p->sheet[i].url, "file://", 7) ? read_file(p->sheet[i].url + 7, &k) : 0; if (f) sheet_text(p, i, f, (int)k), free(f); else p->sheet[i].state = 3; i = -1; continue; } p->sheet[i].state = 1; put_job(J_SHEET, p->sheet[i].url, p->sheet[i].url, "text/css,*/*;q=0.1", 0); } }
static void ask_image(Page *p, Image *i) {
    int n; char ty[64]; if (i->state) return; if (!strncmp(i->url, "data:", 5)) { u8 *d = data_url(i->url, &n, ty, sizeof ty); if (d) decode(i, d, n); else i->state = 3; return; }
    if (!strncmp(i->url, "file://", 7)) { size_t k; u8 *d = (u8 *)read_file(i->url + 7, &k); if (d) decode(i, d, (int)k); else i->state = 3; return; } if (strnicmp(i->url, "http", 4)) { i->state = 3; return; }
    if (V.nj > MAXJOB - 20) return; i->state = 1; put_job(J_IMG, i, i->url, "image/webp,image/png,image/svg+xml,image/*;q=0.8,*/*;q=0.5", H_LATER);
}
/* pictures down to two screens below what is shown; the others when we get there */
static void ask_images(Page *p) {
    Node *n; Image *i; float lim = V.sy / p->zoom + p->vh * 3; for (n = p->doc; n; n = next_node(n, p->doc)) if (n->img && !n->img->vector) { float x, y; n->img->refs = 1; if (n->img->state) continue; if (n->box) { box_place(n->box, &x, &y); if (y < lim) ask_image(p, n->img); } }
    for (i = p->images; i; i = i->next) if (!i->state && !i->refs) ask_image(p, i); V.seen_to = lim;      /* backgrounds: the drawing asked for them */
}
static void ask_fonts(Page *p) { FontFace *f; int n; char ty[64]; for (f = p->faces; f; f = f->next) if (f->state == 4) { if (!strncmp(f->url, "data:", 5)) { u8 *d = data_url(f->url, &n, ty, sizeof ty); if (!d || !font_arrived(f, d, n)) f->state = 3; else later(DO_LAYOUT); free(d); } else if (!strncmp(f->url, "file://", 7)) { size_t k; u8 *d = (u8 *)read_file(f->url + 7, &k); if (!d || !font_arrived(f, d, (int)k)) f->state = 3; else later(DO_LAYOUT); free(d); } else { f->state = 1; put_job(J_FONT, f, f->url, "font/woff2,font/woff,*/*;q=0.5", 0); } } }

/* ---------------------------------------------------------------- pages */
static void forget(Page *p) { if (!p) return; js_end(p); if (p == V.p) { menu_close(); V.caret_of = 0; } web_free(p); }
static void page_size(Page *p) { p->zoom = V.zoom; p->vw = V.w / V.zoom; p->vh = V.h / V.zoom; }
static void take_over(void) {                                        /* the new page becomes the one that is shown */
    Page *o = V.p; if (!V.np) return; V.p = V.np; V.np = 0; if (o) { Page *n = V.p; V.p = o; forget(o); V.p = n; } V.sx = V.frac = V.glide = 0; V.sy = (int)(V.want_at * V.zoom); if (V.sy > maxy()) V.sy = maxy(); if (V.sy < 0) V.sy = 0; V.hy = -9; V.over[0] = 0; if (V.p->title[0]) set_status(C_TEXT, "%s", V.p->title);
}
static void start_page(const char *url, char *html, int n) {        /* html: malloc'ed, ours from here on */
    Page *p; drop_jobs(); if (V.np) web_free(V.np); free(V.html); V.html = html; V.nhtml = n; snprintf(V.url, sizeof V.url, "%s", url); if (!V.zoom) V.zoom = 1; p = V.np = page_new(url, V.w ? V.w / V.zoom : 1000, V.h ? V.h / V.zoom : 700, V.zoom, 1);
    p->js = !V.reader && strncmp(url, "about:", 6) && js_switch(-1); html_parse(p, 0, html, n); V.html_at = ticks_ms(); V.done_at = 0; page_collect(p); ask_sheets(p); later(DO_STYLE);
}
/* bytes in other alphabets -> UTF-8. Windows-1252 stands for all the western ones */
static char *to_utf8(char *t, int *n, const char *type) {
    static const u16 w[32] = { 0x20AC,0,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0,0x17D,0,0,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0,0x17E,0x178 }; char head[1100], *o, *q; int i, k = 0, latin = 0; if (*n >= 3 && !memcmp(t, "\xef\xbb\xbf", 3)) { memmove(t, t + 3, *n - 2); *n -= 3; return t; }
    snprintf(head, sizeof head, "%s ", type); { int l = (int)strlen(head), m = *n > 1000 ? 1000 : *n; memcpy(head + l, t, m); head[l + m] = 0; } for (q = head; *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 32; q = strstr(head, "charset="); if (q) { q += 8; if (*q == '"' || *q == '\'') q++; latin = !strncmp(q, "iso-8859-1", 10) || !strncmp(q, "windows-125", 11) || !strncmp(q, "latin", 5) || !strncmp(q, "us-ascii", 8); }
    else { for (i = 0; i < *n; ) { int c, u = utf8_get(t + i, *n - i, &c); if (c == 0xFFFD && !((u8)t[i] == 0xEF)) { latin = 1; break; } i += u; } } if (!latin) return t;
    o = malloc(*n * 3 + 1); for (i = 0; i < *n; i++) { int c = (u8)t[i]; if (c >= 0x80 && c < 0xA0) c = w[c - 0x80] ? w[c - 0x80] : 0xFFFD; if (c < 0x80) o[k++] = c; else if (c < 0x800) o[k++] = 0xC0 | c >> 6, o[k++] = 0x80 | (c & 63); else o[k++] = 0xE0 | c >> 12, o[k++] = 0x80 | (c >> 6 & 63), o[k++] = 0x80 | (c & 63); } o[k] = 0; free(t); *n = k; return o;
}
static char *esc_(const char *t, int n) { char *o = malloc(n * 5 + 1), *q = o; int i; for (i = 0; i < n; i++) if (t[i] == '<') q += sprintf(q, "&lt;"); else if (t[i] == '&') q += sprintf(q, "&amp;"); else if (t[i]) *q++ = t[i]; *q = 0; return o; }
static void keep_file(const char *url, const char *d, size_t n) { char f[300], *q; const char *b; int l; for (b = url + strlen(url); b > url && b[-1] != '/'; b--); snprintf(f, sizeof f, "/home/downloads/%.150s", *b ? b : "page.html"); for (q = f + 16; *q; q++) if (*q == '?' && q > f + 17) { *q = 0; break; } else if (strchr("?*:|<>\"\\&=%", *q)) *q = '_'; l = (int)strlen(f); (void)l; make_dir("/home/downloads"); if (write_file(f, d, n)) say(C_OK, "Saved as %s (%d KB)", f, (int)(n >> 10)); else say(C_BAD, "Could not save %s", f); }
static void push_past(void) {                                        /* the page that we leave: how far down were we? */
    if (V.ipast < V.npast && V.p) V.past[V.ipast].at = V.sy / (V.zoom ? V.zoom : 1);
}
const char *page_past(int d); static void enter_past(const char *url, const char *post); static int docs;
static void enter_new(const char *url) { char *u = 0; if (V.npast && V.ipast < V.npast && !strcmp(V.past[V.ipast].url, url)) u = V.past[V.ipast].url, V.past[V.ipast].url = strdup(""); { int was = V.ipast; enter_past(url, 0); if (u) free(V.past[was].url), V.past[was].url = u; } }
static void enter_past(const char *url, const char *post) { int i; if (V.npast && V.ipast < V.npast && !strcmp(V.past[V.ipast].url, url)) return; for (i = V.ipast + 1; i < V.npast; i++) free(V.past[i].url), free(V.past[i].post); if (V.npast) V.npast = V.ipast + 1; if (V.npast == 60) { free(V.past[0].url); free(V.past[0].post); memmove(V.past, V.past + 1, 59 * sizeof *V.past); V.npast--; } V.past[V.npast].url = strdup(url); V.past[V.npast].post = post ? strdup(post) : 0; V.past[V.npast].at = 0; V.past[V.npast].doc = ++docs; V.ipast = V.npast++; }
#define READER "https://r.jina.ai/"
static void find_place(Page *p, const char *id) { Node *n, *t = 0; float x, y, w, h; int a = atom_find(id, -1); if (!*id) { go_to(0); return; } for (n = p->doc; n && !t; n = next_node(n, p->doc)) if (n->type == N_ELEM && a && n->id == a) t = n; for (n = p->doc; n && !t; n = next_node(n, p->doc)) if (n->type == N_ELEM && n->tag == T_a && attr(n, A_name) && !strcmp(attr(n, A_name), id)) t = n; if (t && node_rect(t, &x, &y, &w, &h)) go_to((int)(y * p->zoom) - 8); }
/* hist: 1 a new page, 0 one that is in the list already */
static void navigate(const char *url, const char *post, int hist, float at) {
    char u[2100], *h; push_past(); snprintf(u, sizeof u, "%s", url); drop_jobs(); if (V.main) http_drop(V.main), V.main = 0; if (V.np) { web_free(V.np); V.np = 0; } menu_close(); V.want_at = at; V.hist = hist; V.t0 = ticks_ms(); V.asked = V.came = 0; V.bytes = 0; V.todo &= DO_PAINT; V.msg[0] = 0;
    if ((h = strchr(u, '#'))) *h = 0; snprintf(V.going, sizeof V.going, "%s", url); free(V.post); V.post = post ? strdup(post) : 0;
    if (!strncmp(u, "file://", 7)) { size_t n; char *t = read_file(u + 7, &n), *e; int k; if (!t) { say(C_BAD, "Cannot read %s", u + 7); V.going[0] = 0; return; } k = (int)n; if (hist) enter_past(url, 0); e = strrchr(u, '.'); if (e && (!strnicmp(e, ".htm", 4))) t = to_utf8(t, &k, ""), start_page(u, t, k); else if (e && (!stricmp(e, ".png") || !stricmp(e, ".jpg") || !stricmp(e, ".jpeg") || !stricmp(e, ".gif") || !stricmp(e, ".webp") || !stricmp(e, ".svg") || !stricmp(e, ".bmp"))) { char *b = malloc(2400); free(t); k = snprintf(b, 2400, "<title>%s</title><body style='margin:0;background:#111'><img src='%s' style='display:block;margin:auto;max-width:100%%'>", u + 7, u); start_page(u, b, k); } else { char *x = esc_(t, k), *b = malloc(strlen(x) + 200); free(t); k = sprintf(b, "<title>%.100s</title><body style='background:#fff;color:#000'><pre style='white-space:pre-wrap'>%s</pre>", u + 7, x); free(x); start_page(u, b, k); } V.going[0] = 0; return; }
    if (strnicmp(u, "http://", 7) && strnicmp(u, "https://", 8)) { say(C_BAD, "sildenWEB cannot open %.120s", u); V.going[0] = 0; return; }
    if (V.reader && !post) { char *r = malloc(2300); snprintf(r, 2300, READER "%s", u); V.main = http_start(r, 0, "X-Return-Format: html\r\n", 0, H_QUIET | H_NOCOOKIE); free(r); }
    else { char ex[1300] = ""; if (V.p && !strnicmp(V.p->url, "http", 4) && hist) { if (same_site(V.p->url, u)) snprintf(ex, sizeof ex, "Referer: %.1200s\r\n", V.p->url); } V.main = http_start(u, post, ex[0] ? ex : 0, "text/html,application/xhtml+xml,image/webp,image/png,*/*;q=0.8", H_QUIET | (post && V.alone && V.p && !same_site(V.p->url, u) ? H_NOCOOKIE : 0)); }
}
void page_open(const char *url, const char *post) { V.hops = 0;  V.reload = 0; navigate(url, post, 1, 0); }
static void arrived(void) {                                          /* the page itself */
    HReq *q = V.main; Http r = q->r; char u[2100], *h = strchr(V.going, '#'), *ty; int n = (int)r.len, ok = q->ok, k; V.main = 0;
    if (!ok) { say(C_BAD, "%s", r.error[0] ? r.error : "nothing came"); http_drop(q); V.going[0] = 0; return; }
    snprintf(u, sizeof u, "%s%s", V.reader && !strncmp(r.url, READER, 18) ? r.url + 18 : r.url, h ? h : ""); V.bytes += n; q->r.data = 0; http_drop(q); ty = r.type; strlwr(ty);
    if (V.reader && r.status == 429) { say(C_BAD, "The reader service is busy (20 pages a minute without a key): try again in a minute"); free(r.data); V.going[0] = 0; return; }
    if (!strncmp(ty, "image/", 6)) { char *b = malloc(4600); free(r.data); k = snprintf(b, 4600, "<title>%.100s</title><body style='margin:0;background:#111'><img src=\"%s\" style='display:block;margin:auto;max-width:100%%'>", r.url, r.url); if (V.hist) enter_past(u, V.post); start_page(u, b, k); goto end; }
    if (ty[0] && strncmp(ty, "text/", 5) && !strstr(ty, "html") && !strstr(ty, "xml") && !strstr(ty, "json") && !strstr(ty, "javascript")) { if (V.alone) say(C_GW, "The page tried to save a file on its own: %.120s", r.url); else keep_file(r.url, r.data, r.len); free(r.data); goto end; }
    if (V.hist) enter_past(u, V.post); r.data = to_utf8(r.data, &n, ty); k = strstr(ty, "html") != 0; if (!k && (!ty[0] || strstr(ty, "xml") || V.reader)) { char *z = r.data; while (isspace((u8)*z)) z++; k = *z == '<'; }
    if (!k) { char *x = esc_(r.data, n), *b = malloc(strlen(x) + 300); free(r.data); n = sprintf(b, "<title>%.100s</title><body style='background:#fff;color:#000'><pre style='white-space:pre-wrap;word-wrap:break-word'>%s</pre>", r.url, x); free(x); start_page(u, b, n); } else start_page(u, r.data, n);
    if (r.status >= 400) say(C_GW, "The site answered with error %d", r.status); else if (r.error[0]) say(C_GW, "%s", r.error);
end: V.going[0] = 0;
}
/* html that does not come from the network: the start page, or the page that was there before the PC went to sleep */
void page_show(const char *url, const char *html, int n, float at, int hist) { char *t = malloc(n + 1); memcpy(t, html, n); t[n] = 0; push_past(); if (V.main) http_drop(V.main), V.main = 0; V.going[0] = 0; V.want_at = at; V.t0 = ticks_ms(); V.asked = V.came = 0; V.bytes = 0; V.reload = 0; if (hist) enter_past(url, 0); start_page(url, t, n); }
int page_move(int d) { V.alone = 0;                                                /* back, forward; 0: load it again */
    int i = V.ipast + d; float at; char *u, *po; if (i < 0 || i >= V.npast) return 0; if (d && js_live() && V.past[i].doc == V.past[V.ipast].doc) { char *b = malloc(strlen(V.past[i].url) * 2 + 60), *q; const char *s; push_past(); V.ipast = i; q = b + sprintf(b, "{\"by\":%d,\"url\":\"", d); for (s = V.past[i].url; *s; s++) { if (*s == '"' || *s == '\\') *q++ = '\\'; if ((u8)*s >= 32) *q++ = *s; } strcpy(q, "\"}"); js_do("moved", 0, b, 0, 0, 0); free(b); snprintf(V.url, sizeof V.url, "%s", V.past[i].url); return 1; } if (d) { push_past(); V.ipast = i; } at = d ? V.past[i].at : V.sy / (V.zoom ? V.zoom : 1); V.hops = 0; V.reload = !d; u = strdup(V.past[i].url); po = V.past[i].post ? strdup(V.past[i].post) : 0;
    if (!strncmp(u, "about:", 6)) { free(u); free(po); return 2; } { int keep = V.ipast; V.npast = V.npast; V.ipast = V.npast; navigate(u, po, 0, at); V.ipast = keep; } free(u); free(po); return 1;
}
const char *page_past(int d) { int i = V.ipast + d; return i >= 0 && i < V.npast ? V.past[i].url : ""; }
void page_stop(void) { int i; js_halt(); if (V.main) { http_drop(V.main); V.main = 0; V.going[0] = 0; say(C_GW, "Stopped"); } if (V.np) for (i = 0; i < V.np->nsheet; i++) if (V.np->sheet[i].state < 2) V.np->sheet[i].state = 3; drop_jobs(); if (V.np) later(DO_STYLE); }

/* ---------------------------------------------------------------- a turn: called all the time while the system waits */
static int sheets_open(Page *p) { int i, n = 0; for (i = 0; i < p->nsheet; i++) n += p->sheet[i].state < 2; return n; }
static void took(Job *j) {                                           /* something came */
    HReq *q = j->q; Page *p = cur(); int i, ok = q->ok && q->r.status / 100 == 2; V.came++; V.bytes += q->r.len;
    if (j->kind == J_SHEET) { for (i = 0; i < p->nsheet; i++) if (p->sheet[i].url == (char *)j->what && p->sheet[i].state == 1) { if (ok) sheet_text(p, i, q->r.data, (int)q->r.len); else p->sheet[i].state = 3; break; } ask_sheets(p); later(DO_STYLE); }
    else if (j->kind == J_FONT) { FontFace *f = j->what; if (!ok || !font_arrived(f, (u8 *)q->r.data, (int)q->r.len)) f->state = 3; later(DO_LAYOUT); }
    else { Image *im = j->what; if (ok && q->r.len) { decode(im, (u8 *)q->r.data, (int)q->r.len); q->r.data = 0; } else im->state = 3, later(DO_PAINT); }
    http_drop(q);
}
static void hover(void) {                                            /* the address behind what the arrow is on */
    int x, y, cx, cy; Node *n = 0; const char *h = 0; char u[1024] = ""; if (!pointer_pixel(&x, &y) || !V.p) return; canvas_place(&cx, &cy); x -= cx; y -= cy; if (x == V.hx && y == V.hy) return; V.hx = x; V.hy = y; js_over(x, y); if (x < 0 || y < 0 || x >= V.w || y >= V.h) return;
    if (V.menu) { int i = y >= V.my && y < V.my + V.mh && x >= V.mx && x < V.mx + V.mw ? V.mtop + (y - V.my) / V.mrow : V.msel; if (i != V.msel) { V.msel = i; menu_draw(); flush(); } return; }
    box_at(V.p, (x + V.sx) / V.p->zoom, (y + V.sy) / V.p->zoom, &n); for (; n; n = n->parent) if (n->type == N_ELEM && n->tag == T_a && (h = attr(n, A_href))) break; if (h) { if (*h == '#') snprintf(u, sizeof u, "%s", h); else url_join(V.p->base ? V.p->base : V.p->url, h, u, sizeof u); }
    if (strcmp(u, V.over)) { strcpy(V.over, u); set_status(C_SUB, "%s", u[0] ? u : V.p->title); redraw(); }
}
static void caret_blink(void) { Node *f = V.p ? V.p->focus : 0; int on = cursor_shown(); float x, y, w, h; if (!f || (f->tag != T_input && f->tag != T_textarea) || (on == V.caret_on && f == V.caret_of)) return; V.caret_on = on; V.caret_of = f; f->focus = on ? 1 : 2; if (node_rect(f, &x, &y, &w, &h)) { int Y = (int)(y * V.zoom) - V.sy; strip((int)(x * V.zoom) - V.sx - 4, Y - 4, (int)((x + w) * V.zoom) - V.sx + 4, Y + (int)(h * V.zoom) + 4); flush(); } }
static int job_running(void) { int i; for (i = 0; i < V.nj; i++) if (V.job[i].kind == J_IMG || V.job[i].kind == J_FONT || V.job[i].kind == J_SHEET) return 1; return V.dec != 0; }
/* pages that are made by scripts have next to nothing in them */
static void need_js(Page *p) { Node *n; int scripts = 0, words = 0, i; if (V.reader || p->js || !strncmp(p->url, "about:", 6)) return; for (n = p->doc; n; n = next_node(n, p->doc)) if (n->type == N_ELEM && n->tag == T_script) scripts++; else if (n->type == N_TEXT && n->parent && n->parent->st && n->parent->st->display != D_NONE) for (i = 0; i < n->len; i++) words += !isspace((u8)n->text[i]); if (scripts && words < 250 && p->height < p->vh * 1.5f) say(C_GW, "This page is built by JavaScript, which is switched off. J switches it on"); }
#include "pagejs.c"
void page_tick(void) {
    static int busy; int i, changed = 0; u64 t = ticks_ms(); Dec **dp, *d; Page *p; if (busy || (!V.p && !V.np && !V.main)) return; busy = 1;
    if (V.main && V.main->state == 2) { arrived(); changed = 1; }
    for (i = 0; i < V.nj; ) if (V.job[i].q->state == 2) { Job j = V.job[i]; V.job[i] = V.job[--V.nj]; took(&j); changed = 1; } else i++;
    for (dp = &V.dec; (d = *dp); ) if (task_done(d->id)) { int ok = task_join(d->id) == 1; Image *im = d->i; im->state = ok ? 2 : 3; *dp = d->next; free(d->d); free(d); V.ndec--; later(im->refs ? DO_LAYOUT : DO_PAINT); js_picture(im); } else dp = &d->next;
    p = cur();
    if (V.np && V.w && (!sheets_open(V.np) || (i64)(t - V.html_at) > 4000)) {              /* the first time that it can be shown */
        page_size(p); css_reset(p); page_ready(p); { char *h = strchr(V.url, '#'); take_over(); V.hold = V.want_at > 0 ? 1 : h ? 2 : 0; all_new(); if (V.hold == 2) find_place(V.p, h + 1); need_js(V.p); } V.todo = 0; V.at = t; ask_images(V.p); ask_fonts(V.p); ask_images(V.p); if (V.todo & DO_PAINT) all_new(); V.ms = (int)(ticks_ms() - V.t0); js_begin(V.p); redraw(); flush(); }
    if ((i = js_turn(t))) { if (i & 1) { if (V.sy > maxy()) V.sy = maxy(); ask_sheets(V.p); ask_images(V.p); ask_fonts(V.p); all_new(); } if (on_top()) flush(); changed = 1; }
    if (V.p && !V.np && V.w && V.todo && !(V.p->J && js_busy(V.p))) {
        int wait = V.todo & DO_STYLE ? 250 : V.todo & DO_LAYOUT ? 220 : 90; if (!job_running()) wait = 0; if (V.glide || (i64)(t - V.glided) < 150) wait = 400; if ((i64)(t - V.scrolled) < 150) wait = 2500; if (Z.px) wait = 1 << 30;      /* nothing big while fingers move the page */
        if ((i64)(t - V.at) >= wait) { int what = V.todo; V.todo = 0; if (V.p->J && what > DO_PAINT) { V.p->dirty |= what & DO_STYLE ? 14 : 1; js_sync(V.p); J.relaid = V.p->relaid; if (V.menu) menu_close(); } else if (what & DO_STYLE) css_reset(V.p), page_ready(V.p); else if (what & DO_LAYOUT) { int m = V.menu != 0; if (m) menu_close(); layout(V.p); } if (V.hold == 1) V.sy = (int)(V.want_at * V.zoom); if (V.sy > maxy()) V.sy = maxy(); V.top = 0; if (V.hold == 2 && strchr(V.url, '#')) find_place(V.p, strchr(V.url, '#') + 1); if (on_top()) { all_new(); flush(); } else later(DO_PAINT); ask_images(V.p); ask_fonts(V.p); V.at = ticks_ms(); if (on_top() || !(what & ~DO_PAINT)) { } else V.todo &= ~DO_PAINT; } }
    if (V.p && !V.np && V.sy / V.p->zoom + V.p->vh * 2 > V.seen_to) ask_images(V.p);
    if (V.p && !V.np && !V.main && !V.done_at && !job_running() && !V.todo) { V.done_at = t; V.hold = 0; changed = 1; if (V.p->refresh >= 0 && V.p->refresh <= 5 && V.p->refresh_to[0] && V.hops < 5 && strncmp(V.p->url, "about:", 6)) { char u[2100]; V.hops++; url_join(V.p->url, V.p->refresh_to, u, sizeof u); if (strcmp(u, V.p->url)) navigate(u, 0, 0, 0), V.past[V.ipast].url ? 0 : 0; } }
    if (on_top()) {
        if (V.glide && (i64)(t - V.glided) >= 7) { int s = V.glide / 5; if (!s) s = V.glide > 0 ? 1 : -1; V.glided = t; V.glide -= s; { u64 c0 = rdtsc_(); if (!go_to(V.sy + s)) V.glide = 0; flush(); V.sc_us += (int)((rdtsc_() - c0) * 1000 / tsc_ms()); if (++V.sc_n > 500) V.sc_n /= 2, V.sc_us /= 2; } }
        hover(); caret_blink(); if (changed) { static u64 last; if (t - last > 120 || !job_running()) { last = t; redraw(); } } }
    busy = 0;
}

/* ---------------------------------------------------------------- drawing: from web.wren */
void page_view(Rect r) {
    int w = r.w * sys.fw, h = r.h * sys.fh; float z; if (r.w < 4 || r.h < 2) return; page_fonts(); webtab = sys.tab; z = sys.fh / 18.f * uz; if (z < .3f) z = .3f; V.r = r;
    if (w != V.w || h != V.h || z != V.zoom) {
        float at = V.p && V.p->height > 0 ? V.sy / V.zoom / V.p->height : 0, oz = V.zoom; int had = V.w; V.w = w; V.h = h; V.zoom = z; free(V.px); V.px = malloc((size_t)w * h * 4); V.top = 0; V.glide = 0; if (!V.px) { V.w = 0; return; } menu_close(); (void)oz; (void)had;
        if (V.np) page_size(V.np); if (V.p) { page_size(V.p); if (V.p->J) V.p->dirty |= 14, js_sync(V.p), J.relaid = V.p->relaid; else css_reset(V.p), page_ready(V.p); V.sy = (int)(at * V.p->height * z); if (V.sy > maxy()) V.sy = maxy(); ask_images(V.p); ask_fonts(V.p); } canvas_set(r); all_new(); canvas_dirty(0, h); }
    canvas_set(r); if (V.todo & DO_PAINT && V.p && !Z.px) { V.todo &= ~DO_PAINT; all_new(); }
}

#define MIXC(a, b, f) ((a) == (b) ? (a) : (((((a) & 0xff00ff) * (16 - (f)) + ((b) & 0xff00ff) * (f)) >> 4) & 0xff00ff) | (((((a) & 0xff00) * (16 - (f)) + ((b) & 0xff00) * (f)) >> 4) & 0xff00))
static void zoom_band(void *a, int band) {                            /* a 24th of the window, from the picture */
    int y0 = V.h * band / 24, y1 = V.h * (band + 1) / 24, x, y, q, have = -9, w = V.w, step = (int)(65536 / Z.k); u32 *m = malloc((size_t)w * 8), *r0 = m, *r1 = m + w, *t, none = Z.px[w - 1];
    if (!m) return;
    for (y = y0; y < y1; y++) {
        double fy = Z.ay + (y + .5 - Z.ay) / Z.k - .5; int row = (int)(fy + 8) - 8, f = (int)((fy - row) * 16); u32 *d = V.px + (i64)y * w;
        if (row < 0 && row >= -1) row = 0, f = 0; if (row < 0 || row >= V.h) { for (x = 0; x < w; x++) d[x] = none; continue; }
        if (have != row) for (q = 0; q < 2; q++) {
            const u32 *s = Z.px + (i64)(row + q < V.h ? row + q : V.h - 1) * w; i64 at = (i64)((Z.ax + (.5 - Z.ax) / Z.k - .5) * 65536);
            if (!q && have == row - 1) { t = r0; r0 = r1; r1 = t; continue; }
            t = q ? r1 : r0; for (x = 0; x < w; x++, at += step) { int c = (int)(at >> 16), g = (int)(at >> 12 & 15); u32 u, v; if (c < 0 || c >= w - 1) { t[x] = c == w - 1 ? s[c] : none; continue; } u = s[c]; v = s[c + 1]; t[x] = MIXC(u, v, g); }
        }
        have = row; for (x = 0; x < w; x++) { u32 u = r0[x], v = r1[x]; d[x] = MIXC(u, v, f); }
    }
    free(m);
}
int page_zoom_show(double k, int x, int y) {                          /* k: how much larger than before the fingers came */
    int cx, cy, i; if (!V.p || V.np || !V.px || !on_top()) return 0; canvas_place(&cx, &cy);
    if (!Z.px) { menu_close(); if (!(Z.px = malloc((size_t)V.w * V.h * 4))) return 0; V.glide = 0; for (i = 0; i < V.h; i++) memcpy(Z.px + (i64)i * V.w, page_row(i), V.w * 4); V.top = 0; Z.ax = x - cx; Z.ay = y - cy; Z.sig = V.w * 10000 + V.h; }
    if (Z.sig != V.w * 10000 + V.h) return 0; if (uz * k < .4) k = .4 / uz; if (uz * k > 5) k = 5 / uz; Z.k = k; parallel(zoom_band, 0, 24); canvas_dirty(0, V.h); flush(); set_status(C_TEXT, "Page size: %d%%", (int)(uz * k * 100 + .5)); return 1;
}
static void resize_to(float to, int ax, int ay) {                     /* ax, ay: the place in the window that stays where it is */
    Node *n = 0; float x, y, w, h, part = 0, px_ = (ax + V.sx) / V.zoom, py_ = (ay + V.sy) / V.zoom; if (to > .96f && to < 1.04f) to = 1; if (to < .4f) to = .4f; if (to > 5) to = 5;
    if (V.p) { box_at(V.p, px_, py_, &n); for (; n && (!node_rect(n, &x, &y, &w, &h) || py_ < y || py_ > y + h || h <= 0); n = n->parent); if (n) part = (py_ - y) / h; }
    uz = to; page_view(V.r); if (n && node_rect(n, &x, &y, &w, &h)) { V.sy = (int)((y + part * h) * V.zoom) - ay; if (V.sy > maxy()) V.sy = maxy(); if (V.sy < 0) V.sy = 0; } V.hx = -9; all_new(); flush(); set_status(C_TEXT, "Page size: %d%%", (int)(uz * 100 + .5)); redraw();
}
void page_zoom_done(void) { u32 *p = Z.px; if (!p) return; Z.px = 0; free(p); resize_to(uz * (float)Z.k, Z.ax, Z.ay); }
int page_zoom_key(int d) {                                            /* Ctrl with + - 0, or with the wheel. 0: there is no page here */
    static const int st[] = { 40, 50, 67, 80, 90, 100, 110, 125, 150, 175, 200, 250, 300, 400, 500 }; int i, now = (int)(uz * 100 + .5f), to = d ? now : 100;
    if (!V.p || V.np || !V.px || !on_top()) return 0; if (d > 0) for (i = 0; i < 15; i++) if (st[i] > now) { to = st[i]; break; } if (d < 0) for (i = 14; i >= 0; i--) if (st[i] < now) { to = st[i]; break; }
    if (to != now) resize_to(to / 100.f, V.w / 2, 0); else set_status(C_TEXT, "Page size: %d%%", now); return 1;
}

/* ---------------------------------------------------------------- forms */
typedef struct { char *s; int n, cap; } Str;
static void add(Str *o, const char *s, int n) { if (n < 0) n = (int)strlen(s); if (o->n + n + 1 > o->cap) o->s = realloc(o->s, o->cap = (o->n + n) * 2 + 256); memcpy(o->s + o->n, s, n); o->n += n; o->s[o->n] = 0; }
static void enc(Str *o, const char *s) { char b[4]; for (; *s; s++) if (isalnum((u8)*s) || strchr("-_.*", *s)) add(o, s, 1); else if (*s == ' ') add(o, "+", 1); else if (*s == '\n') add(o, "%0D%0A", 6); else sprintf(b, "%%%02X", (u8)*s), add(o, b, 3); }
static void pair(Str *o, const char *k, const char *v) { if (o->n) add(o, "&", 1); enc(o, k); add(o, "=", 1); enc(o, v); }
static Node *up_to(Node *n, int tag) { for (; n; n = n->parent) if (n->type == N_ELEM && n->tag == tag) return n; return 0; }
static const char *type_of(Node *n) { char *t = attr(n, A_type); return t ? t : n->tag == T_button ? "submit" : "text"; }
static int is_type(Node *n, const char *t) { return !stricmp(type_of(n), t); }
static int typable(Node *n) { static const char *no[] = { "checkbox", "radio", "submit", "button", "reset", "hidden", "image", "file", "range", "color", 0 }; int i; if (n->type != N_ELEM) return 0; if (n->tag == T_textarea) return 1; if (n->tag != T_input) return 0; for (i = 0; no[i]; i++) if (is_type(n, no[i])) return 0; return 1; }
static const char *value_of(Node *n) { char *v; if (n->value) return n->value; if (n->tag == T_textarea) return n->text ? n->text : ""; v = attr(n, A_value); return v ? v : ""; }
static Node *form_of(Node *n) { char *id = attr(n, atom("form", 4)); if (id) { int a = atom_find(id, -1); Node *k; for (k = V.p->doc; k; k = next_node(k, V.p->doc)) if (k->type == N_ELEM && k->tag == T_form && k->id == a) return k; } return up_to(n, T_form); }
static void submit(Node *form, Node *by) {
    Str o = { 0, 0, 0 }; Node *n; char *act, *m, u[2100], *q, *nm; int post; if (!form) return; add(&o, "", 0);
    for (n = V.p->doc; n; n = next_node(n, V.p->doc)) {
        if (n->type != N_ELEM || (n->tag != T_input && n->tag != T_select && n->tag != T_textarea && n->tag != T_button) || form_of(n) != form || attr(n, A_disabled) || !(nm = attr(n, A_name)) || !*nm) continue;
        if (n->tag == T_select) { Node *k, *first = 0, *sel = 0; for (k = n->first; k; k = next_node(k, n)) if (k->type == N_ELEM && k->tag == T_option) { if (!first) first = k; if (k->checked || (attr(k, A_selected) && !k->closed)) sel = k; } if (!sel) sel = first; if (sel) { char *v = attr(sel, A_value); int l; if (v) pair(&o, nm, v); else { char b[500], *t = option_text(sel, &l); snprintf(b, sizeof b, "%.*s", l, t); pair(&o, nm, b); } } continue; }
        if (n->tag == T_button || is_type(n, "submit") || is_type(n, "image")) { if (n == by) pair(&o, nm, value_of(n)); continue; } if (is_type(n, "button") || is_type(n, "reset") || is_type(n, "file")) continue;
        if (is_type(n, "checkbox") || is_type(n, "radio")) { if (n->checked) pair(&o, nm, attr(n, A_value) ? attr(n, A_value) : "on"); continue; } pair(&o, nm, value_of(n)); }
    act = by && attr(by, atom("formaction", 10)) ? attr(by, atom("formaction", 10)) : attr(form, A_action); m = attr(form, A_method); post = m && !stricmp(m, "post"); url_join(V.p->base ? V.p->base : V.p->url, act ? act : "", u, sizeof u); if (post) page_open(u, o.s); else { char *f = malloc(strlen(u) + o.n + 3); if ((q = strchr(u, '?'))) *q = 0; sprintf(f, "%s?%s", u, o.s); page_open(f, 0); free(f); } free(o.s);
}
static void again(Node *n) { float x, y, w, h; if (n && node_rect(n, &x, &y, &w, &h)) strip((int)(x * V.zoom) - V.sx - 6, (int)(y * V.zoom) - V.sy - 6, (int)((x + w) * V.zoom) - V.sx + 6, (int)((y + h) * V.zoom) - V.sy + 6); }
static void focus(Node *n) { Node *o = V.p->focus; if (o == n) return; if (o) o->focus = 0; V.p->focus = n; if (n) { n->focus = typable(n); n->caret = (int)strlen(value_of(n)); } V.caret_of = 0; again(o); again(n); canvas_dirty(0, V.h); }
static int can_press(Node *n) { return n->type == N_ELEM && n->box && !n->box->st->hidden && ((n->tag == T_a && attr(n, A_href)) || n->tag == T_button || (n->tag == T_input && !is_type(n, "hidden")) || n->tag == T_select || n->tag == T_textarea || n->tag == T_summary) && !attr(n, A_disabled); }
static void press(Node *n) {                                         /* what a click on it does */
    char *h, u[2100]; if (!n) return;
    switch (n->tag) {
    case T_a: h = attr(n, A_href); if (!h) return; while (isspace((u8)*h)) h++; if (*h == '#') { push_past(); find_place(V.p, h + 1); return; } if (!strnicmp(h, "javascript:", 11)) { say(C_GW, "This link needs JavaScript, which is switched off. J switches it on"); return; } if (!strnicmp(h, "mailto:", 7) || !strnicmp(h, "tel:", 4)) { say(C_GW, "%s", h); return; }
        url_join(V.p->base ? V.p->base : V.p->url, h, u, sizeof u); { char *z = strchr(h, '#'), *c; int l = (int)strlen(V.p->url); if ((c = strchr(V.p->url, '#'))) l = (int)(c - V.p->url); if (z && (int)strlen(u) == l && !strncmp(u, V.p->url, l)) { find_place(V.p, z + 1); return; } if (z) snprintf(u + strlen(u), sizeof u - strlen(u), "%s", z); }
        { char *d = strstr(u, "duckduckgo.com/l/?uddg="); if (d) { char *o = u, *s = d + 23; char v[2100]; int k = 0; while (*s && *s != '&' && k < 2090) { if (*s == '%' && isxdigit((u8)s[1]) && isxdigit((u8)s[2])) { char x[3]; x[0] = s[1]; x[1] = s[2]; x[2] = 0; v[k++] = (char)strtol(x, 0, 16); s += 3; } else v[k++] = *s++; } v[k] = 0; strcpy(o, v); } } page_open(u, 0); return;
    case T_summary: if (n->parent && n->parent->tag == T_details) { n->parent->closed = !n->parent->closed; later(DO_LAYOUT); V.at = 0; } return;
    case T_button: if (is_type(n, "submit") && form_of(n)) submit(form_of(n), n); else say(C_GW, "This button needs JavaScript, which is switched off. J switches it on"); return;
    case T_select: focus(n); menu_open(n); if (V.menu) menu_draw(); return; case T_textarea: focus(n); return;
    case T_input: if (is_type(n, "checkbox")) { n->checked = !n->checked; again(n); later(DO_STYLE); } else if (is_type(n, "radio")) { char *nm = attr(n, A_name); Node *k, *f = form_of(n); for (k = V.p->doc; k; k = next_node(k, V.p->doc)) if (k->type == N_ELEM && k->tag == T_input && is_type(k, "radio") && form_of(k) == f && nm && attr(k, A_name) && !strcmp(attr(k, A_name), nm)) k->checked = 0; n->checked = 1; later(DO_STYLE); } else if (is_type(n, "submit") || is_type(n, "image")) submit(form_of(n), n); else if (is_type(n, "reset")) { Node *k, *f = form_of(n); for (k = V.p->doc; k; k = next_node(k, V.p->doc)) if (k->type == N_ELEM && (k->tag == T_input || k->tag == T_textarea) && form_of(k) == f) free(k->value), k->value = 0; later(DO_PAINT); } else if (is_type(n, "button")) say(C_GW, "This button needs JavaScript, which is switched off. J switches it on"); else focus(n); return; }
}
static Node *press_at(int x, int y) {                                /* the innermost thing there that can be pressed; a label stands for its field */
    Node *n = 0, *k; box_at(V.p, (x + V.sx) / V.zoom, (y + V.sy) / V.zoom, &n);
    for (; n; n = n->parent) { if (n->type != N_ELEM) continue; if (can_press(n)) return n; if (n->tag == T_label) { char *f = attr(n, atom("for", 3)); if (f) { int a = atom_find(f, -1); for (k = V.p->doc; k; k = next_node(k, V.p->doc)) if (a && k->type == N_ELEM && k->id == a) return k; } for (k = n->first; k; k = next_node(k, n)) if (k->type == N_ELEM && (k->tag == T_input || k->tag == T_select || k->tag == T_textarea)) return k; } } return 0;
}
static void caret_to(Node *n, int x, int y) { float a, b, w, h; if (typable(n) && node_rect(n, &a, &b, &w, &h) && n->tag == T_input && n->box && !is_type(n, "password")) { const char *v = value_of(n); int l = (int)strlen(v); n->caret = text_fit(n->box->st, v, l, (x + V.sx) / V.zoom - a - n->box->b[3] - n->box->p[3] + 3); again(n); } }
void page_click(void) {
    int cx, cy, x, y, i; Node *n; static const signed char d[] = { 0,0, 0,-9, 0,9, -9,0, 9,0, -8,-14, 8,-14, -8,14, 8,14 }; if (!V.p) return; canvas_place(&cx, &cy); x = ev_x - cx; y = ev_y - cy; V.glide = V.alone = 0;
    if (V.menu) { if (x >= V.mx && x < V.mx + V.mw && y >= V.my && y < V.my + V.mh) menu_take(V.mtop + (y - V.my) / V.mrow); else menu_close(); return; }
    if (x >= V.w - sys.fw && maxy() > 0) { V.hold = 0; go_to((int)((i64)y * maxy() / V.h)); return; }
    for (i = 0, n = 0; i < (sys.touch ? 9 : 1) && !n; i++) n = press_at(x + d[i * 2] * sys.fh / 24, y + d[i * 2 + 1] * sys.fh / 24);
    if (js_live()) { Node *k = 0; char b[90]; int X = x, Y = y; if (n && i) X += d[i * 2 - 2] * sys.fh / 24, Y += d[i * 2 - 1] * sys.fh / 24; box_at(V.p, (X + V.sx) / V.zoom, (Y + V.sy) / V.zoom, &k); while (k && k->type != N_ELEM) k = k->parent; if (!k) k = n ? n : V.p->body; sprintf(b, "{\"clientX\":%d,\"clientY\":%d}", (int)(X / V.zoom), (int)(Y / V.zoom)); if (k) js_do("click", k, b, x, y, 0); return; }      /* the scripts of the page come first */
    if (n && typable(n)) { focus(n); caret_to(n, x, y); return; }
    focus(0); if (n) press(n);
}
/* a key for the field that is being filled in, or an open list. 1: used */
static void set_value(Node *n, const char *a, int al, const char *b, int bl, const char *c) { char *v = malloc(al + bl + strlen(c) + 1); memcpy(v, a, al); memcpy(v + al, b, bl); strcpy(v + al + bl, c); free(n->value); n->value = v; n->caret = al + bl; V.caret_of = 0; n->focus = 1; again(n); }
static const char *key_name(Key k, char *b) { static const struct { int k; const char *s; } t[] = { { K_UP, "ArrowUp" }, { K_DOWN, "ArrowDown" }, { K_LEFT, "ArrowLeft" }, { K_RIGHT, "ArrowRight" }, { K_HOME, "Home" }, { K_END, "End" }, { K_DEL, "Delete" }, { K_ESC, "Escape" }, { K_PGUP, "PageUp" }, { K_PGDN, "PageDown" } }; int i, m = 0, u = k.ch; for (i = 0; i < 10; i++) if (k.key == t[i].k) return t[i].s; if (u == 8) return "Backspace"; if (u == '\n') return "Enter"; if (u < 32) return 0; if (u == '"' || u == '\\') b[m++] = '\\'; if (u < 0x80) b[m++] = u; else if (u < 0x800) b[m++] = 0xC0 | u >> 6, b[m++] = 0x80 | (u & 63); else b[m++] = 0xE0 | u >> 12, b[m++] = 0x80 | (u >> 6 & 63), b[m++] = 0x80 | (u & 63); b[m] = 0; return b; }
int page_key(Key k) {                                                /* with scripts: they get it first, then comes what it usually does (key_now, called from one_event) */
    Node *n; char b[100], c[8]; const char *s; int text; if (V.menu || !js_live()) return key_now(k, 0); n = V.p->focus; text = n && typable(n); if (k.key == K_PASTE && text) { js_do("key", n, "{\"key\":\"v\",\"ctrlKey\":true}", 0, 0, &k); return 1; }
    if (!text && !js_wants(V.p, "keydown") && !js_wants(V.p, "keyup") && !js_wants(V.p, "keypress")) return 0; if (!(s = key_name(k, c))) return key_now(k, 0); sprintf(b, "{\"key\":\"%s\",\"ctrlKey\":%s}", s, k.ctrl ? "true" : "false"); js_do("key", text ? n : 0, b, 0, 0, text ? &k : 0); if (!text) return 0; if (k.key == K_UP || k.key == K_DOWN || k.key == K_PGUP || k.key == K_PGDN) return n->tag == T_textarea; return 1;
}
static int key_now(Key k, int typed) {
    Node *n = V.p ? V.p->focus : 0; const char *v; int l, c;
    if (V.menu) { int i = V.msel; if (k.key == K_UP) i--; else if (k.key == K_DOWN) i++; else if (k.key == K_ESC) { menu_close(); return 1; } else if (k.ch == '\n' || k.ch == ' ') { menu_take(V.msel); return 1; } else return k.ch != 0; if (i >= 0 && i < V.mrows) V.msel = i; if (V.msel < V.mtop) V.mtop = V.msel; if (V.msel >= V.mtop + V.mh / V.mrow) V.mtop = V.msel - V.mh / V.mrow + 1; menu_draw(); return 1; }
    if (!n || !typable(n)) return 0; v = value_of(n); l = (int)strlen(v); c = n->caret > l ? l : n->caret;
    if (k.key == K_ESC) { focus(0); return 1; } if (k.key == K_PASTE) { char *t = strdup(clipboard()), *q; if (n->tag == T_input) for (q = t; *q; q++) if (*q == '\n' || *q == '\r') *q = ' '; set_value(n, v, c, t, (int)strlen(t), v + c); free(t); return 1; }
    if (k.key == K_LEFT) { if (c) do c--; while (c && (v[c] & 0xC0) == 0x80); n->caret = c; V.caret_of = 0; again(n); return 1; } if (k.key == K_RIGHT) { if (c < l) do c++; while (c < l && (v[c] & 0xC0) == 0x80); n->caret = c; V.caret_of = 0; again(n); return 1; } if (k.key == K_HOME || k.key == K_END) { n->caret = k.key == K_HOME ? 0 : l; V.caret_of = 0; again(n); return 1; }
    if (k.key == K_DEL) { int e = c; if (e < l) do e++; while (e < l && (v[e] & 0xC0) == 0x80); { char *t = strdup(v + e); set_value(n, v, c, "", 0, t); free(t); } return 1; }
    if (k.ch == 8) { int b = c; if (b) do b--; while (b && (v[b] & 0xC0) == 0x80); { char *t = strdup(v); set_value(n, t, b, "", 0, t + c); free(t); } return 1; }
    if (k.ch == '\n') { if (n->tag == T_textarea) { char *t = strdup(v); set_value(n, t, c, "\n", 1, t + c); free(t); return 1; } if (!typed) submit(form_of(n), 0); return 1; } if (k.ctrl && k.ch == 'u') { set_value(n, "", 0, "", 0, ""); return 1; }
    if (k.ch >= 32 && !k.ctrl) { char b[8], *t = strdup(v); int m = 0, u = k.ch; if (u < 0x80) b[m++] = u; else if (u < 0x800) b[m++] = 0xC0 | u >> 6, b[m++] = 0x80 | (u & 63); else b[m++] = 0xE0 | u >> 12, b[m++] = 0x80 | (u >> 6 & 63), b[m++] = 0x80 | (u & 63); set_value(n, t, c, b, m, t + c); free(t); return 1; } return 0;
}
void page_next(int d) {                                              /* Tab: on to the next link or field, starting with what is on the screen */
    Node *n, *o = V.p ? V.p->focus : 0, *best = 0; float x, y, w, h; int pass_ = 0; if (!V.p) return; if (o && node_rect(o, &x, &y, &w, &h) && ((y + h) * V.zoom < V.sy || y * V.zoom > V.sy + V.h)) o = 0;
    for (n = V.p->doc; n; n = next_node(n, V.p->doc)) { if (!can_press(n) || !node_rect(n, &x, &y, &w, &h) || w < 1) { if (n == o) pass_ = 1; continue; } if (o) { if (n == o) { pass_ = 1; if (d < 0) break; continue; } if (d > 0 ? pass_ : 1) { best = n; if (d > 0) break; } } else if (d > 0 ? y * V.zoom >= V.sy : (y + h) * V.zoom <= V.sy + V.h) { best = n; if (d > 0) break; } }
    if (!best) return; if (js_live()) js_do("tab", best, 0, 0, 0, 0); else focus(best); if (node_rect(best, &x, &y, &w, &h)) { if (y * V.zoom < V.sy + 20) go_to((int)(y * V.zoom) - V.h / 3); else if ((y + h) * V.zoom > V.sy + V.h - 20) go_to((int)((y + h) * V.zoom) - V.h * 2 / 3); } if (best->tag == T_a) { char u[1024]; url_join(V.p->base ? V.p->base : V.p->url, attr(best, A_href), u, sizeof u); set_status(C_SUB, "%s", u); }
}
void page_hand(void) { V.alone = 0; }                                /* the address comes from the keyboard */
int page_enter(void) { V.alone = 0; Node *n = V.p ? V.p->focus : 0; if (!n) return 0; if (js_live()) js_do("click", n, 0, 0, 0, 0); else press(n); return 1; }
void page_glide(int d) { int m = maxy(), to; V.hold = 0; { to = V.sy + V.glide + d; if (to < 0) to = 0; if (to > m) to = m; V.glide = to - V.sy; V.glided = 0; } }
void page_side(int d) { int m = maxx(), x = V.sx + d; if (x > m) x = m; if (x < 0) x = 0; if (x != V.sx) { V.sx = x; all_new(); } }

/* ---------------------------------------------------------------- selecting */
static Box *spot(int x, int y, int *o) { int cx, cy; canvas_place(&cx, &cy); return text_at(V.p, (x - cx + V.sx) / V.zoom, (y - cy + V.sy) / V.zoom, o); }
int page_select(Key k) {
    int o, cy, cx; Box *b; Page *p = V.p; if (!p || V.menu) return 0;
    if (k.key == K_HOLD || k.key == K_DCLICK) { int a, e; b = spot(ev_x, ev_y, &o); if (!b) return 0; for (a = o; a > 0 && b->s[a - 1] != ' ' && b->s[a - 1] != '\n'; a--); for (e = o; e < b->len && b->s[e] != ' ' && b->s[e] != '\n'; e++); p->sel0 = p->sel1 = b; p->so0 = a; p->so1 = e; all_new(); return 1; }
    canvas_place(&cx, &cy); if (ev_y - cy < 8) page_glide(-40); else if (ev_y - cy > V.h - 8) page_glide(40);
    { static int lx = -1, ly; if (!p->sel0 || (!sys.touch && (ev_sx != lx || ev_sy != ly))) { lx = ev_sx; ly = ev_sy; b = spot(ev_sx, ev_sy, &o); if (!b) return 0; p->sel0 = b; p->so0 = o; p->sel1 = 0; } } b = spot(ev_x, ev_y, &o); if (!b) return 0; if (b == p->sel1 && o == p->so1) return 1; p->sel1 = b; p->so1 = o; all_new(); return 1;
}
char *page_selected(void) { return V.p && V.p->sel0 ? sel_text(V.p) : 0; }
void page_unselect(void) { if (!V.p || !V.p->sel0) return; V.p->sel0 = V.p->sel1 = 0; if (canvas_shown()) all_new(); else later(DO_PAINT); }
int page_find(const char *t, int d) { int ok; Box *b, *c; float x, y; if (!V.p) return 0; ok = find_text(V.p, t, d); if (!ok) { page_unselect(); return 0; } for (b = V.p->sel0, c = b->parent; c && c->kind == B_INLINE; c = c->parent); if (c) { int i, Y; box_place(c, &x, &y); for (i = 0; i < c->nfr; i++) if (c->fr[i].kind == 0 && c->fr[i].b == b && c->fr[i].s - b->s <= V.p->so0 && c->fr[i].s - b->s + c->fr[i].n > V.p->so0) { y += c->b[0] + c->p[0] + c->fr[i].base; break; } Y = (int)(y * V.zoom); if (Y < V.sy + 40 || Y > V.sy + V.h - 40) { int to = Y - V.h / 3, m = maxy(); V.sy = to < 0 ? 0 : to > m ? m : to; } } all_new(); return 1; }

/* ---------------------------------------------------------------- for web.wren */
const char *page_info(int what) {
    static char b[300]; switch (what) { case 0: return V.going[0] ? V.going : V.url; case 1: return V.np ? V.np->title : V.p ? V.p->title : ""; case 2: return V.msg;
    case 3: snprintf(b, sizeof b, "%d of %d files, %d KB, %d ms to the first picture; %d elements, %d boxes, %d rules, %d x %d; scrolling %d.%d ms a picture", V.came, V.asked, (int)(V.bytes >> 10), V.ms, V.p ? V.p->elements : 0, V.p ? V.p->boxes : 0, V.p ? V.p->nrules : 0, V.p ? (int)V.p->width : 0, V.p ? (int)V.p->height : 0, V.sc_n ? V.sc_us / V.sc_n / 1000 : 0, V.sc_n ? V.sc_us / V.sc_n / 100 % 10 : 0); return b; } return "";
}
int page_state(int what) { switch (what) { case 0: return V.main || V.np || V.nj || V.dec || js_long() ? 1 : 0; case 1: { int m = maxy(); return m ? (int)((i64)V.sy * 100 / m) : 100; } case 2: if (V.main) return V.main->size > 0 ? 10 + (int)((i64)V.main->got * 20 / V.main->size) : 5; return V.asked ? 30 + (V.came - V.ndec > 0 ? V.came - V.ndec : 0) * 70 / V.asked : 30; case 3: return V.p && V.p->focus && typable(V.p->focus); case 4: return V.menu != 0; case 5: return V.p ? (int)(V.sy / V.zoom) : 0; case 6: return page_fonts(); case 7: return V.reader; case 8: return maxy(); case 9: return V.h; case 10: return js_switch(-1); case 11: return js_live() ? J.state == 3 ? 3 : js_error(V.p)[0] ? 2 : 1 : 0; } return 0; }
void page_reader(int on) { V.reader = on; }
int page_save(const char *f) { return V.html ? write_file(f, V.html, V.nhtml) : 0; }
