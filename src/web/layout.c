/* Layout: the document and its styles -> boxes with places and sizes, in CSS pixels. Block, inline, float, position, flex, grid, table. */
#include "web.h"
void *pl(Page *p, size_t n); char *pls(Page *p, const char *s, int n); void pl_free(Page *p);
#define pa pl
#define pstr pls
static Page *P; static int relin;
typedef struct { float x0, x1, y0, y1; u8 side; } Fl;
typedef struct { Fl *f; int n, cap; } Flt;                       /* the floats of one formatting context */
typedef struct { float cw, ch, fw, fh; Flt *fl; float fx, fy; u8 fit; } Cn;       /* what is around: content size (ch < 0: not known), sizes that are given (fw, fh >= 0), floats and where this box is among them. fit: as wide as its contents */
static void lay(Box *b, Cn *c);
static float fmx(float a, float b) { return a > b ? a : b; } static float fmn(float a, float b) { return a < b ? a : b; }
static float len(const Len *l, float base) { return l->px + l->pct * base / 100; }

/* ---------------------------------------------------------------- building the boxes */
static Box *box_new(Box *parent, Node *n, Style *s, int kind) { Box *b = pa(P, sizeof *b); b->n = n; b->st = s; b->kind = kind; b->disp = s->display; b->parent = parent; b->span = b->rspan = 1; b->mn = -1; b->base = -1; P->boxes++; if (parent) { if (parent->last) parent->last->next = b; else parent->first = b; parent->last = b; } return b; }
static Style *anon_style(const Style *up, int disp) { static Style z; Style *s = pa(P, sizeof *s); if (!z.fsize) { int i; z.opacity = 1; z.zauto = 1; z.scale = 1; z.shrink = 1; z.maxw.t = z.maxh.t = L_NONE; for (i = 0; i < 4; i++) z.p[i].t = z.m[i].t = z.rad[i].t = L_LEN; z.fsize = 1; } *s = z; memcpy(s, up, offsetof(Style, display)); s->display = disp; return s; }
static int is_float(Box *b) { return b->kind != B_TEXT && b->st->flt && !b->oof; }
static int out_of_flow(Box *b) { return b->oof || is_float(b); }
static int blocky(int d) { return d == D_BLOCK || d == D_FLEX || d == D_GRID || d == D_TABLE || d == D_LIST_ITEM || d == D_FLOW_ROOT || d == D_ROWGROUP || d == D_ROW || d == D_CELL || d == D_CAPTION; }
static int block_level(Box *b) { return (b->kind == B_BLOCK || b->kind == B_REPL) && blocky(b->disp); }
static int to_block(int d) { return d == D_INLINE || d == D_INLINE_BLOCK ? D_BLOCK : d == D_INLINE_FLEX ? D_FLEX : d == D_INLINE_GRID ? D_GRID : d == D_INLINE_TABLE ? D_TABLE : d; }
static int is_ws(int c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r' || c == '\f'; }
static void upcase(char *s, int n, int how) {                      /* only what keeps its length: ASCII, and the letters of Latin-1, Greek and Cyrillic that do */
    int i, start = 1; for (i = 0; i < n; i++) { u8 c = s[i]; if (how == 1 || (how == 3 && start)) { if (c >= 'a' && c <= 'z') s[i] = c - 32; else if (c == 0xC3 && i + 1 < n && (u8)s[i + 1] >= 0xA0 && (u8)s[i + 1] != 0xB7 && (u8)s[i + 1] != 0xBF) s[i + 1] -= 0x20; } else if (how == 2) { if (c >= 'A' && c <= 'Z') s[i] = c + 32; else if (c == 0xC3 && i + 1 < n && (u8)s[i + 1] >= 0x80 && (u8)s[i + 1] < 0x9F && (u8)s[i + 1] != 0x97) s[i + 1] += 0x20; } start = is_ws(c) || c == '-' || c == '('; }
}
static Box *text_box(Box *parent, Node *n, Style *s, const char *t, int len_) {
    char *o = pa(P, len_ + 1); int i, k = 0, keep = s->ws == WS_PRE || s->ws == WS_PREWRAP, any = 0; Box *b; if (keep) { memcpy(o, t, len_); k = len_; any = len_ > 0; }
    else for (i = 0; i < len_; i++) { if (is_ws((u8)t[i])) { if (s->ws == WS_PRELINE && t[i] == '\n') { while (k && o[k - 1] == ' ') k--; o[k++] = '\n'; any = 1; continue; } if (!k || (o[k - 1] != ' ' && o[k - 1] != '\n')) o[k++] = ' '; } else o[k++] = t[i], any = 1; }
    if (!k) return 0; if (!any && (parent->disp == D_FLEX || parent->disp == D_GRID || parent->disp == D_INLINE_FLEX || parent->disp == D_INLINE_GRID || parent->disp == D_TABLE || parent->disp == D_ROW || parent->disp == D_ROWGROUP)) return 0;
    if (s->upper) upcase(o, k, s->upper); b = box_new(parent, n, s, B_TEXT); b->s = o; b->len = k; b->disp = D_INLINE; b->noimg = !any; b->num = P->boxes; return b;
}
static void build(Node *n, Box *parent); void fix_block(Box *b);
static void pseudo(Node *n, Style *s, Box *parent) {
    char buf[600]; int k = 0; const char *c = s->text; Box *b; if (s->display == D_NONE) return; b = box_new(parent, n, s, blocky(s->display) || s->display == D_INLINE_BLOCK || s->display == D_INLINE_FLEX || s->display == D_INLINE_GRID || s->pos >= POS_ABS && s->pos != POS_STICKY || s->flt ? B_BLOCK : B_INLINE); if (b->kind == B_BLOCK && (s->pos == POS_ABS || s->pos == POS_FIXED || s->flt)) b->disp = to_block(b->disp); b->oof = s->pos == POS_ABS || s->pos == POS_FIXED; b->isfix = s->pos == POS_FIXED; if (parent->disp == D_FLEX || parent->disp == D_GRID || parent->disp == D_INLINE_FLEX || parent->disp == D_INLINE_GRID) b->kind = B_BLOCK, b->disp = to_block(b->disp);
    while (*c && k < 580) {
        if (*c == '"' || *c == '\'') { char q = *c++; while (*c && *c != q && k < 580) { if (*c == '\\' && c[1]) { c++; if (isxdigit((u8)*c)) { int v = 0, i; for (i = 0; i < 6 && isxdigit((u8)*c); i++, c++) v = v * 16 + (isdigit((u8)*c) ? *c - '0' : (*c | 32) - 'a' + 10); if (*c == ' ') c++; if (v < 0x80) buf[k++] = v; else if (v < 0x800) buf[k++] = 0xC0 | v >> 6, buf[k++] = 0x80 | (v & 63); else if (v < 0x10000) { buf[k++] = 0xE0 | v >> 12, buf[k++] = 0x80 | (v >> 6 & 63), buf[k++] = 0x80 | (v & 63); } else if (v < 0x110000) buf[k++] = 0xF0 | v >> 18, buf[k++] = 0x80 | (v >> 12 & 63), buf[k++] = 0x80 | (v >> 6 & 63), buf[k++] = 0x80 | (v & 63); continue; } } buf[k++] = *c++; } if (*c) c++; }
        else if (!strncmp(c, "attr(", 5)) { const char *e = strchr(c, ')'), *a = c + 5, *z; int id; if (!e) break; for (z = a; z < e && *z != ',' && *z != ' '; z++); id = atom_find(a, (int)(z - a)); if (id && (a = attr(n, id))) { int l = (int)strlen(a); if (l > 580 - k) l = 580 - k; memcpy(buf + k, a, l); k += l; } c = e + 1; }
        else if (!strncmp(c, "url(", 4)) { const char *e = strchr(c, ')'); char u[2100]; if (!e) break; { const char *a = c + 4, *z = e; if (*a == '"' || *a == '\'') a++, z--; snprintf(u, sizeof u, "%.*s", (int)(z - a > 2000 ? 2000 : z - a), a); } { Box *i = box_new(b, n, anon_style(s, D_INLINE_BLOCK), B_REPL); i->noimg = 2; i->s = pstr(P, u, -1); } c = e + 1; }
        else if (!strncmp(c, "open-quote", 10)) k += sprintf(buf + k, "\xe2\x80\x9c"), c += 10; else if (!strncmp(c, "close-quote", 11)) k += sprintf(buf + k, "\xe2\x80\x9d"), c += 11; else if (*c == '/') break; else if (isalpha((u8)*c)) { while (*c && *c != ' ' && *c != '(') c++; if (*c == '(') { while (*c && *c != ')') c++; if (*c) c++; } } else c++;
    }
    if (k) text_box(b, n, s, pstr(P, buf, k), k); if (b->kind == B_BLOCK) { fix_block(b); b->bfc = b->oof || s->flt || s->clip || b->disp != D_BLOCK || (parent->disp != D_BLOCK && parent->disp != D_LIST_ITEM && parent->disp != D_INLINE); }
}
/* boxes around what CSS says cannot stand where it does: loose text between blocks, cells without a row ... */
static Box *wrap(Box *b, Box **prev, Box *from, Box *to, int disp) {       /* from ... to (included) get a parent of their own */
    Box *a = pa(P, sizeof *a), *k; a->st = anon_style(b->st, disp); a->n = 0; a->anon = 1; a->kind = B_BLOCK; a->disp = disp; a->parent = b; a->span = a->rspan = 1; a->mn = -1; a->base = -1; a->first = from; a->last = to; a->next = to->next; to->next = 0; if (*prev) (*prev)->next = a; else b->first = a; if (b->last == to) b->last = a; for (k = from; k; k = k->next) k->parent = a; P->boxes++; return a;
}
static void fix_table(Box *b) {
    Box *k, *prev = 0, *n;
    for (k = b->first; k; k = n) {
        Box *t = k; int ok = k->oof || (b->disp == D_ROW ? k->disp == D_CELL && k->kind != B_TEXT : b->disp == D_ROWGROUP ? k->disp == D_ROW : k->disp == D_ROW || k->disp == D_ROWGROUP || k->disp == D_CAPTION || k->disp == D_COL); n = k->next; if (ok || k->kind == B_TEXT && k->noimg) { if (!ok) { if (prev) prev->next = n; else b->first = n; if (b->last == k) b->last = prev; continue; } prev = k; continue; }
        for (;;) { Box *q = t->next; int good; if (!q) break; good = q->oof || (b->disp == D_ROW ? q->disp == D_CELL && q->kind != B_TEXT : q->disp == D_ROW || q->disp == D_ROWGROUP || q->disp == D_CAPTION || q->disp == D_COL); if (good) break; t = q; } n = t->next;
        prev = wrap(b, &prev, k, t, b->disp == D_ROW ? D_CELL : D_ROW); if (b->disp != D_ROW) fix_table(prev); else fix_block(prev);
    }
}
void fix_block(Box *b) {
    Box *k, *prev, *n; int blocks = 0, inl = 0; if (b->disp == D_TABLE || b->disp == D_INLINE_TABLE || b->disp == D_ROWGROUP || b->disp == D_ROW) { fix_table(b); return; }
    for (prev = 0, k = b->first; k; prev = k, k = k->next) if (k->disp == D_CELL && k->kind == B_BLOCK || k->disp == D_ROW && k->kind == B_BLOCK || k->disp == D_ROWGROUP && k->kind == B_BLOCK) { Box *t = k; int d = k->disp; while (t->next && (t->next->disp == D_CELL || t->next->disp == D_ROW || t->next->disp == D_ROWGROUP || t->next->kind == B_TEXT && t->next->noimg && t->next->next && t->next->next->disp == d)) t = t->next; k = wrap(b, &prev, k, t, D_TABLE); fix_table(k); }
    if (b->disp == D_FLEX || b->disp == D_GRID || b->disp == D_INLINE_FLEX || b->disp == D_INLINE_GRID) { for (prev = 0, k = b->first; k; prev = k, k = k->next) if (k->kind == B_TEXT || k->kind == B_BR || k->kind == B_INLINE) { Box *t = k; while (t->next && (t->next->kind == B_TEXT || t->next->kind == B_BR || t->next->kind == B_INLINE)) t = t->next; k = wrap(b, &prev, k, t, D_BLOCK); k->inl = 1; } return; }
    for (k = b->first; k; k = k->next) if (out_of_flow(k)) continue; else if (block_level(k)) blocks = 1; else if (!(k->kind == B_TEXT && k->noimg)) inl = 1;
    if (!blocks) { b->inl = 1; return; }
    for (prev = 0, k = b->first; k; k = n) {
        Box *t; int real = 0; n = k->next; if (block_level(k) || out_of_flow(k)) { prev = k; continue; }
        for (t = k; ; t = t->next) { if (!out_of_flow(t) && !(t->kind == B_TEXT && t->noimg && t->st->ws != WS_PRE && t->st->ws != WS_PREWRAP)) real = 1; if (!t->next || block_level(t->next)) break; }
        if (!real) { if (k->kind == B_TEXT) { if (prev) prev->next = n; else b->first = n; if (b->last == k) b->last = prev; } else prev = k; continue; }
        n = t->next; k = wrap(b, &prev, k, t, D_BLOCK); k->inl = 1; prev = k;
    }
}
static int has_block(Box *b) { Box *k; for (k = b->first; k; k = k->next) if (!out_of_flow(k) && (block_level(k) || (k->kind == B_INLINE && has_block(k)))) return 1; return 0; }
static int replaced(Node *n) { switch (n->tag) { case T_img: case T_svg: case T_video: case T_canvas: case T_iframe: case T_input: case T_textarea: case T_select: case T_embed: case T_progress: case T_meter: case T_audio: return 1; case T_object: return attr(n, A_type) && !strncmp(attr(n, A_type), "image", 5); } return 0; }
static void build(Node *n, Box *parent) {
    Style *s; Box *b; Node *c; int kind, d;
    if (n->type == N_COMMENT) return;
    if (n->type == N_TEXT) { Style *t = n->parent->st; if (t) text_box(parent, n, parent->kind == B_BLOCK && parent->st == t || 1 ? t : t, n->text, n->len); return; }
    s = n->st; if (!s || s->display == D_NONE || s->nosel == 2 && s->pos == POS_ABS) return;
    if (n->tag == T_br) { box_new(parent, n, s, B_BR); return; } if (n->tag == T_wbr) { box_new(parent, n, s, B_TEXT)->s = "\xe2\x80\x8b"; parent->last->len = 3; return; }
    d = s->display; if (d == D_CONTENTS && !replaced(n)) { if (n->before) pseudo(n, n->before, parent); for (c = n->first; c; c = c->next) build(c, parent); if (n->after) pseudo(n, n->after, parent); return; } if (d == D_COL) { b = box_new(parent, n, s, B_BLOCK); for (c = n->first; c; c = c->next) if (c->type == N_ELEM && c->st && c->st->display == D_COL) box_new(b, c, c->st, B_BLOCK); return; }
    if (s->pos == POS_ABS || s->pos == POS_FIXED || s->flt || parent->disp == D_FLEX || parent->disp == D_GRID || parent->disp == D_INLINE_FLEX || parent->disp == D_INLINE_GRID) d = to_block(d);
    kind = replaced(n) ? B_REPL : d == D_INLINE ? B_INLINE : B_BLOCK; b = box_new(parent, n, s, kind); b->disp = d; b->oof = s->pos == POS_ABS || s->pos == POS_FIXED; b->isfix = s->pos == POS_FIXED; if (!n->box) n->box = b; if (kind == B_INLINE && s->pos == POS_REL) relin = 1;
    if (kind == B_REPL) { if (blocky(d)) { b->kind = B_REPL; } return; }
    if (n->tag == T_td || n->tag == T_th) { char *v = attr(n, A_colspan); if (v && atoi(v) > 0) b->span = atoi(v) > 1000 ? 1000 : atoi(v); v = attr(n, A_rowspan); if (v && atoi(v) > 0) b->rspan = atoi(v) > 1000 ? 1000 : atoi(v); }
    if (n->tag == T_li || d == D_LIST_ITEM) { char *v = attr(n, A_value); if (v && *v) b->num = atoi(v); else { Node *q = n; for (q = n->prev; q && !(q->type == N_ELEM && q->tag == T_li && q->box); q = q->prev); if (q) b->num = q->box->num + 1; else { v = n->parent ? attr(n->parent, A_start) : 0; b->num = v && *v ? atoi(v) : 1; } } }
    if (n->tag == T_summary && n->parent && n->parent->tag == T_details && s->lstype != LS_NONE && s->display != D_FLEX && s->display != D_GRID) { Box *m = box_new(b, n, s, B_TEXT); m->s = n->parent->closed ? "\xe2\x96\xb8 " : "\xe2\x96\xbe "; m->len = 4; m->disp = D_INLINE; }
    if (d == D_LIST_ITEM && s->lsinside && s->lstype != LS_NONE) { char t[24]; if (s->lstype >= LS_DECIMAL) sprintf(t, "%d. ", b->num); else strcpy(t, "\xe2\x80\xa2 "); text_box(b, n, s, pstr(P, t, -1), (int)strlen(t)); }
    if (n->before) pseudo(n, n->before, b);
    for (c = n->first; c; c = c->next) { if (n->tag == T_details && n->closed && !(c->type == N_ELEM && c->tag == T_summary)) continue; build(c, b); }
    if (n->after) pseudo(n, n->after, b);
    if (kind == B_INLINE) { if (has_block(b)) { b->kind = B_BLOCK; b->disp = D_BLOCK; fix_block(b); } } else fix_block(b);
    b->bfc = b->kind == B_BLOCK && (b->oof || s->flt || s->clip || (d != D_BLOCK && d != D_LIST_ITEM) || parent->disp == D_FLEX || parent->disp == D_GRID || parent->disp == D_INLINE_FLEX || parent->disp == D_INLINE_GRID || n == P->html || n->tag == T_fieldset);
}

/* ---------------------------------------------------------------- sizes */
static void edges(Box *b, float cw) { Style *s = b->st; int i; if (b->anon) { return; } for (i = 0; i < 4; i++) { b->m[i] = s->m[i].t == L_LEN ? len(&s->m[i], cw) : 0; b->p[i] = b->disp == D_ROW || b->disp == D_ROWGROUP ? 0 : fmx(0, len(&s->p[i], cw)); b->b[i] = b->disp == D_ROW || b->disp == D_ROWGROUP ? 0 : s->bw[i]; } if (b->disp == D_CELL || b->disp == D_ROW || b->disp == D_ROWGROUP) b->m[0] = b->m[1] = b->m[2] = b->m[3] = 0; if (b->res_) { if ((int)b->res_ & 1) b->b[3] = 0; if ((int)b->res_ & 2) b->b[0] = 0; } }
#define BPW(q_) ((q_)->b[1] + (q_)->b[3] + (q_)->p[1] + (q_)->p[3])
#define BPH(q_) ((q_)->b[0] + (q_)->b[2] + (q_)->p[0] + (q_)->p[2])
static void intrinsic(Box *b, float *mn, float *mx);
/* a length as a border box size; -1 when it says nothing */
static float size_of(Box *b, const Len *l, float base, float bp, int wide) {
    float v; if (l->t == L_LEN) { if (l->pct && base < 0) return -1; v = len(l, base); if (!b->st->border_box || (b->disp == D_TABLE && 0)) v += bp; return fmx(v, bp); }
    if (wide && (l->t == L_MIN || l->t == L_MAX || l->t == L_FIT)) { float a, c; intrinsic(b, &a, &c); return l->t == L_MIN ? a : l->t == L_MAX ? c : fmn(fmx(a, base - b->m[1] - b->m[3]), c); }
    return -1;
}
static float clampw(Box *b, float w, float cw) { float v = size_of(b, &b->st->maxw, cw, BPW(b), 1); if (v >= 0 && w > v) w = v; v = size_of(b, &b->st->minw, cw, BPW(b), 1); if (v >= 0 && w < v) w = v; return w; }
static float clamph(Box *b, float h, float ch) { float v = size_of(b, &b->st->maxh, ch, BPH(b), 0); if (v >= 0 && h > v) h = v; v = size_of(b, &b->st->minh, ch, BPH(b), 0); if (v >= 0 && h < v) h = v; return h; }

/* ---- pictures, fields ---- */
static Image *box_image(Box *b) {
    Node *n = b->n; if (b->noimg == 2) return page_image(P, b->s); if (!n) return 0; if (n->tag == T_svg) { if (!n->img && n->st) { float w, h; char *t = svg_text(P, n, n->st->color, &w, &h); Image *i = calloc(1, sizeof *i); i->src = (u8 *)t; i->nsrc = (int)strlen(t); i->vector = 1; i->state = 2; i->fw = w; i->fh = h; i->w = (int)w; i->h = (int)h; i->url = strdup("svg:"); i->next = P->images; P->images = i; n->img = i; } return n->img; } return n->img;
}
static float g_rw, g_rh;
static void natural(Box *b, float *w, float *h, float *ratio) {   /* how large it is by itself */
    Node *n = b->n; Image *i = box_image(b); float fs = b->st->fsize; *ratio = 0; *w = *h = 0; if (b->noimg == 2) { if (i && i->state == 2) *w = i->fw, *h = i->fh; if (*h) *ratio = *w / *h; return; }
    switch (n->tag) {
    case T_img: case T_embed: case T_object: case T_svg: if (i && i->state == 2) { *w = i->fw; *h = i->fh; if (*h > 0) *ratio = *w / *h; } else { char *a = attr(n, A_width), *c = attr(n, A_height); if (a && c && atof(c) > 0) *ratio = (float)(atof(a) / atof(c)); if (n->tag == T_img && attr(n, A_alt) && *attr(n, A_alt) && (!i || i->state == 3)) { *w = fmn(text_width(b->st, attr(n, A_alt), (int)strlen(attr(n, A_alt))) + 4, 400); *h = fs * 1.3f; *ratio = 0; } } break;
    case T_video: case T_canvas: case T_iframe: *w = 300; *h = 150; { char *a = attr(n, A_width), *c = attr(n, A_height); if (a && c && atof(c) > 0) *ratio = (float)(atof(a) / atof(c)); } if (n->tag != T_iframe && !*ratio) *ratio = n->tag == T_video ? 16 / 9.f : 2; break; case T_audio: *w = 300; *h = 40; break; case T_progress: case T_meter: *w = fs * 10; *h = fs; break;
    case T_textarea: { char *c = attr(n, A_cols), *r = attr(n, A_rows); *w = (c && atoi(c) > 0 ? atoi(c) : 20) * fs * .6f + 16; *h = (r && atoi(r) > 0 ? atoi(r) : 2) * fs * 1.2f; break; }
    case T_select: { Node *o; float m = 0; for (o = n->first; o; o = next_node(o, n)) if (o->type == N_TEXT) { const char *t = o->text; int l = o->len; float v; while (l && is_ws((u8)*t)) t++, l--; while (l && is_ws((u8)t[l - 1])) l--; v = text_width(b->st, t, l); if (v > m) m = v; } *w = m + 20; *h = fs * 1.25f; break; }
    default: { char *t = attr(n, A_type), *v = n->value ? n->value : attr(n, A_value), *z = attr(n, A_size); if (t && (!stricmp(t, "submit") || !stricmp(t, "button") || !stricmp(t, "reset"))) { if (!v) v = !stricmp(t, "submit") ? "Submit" : !stricmp(t, "reset") ? "Reset" : ""; *w = text_width(b->st, v, (int)strlen(v)) + 1; } else if (t && !stricmp(t, "image")) { if (i && i->state == 2) *w = i->fw, *h = i->fh; else *w = 40, *h = 20; if (*h) *ratio = *w / *h; return; } else if (t && (!stricmp(t, "checkbox") || !stricmp(t, "radio"))) { *w = *h = 13; return; } else if (t && !stricmp(t, "color")) *w = 40; else if (t && !stricmp(t, "range")) *w = 129; else *w = (z && atoi(z) > 0 ? atoi(z) : 20) * fs * .574f; *h = fs * 1.2f; if (b->st->lheight > 0) *h = fmx(*h, b->st->lheight); else if (b->st->lheight < 0) *h = fmx(*h * 0 + fs, -b->st->lheight * fs); } }
}
static void repl_size(Box *b, Cn *c) {
    Style *s = b->st; float w, h, r, bw = BPW(b), bh = BPH(b), W, H; natural(b, &w, &h, &r); if (s->ratio > 0 && !(s->ratio2 && r > 0)) r = s->ratio;
    W = c->fw >= 0 ? c->fw : size_of(b, &s->w, c->cw, bw, 0); H = c->fh >= 0 ? c->fh : size_of(b, &s->h, c->ch, bh, 0);
    if (W < 0 && H < 0) { W = w + bw; H = h + bh; { float W2 = clampw(b, W, c->cw), H2; if (W2 != W && r > 0) H = (W2 - bw) / r + bh; W = W2; H2 = clamph(b, H, c->ch); if (H2 != H && r > 0) { W = clampw(b, (H2 - bh) * r + bw, c->cw); } H = H2; } }
    else if (W < 0) { H = clamph(b, H, c->ch); W = clampw(b, r > 0 ? (H - bh) * r + bw : w + bw, c->cw); } else if (H < 0) { W = clampw(b, W, c->cw); H = clamph(b, r > 0 ? (W - bw) / r + bh : h + bh, c->ch); } else W = clampw(b, W, c->cw), H = clamph(b, H, c->ch);
    b->w = fmx(W, bw); b->h = fmx(H, bh); b->base = -1; if (b->n && (b->n->tag == T_input || b->n->tag == T_select) && b->noimg != 2) { float a, d; font_metrics(s, &a, &d, 0); b->base = b->b[0] + b->p[0] + (b->h - bh) / 2 + (a - d) / 2; } if (b->n && b->n->tag == T_input && b->n->nattr && attr(b->n, A_type) && (!stricmp(attr(b->n, A_type), "checkbox") || !stricmp(attr(b->n, A_type), "radio"))) b->base = b->h; (void)g_rw; (void)g_rh;
}

/* ---- how narrow and how wide could it be ---- */
typedef struct { float mn, mx, line, word, sp; } Iw;           /* sp: a space that only counts when something follows */
static int cjk(int c) { return (c >= 0x2E80 && c < 0xA4D0) || (c >= 0xAC00 && c < 0xD7A4) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFEF); }
/* the end of the piece of text that starts at i and cannot be broken */
static int word_end(const char *t, int n, int i) { int c, k, first = i; while (i < n) { u8 q = t[i]; if (q == ' ' || q == '\n' || q == '\t') return i; if (q < 0x80) { i++; if (q == '-' && i - first > 1 && i < n && isalpha((u8)t[i])) return i; continue; } k = utf8_get(t + i, n - i, &c); if (c == 0x200B || c == 0xAD) return i + k; if (cjk(c)) return i == first ? i + k : i; i += k; if ((c == 0x2013 || c == 0x2014) && i < n) return i; } return i; }
static void iw_end(Iw *w) { if (w->word > w->mn) w->mn = w->word; w->word = 0; } static void iw_line(Iw *w) { iw_end(w); if (w->line > w->mx) w->mx = w->line; w->line = w->sp = 0; }
#define IW_SP(w) ((w)->line += (w)->sp, (w)->sp = 0)
static void iw_walk(Box *k, Iw *w, int wrap_) {
    for (; k; k = k->next) {
        float a, b; if (k->oof) continue;
        if (k->kind == B_TEXT) { const Style *s = k->st; int i = 0, e, wr = s->ws != WS_NOWRAP && s->ws != WS_PRE, pre_ = s->ws == WS_PRE || s->ws == WS_PREWRAP || s->ws == WS_PRELINE; while (i < k->len) { if (k->s[i] == '\n' && pre_) { iw_line(w); i++; continue; } if (is_ws((u8)k->s[i])) { float sp = text_width(s, k->s[i] == '\t' ? "\t" : " ", 1); if (s->ws == WS_PRE || s->ws == WS_PREWRAP) w->line += sp; else if (w->line > 0) w->sp = sp; if (wr) iw_end(w); else w->word += sp; i++; continue; } e = word_end(k->s, k->len, i); a = text_width(s, k->s + i, e - i); IW_SP(w); w->line += a; if (s->wbreak && wr) { if (w->mn < s->fsize) w->mn = s->fsize; } else { w->word += a; if (wr && e < k->len && !is_ws((u8)k->s[e])) iw_end(w); } i = e; } continue; }
        if (k->kind == B_BR) { iw_line(w); continue; }
        if (k->kind == B_INLINE) { edges(k, 0); a = k->m[3] + k->b[3] + k->p[3]; if (a > 0) IW_SP(w); w->line += a; w->word += a; iw_walk(k->first, w, wrap_); a = k->m[1] + k->b[1] + k->p[1]; w->line += a; w->word += a; continue; }
        intrinsic(k, &a, &b); a += k->m[1] + k->m[3]; b += k->m[1] + k->m[3]; if (k->st->ws != WS_NOWRAP || 1) iw_end(w); IW_SP(w); w->line += b; if (a > w->mn) w->mn = a; if (is_float(k)) { }
    }
}
static int table_cols(Box *b, float *mn, float *mx, int cap, float *want);
static void intrinsic(Box *b, float *mn, float *mx) {              /* of the border box */
    float a = 0, c = 0; Box *k; Style *s = b->st; if (b->mn >= 0) { *mn = b->mn; *mx = b->mx; return; } edges(b, 0);
    if (b->kind == B_REPL) { Cn cn = { 0, -1, -1, -1 }; float o[4]; memcpy(o, s, 0); (void)o; { Len w0 = s->w, m0 = s->maxw; int pw = s->w.t == L_LEN && s->w.pct; Style t = *s; Box q = *b; if (pw) t.w.t = L_AUTO; if (m0.t == L_LEN && m0.pct) t.maxw.t = L_NONE; q.st = &t; repl_size(&q, &cn); *mx = q.w; *mn = pw || (m0.t == L_LEN && m0.pct) ? BPW(b) : q.w; (void)w0; } b->mn = *mn; b->mx = *mx; return; }
    if (s->w.t == L_LEN && !s->w.pct && b->disp != D_CELL && b->disp != D_TABLE) { a = c = size_of(b, &s->w, 0, BPW(b), 0) - BPW(b); }
    else if (b->inl) { Iw w = { 0, 0, 0, 0, 0 }; w.line = s->indent > 0 ? s->indent : 0; iw_walk(b->first, &w, 1); iw_line(&w); a = w.mn; c = w.mx; }
    else if (b->disp == D_TABLE || b->disp == D_INLINE_TABLE) { float *mb = malloc(1200 * sizeof(float)), *mm[3] = { mb, mb + 400, mb + 800 }; int n = table_cols(b, mm[0], mm[1], 400, mm[2]), i; for (i = 0; i < n; i++) a += mm[0][i], c += mm[1][i]; free(mb); if (!s->collapse) a += s->bspace * (n + 1), c += s->bspace * (n + 1); if (s->w.t == L_LEN && !s->w.pct) { float w = size_of(b, &s->w, 0, BPW(b), 0) - BPW(b); if (w > a) a = w; if (c < a || 1) c = a; } }
    else if ((b->disp == D_FLEX || b->disp == D_INLINE_FLEX) && !s->fdir) { int n = 0; for (k = b->first; k; k = k->next) if (!k->oof) { float x, y, g = 0; intrinsic(k, &x, &y); g = k->m[1] + k->m[3]; if (k->st->basis.t == L_LEN && !k->st->basis.pct && k->st->basis.px > 0) y = fmx(k->st->basis.px, x); if (s->fwrap) a = fmx(a, x + g); else a += x + g; c += y + g; n++; } if (n > 1) { c += s->gapx * (n - 1); if (!s->fwrap) a += s->gapx * (n - 1); } }
    else if (b->disp == D_GRID || b->disp == D_INLINE_GRID) { int n = s->cols && s->cols->n ? s->cols->n : 1, i = 0; float *cm = calloc(n * 2, sizeof(float)); for (k = b->first; k; k = k->next) if (!k->oof) { float x, y; int col = k->st->gs[1] > 0 && k->st->gs[1] <= n ? k->st->gs[1] - 1 : i % n, sp = k->st->ge[1] > 1000 ? k->st->ge[1] - 1000 : k->st->ge[1] > col + 1 ? k->st->ge[1] - 1 - col : k->st->ge[1] < 0 ? n : 1; intrinsic(k, &x, &y); x += k->m[1] + k->m[3]; y += k->m[1] + k->m[3]; if (sp == 1) { cm[col] = fmx(cm[col], x); cm[n + col] = fmx(cm[n + col], y); } i += sp; } for (i = 0; i < n; i++) { Track *t = s->cols && i < s->cols->n ? &s->cols->t[i] : 0; if (t && t->a.t == L_LEN && t->b.t == L_LEN && !t->a.pct) a += t->a.px, c += t->b.px; else if (t && t->a.t == L_LEN && t->b.t == L_FR) a += t->a.px, c += fmx(t->a.px, cm[n + i]); else a += cm[i], c += cm[n + i]; } free(cm); a += s->gapx * (n - 1); c += s->gapx * (n - 1); }
    else { float fl = 0; for (k = b->first; k; k = k->next) if (!k->oof) { float x, y; intrinsic(k, &x, &y); x += k->m[1] + k->m[3]; y += k->m[1] + k->m[3]; a = fmx(a, x); if (is_float(k)) fl += y, c = fmx(c, fl); else { c = fmx(c, y); if (k->st->clear) fl = 0; } } }
    a += BPW(b); c += BPW(b); if (s->minw.t == L_LEN && !s->minw.pct) { float v = size_of(b, &s->minw, 0, BPW(b), 0); a = fmx(a, v); c = fmx(c, v); } if (s->maxw.t == L_LEN && !s->maxw.pct) { float v = size_of(b, &s->maxw, 0, BPW(b), 0); a = fmn(a, v); c = fmn(c, v); } if (c < a) c = a;
    b->mn = *mn = a; b->mx = *mx = c;
}

/* ---------------------------------------------------------------- floats */
static float left_at(Flt *f, float y, float h, float x) { int i; for (i = 0; i < f->n; i++) if (f->f[i].side == 1 && f->f[i].y0 < y + h && f->f[i].y1 > y && f->f[i].x1 > x) x = f->f[i].x1; return x; }
static float right_at(Flt *f, float y, float h, float x) { int i; for (i = 0; i < f->n; i++) if (f->f[i].side == 2 && f->f[i].y0 < y + h && f->f[i].y1 > y && f->f[i].x0 < x) x = f->f[i].x0; return x; }
static float below(Flt *f, float y) { float b = 1e9f; int i; for (i = 0; i < f->n; i++) if (f->f[i].y1 > y + .01f && f->f[i].y1 < b) b = f->f[i].y1; return b < 1e8f ? b : y; }
static float clear_y(Flt *f, int side, float y) { int i; for (i = 0; i < f->n; i++) if ((side & f->f[i].side) && f->f[i].y1 > y) y = f->f[i].y1; return y; }
/* x0..x1: the edges of what is around it, all in the context's own coordinates */
static void put_float(Flt *f, Box *b, float x0, float x1, float y, float *ox, float *oy) {
    float w = b->w + b->m[1] + b->m[3], h = b->h + b->m[0] + b->m[2], l, r; int i, tries = 0; Fl *q; for (i = 0; i < f->n; i++) if (f->f[i].y0 > y) y = f->f[i].y0; if (b->st->clear) y = clear_y(f, b->st->clear, y);
    for (;;) { l = left_at(f, y, fmx(h, .1f), x0); r = right_at(f, y, fmx(h, .1f), x1); if (r - l >= w - .02f || (l <= x0 + .01f && r >= x1 - .01f) || ++tries > 500) break; { float n = below(f, y); if (n <= y) break; y = n; } }
    if (f->n == f->cap) f->f = realloc(f->f, (f->cap = f->cap * 2 + 16) * sizeof *f->f); q = &f->f[f->n++]; q->side = b->st->flt; q->y0 = y; q->y1 = y + h; if (b->st->flt == 1) q->x0 = l, q->x1 = l + w; else q->x1 = r, q->x0 = r - w; if (w <= 0) q->x1 = q->x0;
    *ox = q->x0 + b->m[3]; *oy = y + b->m[0];
}

/* ---------------------------------------------------------------- things out of the flow */
static void drop_abs(Box *q) { Box *b, *n; for (b = q->abs; b; b = n) { n = b->absnext; b->done = 0; b->absnext = 0; } q->abs = 0; }
static void note_abs(Box *b, float x, float y) { Box *q = b->parent, *u; b->sx = x; b->sy = y; b->x = x; b->y = y; if (b->isfix) q = P->root; else while (q->parent && !((q->st->pos || q->st->stack && (q->st->tx || q->st->ty || q->st->txp || q->st->typ)) && !q->anon && q->kind != B_INLINE)) q = q->parent; for (u = b->parent; u && u != q; u = u->parent) u->esc = 1; if (b->done) return; b->done = 1; b->absnext = q->abs; q->abs = b; }      /* x, y: where it would have been, within its parent */
static void lay_abs(Box *cb) {
    Box *b, *list = 0, *n; for (b = cb->abs; b; b = n) { n = b->absnext; b->absnext = list; list = b; } cb->abs = 0;
    for (b = list; b; b = n) {
        n = b->absnext; b->absnext = 0; b->done = 0; { Style *s = b->st; float px_ = 0, py_ = 0, cx = cb->b[3], cy = cb->b[0], cw = cb->w - cb->b[1] - cb->b[3], ch = cb->h - cb->b[0] - cb->b[2], l = -1, r = -1, t = -1, bt = -1, x, y; Box *q; Flt fl = { 0 }; Cn c = { 0 }; int L = s->pin[3].t == L_LEN, R = s->pin[1].t == L_LEN, T = s->pin[0].t == L_LEN, B = s->pin[2].t == L_LEN;
        if (!cb->parent) { cx = cy = 0; cw = P->vw; ch = P->vh; } for (q = b->parent; q && q != cb; q = q->parent) px_ += q->x, py_ += q->y;
        edges(b, cw); if (L) l = len(&s->pin[3], cw); if (R) r = len(&s->pin[1], cw); if (T) t = len(&s->pin[0], ch); if (B) bt = len(&s->pin[2], ch);
        c.cw = cw; c.ch = ch; c.fw = c.fh = -1; c.fl = &fl; c.fit = 1;
        if (L && R && s->w.t == L_AUTO && b->kind != B_REPL) c.fw = clampw(b, fmx(cw - l - r - b->m[1] - b->m[3], BPW(b)), cw); else if (s->w.t == L_AUTO && b->kind != B_REPL) { float av = L ? cw - l : R ? cw - r : fmx(cw - (px_ + b->sx - cx), 0), a, m; av -= b->m[1] + b->m[3]; intrinsic(b, &a, &m); c.fw = clampw(b, fmn(fmx(a, av), m), cw); }
        if (T && B && s->h.t == L_AUTO && b->kind != B_REPL && !(s->ratio > 0)) c.fh = clamph(b, fmx(ch - t - bt - b->m[0] - b->m[2], BPH(b)), ch);
        lay(b, &c); free(fl.f); q = b->parent; if (q->disp == D_FLEX || q->disp == D_INLINE_FLEX || q->disp == D_GRID || q->disp == D_INLINE_GRID) { int col = q->st->fdir, al = s->self ? s->self : q->st->items, ju = q->st->justify; float iw = q->w - BPW(q) - b->w - b->m[1] - b->m[3], ih = q->h - BPH(q) - b->h - b->m[0] - b->m[2]; int hx = col ? al : ju, hy = col ? ju : al; if (q->disp == D_GRID) hx = s->jself ? s->jself : q->st->jitems, hy = al; b->sx += hx == AL_CENTER || hx == AL_AROUND || hx == AL_EVENLY ? iw / 2 : hx == AL_END ? iw : 0; b->sy += hy == AL_CENTER || hy == AL_AROUND || hy == AL_EVENLY ? ih / 2 : hy == AL_END ? ih : 0; }
        if (L && R && s->w.t != L_AUTO && s->m[3].t == L_AUTO) { float free_ = cw - l - r - b->w; b->m[3] = s->m[1].t == L_AUTO ? free_ / 2 : free_ - b->m[1]; } if (T && B && s->h.t != L_AUTO && s->m[0].t == L_AUTO) { float free_ = ch - t - bt - b->h; b->m[0] = s->m[2].t == L_AUTO ? free_ / 2 : free_ - b->m[2]; }
        x = L ? cx + l + b->m[3] : R ? cx + cw - r - b->m[1] - b->w : px_ + b->sx + b->m[3]; y = T ? cy + t + b->m[0] : B ? cy + ch - bt - b->m[2] - b->h : py_ + b->sy + b->m[0]; b->x = x - px_; b->y = y - py_; }
    }
}

/* ---------------------------------------------------------------- lines of text */
typedef struct { Box *b; float x0, sh; int first; } Open;
typedef struct {
    Box *b; float iw, y, x, ind; Flt *fl; float fx, fy; int f0, has, sp; float spw; Open op[40]; int nop; float left, right, asc, desc, minh; int nfl; Box *later[32]; int glue, clamped;
} Ln;
static float lheight(const Style *s, float a, float d) { return s->lheight < 0 ? -s->lheight * s->fsize : s->lheight > 0 ? s->lheight : (a + d) * 1.034f; }
static void ln_edges(Ln *l, float h) { l->left = left_at(l->fl, l->fy + l->y, h, l->fx) - l->fx; l->right = right_at(l->fl, l->fy + l->y, h, l->fx + l->iw) - l->fx; if (l->right < l->left) l->right = l->left; }
static Frag *ln_frag(Ln *l) { Box *b = l->b; if (b->nfr == b->frcap) { Frag *n = pa(P, (b->frcap = b->frcap * 2 + 8) * sizeof *n); memcpy(n, b->fr, b->nfr * sizeof *n); b->fr = n; } memset(&b->fr[b->nfr], 0, sizeof(Frag)); return &b->fr[b->nfr++]; }
static void ln_extent(Ln *l, const Style *s, float sh) { float a, d, h; font_metrics(s, &a, &d, 0); h = lheight(s, a, d); a += (h - a - d) / 2; d = h - a; if (a - sh > l->asc) l->asc = a - sh; if (d + sh > l->desc) l->desc = d + sh; }
static void deco_frag(Ln *l, Open *o, int last) { Box *k = o->b; Style *s = k->st; Frag *f; float a, d; if (!(s->bg >> 24) && !s->bgs && !k->b[0] && !k->b[1] && !k->b[2] && !k->b[3] && !s->outc && !s->shadow) return; if (l->x - o->x0 < .01f && !k->b[3] && !k->b[1]) return; f = ln_frag(l); font_metrics(s, &a, &d, 0); f->kind = 1; f->b = k; f->x = o->x0; f->w = l->x - o->x0; f->base = o->sh; f->y = -a - k->p[0] - k->b[0]; f->h = a + d + BPH(k); f->first = o->first; f->last = last; }
static void ln_start(Ln *l) { l->x = 0; l->has = l->sp = l->glue = 0; l->f0 = l->b->nfr; l->asc = l->desc = 0; ln_edges(l, l->minh); }
static void place_later(Ln *l);
static void ln_finish(Ln *l, int forced) {
    Box *b = l->b; Style *s = b->st; int i; float top, h, off, al, xh, a0, d0; Line *L;
    for (i = 0; i < l->nop; i++) { deco_frag(l, &l->op[i], 0); if (l->op[i].b->first && !P->quirks) ln_extent(l, l->op[i].b->st, l->op[i].sh); }
    if (l->has || forced) ln_extent(l, s, 0);
    font_metrics(s, &a0, &d0, &xh);
    for (i = l->f0; i < b->nfr; i++) { Frag *f = &b->fr[i]; Box *k = f->b; if (f->kind != 2) continue; { float H = k->h + k->m[0] + k->m[2], bs = k->base >= 0 && k->kind != B_REPL || (k->kind == B_REPL && k->base >= 0) ? k->m[0] + k->base : H; int v = k->st->valign; f->h = H; if (v == VA_TOP || v == VA_BOTTOM) { f->base = 1e6f; if (H > l->asc + l->desc && 0) l->desc = H - l->asc; continue; } if (v == VA_MIDDLE) bs = H / 2 + xh / 2; else if (v == VA_TTOP) bs = a0; else if (v == VA_TBOTTOM) bs = H - d0; else if (v == VA_LEN) bs += k->st->valen; else if (v == VA_SUB) bs -= s->fsize * .2f; else if (v == VA_SUPER) bs += s->fsize * .33f; bs -= f->base; f->base = bs; if (bs > l->asc) l->asc = bs; if (H - bs > l->desc) l->desc = H - bs; } }
    for (i = l->f0; i < b->nfr; i++) if (b->fr[i].kind == 2 && b->fr[i].base == 1e6f) { float H = b->fr[i].h; if (H > l->asc + l->desc) { if (b->fr[i].b->st->valign == VA_TOP) l->desc = H - l->asc; else l->asc = H - l->desc; } }
    h = l->asc + l->desc; if (!l->has && !forced) h = 0; ln_edges(l, fmx(h, .1f)); top = l->y; al = l->right - l->left - l->x; off = l->left + (l->b->nln ? 0 : 0); if (al > 0) off += s->align == TA_CENTER ? al / 2 : s->align == TA_RIGHT ? al : 0; if (al > 0 && s->rtl && s->align == TA_LEFT && 0) off += al;
    for (i = l->f0; i < b->nfr; i++) { Frag *f = &b->fr[i]; f->x += off; if (f->kind == 2) { f->y = f->base == 1e6f ? (f->b->st->valign == VA_TOP ? top : top + h - f->h) : top + l->asc - f->base; f->b->x = b->b[3] + b->p[3] + f->x + f->b->m[3]; f->b->y = b->b[0] + b->p[0] + f->y + f->b->m[0]; if (f->base != 1e6f) f->base = 0; } else if (f->kind == 1) f->y += top + l->asc + f->base; else { f->base = top + l->asc + f->base; f->y = f->base - f->h; } }
    if (l->has || forced || b->nfr > l->f0) { if (b->nln == b->lncap) { Line *n = pa(P, (b->lncap = b->lncap * 2 + 4) * sizeof *n); memcpy(n, b->ln, b->nln * sizeof *n); b->ln = n; } L = &b->ln[b->nln++]; L->y = top; L->h = h; L->f0 = l->f0; L->f1 = b->nfr; b->base = b->b[0] + b->p[0] + top + l->asc; }
    l->y += h; for (i = 0; i < l->nop; i++) l->op[i].x0 = 0, l->op[i].first = 0; place_later(l); ln_start(l);
}
static void place_float_in(Ln *l, Box *k) { float x, y; put_float(l->fl, k, l->fx, l->fx + l->iw, l->fy + l->y, &x, &y); k->x = l->b->b[3] + l->b->p[3] + x - l->fx; k->y = l->b->b[0] + l->b->p[0] + y - l->fy; }
static void place_later(Ln *l) { int i, n = l->nfl; l->nfl = 0; for (i = 0; i < n; i++) place_float_in(l, l->later[i]); }
static float ln_shift(Ln *l) { return l->nop ? l->op[l->nop - 1].sh : 0; }
static int fits(Ln *l, float w) { return l->x + w <= l->right - l->left + .05f; }
static void ln_room(Ln *l, float w) { int g = 0; while (!l->has && !fits(l, w) && l->right - l->left < l->iw - .01f && g++ < 200) { float n = below(l->fl, l->fy + l->y); if (n <= l->fy + l->y) break; l->y = n - l->fy; ln_edges(l, l->minh); } }      /* a line that is empty may go below the floats */
static void ln_word(Ln *l, Box *t, const char *s, int n, float w) {
    Box *b = l->b; Frag *f = b->nfr > l->f0 ? &b->fr[b->nfr - 1] : 0; float a, d; if (f && f->kind == 0 && f->b == t && ((l->sp && f->s + f->n + 1 == s) || (!l->sp && f->s + f->n == s))) { f->n = (int)(s + n - f->s); f->w += (l->sp ? l->spw : 0) + w; l->x += (l->sp ? l->spw : 0) + w; l->sp = 0; l->has = 1; return; }
    if (l->sp) l->x += l->spw; l->sp = 0; f = ln_frag(l); f->b = t; f->s = s; f->n = n; f->x = l->x; f->w = w; font_metrics(t->st, &a, &d, 0); f->h = a; f->base = ln_shift(l); l->x += w; l->has = 1; ln_extent(l, t->st, ln_shift(l));
}
static void ln_text(Ln *l, Box *t) {
    const Style *s = t->st; int i = 0, e, wr = s->ws != WS_NOWRAP && s->ws != WS_PRE, keep = s->ws == WS_PRE || s->ws == WS_PREWRAP; float w; const char *z = t->s;
    while (i < t->len) {
        if (z[i] == '\n' && (keep || s->ws == WS_PRELINE)) { ln_extent(l, s, ln_shift(l)); if (!keep) l->sp = 0; ln_finish(l, 1); i++; l->glue = 0; continue; }
        if (keep) { e = i; while (e < t->len && z[e] != '\n') { if (wr && e > i && z[e] == ' ' && z[e + 1] != ' ') { e++; break; } e++; } if (z[e - 1] == '\r') { w = text_width(s, z + i, e - i - 1); } else w = text_width(s, z + i, e - i); if (wr && l->has && !fits(l, text_width(s, z + i, e - i - (z[e - 1] == ' ')))) ln_finish(l, 0); if (wr && !fits(l, w) && !l->has && s->wbreak + (s->ws == WS_PREWRAP)) { int k = text_fit(s, z + i, e - i, fmx(l->right - l->left, 1)); if (k < 1) k = 1; while (k < e - i && ((u8)z[i + k] & 0xC0) == 0x80) k++; if (k < e - i) { e = i + k; w = text_width(s, z + i, k); } } ln_word(l, t, z + i, e - i, w); i = e; continue; }
        if (z[i] == ' ') { if (l->has && !l->sp) { l->sp = 1; l->spw = text_width(s, " ", 1); } l->glue = 0; i++; continue; }
        e = word_end(z, t->len, i); w = text_width(s, z + i, e - i);
        if (!l->has) ln_room(l, w);
        if (wr && l->has && !l->glue && !fits(l, (l->sp ? l->spw : 0) + w)) { if (s->wbreak == 2) { float room = l->right - l->left - l->x - (l->sp ? l->spw : 0); int k = text_fit(s, z + i, e - i, room); if (k > 0) { ln_word(l, t, z + i, k, text_width(s, z + i, k)); i += k; } } l->sp = 0; ln_finish(l, 0); if (i >= e) continue; w = text_width(s, z + i, e - i); ln_room(l, w); }
        while (wr && s->wbreak && !fits(l, w)) { int k = text_fit(s, z + i, e - i, fmx(l->right - l->left - l->x, 1)); if (k < 1) { k = 1; while (i + k < e && ((u8)z[i + k] & 0xC0) == 0x80) k++; } if (k >= e - i) break; ln_word(l, t, z + i, k, text_width(s, z + i, k)); ln_finish(l, 0); i += k; w = text_width(s, z + i, e - i); }
        ln_word(l, t, z + i, e - i, w); l->glue = e < t->len ? 0 : 1; if (e == t->len) { u8 c = z[e - 1]; if (c == '-' || c == 0x8B && e > 2 && (u8)z[e - 2] == 0x80) l->glue = 0; } i = e;
    }
}
static void ln_walk(Ln *l, Box *k) {
    for (; k; k = k->next) {
        if (k->oof) { note_abs(k, l->b->b[3] + l->b->p[3] + l->left + (blocky(k->st->display) ? 0 : l->x + (l->sp ? l->spw : 0)), l->b->b[0] + l->b->p[0] + l->y); { Box *q; float dx = 0, dy = 0; for (q = k->parent; q && q != l->b; q = q->parent) dx += q->x, dy += q->y; k->sx -= dx; k->sy -= dy; } continue; }
        if (k->kind == B_TEXT) { ln_text(l, k); continue; } if (k->kind == B_BR) { ln_extent(l, k->st, 0); l->sp = 0; ln_finish(l, 1); if (k->st->clear || attr(k->n, A_type)) { l->y = clear_y(l->fl, k->st->clear, l->fy + l->y) - l->fy; ln_start(l); } l->glue = 0; continue; }
        if (k->kind == B_INLINE) {
            Open *o; float w; edges(k, l->iw); k->x = k->y = 0; if (l->nop == 40) { ln_walk(l, k->first); continue; } o = &l->op[l->nop]; w = k->m[3] + k->b[3] + k->p[3]; if (w && l->sp) { if (l->has && !fits(l, l->spw + w)) { l->sp = 0; ln_finish(l, 0); } else { l->x += l->spw; l->sp = 0; } } l->x += k->m[3]; o->b = k; o->x0 = l->x + (w ? 0 : l->sp ? l->spw : 0); o->first = 1; l->x += k->b[3] + k->p[3]; o->sh = ln_shift(l); { const Style *s = k->st, *u = k->parent->st; switch (s->valign) { case VA_SUB: o->sh += u->fsize * .2f; break; case VA_SUPER: o->sh -= u->fsize * .34f; break; case VA_LEN: o->sh -= s->valen; break; case VA_MIDDLE: { float a, d, xh, a2, d2; font_metrics(u, &a, &d, &xh); font_metrics(s, &a2, &d2, 0); o->sh += (a2 - d2) / 2 - xh / 2; break; } } } l->nop++; if (!P->quirks) ln_extent(l, k->st, o->sh);
            if (k->b[3] + k->p[3] > 0 && !k->first) { l->has = 1; ln_extent(l, k->st, o->sh); } ln_walk(l, k->first); w = k->b[1] + k->p[1]; if (w && l->sp) l->x += l->spw, l->sp = 0; l->x += w; o = &l->op[l->nop - 1]; if (o->x0 > l->x) o->x0 = l->x; deco_frag(l, o, 1); if (k->st->bg >> 24 || k->b[0]) ln_extent(l, k->st, o->sh); l->nop--; l->x += k->m[1]; continue; }
        { Cn c = { 0 }; Flt fl = { 0 }; float w; int wr = k->parent->st->ws != WS_NOWRAP && k->parent->st->ws != WS_PRE; edges(k, l->iw); c.cw = l->iw; c.ch = l->b->cw_; c.fw = c.fh = -1; c.fl = &fl; c.fit = 1; lay(k, &c); free(fl.f);
          if (is_float(k)) { w = k->w + k->m[1] + k->m[3]; if (l->has && !fits(l, w) || l->nfl) { if (l->nfl < 32) l->later[l->nfl++] = k; } else { place_float_in(l, k); ln_edges(l, l->minh); } continue; }
          w = k->w + k->m[1] + k->m[3]; if (!l->has) ln_room(l, w); if (wr && l->has && !fits(l, (l->sp ? l->spw : 0) + w)) { l->sp = 0; ln_finish(l, 0); ln_room(l, w); } if (l->sp) l->x += l->spw, l->sp = 0;
          { Frag *f = ln_frag(l); f->kind = 2; f->b = k; f->x = l->x; f->w = w; f->base = ln_shift(l); } l->x += w; l->has = 1; l->glue = 0; }
    }
}
static float inline_flow(Box *b, float iw, Flt *fl, float fx, float fy) {
    Ln l; float a, d; memset(&l, 0, sizeof l); b->nfr = b->nln = 0; l.b = b; l.iw = iw; l.fl = fl; l.fx = fx; l.fy = fy; font_metrics(b->st, &a, &d, 0); l.minh = fmn(lheight(b->st, a, d), 10); ln_start(&l); if (b->st->indent) l.x = b->st->indent;
    ln_walk(&l, b->first); if (l.has || b->nfr > l.f0) ln_finish(&l, 0); else place_later(&l);
    if (b->st->clamp > 0 && b->st->clip && b->nln > b->st->clamp) { b->nln = b->st->clamp; return b->ln[b->nln - 1].y + b->ln[b->nln - 1].h; } return l.y;
}

/* ---------------------------------------------------------------- blocks */
static float join(float a, float b) { return a >= 0 && b >= 0 ? fmx(a, b) : a < 0 && b < 0 ? fmn(a, b) : a + b; }
static int is_flow(Box *b) { return b->kind == B_BLOCK && (b->disp == D_BLOCK || b->disp == D_LIST_ITEM || b->disp == D_FLOW_ROOT || b->disp == D_INLINE_BLOCK || b->disp == D_CELL || b->disp == D_CAPTION); }
static Box *first_in(Box *b) { Box *k; for (k = b->first; k; k = k->next) if (!out_of_flow(k)) return k; return 0; }
static Box *last_in(Box *b) { Box *k, *r = 0; for (k = b->first; k; k = k->next) if (!out_of_flow(k)) r = k; return r; }
static int thru_top(Box *b) { return is_flow(b) && !b->bfc && !b->b[0] && !b->p[0] && !b->inl; }
static int thru_bot(Box *b) { return is_flow(b) && !b->bfc && !b->b[2] && !b->p[2] && !b->inl && b->st->h.t == L_AUTO && b->st->minh.t != L_LEN; }
static float mtop(Box *b, float cw) { Box *k; float m; edges(b, cw); m = b->m[0]; if (thru_top(b) && (k = first_in(b)) && !k->st->clear) m = join(m, mtop(k, cw)); return m; }
static float mbot(Box *b, float cw) { Box *k; float m = b->m[2]; if (thru_bot(b) && (k = last_in(b))) m = join(m, mbot(k, cw)); return m; }
static int legacy_center(Box *b) { Node *n = b->n; const char *v; for (; b && b->anon; b = b->parent); n = b ? b->n : 0; if (!n) return 0; if (n->tag == T_center) return 1; v = attr(n, A_align); return v && (n->tag == T_td || n->tag == T_div || n->tag == T_th || n->tag == T_p) && !stricmp(v, "center"); }
static float block_flow(Box *b, float iw, float ih, Flt *fl, float fx, float fy) {       /* fx, fy: the content box among the floats */
    Box *k; float y = 0, prev = 0, ox = b->b[3] + b->p[3], oy = b->b[0] + b->p[0]; int first = 1, ctr = legacy_center(b);
    for (k = b->first; k; k = k->next) {
        Cn c = { 0 }; float mt, cy, avail = iw, xoff = 0;
        if (k->oof) { note_abs(k, ox, oy + y + (first && thru_top(b) ? 0 : prev)); continue; }
        c.cw = iw; c.ch = ih; c.fw = c.fh = -1;
        if (is_float(k)) { Flt own = { 0 }; float x, yy; edges(k, iw); c.fl = &own; c.fit = 1; lay(k, &c); free(own.f); put_float(fl, k, fx, fx + iw, fy + y + (first && thru_top(b) ? 0 : fmx(prev, 0)), &x, &yy); k->x = ox + x - fx; k->y = oy + yy - fy; continue; }
        mt = mtop(k, iw); if (first && thru_top(b) && !k->st->clear) cy = 0; else cy = y + join(prev, mt); { int moved = 0; if (k->st->clear) { float cl = clear_y(fl, k->st->clear, -1e9f) - fy; if (cl > cy) cy = cl, moved = 1; }
        if (k->bfc || k->kind == B_REPL || !is_flow(k)) {            /* does not go under the floats: beside them, or below */
            float l, r, need, a, m; int g = 0; for (;;) { l = left_at(fl, fy + cy, 1, fx) - fx; r = right_at(fl, fy + cy, 1, fx + iw) - fx; if (l <= .01f && r >= iw - .01f) break; { float sw = size_of(k, &k->st->w, iw, BPW(k), 1); if (sw >= 0) need = sw; else { intrinsic(k, &a, &m); need = a; } } if (r - l >= need - .05f || ++g > 200) break; { float n = below(fl, fy + cy) - fy; if (n <= cy) break; cy = n; } }
            if (l > .01f || r < iw - .01f) { avail = r - l; xoff = l; if (k->st->w.t == L_AUTO && k->kind != B_REPL && k->disp != D_TABLE) c.fw = clampw(k, fmx(avail - (xoff ? 0 : k->m[3]) - (r < iw ? 0 : k->m[1]), 0), iw); if (xoff > 0) k->m[3] = 0; } }
        { Flt own = { 0 }; int bf = k->bfc || !is_flow(k); c.fl = bf ? &own : fl; c.fx = bf ? 0 : fx + k->m[3]; c.fy = bf ? 0 : fy + cy; if (xoff > 0 || avail < iw) { c.cw = avail; if (k->st->w.t == L_LEN) c.cw = iw; } lay(k, &c); free(own.f); }
        k->x = ox + xoff + k->m[3]; if (k->st->m[3].t == L_AUTO || k->st->m[1].t == L_AUTO) { float f = avail - k->w - k->m[1] - k->m[3]; if (f > 0) k->x += k->st->m[3].t == L_AUTO ? (k->st->m[1].t == L_AUTO ? f / 2 : f) : 0; } else if (ctr && k->w < avail) k->x += (avail - k->w - k->m[1] - k->m[3]) / 2; else if (b->st->rtl && k->w < avail) k->x += avail - k->w - k->m[1] - k->m[3];
        k->y = oy + cy; if (k->h < .01f && is_flow(k) && !k->bfc && !k->nln && !moved) { prev = first && thru_top(b) ? 0 : join(join(prev, mt), k->m[2]); if (!first || !thru_top(b)) { } continue; }
        y = cy + k->h; prev = mbot(k, iw); first = 0; if (k->base >= 0) b->base = k->y + k->base; }
    }
    return thru_bot(b) ? y : y + prev;
}

/* ---------------------------------------------------------------- flex */
typedef struct { Box *b; float base, hyp, mn, mx, sz, cross, mm, mc; u8 frozen; } Fi;       /* mm, mc: its margins along and across */
static int by_order(const void *a, const void *b) { const Fi *x = a, *y = b; return x->b->st->order != y->b->st->order ? (x->b->st->order < y->b->st->order ? -1 : 1) : x->sz < y->sz ? -1 : 1; }
static void spread(int how, float free_, int n, float *start, float *gap) { *start = 0; if (free_ < 0 && how != AL_CENTER && how != AL_END) return; switch (how) { case AL_END: *start = free_; break; case AL_CENTER: *start = free_ / 2; break; case AL_BETWEEN: if (n > 1) *gap += free_ / (n - 1); break; case AL_AROUND: *gap += free_ / n; *start = free_ / n / 2; break; case AL_EVENLY: *gap += free_ / (n + 1); *start = free_ / (n + 1); break; } }
/* only how large it becomes: known from before, or laid out for it now */
static void lay_item(Box *k, float cw, float ch, float fw, float fh);
static void measure(Box *k, float cw, float ch, float fw, float fh) { int i; if (k->kind != B_REPL) for (i = 0; i < k->nmc && i < 3; i++) if (k->mc[i].cw == cw && k->mc[i].ch == ch && k->mc[i].fw == fw && k->mc[i].fh == fh && k->mc[i].fit) { k->w = k->mc[i].w; k->h = k->mc[i].h; k->base = k->mc[i].base; return; } lay_item(k, cw, ch, fw, fh); }
static void lay_item(Box *k, float cw, float ch, float fw, float fh) { Flt fl = { 0 }; Cn c = { 0 }; c.cw = cw; c.ch = ch; c.fw = fw; c.fh = fh; c.fl = &fl; c.fit = 1; lay(k, &c); free(fl.f); }
static float flex(Box *b, float iw, float ih) {
    Style *s = b->st; int col = s->fdir, n = 0, i, j, a; Box *k; Fi *f; float ox = b->b[3] + b->p[3], oy = b->b[0] + b->p[0], main = col ? ih : iw, gm = col ? s->gapy : s->gapx, gc = col ? s->gapx : s->gapy, cross = 0, total = 0; int nl = 0; struct { int a, b; float c, pos; } *ln;
    for (k = b->first; k; k = k->next) if (!k->oof) n++; else note_abs(k, ox, oy); if (!n) return 0; f = calloc(n, sizeof *f); ln = calloc(n, sizeof *ln);
    for (i = 0, k = b->first; k; k = k->next) if (!k->oof) { f[i].b = k; f[i].sz = (float)i; i++; } for (i = 0; i < n && !f[i].b->st->order; i++); if (i < n) qsort(f, n, sizeof *f, by_order);
    for (i = 0; i < n; i++) {
        Fi *q = &f[i]; float a_, m_, v = -1; Style *t; k = q->b; t = k->st; edges(k, iw); q->mm = col ? k->m[0] + k->m[2] : k->m[1] + k->m[3]; q->mc = col ? k->m[1] + k->m[3] : k->m[0] + k->m[2];
        if (t->basis.t == L_LEN && !(t->basis.pct && main < 0)) { v = len(&t->basis, main < 0 ? 0 : main); if (!t->border_box) v += col ? BPH(k) : BPW(k); v = fmx(v, col ? BPH(k) : BPW(k)); } else if (t->basis.t == L_AUTO) v = col ? size_of(k, &t->h, ih, BPH(k), 0) : size_of(k, &t->w, iw, BPW(k), 1);
        if (col) {
            float w; int st = (t->self ? t->self : s->items); w = size_of(k, &t->w, iw, BPW(k), 1); if (w < 0) { if ((st == AL_AUTO || st == AL_STRETCH) && k->kind != B_REPL && t->m[1].t != L_AUTO && t->m[3].t != L_AUTO) w = iw - q->mc; else if (k->kind == B_REPL) w = -1; else { intrinsic(k, &a_, &m_); w = fmn(fmx(a_, iw - q->mc), m_); } } if (w >= 0) w = clampw(k, w, iw);
            q->cross = w; if (v < 0 || t->minh.t != L_LEN) { measure(k, iw, -1, w, -1); if (v < 0) v = k->h; q->mn = t->clip || k->kind == B_REPL ? BPH(k) : k->h; if (q->mn > v && t->basis.t != L_LEN) q->mn = v; if (t->h.t == L_LEN && !t->h.pct && t->basis.t == L_AUTO) q->mn = fmn(q->mn, v); } if (w < 0) q->cross = k->w;
            m_ = size_of(k, &t->minh, ih, BPH(k), 0); if (m_ >= 0) q->mn = m_; q->mx = size_of(k, &t->maxh, ih, BPH(k), 0);
        } else {
            intrinsic(k, &a_, &m_); if (v < 0) { v = m_; if (k->kind == B_REPL && t->h.t == L_LEN) { lay_item(k, iw, ih, -1, -1); v = k->w; } } m_ = size_of(k, &t->minw, iw, BPW(k), 1); if (m_ >= 0) q->mn = m_; else { q->mn = t->clip ? BPW(k) : a_; { float sw = size_of(k, &t->w, iw, BPW(k), 1); if (sw >= 0 && sw < q->mn) q->mn = sw; } { float xw = size_of(k, &t->maxw, iw, BPW(k), 1); if (xw >= 0 && xw < q->mn) q->mn = xw; } } q->mx = size_of(k, &t->maxw, iw, BPW(k), 1); }
        if (q->mx < 0) q->mx = 1e9f; q->base = v; q->hyp = fmx(fmn(v, q->mx), q->mn);
    }
    for (i = 0; i < n; ) { float w = 0; a = i; while (i < n) { float add = f[i].hyp + f[i].mm + (i > a ? gm : 0); if (s->fwrap && i > a && main >= 0 && w + add > main + .05f) break; w += add; i++; } ln[nl].a = a; ln[nl++].b = i; }
    for (j = 0; j < nl; j++) {                                      /* how long each one becomes */
        float sum = 0, gaps = gm * (ln[j].b - ln[j].a - 1); int left, grow, it = 0; float want = 0; for (i = ln[j].a; i < ln[j].b; i++) want += f[i].hyp + f[i].mm; want += gaps;
        if (main < 0) { for (i = ln[j].a; i < ln[j].b; i++) f[i].sz = f[i].hyp; total = fmx(total, want); if (col) { float mh = clamph(b, want + BPH(b), -1) - BPH(b); if (mh > want + .01f) main = mh; else continue; } else continue; }
        grow = want < main; for (i = ln[j].a, left = 0; i < ln[j].b; i++) { f[i].frozen = (grow ? f[i].b->st->grow <= 0 || f[i].base > f[i].hyp : f[i].b->st->shrink <= 0 || f[i].base < f[i].hyp); if (f[i].frozen) f[i].sz = f[i].hyp; else left++; }
        while (left && it++ < 20) {
            float fr = main - gaps, fac = 0, viol = 0; for (i = ln[j].a; i < ln[j].b; i++) { fr -= (f[i].frozen ? f[i].sz : f[i].base) + f[i].mm; if (!f[i].frozen) fac += grow ? f[i].b->st->grow : f[i].b->st->shrink * f[i].base; } if (grow && fac < 1 && fac > 0) fr *= fac;
            for (i = ln[j].a; i < ln[j].b; i++) if (!f[i].frozen) { float v = f[i].base + (fac > 0 ? fr * (grow ? f[i].b->st->grow : f[i].b->st->shrink * f[i].base) / fac : 0), c = fmx(fmn(v, f[i].mx), f[i].mn); f[i].sz = c; f[i].cross = f[i].cross; viol += c - v; f[i].hyp = v; }
            for (i = ln[j].a; i < ln[j].b; i++) if (!f[i].frozen) { float c = f[i].sz, v = f[i].hyp; if (viol == 0 || (viol > 0 && c > v) || (viol < 0 && c < v)) { f[i].frozen = 1; left--; } } if (viol > -.001f && viol < .001f) break; }
        (void)sum;
    }
    if (col && main < 0) main = total; if (main < 0) main = total;
    for (j = 0; j < nl; j++) { float c = 0, up_ = 0, dn = 0; for (i = ln[j].a; i < ln[j].b; i++) { int st = f[i].b->st->self ? f[i].b->st->self : s->items; k = f[i].b; if (col) { measure(k, iw, main, f[i].cross, f[i].sz); f[i].cross = k->w; } else { measure(k, iw, ih, f[i].sz, -1); f[i].cross = k->h; } c = fmx(c, f[i].cross + f[i].mc); if (!col && st == AL_BASELINE) { float bs = (k->base >= 0 ? k->base : k->h) + k->m[0]; up_ = fmx(up_, bs); dn = fmx(dn, k->h + f[i].mc - bs); } } c = fmx(c, up_ + dn); ln[j].c = c; ln[j].pos = up_; cross += c + (j ? gc : 0); }
    { float cs = col ? iw : ih, start = 0, gap = gc; if (nl == 1 && !s->fwrap && cs >= 0) ln[0].c = cs; else if (cs < 0 && !col && nl == 1) { float mh = clamph(b, ln[0].c + BPH(b), -1) - BPH(b); if (mh > ln[0].c) ln[0].c = mh; }
      else if (cs >= 0) { float fr = cs - cross; if (fr > 0 && (s->content == AL_AUTO || s->content == AL_STRETCH)) for (j = 0; j < nl; j++) ln[j].c += fr / nl; else spread(s->content, fr, nl, &start, &gap); }
      { float pos = start; for (j = 0; j < nl; j++) {
        int J = s->fwrev ? nl - 1 - j : j, cnt = ln[J].b - ln[J].a, autos = 0; float used = gm * (cnt - 1), st = 0, g = gm, x, fr; for (i = ln[J].a; i < ln[J].b; i++) { Style *t = f[i].b->st; used += f[i].sz + f[i].mm; autos += (t->m[col ? 0 : 3].t == L_AUTO) + (t->m[col ? 2 : 1].t == L_AUTO); } fr = main - used; if (autos && fr > 0) { } else spread(s->justify, fr, cnt, &st, &g);
        x = st; for (i = 0; i < cnt; i++) {
            Fi *q = &f[s->frev ? ln[J].b - 1 - i : ln[J].a + i]; Style *t = q->b->st; int al = t->self ? t->self : s->items; float c = ln[J].c, y, cr; k = q->b; if (autos && fr > 0 && t->m[col ? 0 : 3].t == L_AUTO) x += fr / autos;
            if ((al == AL_AUTO || al == AL_STRETCH) && k->kind != B_REPL && (col ? t->w.t : t->h.t) == L_AUTO && t->m[col ? 3 : 0].t != L_AUTO && t->m[col ? 1 : 2].t != L_AUTO) { float want = c - q->mc; if (col) { want = clampw(k, want, iw); lay_item(k, iw, main, fabsf(want - k->w) > .05f ? want : q->cross, q->sz); } else { want = clamph(k, want, ih); lay_item(k, iw, ih, q->sz, fabsf(want - k->h) > .05f ? want : -1); } } else if (col) lay_item(k, iw, main, q->cross, q->sz); else lay_item(k, iw, ih, q->sz, -1);
            cr = (col ? k->w : k->h) + q->mc; y = col ? k->m[3] : k->m[0]; { int a0 = t->m[col ? 3 : 0].t == L_AUTO, a1 = t->m[col ? 1 : 2].t == L_AUTO; if (a0 || a1) y += a0 ? (a1 ? (c - cr) / 2 : c - cr) : 0; else if (al == AL_CENTER) y += (c - cr) / 2; else if (al == AL_END) y += c - cr; else if (al == AL_BASELINE && !col) y += ln[J].pos - ((k->base >= 0 ? k->base : k->h) + k->m[0]); }
            if (col) { k->x = ox + pos + y; k->y = oy + x + k->m[0]; x += k->h; } else { k->x = ox + x + k->m[3]; k->y = oy + pos + y; x += k->w; } x += q->mm + g; if (autos && fr > 0 && t->m[col ? 2 : 1].t == L_AUTO) x += fr / autos; if (b->base < 0 && k->base >= 0) b->base = k->y + k->base; }
        pos += ln[J].c + gap; } } }
    if (!col && ih < 0) { cross = 0; for (j = 0; j < nl; j++) cross += ln[j].c + (j ? gc : 0); } if (b->base < 0) b->base = f[0].b->y + f[0].b->h; free(f); free(ln); return col ? main : cross;
}

/* ---------------------------------------------------------------- grid */
typedef struct { Box *b; int r, c, rs, cs; float fw, w; } Gi;
static int gline(Tracks *t, int n, int v, int name, int end, Areas *ar, int row) { int i; if (name) { if (t) for (i = 0; i < t->nnames; i++) if (t->names[i].name == name) return t->names[i].line; if (ar) for (i = 0; i < ar->n * ar->m; i++) if (ar->cell[i] == name) { int r = i / ar->m, c = i % ar->m; if (end) { if (row) { while (r + 1 < ar->n && ar->cell[(r + 1) * ar->m + c] == name) r++; return r + 1; } while (c + 1 < ar->m && ar->cell[r * ar->m + c + 1] == name) c++; return c + 1; } return row ? r : c; } { const char *nm = atom_name(name); int l = (int)strlen(nm); if (l > 6 && !strcmp(nm + l - 6, "-start")) return gline(t, n, 0, atom(nm, l - 6), 0, ar, row); if (l > 4 && !strcmp(nm + l - 4, "-end")) return gline(t, n, 0, atom(nm, l - 4), 1, ar, row); { char q[120]; if (l < 110 && !end) { sprintf(q, "%s-start", nm); i = atom_find(q, -1); if (i && t) { int j; for (j = 0; j < t->nnames; j++) if (t->names[j].name == i) return t->names[j].line; } } else if (l < 110) { sprintf(q, "%s-end", nm); i = atom_find(q, -1); if (i && t) { int j; for (j = 0; j < t->nnames; j++) if (t->names[j].name == i) return t->names[j].line; } } } } return -1; } if (v > 0 && v < 1000) return v - 1; if (v < 0) { v = n + 1 + v; return v < 0 ? 0 : v; } return -1; }
static void gspan(Tracks *t, int n, Style *s, int ax, Areas *ar, int *at, int *span) {
    int a = s->gs[ax], b = s->ge[ax], na = s->gname[ax], nb = s->gname[2 + ax], x = -1, y = -1; *span = 1; if (s->garea) na = nb = s->garea, a = b = 0; if (a < 1000 || na) x = gline(t, n, a, na, 0, ar, ax == 0); if (b < 1000 || nb) y = gline(t, n, b, nb, 1, ar, ax == 0);
    if (x >= 0 && y >= 0) { if (y < x) { int z = x; x = y; y = z; } *at = x; *span = y > x ? y - x : 1; } else if (x >= 0) { *at = x; if (b >= 1000) *span = b - 1000; } else if (y >= 0) { *span = a >= 1000 ? a - 1000 : 1; *at = y - *span < 0 ? 0 : y - *span; } else { *at = -1; *span = a >= 1000 ? a - 1000 : b >= 1000 ? b - 1000 : 1; } if (*span < 1) *span = 1; if (*span > 1000) *span = 1000;
}
static Track *expand(Tracks *t, float room, float gap, int *n, int items) {        /* repeat(auto-fill, ...) as often as it fits */
    Track *o; int i, k = 0, rep = 1, m = t ? t->n : 0; if (!t || !m) { *n = 0; return 0; }
    if (t->fill_at >= 0 && room >= 0) { float w = 0, rest = 0; for (i = 0; i < m; i++) { float v = t->t[i].a.t == L_LEN ? len(&t->t[i].a, room) : t->t[i].b.t == L_LEN ? len(&t->t[i].b, room) : 0; if (i >= t->fill_at && i < t->fill_at + t->fill_n) w += v + gap; else rest += v + gap; } if (w > 0) rep = (int)((room + gap - rest + .1f) / w); if (rep < 1) rep = 1; if (rep > 500) rep = 500; if (t->fit && rep * t->fill_n > items && items > 0) rep = (items + t->fill_n - 1) / t->fill_n; }
    o = calloc(m + rep * (t->fill_n ? t->fill_n : 1) + 1, sizeof *o); for (i = 0; i < m; i++) if (t->fill_at >= 0 && i == t->fill_at) { int r, j; for (r = 0; r < rep; r++) for (j = 0; j < t->fill_n; j++) o[k++] = t->t[i + j]; i += t->fill_n - 1; } else o[k++] = t->t[i]; *n = k; return o;
}
/* sizes of the columns (or rows). it: what is in them; want(): how large each thing is */
static void size_tracks(Track *t, int n, float *sz, float room, float gap, Gi *g, int ng, int rows, float *mn, float *mx, int stretch) {
    int i, j; float fr = 0, sum = gap * (n - 1), *cap = calloc(n, sizeof(float));
    for (i = 0; i < n; i++) { Track *q = &t[i]; float base = q->a.t == L_LEN && !(q->a.pct && room < 0) ? len(&q->a, room < 0 ? 0 : room) : 0; sz[i] = base; cap[i] = q->b.t == L_LEN && !(q->b.pct && room < 0) ? len(&q->b, room < 0 ? 0 : room) : 1e9f; if (cap[i] < base) cap[i] = base;
        for (j = 0; j < ng; j++) { int at = rows ? g[j].r : g[j].c, sp = rows ? g[j].rs : g[j].cs; if (at != i || sp != 1) continue; if (q->a.t != L_LEN || (q->a.pct && room < 0)) { float v = q->a.t == L_MAX ? mx[j] : q->b.t == L_FR && q->a.t == L_AUTO ? mn[j] : mn[j]; if (rows || room < 0 && !(q->b.t == L_FR)) v = mx[j]; sz[i] = fmx(sz[i], q->b.t == L_LEN && q->a.t == L_AUTO && 0 ? fmn(v, cap[i]) : v); } } if (q->a.t == L_LEN && q->b.t == L_LEN && q->a.px == q->b.px && q->a.pct == q->b.pct) cap[i] = sz[i]; }
    for (j = 0; j < ng; j++) { int at = rows ? g[j].r : g[j].c, sp = rows ? g[j].rs : g[j].cs, e, fl = 0, frs = 0; float have = 0; if (sp < 2) continue; e = at + sp > n ? n : at + sp; for (i = at; i < e; i++) { have += sz[i] + (i > at ? gap : 0); if (t[i].b.t == L_FR) frs++; else if (!(t[i].a.t == L_LEN && t[i].b.t == L_LEN)) fl++; } { float need = (rows ? mx[j] : mn[j]) - have; if (need > 0 && (fl || rows) && !frs) for (i = at; i < e; i++) if (!(t[i].a.t == L_LEN && t[i].b.t == L_LEN) || !fl) sz[i] += need / (fl ? fl : e - at); } }
    for (i = 0; i < n; i++) { sum += sz[i]; if (t[i].b.t == L_FR) fr += t[i].b.px; }
    if (!rows && room >= 0) {                                       /* columns grow towards what their contents would like */
        float left = room - sum; float *w = calloc(n, sizeof(float)), tw = 0; for (i = 0; i < n; i++) if (t[i].b.t != L_FR && cap[i] > sz[i] + .01f) { float m = sz[i]; if (t[i].b.t == L_LEN) m = cap[i]; else if (t[i].b.t != L_MIN) for (j = 0; j < ng; j++) if (g[j].c == i && g[j].cs == 1) m = fmx(m, mx[j]); w[i] = m - sz[i]; tw += w[i]; } if (left > 0 && tw > 0) for (i = 0; i < n; i++) { float a = left >= tw ? w[i] : w[i] * left / tw; sz[i] += a; sum += a; } free(w); }
    if (fr > 0) { float left = room, f = fr, u; int again = 1; char *fix = calloc(n, 1); if (room < 0) { u = 0; for (i = 0; i < n; i++) if (t[i].b.t == L_FR && t[i].b.px > 0) u = fmx(u, sz[i] / fmx(t[i].b.px, 1)); for (i = 0; i < n; i++) if (t[i].b.t == L_FR) sz[i] = fmx(sz[i], u * t[i].b.px); } else while (again) { again = 0; left = room - gap * (n - 1); f = 0; for (i = 0; i < n; i++) if (t[i].b.t == L_FR && !fix[i]) f += t[i].b.px; else left -= sz[i]; if (f <= 0) break; if (left < 0) left = 0; u = left / fmx(f, 1); for (i = 0; i < n; i++) if (t[i].b.t == L_FR && !fix[i] && sz[i] > u * t[i].b.px + .01f) { fix[i] = 1; again = 1; } if (!again) for (i = 0; i < n; i++) if (t[i].b.t == L_FR && !fix[i]) sz[i] = u * t[i].b.px; } free(fix); }
    else if (room >= 0 && stretch) { int c = 0; for (i = 0; i < n; i++) c += t[i].b.t == L_AUTO; if (c && room > sum) for (i = 0; i < n; i++) if (t[i].b.t == L_AUTO) sz[i] += (room - sum) / c; }
    free(cap);
}
static float grid(Box *b, float iw, float ih) {
    Style *s = b->st; Box *k; Gi *g; int n = 0, nc, nr, i, j, dc, dr, cr = 0, cc = 0; Track *ct, *rt, *T; float *cs, *rs, *mn, *mx, ox = b->b[3] + b->p[3], oy = b->b[0] + b->p[0], x, y, st, gp, H; u8 *used; int ucap;
    for (k = b->first; k; k = k->next) if (k->oof) note_abs(k, ox, oy); else n++; if (!n && !(s->rows && s->rows->n)) return 0; g = calloc(n + 1, sizeof *g); for (i = 0, k = b->first; k; k = k->next) if (!k->oof) g[i++].b = k; for (i = 1; i < n; i++) { Gi q = g[i]; for (j = i; j > 0 && g[j - 1].b->st->order > q.b->st->order; j--) g[j] = g[j - 1]; g[j] = q; }
    ct = expand(s->cols, iw, s->gapx, &dc, n); rt = expand(s->rows, ih, s->gapy, &dr, 0); nc = dc; nr = dr; if (s->areas) { if (s->areas->m > nc) nc = s->areas->m; if (s->areas->n > nr) nr = s->areas->n; }
    for (i = 0; i < n; i++) { gspan(s->cols, dc ? dc : nc, g[i].b->st, 1, s->areas, &g[i].c, &g[i].cs); gspan(s->rows, dr ? dr : nr, g[i].b->st, 0, s->areas, &g[i].r, &g[i].rs); if (g[i].c >= 0 && g[i].c + g[i].cs > nc) nc = g[i].c + g[i].cs; else if (g[i].c < 0 && g[i].cs > nc && !s->aflow) nc = g[i].cs; if (g[i].r >= 0 && g[i].r + g[i].rs > nr) nr = g[i].r + g[i].rs; }
    if (nc > 1000) nc = 1000; if (nc < 1) nc = 1; if (nr < 1) nr = 1;
    /* places: those that say where, then the others one after the other */
    ucap = (nc + 1) * (nr + n + 60); if (s->aflow) ucap = (nc + n + 1) * (nr + n + 2); { int W = s->aflow ? nc + n : nc, R = ucap / W; used = calloc(ucap + W, 1);
#define FREE_(r_, c_, rs_, cs_) ({ int a_, b_, ok_ = (c_) + (cs_) <= W; for (a_ = 0; ok_ && a_ < (rs_); a_++) for (b_ = 0; b_ < (cs_); b_++) if ((r_) + a_ < R && used[((r_) + a_) * W + (c_) + b_]) { ok_ = 0; break; } ok_; })
#define TAKE_(q) do { int a_, b_; for (a_ = 0; a_ < (q)->rs && (q)->r + a_ < R; a_++) for (b_ = 0; b_ < (q)->cs && (q)->c + b_ < W; b_++) used[((q)->r + a_) * W + (q)->c + b_] = 1; } while (0)
      for (i = 0; i < n; i++) { Gi *q = &g[i]; if (q->cs > W) q->cs = W; if (q->r >= 0 && q->c >= 0) TAKE_(q); }
      if (!s->aflow) for (i = 0; i < n; i++) { Gi *q = &g[i]; int c; if (q->r >= 0 && q->c < 0) { for (c = 0; c + q->cs <= nc && !FREE_(q->r, c, q->rs, q->cs); c++); q->c = c + q->cs <= nc ? c : 0; TAKE_(q); } }
      for (i = 0; i < n; i++) { Gi *q = &g[i]; int guard = 0; if (q->r >= 0 && q->c >= 0) continue; if (s->dense) cr = cc = 0;
          if (!s->aflow) { if (q->c >= 0) { if (q->c < cc) cr++; cc = q->c; while (!FREE_(cr, cc, q->rs, q->cs) && guard++ < R) cr++; q->r = cr; } else { while (guard++ < ucap && !(cc + q->cs <= nc && FREE_(cr, cc, q->rs, q->cs))) if (++cc + q->cs > nc) cc = 0, cr++; q->r = cr; q->c = cc; cc += q->cs; } }
          else { if (q->r >= 0) { cr = q->r; while (!FREE_(cr, cc, q->rs, q->cs) && guard++ < W) cc++; q->c = cc; } else { while (guard++ < ucap && !(cr + q->rs <= nr && FREE_(cr, cc, q->rs, q->cs))) if (++cr + q->rs > nr) cr = 0, cc++; q->r = cr; q->c = cc; cr += q->rs; } }
          TAKE_(q); if (q->r + q->rs > nr) nr = q->r + q->rs; if (q->c + q->cs > nc) nc = q->c + q->cs; }
      free(used); }
    T = calloc(nc, sizeof *T); for (i = 0; i < nc; i++) T[i] = i < dc ? ct[i] : s->acol; free(ct); ct = T; T = calloc(nr, sizeof *T); for (i = 0; i < nr; i++) T[i] = i < dr ? rt[i] : s->arow; free(rt); rt = T;
    cs = calloc(nc, 4); rs = calloc(nr, 4); mn = calloc(n + 1, 4); mx = calloc(n + 1, 4);
    for (i = 0; i < n; i++) { float a, m; k = g[i].b; edges(k, iw); intrinsic(k, &a, &m); if (k->st->clip || k->st->minw.t == L_LEN && !k->st->minw.pct) a = size_of(k, &k->st->minw, 0, BPW(k), 0) >= 0 ? size_of(k, &k->st->minw, 0, BPW(k), 0) : BPW(k); mn[i] = a + k->m[1] + k->m[3]; mx[i] = m + k->m[1] + k->m[3]; }
    size_tracks(ct, nc, cs, iw, s->gapx, g, n, 0, mn, mx, s->justify == AL_AUTO || s->justify == AL_STRETCH);
    for (i = 0; i < n; i++) { float w = s->gapx * (g[i].cs - 1), fw; int ji = g[i].b->st->jself ? g[i].b->st->jself : s->jitems; k = g[i].b; for (j = g[i].c; j < g[i].c + g[i].cs && j < nc; j++) w += cs[j]; edges(k, w); fw = size_of(k, &k->st->w, w, BPW(k), 1); if (fw < 0 && k->kind != B_REPL) { if ((ji == AL_AUTO || ji == AL_STRETCH) && k->st->m[1].t != L_AUTO && k->st->m[3].t != L_AUTO) fw = w - k->m[1] - k->m[3]; else { float a, m; intrinsic(k, &a, &m); fw = fmn(fmx(a, w - k->m[1] - k->m[3]), m); } } if (fw >= 0) fw = clampw(k, fw, w); g[i].fw = fw; g[i].w = w; measure(k, w, -1, fw, -1); mn[i] = mx[i] = k->h + k->m[0] + k->m[2]; }
    size_tracks(rt, nr, rs, ih, s->gapy, g, n, 1, mn, mx, s->content == AL_AUTO || s->content == AL_STRETCH);
    { float sumc = s->gapx * (nc - 1), sumr = s->gapy * (nr - 1), stc, gc = s->gapx, gr = s->gapy; for (i = 0; i < nc; i++) sumc += cs[i]; for (i = 0; i < nr; i++) sumr += rs[i]; H = sumr; spread(s->justify, iw - sumc, nc, &stc, &gc); st = 0; gp = gr; if (ih >= 0) spread(s->content, ih - sumr, nr, &st, &gp);
      for (i = 0; i < n; i++) {
        float w = gc * (g[i].cs - 1), h = gp * (g[i].rs - 1), fx, fy; Style *t; int ai, ji; k = g[i].b; t = k->st; ai = t->self ? t->self : s->items; ji = t->jself ? t->jself : s->jitems; x = ox + stc; y = oy + st; for (j = 0; j < g[i].c; j++) x += cs[j] + gc; for (j = 0; j < g[i].r; j++) y += rs[j] + gp; for (j = g[i].c; j < g[i].c + g[i].cs && j < nc; j++) w += cs[j]; for (j = g[i].r; j < g[i].r + g[i].rs && j < nr; j++) h += rs[j];
        if ((ai == AL_AUTO || ai == AL_STRETCH) && k->kind != B_REPL && t->h.t == L_AUTO && !(t->ratio > 0) && t->m[0].t != L_AUTO && t->m[2].t != L_AUTO) { float want = clamph(k, h - k->m[0] - k->m[2], h); if (fabsf(want - k->h) > .05f) lay_item(k, w, h, k->w, want); else lay_item(k, g[i].w, -1, g[i].fw, -1); } else if (t->h.t == L_LEN && t->h.pct) lay_item(k, w, h, k->w, -1); else lay_item(k, g[i].w, -1, g[i].fw, -1);
        fx = w - k->w - k->m[1] - k->m[3]; fy = h - k->h - k->m[0] - k->m[2]; k->x = x + k->m[3] + (t->m[3].t == L_AUTO ? (t->m[1].t == L_AUTO ? fx / 2 : fx) : ji == AL_CENTER ? fx / 2 : ji == AL_END ? fx : 0); k->y = y + k->m[0] + (t->m[0].t == L_AUTO ? (t->m[2].t == L_AUTO ? fy / 2 : fy) : ai == AL_CENTER ? fy / 2 : ai == AL_END ? fy : 0); if (b->base < 0 && k->base >= 0) b->base = k->y + k->base; } }
    free(g); free(ct); free(rt); free(cs); free(rs); free(mn); free(mx); return H;
}

/* ---------------------------------------------------------------- tables */
typedef struct { Box **row; int nr; Box **cell; int nc; } Tb;    /* cell: nr x nc, a box at its left upper place only */
static void rows_of(Box *b, Box ***r, int *n, int *cap) { Box *k; for (k = b->first; k; k = k->next) if (k->oof) continue; else if (k->disp == D_ROW) { if (*n == *cap) *r = realloc(*r, (*cap = *cap * 2 + 16) * sizeof **r); (*r)[(*n)++] = k; } else if (k->disp == D_ROWGROUP) rows_of(k, r, n, cap); }
static void table_grid(Box *b, Tb *t) {
    int cap = 0, i, j, c, wide = 8, *busy; Box *k; memset(t, 0, sizeof *t); rows_of(b, &t->row, &t->nr, &cap); if (!t->nr) return; busy = calloc(400, sizeof(int)); t->cell = calloc((size_t)t->nr * 400, sizeof(Box *)); (void)wide;
    for (i = 0; i < t->nr; i++) { c = 0; for (k = t->row[i]->first; k; k = k->next) { if (k->oof || k->disp != D_CELL) continue; while (c < 399 && busy[c] > i) c++; if (c >= 399) break; if (k->span > 400 - c) k->span = 400 - c; if (k->rspan > t->nr - i) k->rspan = t->nr - i; k->col = c; k->num = i; t->cell[i * 400 + c] = k; for (j = 0; j < k->span; j++) busy[c + j] = i + k->rspan; c += k->span; if (c > t->nc) t->nc = c; } } free(busy);
}
static int table_cols_(Box *b, Tb *t, float *mn, float *mx, float *want) {      /* want: a width that was asked for; below 0: percent */
    int i, j, pass; Box *k; for (i = 0; i < t->nc; i++) mn[i] = mx[i] = want[i] = 0;
    { int c = 0; Box *q; for (k = b->first; k; k = k->next) if (k->disp == D_COL) { Box *one = k->first ? k->first : k; for (q = one; q; q = k->first ? q->next : 0) { int sp = 1; const char *v = q->n ? attr(q->n, atom("span", 4)) : 0; if (v && atoi(v) > 0) sp = atoi(v); while (sp-- && c < t->nc) { if (q->st->w.t == L_LEN) want[c] = q->st->w.pct ? -q->st->w.pct : q->st->w.px; c++; } } } }
    for (pass = 0; pass < 2; pass++) for (i = 0; i < t->nr; i++) for (j = 0; j < t->nc; j++) if ((k = t->cell[i * 400 + j]) && (k->span > 1) == pass) {
        float a, m, w = 0; if (b->st->collapse) k->res_ = (float)((j > 0) | (i > 0) << 1); intrinsic(k, &a, &m); if (k->st->w.t == L_LEN) { if (k->st->w.pct) w = -k->st->w.pct; else if (k->st->w.px > 0) w = k->st->w.px + (k->st->border_box ? 0 : BPW(k)), m = fmx(a, w), w = m; }
        if (!pass) { mn[j] = fmx(mn[j], a); mx[j] = fmx(mx[j], m); if (w < 0) want[j] = fmn(want[j], w); else if (w > 0 && want[j] >= 0) want[j] = fmx(want[j], w); }
        else { float sa = 0, sm = 0; int c, e = j + k->span, f = 0; for (c = j; c < e; c++) sa += mn[c], sm += mx[c], f += want[c] == 0; if (!b->st->collapse) a -= b->st->bspace * (k->span - 1), m -= b->st->bspace * (k->span - 1); if (a > sa) for (c = j; c < e; c++) mn[c] += (a - sa) * (sm > 0 ? mx[c] / sm : 1.f / k->span); if (m > sm) for (c = j; c < e; c++) if (f ? want[c] == 0 : 1) mx[c] += (m - sm) / (f ? f : k->span); } }
    for (i = 0; i < t->nc; i++) { if (want[i] > 0) mx[i] = fmx(mn[i], want[i]); if (mx[i] < mn[i]) mx[i] = mn[i]; } return t->nc;
}
static int table_cols(Box *b, float *mn, float *mx, int cap, float *want) { Tb t; int n; table_grid(b, &t); n = table_cols_(b, &t, mn, mx, want); free(t.row); free(t.cell); (void)cap; return n; }
static void shift_in(Box *k, float d) { Box *q; int i; for (q = k->first; q; q = q->next) if (q->kind != B_TEXT && q->kind != B_INLINE) q->y += d; else if (q->kind == B_INLINE) { } for (i = 0; i < k->nfr; i++) { k->fr[i].y += d; k->fr[i].base += d; } for (i = 0; i < k->nln; i++) k->ln[i].y += d; if (k->base >= 0) k->base += d; { Box *inl; for (inl = k->first; inl; inl = inl->next) if (inl->kind == B_INLINE) { Box *w; for (w = inl->first; w; w = w->next) if (w->kind != B_TEXT && w->kind != B_INLINE) w->y += d; } } }
static float table(Box *b, float iw, float ih) {
    Tb t; float *mn, *mx, *want, *cw, *rh, sp = b->st->collapse ? 0 : b->st->bspace, sa = 0, sm = 0, room, ox = b->b[3] + b->p[3], oy = b->b[0] + b->p[0], y = 0; int i, j; Box *k, *q; table_grid(b, &t);
    for (k = b->first; k; k = k->next) if (k->oof) note_abs(k, ox, oy); else if (k->disp == D_CAPTION) { edges(k, iw); lay_item(k, iw, -1, iw, -1); k->x = ox; k->y = oy + y; y += k->h; }
    if (!t.nr) { free(t.row); free(t.cell); return y; } mn = calloc(t.nc * 4 + t.nr, sizeof(float)); mx = mn + t.nc; want = mx + t.nc; cw = want + t.nc; rh = cw + t.nc; table_cols_(b, &t, mn, mx, want); room = iw - sp * (t.nc + 1);
    if (b->st->tfixed && b->st->w.t == L_LEN) { float left = room; int f = 0; for (i = 0; i < t.nc; i++) want[i] = 0; for (i = 0; i < t.nc; i++) { k = t.cell[i]; if (k && k->span == 1 && k->st->w.t == L_LEN) want[i] = k->st->w.pct ? k->st->w.pct * iw / 100 : k->st->w.px + (k->st->border_box ? 0 : BPW(k)); if (want[i] > 0) left -= want[i]; else f++; } for (i = 0; i < t.nc; i++) cw[i] = want[i] > 0 ? want[i] + (f ? 0 : left / t.nc) : fmx(left / f, 0); }
    else { float pc = 0; int autos = 0; for (i = 0; i < t.nc; i++) { if (want[i] < 0) { float w = -want[i] * room / 100; mx[i] = fmx(mn[i], w); pc += mx[i]; } else if (!want[i]) autos++; sa += mn[i]; sm += mx[i]; }
        if (sm <= room) { float ex = room - sm, base = 0; for (i = 0; i < t.nc; i++) if (autos ? !want[i] : 1) base += fmx(mx[i], .01f); for (i = 0; i < t.nc; i++) cw[i] = mx[i] + ((autos ? !want[i] : 1) ? ex * fmx(mx[i], .01f) / base : 0); }
        else if (sa >= room) for (i = 0; i < t.nc; i++) cw[i] = mn[i]; else for (i = 0; i < t.nc; i++) cw[i] = mn[i] + (room - sa) * (mx[i] - mn[i]) / fmx(sm - sa, .001f); (void)pc; }
    for (i = 0; i < t.nr; i++) { Box *r = t.row[i]; if (r->st->h.t == L_LEN && !r->st->h.pct) rh[i] = r->st->h.px; for (j = 0; j < t.nc; j++) if ((k = t.cell[i * 400 + j])) { float w = sp * (k->span - 1); int c; for (c = j; c < j + k->span && c < t.nc; c++) w += cw[c]; edges(k, w); { Len h = k->st->h; Flt fl = { 0 }; Cn cn = { 0 }; cn.cw = w; cn.ch = -1; cn.fw = w; cn.fh = -1; cn.fl = &fl; lay(k, &cn); free(fl.f); (void)h; } k->sy = k->h; if (k->rspan == 1) rh[i] = fmx(rh[i], k->h); } }
    for (i = 0; i < t.nr; i++) for (j = 0; j < t.nc; j++) if ((k = t.cell[i * 400 + j]) && k->rspan > 1) { float h = sp * (k->rspan - 1); int r; for (r = i; r < i + k->rspan; r++) h += rh[r]; if (k->h > h) rh[i + k->rspan - 1] += k->h - h; }
    { float sum = y + sp * (t.nr + 1); for (i = 0; i < t.nr; i++) sum += rh[i]; if (ih > sum) { float ex = ih - sum, tot = sum - y - sp * (t.nr + 1); for (i = 0; i < t.nr; i++) rh[i] += tot > 0 ? ex * rh[i] / tot : ex / t.nr; } }
    y += sp; { Box *grp = 0; float gy = 0; for (i = 0; i < t.nr; i++) {
        Box *r = t.row[i], *g = r->parent == b ? 0 : r->parent; float x = sp; if (g != grp) { grp = g; if (g) { g->x = ox; g->y = oy + y; g->w = iw; gy = y; } } r->x = g ? 0 : ox; r->y = g ? y - gy : oy + y; r->w = iw; r->h = rh[i]; if (g) g->h = y - gy + rh[i];
        for (j = 0; j < t.nc; j++) { if ((k = t.cell[i * 400 + j])) { float h = sp * (k->rspan - 1), ex; int c, v = k->st->valign; for (c = i; c < i + k->rspan; c++) h += rh[c]; k->x = x; k->y = 0; ex = h - k->h; k->h = h; if (ex > .01f) { k->now = 0; if (v == VA_MIDDLE) shift_in(k, ex / 2); else if (v == VA_BOTTOM) shift_in(k, ex); } if (b->base < 0 && k->base >= 0) b->base = oy + y + k->base; } x += cw[j] + sp; }
        for (q = r->first; q; q = q->next) if (q->oof) note_abs(q, 0, 0); y += rh[i] + sp; } }
    free(mn); free(t.row); free(t.cell); return y;
}

/* ---------------------------------------------------------------- one box */
static void lay_(Box *b, Cn *c);
static void lay(Box *b, Cn *c) {
    int i; if (b->kind == B_REPL || !b->bfc) { lay_(b, c); return; }
    if (b->now && !b->esc) { i = b->now - 1; if (b->mc[i].cw == c->cw && b->mc[i].ch == c->ch && b->mc[i].fw == c->fw && b->mc[i].fh == c->fh && b->mc[i].fit == c->fit) { b->w = b->mc[i].w; b->h = b->mc[i].h; b->base = b->mc[i].base; return; } }
    b->esc = 0; lay_(b, c); for (i = 0; i < b->nmc && i < 3; i++) if (b->mc[i].cw == c->cw && b->mc[i].ch == c->ch && b->mc[i].fw == c->fw && b->mc[i].fh == c->fh && b->mc[i].fit == c->fit) break; if (i == b->nmc || i == 3) i = b->nmc < 3 ? b->nmc++ : (b->now % 3);
    b->mc[i].cw = c->cw; b->mc[i].ch = c->ch; b->mc[i].fw = c->fw; b->mc[i].fh = c->fh; b->mc[i].fit = c->fit; b->mc[i].w = b->w; b->mc[i].h = b->h; b->mc[i].base = b->base; b->now = i + 1;
}
static void lay_(Box *b, Cn *c) {
    Style *s = b->st; float W, ih = -1, h, iw, ch; int posd = (s->pos || (s->stack && (s->tx || s->ty || s->txp || s->typ))) && !b->anon; Flt own = { 0 }; Flt *fl = c->fl; float fx = c->fx, fy = c->fy;
    if (b->kind == B_REPL) { repl_size(b, c); return; }
    b->base = -1; if (b->oof == 0 || posd) drop_abs(b);
    if (c->fw >= 0) W = c->fw; else { W = size_of(b, &s->w, c->cw, BPW(b), 1); if (W < 0 || b->disp == D_TABLE || b->disp == D_INLINE_TABLE) { float av = c->cw - b->m[1] - b->m[3], a, m; if (c->fit || b->disp == D_TABLE || b->disp == D_INLINE_TABLE || b->disp == D_INLINE_BLOCK || b->disp == D_INLINE_FLEX || b->disp == D_INLINE_GRID) { intrinsic(b, &a, &m); if (W >= 0) W = fmx(W, a); else { W = fmn(fmx(a, av), m); if (s->ratio > 0 && s->h.t == L_LEN && !s->h.pct && b->kind == B_BLOCK) W = s->h.px * s->ratio; } } else W = fmx(av, 0); } W = clampw(b, W, c->cw); }
    b->w = W; iw = fmx(W - BPW(b), 0);
    if (c->fh >= 0) ih = fmx(c->fh - BPH(b), 0); else { h = size_of(b, &s->h, c->ch, BPH(b), 0); if (h >= 0) ih = fmx(clamph(b, h, c->ch) - BPH(b), 0); else if (s->ratio > 0 && b->disp != D_CELL) { ih = s->border_box ? fmx(W / s->ratio - BPH(b), 0) : iw / s->ratio; } }
    if (b->bfc || !fl) { fl = &own; fx = fy = 0; } b->cw_ = ih;
    fx += b->b[3] + b->p[3]; fy += b->b[0] + b->p[0];
    if (b->disp == D_TABLE || b->disp == D_INLINE_TABLE) ch = table(b, iw, ih); else if (b->disp == D_FLEX || b->disp == D_INLINE_FLEX) ch = flex(b, iw, ih); else if (b->disp == D_GRID || b->disp == D_INLINE_GRID) ch = grid(b, iw, ih); else if (b->inl) ch = inline_flow(b, iw, fl, fx, fy); else ch = block_flow(b, iw, ih, fl, fx, fy);
    if (fl == &own) { int i; for (i = 0; i < own.n; i++) if (own.f[i].y1 - fy > ch) ch = own.f[i].y1 - fy; }
    if (ih >= 0 && !(b->disp == D_TABLE && ch > ih) && !(b->disp == D_CELL && ch > ih) && !(s->ratio > 0 && s->h.t != L_LEN && c->fh < 0 && ch > ih && !s->clip)) h = ih; else h = ch;
    if (b->n && b->n->tag == T_button && (b->disp == D_BLOCK || b->disp == D_INLINE_BLOCK) && h > ch + .5f) shift_in(b, (h - ch) / 2);      /* what is in a button stands in its middle */
    b->h = h + BPH(b); if (c->fh < 0) { float o = b->h; b->h = clamph(b, b->h, c->ch); if (b->h > o + .01f && ih < 0 && (b->disp == D_FLEX || b->disp == D_INLINE_FLEX) && s->fdir) { Cn d = *c; d.fw = W; d.fh = b->h; free(own.f); lay_(b, &d); return; } }
    free(own.f); if (posd && b->abs) lay_abs(b);
}

/* moves what is shifted by position: relative and transform, and finds out how far the contents of each box reach */
static void post(Box *b) {
    Box *k; Style *s = b->st; float x0 = 0, y0 = 0, x1 = b->w, y1 = b->h; int i;
    if (relin) for (i = 0; i < b->nfr; i++) { Frag *f = &b->fr[i]; float dx = 0, dy = 0; Box *q; for (q = f->kind == 2 ? f->b->parent : f->b; q && q != b; q = q->parent) if (q->kind == B_INLINE && q->st->pos == POS_REL) { Style *t = q->st; if (t->pin[3].t == L_LEN) dx += len(&t->pin[3], b->w); else if (t->pin[1].t == L_LEN) dx -= len(&t->pin[1], b->w); if (t->pin[0].t == L_LEN) dy += len(&t->pin[0], b->h); else if (t->pin[2].t == L_LEN) dy -= len(&t->pin[2], b->h); } if (dx || dy) { f->x += dx; f->y += dy; f->base += dy; if (f->kind == 2) f->b->x += dx, f->b->y += dy; } }
    if (!b->anon && b->kind != B_TEXT) {
        if (s->pos == POS_REL && b->kind != B_INLINE) { float pw = b->parent ? b->parent->w : P->vw, ph = b->parent ? b->parent->h : P->vh; if (s->pin[3].t == L_LEN) b->x += len(&s->pin[3], pw); else if (s->pin[1].t == L_LEN) b->x -= len(&s->pin[1], pw); if (s->pin[0].t == L_LEN) b->y += len(&s->pin[0], ph); else if (s->pin[2].t == L_LEN) b->y -= len(&s->pin[2], ph); }
        if (s->tx || s->ty || s->txp || s->typ) b->x += s->tx + s->txp * b->w / 100, b->y += s->ty + s->typ * b->h / 100; }
    for (i = 0; i < b->nfr; i++) { Frag *f = &b->fr[i]; float fx = b->b[3] + b->p[3] + f->x, fy = b->b[0] + b->p[0]; if (f->kind == 0) { if (fx + f->w > x1) x1 = fx + f->w; if (fy + f->base + f->h * .4f > y1) y1 = fy + f->base + f->h * .4f; if (fy + f->base - f->h < y0) y0 = fy + f->base - f->h; if (fx < x0) x0 = fx; } }
    for (k = b->first; k; k = k->next) { if (k->kind == B_TEXT || k->kind == B_BR) continue; post(k); if (k->x + k->ox0 < x0) x0 = k->x + k->ox0; if (k->y + k->oy0 < y0) y0 = k->y + k->oy0; if (k->x + k->ox1 > x1) x1 = k->x + k->ox1; if (k->y + k->oy1 > y1) y1 = k->y + k->oy1; }
    if (s->clip && b->kind == B_BLOCK) x0 = y0 = 0, x1 = b->w, y1 = b->h; { Shadow *sh; for (sh = s->shadow; sh; sh = sh->next) if (!sh->inset) { float r = sh->blur + sh->spread; x0 = fmn(x0, sh->x - r); y0 = fmn(y0, sh->y - r); x1 = fmx(x1, b->w + sh->x + r); y1 = fmx(y1, b->h + sh->y + r); } if (s->outc) { float r = s->outw + s->outo; x0 = fmn(x0, -r); y0 = fmn(y0, -r); x1 = fmx(x1, b->w + r); y1 = fmx(y1, b->h + r); } } b->ox0 = x0; b->oy0 = y0; b->ox1 = x1; b->oy1 = y1;
}
void layout(Page *p) {
    Box *r; Node *n; Cn c = { 0 }; Flt fl = { 0 }; Style *rs; P = p; p->boxes = 0; relin = 0; for (n = p->doc; n; n = next_node(n, p->doc)) n->box = 0; pl_free(p); p->root = 0; p->sel0 = p->sel1 = 0;
    if (!p->html || !p->html->st) return; rs = anon_style(p->html->st, D_BLOCK); r = box_new(0, 0, rs, B_BLOCK); r->disp = D_FLOW_ROOT; r->bfc = 1; r->anon = 1; p->root = r; build(p->html, r); fix_block(r);
    c.cw = p->vw; c.ch = p->vh; c.fw = p->vw; c.fh = -1; c.fl = &fl; lay(r, &c); free(fl.f); if (r->h < p->vh) r->h = p->vh; lay_abs(r); { int g = 0; while (r->abs && g++ < 5) lay_abs(r); } post(r);
    p->width = r->ox1 > p->vw ? r->ox1 : p->vw; p->height = r->oy1; { Style *h = p->html->st, *b = p->body ? p->body->st : 0; u32 bg = h->bg; if (!(bg >> 24) && !h->bgs && b) bg = b->bg; p->bg = bg >> 24 == 255 ? bg : bg >> 24 ? bg : (h->dark || (b && b->dark)) ? 0xff121212 : 0xffffffff; if (h->clip && p->height > p->vh && r->first && 0) p->height = p->vh; }
}
void box_place(Box *b, float *x, float *y) { *x = *y = 0; for (; b; b = b->parent) *x += b->x, *y += b->y; }

/* what is at a place on the page: the innermost element */
static Node *hit; static Box *hitb;
static void probe(Box *b, float x, float y) {                      /* x, y within b's border box */
    Box *k; int i; if (x < b->ox0 - 1 || y < b->oy0 - 1 || x > b->ox1 + 1 || y > b->oy1 + 1) return; if (b->st->hidden && b->kind != B_BLOCK) return;
    if (x >= 0 && y >= 0 && x < b->w && y < b->h && b->n && !b->st->hidden && b->kind != B_INLINE) hit = b->n, hitb = b;
    for (i = 0; i < b->nfr; i++) { Frag *f = &b->fr[i]; float fx = x - b->b[3] - b->p[3], fy = y - b->b[0] - b->p[0]; if (f->kind == 0 && !f->b->st->hidden && fx >= f->x && fx < f->x + f->w && fy >= f->base - f->h * 1.15f && fy < f->base + f->h * .4f) { hit = f->b->n; hitb = f->b; } }
    for (k = b->first; k; k = k->next) if (k->kind != B_TEXT && k->kind != B_BR && !(k->st->stack || k->st->pos)) probe(k, x - k->x, y - k->y);
    for (k = b->first; k; k = k->next) if (k->kind != B_TEXT && k->kind != B_BR && (k->st->stack || k->st->pos)) probe(k, x - k->x, y - k->y);
}
Box *box_at(Page *p, float x, float y, Node **n) { hit = 0; hitb = 0; if (p->root) probe(p->root, x, y); if (n) *n = hit; return hitb; }

/* ---- for whoever uses the page ---- */
static int inside(Box *b, Box *top) { for (; b; b = b->parent) if (b == top) return 1; return 0; }
int node_rect(Node *n, float *x, float *y, float *w, float *h) {
    Box *b = n->box, *c; int i; if (!b) { Node *k; for (k = n->first; k; k = k->next) if (node_rect(k, x, y, w, h)) return 1; return 0; }
    if (b->kind != B_INLINE && b->kind != B_TEXT) { box_place(b, x, y); *w = b->w; *h = b->h; return 1; }
    for (c = b->parent; c && c->kind == B_INLINE; c = c->parent); if (!c) return 0; { float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, X, Y; box_place(c, &X, &Y); X += c->b[3] + c->p[3]; Y += c->b[0] + c->p[0]; for (i = 0; i < c->nfr; i++) { Frag *f = &c->fr[i]; float t, e; if (!inside(f->b, b)) continue; t = f->kind == 0 ? f->base - f->h : f->y; e = f->kind == 0 ? f->base + f->h * .28f : f->y + f->h; if (f->x < x0) x0 = f->x; if (f->x + f->w > x1) x1 = f->x + f->w; if (t < y0) y0 = t; if (e > y1) y1 = e; } if (x1 < x0) return 0; *x = X + x0; *y = Y + y0; *w = x1 - x0; *h = y1 - y0; return 1; }
}
static float bestd; static Box *bestb; static int besto;
static void near_(Box *b, float x, float y) {
    Box *k; int j, i; float X = x - b->b[3] - b->p[3], Y = y - b->b[0] - b->p[0]; if (b->st->clip && b->kind == B_BLOCK && !b->anon && b->h < 1) return;
    for (j = 0; j < b->nln; j++) { Line *l = &b->ln[j]; float dy = Y < l->y ? l->y - Y : Y > l->y + l->h ? Y - l->y - l->h : 0; if (dy * 1000 > bestd) continue; for (i = l->f0; i < l->f1; i++) { Frag *f = &b->fr[i]; float dx, d; if (f->kind != 0 || f->b->st->hidden) continue; dx = X < f->x ? f->x - X : X > f->x + f->w ? X - f->x - f->w : 0; d = dy * 1000 + dx; if (d < bestd) { int o = dx > 0 ? (X < f->x ? 0 : f->n) : text_fit(f->b->st, f->s, f->n, X - f->x); if (dx <= 0 && o < f->n) { int c, u = utf8_get(f->s + o, f->n - o, &c); if (text_width(f->b->st, f->s, o) + text_width(f->b->st, f->s + o, u) / 2 < X - f->x) o += u; } bestd = d; bestb = f->b; besto = (int)(f->s - f->b->s) + o; } } }
    for (k = b->first; k; k = k->next) if (k->kind == B_BLOCK || k->kind == B_INLINE) near_(k, x - k->x, y - k->y);
}
Box *text_at(Page *p, float x, float y, int *off) { bestd = 1e30f; bestb = 0; if (p->root) near_(p->root, x, y); *off = besto; return bestb; }
static int sel_range(Page *p, Box *b, int *a, int *z) {            /* the part of a text that is selected */
    Box *f = p->sel0, *t = p->sel1; int x = p->so0, y = p->so1; if (!f || !t) return 0; if (f->num > t->num || (f == t && x > y)) { Box *q = f; int o = x; f = t; t = q; x = y; y = o; } if (b->num < f->num || b->num > t->num) return 0; *a = b == f ? x : 0; *z = b == t ? y : b->len; return *z > *a;
}
int sel_part(Page *p, Frag *f, int *a, int *b) { int x, y, o = (int)(f->s - f->b->s); if (!sel_range(p, f->b, &x, &y)) return 0; x -= o; y -= o; if (x < 0) x = 0; if (y > f->n) y = f->n; *a = x; *b = y; return y > x; }
typedef struct { char *s; int n, cap; } Out; static void out(Out *o, const char *s, int n) { if (o->n + n + 2 > o->cap) o->s = realloc(o->s, o->cap = (o->n + n) * 2 + 256); memcpy(o->s + o->n, s, n); o->n += n; o->s[o->n] = 0; }
static void sel_walk(Page *p, Box *b, Out *o) {
    Box *k; int j, i, a, z, any = 0; for (j = 0; j < b->nln; j++) { Line *l = &b->ln[j]; for (i = l->f0; i < l->f1; i++) { Frag *f = &b->fr[i]; if (f->kind != 0 || f->b->st->hidden) continue; if (sel_part(p, f, &a, &z)) { if (!any && o->n && o->s[o->n - 1] != '\n') out(o, "\n", 1); else if (any && any != j + 1 && o->s[o->n - 1] != '\n' && o->s[o->n - 1] != ' ') out(o, " ", 1); else if (any == j + 1 && i > l->f0 && f->x > b->fr[i - 1].x + b->fr[i - 1].w + .5f && o->s[o->n - 1] != ' ') out(o, " ", 1); any = j + 1; out(o, f->s + a, z - a); { const char *e = f->s + f->n; if (z == f->n && e < f->b->s + f->b->len && *e == '\n') out(o, "\n", 1); } } } }
    for (k = b->first; k; k = k->next) if (k->kind == B_BLOCK || k->kind == B_INLINE) sel_walk(p, k, o);
}
char *sel_text(Page *p) { Out o = { 0, 0, 0 }; if (!p->sel0 || !p->root) return 0; out(&o, "", 0); sel_walk(p, p->root, &o); while (o.n && (o.s[o.n - 1] == '\n' || o.s[o.n - 1] == ' ')) o.s[--o.n] = 0; return o.s; }
static Box *fb; static int fo, fdir_, fnum, foff, fwrap_; static const char *fw_;
static int same_low(const char *a, const char *b, int n) { int i; for (i = 0; i < n; i++) { int x = (u8)a[i], y = (u8)b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; } return 1; }
static void find_in(Box *b) { Box *k; int n = (int)strlen(fw_), i; if (b->kind == B_TEXT && !b->st->hidden) for (i = 0; i + n <= b->len; i++) if (same_low(b->s + i, fw_, n)) { int after = b->num > fnum || (b->num == fnum && i > foff), before = b->num < fnum || (b->num == fnum && i < foff); if (fwrap_ || (fdir_ > 0 ? after : before)) { if (fdir_ > 0 ? !fb : 1) fb = b, fo = i; } } for (k = b->first; k; k = k->next) if (fdir_ < 0 || !fb) find_in(k); }
int find_text(Page *p, const char *what, int dir) { if (!*what || !p->root) return 0; fw_ = what; fdir_ = dir; fb = 0; fnum = p->sel0 ? p->sel0->num : dir > 0 ? -1 : 1 << 30; foff = p->sel0 ? p->so0 : 0; if (p->sel0 && p->sel1 == p->sel0 && p->so1 < p->so0) foff = p->so1; fwrap_ = 0; find_in(p->root); if (!fb) fwrap_ = 1, find_in(p->root); if (!fb) return 0; p->sel0 = p->sel1 = fb; p->so0 = fo; p->so1 = fo + (int)strlen(what); return 1; }
