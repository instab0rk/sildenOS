/* Turns a web page into lines of coloured text with links and form fields. The browser itself is /src/live/web.wren. */
#include "kernel.h"
typedef struct { u16 ch; u8 fg; u8 pad; int item; } C;           /* one character on the page; item = link or field number + 1 */
enum { LINK, TEXT, SECRET, HIDDEN, SUBMIT, CHECK };
typedef struct { int type, line, form, on; char *url, *name, *val; } Item;
typedef struct { char *action; int post; } Form;
static C *ce; static int nc, capc; static int *ls, nls, capl;      /* characters, and where each line starts */
static Item *it; static int ni, capi; static Form fm[64]; static int nf;
static char title[160], refresh[1024]; static int refresh_s; static char *raw; static size_t rawn; static int rawhtml, latin_;

static int nextc(const char **s, const char *e, int latin) {
    const u8 *p = (const u8 *)*s; int c = *p++, k;
    if (c >= 0x80 && !latin) { k = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; if (!k) { *s = (const char *)p; return 0xFFFD; } c &= 0x3F >> k; while (k-- && (const char *)p < e && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 63); }
    *s = (const char *)p; return c;
}
/* ---- page layout ---- */
static C word[400]; static int nw, col, W, fg, cur, pre, ind, blank, space, bullet;    /* bullet: line that so far holds only a list dot */
static void addc(int ch, int f, int item) { if (nc == capc) ce = realloc(ce, (capc = capc * 2 + 4096) * sizeof *ce); ce[nc].ch = ch; ce[nc].fg = f; ce[nc++].item = item; }
static void newl(void) { int i; if (nls == capl) ls = realloc(ls, (capl = capl * 2 + 512) * sizeof *ls); ls[nls++] = nc; col = 0; for (i = 0; i < ind; i++) addc(' ', C_TEXT, 0), col++; space = 0; }
static void flushw(void) { int i; if (!nw) return; if (col + (space && col > ind) + nw > W && col > ind) newl(); else if (space && col > ind) addc(' ', word[0].item && nc && ce[nc - 1].item == word[0].item ? word[0].fg : C_TEXT, nc && ce[nc - 1].item == word[0].item ? word[0].item : 0), col++; for (i = 0; i < nw; i++) { if (col >= W) newl(); addc(word[i].ch, word[i].fg, word[i].item); col++; } nw = 0; space = 0; blank = 0; }
static void brk(void) { flushw(); if (bullet == nls && col == ind) return; if (col > ind || (nls && ls[nls - 1] < nc && col > 0 && !blank)) newl(); }
static void para(void) { brk(); if (bullet == nls && col == ind) return; if (!blank && nls > 1) { newl(); blank = 1; } }
static void out(int c) {
    if (c == 0xAD || c == 0x200B || c == 0xFEFF) return; if (c == 0xA0) { if (nw) flushw(); c = ' '; if (!pre) { space = 1; return; } }
    if (c == 0x2011) c = '-'; if (c == 0x201A) c = ','; if (c == 0x2032) c = '\''; if (c == 0x2212) c = '-'; if (c > 0x27FF || c == 0xFFFD) return;
    if (pre) { if (c == '\r') return; if (c == '\n') { newl(); blank = 0; return; } if (c == '\t') { do addc(' ', fg, cur), col++; while ((col - ind) & 7); return; } if (col >= W) newl(); addc(c, fg, cur); col++; blank = 0; return; }
    if (c == ' ' || (c >= 9 && c <= 13)) { flushw(); space = 1; return; }
    if (nw == 399) flushw(); word[nw].ch = c; word[nw].fg = fg; word[nw++].item = cur;
}
static void outs(const char *s) { const char *e = s + strlen(s); while (*s) out(nextc(&s, e, 0)); }

static const struct { const char *n; int c; } ents[] = { {"amp",'&'},{"lt",'<'},{"gt",'>'},{"quot",'"'},{"apos",'\''},{"nbsp",0xA0},{"aring",0xE5},{"Aring",0xC5},{"oslash",0xF8},{"Oslash",0xD8},{"aelig",0xE6},{"AElig",0xC6},{"ouml",0xF6},{"Ouml",0xD6},{"auml",0xE4},{"Auml",0xC4},{"uuml",0xFC},{"Uuml",0xDC},{"eacute",0xE9},{"egrave",0xE8},{"agrave",0xE0},{"ccedil",0xE7},{"szlig",0xDF},{"copy",0xA9},{"reg",0xAE},{"deg",0xB0},{"middot",0xB7},{"laquo",0xAB},{"raquo",0xBB},{"times",0xD7},{"euro",0x20AC},{"pound",0xA3},{"sect",0xA7},{"ndash",0x2013},{"mdash",0x2014},{"hellip",0x2026},{"lsquo",0x2018},{"rsquo",0x2019},{"ldquo",0x201C},{"rdquo",0x201D},{"bull",0x2022},{"larr",0x2190},{"rarr",0x2192},{"uarr",0x2191},{"darr",0x2193},{"shy",0xAD},{0,0} };
static int entity(const char **s) {                                /* *s points after & */
    const char *p = *s; char n[12]; int i, c;
    if (*p == '#') { char *q; c = (p[1] | 32) == 'x' ? strtol(p + 2, &q, 16) : strtol(p + 1, &q, 10); if (q == p + 1) return '&'; if (*q == ';') q++; *s = q; return c ? c : ' '; }
    for (i = 0; i < 11 && isalnum((u8)p[i]); i++) n[i] = p[i]; n[i] = 0;
    for (c = 0; ents[c].n; c++) if (!strcmp(ents[c].n, n)) { *s = p + i + (p[i] == ';'); return ents[c].c; }
    return '&';
}
static void put8(char **o, int c) { char *p = *o; if (c < 0x80) *p++ = c; else if (c < 0x800) *p++ = 0xC0 | c >> 6, *p++ = 0x80 | (c & 63); else if (c < 0x10000) *p++ = 0xE0 | c >> 12, *p++ = 0x80 | (c >> 6 & 63), *p++ = 0x80 | (c & 63); *o = p; }
/* value of an attribute, malloc'ed, or 0. t..e is the inside of the tag */
static char *attr(const char *t, const char *e, const char *name) {
    int n = strlen(name);
    while (t < e) {
        const char *a, *b, *v = 0, *ve = 0; char q;
        while (t < e && (isspace((u8)*t) || *t == '/')) t++;
        for (a = t; t < e && !isspace((u8)*t) && *t != '=' && *t != '/'; t++); b = t; if (a == b) { t++; continue; }
        while (t < e && isspace((u8)*t)) t++;
        if (t < e && *t == '=') { t++; while (t < e && isspace((u8)*t)) t++; if (t < e && (*t == '"' || *t == '\'')) { q = *t++; for (v = t; t < e && *t != q; t++); ve = t; if (t < e) t++; } else { for (v = t; t < e && !isspace((u8)*t); t++); ve = t; } }
        if (b - a == n && !strnicmp(a, name, n)) { char *r = malloc((v ? ve - v : 0) * 3 + 1), *o = r; if (v) while (v < ve) { if (*v == '&') { v++; put8(&o, entity(&v)); } else *o++ = *v++; } *o = 0; return r; }
    }
    return 0;
}
static int item(int ty, char *u, char *nm, char *v) { Item *x; if (ni == capi) it = realloc(it, (capi = capi * 2 + 64) * sizeof *it); x = &it[ni]; memset(x, 0, sizeof *x); x->type = ty; x->url = u; x->name = nm; x->val = v ? v : strdup(""); x->form = nf - 1; return ni++; }
static void clear(void) { while (ni) { ni--; free(it[ni].url); free(it[ni].name); free(it[ni].val); } while (nf) free(fm[--nf].action); nc = nls = 0; }
static void field(int i) {                                         /* draws a field into the page */
    Item *x = &it[i]; int k, w = x->type == SUBMIT || x->type == CHECK ? 0 : 30; char *s = x->val; int of = fg, oc = cur;
    flushw(); cur = i + 1; fg = C_PC;
    if (x->type == SUBMIT) { k = strlen(s) + 4; if (col + k + 1 > W) newl(); if (col > ind) addc(' ', C_TEXT, 0), col++; addc('[', C_PC, cur); addc(' ', C_PC, cur); { const char *p = s, *e = s + strlen(s); while (*p) addc(nextc(&p, e, 0), C_PC, cur), col++; } addc(' ', C_PC, cur); addc(']', C_PC, cur); col += 4; }
    else if (x->type == CHECK) { if (col + 4 > W) newl(); if (col > ind) addc(' ', C_TEXT, 0), col++; addc('[', C_PC, cur); addc(x->on ? 'x' : ' ', C_PC, cur); addc(']', C_PC, cur); col += 3; }
    else { const char *p = s, *e = s + strlen(s); if (col + w + 3 > W) newl(); if (col > ind) addc(' ', C_TEXT, 0), col++; addc('[', C_SUB, cur); for (k = 0; k < w; k++) { int c = *p ? nextc(&p, e, 0) : '_'; addc(x->type == SECRET && c != '_' ? '*' : c, C_HI, cur); } addc(']', C_SUB, cur); col += w + 2; }
    space = 1; blank = 0; fg = of; cur = oc;
}
static int is(const char *n, const char *list) { char t[24]; snprintf(t, 24, " %s ", n); return strstr(list, t) != 0; }

static void render(int width) {
    const char *s = raw, *e = raw + rawn, *q; int latin = latin_, list[16], num[16], nl = 0, base = C_TEXT, i; char *v;
    W = width; clear(); refresh[0] = 0; refresh_s = -1; fg = C_TEXT; cur = pre = ind = blank = space = nw = 0; bullet = -1; title[0] = 0; newl(); blank = 1;
    if (!latin && rawhtml) { char *h = malloc(3000); snprintf(h, 3000, "%.2900s", raw); strlwr(h); if ((strstr(h, "charset=\"iso-8859-1") || strstr(h, "charset=iso-8859-1") || strstr(h, "charset=\"windows-1252") || strstr(h, "charset=windows-1252")) && !strstr(h, "charset=utf-8") && !strstr(h, "charset=\"utf-8")) latin = 1; free(h); }
    if (!rawhtml) { pre = 1; while (s < e) out(nextc(&s, e, latin)); flushw(); newl(); return; }
    while (s < e) {
        char n[20]; int close, k = 0; const char *a;
        if (*s == '&') { s++; k = entity(&s); if (k == 0xA0 && !pre) out(' '); else out(k); continue; }
        if (*s != '<') { out(nextc(&s, e, latin)); continue; }
        if (!strncmp(s, "<!--", 4)) { q = strstr(s + 4, "-->"); s = q ? q + 3 : e; continue; }
        if (s[1] == '!' || s[1] == '?') { q = strchr(s, '>'); s = q ? q + 1 : e; continue; }
        if (!isalpha((u8)s[1]) && s[1] != '/') { out(*s++); continue; }
        close = s[1] == '/'; a = s + 1 + close; while (k < 19 && isalnum((u8)*a)) n[k++] = tolower((u8)*a++); n[k] = 0;
        for (q = a, k = 0; q < e && (*q != '>' || k); q++) if (k) { if (*q == k) k = 0; } else if ((*q == '"' || *q == '\'') && q[-1] == '=') k = *q;       /* a > inside quotes does not end the tag */
        s = q < e ? q + 1 : e;
        if (!close && is(n, " script style svg template iframe object title textarea select ")) {
            char end[24]; const char *z = s; int l = sprintf(end, "</%s", n); while (z < e && (*z != '<' || strnicmp(z, end, l))) z++;
            if (!strcmp(n, "title")) { char *o = title; while (s < z && o < title + 150) { int c = nextc(&s, z, latin); if (c == '&') c = entity(&s); if (c == '\n' || c == '\r' || c == '\t') c = ' '; put8(&o, c); } *o = 0; }
            else if (!strcmp(n, "textarea")) { char *t = malloc(z - s + 1); memcpy(t, s, z - s); t[z - s] = 0; i = item(TEXT, 0, attr(a, q, "name"), t); field(i); }
            else if (!strcmp(n, "select")) { const char *o = s, *f = 0, *fe = 0, *w; char *val = 0, *nm = attr(a, q, "name"); for (; o < z; o++) if (!strnicmp(o, "<option", 7) && (w = strchr(o, '>')) && w < z) { char *sl = attr(o + 7, w, "selected"); if (!f || sl) { f = w + 1; fe = f; while (fe < z && *fe != '<') fe++; free(val); val = attr(o + 7, w, "value"); } if (sl) { free(sl); break; } }
                if (f) { fg = C_PC; outs("["); while (f < fe) out(nextc(&f, fe, latin)); outs("]"); fg = base; if (!val) { val = strdup(""); } item(HIDDEN, 0, nm, val); } else free(nm); }
            s = z; continue;
        }
        if (is(n, " p div section article header footer main nav aside table form fieldset figure figcaption address dl dt dd center tr caption details summary ")) {
            if (!strcmp(n, "p") || !strcmp(n, "table") || !strcmp(n, "form") || !strcmp(n, "section") || !strcmp(n, "article") || !strcmp(n, "header") || !strcmp(n, "footer") || !strcmp(n, "nav")) para(); else brk();
            if (!strcmp(n, "form") && !close && nf < 64) { char *m = attr(a, q, "method"); v = attr(a, q, "action"); fm[nf].action = v ? v : strdup(""); fm[nf++].post = m && !stricmp(m, "post"); free(m); }
            if (!strcmp(n, "dd") && !close) ind = 4, newl(); if (!strcmp(n, "dt") || (!strcmp(n, "dl") && close)) ind = nl * 3;
        } else if (n[0] == 'h' && n[1] >= '1' && n[1] <= '6' && !n[2]) { para(); fg = base = close ? C_TEXT : n[1] == '1' ? C_HI : C_INET; if (!close) { for (i = 1; i < n[1] - '0' + 1 && n[1] < '4'; i++) out('#'); out(' '); } }
        else if (!strcmp(n, "br")) { flushw(); newl(); }
        else if (!strcmp(n, "hr")) { brk(); for (i = 0; i < W - ind; i++) addc(0x2500, C_LINE, 0); col = W; newl(); }
        else if (!strcmp(n, "ul") || !strcmp(n, "ol")) { if (!nl) para(); else brk(); if (close) { if (nl) nl--; } else if (nl < 15) { list[nl] = n[0]; num[nl++] = 1; } ind = nl * 3; if (nl || close) newl(), nls -= nls > 1 && ls[nls - 2] == ls[nls - 1] - ind; }
        else if (!strcmp(n, "li") && !close) { ind = nl ? nl * 3 : 3; bullet = -1; brk(); if (col != ind) newl(); { int d = ind; char b[12]; if (nl && list[nl - 1] == 'o') sprintf(b, "%2d ", num[nl - 1]++); else strcpy(b, " \xe2\x80\xa2 "); if (col == d && nc >= 3 && nc - ls[nls - 1] >= 3) { const char *p = b, *pe = b + strlen(b); for (i = 0; i < 3 && *p; i++) { ce[nc - 3 + i].ch = nextc(&p, pe, 0); ce[nc - 3 + i].fg = C_SUB; } } } space = 0; blank = 0; bullet = nls; }
        else if (!strcmp(n, "td") || !strcmp(n, "th")) { flushw(); if (col > ind && !close) { addc(' ', C_TEXT, 0); col++; space = 1; } if (n[1] == 'h') fg = close ? base : C_HI; }
        else if (!strcmp(n, "pre")) { para(); pre = !close; fg = base = close ? C_TEXT : C_OK; }
        else if (!strcmp(n, "blockquote")) { para(); ind = close ? nl * 3 : ind + 4; newl(); }
        else if (is(n, " b strong em i th ")) { if (!cur) fg = close ? base : C_HI; }
        else if (is(n, " code kbd tt ")) { if (!cur) fg = close ? base : C_OK; }
        else if (!strcmp(n, "a")) { if (close) { cur = 0; fg = base; } else if ((v = attr(a, q, "href"))) { if (*v == '#' || !strnicmp(v, "javascript:", 11)) free(v); else { cur = item(LINK, v, 0, 0) + 1; fg = C_PC; } } }
        else if (!strcmp(n, "meta") && refresh_s < 0) {           /* <meta http-equiv="refresh" content="0; url=..."> */
            char *he = attr(a, q, "http-equiv"), *c = he && !stricmp(he, "refresh") ? attr(a, q, "content") : 0;
            if (c) { const char *u = c; refresh_s = atoi(c); while (*u && *u != ';' && *u != ',') u++; while (*u == ';' || *u == ',' || *u == ' ') u++;
                if (!strnicmp(u, "url", 3)) { u += 3; while (*u == ' ' || *u == '=') u++; }
                snprintf(refresh, sizeof refresh, "%s", *u == '\'' || *u == '"' ? u + 1 : u); { int l = (int)strlen(refresh); if (l && (refresh[l - 1] == '\'' || refresh[l - 1] == '"')) refresh[l - 1] = 0; }
                if (!refresh[0]) refresh_s = -1; }
            free(he); free(c);
        }
        else if (!strcmp(n, "img")) { v = attr(a, q, "alt"); if (v && *v) { int f = fg; if (!cur) fg = C_SUB; outs("["); outs(v); outs("]"); fg = f; } free(v); }
        else if (!strcmp(n, "input") || (!strcmp(n, "button") && !close)) {
            char *t = attr(a, q, "type"), *val = attr(a, q, "value"), *nm = attr(a, q, "name"), *ck = attr(a, q, "checked"); int ty = !strcmp(n, "button") ? SUBMIT : !t ? TEXT : !stricmp(t, "hidden") ? HIDDEN : !stricmp(t, "submit") || !stricmp(t, "image") ? SUBMIT : !stricmp(t, "password") ? SECRET : !stricmp(t, "checkbox") || !stricmp(t, "radio") ? CHECK : !stricmp(t, "button") || !stricmp(t, "reset") || !stricmp(t, "file") ? -1 : TEXT;
            if (!strcmp(n, "button") && t && !stricmp(t, "button")) ty = -1;
            if (ty == SUBMIT && (!val || !*val)) { free(val); val = strdup("Go"); } if (ty == CHECK && !val) val = strdup("on");
            if (ty < 0) free(val), free(nm); else { i = item(ty, 0, nm, val); it[i].on = ck != 0; if (ty != HIDDEN) field(i); } free(t); free(ck);
        }
    }
    flushw(); newl();
    { int j = 1, was = 0, c, z, em; for (i = 0; i < nls; i++) { z = i + 1 < nls ? ls[i + 1] : nc; for (em = 1, c = ls[i]; c < z; c++) if (ce[c].ch != ' ' || ce[c].item) em = 0; if (i && !(em && was)) ls[j++] = ls[i]; was = em; } nls = j; }   /* never more than one empty line */
    for (i = 0; i < ni; i++) it[i].line = -1; for (i = 0; i < nls; i++) { int c, z = i + 1 < nls ? ls[i + 1] : nc; for (c = ls[i]; c < z; c++) if (ce[c].item && it[ce[c].item - 1].line < 0) it[ce[c].item - 1].line = i; }
}


/* ---- the part Wren sees (class Html in the silden module) ---- */
#include "../vendor/wren/wren.h"
#define NUM(i) ((int)wrenGetSlotDouble(vm, i))
static void h_load(WrenVM *vm) {
    int n; const char *src = wrenGetSlotType(vm, 1) == WREN_TYPE_STRING ? wrenGetSlotBytes(vm, 1, &n) : (n = 0, "");
    free(raw); raw = malloc(n + 1); memcpy(raw, src, n); raw[n] = 0; rawn = n;
    rawhtml = wrenGetSlotBool(vm, 2); latin_ = 0; render(NUM(3) < 20 ? 20 : NUM(3) > 400 ? 400 : NUM(3));
    wrenSetSlotDouble(vm, 0, nls);
}
static void h_title(WrenVM *vm) { wrenSetSlotString(vm, 0, title); }
static void h_refresh(WrenVM *vm) {                                  /* [seconds, address] or null */
    if (refresh_s < 0) { wrenSetSlotNull(vm, 0); return; }
    wrenEnsureSlots(vm, 2); wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, refresh_s); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotString(vm, 1, refresh); wrenInsertInList(vm, 0, -1, 1);
}
static void h_lines(WrenVM *vm) { wrenSetSlotDouble(vm, 0, nls); }
static void h_items(WrenVM *vm) { wrenSetSlotDouble(vm, 0, ni); }
static void h_forms(WrenVM *vm) { wrenSetSlotDouble(vm, 0, nf); }
static int dx0, dy0, dtop, dh;                                       /* where the page was drawn last, for Html.at */
static void h_at(WrenVM *vm) {                                       /* the link or field at a screen cell, or -1 */
    int x = NUM(1) - dx0, y = NUM(2) - dy0, l = dtop + y, c, z, r = -1;
    if (x >= 0 && y >= 0 && y < dh && l < nls) { c = ls[l] + x; z = l + 1 < nls ? ls[l + 1] : nc; if (c < z) r = ce[c].item - 1; }
    wrenSetSlotDouble(vm, 0, r);
}
static void h_draw(WrenVM *vm) {
    int x0 = NUM(1), y0 = NUM(2), top = NUM(3), h = NUM(4), sel = NUM(5), y, i;
    dx0 = x0; dy0 = y0; dtop = top; dh = h;
    for (y = top > 0 ? -1 : 0; y <= h && top + y < nls; y++) { int c = ls[top + y], z = top + y + 1 < nls ? ls[top + y + 1] : nc; for (i = 0; c < z; c++, i++) { int on = ce[c].item && ce[c].item - 1 == sel; put(x0 + i, y0 + y, ce[c].ch, on ? C_BACK : ce[c].fg, on ? C_PC : C_BACK); } }
}
static const char *tname[] = { "link", "text", "secret", "hidden", "submit", "check" };
static void h_item(WrenVM *vm) {
    int i = NUM(1); Item *x;
    if (i < 0 || i >= ni) { wrenSetSlotNull(vm, 0); return; }
    x = &it[i]; wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0);
    wrenSetSlotString(vm, 2, tname[x->type]); wrenInsertInList(vm, 0, -1, 2); wrenSetSlotDouble(vm, 2, x->line); wrenInsertInList(vm, 0, -1, 2);
    wrenSetSlotDouble(vm, 2, x->form); wrenInsertInList(vm, 0, -1, 2); wrenSetSlotBool(vm, 2, x->on); wrenInsertInList(vm, 0, -1, 2);
    wrenSetSlotString(vm, 2, x->url ? x->url : ""); wrenInsertInList(vm, 0, -1, 2); wrenSetSlotString(vm, 2, x->name ? x->name : ""); wrenInsertInList(vm, 0, -1, 2);
    wrenSetSlotString(vm, 2, x->val ? x->val : ""); wrenInsertInList(vm, 0, -1, 2);
}
static void h_setvalue(WrenVM *vm) {
    int s = NUM(1), c, n = 0; const char *v = wrenGetSlotString(vm, 2), *p, *e;
    if (s < 0 || s >= ni) return;
    free(it[s].val); it[s].val = strdup(v); p = it[s].val; e = p + strlen(p);
    for (c = 0; c < nc; c++) if (ce[c].item == s + 1 && n++ && n < 32) ce[c].ch = !*p ? '_' : it[s].type == SECRET ? (nextc(&p, e, 0), '*') : nextc(&p, e, 0);
}
static void h_toggle(WrenVM *vm) { int s = NUM(1), c; if (s < 0 || s >= ni) return; it[s].on = !it[s].on; for (c = 0; c < nc; c++) if (ce[c].item == s + 1) { ce[c + 1].ch = it[s].on ? 'x' : ' '; break; } }
static void h_form(WrenVM *vm) { int f = NUM(1); if (f < 0 || f >= nf) { wrenSetSlotNull(vm, 0); return; } wrenEnsureSlots(vm, 3); wrenSetSlotNewList(vm, 0); wrenSetSlotString(vm, 2, fm[f].action); wrenInsertInList(vm, 0, -1, 2); wrenSetSlotBool(vm, 2, fm[f].post); wrenInsertInList(vm, 0, -1, 2); }
void html_api(WrenVM *vm, const char *sig, WrenForeignMethodFn *out) {
    static const struct { const char *s; WrenForeignMethodFn f; } t[] = { { "load(_,_,_)", h_load }, { "title", h_title }, { "lines", h_lines }, { "items", h_items }, { "draw(_,_,_,_,_)", h_draw },
        { "item(_)", h_item }, { "setValue(_,_)", h_setvalue }, { "toggle(_)", h_toggle }, { "forms", h_forms }, { "form(_)", h_form }, { "at(_,_)", h_at }, { "refresh", h_refresh }, { 0, 0 } };
    int i; for (i = 0; t[i].s; i++) if (!strcmp(t[i].s, sig)) *out = t[i].f;
}
