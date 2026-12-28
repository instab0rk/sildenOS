/* Editor tab: a list of files, up to twelve open files, two or three of them side by side, colours for many languages, find and replace, save-and-apply. */
#include "kernel.h"
#include "../lang/lang.h"
typedef struct { char *t; int l, c; } Old;
typedef struct {                                                 /* an open file. al >= 0: highlighted from line al, byte ac to the cursor */
    char **f_ln, f_path[300]; int f_nl, f_cl, f_cc, f_top, f_left, f_mod, f_errline, f_al, f_ac, f_nund, f_nred, f_typing; Old f_und[100], f_red[100]; } Doc;
enum { MAXD = 12, MAXP = 3 };
static Doc *doc[MAXD], *pane[MAXP], *D; static int ndoc, npane, pcur;   /* pane[0..npane) are side by side; D is pane[pcur], where the keys go. The names below are its parts */
#define ln (D->f_ln)
#define path (D->f_path)
#define nl (D->f_nl)
#define cl (D->f_cl)
#define cc (D->f_cc)
#define top (D->f_top)
#define left (D->f_left)
#define mod (D->f_mod)
#define errline (D->f_errline)
#define al (D->f_al)
#define ac (D->f_ac)
#define nund (D->f_nund)
#define und (D->f_und)
#define nred (D->f_nred)
#define red (D->f_red)
#define typing (D->f_typing)
static int focus = 1;                                             /* 0 the text, 1 the list of files */
static char bdir[300] = "/src/live"; static Entry *be; static int bn = -1, bs, bt;
static char ask[40], ans[120]; static int asking, an, old; static char lastfind[120], lastwith[120]; static int from_l, from_c, changed_;      /* asking 2: "this one too?" */
extern int prompt_again; int utf8_next(const char **s);

static void bload(const char *d) { char a[300]; abs_path(a, d); free(be); bn = list_dir(a, &be); if (bn < 0) bn = 0, be = 0; strcpy(bdir, a); bs = bt = 0; }
static char *join(size_t *n) { size_t k = 0; int i; char *p, *q; for (i = 0; i < nl; i++) k += strlen(ln[i]) + 1; q = p = malloc(k + 1); for (i = 0; i < nl; i++) { size_t l = strlen(ln[i]); memcpy(q, ln[i], l); q += l; if (i < nl - 1) *q++ = '\n'; } *q = 0; if (n) *n = q - p; return p; }
static void split(const char *t) {
    int cap = 256; const char *p = t;
    while (nl) free(ln[--nl]);
    free(ln); ln = malloc(cap * sizeof *ln);
    for (;;) { const char *e = strchr(p, '\n'); size_t k = e ? (size_t)(e - p) : strlen(p); if (nl == cap) ln = realloc(ln, (cap *= 2) * sizeof *ln); if (k && p[k - 1] == '\r') k--; ln[nl] = malloc(k + 1); memcpy(ln[nl], p, k); ln[nl++][k] = 0; if (!e) break; p = e + 1; }
}
static void forget(Old *o, int *n) { while (*n) free(o[--*n].t); }
static void keep(Old *o, int *n) { if (*n == 100) { free(o[0].t); memmove(o, o + 1, 99 * sizeof *o); --*n; } o[*n].t = join(0); o[*n].l = cl; o[(*n)++].c = cc; }
static void save_undo(void) { forget(red, &nred); keep(und, &nund); }
static void step_back(Old *from, int *n, Old *to, int *m) { Old o; if (!*n) return; keep(to, m); o = from[--*n]; al = -1; split(o.t); free(o.t); cl = o.l; cc = o.c; mod = 1; typing = 0; errline = 0; if (cl >= nl) cl = nl - 1; if (cc > (int)strlen(ln[cl])) cc = (int)strlen(ln[cl]); }

/* ---- the open files ---- */
int ed_modified(void) { int i; for (i = 0; i < ndoc; i++) if (doc[i]->f_mod) return 1; return 0; }
static const char *name_of(const Doc *d) { const char *q = strrchr(d->f_path, '/'); return q ? q + 1 : d->f_path[0] ? d->f_path : "-"; }
static int shown_in(const Doc *d) { int i; for (i = 0; i < npane; i++) if (pane[i] == d) return i; return -1; }
static void show(Doc *d) { int i = shown_in(d); if (i >= 0) pcur = i; else pane[pcur] = d; D = pane[pcur]; }      /* in the pane that has it, or in this one */
static Doc *fresh(void) { Doc *d; if (ndoc == MAXD || !(d = calloc(1, sizeof *d))) return 0; d->f_al = -1; return doc[ndoc++] = d; }
static void ready(void) { if (!D) { D = pane[0] = fresh(); npane = 1; pcur = 0; split(""); } }
static void shut(Doc *d) {                                       /* closes it. Its pane gets another file, or goes away */
    int i, k; Doc *was = D, *n = 0; for (k = 0; k < ndoc && doc[k] != d; k++); if (k == ndoc) return;
    D = d; while (nl) free(ln[--nl]); free(ln); forget(und, &nund); forget(red, &nred); D = was; memmove(doc + k, doc + k + 1, (ndoc - k - 1) * sizeof *doc); ndoc--; free(d);
    if ((i = shown_in(d)) >= 0) {
        for (k = ndoc - 1; k >= 0 && !n; k--) if (shown_in(doc[k]) < 0) n = doc[k]; if (n) pane[i] = n; else { memmove(pane + i, pane + i + 1, (npane - i - 1) * sizeof *pane); npane--; if (pcur > i || pcur == npane) pcur--; }
        if (!npane) { D = 0; ready(); focus = 1; } else D = pane[pcur < 0 ? pcur = 0 : pcur];
    }
}
static void go_file(int d) { int i; for (i = 0; i < ndoc && doc[i] != D; i++); if (ndoc > 1) show(doc[(i + d + ndoc) % ndoc]), focus = 0; }
int ed_open(const char *p) {
    char a[300], *t, *s; int i, n = 0; size_t len; Doc *d = 0, *was;
    ready(); abs_path(a, p); asking = 0;
    if (exists(a) == 2) { bload(a); focus = 1; return 1; }
    for (i = 0; i < ndoc; i++) if (!stricmp(doc[i]->f_path, a)) d = doc[i];
    if (d && d->f_mod) { show(d); focus = 0; return 1; }          /* it is open already, with changes */
    if (!(t = read_file(a, &len))) t = strdup("");
    else for (i = 0; i < (int)len; i++) if (!t[i]) n++;
    if (n) { free(t); set_status(C_BAD, "%s is not a text file", a); return 0; }
    if (d) { show(d); s = join(0); n = !strcmp(s, t); free(s); if (n) { free(t); focus = 0; typing = 0; return 1; } }      /* the same: the cursor stays. Otherwise it is read again */
    else if (path[0]) {
        if (ndoc == MAXD) { was = 0; for (i = 0; i < ndoc && !was; i++) if (!doc[i]->f_mod && shown_in(doc[i]) < 0) was = doc[i]; if (!was) { free(t); set_status(C_BAD, "Twelve files are open and have changes: save or close one first"); return 0; } shut(was); }
        if (!(d = fresh())) { free(t); return 0; } show(d);
    }
    split(t); free(t); forget(und, &nund); forget(red, &nred);
    strcpy(path, a); cl = cc = top = left = mod = errline = 0; al = -1; focus = 0; typing = 0;
    if ((s = strrchr(a, '/'))) { if (s == a) s++; *s = 0; bload(a); for (i = 0; i < bn; i++) if (!stricmp(be[i].name, strrchr(path, '/') + 1)) bs = i; }
    return 1;
}
static void close_file(void) {
    if (!path[0]) return; if (mod && typing != 99) { typing = 99; set_status(C_GW, "%s has unsaved changes: Ctrl+S saves, Ctrl+W again closes it without them", name_of(D)); return; }
    shut(D);
}
static void beside(void) {                                      /* one more next to this one; after the last one possible, only this one again */
    int i, most = (sys.view.w - (sys.view.w > 100 ? 28 : 0)) / 50; Doc *n = 0; if (most > MAXP) most = MAXP; for (i = ndoc - 1; i >= 0 && !n; i--) if (shown_in(doc[i]) < 0) n = doc[i];
    if (ndoc < 2) { set_status(C_GW, "Open another file first: Esc goes to the list"); return; } if (npane < most && n) { pane[npane++] = n; return; }
    if (npane == 1) set_status(C_GW, "The screen is too narrow for two: a smaller text size helps"); pane[0] = D; npane = 1; pcur = 0;
}
static int ends_(const char *s, const char *e) { int a = strlen(s), b = strlen(e); return a >= b && !stricmp(s + a - b, e); }
static int is_live(void) { return ((!strncmp(path, "/src/live/", 10) || is_builtin(path)) && (ends_(path, ".c") || ends_(path, ".wren"))) || (!strncmp(path, "/src/config/", 12) && ends_(path, ".wren")); }
static void goto_error(void) { if (cc_errline && !stricmp(cc_errfile, path)) { cl = cc_errline - 1; if (cl >= nl) cl = nl - 1; cc = 0; errline = cc_errline; } }
int lang_of(const char *p); void builtin_init(void);
static void do_save(void) {
    size_t n; char *t; int saved;
    if (!path[0]) return;
    t = join(&n); saved = write_file(path, t, n); errline = 0; typing = 0;
    if (saved) mod = 0;
    if (is_live()) {
        int ok; char *o; size_t on; capture(0, 0); ok = cc_load(path, t); capture(&o, &on); free(o);
        if (ok) set_status(C_OK, !saved ? "Applied live (read-only disc: not saved)." : is_builtin(path) ? "Saved and applied live." : "Saved and applied live. Type 'build' to keep it as the next snapshot.");
        else { goto_error(); set_status(C_BAD, "%s line %d: %s  (the old version keeps running)", saved ? "Saved, but" : "Error,", cc_errline, cc_errline ? cc_errmsg : "it crashed or has no main()/init()"); }
    } else if (!saved) set_status(C_BAD, sys.readonly ? "Read-only disc: cannot save. Install to a disk or use a USB stick." : "Could not save %s", path);
    else if (is_builtin(path) && lang_of(path) >= 0) { char *e = strrchr(path, '/') + 1; builtin_init(); set_status(C_OK, "Saved. In the terminal it is the command %.*s", (int)(strrchr(e, '.') - e), e); }      /* a new one */
    else if (!strnicmp(path, "/home/programs/", 15)) { int program_saved(const char *), k; char *o; size_t on; capture(0, 0); k = program_saved(path); capture(&o, &on); free(o); if (k > 0) set_status(C_OK, "Saved, and the program was started again."); else if (k < 0) { goto_error(); set_status(C_BAD, "Saved, but %s line %d: %s  (the program has stopped)", cc_errfile, cc_errline, cc_errmsg); } else set_status(C_OK, "Saved %s", path); }
    else if (!strncmp(path, "/src/", 5)) set_status(C_OK, "Saved. Type 'build' in the terminal to make this into the next snapshot.");
    else set_status(C_OK, "Saved %s", path);
    free(t);
    if (saved) { if (!strncmp(path, "/src/", 5)) src_diff(0); { int k = bs, t = bt; bload(bdir); bs = k < bn ? k : bn - 1; bt = t; } }
}
static void do_run(void) {
    char *t, *a[1]; int live = is_live();
    if (!path[0]) return;
    t = join(0); a[0] = path; go_tab("TERMINAL"); redraw();
    printf("\n" T_SUB "> run %s" T_TEXT "\n", path); cc_run(path, t, 1, a); free(t); sys.view.w ? redraw() : 0;
    if (cc_errline) { go_tab("EDITOR"); goto_error(); set_status(C_BAD, "line %d: %s", cc_errline, cc_errmsg); }
    prompt_again = 1;
}

/* ---- colours ---- */
enum { L_NONE, L_C, L_WREN, L_JS, L_PY, L_SH, L_HTML, L_CSS, L_JSON, L_MD, L_CONF, L_LUA };
static const char *const lang_name[] = { "text", "C", "Wren", "JavaScript", "Python", "shell", "HTML", "CSS", "JSON", "Markdown", "settings", "Lua" };
static int lang(void) {
    static const struct { const char *e; int l; } x[] = { { ".c", L_C }, { ".h", L_C }, { ".cpp", L_C }, { ".rs", L_C }, { ".go", L_C }, { ".java", L_C }, { ".wren", L_WREN }, { ".js", L_JS }, { ".ts", L_JS }, { ".mjs", L_JS }, { ".py", L_PY }, { ".lua", L_LUA }, { ".sh", L_SH }, { ".html", L_HTML }, { ".htm", L_HTML }, { ".xml", L_HTML }, { ".svg", L_HTML }, { ".css", L_CSS }, { ".json", L_JSON }, { ".md", L_MD }, { ".cfg", L_CONF }, { ".conf", L_CONF }, { ".ini", L_CONF }, { ".toml", L_CONF }, { ".yml", L_CONF }, { ".yaml", L_CONF }, { ".lst", L_CONF } }; int i;
    for (i = 0; i < (int)(sizeof x / sizeof *x); i++) if (ends_(path, x[i].e)) return x[i].l; return nl && !strncmp(ln[0], "#!", 2) ? strstr(ln[0], "python") ? L_PY : L_SH : L_NONE;
}
/* words with a space on both sides */
static const char key_c[] = " if else for while do return break continue switch case default goto sizeof static const extern volatile inline typedef struct enum union class public private new delete fn let mut pub use mod impl match func package import ";
static const char type_c[] = " void int char long short unsigned signed float double bool auto u8 u16 u32 u64 i8 i16 i32 i64 size_t ssize_t uint8_t uint16_t uint32_t uint64_t int32_t int64_t FILE NULL true false ";
static const char key_w[] = " class construct var static foreign import for in is if else while return break continue as ", type_w[] = " this super null true false ";
static const char key_j[] = " var let const function return if else for while do break continue switch case default new delete typeof instanceof in of class extends import export from async await try catch finally throw yield static get set interface type ", type_j[] = " this super null undefined true false NaN string number boolean any void ";
static const char key_p[] = " def class return if elif else for while in is not and or import from as with try except finally raise lambda pass break continue yield global nonlocal assert del async await ", type_p[] = " self None True False int str list dict set tuple float bool bytes print len range open ";
static const char key_s[] = " if then else elif fi for while until do done case esac in function return exit local export set shift unset source ", type_s[] = " echo cd test read printf sudo rm cp mv mkdir cat grep sed ";
static const char key_l[] = " and break do else elseif end for function global goto if in local not or repeat return then until while ", type_l[] = " self nil true false string table math io os print pairs ipairs ";
static int among(const char *l, const char *w, int n) { const char *q = l; while (*q) { q++; if (!strncmp(q, w, n) && q[n] == ' ') return 1; while (*q && *q != ' ') q++; } return 0; }
static u8 *hue; static int nhue;                                  /* a colour for every byte of the line */
static int blank_to(const char *s) { int i = 0; while (s[i] == ' ' || s[i] == '\t') i++; return i; }
/* st: what goes on from the line before. 0 nothing, 1 a comment, 2 a string with ` or """, 3 with three ', 4 inside <...>, 5 a block of code in Markdown. Gives what goes on after it */
static int paint(const char *s, int L, int st) {
    int n = (int)strlen(s), i = 0, k, b = blank_to(s), pre = 0; const char *keys = L == L_WREN ? key_w : L == L_JS ? key_j : L == L_PY ? key_p : L == L_SH ? key_s : L == L_LUA ? key_l : key_c, *types = L == L_WREN ? type_w : L == L_JS ? type_j : L == L_PY ? type_p : L == L_SH ? type_s : L == L_LUA ? type_l : type_c;
    if (n >= nhue) { u8 *q = realloc(hue, n + 256); if (!q) return st; hue = q; nhue = n + 256; } memset(hue, C_TEXT, n + 1); if (L == L_NONE) return 0;
#define DYE(a, z, c) memset(hue + (a), (c), (z) - (a))
    if (L == L_MD) {
        if (!strncmp(s + b, "```", 3)) { DYE(0, n, C_SUB); return st == 5 ? 0 : 5; } if (st == 5) { DYE(0, n, C_STR); return 5; } if (s[b] == '#') { DYE(0, n, C_KEYW); return 0; } if (s[b] == '>') { DYE(0, n, C_SUB); return 0; }
        if ((s[b] == '-' || s[b] == '*' || s[b] == '+') && s[b + 1] == ' ') hue[b] = C_NUM, i = b + 1; for (; i < n; i++) { char c = s[i]; const char *z; int w = 1; if (c == '`' && (z = strchr(s + i + 1, '`'))) { k = (int)(z - s) + 1; DYE(i, k, C_STR); i = k - 1; } else if (c == '*' && s[i + 1] == '*' && (z = strstr(s + i + 2, "**"))) { k = (int)(z - s) + 2; DYE(i, k, C_HI); i = k - 1; } else if (c == '[' && (z = strstr(s + i, "](")) && (z = strchr(z, ')'))) { k = (int)(z - s) + 1; w = (int)(strstr(s + i, "](") - s) + 1; DYE(i, w, C_FUNC); DYE(w, k, C_SUB); i = k - 1; } } return 0;
    }
    if (L == L_CONF) { char *z; if (s[b] == '#' || s[b] == ';') { DYE(0, n, C_NOTE); return 0; } if (s[b] == '[') { DYE(0, n, C_KEYW); return 0; } z = strpbrk((char *)s, "=:"); if (z) { k = (int)(z - s); DYE(0, k, C_FUNC); hue[k] = C_OPS; i = k + 1; } }
    pre = L == L_C && s[b] == '#';
    while (i < n) {
        char c = s[i];
        if (st == 1) { const char *e = L == L_HTML ? "-->" : L == L_LUA ? "]]" : "*/", *z = strstr(s + i, e); k = z ? (int)(z - s) + (int)strlen(e) : n; DYE(i, k, C_NOTE); i = k; if (z) st = 0; continue; }
        if (st == 2 || st == 3) { const char *e = L == L_JS ? "`" : L == L_LUA ? "]]" : st == 2 ? "\"\"\"" : "'''", *z = strstr(s + i, e); k = z ? (int)(z - s) + (int)strlen(e) : n; DYE(i, k, C_STR); i = k; if (z) st = 0; continue; }
        if (L == L_HTML && !st) { if (!strncmp(s + i, "<!--", 4)) { st = 1; continue; } if (c == '&') { for (k = i + 1; isalnum((u8)s[k]) || s[k] == '#'; k++); if (s[k] == ';') { DYE(i, k + 1, C_NUM); i = k + 1; continue; } } if (c != '<') { i++; continue; } k = i + 1; if (s[k] == '/' || s[k] == '!' || s[k] == '?') k++; hue[i] = C_OPS; while (isalnum((u8)s[k]) || s[k] == '-' || s[k] == ':') k++; DYE(i + 1, k, C_KEYW); i = k; st = 4; continue; }
        if (st == 4) { if (c == '>') { hue[i++] = C_OPS; st = 0; } else if (c == '"' || c == '\'') { const char *z = strchr(s + i + 1, c); k = z ? (int)(z - s) + 1 : n; DYE(i, k, C_STR); i = k; } else { hue[i] = c == '=' || c == '/' ? C_OPS : C_FUNC; i++; } continue; }
        if ((L == L_C || L == L_WREN || L == L_JS) && c == '/' && s[i + 1] == '/') { DYE(i, n, C_NOTE); break; }
        if ((L == L_PY || L == L_CONF || L == L_SH) && c == '#' && (!i || s[i - 1] == ' ' || s[i - 1] == '\t' || L == L_PY)) { DYE(i, n, C_NOTE); break; }
        if ((L == L_C || L == L_WREN || L == L_JS || L == L_CSS) && c == '/' && s[i + 1] == '*') { DYE(i, i + 2, C_NOTE); i += 2; st = 1; continue; }
        if (L == L_LUA && c == '-' && s[i + 1] == '-') { if (s[i + 2] == '[' && s[i + 3] == '[') { DYE(i, i + 4, C_NOTE); i += 4; st = 1; continue; } DYE(i, n, C_NOTE); break; }
        if (L == L_LUA && c == '[' && s[i + 1] == '[') { DYE(i, i + 2, C_STR); i += 2; st = 2; continue; }
        if (L == L_JS && c == '`') { hue[i++] = C_STR; st = 2; continue; }
        if (L == L_PY && (c == '"' || c == '\'') && s[i + 1] == c && s[i + 2] == c) { DYE(i, i + 3, C_STR); i += 3; st = c == '"' ? 2 : 3; continue; }
        if (c == '"' || (c == '\'' && L != L_WREN)) {
            for (k = i + 1; s[k] && s[k] != c; k++) if (s[k] == '\\' && s[k + 1]) k++; if (s[k]) k++; DYE(i, k, C_STR);
            if (L == L_JSON) { int q = k; while (s[q] == ' ') q++; if (s[q] == ':') DYE(i, k, C_FUNC); }
            { int q, d; for (q = i; q < k; q++) if (s[q] == '\\' && s[q + 1]) { DYE(q, q + 2, C_NUM); q++; } else if (L == L_WREN && s[q] == '%' && s[q + 1] == '(') { for (d = 0; q < k; q++) { hue[q] = C_NUM; if (s[q] == '(') d++; else if (s[q] == ')' && !--d) break; } } } i = k; continue; }
        if (pre && (c == '<' && strstr(s, "include"))) { DYE(i, n, C_STR); break; } if (pre && c == '#') { for (k = i + 1; s[k] == ' ' || isalpha((u8)s[k]); k++) if (s[k] == ' ' && isalpha((u8)s[k - 1])) break; DYE(i, k, C_GW); i = k; continue; }
        if (L == L_SH && c == '$') { k = i + 1; if (s[k] == '{') { while (s[k] && s[k] != '}') k++; if (s[k]) k++; } else if (isalnum((u8)s[k]) || s[k] == '_') while (isalnum((u8)s[k]) || s[k] == '_') k++; else if (s[k]) k++; DYE(i, k, C_NUM); i = k; continue; }
        if (isdigit((u8)c) || (L == L_CSS && c == '#' && isalnum((u8)s[i + 1]))) { for (k = i + 1; isalnum((u8)s[k]) || s[k] == '.' || s[k] == '%'; k++); DYE(i, k, C_NUM); i = k; continue; }
        if (isalpha((u8)c) || c == '_' || (c & 0x80) || (L == L_PY && c == '@') || (L == L_CSS && (c == '@' || c == '-' || c == '.'))) {
            int up = 1, q; for (k = i + 1; isalnum((u8)s[k]) || s[k] == '_' || (s[k] & 0x80) || ((L == L_CSS || L == L_SH) && s[k] == '-'); k++); for (q = i; q < k; q++) if (islower((u8)s[q])) up = 0;
            if (L == L_CSS) { for (q = k; s[q] == ' '; q++); DYE(i, k, s[q] == ':' && !strchr(s + q, '{') ? C_FUNC : strchr(s, ':') && !strchr(s, '{') ? C_TEXT : C_KEYW); }
            else if (L == L_JSON || L == L_CONF) { if (among(" true false null on off yes no ", s + i, k - i)) DYE(i, k, C_TYPE); }
            else if (c == '@') DYE(i, k, C_GW); else if (among(keys, s + i, k - i)) DYE(i, k, C_KEYW); else if (among(types, s + i, k - i)) DYE(i, k, C_TYPE); else if (s[k] == '(' || (L == L_WREN && s[k] == ' ' && s[k + 1] == '{')) DYE(i, k, C_FUNC); else if (up && k - i > 1) DYE(i, k, C_NUM); else if (isupper((u8)c)) DYE(i, k, C_TYPE);
            i = k; continue; }
        if (c != ' ' && c != '\t') hue[i] = strchr("(){}[];,", c) ? C_SUB : C_OPS; i++;
    }
    return st == 2 && L != L_JS && L != L_PY && L != L_LUA ? 0 : st;
}
/* the bracket that belongs to the one beside the cursor */
static int partner(int *pl, int *pc, int *ql, int *qc) {
    static const char o[] = "([{", z[] = ")]}"; const char *s = ln[cl], *q; int l = cl, c = cc, d = 0, n = 0, dir; char a, b;
    if (!(s[c] && (strchr(o, s[c]) || strchr(z, s[c])))) { if (!c || !(strchr(o, s[c - 1]) || strchr(z, s[c - 1]))) return 0; c--; } a = s[c]; if ((q = strchr(o, a))) b = z[q - o], dir = 1; else b = o[strchr(z, a) - z], dir = -1; *pl = l; *pc = c;
    for (; l >= 0 && l < nl && n < 4000; l += dir, n++) { s = ln[l]; if (n) c = dir > 0 ? 0 : (int)strlen(s) - 1; for (; c >= 0 && s[c]; c += dir) { if (s[c] == a) d++; else if (s[c] == b && !--d) { *ql = l; *qc = c; return 1; } } } return 0;
}
static int disp(const char *s, int bytes) { int c = 0; const char *p = s; while (*p && p - s < bytes) { if (*p == '\t') { c = (c + 4) & ~3; p++; } else utf8_next(&p), c++; } return c; }
static int undisp(const char *s, int col) { int c = 0; const char *p = s; while (*p && c < col) { if (*p == '\t') { c = (c + 4) & ~3; p++; } else utf8_next(&p), c++; } return (int)(p - s); }


/* ---- finding: capital letters count only when there is one in what is looked for ---- */
static int same_at(const char *s, const char *w, int k, int any) { int i; for (i = 0; i < k; i++) if (s[i] != w[i] && !(any && s[i] && tolower((u8)s[i]) == (u8)w[i])) return 0; return 1; }
static int any_case(const char *w) { for (; *w; w++) if (isupper((u8)*w)) return 0; return 1; }
static int seek(const char *w, int l, int c, int dir, int *rl, int *rc) {      /* from line l, byte c on, around the end of the file */
    int i, k = (int)strlen(w), any = any_case(w); if (!k) return 0;
    for (i = 0; i <= nl; i++) { int at = ((l + dir * i) % nl + nl) % nl, n = (int)strlen(ln[at]) - k, x = i ? dir > 0 ? 0 : n : c; if (x > n && dir < 0) x = n; for (; x >= 0 && x <= n; x += dir) if (same_at(ln[at] + x, w, k, any)) { *rl = at; *rc = x; return 1; } } return 0;
}
static int count(const char *w, int *which) { int i, x, n = 0, k = (int)strlen(w), any = any_case(w), sl = al >= 0 ? al : cl, sc = al >= 0 ? ac : cc; *which = 0; if (k) for (i = 0; i < nl; i++) { int m = (int)strlen(ln[i]) - k; for (x = 0; x <= m; x++) if (same_at(ln[i] + x, w, k, any)) { n++; if (i == sl && x == sc) *which = n; x += k - 1; } } return n; }
static int find(const char *w, int l, int c, int dir) { if (!seek(w, l, c, dir, &l, &c)) return 0; al = cl = l; ac = c; cc = c + (int)strlen(w); typing = 0; return 1; }      /* it is highlighted then */

static Rect ev, pr[MAXP], tab_[MAXD]; static int ebw, eh, ntab;     /* where ed_draw put things, for the mouse. pr: the text of a pane with its line numbers */
enum { NUMW = 6 };

/* ---- Tab: the rest of a word ----
 * Words come from around the cursor first, then from the language, from what sildenOS offers programs, and from the other open files. After a "." only what can stand there.
 * One that fits is written at once; several are shown in a small list. Right after that, and wherever there is nothing to complete, Tab makes spaces. */
static const char tags_[] = " html head body title meta link style script div span section article header footer main nav aside table thead tbody tr td th caption form input button label select option textarea img video audio canvas svg iframe strong small code pre blockquote href src class charset width height placeholder onclick ";
static const char props_[] = " color background background-color border border-radius margin margin-top margin-bottom margin-left margin-right padding display position absolute relative fixed width height max-width min-height font-size font-family font-weight line-height text-align text-decoration flex grid gap justify-content align-items overflow opacity cursor transition transform box-shadow center none block inline solid ";
enum { MAXSUG = 200, SUGW = 48, SUGH = 8 };
static char sug[MAXSUG][SUGW]; static int nsug, sugi, sugt, suggest, sug_l, sug_c, sug_undo, past_l = -1, past_c; static Doc *sug_d, *past_d; static Rect sug_r;      /* suggest: the list is open for the word at line sug_l, byte sug_c. past: a Tab here makes spaces */
static int in_word(int c, int L) { return isalnum((u8)c) || c == '_' || (u8)c >= 0x80 || (c == '-' && (L == L_CSS || L == L_CONF)); }
static void offer(const char *w, int n, const char *pre, int k, int any) {
    int i; if (n <= k || n < 2 || n >= SUGW || nsug == MAXSUG || isdigit((u8)*w) || !same_at(w, pre, k, any)) return;
    for (i = 0; i < nsug; i++) if (!strncmp(sug[i], w, n) && !sug[i][n]) return; memcpy(sug[nsug], w, n); sug[nsug++][n] = 0;
}
static void offer_list(const char *l, const char *pre, int k, int any) { int n; while (*l) { while (*l == ' ') l++; for (n = 0; l[n] && l[n] != ' '; n++); offer(l, n, pre, k, any); l += n; } }
/* the words of a line; dot: only those after a "."; code: not what the last paint() found to be a note or a text */
static void offer_line(const char *s, int L, int dot, int code, const char *pre, int k, int any) {
    int i = 0, b; while (s[i]) { if (!in_word(s[i], L)) { i++; continue; } b = i; while (in_word(s[i], L)) i++; if (dot && !(b && (s[b - 1] == '.' || (b > 1 && s[b - 1] == '>' && s[b - 2] == '-')))) continue; if (code && (hue[b] == C_NOTE || hue[b] == C_STR)) continue; offer(s + b, i - b, pre, k, any); }
}
static const char *system_text(const char *name) {               /* a file of the interface for programs, read once */
    static struct { const char *name; char *t; } had[4]; int i; char p[200]; for (i = 0; i < 4 && had[i].name; i++) if (!strcmp(had[i].name, name)) return had[i].t; if (i == 4) return "";
    snprintf(p, sizeof p, "/system/snap/%s/src/kernel/%s", sys.snapshot, name); if (!(had[i].t = read_file(p, 0))) { snprintf(p, sizeof p, "/src/kernel/%s", name); if (!(had[i].t = read_file(p, 0))) had[i].t = strdup(""); } had[i].name = name; return had[i].t;
}
static void offer_header(const char *name, const char *pre, int k, int any) {
    const char *t = system_text(name), *e; int st = 0; char *l; for (; *t; t = *e ? e + 1 : e) { if (!(e = strchr(t, '\n'))) e = t + strlen(t); if (!(l = malloc(e - t + 1))) return; memcpy(l, t, e - t); l[e - t] = 0; st = paint(l, L_C, st); offer_line(l, L_C, 0, 1, pre, k, any); free(l); }
}
/* silden.wren. who 0: its classes; otherwise what this class can do. 0: there is no such class */
static int offer_wren(const char *who, int wn, const char *pre, int k, int any) {
    const char *t = system_text("silden.wren"), *p; int in_ = 0, seen = 0, n;
    for (; t; t = strchr(t, '\n'), t = t ? t + 1 : 0) {
        if (!strncmp(t, "class ", 6)) { p = t + 6; for (n = 0; in_word(p[n], L_WREN); n++); if (!who) offer(p, n, pre, k, any); in_ = who && n == wn && !strncmp(p, who, n); seen |= in_; continue; }
        if (!in_ || t[0] != ' ' || t[1] != ' ' || t[2] == ' ') continue; p = t + 2; if (!strncmp(p, "foreign ", 8)) p += 8; if (!strncmp(p, "static ", 7)) p += 7; if (!strncmp(p, "construct ", 10)) p += 10;
        for (n = 0; in_word(p[n], L_WREN); n++); if (n && p[n - 1] != '_') offer(p, n, pre, k, any);
    } return seen;
}
static void offer_api(const char *pre, int k, int any) { int i; for (i = 0; lang_api[i].name; i++) offer(lang_api[i].name, (int)strlen(lang_api[i].name), pre, k, any); }
/* what the word before the cursor can become; how many there are */
static int gather(void) {
    const char *s = ln[cl], *own; char pre[SUGW]; int L = lang(), b = cc, k, dot, any, on = 0, i, d, known = 0, uses = 0, script = L == L_PY || L == L_JS || L == L_LUA; Doc *me = D;
    nsug = 0; if (in_word(s[cc], L)) return 0; while (b && in_word(s[b - 1], L)) b--; if ((k = cc - b) >= SUGW - 1 || isdigit((u8)s[b])) return 0;
    dot = b && (s[b - 1] == '.' || (L == L_C && b > 1 && s[b - 1] == '>' && s[b - 2] == '-')); if (!k && !dot) return 0; memcpy(pre, s + b, k); pre[k] = 0; sug_l = cl; sug_c = b; sug_d = D;
    if (dot) { on = b - 1; while (on && in_word(s[on - 1], L)) on--; own = s + on; on = b - 1 - on; } else own = 0;
    for (any = 0; any <= (k && any_case(pre)); any++) {           /* first with the letters as they are, then with capitals too */
        if (dot && on) { if (L == L_WREN) known = offer_wren(own, on, pre, k, any); else if (script && on == 6 && !strncmp(own, "silden", 6)) known = 1, offer_api(pre, k, any); }
        if (known || !k) continue;
        for (d = 0; d < nl; d++) for (i = 0; i < 1 + (d > 0); i++) { int at = i ? cl + d : cl - d; if (at < 0 || at >= nl) continue; offer_line(ln[at], L, dot, 0, pre, k, any); if (!any && script && strstr(ln[at], "silden")) uses = 1; }
        if (!dot) {
            if (L == L_HTML) offer_list(tags_, pre, k, any); else if (L == L_CSS) offer_list(props_, pre, k, any);
            else if (L != L_NONE && L != L_MD && L != L_CONF && L != L_JSON) { offer_list(L == L_WREN ? key_w : L == L_JS ? key_j : L == L_PY ? key_p : L == L_SH ? key_s : L == L_LUA ? key_l : key_c, pre, k, any); offer_list(L == L_WREN ? type_w : L == L_JS ? type_j : L == L_PY ? type_p : L == L_SH ? type_s : L == L_LUA ? type_l : type_c, pre, k, any); }
            if (L == L_WREN) offer_wren(0, 0, pre, k, any); if (L == L_C && (ends_(path, ".c") || ends_(path, ".h"))) offer_header("silden.h", pre, k, any), offer_header("libc.h", pre, k, any);
            if (script) { offer("silden", 6, pre, k, any); if (uses) offer_api(pre, k, any); }
        }
        for (i = 0; i < ndoc; i++) { D = doc[i]; if (D != me && lang() == L) for (d = 0; d < nl; d++) offer_line(ln[d], L, dot, 0, pre, k, any); } D = me;
    } return nsug;
}
static int listed(void) { return suggest && sug_d == D && cl == sug_l && cc >= sug_c && !focus && !asking && nsug; }
static void draw_list(void) {
    Rect v = pr[pcur], r; int i, w = 0, n = nsug < SUGH ? nsug : SUGH, y = v.y + cl - top, under = v.y + v.h - y - 1; sug_r = rect(0, 0, 0, 0); if (!listed()) return;
    if (under < n + 2 && y - v.y > under) { if (n + 2 > y - v.y) n = y - v.y - 2; } else if (under < n + 2) n = under - 2; if (n < 1) return; for (i = 0; i < nsug; i++) { int x = disp(sug[i], SUGW); if (x > w) w = x; }
    r = rect(v.x + NUMW + disp(ln[cl], sug_c) - left - 2, under < n + 2 ? y - n - 2 : y + 1, w + 4, n + 2); if (r.x + r.w > v.x + v.w) r.x = v.x + v.w - r.w; if (r.x < v.x) r.x = v.x;
    if (sugi < sugt) sugt = sugi; if (sugi >= sugt + n) sugt = sugi - n + 1; fill(r, ' ', C_TEXT, C_BACK); box(r, C_LINE, C_BACK, "");
    for (i = 0; i < n; i++) { int on = sugt + i == sugi; fill(rect(r.x + 1, r.y + 1 + i, r.w - 2, 1), ' ', C_TEXT, on ? C_INPUT : C_BACK); text(r.x + 2, r.y + 1 + i, on ? C_HI : C_TEXT, on ? C_INPUT : C_BACK, "%s", sug[sugt + i]); }
    sug_r = rect(r.x + 1, r.y + 1, r.w - 2, n);
}

static int marked(void); static void part(int *l1, int *c1, int *l2, int *c2);
static void draw_text(Rect v, int here) {
    int y, i, h = v.h, tx = v.x + NUMW, tw = v.w - NUMW, L = lang(), st = 0, l1 = 0, c1 = 0, l2 = 0, c2 = 0, sel = marked(), bl = -1, bc = 0, el = -1, ec = 0, k = asking && here && (!strcmp(ask, "Find:") || !strcmp(ask, "Replace:")) ? an : 0, any = any_case(ans);
    if (cl < top) top = cl; if (cl >= top + h) top = cl - h + 1;
    { int c = disp(ln[cl], cc); if (c < left) left = c; if (c >= left + tw) left = c - tw + 1; }
    if (here && !focus && !partner(&bl, &bc, &el, &ec)) bl = el = -1; if (sel) part(&l1, &c1, &l2, &c2);
    if (here) scroll_begin(v, top, 0, nl > h ? nl - h : 0);
    for (i = top > 400 ? top - 400 : 0; i < top - 1; i++) st = paint(ln[i], L, st);
    for (y = here && top ? -1 : 0; y <= h - !here && top + y < nl; y++) {
        const char *s = ln[top + y], *p = s; int c = 0, n = top + y, hit = 0, line_bg = n + 1 == errline ? C_INPUT : n == cl && here && !focus ? C_NODE : C_BACK; if (!here && !y && top) st = paint(ln[top - 1], L, st); st = paint(s, L, st);
        text(v.x, v.y + y, n + 1 == errline ? C_BAD : n == cl && here ? C_HI : C_UNK, C_BACK, "%4d ", n + 1); if (line_bg != C_BACK) fill(rect(tx, v.y + y, tw, 1), ' ', C_TEXT, line_bg);
        while (*p) {
            int at = (int)(p - s), ch, fg = hue[at], bg = line_bg; if (c - left >= tw) break;
            if (k && same_at(p, ans, k, any)) hit = at + k; if (at < hit) bg = C_LINE, fg = C_HI;
            if ((n == bl && at == bc) || (n == el && at == ec)) bg = C_LINE, fg = C_HI;
            if (sel && (n > l1 || (n == l1 && at >= c1)) && (n < l2 || (n == l2 && at < c2))) bg = C_HI, fg = C_BACK;
            ch = utf8_next(&p);
            if (ch == '\t') { int e = (c + 4) & ~3; for (; c < e; c++) if (bg != line_bg && c >= left && c - left < tw) put(tx + c - left, v.y + y, ' ', fg, bg); continue; }
            if (c >= left) put(tx + c - left, v.y + y, ch, fg, bg);
            c++;
        }
        if (n == cl && here && !focus && !asking && cursor_shown()) { int x = disp(s, cc); const char *q = s + cc; put(tx + x - left, v.y + y, *q && *q != '\t' ? utf8_next(&q) : ' ', C_BACK, C_TEXT); }
    }
    if (here) scroll_end();
}
void ed_draw(Rect v) {
    int bw = v.w > 100 ? 28 : v.w > 70 ? 20 : 0, i, y, h = v.h - 3, x, w, y0; char b[80]; Doc *was; ready();
    if (bw && npane > 1 && (v.w - bw) / npane < 60) bw = 0; ev = v; ebw = bw; eh = h; ntab = 0;
    if (bn < 0) bload(bdir);
    fill(v, ' ', C_TEXT, C_BACK);
    if (bw) {
        if (bs < bt) bt = bs; if (bs >= bt + h - 1) bt = bs - h + 2;
        text(v.x + 1, v.y, C_PC, C_BACK, "%.*s", bw - 2, bdir);
        for (i = -1; i < bn && i - bt + 1 < h - 1; i++) {
            int on = i == bs, s = on && focus; y = v.y + 1 + i - bt + (bt == 0); if (i < bt && !(i == -1 && bt == 0)) continue;
            if (y >= v.y + h) break;
            snprintf(b, sizeof b, " %-.*s", bw - 4, i < 0 ? ".." : be[i].name); fill(rect(v.x, y, bw - 1, 1), ' ', C_TEXT, s ? C_INPUT : C_BACK);
            text(v.x, y, i < 0 || be[i].dir ? C_PC : on ? C_HI : C_TEXT, s ? C_INPUT : C_BACK, "%s%s", b, i < 0 || be[i].dir ? "/" : "");
        }
        for (y = 0; y < h; y++) put(v.x + bw - 1, v.y + y, 0x2502, C_LINE, C_BACK);
    }
    { static const char *const t[] = { "^S", "save", "^F", "find", "^H", "replace", "^G", "line", "^Z ^Y", "undo redo", "^C ^X ^V", "copy cut paste", "^/", "comment", "^N", "new", "^W", "close", "^B", "beside", "^R", "run", "Tab", "complete", "Esc", "files", 0 };
      for (x = v.x + 1, i = 0; t[i]; i += 2) { w = (int)(strlen(t[i]) + strlen(t[i + 1])) + 3; if (x + w > v.x + v.w) continue; text(x, v.y + v.h - 1, C_SUB, C_BACK, T_HI "%s " T_SUB "%s", t[i], t[i + 1]); x += w; } }
    for (i = 0; i < v.w; i++) put(v.x + i, v.y + h, 0x2500, C_LINE, C_BACK);
    if (asking == 2) text(v.x + 1, v.y + h + 1, C_HI, C_BACK, "Replace this one with " T_TEXT "%.40s" T_HI "?   Y yes   N the next one   A all the rest   Esc stops", lastwith);
    else if (asking) { x = text(v.x + 1, v.y + h + 1, C_HI, C_BACK, "%s " "%s%s" T_TEXT "_", ask, old ? T_SUB : T_TEXT, ans); if (!strcmp(ask, "Find:") && an) { int q, n = count(ans, &q); if (!n) text(x + 3, v.y + h + 1, C_GW, C_BACK, "not found"); else text(x + 3, v.y + h + 1, C_SUB, C_BACK, "%d of %d   \xe2\x86\x91\xe2\x86\x93 the others   Enter goes there", q, n); } }
    else if (listed()) text(v.x + 1, v.y + h + 1, C_SUB, C_BACK, "%d of %d   " T_HI "Tab" T_SUB " or " T_HI "Enter" T_SUB " writes it   " T_HI "\xe2\x86\x91\xe2\x86\x93" T_SUB " the others   " T_HI "Esc" T_SUB " closes the list, and Tab makes spaces", sugi + 1, nsug);
    else if (path[0]) text(v.x + 1, v.y + h + 1, mod ? C_GW : C_TEXT, C_BACK, "%s%s   line %d/%d  col %d   " T_SUB "%s", path, mod ? " [changed]" : "", cl + 1, nl, disp(ln[cl], cc) + 1, lang_name[lang()]);
    x = v.x + bw; y0 = v.y; w = v.w - bw;
    if (ndoc > 1) {                                                /* the open files */
        int q = x + 1, all = 0, room = w - 2, cut_; for (i = 0; i < ndoc; i++) all += (int)strlen(name_of(doc[i])) + 4; cut_ = all > room ? room / ndoc - 4 : 60; if (cut_ < 3) cut_ = 3;
        for (i = 0; i < ndoc && q + 5 < v.x + v.w; i++) { int on = doc[i] == D, k; k = snprintf(b, sizeof b, " %.*s%s ", cut_, name_of(doc[i]), doc[i]->f_mod ? "*" : ""); fill(rect(q, y0, k, 1), ' ', C_TEXT, on ? C_INPUT : C_BACK); text(q, y0, on ? C_HI : shown_in(doc[i]) >= 0 ? C_TEXT : C_SUB, on ? C_INPUT : C_BACK, "%s", b); tab_[ntab++] = rect(q, y0, k, 1); q += k + 1; } y0++;
    }
    if (!path[0]) { int tx = x + 6; text(tx, v.y + 2, C_SUB, C_BACK, "Pick a file with the arrow keys and Enter."); text(tx, v.y + 4, C_TEXT, C_BACK, "/src/live     " T_SUB "changes apply the moment you save"); text(tx, v.y + 5, C_TEXT, C_BACK, "/src/config   " T_SUB "themes and first-start settings"); text(tx, v.y + 6, C_TEXT, C_BACK, "/src/kernel   " T_SUB "the OS itself: save, then type 'build'"); return; }
    was = D; for (i = npane - 1; i >= 0; i--) { int a = x + w * i / npane, e = x + w * (i + 1) / npane; if (i == pcur) continue; pr[i] = rect(a + (i > 0), y0, e - a - (i > 0), v.y + h - y0); D = pane[i]; draw_text(pr[i], 0); } D = was;      /* the one with the cursor comes last: it scrolls smoothly */
    { int a = x + w * pcur / npane, e = x + w * (pcur + 1) / npane; pr[pcur] = rect(a + (pcur > 0), y0, e - a - (pcur > 0), v.y + h - y0); draw_text(pr[pcur], 1); }
    for (i = 1; i < npane; i++) for (y = y0; y < v.y + h; y++) put(x + w * i / npane, y, 0x2502, C_LINE, C_BACK);
    draw_list();
}
static void ins(const char *s, int n) { int l = strlen(ln[cl]); char *p = malloc(l + n + 1); memcpy(p, ln[cl], cc); memcpy(p + cc, s, n); strcpy(p + cc + n, ln[cl] + cc); free(ln[cl]); ln[cl] = p; cc += n; }
static void insline(int at, char *s) { ln = realloc(ln, (nl + 1) * sizeof *ln); memmove(ln + at + 1, ln + at, (nl - at) * sizeof *ln); ln[at] = s; nl++; }
static void delline(int at) { free(ln[at]); memmove(ln + at, ln + at + 1, (nl - at - 1) * sizeof *ln); nl--; if (!nl) insline(0, strdup("")); }
/* ---- the highlighted part ---- */
static void part(int *l1, int *c1, int *l2, int *c2) { int f = al < cl || (al == cl && ac <= cc); *l1 = f ? al : cl; *c1 = f ? ac : cc; *l2 = f ? cl : al; *c2 = f ? cc : ac; }
static int marked(void) { return al >= 0 && (al != cl || ac != cc); }
static char *part_text(void) {
    int a, b, c, d, i; size_t n = 1; char *t, *o; part(&a, &b, &c, &d); for (i = a; i <= c; i++) n += strlen(ln[i]) + 1;
    o = t = malloc(n); for (i = a; i <= c; i++) { int f = i == a ? b : 0, e = i == c ? d : (int)strlen(ln[i]); memcpy(o, ln[i] + f, e - f); o += e - f; if (i < c) *o++ = '\n'; } *o = 0; return t;
}
static void part_delete(void) {
    int a, b, c, d; char *t; if (!marked()) { al = -1; return; }
    part(&a, &b, &c, &d); t = malloc(b + strlen(ln[c] + d) + 1); memcpy(t, ln[a], b); strcpy(t + b, ln[c] + d);
    while (c > a) delline(c--); free(ln[a]); ln[a] = t; cl = a; cc = b; al = -1; mod = 1; errline = 0; typing = 0;
}
static void paste(const char *t) {                                /* at the cursor, in place of what is highlighted */
    save_undo(); part_delete();
    for (;;) { const char *e = strchr(t, '\n'); int n = e ? (int)(e - t) : (int)strlen(t); if (n && t[n - 1] == '\r') n--; ins(t, n); if (!e) break; insline(cl + 1, strdup(ln[cl] + cc)); ln[cl][cc] = 0; cl++; cc = 0; t = e + 1; }
    mod = 1; errline = 0; typing = 0;
}
static void word_at(void) { char *s = ln[cl]; int a = cc, b = cc; while (a && (isalnum((u8)s[a - 1]) || s[a - 1] == '_' || (s[a - 1] & 0x80))) a--; while (s[b] && (isalnum((u8)s[b]) || s[b] == '_' || (s[b] & 0x80))) b++; if (b > a) al = cl, ac = a, cc = b; }
/* the lines that are highlighted, or the one with the cursor */
static void lines(int *a, int *b) { int c, d; if (!marked()) { *a = *b = cl; return; } part(a, &c, b, &d); if (*b > *a && !d) --*b; }
static void set_line(int i, char *t) { free(ln[i]); ln[i] = t; }
static void fix_ends(void) { int n; if (cc > (n = (int)strlen(ln[cl]))) cc = n; if (al >= 0 && ac > (n = (int)strlen(ln[al]))) ac = n; mod = 1; errline = 0; typing = 0; }
static void indent(int d) {
    int a, b, i, k; save_undo(); lines(&a, &b);
    for (i = a; i <= b; i++) { char *s = ln[i], *t; if (d > 0) { if (!*s) continue; t = malloc(strlen(s) + 5); strcpy(t, "    "); strcat(t, s); k = 4; } else { for (k = 0; k < 4 && s[k] == ' '; k++); if (!k && s[0] == '\t') k = 1; if (!k) continue; t = strdup(s + k); k = -k; } set_line(i, t); if (cl == i && (cc || d > 0)) cc = cc + k > 0 ? cc + k : 0; if (al == i && ac) ac = ac + k > 0 ? ac + k : 0; } fix_ends();
}
static void comment(void) {                                      /* puts // or # in front of the lines, or takes it away when they all have it */
    int a, b, i, L = lang(), all = 1, in_ = 999, m; const char *w = L == L_C || L == L_WREN || L == L_JS ? "//" : L == L_PY || L == L_SH || L == L_CONF ? "#" : 0; if (!w) { set_status(C_GW, "There are no line comments in this kind of file"); return; } m = (int)strlen(w); lines(&a, &b);
    for (i = a; i <= b; i++) { int k = blank_to(ln[i]); if (!ln[i][k]) continue; if (k < in_) in_ = k; if (strncmp(ln[i] + k, w, m)) all = 0; } if (in_ == 999) return; save_undo();
    for (i = a; i <= b; i++) { char *s = ln[i], *t; int k = blank_to(s), x; if (!s[k]) continue; if (all) { x = m + (s[k + m] == ' '); t = malloc(strlen(s) + 1); memcpy(t, s, k); strcpy(t + k, s + k + x); if (cl == i && cc > k) cc = cc - x > k ? cc - x : k; if (al == i && ac > k) ac = ac - x > k ? ac - x : k; } else { x = m + 1; t = malloc(strlen(s) + x + 1); memcpy(t, s, in_); memcpy(t + in_, w, m); t[in_ + m] = ' '; strcpy(t + in_ + x, s + in_); if (cl == i && cc >= in_) cc += x; if (al == i && ac > in_) ac += x; } set_line(i, t); } fix_ends();
}
static void move_lines(int d) { int a, b, i; char *t; lines(&a, &b); if (d < 0 ? !a : b >= nl - 1) return; save_undo(); if (d < 0) { t = ln[a - 1]; for (i = a; i <= b; i++) ln[i - 1] = ln[i]; ln[b] = t; } else { t = ln[b + 1]; for (i = b; i >= a; i--) ln[i + 1] = ln[i]; ln[a] = t; } cl += d; if (al >= 0) al += d; fix_ends(); }
static void twice(void) { int a, b, i; lines(&a, &b); save_undo(); for (i = 0; i <= b - a; i++) insline(b + 1 + i, strdup(ln[a + i])); cl += b - a + 1; if (al >= 0) al += b - a + 1; fix_ends(); }
/* ---- replacing ---- */
static void put_there(const char *w, int k) { char *s = ln[cl], *t = malloc(strlen(s) - k + strlen(w) + 1); memcpy(t, s, cc); strcpy(t + cc, w); strcat(t, s + cc + k); set_line(cl, t); cc += (int)strlen(w); changed_++; mod = 1; errline = 0; }
static void replaced(void) { asking = 0; al = -1; set_status(changed_ ? C_OK : C_TEXT, changed_ == 1 ? "1 replaced. Ctrl+Z takes it back" : "%d replaced. Ctrl+Z takes it back", changed_); }
static int wrapped; static void next_one(void) { int l = cl, c = cc, wl = cl, wc = cc; if (!seek(lastfind, l, c, 1, &l, &c)) { replaced(); return; } if (l < wl || (l == wl && c < wc)) { if (wrapped) { replaced(); return; } wrapped = 1; } if (wrapped && (l > from_l || (l == from_l && c >= from_c))) { replaced(); return; } al = cl = l; ac = c; cc = c + (int)strlen(lastfind); asking = 2; }
static void begin_replace(void) { int l, c; changed_ = wrapped = 0; if (!seek(lastfind, cl, cc, 1, &l, &c)) { asking = 0; set_status(C_GW, "'%s' not found", lastfind); return; } from_l = cl; from_c = cc; save_undo(); next_one(); }
static void replace_key(Key k) {
    int c = k.ch < 128 ? tolower(k.ch) : 0, n = (int)strlen(lastfind), d; if (k.key == K_ESC) { replaced(); return; } if (k.key || k.ctrl) return;
    if (c == 'y') { cc = ac; al = -1; d = (int)strlen(lastwith) - n; put_there(lastwith, n); if (cl == from_l && ac < from_c) from_c += d; next_one(); } else if (c == 'n' || k.ch == '\n') { next_one(); }
    else if (c == 'a') { cc = ac; al = -1; for (;;) { d = (int)strlen(lastwith) - n; { int was = cc; put_there(lastwith, n); if (cl == from_l && was < from_c) from_c += d; } next_one(); if (asking != 2) break; cc = ac; al = -1; } }
}
int ed_editing(void) { return D && path[0] && !focus; }
static int pane_at(int x, int y) { int i; for (i = 0; D && path[0] && i < npane; i++) if (x >= pr[i].x && x < pr[i].x + pr[i].w && y >= pr[i].y && y < pr[i].y + pr[i].h) return i; return -1; }
int ed_text_at(int x, int y) { return D && path[0] && !asking && pane_at(x, y) >= 0; }
char *ed_selected(void) { return D && path[0] && marked() ? part_text() : 0; }
static void prompt(const char *q, const char *def) { strcpy(ask, q); snprintf(ans, 110, "%s", def); an = strlen(ans); asking = 1; old = an > 0; from_l = cl; from_c = cc; }
static void ask_find(const char *q) { char *t = marked() && al == cl ? part_text() : 0; if (t && al == cl && ac < cc) cc = ac; prompt(q, t && strlen(t) < 100 ? t : lastfind); free(t); if (t) al = -1; }
static void answered(void) {
    asking = 0;
    if (!strcmp(ask, "Find:")) { strcpy(lastfind, ans); if (*ans && (old ? !find(ans, cl, cc + 1, 1) : al < 0 && !find(ans, from_l, from_c, 1))) set_status(C_GW, "'%s' not found", ans); if (al >= 0 && marked()) { cc = ac; al = -1; } }
    else if (!strcmp(ask, "Replace:")) { if (!an) return; strcpy(lastfind, ans); al = -1; prompt("With:", lastwith); }
    else if (!strcmp(ask, "With:")) { strcpy(lastwith, ans); begin_replace(); }
    else if (!strcmp(ask, "Go to line:")) { cl = atoi(ans) - 1; if (cl < 0) cl = 0; if (cl >= nl) cl = nl - 1; cc = 0; }
    else if (!strcmp(ask, "New file:") && *ans) { char p[500]; snprintf(p, sizeof p, "%s/%s", bdir, ans); if (ed_open(p) && nl == 1 && !ln[0][0] && is_live()) { if (ends_(p, ".c")) { split("/* A live program in C: Ctrl+S compiles it and adds it as a command. */\n#include \"silden.h\"\n\nint main(int argc, char **argv) {\n    printf(T_OK \"Hello from live code!\" T_TEXT \"\\n\");\n    return 0;\n}\n"); cl = 4; } else { char t[600], nm[64], *d; snprintf(nm, 64, "%s", strrchr(p, '/') + 1); if ((d = strchr(nm, '.'))) *d = 0; snprintf(t, 600, "// Ctrl+S runs this file at once. It adds the command \"%s\".\nimport \"silden\" for Commands, Term, Color\n\nCommands.add(\"%s\", \"what it does\") {|args|\n  Term.print(Color.ink(Color.ok) + \"Hello from Wren!\" + Color.ink(Color.text))\n}\n", nm, nm); split(t); cl = 4; } mod = 1; } }
}
static void put_cursor(int x, int y) { Rect v = pr[pcur]; int l = top + y - v.y; if (l >= nl) l = nl - 1; if (l < 0) l = 0; cl = l; cc = x >= v.x + NUMW ? undisp(ln[cl], left + x - v.x - NUMW) : 0; typing = 0; }
static int ed_mouse(Key k) {
    int x = sys.mx, y = sys.my, i, wheel = k.key == K_WHEELUP ? -sys.lines : k.key == K_WHEELDOWN ? sys.lines : 0;
    if (asking) return 1;
    if (k.key == K_CLICK) for (i = 0; i < ntab; i++) if (y == tab_[i].y && x >= tab_[i].x && x < tab_[i].x + tab_[i].w && i < ndoc) { show(doc[i]); focus = 0; return 1; }
    if ((i = pane_at(x, y)) >= 0 && i != pcur && k.key != K_DRAG) { if (wheel) { Doc *was = D; int c; D = pane[i]; c = nl - pr[i].h > 0 ? nl - pr[i].h : 0; top += wheel; if (top > c) top = c; if (top < 0) top = 0; if (cl < top) cl = top; if (cl >= top + pr[i].h) cl = top + pr[i].h - 1; if (cl >= nl) cl = nl - 1; cc = 0; al = -1; D = was; return 1; } pcur = i; D = pane[i]; }
    if (ebw && x >= ev.x && x < ev.x + ebw - 1 && y > ev.y && y < ev.y + eh) {            /* the file list */
        if (wheel) { bs += wheel; if (bs < -1) bs = -1; if (bs > bn - 1) bs = bn - 1; focus = 1; return 1; }
        if (k.key != K_CLICK && k.key != K_DCLICK) return 1;
        i = y - ev.y - 1 + bt - (bt == 0);
        if (i < -1 || i >= bn || (i < bt && !(i == -1 && bt == 0))) return 1;
        bs = i; focus = 1;
        if (k.key == K_DCLICK) { Key e; memset(&e, 0, sizeof e); e.ch = '\n'; return ed_key(e); }   /* double click opens */
        return 1;
    }
    if (!path[0]) return 1;
    if (wheel) {                                                  /* scroll the text; the cursor stays on screen */
        int c = disp(ln[cl], cc), most = nl - pr[pcur].h > 0 ? nl - pr[pcur].h : 0;
        top += wheel; if (top > most) top = most; if (top < 0) top = 0;
        if (cl < top) cl = top; if (cl >= top + pr[pcur].h) cl = top + pr[pcur].h - 1; if (cl >= nl) cl = nl - 1;
        cc = undisp(ln[cl], c); typing = 0; return 1;
    }
    if ((k.key == K_CLICK || k.key == K_DCLICK || k.key == K_HOLD) && ed_text_at(x, y)) {              /* put the cursor there; twice: the word */
        put_cursor(x, y); al = -1; focus = 0; if (k.key != K_CLICK) word_at(); return 1;
    }
    if (k.key == K_DRAG) {                                        /* highlight; at the edges the text moves on */
        if (al < 0) { put_cursor(sys.sx, sys.sy); al = cl; ac = cc; focus = 0; }
        { Rect r = pr[pcur]; if (y <= r.y && top > 0) top--; else if (y >= r.y + r.h - 1 && top < nl - r.h) top++;
        put_cursor(x < r.x ? r.x : x, y < r.y ? r.y : y >= r.y + r.h ? r.y + r.h - 1 : y); return 1; }
    }
    return 1;
}
static void take(int i) {                                        /* writes word i in place of what is there of it */
    char *s = ln[cl], w[SUGW]; strcpy(w, sug[i]); suggest = 0; if (strlen(w) != (size_t)(cc - sug_c) || strncmp(s + sug_c, w, cc - sug_c)) { if (!sug_undo) save_undo(); memmove(s + sug_c, s + cc, strlen(s + cc) + 1); cc = sug_c; ins(w, (int)strlen(w)); mod = 1; errline = 0; } typing = 0; past_d = D; past_l = cl; past_c = cc;
}
static int complete(void) {                                      /* 0: nothing to complete, Tab makes spaces */
    int i, k; char w[SUGW]; if ((past_d == D && past_l == cl && past_c == cc) || !gather()) return 0; sug_undo = 0; if (nsug == 1) { take(0); return 1; }
    strcpy(w, sug[0]); for (i = 1; i < nsug; i++) { for (k = 0; w[k] && w[k] == sug[i][k]; k++); w[k] = 0; } while (*w && (sug[0][strlen(w)] & 0xC0) == 0x80) w[strlen(w) - 1] = 0;      /* what they all begin with */
    for (i = 1; i < nsug; i++) if (!strcmp(sug[i], w)) { memmove(sug[1], sug[0], i * SUGW); strcpy(sug[0], w); }      /* the shortest one is a word by itself: first */
    if ((int)strlen(w) > cc - sug_c) { char *s = ln[cl]; save_undo(); sug_undo = 1; memmove(s + sug_c, s + cc, strlen(s + cc) + 1); cc = sug_c; ins(w, (int)strlen(w)); mod = 1; errline = 0; typing = 0; } suggest = 1; sugi = sugt = 0; return 1;
}
static int ed_key_(Key k);
int ed_key(Key k) {
    int r, on; ready(); on = listed(); if (k.ch != 9) past_l = -1; if (!on) { suggest = 0; return ed_key_(k); }
    if (k.key == K_WHEELUP || k.key == K_WHEELDOWN || k.key == K_CLICK) { int in_ = sys.mx >= sug_r.x && sys.mx < sug_r.x + sug_r.w && sys.my >= sug_r.y && sys.my < sug_r.y + sug_r.h; if (in_ && k.key == K_CLICK) { take(sugt + sys.my - sug_r.y); return 1; } if (in_) k.key = k.key == K_WHEELUP ? K_UP : K_DOWN; }
    if (!k.ctrl && !k.alt && !k.shift) {
        if (k.key == K_UP || k.key == K_DOWN) { sugi = (sugi + (k.key == K_UP ? nsug - 1 : 1)) % nsug; return 1; } if (k.key == K_ESC) { suggest = 0; past_d = D; past_l = cl; past_c = cc; return 1; } if (k.ch == 9 || k.ch == '\n') { int whole = strlen(sug[sugi]) == (size_t)(cc - sug_c) && !strncmp(ln[cl] + sug_c, sug[sugi], cc - sug_c); take(sugi); return whole ? ed_key_(k) : 1; }      /* it stands there already: an ordinary Enter or Tab */
    }
    r = ed_key_(k); if (!k.ctrl && !k.alt && !k.key && (k.ch == 8 || k.ch > 32)) { int l = sug_l, c = sug_c; sugi = sugt = sug_undo = 0; suggest = cl == l && cc >= c && gather() && sug_c == c; } else if (k.key || k.ch) suggest = 0; return r;      /* more letters: fewer words */
}
static int ed_key_(Key k) {
    int n, edit = 0; char *s; ready();
    if (k.key == K_PASTE) {
        const char *p = clipboard();
        if (asking) { if (old) an = old = 0; for (; *p && *p != '\n' && an < 100; p++) if (*p >= 32 && *p < 127) ans[an++] = *p; ans[an] = 0; }
        else if (path[0] && *p) { focus = 0; paste(p); }
        return 1;
    }
    if (k.key >= K_CLICK) return ed_mouse(k);
    if (keys_change(1, &k)) return 1;
    if (asking == 2) { replace_key(k); return 1; }
    if (asking) {
        int seeks = !strcmp(ask, "Find:");
        if (k.key == K_ESC) { asking = 0; if (seeks && marked()) { cc = ac; al = -1; } } else if (seeks && an && (k.key == K_UP || k.key == K_DOWN)) { int c = al >= 0 ? ac : cc; old = 0; if (al >= 0 || k.key == K_DOWN) find(ans, cl, k.key == K_DOWN ? c + (al >= 0) : c - 1, k.key == K_DOWN ? 1 : -1); }
        else if (k.ch == '\n') answered();
        else if (!k.ctrl && (k.ch == 8 || k.ch >= 32) && an < 100) {
            if (k.ch == 8) { while (an && (ans[an - 1] & 0xC0) == 0x80) an--; if (an) an--; } else { if (old) an = 0; if (k.ch < 0x80) ans[an++] = k.ch; else if (k.ch < 0x800) ans[an++] = 0xC0 | k.ch >> 6, ans[an++] = 0x80 | (k.ch & 63); else ans[an++] = 0xE0 | k.ch >> 12, ans[an++] = 0x80 | (k.ch >> 6 & 63), ans[an++] = 0x80 | (k.ch & 63); } ans[an] = 0; old = 0;
            if (seeks) { al = -1; cl = from_l; cc = from_c; find(ans, from_l, from_c, 1); }
        }
        return 1;
    }
    if (k.ctrl && k.ch == 9) { go_file(k.shift ? -1 : 1); return 1; }
    if (k.alt && !k.ctrl && (k.key == K_LEFT || k.key == K_RIGHT)) { if (npane > 1) pcur = (pcur + (k.key == K_LEFT ? npane - 1 : 1)) % npane, D = pane[pcur], focus = 0; else go_file(k.key == K_LEFT ? -1 : 1); return 1; }
    if (k.ctrl && k.ch == 'w') { close_file(); return 1; }
    if (k.ctrl && k.ch == 'b') { beside(); return 1; }
    if (k.ctrl && k.ch == 'n') { prompt("New file:", ""); return 1; }
    if (focus) {
        if (k.key == K_UP) { if (bs > -1) bs--; } else if (k.key == K_DOWN) { if (bs < bn - 1) bs++; } else if (k.key == K_HOME) bs = -1; else if (k.key == K_END) bs = bn - 1;
        else if (k.key == K_ESC || k.key == K_RIGHT) { if (path[0]) focus = 0; }
        else if (k.ch == '\n') { char p[500]; snprintf(p, sizeof p, "%s/%s", bdir, bs < 0 ? ".." : be[bs].name); if (bs < 0 || be[bs].dir) { bload(p); } else ed_open(p); }
        else return 0;
        return 1;
    }
    if (k.key == K_ESC) { if (al >= 0 && marked()) al = -1; else focus = 1; return 1; }
    if (k.alt && !k.ctrl && (k.key == K_UP || k.key == K_DOWN)) { move_lines(k.key == K_UP ? -1 : 1); return 1; }
    if (k.ch == 9 && (k.shift || (marked() && al != cl))) { indent(k.shift ? -1 : 1); return 1; }
    if ((k.key >= K_UP && k.key <= K_END) || k.key == K_PGUP || k.key == K_PGDN) { if (!k.shift) al = -1; else if (al < 0) al = cl, ac = cc; }      /* Shift and the arrows highlight */
    if (marked() && !k.ctrl && !k.alt && (k.ch || k.key == K_DEL)) {  /* what is typed takes its place */
        save_undo(); part_delete(); typing = 1; if (k.ch == 8 || k.key == K_DEL) { typing = 0; return 1; }
    } else if (k.ch && !k.ctrl) al = -1;
    s = ln[cl]; n = strlen(s);
    if (k.ctrl) switch (k.ch) {
        case 's': do_save(); return 1;
        case 'r': do_run(); return 1;
        case 'f': ask_find("Find:"); return 1;
        case 'h': ask_find("Replace:"); return 1;
        case 'd': twice(); return 1;
        case '/': case '7': case '\'': comment(); return 1;
        case 'y': step_back(red, &nred, und, &nund); return 1;
        case 'g': prompt("Go to line:", ""); return 1;
        case 'q': { char p[300]; strcpy(p, path); mod = 0; split("\1"); ed_open(p); set_status(C_GW, "Changes discarded, file read again"); return 1; }
        case 'z': if (k.shift) step_back(red, &nred, und, &nund); else step_back(und, &nund, red, &nred); return 1;
        case 'a': al = 0; ac = 0; cl = nl - 1; cc = strlen(ln[cl]); return 1;
        case 'c': case 'x': case 'k':                              /* the highlighted part, or the whole line */
            if (marked()) { char *t = part_text(); set_clipboard(t); free(t); if (k.ch != 'c') { save_undo(); part_delete(); } }
            else { char *t = malloc(n + 2); strcpy(t, s); strcat(t, "\n"); set_clipboard(t); free(t); if (k.ch == 'c') { set_status(C_OK, "Copied the line. Ctrl+V pastes."); return 1; }
                   save_undo(); if (nl > 1) { delline(cl); if (cl >= nl) cl = nl - 1; } else ln[0][0] = 0; cc = 0; mod = 1; typing = 0; }
            al = -1; return 1;
        case 0: break;
        default: return 1;
    }
    switch (k.key) {
        case K_UP: case K_DOWN: case K_PGUP: case K_PGDN: { int c = disp(s, cc), st = k.key == K_UP || k.key == K_DOWN ? 1 : pr[pcur].h - 1; cl += k.key == K_UP || k.key == K_PGUP ? -st : st; if (cl < 0) cl = 0; if (cl >= nl) cl = nl - 1; cc = undisp(ln[cl], c); typing = 0; return 1; }
        case K_LEFT: if (k.ctrl) { int c0 = cc, l0 = cl; if (!cc && cl) { cl--; cc = strlen(ln[cl]); } s = ln[cl]; while (cc && !isalnum((u8)s[cc - 1]) && s[cc - 1] != '_') cc--; while (cc && (isalnum((u8)s[cc - 1]) || s[cc - 1] == '_')) cc--; if (cc == c0 && cl == l0 && cc) cc--; typing = 0; return 1; }
                     if (cc) { do cc--; while (cc && (s[cc] & 0xC0) == 0x80); } else if (cl) cc = strlen(ln[--cl]); typing = 0; return 1;
        case K_RIGHT: if (k.ctrl) { if (cc >= n && cl < nl - 1) { cl++; cc = 0; return 1; } while (cc < n && (isalnum((u8)s[cc]) || s[cc] == '_')) cc++; while (cc < n && !isalnum((u8)s[cc]) && s[cc] != '_') cc++; typing = 0; return 1; }
                      if (cc < n) { do cc++; while ((s[cc] & 0xC0) == 0x80); } else if (cl < nl - 1) cl++, cc = 0; typing = 0; return 1;
        case K_HOME: if (k.ctrl) cl = 0, cc = 0; else { int i = 0; while (s[i] == ' ' || s[i] == '\t') i++; cc = cc == i ? 0 : i; } typing = 0; return 1;
        case K_END: if (k.ctrl) cl = nl - 1; cc = strlen(ln[cl]); typing = 0; return 1;
        case K_DEL: save_undo(); if (cc < n) { int e = cc + 1; while ((s[e] & 0xC0) == 0x80) e++; memmove(s + cc, s + e, n - e + 1); } else if (cl < nl - 1) { char *t = malloc(n + strlen(ln[cl + 1]) + 1); strcpy(t, s); strcat(t, ln[cl + 1]); free(s); ln[cl] = t; delline(cl + 1); } mod = 1; typing = 0; return 1;
    }
    if (k.ch == '\n') { int i = 0; char ind[200]; save_undo(); while (i < cc && i < 190 && (s[i] == ' ' || s[i] == '\t')) ind[i] = s[i], i++; insline(cl + 1, strdup(s + cc)); ln[cl][cc] = 0; cl++; cc = 0; ins(ind, i); edit = 1; typing = 0; }
    else if (k.ch == 8) { save_undo(); if (cc) { int b = cc; do b--; while (b && (s[b] & 0xC0) == 0x80); memmove(s + b, s + cc, n - cc + 1); cc = b; } else if (cl) { int p = strlen(ln[cl - 1]); char *t = malloc(p + n + 1); strcpy(t, ln[cl - 1]); strcat(t, s); free(ln[cl - 1]); ln[cl - 1] = t; delline(cl); cl--; cc = p; } edit = 1; typing = 0; }
    else if (k.ch == 9 && !k.alt && complete()) return 1;
    else if (k.ch == 9) { if (!typing) save_undo(); ins("    ", 4); edit = 1; }
    else if (k.ch >= 32 && !k.ctrl) { char u[4], *o = u; if (!typing || k.ch == ' ') save_undo(); if (k.ch < 0x80) *o++ = k.ch; else if (k.ch < 0x800) *o++ = 0xC0 | k.ch >> 6, *o++ = 0x80 | k.ch & 63; else *o++ = 0xE0 | k.ch >> 12, *o++ = 0x80 | k.ch >> 6 & 63, *o++ = 0x80 | k.ch & 63; ins(u, (int)(o - u)); edit = 1; typing = 1; }
    if (edit) mod = 1, errline = 0;
    return edit;
}

/* remember the open files, including unsaved changes, while the machine sleeps */
void ed_session(int save) {
    char f[60], g[60], b[700], v[300], x[20], *t; size_t n; int i, k; Doc *was = D;
    if (save) {
        if (!D) return; k = 0; for (i = 0; i < ndoc; i++) { D = doc[i]; if (!path[0]) continue; sprintf(f, "/system/session.ed%d", k); sprintf(g, "/system/session.text%d", k++); n = snprintf(b, sizeof b, "path=%s\nline=%d\ncol=%d\ntop=%d\nmod=%d\nshown=%d\n", path, cl, cc, top, mod, shown_in(D) == pcur ? 9 : shown_in(D)); if (mod) { size_t m; t = join(&m); write_file(g, t, m); free(t); } write_file(f, b, n); } D = was; return;
    }
    { Doc *in_[MAXP] = { 0 }, *cur = 0; int np = 0;
      for (i = 0; i < MAXD; i++) {
        sprintf(f, "/system/session.ed%d", i); sprintf(g, "/system/session.text%d", i); if (!(t = read_file(f, 0))) break;
        if (cfg_get(t, "path", v, 300) && v[0] && ed_open(v)) {
            int m = cfg_get(t, "mod", x, 20) && atoi(x); if (m) { char *q = read_file(g, 0); if (q) { split(q); free(q); mod = 1; } }
            if (cfg_get(t, "line", x, 20)) cl = atoi(x); if (cl >= nl) cl = nl - 1; if (cl < 0) cl = 0; if (cfg_get(t, "col", x, 20)) cc = atoi(x); if (cc > (int)strlen(ln[cl])) cc = strlen(ln[cl]); if (cfg_get(t, "top", x, 20)) top = atoi(x);
            if (cfg_get(t, "shown", x, 20)) { k = atoi(x); if (k == 9) cur = D; else if (k >= 0 && np < MAXP - 1) in_[np++] = D; }
        }
        free(t); remove_path(f); remove_path(g);
      }
      if (cur) { npane = 1; pcur = 0; pane[0] = D = cur; for (i = 0; i < np; i++) pane[npane++] = in_[i]; } }
}
