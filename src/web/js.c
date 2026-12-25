/* Connects the JavaScript engine to the page: see js.h. The larger part of what scripts can use is written in JavaScript, in
 * dom.js; here is what that stands on, the object N with one short function for each basic thing. */
#ifdef WEB_HOST
#define JS_STACK (4 << 20)
#include "web.h"
#include "quickjs.h"
#include <setjmp.h>
#else
#include "../vendor/js/port.h"
#undef floor
#undef ceil
#undef sqrt
#undef sin
#undef cos
#undef tan
#undef atan2
#undef acos
#undef fmod
#undef round
#undef pow
#undef abort
#include "web.h"
#include "../vendor/js/quickjs.h"
#define JS_STACK (1600 << 10)                                          /* of the 2 MB that page.c gives to a page's fiber */
#endif
#include "js.h"
JsHost jshost; void css_reset(Page *p); int css_knows(const char *); int css_selector(Page *p, const char *s);

/* ---- memory for one engine: small pieces out of big ones, everything given back at once when the page goes, however it went ---- */
typedef struct Big { struct Big *prev, *next; size_t n, pad; } Big;
typedef struct { size_t n, pad; } Hd;
typedef struct Js {
    Page *p; JSRuntime *rt; JSContext *cx; JSClassID cid; JSValue hook[12]; void *freel[66]; char *chunk; size_t left, used, limit; void **chunks; int nchunks, capchunks; Big *big;
    Script *s; int ns, caps, started, ready, loaded, in, halted, layouts, opened; Node *cur; double slice, begun, lay_at; char err[400]; Node **vals, **pics; int nvals, capvals, wants_n, npics, cappics; char *wants[64];
} Js;
static Js *g;                                                        /* the one that is running; there is never more than one at a time */
static void *jm(Js *j, size_t n) {
    Hd *h; int k; if (j->used + n > j->limit) return 0; n = (n + 15) & ~(size_t)15; if (!n) n = 16;
    if (n > 65536) { Big *b = malloc(sizeof *b + sizeof(Hd) + n); if (!b) return 0; b->prev = 0; b->next = j->big; if (j->big) j->big->prev = b; j->big = b; h = (Hd *)(b + 1); h->n = n; j->used += n; return h + 1; }
    if (n <= 512) k = (int)(n / 16); else { size_t c = 768; k = 33; while (c < n) { c = k & 1 ? c / 3 * 4 : c / 2 * 3; k++; } n = c; }      /* 512 768 1024 1536 2048 ... */
    if ((h = j->freel[k])) { j->freel[k] = *(void **)(h + 1); j->used += h->n; return h + 1; }
    if (j->left < n + sizeof(Hd)) { size_t c = 1 << 20; void *m = malloc(c); if (!m) return 0; if (j->nchunks == j->capchunks) j->chunks = realloc(j->chunks, (j->capchunks = j->capchunks * 2 + 16) * sizeof(void *)); j->chunks[j->nchunks++] = m; j->chunk = m; j->left = c; }
    h = (Hd *)j->chunk; j->chunk += n + sizeof(Hd); j->left -= n + sizeof(Hd); h->n = n; h->pad = k; j->used += n; return h + 1;
}
static void jf(Js *j, void *p) { Hd *h; if (!p) return; h = (Hd *)p - 1; j->used -= h->n; if (h->n > 65536) { Big *b = (Big *)h - 1; if (b->prev) b->prev->next = b->next; else j->big = b->next; if (b->next) b->next->prev = b->prev; free(b); return; } *(void **)p = j->freel[h->pad]; j->freel[h->pad] = h; }
static void *m_calloc(void *o, size_t c, size_t n) { void *p; if (n && c > (size_t)1 << 40) return 0; p = jm(o, c * n); if (p) memset(p, 0, c * n); return p; }
static void *m_malloc(void *o, size_t n) { return jm(o, n); }
static void m_free(void *o, void *p) { jf(o, p); }
static size_t m_size(const void *p) { return p ? ((const Hd *)p)[-1].n : 0; }
static void *m_realloc(void *o, void *p, size_t n) { void *q; size_t old; if (!p) return jm(o, n); if (!n) { jf(o, p); return 0; } old = m_size(p); if (n <= old && n > old / 3) return p; if (!(q = jm(o, n))) return 0; memcpy(q, p, old < n ? old : n); jf(o, p); return q; }
static void m_drop(Js *j) { int i; Big *b, *k; for (i = 0; i < j->nchunks; i++) free(j->chunks[i]); free(j->chunks); for (b = j->big; b; b = k) { k = b->next; free(b); } }

/* ---- layout on demand ---- */
static void svg_back(Page *p) { Node *n; for (n = p->doc; n; n = next_node(n, p->doc)) if (n->type == N_ELEM && n->tag == T_svg && n->open == 1 && n->checked) { char *t = node_html(p, n, 1); n->text = pstr(p, t, -1); n->len = (int)strlen(t); n->img = 0; n->checked = 0; free(t); } }
void js_sync(Page *p) { int d = p->dirty; if (!d) return; p->dirty = 0; svg_back(p); if (d & 12) page_collect(p); if (d & 4) css_reset(p); if (d & 6 || !p->root) page_ready(p); else if (d & 1) layout(p); else return; p->relaid++; }
/* A script that asks for sizes after every small change would have the page laid out thousands of times: past a certain point it gets the sizes from before */
static void fresh(Js *j) { double t = jshost.ms(), a; if (!j->p->dirty) return; if (t - j->lay_at > 1000) j->lay_at = t, j->layouts = 0; if (j->layouts > 400) return; a = jshost.ms(); js_sync(j->p); j->layouts += 1 + (int)(jshost.ms() - a); }

/* ---- nodes as objects ---- */
static JSValue wrap(JSContext *c, Node *n) {
    JSValue a[2], pr, o; if (!n) return JS_NULL; if (n->js) return JS_DupValue(c, JS_MKPTR(JS_TAG_OBJECT, n->js));
    a[0] = JS_NewInt32(c, n->type); a[1] = JS_NewString(c, n->type == N_ELEM ? atom_name(n->tag) : ""); { JSValue sv = n->open && n->type == N_ELEM ? JS_TRUE : JS_FALSE; JSValue b[3]; b[0] = a[0]; b[1] = a[1]; b[2] = sv; pr = JS_Call(c, g->hook[0], JS_UNDEFINED, 3, b); } JS_FreeValue(c, a[1]); if (JS_IsException(pr)) return pr;
    o = JS_NewObjectProtoClass(c, pr, g->cid); JS_FreeValue(c, pr); if (JS_IsException(o)) return o; JS_SetOpaque(o, n); n->js = JS_VALUE_GET_PTR(o); return JS_DupValue(c, o);
}
static Node *nd(JSValue v) { return JS_IsObject(v) ? JS_GetOpaque(v, g->cid) : 0; }
static int connected(Node *n) { while (n->parent) n = n->parent; return n == g->p->doc; }
static void svg_touch(Node *n) { for (; n; n = n->parent) if (n->type == N_ELEM && n->tag == T_svg && n->open != 2) { if (n->open) n->checked = 1; return; } }
static void unshow(Node *t) { Node *n; for (n = t; n; n = next_node(n, t)) { n->st = n->before = n->after = 0; n->box = 0; } }
static void has_value(Js *j, Node *n) { if (j->nvals == j->capvals) j->vals = realloc(j->vals, (j->capvals = j->capvals * 2 + 64) * sizeof *j->vals); j->vals[j->nvals++] = n; }      /* so that it is given back, wherever the node ends up */
static void templates(Page *p, Node *t) { Node *n, *c, *k; for (n = t; n; n = k) { if (n->type == N_ELEM && n->tag == T_template && n->first) { if (!n->tpl) n->tpl = node_new(p, N_FRAG, 0); while ((c = n->first)) { node_remove(c); node_add(n->tpl, c, 0); } templates(p, n->tpl); } k = next_node(n, t); } }
static int sheety(Node *t) { Node *n; for (n = t; n; n = next_node(n, t)) if (n->type == N_ELEM && (n->tag == T_style || n->tag == T_link)) return 1; return 0; }
static int picty(Node *t) { Node *n; for (n = t; n; n = next_node(n, t)) if (n->type == N_ELEM && (n->tag == T_img || n->tag == T_video || n->tag == T_source || n->tag == T_input)) return 1; return 0; }
static void sheet_gone(Page *p, Node *t) { int i, k; for (i = k = 0; i < p->nsheet; i++) { Node *n; for (n = p->sheet[i].node; n && n != t; n = n->parent); if (!n) p->sheet[k++] = p->sheet[i]; else p->dirty |= 4; } p->nsheet = k; }
/* an <svg> comes as one piece of text; when a script wants to look inside it becomes nodes */
static void open_svg(Node *n) { char *t; int l; if (n->tag != T_svg || n->type != N_ELEM || n->open || !n->text) return; t = n->text; l = n->len; n->open = 1; html_parse(g->p, n, t, l); }
static int open_all(Js *j) { Node *n; int k = 0; if (j->opened == j->p->elements) return 0; for (n = j->p->doc; n; n = next_node(n, j->p->doc)) if (n->type == N_ELEM && n->tag == T_svg && !n->open && n->text) open_svg(n), k++; j->opened = j->p->elements; return k; }
static int svg_word(const char *s) {                                 /* a selector that means something inside of an <svg>? */
    static const char *w[] = { "svg", "g", "path", "circle", "rect", "line", "text", "tspan", "use", "polygon", "polyline", "ellipse", "defs", "stop", "image", "symbol", "*" }; int i, k; while (*s) { if (*s == '.' || *s == '#' || *s == ':') { s++; while (isalnum(*s) || *s == '-' || *s == '_' || *s == ':') s++; continue; } if (*s == '[') { while (*s && *s != ']') s++; continue; } for (k = 0; isalnum(s[k]) || s[k] == '-' || s[k] == '*'; k++); if (k) for (i = 0; i < (int)(sizeof w / sizeof *w); i++) if ((int)strlen(w[i]) == k && !strnicmp(s, w[i], k) && !(k == 1 && *s == '*' && s[1])) return 1; s += k ? k : 1; } return 0; }
/* what stands in a <style>, <script>, <title> or <textarea> is kept as plain text; scripts see it as a text node */
static int is_raw(Node *n) { return n->type == N_ELEM && !n->open && (n->tag == T_style || n->tag == T_script || n->tag == T_title || n->tag == T_textarea); }
static void raw_kid(Node *n) { if (is_raw(n) && !n->first && n->text && n->len) { Node *q = node_new(g->p, N_TEXT, 0); q->text = pstr(g->p, n->text, n->len); q->len = n->len; node_add(n, q, 0); } }
static void raw_sync(Page *p, Node *k) { char *z; if (!is_raw(k)) return; z = node_text(p, k); k->text = z; k->len = (int)strlen(z); if (k->tag == T_style) { sheet_gone(p, k); if (connected(k)) p->dirty |= 12; } if (k->tag == T_title && connected(k)) snprintf(p->title, sizeof p->title, "%s", z); }
static int runnable(Node *n, int *mod) {
    char *t = attr(n, A_type); *mod = 0; if (n->closed || n->tag != T_script) return 0; if (t && *t) { while (*t == ' ') t++; if (!stricmp(t, "module")) *mod = 1; else if (strnicmp(t, "text/javascript", 15) && strnicmp(t, "application/javascript", 22) && strnicmp(t, "application/x-javascript", 24) && strnicmp(t, "text/ecmascript", 15)) return 0; } if (!*mod && attr(n, A_nomodule)) return 0; return 1;
}
static Script *add_script(Js *j, Node *n, int late) {
    int mod; Script *s; char *u; if (!runnable(n, &mod)) return 0; u = attr(n, A_src); if (!u && !n->len && !(n->first)) return 0; n->closed = 1; if (j->ns == j->caps) j->s = realloc(j->s, (j->caps = j->caps * 2 + 16) * sizeof *j->s); s = &j->s[j->ns++]; memset(s, 0, sizeof *s); s->n = n; s->kind = mod;
    s->mode = late ? 2 : attr(n, A_async) && (u || mod) ? 2 : mod || (u && attr(n, A_defer)) ? 1 : 0;
    if (u) { char b[4096]; url_join(j->p->base ? j->p->base : j->p->url, u, b, sizeof b); s->url = strdup(b); if (!strncmp(b, "data:", 5)) { char ty[60]; int k; u8 *d = data_url(b, &k, ty, 60); s->text = (char *)d; s->len = d ? k : 0; s->state = d ? 1 : 2; } } else { char *t = n->text && n->len ? n->text : node_text(j->p, n); s->text = strdup(t); s->len = (int)strlen(t); s->state = 1; } return s;
}
static void run_script(Js *j, int i);
/* a piece of the tree has been put into the page: its scripts get their turn */
static void inserted(Js *j, Node *t) { Node *n; if (!connected(t)) return; for (n = t; n; n = next_node(n, t)) if (n->type == N_ELEM && n->tag == T_script && !n->closed) { Script *s = add_script(j, n, 1); if (s && !s->url && !s->kind && j->started) { int k = (int)(s - j->s); run_script(j, k); } } }

/* ---- the functions ---- */
enum { F_doc, F_type, F_tag, F_par, F_first, F_last, F_prev, F_next, F_mk, F_ins, F_rm, F_data, F_text, F_raw, F_ga, F_sa, F_an, F_q, F_m, F_html, F_ser, F_val, F_chk, F_opt, F_active, F_focus, F_rect, F_cs, F_view, F_scroll, F_url, F_loc, F_nav, F_http, F_ms, F_wall, F_zone, F_rnd, F_log, F_store, F_cookie, F_media, F_title, F_enc, F_dec, F_img, F_at, F_wants, F_submit, F_press, F_cur, F_svg, F_join, F_hint, F_rs, F_compile, F_supp, F_clone, F_dirty, F_sheets, F_eq, F_has, F_proto, F_sel, F_tpl };
static JSValue str_(JSContext *c, const char *s, int n) { return JS_NewStringLen(c, s, n); }
static const char *css_colour(u32 v, char *b) { int a = v >> 24; if (a == 255) sprintf(b, "rgb(%d, %d, %d)", v >> 16 & 255, v >> 8 & 255, v & 255); else if (!a) strcpy(b, "rgba(0, 0, 0, 0)"); else { int f = (a * 1000 + 127) / 255, k = (f + 5) / 10; sprintf(b, abs(f - k * 10) <= 2 ? "rgba(%d, %d, %d, 0.%02d" : "rgba(%d, %d, %d, 0.%03d", v >> 16 & 255, v >> 8 & 255, v & 255, abs(f - k * 10) <= 2 ? k : f); while (b[strlen(b) - 1] == '0') b[strlen(b) - 1] = 0; strcat(b, ")"); } return b; }
static void px(char *b, float v) { int k = (int)(v * 100 + (v < 0 ? -.5f : .5f)); int a = k < 0 ? -k : k; if (a % 100 == 0) sprintf(b, "%s%dpx", k < 0 ? "-" : "", a / 100); else sprintf(b, "%s%d.%02dpx", k < 0 ? "-" : "", a / 100, a % 100); }
static JSValue computed(JSContext *c, Js *j, Node *n, const char *q) {
    static const char *dsp[] = { "none", "inline", "block", "inline-block", "flex", "inline-flex", "grid", "inline-grid", "table", "inline-table", "table-row-group", "table-row", "table-cell", "table-caption", "table-column", "list-item", "contents", "flow-root" }, *ps[] = { "static", "relative", "absolute", "fixed", "sticky" }, *ta[] = { "left", "right", "center", "justify" }, *side[] = { "top", "right", "bottom", "left" }, *wsn[] = { "normal", "nowrap", "pre", "pre-wrap", "pre-line" };
    Style *s; char b[80] = ""; float x, y, w, h; int i; fresh(j); s = n->st; if (!s) return JS_NewString(c, !strcmp(q, "display") ? "none" : "");
    if (q[0] == '-' && q[1] == '-') { char *t = malloc(strlen(q) + 10), *v; void *keep = j->p->mem; JSValue r; j->p->mem = j->p->lmem; sprintf(t, "var(%s)", q); v = css_vars(j->p, t, s); r = JS_NewString(c, v ? v : ""); j->p->lmem = j->p->mem; j->p->mem = keep; free(t); return r; }
#define IS(x) !strcmp(q, x)
    if (IS("display")) { const char *d = dsp[s->display]; Style *q = n->parent ? n->parent->st : 0; if (s->pos == 2 || s->pos == 3 || s->flt || (q && (strstr(dsp[q->display], "flex") || strstr(dsp[q->display], "grid")))) d = !strcmp(d, "inline") || !strcmp(d, "inline-block") ? "block" : !strncmp(d, "inline-", 7) ? d + 7 : d; return JS_NewString(c, d); } if (IS("position")) return JS_NewString(c, ps[s->pos]); if (IS("visibility")) return JS_NewString(c, s->hidden ? "hidden" : "visible"); if (IS("text-align")) return JS_NewString(c, ta[s->align]); if (IS("float")) return JS_NewString(c, s->flt == 1 ? "left" : s->flt == 2 ? "right" : "none"); if (IS("white-space")) return JS_NewString(c, wsn[s->ws]);
    if (IS("color")) return JS_NewString(c, css_colour(s->color, b)); if (IS("background-color")) return JS_NewString(c, css_colour(s->bg, b)); if (IS("opacity")) { sprintf(b, "%d.%02d", (int)s->opacity, (int)(s->opacity * 100) % 100); return JS_NewString(c, s->opacity >= 1 ? "1" : s->opacity <= 0 ? "0" : b); } if (IS("z-index")) { if (s->zauto) return JS_NewString(c, "auto"); sprintf(b, "%d", s->z); return JS_NewString(c, b); }
    if (IS("font-weight")) { sprintf(b, "%d", s->weight); return JS_NewString(c, b); } if (IS("font-style")) return JS_NewString(c, s->italic ? "italic" : "normal"); if (IS("font-size")) { px(b, s->fsize); return JS_NewString(c, b); } if (IS("font-family")) return JS_NewString(c, s->family == F_MONO ? "monospace" : s->family == F_SERIF ? "serif" : "sans-serif"); if (IS("line-height")) { if (s->lheight < 0) px(b, -s->lheight * s->fsize); else px(b, s->lheight); return JS_NewString(c, b); }
    if (IS("overflow") || IS("overflow-x") || IS("overflow-y")) return JS_NewString(c, s->clip ? "hidden" : "visible"); if (IS("box-sizing")) return JS_NewString(c, s->border_box ? "border-box" : "content-box"); if (IS("direction")) return JS_NewString(c, s->rtl ? "rtl" : "ltr"); if (IS("transform")) return JS_NewString(c, "none");
    if (n->box) { Box *k = n->box; if (IS("width") || IS("height")) { if (!node_rect(n, &x, &y, &w, &h)) return JS_NewString(c, "auto"); if (!s->border_box) w -= k->b[1] + k->b[3] + k->p[1] + k->p[3], h -= k->b[0] + k->b[2] + k->p[0] + k->p[2]; px(b, q[0] == 'w' ? w : h); return JS_NewString(c, b); }
        for (i = 0; i < 4; i++) { char t[40]; sprintf(t, "margin-%s", side[i]); if (IS(t)) { px(b, k->m[i]); return JS_NewString(c, b); } sprintf(t, "padding-%s", side[i]); if (IS(t)) { px(b, k->p[i]); return JS_NewString(c, b); } sprintf(t, "border-%s-width", side[i]); if (IS(t)) { px(b, k->b[i]); return JS_NewString(c, b); } } }
    return JS_NewString(c, "");
}
static JSValue arr_ab(JSContext *c, const char *d, int n) { return JS_NewArrayBufferCopy(c, (const uint8_t *)d, n); }
static Node *copy(Page *p, Node *n, int deep) { Node *k = node_new(p, n->type, n->tag), *c; int i; if (n->text) k->text = pstr(p, n->text, n->len); k->len = n->len; k->open = n->open; if (n->open == 1) k->checked = 1; if (n->nattr) { k->attr = pa(p, n->nattr * sizeof(Attr)); for (i = 0; i < n->nattr; i++) k->attr[i].name = n->attr[i].name, k->attr[i].val = *n->attr[i].val ? pstr(p, n->attr[i].val, -1) : ""; k->nattr = n->nattr; } k->cls = n->cls; k->ncls = n->ncls; k->id = n->id; if (n->tag != T_svg) k->checked = n->checked; if (n->tag == T_script || n->tag == T_details) k->closed = n->closed; if (n->value) k->value = strdup(n->value), has_value(g, k); if (n->tpl && deep) k->tpl = copy(p, n->tpl, 1); if (deep) for (c = n->first; c; c = c->next) node_add(k, copy(p, c, 1), 0); return k; }
static int is_field(Node *n) { return n->type == N_ELEM && (n->tag == T_input || n->tag == T_textarea || n->tag == T_select); }
static JSValue nfn_(JSContext *c, JSValueConst self, int argc, JSValueConst *v, int what) {
    Js *j = g; Page *p = j->p; Node *n = argc > 0 ? nd(v[0]) : 0, *m, *k; const char *s, *t; JSValue r; int i; float x, y, w, h;
    switch (what) {
    case F_doc: return wrap(c, p->doc); case F_type: return JS_NewInt32(c, n ? n->type : 0); case F_tag: return n ? JS_NewString(c, atom_name(n->tag)) : JS_NULL;
    case F_par: return wrap(c, n ? n->parent : 0); case F_first: if (n) open_svg(n), raw_kid(n); return wrap(c, n ? n->first : 0); case F_last: if (n) open_svg(n), raw_kid(n); return wrap(c, n ? n->last : 0); case F_prev: return wrap(c, n ? n->prev : 0); case F_next: return wrap(c, n ? n->next : 0);
    case F_mk: { int32_t ty = 0, sv = 0; JS_ToInt32(c, &ty, v[0]); if (argc > 2) JS_ToInt32(c, &sv, v[2]); if (p->elements > 400000) return JS_ThrowRangeError(c, "too many elements"); s = argc > 1 ? JS_ToCString(c, v[1]) : 0; if (ty == N_ELEM) { m = node_new(p, N_ELEM, atom(s ? s : "div", -1)); m->open = sv; if (m->tag == T_details) m->closed = 1; } else { m = node_new(p, ty, 0); if (s) { m->text = pstr(p, s, -1); m->len = (int)strlen(s); } } JS_FreeCString(c, s); return wrap(c, m); }
    case F_ins: {                                                     /* parent, child, before */
        m = nd(v[1]); k = argc > 2 ? nd(v[2]) : 0; if (!n || !m) return JS_ThrowTypeError(c, "not a node"); for (k = n; k; k = k->parent) if (k == m) return JS_ThrowTypeError(c, "HierarchyRequestError: a node cannot be put into itself"); k = argc > 2 ? nd(v[2]) : 0; if (k && k->parent != n) return JS_ThrowTypeError(c, "NotFoundError: the node before which to insert is not a child"); if (k == m) k = m->next; open_svg(n); if (!n->first) raw_kid(n);
        if (m->parent) { if (connected(m)) { p->dirty |= 2; if (sheety(m)) sheet_gone(p, m); } svg_touch(m->parent); { Node *q = m->parent; node_remove(m); raw_sync(p, q); } } node_add(n, m, k); svg_touch(n); if (n->open && m->type == N_ELEM && !m->open) for (k = m; k; k = next_node(k, m)) k->open = 2;
        raw_sync(p, n);
        if (connected(n)) { p->dirty |= 2; if (sheety(m) || n->tag == T_style) p->dirty |= 12; else if (picty(m)) p->dirty |= 8; for (k = m; k; k = next_node(k, m)) if (k->type == N_ELEM) { if (k->tag == T_html && !p->html) p->html = k; if (k->tag == T_body && !p->body) p->body = k; } if (j->started || j->ns) inserted(j, m); if (JS_HasException(c)) return JS_EXCEPTION; } return JS_UNDEFINED; }
    case F_rm: if (n && n->parent) { Node *q = n->parent; if (connected(n)) { p->dirty |= 2; if (sheety(n)) sheet_gone(p, n); for (k = n; k; k = next_node(k, n)) { if (k == p->focus) p->focus = 0, k->focus = 0; if (k == p->body) p->body = 0; if (k == p->head) p->head = 0; if (k == p->html) p->html = 0; } } svg_touch(q); node_remove(n); for (k = n; k; k = next_node(k, n)) if (k->value) has_value(j, k); unshow(n); raw_sync(p, q); } return JS_UNDEFINED;
    case F_data: if (!n) return JS_NULL; if (argc > 1) { size_t l; s = JS_ToCStringLen(c, &l, v[1]); if (!s) return JS_EXCEPTION; if (n->len != (int)l || memcmp(n->text ? n->text : "", s, l)) { if (n->text && (int)l <= n->len) { memcpy(n->text, s, l); n->text[l] = 0; } else n->text = pstr(p, s, (int)l); n->len = (int)l; svg_touch(n); if (n->type == N_TEXT && connected(n)) { p->dirty |= n->parent->st ? 1 : 2; } if (n->type == N_TEXT && n->parent) raw_sync(p, n->parent); } JS_FreeCString(c, s); return JS_UNDEFINED; } return str_(c, n->text ? n->text : "", n->len);
    case F_text: if (!n) return JS_NULL; if (n->type == N_ELEM && n->text && !n->first && !n->open) return n->tag == T_svg ? JS_NewString(c, "") : str_(c, n->text, n->len); { int l = 0; char *o; for (k = n->first; k; k = next_node(k, n)) if (k->type == N_TEXT) l += k->len; o = malloc(l + 1); l = 0; for (k = n->first; k; k = next_node(k, n)) if (k->type == N_TEXT) memcpy(o + l, k->text, k->len), l += k->len; r = str_(c, o, l); free(o); return r; }
    case F_raw: if (!n || !(s = JS_ToCString(c, v[1]))) return JS_EXCEPTION; while (n->first) { k = n->first; node_remove(k); unshow(k); } n->text = pstr(p, s, -1); n->len = (int)strlen(s); n->open = 0; if (n->tag == T_title && connected(n)) snprintf(p->title, sizeof p->title, "%s", s); if (n->tag == T_style) { sheet_gone(p, n); if (connected(n)) p->dirty |= 12; } else if (n->tag == T_script && connected(n)) inserted(j, n); JS_FreeCString(c, s); return JS_HasException(c) ? JS_EXCEPTION : JS_UNDEFINED;
    case F_ga: if (!n || n->type != N_ELEM || !(s = JS_ToCString(c, v[1]))) return JS_NULL; i = atom_find(s, -1); JS_FreeCString(c, s); t = i ? attr(n, i) : 0; return t ? JS_NewString(c, t) : JS_NULL;
    case F_sa: { char *o; int nm; if (!n || n->type != N_ELEM || !(s = JS_ToCString(c, v[1]))) return JS_UNDEFINED; nm = atom(s, -1); JS_FreeCString(c, s); t = JS_IsNull(v[2]) ? 0 : JS_ToCString(c, v[2]); o = attr(n, nm); if ((!t && !o) || (t && o && !strcmp(t, o))) { if (t && nm == A_src && n->tag == T_img) goto pic; JS_FreeCString(c, t); return JS_UNDEFINED; }
        if (t && o && strlen(t) <= strlen(o) && nm != A_class && nm != A_id) strcpy(o, t); else attr_set(p, n, nm, t); svg_touch(n); if (n->tag == T_svg) n->img = 0; if (nm == A_checked && n->tag == T_input) n->checked = t != 0; if (nm == A_open && n->tag == T_details) n->closed = !t; if (nm == A_selected && n->tag == T_option) n->closed = 0;
pic:    if ((nm == A_src || nm == A_srcset) && (n->tag == T_img || n->tag == T_input)) { n->img = 0; if (nm == A_src && t && *t && n->tag == T_img) { if (!connected(n)) { for (i = 0; i < j->npics && j->pics[i] != n; i++); if (i == j->npics) { if (j->npics == j->cappics) j->pics = realloc(j->pics, (j->cappics = j->cappics * 2 + 32) * sizeof *j->pics); j->pics[j->npics++] = n; } } n->img = page_image(p, t); if (n->img && n->img->state == 3) n->img->state = 0; } p->dirty |= 10; }
        if ((n->tag == T_link || n->tag == T_style) && connected(n) && (nm == A_href || nm == A_rel || nm == A_media || nm == A_disabled)) sheet_gone(p, n), p->dirty |= 12; if (n->tag == T_script && nm == A_src && t && connected(n)) inserted(j, n); JS_FreeCString(c, t); if (connected(n)) p->dirty |= 2; return JS_UNDEFINED; }
    case F_an: r = JS_NewArray(c); if (n) for (i = 0; i < n->nattr; i++) JS_SetPropertyUint32(c, r, i, JS_NewString(c, atom_name(n->attr[i].name))); return r;
    case F_q: { Node **l = 0; int cnt = 0, all = JS_ToBool(c, v[2]); if (!n || !(s = JS_ToCString(c, v[1]))) return JS_NULL; if (all && svg_word(s)) open_all(j); k = css_find(p, n, s, all, &l, &cnt); if (!all && !k && open_all(j)) k = css_find(p, n, s, 0, &l, &cnt); JS_FreeCString(c, s); if (!all) return wrap(c, k); r = JS_NewArray(c); for (i = 0; i < cnt; i++) JS_SetPropertyUint32(c, r, i, wrap(c, l[i])); free(l); return r; }
    case F_m: if (!n || n->type != N_ELEM || !(s = JS_ToCString(c, v[1]))) return JS_FALSE; i = css_matches(p, n, s); JS_FreeCString(c, s); return JS_NewBool(c, i);
    case F_html: { size_t l; if (!n || !(s = JS_ToCStringLen(c, &l, v[1]))) return JS_EXCEPTION; if (n->tag == T_svg) { n->open = 1; n->text = 0; } html_parse(p, n, s, (int)l); JS_FreeCString(c, s); templates(p, n); for (k = n; k; k = next_node(k, n)) if (k->type == N_ELEM && k->tag == T_script) k->closed = 1; svg_touch(n); if (connected(n)) { p->dirty |= 2; if (sheety(n)) p->dirty |= 12; if (picty(n)) p->dirty |= 8; } return JS_UNDEFINED; }
    case F_ser: { char *o; if (!n) return JS_NULL; for (k = n; k; k = next_node(k, n)) open_svg(k); o = node_html(p, n, JS_ToBool(c, v[1])); r = JS_NewString(c, o); free(o); return r; }
    case F_val: if (!n) return JS_NULL; if (argc > 1) { if (!(s = JS_ToCString(c, v[1]))) return JS_EXCEPTION; if (!n->value || strcmp(n->value, s)) { if (!n->value) has_value(j, n); free(n->value); n->value = strdup(s); n->caret = (int)strlen(s); if (connected(n)) p->dirty |= 1; } JS_FreeCString(c, s); return JS_UNDEFINED; } t = n->value ? n->value : n->tag == T_textarea ? (n->text ? n->text : "") : attr(n, A_value); return JS_NewString(c, t ? t : "");
    case F_chk: if (!n) return JS_FALSE; if (argc > 1) { i = JS_ToBool(c, v[1]); if (n->checked != i) { n->checked = i; if (connected(n)) p->dirty |= 2; } return JS_UNDEFINED; } return JS_NewBool(c, n->checked);
    case F_opt: if (!n) return JS_FALSE; if (argc > 1) { n->checked = JS_ToBool(c, v[1]); n->closed = 1; if (connected(n)) p->dirty |= 1; return JS_UNDEFINED; } return JS_NewBool(c, n->checked || (attr(n, A_selected) && !n->closed));
    case F_active: return wrap(c, p->focus ? p->focus : p->body); case F_focus: if (jshost.focus) jshost.focus(p, n); return JS_UNDEFINED;
    case F_rect: if (!n) return JS_NULL; fresh(j); if (n->type != N_ELEM || !connected(n) || !node_rect(n, &x, &y, &w, &h)) return JS_NULL; r = JS_NewArray(c); JS_SetPropertyUint32(c, r, 0, JS_NewFloat64(c, x)); JS_SetPropertyUint32(c, r, 1, JS_NewFloat64(c, y)); JS_SetPropertyUint32(c, r, 2, JS_NewFloat64(c, w)); JS_SetPropertyUint32(c, r, 3, JS_NewFloat64(c, h)); if (n->box) { JS_SetPropertyUint32(c, r, 4, JS_NewFloat64(c, n->box->b[3])); JS_SetPropertyUint32(c, r, 5, JS_NewFloat64(c, n->box->b[0])); JS_SetPropertyUint32(c, r, 6, JS_NewFloat64(c, n->box->b[1])); JS_SetPropertyUint32(c, r, 7, JS_NewFloat64(c, n->box->b[2])); JS_SetPropertyUint32(c, r, 8, JS_NewFloat64(c, fmaxf(0, n->box->ox1))); JS_SetPropertyUint32(c, r, 9, JS_NewFloat64(c, fmaxf(0, n->box->oy1))); } return r;
    case F_cs: if (!n || !(s = JS_ToCString(c, v[1]))) return JS_NULL; r = computed(c, j, n, s); JS_FreeCString(c, s); return r;
    case F_view: { float o[2] = { 0, 0 }; if (argc && JS_ToBool(c, v[0])) fresh(j); if (jshost.view) jshost.view(p, o); r = JS_NewArray(c); JS_SetPropertyUint32(c, r, 0, JS_NewFloat64(c, o[0])); JS_SetPropertyUint32(c, r, 1, JS_NewFloat64(c, o[1])); JS_SetPropertyUint32(c, r, 2, JS_NewFloat64(c, p->vw)); JS_SetPropertyUint32(c, r, 3, JS_NewFloat64(c, p->vh)); JS_SetPropertyUint32(c, r, 4, JS_NewFloat64(c, p->width)); JS_SetPropertyUint32(c, r, 5, JS_NewFloat64(c, p->height)); JS_SetPropertyUint32(c, r, 6, JS_NewFloat64(c, p->zoom)); JS_SetPropertyUint32(c, r, 7, JS_NewInt32(c, p->dark)); JS_SetPropertyUint32(c, r, 8, JS_NewInt32(c, p->relaid)); return r; }
    case F_scroll: { double a = 0, b = 0; JS_ToFloat64(c, &a, v[0]); JS_ToFloat64(c, &b, v[1]); fresh(j); if (jshost.scroll) jshost.scroll(p, (float)a, (float)b); return JS_UNDEFINED; }
    case F_url: case F_join: { char b[8192]; const char *base; if (!(s = JS_ToCString(c, v[0]))) return JS_EXCEPTION; base = argc > 1 && JS_IsString(v[1]) ? JS_ToCString(c, v[1]) : 0; if (strlen(s) > 8000 || !strncmp(s, "data:", 5)) r = JS_NewString(c, s); else { char *z = strchr(s, '#'), *d; url_join(base ? base : p->base ? p->base : p->url, s, b, sizeof b); if ((d = strchr(b, '#'))) *d = 0; if (z && strlen(b) + strlen(z) < sizeof b) strcat(b, z); r = JS_NewString(c, b); } JS_FreeCString(c, s); JS_FreeCString(c, base); return r; }
    case F_loc: if (argc) { if (!(s = JS_ToCString(c, v[0]))) return JS_EXCEPTION; p->url = pstr(p, s, -1); JS_FreeCString(c, s); } return JS_NewString(c, p->url);
    case F_nav: { int32_t how = 0; if (!(s = JS_ToCString(c, v[0]))) return JS_EXCEPTION; JS_ToInt32(c, &how, v[1]); if (jshost.navigate) jshost.navigate(p, s, how); JS_FreeCString(c, s); return JS_UNDEFINED; }
    case F_http: { int32_t id = 0, fl = 0; const char *me, *u, *hd; const char *bd = 0; size_t bn = 0; uint8_t *ab = 0; JS_ToInt32(c, &id, v[0]); JS_ToInt32(c, &fl, v[5]); me = JS_ToCString(c, v[1]); u = JS_ToCString(c, v[2]); hd = JS_ToCString(c, v[3]); if (JS_IsString(v[4])) bd = JS_ToCStringLen(c, &bn, v[4]); else if (JS_IsObject(v[4])) ab = JS_GetArrayBuffer(c, &bn, v[4]); if (me && u && hd && jshost.http) jshost.http(p, id, me, u, hd, bd ? bd : (char *)ab, (int)bn, fl); JS_FreeCString(c, me); JS_FreeCString(c, u); JS_FreeCString(c, hd); JS_FreeCString(c, bd); return JS_UNDEFINED; }
    case F_hint: if ((s = JS_ToCString(c, v[0]))) { if (jshost.hint) jshost.hint(p, s); JS_FreeCString(c, s); } return JS_UNDEFINED;
    case F_ms: return JS_NewFloat64(c, jshost.ms()); case F_wall: return JS_NewFloat64(c, jshost.wall()); case F_zone: return JS_NewInt32(c, jshost.zone ? jshost.zone((long long)jshost.wall()) : 0);
    case F_rnd: { size_t l; uint8_t *b = JS_GetArrayBuffer(c, &l, v[0]); int32_t a = 0, q = 0; if (!b) return JS_EXCEPTION; JS_ToInt32(c, &a, v[1]); JS_ToInt32(c, &q, v[2]); if (a >= 0 && q >= 0 && (size_t)a + q <= l) jshost.rnd(b + a, q); return JS_UNDEFINED; }
    case F_log: { int32_t l = 0; JS_ToInt32(c, &l, v[0]); if ((s = JS_ToCString(c, v[1]))) { if (l > 1 && !j->err[0]) snprintf(j->err, sizeof j->err, "%s", s); if (jshost.log) jshost.log(l, s); JS_FreeCString(c, s); } return JS_UNDEFINED; }
    case F_store: case F_cookie: { char *o; char *(*f)(Page *, const char *) = what == F_store ? jshost.store : jshost.cookie; if (!f) return JS_NewString(c, ""); if (argc) { if ((s = JS_ToCString(c, v[0]))) { free(f(p, s)); JS_FreeCString(c, s); } return JS_UNDEFINED; } o = f(p, 0); r = JS_NewString(c, o ? o : ""); free(o); return r; }
    case F_media: if (!(s = JS_ToCString(c, v[0]))) return JS_FALSE; { void *keep = p->mem; p->mem = p->lmem; i = css_media(p, s, -1); p->lmem = p->mem; p->mem = keep; } JS_FreeCString(c, s); return JS_NewBool(c, i);
    case F_title: if (argc) { if ((s = JS_ToCString(c, v[0]))) { snprintf(p->title, sizeof p->title, "%s", s); JS_FreeCString(c, s); } return JS_UNDEFINED; } return JS_NewString(c, p->title);
    case F_enc: { size_t l; if (!(s = JS_ToCStringLen(c, &l, v[0]))) return JS_EXCEPTION; r = arr_ab(c, s, (int)l); JS_FreeCString(c, s); return r; }
    case F_dec: { size_t l; uint8_t *b = JS_GetArrayBuffer(c, &l, v[0]); int32_t a = 0, q = 0; if (!b) return JS_EXCEPTION; JS_ToInt32(c, &a, v[1]); JS_ToInt32(c, &q, v[2]); if (a < 0 || q < 0 || (size_t)a + q > l) return JS_NewString(c, ""); return str_(c, (char *)b + a, q); }
    case F_img: r = JS_NewArray(c); { Image *q = n ? n->img : 0; JS_SetPropertyUint32(c, r, 0, JS_NewInt32(c, q ? q->state : 0)); JS_SetPropertyUint32(c, r, 1, JS_NewInt32(c, q && q->state == 2 ? q->w : 0)); JS_SetPropertyUint32(c, r, 2, JS_NewInt32(c, q && q->state == 2 ? q->h : 0)); } return r;
    case F_at: { double a = 0, b = 0; float o[2] = { 0, 0 }; JS_ToFloat64(c, &a, v[0]); JS_ToFloat64(c, &b, v[1]); fresh(j); if (jshost.view) jshost.view(p, o); k = 0; if (p->root) box_at(p, (float)a + o[0], (float)b + o[1], &k); while (k && k->type != N_ELEM) k = k->parent; return wrap(c, k); }
    case F_wants: if ((s = JS_ToCString(c, v[0]))) { for (i = 0; i < j->wants_n && strcmp(j->wants[i], s); i++); if (i == j->wants_n && i < 64) j->wants[j->wants_n++] = strdup(s); JS_FreeCString(c, s); } return JS_UNDEFINED;
    case F_submit: if (n && jshost.submit) jshost.submit(p, n, argc > 1 ? nd(v[1]) : 0); return JS_UNDEFINED; case F_press: if (n && jshost.press) jshost.press(p, n); return JS_UNDEFINED;
    case F_cur: return wrap(c, j->cur); case F_svg: return JS_NewBool(c, n && n->type == N_ELEM && (n->open || n->tag == T_svg)); case F_rs: return JS_NewInt32(c, j->loaded ? 2 : j->ready ? 1 : 0);
    case F_compile: { size_t l; const char *f; if (!(s = JS_ToCStringLen(c, &l, v[0]))) return JS_EXCEPTION; f = JS_ToCString(c, v[1]); r = JS_Eval(c, s, l, f ? f : "script", JS_EVAL_TYPE_GLOBAL); JS_FreeCString(c, s); JS_FreeCString(c, f); return r; }
    case F_clone: if (!n) return JS_NULL; if (n->tag == T_svg && !n->open && JS_ToBool(c, v[1])) open_svg(n); return wrap(c, copy(p, n, JS_ToBool(c, v[1])));
    case F_dirty: { int32_t d = 2; if (argc) JS_ToInt32(c, &d, v[0]); p->dirty |= d; return JS_UNDEFINED; }
    case F_supp: { if (!(s = JS_ToCString(c, v[0]))) return JS_FALSE; i = css_knows(s); JS_FreeCString(c, s); return JS_NewBool(c, i); }
    case F_sheets: r = JS_NewArray(c); for (i = 0; i < p->nsheet; i++) if (p->sheet[i].node) JS_SetPropertyUint32(c, r, i, wrap(c, p->sheet[i].node)); return r;
    case F_tpl: if (!n || n->type != N_ELEM) return JS_NULL; templates(p, n); if (!n->tpl) n->tpl = node_new(p, N_FRAG, 0); return wrap(c, n->tpl);
    case F_sel: if (!(s = JS_ToCString(c, v[0]))) return JS_FALSE; i = css_selector(p, s); JS_FreeCString(c, s); return JS_NewBool(c, i);
    case F_proto: JS_FreeValue(c, j->hook[0]); j->hook[0] = JS_DupValue(c, v[0]); return JS_UNDEFINED;
    case F_has: m = argc > 1 ? nd(v[1]) : 0; for (k = m; k; k = k->parent) if (k == n) return JS_TRUE; return JS_FALSE;
    case F_eq: m = argc > 1 ? nd(v[1]) : 0; { char *a, *b; if (!n || !m) return JS_NewBool(c, n == m); a = node_html(p, n, 0); b = node_html(p, m, 0); i = !strcmp(a, b); free(a); free(b); return JS_NewBool(c, i); }
    }
    (void)self; return JS_UNDEFINED;
}
static JSValue nfn(JSContext *c, JSValueConst self, int argc, JSValueConst *v, int what) { JSValue r = nfn_(c, self, argc, v, what); if (JS_IsException(r) && !JS_HasException(c)) return JS_ThrowTypeError(c, "not a node"); return r; }
static const struct { const char *s; int id, n; } fns[] = {
#define F(x, n) { #x, F_##x, n },
    F(doc,0) F(type,1) F(tag,1) F(par,1) F(first,1) F(last,1) F(prev,1) F(next,1) F(mk,3) F(ins,3) F(rm,1) F(data,1) F(text,1) F(raw,2) F(ga,2) F(sa,3) F(an,1) F(q,3) F(m,2) F(html,2) F(ser,2) F(val,1) F(chk,1) F(opt,1) F(active,0) F(focus,1) F(rect,1) F(cs,2) F(view,0) F(scroll,2) F(url,1) F(join,2) F(loc,0) F(nav,2) F(http,6) F(ms,0) F(wall,0) F(zone,0) F(rnd,3) F(log,2) F(store,0) F(cookie,0) F(media,1) F(title,0) F(enc,1) F(dec,3) F(img,1) F(at,2) F(wants,1) F(submit,2) F(press,1) F(cur,0) F(svg,1) F(hint,1) F(rs,0) F(compile,2) F(supp,1) F(clone,2) F(dirty,0) F(sheets,0) F(eq,2) F(has,2) F(proto,1) F(sel,1) F(tpl,1)
#undef F
};

/* ---- running things ---- */
enum { H_PROTO, H_FIRE, H_TICK, H_HTTP, H_NEXT, H_RESOLVE, H_ERR, H_STATE, H_FRAME, H_SHOW };      /* what dom.js gives back, in this order */
static int on_interrupt(JSRuntime *rt, void *o) {                    /* called all the time while a script runs */
    Js *j = o; double t = jshost.ms(); if (j->halted) return 1; if (t - j->slice < 8) return 0; if (jshost.yield) jshost.yield(); if (jshost.stop && jshost.stop(j->p)) { j->halted = 1; return 1; } { double q = jshost.ms(); j->begun += q - t; j->slice = q; if (q - j->begun > 30000) { snprintf(j->err, sizeof j->err, "a script ran for 30 seconds without an end and was stopped"); if (jshost.log) jshost.log(2, j->err); j->begun = q; return 1; } } return 0;
}
static void enter(Js *j) { g = j; if (!j->in++) { j->begun = j->slice = jshost.ms(); JS_UpdateStackTop(j->rt); } }
static void report(Js *j) {                                          /* an exception that nobody caught */
    JSValue e = JS_GetException(j->cx), a[1], r; a[0] = e; r = JS_Call(j->cx, j->hook[H_ERR], JS_UNDEFINED, 1, a); if (JS_IsException(r)) JS_FreeValue(j->cx, JS_GetException(j->cx)); JS_FreeValue(j->cx, r); JS_FreeValue(j->cx, e);
}
static void jobs(Js *j) { JSContext *c; int k, n = 0; while (!j->halted && (k = JS_ExecutePendingJob(j->rt, &c)) != 0) { if (k < 0) report(j); if (++n > 200000) break; } }
static void leave(Js *j) { if (j->in == 1) jobs(j); j->in--; }
static JSValue call(Js *j, int h, int n, JSValue *a) { JSValue r = JS_Call(j->cx, j->hook[h], JS_UNDEFINED, n, a); int i; for (i = 0; i < n; i++) JS_FreeValue(j->cx, a[i]); if (JS_IsException(r)) { report(j); return JS_UNDEFINED; } return r; }
static void fire(Js *j, Node *n, const char *type) { JSValue a[3], r; a[0] = JS_NewString(j->cx, type); a[1] = wrap(j->cx, n); a[2] = JS_NULL; r = call(j, H_FIRE, 3, a); JS_FreeValue(j->cx, r); }
/* modules: imports are fetched while the script waits */
static char *norm(JSContext *c, const char *base, const char *name, void *o) { Js *j = o; JSValue a[2], r; const char *s; char *q; a[0] = JS_NewString(c, base); a[1] = JS_NewString(c, name); r = JS_Call(c, j->hook[H_RESOLVE], JS_UNDEFINED, 2, a); JS_FreeValue(c, a[0]); JS_FreeValue(c, a[1]); if (JS_IsException(r)) return 0; s = JS_ToCString(c, r); q = js_strdup(c, s ? s : name); JS_FreeCString(c, s); JS_FreeValue(c, r); return q; }
static void hints(Js *j, const char *t, int n, const char *base) {      /* the files that this one will ask for can already start */
    const char *e = t + n, *s = t; int k = 0; if (!jshost.hint) return; while (k < 60 && (s = strstr(s, "import")) && s < e) { const char *q = s + 6, *z; int d = 0; s = q; while (q < e && d++ < 3000 && *q != '"' && *q != '\'' && *q != ';' && *q != '(' && *q != '`') q++; if (q >= e || (*q != '"' && *q != '\'')) continue; for (z = q + 1; z < e && *z != *q && z - q < 500; z++); if (z >= e || *z != *q) continue; { char nm[512]; char *u; snprintf(nm, sizeof nm, "%.*s", (int)(z - q - 1), q + 1); u = norm(j->cx, base, nm, j); if (u) { jshost.hint(j->p, u); js_free(j->cx, u); k++; } else JS_FreeValue(j->cx, JS_GetException(j->cx)); } }
}
static void set_meta(Js *j, JSModuleDef *m, const char *url) { JSValue o = JS_GetImportMeta(j->cx, m); if (!JS_IsException(o)) { JS_DefinePropertyValueStr(j->cx, o, "url", JS_NewString(j->cx, url), JS_PROP_C_W_E); JS_FreeValue(j->cx, o); } }
static JSModuleDef *mod_load(JSContext *c, const char *name, void *o, JSValueConst at) {
    Js *j = o; int n = 0; char *t; JSValue f; JSModuleDef *m; if (!jshost.load || !(t = jshost.load(j->p, name, &n))) { JS_ThrowReferenceError(c, "could not load module '%s'", name); return 0; } j->slice = jshost.ms();
    { int l = (int)strlen(name); const char *q = strchr(name, '?'); if (q) l = (int)(q - name); if (l > 5 && !strncmp(name + l - 5, ".json", 5)) { char *k = malloc(n + 30); n = sprintf(k, "export default %.*s;", n, t); free(t); t = k; } }
    hints(j, t, n, name); f = JS_Eval(c, t, n, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); free(t); if (JS_IsException(f)) return 0; m = JS_VALUE_GET_PTR(f); set_meta(j, m, name); JS_FreeValue(c, f); return m;
}
static void run_script(Js *j, int i) {
    Script s = j->s[i]; Node *was = j->cur; JSValue r; const char *nm = s.url ? s.url : j->p->url; j->s[i].state = 3; j->s[i].text = 0;
    if (s.state == 2) { char b[300]; snprintf(b, sizeof b, "could not load the script %.200s", s.url ? s.url : ""); if (jshost.log) jshost.log(1, b); fire(j, s.n, "error"); return; }
    if (s.kind) { hints(j, s.text, s.len, nm); r = JS_Eval(j->cx, s.text, s.len, nm, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY); if (!JS_IsException(r)) { set_meta(j, JS_VALUE_GET_PTR(r), nm); r = JS_EvalFunction(j->cx, r); } }
    else { j->cur = s.n; r = JS_Eval(j->cx, s.text, s.len, nm, JS_EVAL_TYPE_GLOBAL); }
    j->cur = was; free(s.text); if (JS_IsException(r)) report(j); else if (s.kind && JS_IsPromise(r)) { JSValue a[1]; a[0] = JS_DupValue(j->cx, r); JS_FreeValue(j->cx, call(j, H_SHOW, 1, a)); } JS_FreeValue(j->cx, r); if (s.url) fire(j, s.n, "load");
}
Script *js_next(Page *p) { Js *j = p->J; int i; if (!j) return 0; for (i = 0; i < j->ns; i++) if (!j->s[i].state && !j->s[i].asked) { j->s[i].asked = 1; return &j->s[i]; } return 0; }
void js_script(Page *p, const char *w, const char *text, int n) { Js *j = p->J; int i; if (!j) return; for (i = 0; i < j->ns; i++) if (j->s[i].url == w && !j->s[i].state) { if (text) { j->s[i].text = malloc(n + 1); memcpy(j->s[i].text, text, n); j->s[i].text[n] = 0; j->s[i].len = n; j->s[i].state = 1; } else j->s[i].state = 2; return; } }
int js_step(Page *p, int loaded) {
    Js *j = p->J; int i, wait = 0, did = 0; if (!j || j->halted) return 0; j->started = 1; enter(j);
    for (i = 0; i < j->ns && !did; i++) { Script *s = &j->s[i]; if (s->state == 3) continue; if (s->mode == 2) { if (s->state) run_script(j, i), did = 1; continue; } if (s->mode == 0) { if (wait) continue; if (s->state) run_script(j, i), did = 1; else wait = 1; } }
    if (!did && !wait) { for (i = 0; i < j->ns; i++) if (j->s[i].mode == 0 && j->s[i].state != 3) break; if (i == j->ns) { for (i = 0; i < j->ns && !did && !wait; i++) if (j->s[i].mode == 1 && j->s[i].state != 3) { if (j->s[i].state) run_script(j, i), did = 1; else wait = 1; } } else wait = 1; }
    if (!did && !wait && !j->ready) { JSValue a[1]; j->ready = 1; a[0] = JS_NewInt32(j->cx, 1); JS_FreeValue(j->cx, call(j, H_STATE, 1, a)); did = 1; }
    if (!did && j->ready && !j->loaded && loaded) { for (i = 0; i < j->ns && j->s[i].state == 3; i++); if (i == j->ns) { JSValue a[1]; j->loaded = 1; a[0] = JS_NewInt32(j->cx, 2); JS_FreeValue(j->cx, call(j, H_STATE, 1, a)); did = 1; } }
    if (!did) { JSValue r = call(j, H_TICK, 0, 0); did = JS_ToBool(j->cx, r); JS_FreeValue(j->cx, r); }
    leave(j); return did;
}
double js_wait(Page *p) { Js *j = p->J; JSValue r; double w = 1e9; if (!j || j->halted) return 1e9; enter(j); r = call(j, H_NEXT, 0, 0); JS_ToFloat64(j->cx, &w, r); JS_FreeValue(j->cx, r); j->in--; return w; }
void js_http(Page *p, int id, int status, const char *head, const char *body, int n, const char *url) { Js *j = p->J; JSValue a[5]; if (!j || j->halted) return; enter(j); a[0] = JS_NewInt32(j->cx, id); a[1] = JS_NewInt32(j->cx, status); a[2] = JS_NewString(j->cx, head ? head : ""); a[3] = arr_ab(j->cx, body ? body : "", n); a[4] = JS_NewString(j->cx, url ? url : ""); JS_FreeValue(j->cx, call(j, H_HTTP, 5, a)); leave(j); }
int js_event(Page *p, const char *type, Node *n, const char *init) { Js *j = p->J; JSValue a[3], r; int k; if (!j || j->halted) return 0; enter(j); a[0] = JS_NewString(j->cx, type); a[1] = wrap(j->cx, n); a[2] = init ? JS_ParseJSON(j->cx, init, strlen(init), "event") : JS_NULL; if (JS_IsException(a[2])) { JS_FreeValue(j->cx, JS_GetException(j->cx)); a[2] = JS_NULL; } r = call(j, H_FIRE, 3, a); k = JS_ToBool(j->cx, r); JS_FreeValue(j->cx, r); leave(j); return k; }
int js_wants(Page *p, const char *t) { Js *j = p->J; int i; if (!j || j->halted) return 0; for (i = 0; i < j->wants_n; i++) if (!strcmp(j->wants[i], t)) return 1; return 0; }
const char *js_error(Page *p) { return p->J ? p->J->err : ""; }
int js_images(Page *p, Image *im, Node **l, int max) { Js *j = p->J; Node *n; int k = 0, i; for (n = p->doc; n && k < max; n = next_node(n, p->doc)) if (n->img == im && n->tag == T_img) l[k++] = n; if (j) for (i = 0; i < j->npics && k < max; i++) if (j->pics[i]->img == im) { for (n = j->pics[i]; n->parent; n = n->parent); if (n != p->doc) l[k++] = j->pics[i]; } return k; }
int js_busy(Page *p) { return p->J && p->J->in; }
int js_run(Page *p, const char *code, char *out, int n) { Js *j = p->J; JSValue r; const char *s; int ok; if (!j) return 0; enter(j); r = JS_Eval(j->cx, code, strlen(code), "terminal", JS_EVAL_TYPE_GLOBAL); ok = !JS_IsException(r); if (!ok) r = JS_GetException(j->cx); s = JS_ToCString(j->cx, r); snprintf(out, n, "%s", s ? s : "?"); JS_FreeCString(j->cx, s); JS_FreeValue(j->cx, r); leave(j); return ok; }
static int64_t wall_js(void *o) { return (int64_t)jshost.wall() * 1000000; }
static int64_t mono_js(void *o) { return (int64_t)(jshost.ms() * 1000) * 1000; }
static int zone_js(void *o, int64_t ms) { return jshost.zone ? -jshost.zone(ms) : 0; }
int js_open(Page *p) {
    static const JSMallocFunctions mf = { m_calloc, m_malloc, m_free, m_realloc, m_size }; static JSClassID cid; Js *j = calloc(1, sizeof *j); char *src; int n, i; JSValue f, o, r, a[1]; JSClassDef cd; Node *k;
    j->p = p; j->limit = (size_t)600 << 20; { JSRuntimeOptions ro; memset(&ro, 0, sizeof ro); ro.version = JS_RUNTIME_OPTIONS_VERSION; ro.malloc_functions = &mf; ro.malloc_opaque = j; ro.timezone_offset = zone_js; ro.realtime_clock = wall_js; ro.monotonic_clock = mono_js; j->rt = JS_NewRuntime3(&ro); } if (!j->rt) { m_drop(j); free(j); return 0; } JS_SetMaxStackSize(j->rt, JS_STACK); JS_SetGCThreshold(j->rt, (size_t)16 << 20); j->cx = JS_NewContext(j->rt); p->J = j; g = j; j->in = 1; j->begun = j->slice = jshost.ms(); JS_UpdateStackTop(j->rt);
    if (!cid) JS_NewClassID(j->rt, &cid); j->cid = cid; memset(&cd, 0, sizeof cd); cd.class_name = "Node"; JS_NewClass(j->rt, cid, &cd); JS_SetInterruptHandler(j->rt, on_interrupt, j); JS_SetModuleLoaderFunc2(j->rt, norm, mod_load, 0, j);
    for (i = 0; i < 12; i++) j->hook[i] = JS_UNDEFINED; if (!(src = jshost.source(&n))) goto bad; f = JS_Eval(j->cx, src, n, "dom", JS_EVAL_TYPE_GLOBAL); if (JS_IsException(f)) goto thrown;
    o = JS_NewObject(j->cx); for (i = 0; i < (int)(sizeof fns / sizeof *fns); i++) JS_SetPropertyStr(j->cx, o, fns[i].s, JS_NewCFunctionMagic(j->cx, nfn, fns[i].s, fns[i].n, JS_CFUNC_generic_magic, fns[i].id));
    a[0] = o; r = JS_Call(j->cx, f, JS_UNDEFINED, 1, a); JS_FreeValue(j->cx, f); JS_FreeValue(j->cx, o); if (JS_IsException(r)) goto thrown; for (i = 1; i < 10; i++) j->hook[i] = JS_GetPropertyUint32(j->cx, r, i); JS_FreeValue(j->cx, r); jobs(j); j->in = 0;
    templates(p, p->doc); for (k = p->doc; k; k = next_node(k, p->doc)) if (k->type == N_ELEM && k->tag == T_script) add_script(j, k, 0); p->dirty = 0; return 1;
thrown: { JSValue e = JS_GetException(j->cx), st = JS_GetPropertyStr(j->cx, e, "stack"); const char *s = JS_ToCString(j->cx, e), *t = JS_ToCString(j->cx, st); snprintf(j->err, sizeof j->err, "dom.js: %s %s", s ? s : "?", t ? t : ""); if (jshost.log) jshost.log(2, j->err); }
bad: j->in = 0; js_close(p); return 0;
}
void js_close(Page *p) { Js *j = p->J; int i; if (!j) return; p->J = 0; for (i = 0; i < j->ns; i++) free(j->s[i].url), free(j->s[i].text); free(j->s); for (i = 0; i < j->nvals; i++) free(j->vals[i]->value), j->vals[i]->value = 0; free(j->vals); free(j->pics); for (i = 0; i < j->wants_n; i++) free(j->wants[i]); m_drop(j); if (g == j) g = 0; free(j); }
