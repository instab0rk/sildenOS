/* HTML -> a tree of nodes. Forgiving, like every browser: tags that are missing are put in, tags that make no sense are passed over. */
#include "web.h"

/* ---- memory: pieces of big blocks, all given back with the page ---- */
typedef struct Block { struct Block *next; size_t used, cap; } Block;
void *pa(Page *p, size_t n) {
    Block *b = p->mem; void *r; n = (n + 15) & ~(size_t)15;
    if (!b || b->used + n > b->cap) { size_t c = n > 200000 ? n : 262144; Block *k = malloc(sizeof *k + 16 + c); k->used = 0; k->cap = c; if (n > 200000 && b) { k->next = b->next; b->next = k; } else { k->next = b; p->mem = k; } b = k; }
    r = (char *)(((uintptr_t)(b + 1) + 15) & ~(uintptr_t)15) + b->used; b->used += n; memset(r, 0, n); return r;
}
char *pstr(Page *p, const char *s, int n) { char *r; if (n < 0) n = (int)strlen(s); r = pa(p, n + 1); memcpy(r, s, n); return r; }

/* ---- names ---- */
static struct { char *s; int n, next; } *at; static int nat, cat, *ah, ahn;
static u32 hash(const char *s, int n) { u32 h = 2166136261u; while (n--) h = (h ^ (u8)*s++) * 16777619u; return h; }
static int at_add(const char *s, int n) {
    u32 h; if (nat == cat) { int i; at = realloc(at, (cat = cat ? cat * 2 : 1024) * sizeof *at); free(ah); ahn = cat * 2; ah = calloc(ahn, sizeof *ah); for (i = 1; i < nat; i++) { h = hash(at[i].s, at[i].n) % ahn; at[i].next = ah[h]; ah[h] = i; } if (!nat) { at[0].s = ""; at[0].n = 0; nat = 1; } }
    at[nat].s = malloc(n + 1); memcpy(at[nat].s, s, n); at[nat].s[n] = 0; at[nat].n = n; h = hash(s, n) % ahn; at[nat].next = ah[h]; ah[h] = nat; return nat++;
}
static void at_init(void) {
    static const char *t[] = {
#define X(n) #n,
#define A(n) #n,
        TAGS "-", ATTRS
#undef X
#undef A
        0 }; int i;
    if (nat) return;
    for (i = 0; t[i]; i++) { const char *s = t[i]; at_add(s, (int)strlen(s)); }
}
int atom_find(const char *s, int n) { int i; if (n < 0) n = (int)strlen(s); at_init(); for (i = ah[hash(s, n) % ahn]; i; i = at[i].next) if (at[i].n == n && !memcmp(at[i].s, s, n)) return i; return 0; }
int atom(const char *s, int n) { int i; if (n < 0) n = (int)strlen(s); i = atom_find(s, n); return i ? i : at_add(s, n); }
const char *atom_name(int a) { return a > 0 && a < nat ? at[a].s : ""; }

/* ---- the tree ---- */
Node *node_new(Page *p, int type, int tag) { Node *n = pa(p, sizeof *n); n->type = type; n->tag = tag; if (type == N_ELEM) p->elements++; return n; }
void node_remove(Node *n) { Node *q = n->parent; if (!q) return; if (n->prev) n->prev->next = n->next; else q->first = n->next; if (n->next) n->next->prev = n->prev; else q->last = n->prev; n->parent = n->prev = n->next = 0; }
void node_add(Node *q, Node *c, Node *before) { if (c->parent) node_remove(c); c->parent = q; c->next = before; c->prev = before ? before->prev : q->last; if (c->prev) c->prev->next = c; else q->first = c; if (before) before->prev = c; else q->last = c; }
Node *next_node(Node *n, Node *top) { if (n->first) return n->first; while (n && n != top) { if (n->next) return n->next; n = n->parent; } return 0; }
char *attr(Node *n, int name) { int i; for (i = 0; i < n->nattr; i++) if (n->attr[i].name == name) return n->attr[i].val; return 0; }
static void set_class(Page *p, Node *n, const char *v) {
    const char *q = v; int k = 0; while (*q) { while (*q && isspace((u8)*q)) q++; if (*q) k++; while (*q && !isspace((u8)*q)) q++; }
    n->ncls = 0; n->cls = pa(p, (k + 1) * sizeof(int)); for (q = v; *q; ) { const char *a; while (*q && isspace((u8)*q)) q++; a = q; while (*q && !isspace((u8)*q)) q++; if (q > a) n->cls[n->ncls++] = atom(a, (int)(q - a)); }
}
void attr_set(Page *p, Node *n, int name, const char *val) {
    int i; for (i = 0; i < n->nattr && n->attr[i].name != name; i++);
    if (!val) { if (i < n->nattr) { memmove(n->attr + i, n->attr + i + 1, (n->nattr - i - 1) * sizeof *n->attr); n->nattr--; } if (name == A_class) n->ncls = 0; if (name == A_id) n->id = 0; return; }
    if (i == n->nattr) { Attr *a = pa(p, (n->nattr + 1) * sizeof *a); memcpy(a, n->attr, n->nattr * sizeof *a); n->attr = a; a[n->nattr++].name = name; }
    n->attr[i].val = pstr(p, val, -1); if (name == A_class) set_class(p, n, val); else if (name == A_id) n->id = *val ? atom(val, -1) : 0;
}
char *node_text(Page *p, Node *top) {
    Node *n; int k = 0; char *r; for (n = top; n; n = next_node(n, top)) if (n->type == N_TEXT) k += n->len;
    r = pa(p, k + 1); k = 0; for (n = top; n; n = next_node(n, top)) if (n->type == N_TEXT) memcpy(r + k, n->text, n->len), k += n->len; return r;
}

/* ---- character references ---- */
static const struct { const char *n; int c; } ents[] = { {"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",'\''},{"nbsp",0xA0},{"copy",0xA9},{"reg",0xAE},{"trade",0x2122},{"mdash",0x2014},{"ndash",0x2013},{"hellip",0x2026},{"lsquo",0x2018},{"rsquo",0x2019},{"ldquo",0x201C},{"rdquo",0x201D},{"laquo",0xAB},{"raquo",0xBB},{"middot",0xB7},{"bull",0x2022},{"times",0xD7},{"divide",0xF7},{"deg",0xB0},{"plusmn",0xB1},{"frac12",0xBD},{"frac14",0xBC},{"frac34",0xBE},{"euro",0x20AC},{"pound",0xA3},{"yen",0xA5},{"cent",0xA2},{"sect",0xA7},{"para",0xB6},{"larr",0x2190},{"uarr",0x2191},{"rarr",0x2192},{"darr",0x2193},{"harr",0x2194},{"rArr",0x21D2},{"lArr",0x21D0},{"zwnj",0x200C},{"zwj",0x200D},{"shy",0xAD},{"ensp",0x2002},{"emsp",0x2003},{"thinsp",0x2009},{"lrm",0x200E},{"rlm",0x200F},
    {"aring",0xE5},{"Aring",0xC5},{"oslash",0xF8},{"Oslash",0xD8},{"aelig",0xE6},{"AElig",0xC6},{"ouml",0xF6},{"Ouml",0xD6},{"auml",0xE4},{"Auml",0xC4},{"uuml",0xFC},{"Uuml",0xDC},{"szlig",0xDF},{"eacute",0xE9},{"Eacute",0xC9},{"egrave",0xE8},{"Egrave",0xC8},{"ecirc",0xEA},{"euml",0xEB},{"aacute",0xE1},{"Aacute",0xC1},{"agrave",0xE0},{"Agrave",0xC0},{"acirc",0xE2},{"atilde",0xE3},{"ccedil",0xE7},{"Ccedil",0xC7},{"iacute",0xED},{"igrave",0xEC},{"icirc",0xEE},{"iuml",0xEF},{"ntilde",0xF1},{"Ntilde",0xD1},{"oacute",0xF3},{"Oacute",0xD3},{"ograve",0xF2},{"ocirc",0xF4},{"otilde",0xF5},{"uacute",0xFA},{"Uacute",0xDA},{"ugrave",0xF9},{"ucirc",0xFB},{"yacute",0xFD},{"eth",0xF0},{"ETH",0xD0},{"thorn",0xFE},{"THORN",0xDE},{"iexcl",0xA1},{"iquest",0xBF},{"ordf",0xAA},{"ordm",0xBA},{"micro",0xB5},{"sup1",0xB9},{"sup2",0xB2},{"sup3",0xB3},{"not",0xAC},{"macr",0xAF},{"acute",0xB4},{"cedil",0xB8},{"uml",0xA8},{"curren",0xA4},{"brvbar",0xA6},
    {"alpha",0x3B1},{"beta",0x3B2},{"gamma",0x3B3},{"delta",0x3B4},{"epsilon",0x3B5},{"theta",0x3B8},{"lambda",0x3BB},{"mu",0x3BC},{"pi",0x3C0},{"rho",0x3C1},{"sigma",0x3C3},{"tau",0x3C4},{"phi",0x3C6},{"omega",0x3C9},{"Delta",0x394},{"Omega",0x3A9},{"Sigma",0x3A3},{"Pi",0x3A0},{"infin",0x221E},{"ne",0x2260},{"le",0x2264},{"ge",0x2265},{"asymp",0x2248},{"minus",0x2212},{"sum",0x2211},{"radic",0x221A},{"part",0x2202},{"int",0x222B},{"isin",0x2208},{"forall",0x2200},{"exist",0x2203},{"empty",0x2205},{"cap",0x2229},{"cup",0x222A},{"and",0x2227},{"or",0x2228},{"sub",0x2282},{"sup",0x2283},{"loz",0x25CA},{"spades",0x2660},{"clubs",0x2663},{"hearts",0x2665},{"diams",0x2666},{"prime",0x2032},{"Prime",0x2033},{"permil",0x2030},{"dagger",0x2020},{"Dagger",0x2021},{"sbquo",0x201A},{"bdquo",0x201E},{"lsaquo",0x2039},{"rsaquo",0x203A},{"oelig",0x153},{"OElig",0x152},{"scaron",0x161},{"Scaron",0x160},{"circ",0x2C6},{"tilde",0x2DC},{"check",0x2713},{"cross",0x2717},{"star",0x2606},{"starf",0x2605},{"lbrace",'{'},{"rbrace",'}'},{"lbrack",'['},{"rbrack",']'},{"lpar",'('},{"rpar",')'},{"num",'#'},{"comma",','},{"period",'.'},{"colon",':'},{"semi",';'},{"sol",'/'},{"bsol",'\\'},{"lowbar",'_'},{"verbar",'|'},{"vert",'|'},{"ast",'*'},{"excl",'!'},{"quest",'?'},{"commat",'@'},{"dollar",'$'},{"percnt",'%'},{"plus",'+'},{"equals",'='},{"Tab",9},{"NewLine",10},{0,0} };
static char *put8(char *p, int c) { if (c < 0x80) *p++ = c; else if (c < 0x800) *p++ = 0xC0 | c >> 6, *p++ = 0x80 | (c & 63); else if (c < 0x10000) *p++ = 0xE0 | c >> 12, *p++ = 0x80 | (c >> 6 & 63), *p++ = 0x80 | (c & 63); else *p++ = 0xF0 | c >> 18, *p++ = 0x80 | (c >> 12 & 63), *p++ = 0x80 | (c >> 6 & 63), *p++ = 0x80 | (c & 63); return p; }
static const char *entity(const char *s, const char *e, char **o) {        /* s is at the &; what it stands for goes to *o, never longer than it was */
    static const u16 w1252[32] = { 0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178 };
    const char *p = s + 1; int i, k, c = 0, nd = 0;
    if (p < e && *p == '#') { int hex; p++; hex = p < e && (*p | 32) == 'x'; if (hex) p++; while (p < e && (hex ? isxdigit((u8)*p) : isdigit((u8)*p))) { if (c < 0x200000) c = c * (hex ? 16 : 10) + (isdigit((u8)*p) ? *p - '0' : (*p | 32) - 'a' + 10); p++; nd++; } if (!nd) { *(*o)++ = '&'; return s + 1; } if (p < e && *p == ';') p++; if (c >= 0x80 && c < 0xA0) c = w1252[c - 0x80]; if (!c || c > 0x10FFFF) c = 0xFFFD; if (c >= 0x10000 && p - s < 4) c = '?'; *o = put8(*o, c); return p; }
    for (k = 0; p + k < e && k < 12 && isalnum((u8)p[k]); k++);
    if (k) for (i = 0; ents[i].n; i++) if ((int)strlen(ents[i].n) == k && !memcmp(ents[i].n, p, k)) { if (p + k < e && p[k] == ';') k++; else if (ents[i].c >= 0x100) break; *o = put8(*o, ents[i].c); return p + k; }
    *(*o)++ = '&'; return s + 1;
}
static char *decode(Page *p, const char *s, const char *e, int *n) { char *r = pa(p, e - s + 5), *o = r; while (s < e) if (*s == '&') s = entity(s, e, &o); else if (*s == '\r') { s++; if (s >= e || *s != '\n') *o++ = '\n'; } else *o++ = *s++; *o = 0; if (n) *n = (int)(o - r); return r; }

/* ---- the parser ---- */
int is_block_tag(int t) { switch (t) { case T_div: case T_p: case T_h1: case T_h2: case T_h3: case T_h4: case T_h5: case T_h6: case T_ul: case T_ol: case T_li: case T_dl: case T_dt: case T_dd: case T_table: case T_form: case T_pre: case T_blockquote: case T_article: case T_section: case T_nav: case T_aside: case T_header: case T_footer: case T_main: case T_figure: case T_figcaption: case T_address: case T_details: case T_summary: case T_fieldset: case T_hr: case T_center: case T_hgroup: case T_menu: case T_dialog: case T_search: return 1; } return 0; }
static int is_void(int t) { switch (t) { case T_area: case T_base: case T_br: case T_col: case T_embed: case T_hr: case T_img: case T_input: case T_link: case T_meta: case T_param: case T_source: case T_track: case T_wbr: case T_frame: return 1; } return 0; }
static int is_fmt(int t) { switch (t) { case T_a: case T_b: case T_big: case T_code: case T_em: case T_font: case T_i: case T_nobr: case T_s: case T_small: case T_strike: case T_strong: case T_tt: case T_u: return 1; } return 0; }
static int is_head(int t) { return t == T_title || t == T_meta || t == T_link || t == T_style || t == T_script || t == T_base || t == T_noscript || t == T_template; }
static int in_table(int t) { return t == T_table || t == T_thead || t == T_tbody || t == T_tfoot || t == T_tr; }

typedef struct { Page *p; Node *cur, *root; Node *fmt[24]; int nfmt, frag; } Pr;
static Node *open_(Pr *x, int tag) { Node *n; for (n = x->cur; n && n != x->root; n = n->parent) if (n->tag == tag) return n; return 0; }
/* is it open, without a wall in between? */
static Node *near_(Pr *x, int tag, int w1, int w2, int w3) { Node *n; for (n = x->cur; n && n != x->root; n = n->parent) { if (n->tag == tag) return n; if (n->tag == w1 || n->tag == w2 || n->tag == w3) return 0; } return 0; }
static void close_to(Pr *x, Node *n) { if (n && n->parent) x->cur = n->parent; }
static void need_body(Pr *x) { Page *p = x->p; if (x->frag) return; if (!p->html) { p->html = node_new(p, N_ELEM, T_html); node_add(p->doc, p->html, 0); if (x->cur == p->doc) x->cur = p->html; } if (!p->body) { p->body = node_new(p, N_ELEM, T_body); node_add(p->html, p->body, 0); } if (x->cur == p->html || x->cur == p->head || x->cur == p->doc) x->cur = p->body; }
/* <b> and friends that a block closed come back inside the next one */
static void refresh_fmt(Pr *x) {
    int i, j; Node *n; for (i = 0; i < x->nfmt; i++) { for (n = x->cur; n && n != x->fmt[i]; n = n->parent); if (n) continue;
        if (x->fmt[i]->tag == T_a) { for (j = i; j + 1 < x->nfmt; j++) x->fmt[j] = x->fmt[j + 1]; x->nfmt--; i--; continue; }
        n = node_new(x->p, N_ELEM, x->fmt[i]->tag); n->attr = x->fmt[i]->attr; n->nattr = x->fmt[i]->nattr; n->cls = x->fmt[i]->cls; n->ncls = x->fmt[i]->ncls; node_add(x->cur, n, 0); x->cur = n; x->fmt[i] = n; }
}
static void put_text(Pr *x, const char *s, const char *e) {
    Node *n; char *t; int len; const char *q = s; Node *at_ = x->cur; if (s >= e) return; while (q < e && isspace((u8)*q)) q++;
    if (q == e && (x->cur == x->p->html || x->cur == x->p->head || x->cur == x->p->doc || in_table(x->cur->tag) || x->cur->tag == T_select || x->cur->tag == T_colgroup)) return;
    if (x->cur == x->p->html || x->cur == x->p->head || x->cur == x->p->doc) { need_body(x); s = q; at_ = x->cur; }
    if (q < e && in_table(x->cur->tag)) {                              /* text loose in a table goes in front of it */
        Node *tb = x->cur; while (tb && tb->tag != T_table) tb = tb->parent; if (tb && tb->parent) { t = decode(x->p, s, e, &len); n = node_new(x->p, N_TEXT, 0); n->text = t; n->len = len; node_add(tb->parent, n, tb); } return; }
    if (q < e) { refresh_fmt(x); at_ = x->cur; }
    t = decode(x->p, s, e, &len);
    if (at_->last && at_->last->type == N_TEXT) { Node *l = at_->last; char *j = pa(x->p, l->len + len + 1); memcpy(j, l->text, l->len); memcpy(j + l->len, t, len); l->text = j; l->len += len; return; }
    n = node_new(x->p, N_TEXT, 0); n->text = t; n->len = len; node_add(at_, n, 0);
}
static void merge_attrs(Page *p, Node *to, Node *n) { int i; for (i = 0; i < n->nattr; i++) if (!attr(to, n->attr[i].name)) attr_set(p, to, n->attr[i].name, n->attr[i].val); }

static void start_tag(Pr *x, Node *n, int selfclose) {
    Page *p = x->p; int t = n->tag; Node *q;
    if (x->frag == 2) { n->open = 2; node_add(x->cur, n, 0); if (!selfclose) x->cur = n; return; }
    if (!x->frag) {
        if (t == T_html) { if (!p->html) { p->html = n; node_add(p->doc, n, 0); x->cur = n; } else merge_attrs(p, p->html, n); return; }
        if (!p->html) { p->html = node_new(p, N_ELEM, T_html); node_add(p->doc, p->html, 0); x->cur = p->html; }
        if (t == T_head) { if (!p->head) { p->head = n; node_add(p->html, n, 0); x->cur = n; } return; }
        if (t == T_body) { if (!p->body) { p->body = n; node_add(p->html, n, 0); x->cur = n; } else merge_attrs(p, p->body, n); return; }
        if (!p->body && is_head(t)) { if (!p->head) { p->head = node_new(p, N_ELEM, T_head); node_add(p->html, p->head, 0); } if (x->cur == p->html) x->cur = p->head; }
        else if (t != T_frameset) need_body(x);
    } else if (t == T_html || t == T_head || t == T_body) return;
    if (is_block_tag(t) && (q = near_(x, T_p, T_button, T_td, T_table))) close_to(x, q);
    if (t >= T_h1 && t <= T_h6 && x->cur->tag >= T_h1 && x->cur->tag <= T_h6) x->cur = x->cur->parent;
    switch (t) {
    case T_li: if ((q = near_(x, T_li, T_ul, T_ol, T_menu))) close_to(x, q); break;
    case T_dt: case T_dd: if ((q = near_(x, T_dt, T_dl, 0, 0))) close_to(x, q); if ((q = near_(x, T_dd, T_dl, 0, 0))) close_to(x, q); break;
    case T_option: if (x->cur->tag == T_option) x->cur = x->cur->parent; break;
    case T_optgroup: if (x->cur->tag == T_option) x->cur = x->cur->parent; if (x->cur->tag == T_optgroup) x->cur = x->cur->parent; break;
    case T_tr: if ((q = near_(x, T_tr, T_table, 0, 0))) close_to(x, q); if ((q = near_(x, T_caption, T_table, 0, 0))) close_to(x, q); if (x->cur->tag == T_colgroup) x->cur = x->cur->parent; if (x->cur->tag == T_table) { Node *b = node_new(p, N_ELEM, T_tbody); node_add(x->cur, b, 0); x->cur = b; } break;
    case T_td: case T_th: if ((q = near_(x, T_td, T_table, 0, 0)) || (q = near_(x, T_th, T_table, 0, 0))) close_to(x, q); if (x->cur->tag == T_table) { Node *b = node_new(p, N_ELEM, T_tbody); node_add(x->cur, b, 0); x->cur = b; } if (x->cur->tag == T_tbody || x->cur->tag == T_thead || x->cur->tag == T_tfoot) { Node *r = node_new(p, N_ELEM, T_tr); node_add(x->cur, r, 0); x->cur = r; } break;
    case T_tbody: case T_thead: case T_tfoot: case T_colgroup: case T_caption: { Node *tb = near_(x, T_table, 0, 0, 0); if (tb) x->cur = tb; } break;
    case T_a: if ((q = near_(x, T_a, T_td, T_th, T_table))) { int i; for (i = 0; i < x->nfmt; i++) if (x->fmt[i] == q) { memmove(x->fmt + i, x->fmt + i + 1, (x->nfmt - i - 1) * sizeof *x->fmt); x->nfmt--; break; } close_to(x, q); } break;
    case T_button: if ((q = near_(x, T_button, 0, 0, 0))) close_to(x, q); break;
    case T_form: if (near_(x, T_form, 0, 0, 0)) return; break;
    }
    if (x->cur->tag == T_select && t != T_option && t != T_optgroup && t != T_hr && !is_head(t)) { if (t == T_input || t == T_select || t == T_textarea) close_to(x, x->cur); else return; }
    if (in_table(x->cur->tag) && !in_table(t) && t != T_td && t != T_th && t != T_caption && t != T_colgroup && t != T_col && !is_head(t) && t != T_form && !(t == T_input && attr(n, A_type) && !stricmp(attr(n, A_type), "hidden"))) {      /* does not belong between rows: goes in front of the table */
        Node *tb = x->cur; while (tb && tb->tag != T_table) tb = tb->parent; if (tb && tb->parent) { node_add(tb->parent, n, tb); if (!is_void(t) && !selfclose) x->cur = n; return; } }
    if (is_fmt(t) || (!is_block_tag(t) && !is_head(t) && !in_table(t) && t != T_td && t != T_th)) refresh_fmt(x);
    { int deep = 0; for (q = x->cur; q; q = q->parent) deep++; if (deep > 400) x->cur = x->cur->parent; }      /* nobody nests that deep on purpose */
    node_add(x->cur, n, 0);
    if (is_void(t)) return;
    x->cur = n;
    if (is_fmt(t) && x->nfmt < 24) x->fmt[x->nfmt++] = n;
}
static void end_tag(Pr *x, int t) {
    Node *q, *n; int i;
    if (x->frag == 2) { if ((q = open_(x, t))) close_to(x, q); return; }
    if (t == T_body || t == T_html) { return; } if (t == T_head) { if (x->cur == x->p->head) x->cur = x->p->html; return; }
    if (t == T_br) { n = node_new(x->p, N_ELEM, T_br); need_body(x); node_add(x->cur, n, 0); return; }
    if (t == T_p && !near_(x, T_p, T_button, T_td, T_table)) { if (x->cur == x->p->html || x->cur == x->p->head) return; n = node_new(x->p, N_ELEM, T_p); node_add(x->cur, n, 0); return; }
    if (t >= T_h1 && t <= T_h6) { for (q = x->cur; q && q != x->root; q = q->parent) if (q->tag >= T_h1 && q->tag <= T_h6) { close_to(x, q); return; } return; }
    if (is_fmt(t)) for (i = x->nfmt - 1; i >= 0; i--) if (x->fmt[i]->tag == t) { memmove(x->fmt + i, x->fmt + i + 1, (x->nfmt - i - 1) * sizeof *x->fmt); x->nfmt--; break; }
    if (t == T_table || t == T_tr || t == T_tbody || t == T_thead || t == T_tfoot) q = near_(x, t, t == T_table ? 0 : T_table, 0, 0);
    else if (t == T_li) q = near_(x, t, T_ul, T_ol, T_table); else if (t == T_td || t == T_th) q = near_(x, t, T_table, 0, 0); else q = near_(x, t, T_td, T_th, T_table);
    if (!q) return;
    if (is_fmt(t)) {                                                     /* <b><p>x</b>y</p>: the block stays open, only the letters change back */
        Node *blk = 0; for (n = x->cur; n != q; n = n->parent) if (is_block_tag(n->tag)) blk = n; if (blk) { Node *c = x->cur; if (c == blk) return; while (c != blk && !is_block_tag(c->tag)) c = c->parent; x->cur = c; return; } }
    close_to(x, q);
}
static void collect_meta(Page *p, Node *n) {
    char *v, *c;
    if (n->tag == T_base && (v = attr(n, A_href)) && !p->base) { char b[2048]; url_join(p->url, v, b, sizeof b); p->base = pstr(p, b, -1); }
    if (n->tag == T_meta) { int he = atom_find("http-equiv", -1); v = he ? attr(n, he) : 0; c = attr(n, A_content);
        if (v && c && !stricmp(v, "refresh") && p->refresh < 0) { const char *u = c; char *z; p->refresh = atoi(c); while (*u && *u != ';' && *u != ',') u++; while (*u == ';' || *u == ',' || *u == ' ') u++; if (!strnicmp(u, "url", 3)) { u += 3; while (*u == ' ' || *u == '=') u++; } if (*u == '\'' || *u == '"') u++; snprintf(p->refresh_to, sizeof p->refresh_to, "%s", u); z = p->refresh_to + strlen(p->refresh_to); if (z > p->refresh_to && (z[-1] == '\'' || z[-1] == '"')) z[-1] = 0; if (!p->refresh_to[0]) p->refresh = -1; } }
}
void html_parse(Page *p, Node *into, const char *s, int len) {
    const char *e = s + len, *t0 = s; Pr x; char nm[64]; memset(&x, 0, sizeof x); x.p = p; at_init();
    if (into) x.cur = x.root = into, x.frag = into->tag == T_svg || into->open == 2 ? 2 : 1;       /* 2: inside an <svg>, where capital letters count */
    else { x.cur = p->doc; x.root = p->doc; { const char *q = s; while (q < e && isspace((u8)*q)) q++; p->quirks = !(e - q > 9 && !strnicmp(q, "<!doctype", 9)) && !(e - q > 5 && !strncmp(q, "<?xml", 5)); while (q < e && !strncmp(q, "<!--", 4)) { q = strstr(q, "-->"); if (!q) break; q += 3; while (q < e && isspace((u8)*q)) q++; if (e - q > 9 && !strnicmp(q, "<!doctype", 9)) p->quirks = 0; } } }
    while (s < e) {
        int close, k, name, self = 0; const char *a; Node *n; Attr tmp[128]; int na = 0;
        if (*s != '<') { s++; continue; }
        if (s + 1 < e && !isalpha((u8)s[1]) && s[1] != '/' && s[1] != '!' && s[1] != '?') { s++; continue; }
        if (s + 1 >= e) { s++; continue; }
        put_text(&x, t0, s);
        if (s[1] == '!' || s[1] == '?') {
            if (e - s > 4 && !strncmp(s, "<!--", 4)) { const char *q = e - s > 5 && s[4] == '>' ? s + 4 : strstr(s + 4, "-->"); if (p->js && x.cur && x.cur != p->doc && s[4] != '>') { const char *z = q && q < e ? q : e; Node *cm = node_new(p, N_COMMENT, 0); cm->text = pstr(p, s + 4, (int)(z - s - 4)); cm->len = (int)(z - s - 4); node_add(x.cur, cm, 0); } s = q && q < e ? (*q == '>' ? q + 1 : q + 3) : e; }
            else if (e - s > 9 && !strncmp(s, "<![CDATA[", 9)) { const char *q = strstr(s, "]]>"); s = q ? q + 3 : e; } else { const char *b = s; while (s < e && *s != '>') s++; if (p->js && x.cur && x.cur != p->doc && strnicmp(b, "<!doctype", 9)) { Node *cm = node_new(p, N_COMMENT, 0); b += b[1] == '!' ? 2 : 1; cm->text = pstr(p, b, (int)(s - b)); cm->len = (int)(s - b); node_add(x.cur, cm, 0); } if (s < e) s++; }
            t0 = s; continue; }
        close = s[1] == '/'; a = s + 1 + close; if (!isalpha((u8)*a)) { while (s < e && *s != '>') s++; if (s < e) s++; t0 = s; continue; }
        for (k = 0; a < e && !isspace((u8)*a) && *a != '>' && *a != '/'; a++) if (k < 63) nm[k++] = x.frag == 2 ? *a : tolower((u8)*a); name = atom(nm, k);
        while (a < e && *a != '>') {                                   /* attributes */
            const char *b0, *b1, *v0 = 0, *v1 = 0; while (a < e && (isspace((u8)*a) || *a == '/')) { self = *a == '/'; a++; } if (a >= e || *a == '>') break; self = 0;
            for (b0 = a; a < e && !isspace((u8)*a) && *a != '=' && *a != '>' && *a != '/'; a++); b1 = a; if (b0 == b1) { a++; continue; }
            { const char *w = a; while (w < e && isspace((u8)*w)) w++; if (w < e && *w == '=') { a = w + 1; while (a < e && isspace((u8)*a)) a++; if (a < e && (*a == '"' || *a == '\'')) { char q = *a++; v0 = a; while (a < e && *a != q) a++; v1 = a; if (a < e) a++; } else { v0 = a; while (a < e && !isspace((u8)*a) && *a != '>') a++; v1 = a; } } }
            if (na < 128 && !close) { char an[80]; int j, l = (int)(b1 - b0), id; if (l > 79) continue; for (j = 0; j < l; j++) an[j] = x.frag == 2 ? b0[j] : tolower((u8)b0[j]); id = atom(an, l); if (l == 7 && !memcmp(an, "viewbox", 7)) id = A_viewBox; for (j = 0; j < na && tmp[j].name != id; j++); if (j < na) continue; tmp[na].name = id; tmp[na++].val = v0 && v1 > v0 ? decode(p, v0, v1, 0) : ""; }
        }
        if (a < e) a++; s = a; t0 = s;
        if (close) { end_tag(&x, name); continue; }
        if (x.frag != 2 && (name == T_tr || name == T_td || name == T_th || name == T_tbody || name == T_thead || name == T_tfoot)) { Node *q; for (q = x.cur; q && q->type == N_ELEM && q->tag != T_table && q->tag != T_template && q->tag != T_tbody && q->tag != T_thead && q->tag != T_tfoot && q->tag != T_tr; q = q->parent); if (!q || q->type == N_DOC) continue; }      /* parts of a table mean nothing outside of one */
        n = node_new(p, N_ELEM, name); if (na) { n->attr = pa(p, na * sizeof(Attr)); memcpy(n->attr, tmp, na * sizeof(Attr)); n->nattr = na; for (k = 0; k < na; k++) if (tmp[k].name == A_class) set_class(p, n, tmp[k].val); else if (tmp[k].name == A_id && *tmp[k].val) n->id = atom(tmp[k].val, -1); else if (tmp[k].name == A_checked) n->checked = 1; }
        if (name == T_details) n->closed = !attr(n, A_open);
        start_tag(&x, n, self); if (name == T_base || name == T_meta) collect_meta(p, n);
        if (name == T_pre) { const char *z = s; if (z < e && *z == '\r') z++; if (z < e && *z == '\n') t0 = s = z + 1; }      /* a line end right behind <pre> does not count */
        if (x.frag != 2 && (name == T_script || name == T_style || name == T_title || name == T_textarea || name == T_iframe || name == T_noframes || name == T_svg || name == T_math || (name == T_noscript && p->js))) {      /* up to its own end tag as it stands */
            const char *z = s; int l, depth = 1; char end[24]; if (self && (name == T_svg || name == T_math)) { if (x.cur == n) x.cur = n->parent; continue; }
            l = snprintf(end, sizeof end, "</%.20s", atom_name(name));
            while (z < e) { if (*z == '<') { if (!strnicmp(z, end, l) && !isalnum((u8)z[l])) { if (!--depth) break; } else if (name == T_svg && !strnicmp(z, "<svg", 4) && !isalnum((u8)z[4])) depth++; } z++; }
            if (name == T_title) { char *t = decode(p, s, z, &k), *o = p->title; n->text = t; n->len = k; if (!p->title[0]) { while (isspace((u8)*t)) t++; while (*t && o < p->title + 196) { if (isspace((u8)*t)) { while (isspace((u8)*t)) t++; if (*t) *o++ = ' '; } else *o++ = *t++; } *o = 0; } }
            else if (name == T_textarea) { const char *b = s; if (b < z && *b == '\n') b++; n->text = decode(p, b, z, &n->len); }
            else { n->text = pstr(p, s, (int)(z - s)); n->len = (int)(z - s); }
            while (z < e && *z != '>') z++; if (z < e) z++; s = z; t0 = s; if (n->parent && (x.cur == n)) x.cur = n->parent;
        }
    }
    put_text(&x, t0, e);
    if (!into) { if (!p->html) { p->html = node_new(p, N_ELEM, T_html); node_add(p->doc, p->html, 0); } if (!p->body) { p->body = node_new(p, N_ELEM, T_body); node_add(p->html, p->body, 0); } }
}

/* the page's memory is only good for what stays; what is made anew all the time has places of its own */
void arena_free(void *m) { Block *b, *k; for (b = m; b; b = k) { k = b->next; free(b); } }
/* ---- back into HTML ---- */
typedef struct { char *s; int n, cap; } Out;
static void ou(Out *o, const char *s, int n) { if (n < 0) n = (int)strlen(s); if (o->n + n + 1 > o->cap) o->s = realloc(o->s, o->cap = (o->n + n) * 2 + 256); memcpy(o->s + o->n, s, n); o->n += n; o->s[o->n] = 0; }
static void ou_esc(Out *o, const char *s, int n, int at_) { int i, a = 0; for (i = 0; i < n; i++) { const char *r = s[i] == '&' ? "&amp;" : s[i] == '<' ? "&lt;" : s[i] == '>' ? "&gt;" : s[i] == '"' && at_ ? "&quot;" : (u8)s[i] == 0xC2 && i + 1 < n && (u8)s[i + 1] == 0xA0 ? "&nbsp;" : 0; if (!r) continue; ou(o, s + a, i - a); ou(o, r, -1); if ((u8)s[i] == 0xC2) i++; a = i + 1; } ou(o, s + a, n - a); }
static void ser(Out *o, Node *n, int inner) {
    Node *c; int i; if (n->type == N_TEXT) { ou_esc(o, n->text ? n->text : "", n->len, 0); return; } if (n->type == N_COMMENT) { ou(o, "<!--", 4); ou(o, n->text ? n->text : "", n->len); ou(o, "-->", 3); return; }
    if (n->type == N_ELEM && !inner) { ou(o, "<", 1); ou(o, atom_name(n->tag), -1); for (i = 0; i < n->nattr; i++) { ou(o, " ", 1); ou(o, atom_name(n->attr[i].name), -1); ou(o, "=\"", 2); ou_esc(o, n->attr[i].val, (int)strlen(n->attr[i].val), 1); ou(o, "\"", 1); } ou(o, ">", 1); if (is_void(n->tag)) return; }
    if (n->text && n->type == N_ELEM && !n->open) { if (n->tag == T_textarea || n->tag == T_title) ou_esc(o, n->text, n->len, 0); else ou(o, n->text, n->len); } else for (c = n->tpl ? n->tpl->first : n->first; c; c = c->next) ser(o, c, 0);
    if (n->type == N_ELEM && !inner) { ou(o, "</", 2); ou(o, atom_name(n->tag), -1); ou(o, ">", 1); }
}
char *node_html(Page *p, Node *n, int inner) { Out o = { 0, 0, 0 }; ou(&o, "", 0); ser(&o, n, inner); return o.s; }
/* boxes live only until the next layout */
void *pl(Page *p, size_t n) { void *m = p->mem, *r; p->mem = p->lmem; r = pa(p, n); p->lmem = p->mem; p->mem = m; return r; }
char *pls(Page *p, const char *s, int n) { char *o; if (n < 0) n = (int)strlen(s); o = pl(p, n + 1); memcpy(o, s, n); return o; }
void pl_free(Page *p) { Block *b, *k; for (b = p->lmem; b; b = k) { k = b->next; free(b); } p->lmem = 0; }
/* ---- pages ---- */
Page *page_new(const char *url, float vw, float vh, float zoom, int dark) { Page *p = calloc(1, sizeof *p); p->vw = vw; p->vh = vh; p->zoom = zoom; p->dark = dark; p->refresh = -1; p->bg = 0xffffffff; p->url = pstr(p, url, -1); p->doc = node_new(p, N_DOC, 0); return p; }
void web_free(Page *p) {
    Block *b, *k; Image *i, *j; Node *n; if (!p) return;
    for (n = p->doc; n; n = next_node(n, p->doc)) { free(n->value); n->value = 0; }
    { FontFace *f; for (f = p->faces; f; f = f->next) font_forget(f); for (f = p->faces; f; ) { FontFace *g = f->next; free((char *)f->url); free(f->r); free(f); f = g; } }
    arena_free(p->smem); arena_free(p->rmem); free(p->selc);
    for (i = p->images; i; i = j) { j = i->next; image_free(i); } free(p->rules); free(p->stcache); free(p->index);
    pl_free(p); for (b = p->mem; b; b = k) { k = b->next; free(b); } free(p);
}
Image *page_image(Page *p, const char *url) {
    Image *i; char u[4096]; if (!url || !*url) return 0;
    if (!strncmp(url, "data:", 5)) { for (i = p->images; i; i = i->next) if (!strcmp(i->url, url)) return i; i = calloc(1, sizeof *i); i->url = strdup(url); i->next = p->images; return p->images = i; }
    url_join(p->base ? p->base : p->url, url, u, sizeof u); for (i = p->images; i; i = i->next) if (!strcmp(i->url, u)) return i;
    i = calloc(1, sizeof *i); i->url = strdup(u); i->next = p->images; return p->images = i;
}
