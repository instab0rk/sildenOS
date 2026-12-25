/* SildenWeb's page engine: HTML (dom.c), CSS (css.c), layout (layout.c), drawing (paint.c), letters (font.c), pictures (image.c).
 * It knows nothing about the network, the keyboard or the screen: page.c in the kernel gives it text and takes pixels.
 * It also runs on Arch, in tests/host/web_host.c, which draws a page into a PNG file. */
#ifndef WEB_H
#define WEB_H
#ifdef WEB_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <math.h>
#include <strings.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int16_t i16; typedef int32_t i32; typedef int64_t i64;
#define stricmp strcasecmp
#define strnicmp strncasecmp
static inline char *strlwr(char *s) { char *p; for (p = s; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32; return s; }
#else
#include "../kernel/silden.h"
#include <limits.h>
#define floorf(x) ((float)floor(x))
#define ceilf(x) ((float)ceil(x))
#define sqrtf(x) ((float)sqrt(x))
#define fabsf(x) ((float)fabs(x))
#define fminf(a, b) ((float)fmin(a, b))
#define fmaxf(a, b) ((float)fmax(a, b))
#define sinf(x) ((float)sin(x))
#define cosf(x) ((float)cos(x))
#define tanf(x) ((float)tan(x))
#define atan2f(y, x) ((float)atan2(y, x))
#define acosf(x) ((float)acos(x))
#define fmodf(x, y) ((float)fmod(x, y))
#define roundf(x) ((float)round(x))
#define powf(x, y) ((float)pow(x, y))
#define atof(s) strtod(s, 0)
#endif

/* ---- names: every tag, attribute, class and id is a number ---- */
#define TAGS X(html) X(head) X(body) X(title) X(meta) X(link) X(script) X(noscript) X(base) X(template) X(div) X(span) X(p) X(a) X(img) X(br) X(hr) \
    X(h1) X(h2) X(h3) X(h4) X(h5) X(h6) X(ul) X(ol) X(li) X(dl) X(dt) X(dd) X(table) X(caption) X(colgroup) X(col) X(thead) X(tbody) X(tfoot) X(tr) X(td) X(th) \
    X(form) X(input) X(button) X(select) X(option) X(optgroup) X(textarea) X(label) X(fieldset) X(legend) X(b) X(strong) X(i) X(em) X(u) X(s) X(del) X(ins) X(strike) \
    X(small) X(big) X(sub) X(sup) X(code) X(kbd) X(samp) X(tt) X(pre) X(blockquote) X(q) X(cite) X(var) X(dfn) X(abbr) X(mark) X(time) X(center) X(font) X(nobr) X(wbr) \
    X(article) X(section) X(nav) X(aside) X(header) X(footer) X(main) X(figure) X(figcaption) X(address) X(details) X(summary) X(dialog) X(hgroup) X(menu) X(search) \
    X(iframe) X(object) X(embed) X(video) X(audio) X(source) X(track) X(picture) X(canvas) X(svg) X(math) X(map) X(area) X(param) X(frame) X(frameset) X(noframes) X(progress) X(meter) X(output) X(datalist) X(slot)
#define ATTRS A(id) A(class) A(style) A(href) A(src) A(srcset) A(sizes) A(alt) A(name) A(value) A(type) A(rel) A(media) A(width) A(height) A(align) A(valign) A(bgcolor) A(color) A(face) A(size) \
    A(border) A(cellpadding) A(cellspacing) A(colspan) A(rowspan) A(checked) A(selected) A(disabled) A(hidden) A(open) A(action) A(method) A(content) A(charset) A(placeholder) A(start) A(lang) A(dir) \
    A(background) A(nowrap) A(target) A(viewBox) A(max) A(min) A(multiple) A(rows) A(cols) A(loading) A(readonly) A(reversed) A(enctype) A(async) A(defer) A(nomodule)
enum { T_NONE,
#define X(n) T_##n,
TAGS
#undef X
T_LAST };
enum { A_FIRST = T_LAST,
#define A(n) A_##n,
ATTRS
#undef A
A_LAST };
#define T_style A_style                                          /* one name, one number: it is a tag as well as an attribute */
int atom(const char *s, int n);                                  /* n < 0: the whole string */
int atom_find(const char *s, int n);                             /* 0 when nothing has that name yet */
const char *atom_name(int a);

/* ---- the document ---- */
typedef struct Style Style; typedef struct Box Box; typedef struct Image Image; typedef struct Page Page;
typedef struct { int name; char *val; } Attr;
enum { N_ELEM = 1, N_TEXT, N_DOC, N_COMMENT, N_FRAG };                /* comments and fragments only on pages with scripts */
typedef struct Node {                                             /* tpl: what is in a <template>, kept apart from the page */
    u8 type, checked, focus, closed, open; short nattr, ncls; int tag, id;       /* closed: a <details> that is shut, a <script> that has had its turn. open: an <svg> whose contents are nodes */
    struct Node *parent, *first, *last, *prev, *next;
    Attr *attr; int *cls; char *text; int len;                    /* text: of a text node; of a script, style, svg: what is between the tags */
    char *value;                                                  /* what a form field holds now, malloc'ed */
    Style *st, *before, *after; Box *box; Image *img; void *js; struct Node *tpl; int caret;
} Node;
char *attr(Node *n, int name);                                   /* 0 when it has none */
void attr_set(Page *p, Node *n, int name, const char *val);
Node *node_new(Page *p, int type, int tag); void node_add(Node *parent, Node *c, Node *before); void node_remove(Node *n);
void html_parse(Page *p, Node *into, const char *s, int n);      /* a whole page, or a piece of one into an element */
Node *next_node(Node *n, Node *top);                             /* in the order of the text; 0 at the end */
char *node_text(Page *p, Node *n);
int is_block_tag(int t);

/* ---- CSS ---- */
typedef struct FontFace FontFace;
enum { L_AUTO, L_LEN, L_NONE, L_MIN, L_MAX, L_FIT, L_FR };
typedef struct { float px, pct; u8 t; } Len;                     /* L_LEN: px + pct percent of what is around it */
enum { D_NONE, D_INLINE, D_BLOCK, D_INLINE_BLOCK, D_FLEX, D_INLINE_FLEX, D_GRID, D_INLINE_GRID, D_TABLE, D_INLINE_TABLE, D_ROWGROUP, D_ROW, D_CELL, D_CAPTION, D_COL, D_LIST_ITEM, D_CONTENTS, D_FLOW_ROOT };
enum { POS_STATIC, POS_REL, POS_ABS, POS_FIXED, POS_STICKY };
enum { AL_AUTO, AL_START, AL_END, AL_CENTER, AL_STRETCH, AL_BASELINE, AL_BETWEEN, AL_AROUND, AL_EVENLY };
enum { TA_LEFT, TA_RIGHT, TA_CENTER, TA_JUSTIFY };
enum { WS_NORMAL, WS_NOWRAP, WS_PRE, WS_PREWRAP, WS_PRELINE };
enum { VA_BASE, VA_SUB, VA_SUPER, VA_TOP, VA_MIDDLE, VA_BOTTOM, VA_TTOP, VA_TBOTTOM, VA_LEN };
enum { BS_NONE, BS_SOLID, BS_DASHED, BS_DOTTED, BS_DOUBLE, BS_INSET, BS_OUTSET };
enum { LS_NONE, LS_DISC, LS_CIRCLE, LS_SQUARE, LS_DECIMAL, LS_ALPHA, LS_UALPHA, LS_ROMAN, LS_UROMAN };
typedef struct { float angle, cx, cxp, cy, cyp, rx, ry; u8 circle, ext; u8 radial, corner, n, repeat; u32 c[12]; float at[12]; } Gradient;      /* angle in degrees, 0: upwards. radial: 1 around cx, cy (pixels and percent), 2 a turn around it. ext: 0 to the farthest corner, 1 closest side, 2 farthest side, 3 closest corner, 4 rx, ry */
typedef struct Bg { struct Bg *next; Gradient *g; const char *url; Image *img; Len x, y, w, h; u8 size, rx, ry, clip; } Bg;       /* size: 0 w, h; 1 cover; 2 contain */
typedef struct { Len a, b; } Track;                              /* minmax(a, b); a plain size has both the same */
typedef struct { int n, fill_at, fill_n; u8 fit; Track *t; int nnames; struct { int name, line; } *names; } Tracks;       /* fill_at: a part that repeats as often as there is room */
typedef struct { int n, m; int *cell; } Areas;                   /* grid-template-areas: n rows, m columns of names */
typedef struct Vars { struct Vars *up; int cap; struct { int name; const char *val; } *h; } Vars;
typedef struct Shadow { struct Shadow *next; float x, y, blur, spread; u32 c; u8 inset; } Shadow;
struct Style {
    /* inherited (copied from the parent) */
    u32 color; float fsize, lheight, lspace, wspace, indent; Vars *vars; short weight; u8 family, italic, align, ws, upper, lstype, lsinside, hidden, wbreak, rtl, collapse, cursor, dark;     /* lheight: below 0 a multiple of the letter size */
    float bspace; u32 fill; u8 fillset; FontFace *face;               /* face: the first one of its family, when the page brings its own letters */
    /* not inherited from here on */
    u8 display, pos, flt, clear, border_box, clip, valign, deco, fit, tfixed, clamp, nosel, plain;        /* plain: appearance: none */
    u8 bgclip;
    float valen, opacity, ratio, ratio2, tx, ty, txp, typ, scale; int z; u8 zauto, stack; Len w, h, minw, maxw, minh, maxh, m[4], p[4], pin[4], rad[4]; float bw[4]; u8 bs[4]; u32 bc[4];      /* top, right, bottom, left */
    u32 bg, decoc, outc; float outw, outo; Bg *bgs; Shadow *shadow;
    u8 fdir, fwrap, frev, fwrev, justify, items, self, content, jitems, jself, dense, aflow; float grow, shrink, gapx, gapy; Len basis; int order;
    Tracks *cols, *rows; Areas *areas; Track acol, arow; short gs[4], ge[4]; int garea;           /* gs: row start, column start; ge: ends. 1000 + n: span n */
    const char *text; int gname[4];                                    /* content: */
};
typedef struct { short prop; u8 imp; const char *val; } Decl;
typedef struct Sel Sel;
typedef struct { Sel *sel; Decl *d; int nd; u64 key; } Rule;      /* key: the later one in the cascade is the larger one */
void css_sheet(Page *p, const char *s, int n, const char *base, int ua);
void style_all(Page *p);
u32 css_color(const char *s, u32 cur, int *ok);
int css_media(Page *p, const char *q, int n);
Node *css_find(Page *p, Node *top, const char *sel, int all, Node ***list, int *n);      /* querySelector */
int css_matches(Page *p, Node *n, const char *sel);
const char *css_url(Page *p, const char *base, const char *s, int n);

/* ---- letters ---- */
enum { F_SANS, F_SERIF, F_MONO, F_SYMBOLS };
int font_load(int family, int bold, int italic, const u8 *data, int n);       /* keeps data */
struct FontFace { struct FontFace *next; int name, state, nr; short w0, w1; u8 italic, var; const char *url; struct { int a, b; } *r; u8 *data; void *face; };      /* an @font-face. state: 0 not needed so far, 4 wanted, 1 on its way, 2 there, 3 failed. r: the letters it is for */
int font_arrived(FontFace *f, const u8 *d, int n);                /* the file, as it came */
void font_forget(FontFace *f); u8 *font_unpack(const u8 *d, int n, int *on);
void brotli_dictionary(const u8 *d); int brotli_ready(void); u8 *brotli(const u8 *in, int n, int *on, int max);
void font_metrics(const Style *s, float *asc, float *desc, float *xh);
float text_width(const Style *s, const char *t, int n);
int text_fit(const Style *s, const char *t, int n, float w);     /* how many bytes fit into w */
struct Canvas; void text_draw(struct Canvas *c, const Style *s, float x, float base, const char *t, int n, u32 color);
int utf8_get(const char *s, int n, int *c);                      /* bytes used */

/* ---- pictures ---- */
struct Image { Image *next; char *url; int state, w, h, refs, vector; u32 *px; int cw, ch; u32 *cache; u8 *src; int nsrc; float fw, fh; };      /* state: 0 not asked for, 1 on its way, 2 there, 3 failed. px: straight ARGB */
int image_decode(Image *i, const u8 *d, int n);                  /* safe on any thread */
void image_free(Image *i); u32 *image_scaled(Image *i, int w, int h);
char *svg_text(Page *p, Node *n, u32 color, float *w, float *h);

/* ---- boxes ---- */
enum { B_BLOCK, B_INLINE, B_TEXT, B_REPL, B_BR, B_MARKER };
typedef struct Frag { Box *b; float x, y, w, h, base; const char *s; int n; u8 kind, first, last; } Frag;       /* kind: 0 text, 1 the background of an inline box. Within the block's border box */
typedef struct { float y, h; int f0, f1; } Line;
struct Box {
    Node *n; Style *st; Box *parent, *first, *last, *next, *absnext, *abs; u8 kind, disp, anon, bfc, inl, oof, isfix, done, noimg; short span, rspan, col; int num;
    float x, y, w, h, m[4], b[4], p[4], mn, mx, base, sx, sy, oy0, oy1, ox0, ox1;            /* x, y: from the parent's border box; oy: how far its contents reach */
    const char *s; int len; Frag *fr; int nfr; Line *ln; int nln, frcap, lncap; float cw_, res_;
    struct { float cw, ch, fw, fh, w, h, base; u8 fit; } mc[3]; u8 nmc, now, esc;             /* sizes that it came out with before; now: 1 + the one that its contents are laid out for. esc: something inside is placed by a box further out */
};
void layout(Page *p);
Box *box_at(Page *p, float x, float y, Node **n);
void box_place(Box *b, float *x, float *y);
int node_rect(Node *n, float *x, float *y, float *w, float *h);    /* where it is; 0 when it is not shown */
Box *text_at(Page *p, float x, float y, int *off);                /* the letter that is closest to a place */
char *sel_text(Page *p); int find_text(Page *p, const char *what, int dir);      /* what is selected (malloc'ed); selects the next place where something stands */

/* ---- drawing ---- */
typedef struct Canvas { u32 *px; int w, h, stride; float ox, oy; int x0, y0, x1, y1; } Canvas;      /* ox, oy: the page position of the left upper corner, in pixels */
void paint(Page *p, Canvas *c);
void draw_rect(Canvas *c, float x, float y, float w, float h, u32 color);

struct Page {
    void *mem, *lmem, *smem, *rmem, *selc; Node *doc, *html, *body, *head, *focus; char *url, *base, title[200]; float vw, vh, zoom;      /* vw, vh: the window in CSS pixels; zoom: real pixels for one of them */
    Rule *rules; int nrules, caprules, norder; void *index; Box *root; float width, height; u32 bg; Image *images; int dark, js, quirks;
    struct { char *url; int state; char *text; int n; Node *node; } sheet[256]; int nsheet; int refresh; char refresh_to[1024];
    int elements, boxes; Box *sel0, *sel1; int so0, so1; char *err;
    FontFace *faces; Rule *all; void *stcache; int layers[64]; int nlayers; int fetched; struct Js *J; int dirty, relaid;       /* dirty: what scripts changed since the last layout: 1 texts, 2 anything that styles depend on, 4 style sheets, 8 addresses of pictures. relaid: counts the layouts that they caused */
};
Page *page_new(const char *url, float vw, float vh, float zoom, int dark); void web_free(Page *p);
void *pa(Page *p, size_t n); char *pstr(Page *p, const char *s, int n);          /* memory that lives as long as the page */
void url_join(const char *base, const char *link, char *o, int n);
Image *page_image(Page *p, const char *url);
int page_collect(Page *p);                                       /* finds style sheets and pictures that have to be fetched */
void sheet_imports(Page *p, int k);                               /* call it when a sheet has arrived */
u8 *data_url(const char *u, int *n, char *type, int tn);
char *css_vars(Page *p, const char *v, Style *s); void css_reset(Page *p);                                          /* another window size, or another sheet: all rules are read anew by the next style_all() */
void arena_free(void *m); char *node_html(Page *p, Node *n, int inner);      /* back into HTML; malloc'ed */
void page_ready(Page *p);                                        /* style + layout */
#endif
