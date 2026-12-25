/* Editor tab: file browser, C highlighting, save-and-apply. */
#include "kernel.h"
static char **ln; static int nl, cl, cc, top, left, mod, focus = 1;    /* focus 0 = text, 1 = file list */
static char path[300], bdir[300] = "/src/live"; static Entry *be; static int bn = -1, bs, bt;
static int errline; static int al = -1, ac;                     /* al >= 0: highlighted from line al, byte ac to the cursor */
static struct { char *t; int l, c; } und[100]; static int nund; static int typing;
static char ask[40], ans[120]; static int asking, an, old; static char lastfind[120];
extern int prompt_again; int utf8_next(const char **s);

static void bload(const char *d) { char a[300]; abs_path(a, d); free(be); bn = list_dir(a, &be); if (bn < 0) bn = 0, be = 0; strcpy(bdir, a); bs = bt = 0; }
static char *join(size_t *n) { size_t k = 0; int i; char *p, *q; for (i = 0; i < nl; i++) k += strlen(ln[i]) + 1; q = p = malloc(k + 1); for (i = 0; i < nl; i++) { size_t l = strlen(ln[i]); memcpy(q, ln[i], l); q += l; if (i < nl - 1) *q++ = '\n'; } *q = 0; if (n) *n = q - p; return p; }
static void split(const char *t) {
    int cap = 256; const char *p = t;
    while (nl) free(ln[--nl]);
    free(ln); ln = malloc(cap * sizeof *ln);
    for (;;) { const char *e = strchr(p, '\n'); size_t k = e ? (size_t)(e - p) : strlen(p); if (nl == cap) ln = realloc(ln, (cap *= 2) * sizeof *ln); if (k && p[k - 1] == '\r') k--; ln[nl] = malloc(k + 1); memcpy(ln[nl], p, k); ln[nl++][k] = 0; if (!e) break; p = e + 1; }
}
static void save_undo(void) { if (nund == 100) { free(und[0].t); memmove(und, und + 1, 99 * sizeof *und); nund--; } und[nund].t = join(0); und[nund].l = cl; und[nund++].c = cc; }
int ed_modified(void) { return mod; }
int ed_open(const char *p) {
    char a[300], *t, *s; int i, n = 0; size_t len;
    abs_path(a, p);
    if (exists(a) == 2) { bload(a); focus = 1; return 1; }
    if (mod && strcmp(a, path)) { set_status(C_BAD, "%s has unsaved changes: Ctrl+S to save, Ctrl+Q to discard", path); return 0; }
    if (!(t = read_file(a, &len))) t = strdup("");
    else for (i = 0; i < (int)len; i++) if (!t[i]) n++;
    if (n) { free(t); set_status(C_BAD, "%s is not a text file", a); return 0; }
    split(t); free(t); while (nund) free(und[--nund].t);
    strcpy(path, a); cl = cc = top = left = mod = errline = 0; al = -1; focus = 0; typing = 0;
    if ((s = strrchr(a, '/'))) { if (s == a) s++; *s = 0; bload(a); for (i = 0; i < bn; i++) if (!stricmp(be[i].name, strrchr(path, '/') + 1)) bs = i; }
    return 1;
}
static int ends_(const char *s, const char *e) { int a = strlen(s), b = strlen(e); return a >= b && !stricmp(s + a - b, e); }
static int is_live(void) { return ((!strncmp(path, "/src/live/", 10) || is_builtin(path)) && (ends_(path, ".c") || ends_(path, ".wren"))) || (!strncmp(path, "/src/config/", 12) && ends_(path, ".wren")); }
static void goto_error(void) { if (cc_errline && !stricmp(cc_errfile, path)) { cl = cc_errline - 1; if (cl >= nl) cl = nl - 1; cc = 0; errline = cc_errline; } }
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

static int is_kw(const char *s, int n) {
    static const char *kc[] = { "if","else","for","while","do","return","break","continue","switch","case","default","static","const","struct","typedef","enum","union","sizeof","extern","goto","void","int","char","long","short","unsigned","signed","float","double","volatile","inline","u8","u16","u32","u64","i64","size_t","Rect","Key","Sys",0 };
    static const char *kw[] = { "class","construct","var","static","foreign","import","for","in","is","if","else","while","return","break","continue","this","super","null","true","false","as",0 };
    const char **k = ends_(path, ".wren") ? kw : kc;
    int i; for (i = 0; k[i]; i++) if ((int)strlen(k[i]) == n && !strncmp(k[i], s, n)) return 1; return 0;
}
static int disp(const char *s, int bytes) { int c = 0; const char *p = s; while (*p && p - s < bytes) { if (*p == '\t') { c = (c + 4) & ~3; p++; } else utf8_next(&p), c++; } return c; }
static int undisp(const char *s, int col) { int c = 0; const char *p = s; while (*p && c < col) { if (*p == '\t') { c = (c + 4) & ~3; p++; } else utf8_next(&p), c++; } return (int)(p - s); }

static int marked(void); static void part(int *l1, int *c1, int *l2, int *c2);
static Rect ev; static int ebw, etx, eh;                       /* where ed_draw put things, for the mouse */
void ed_draw(Rect v) {
    int bw = v.w > 100 ? 28 : v.w > 70 ? 20 : 0, i, y, h = v.h - 3, tx, tw, com = 0; char b[80];
    ev = v; ebw = bw; eh = h; etx = v.x + bw + 6;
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
    tx = v.x + bw + 6; tw = v.w - bw - 6;
    text(v.x, v.y + v.h - 1, C_SUB, C_BACK, T_HI " ^S" T_SUB " save+apply " T_HI "^R" T_SUB " run " T_HI "^F" T_SUB " find " T_HI "^G" T_SUB " line " T_HI "^Z" T_SUB " undo " T_HI "^C ^X ^V" T_SUB " copy cut paste " T_HI "^N" T_SUB " new " T_HI "^Q" T_SUB " discard " T_HI "Esc" T_SUB " files");
    for (i = 0; i < v.w; i++) put(v.x + i, v.y + h, 0x2500, C_LINE, C_BACK);
    if (asking) text(v.x + 1, v.y + h + 1, C_HI, C_BACK, "%s " "%s%s" T_TEXT "_", ask, old ? T_SUB : T_TEXT, ans);
    else if (path[0]) text(v.x + 1, v.y + h + 1, mod ? C_GW : C_TEXT, C_BACK, "%s%s   line %d/%d  col %d", path, mod ? " [changed]" : "", cl + 1, nl, disp(ln[cl], cc) + 1);
    if (!path[0]) { text(tx, v.y + 2, C_SUB, C_BACK, "Pick a file with the arrow keys and Enter."); text(tx, v.y + 4, C_TEXT, C_BACK, "/src/live     " T_SUB "changes apply the moment you save"); text(tx, v.y + 5, C_TEXT, C_BACK, "/src/config   " T_SUB "themes and first-start settings"); text(tx, v.y + 6, C_TEXT, C_BACK, "/src/kernel   " T_SUB "the OS itself: save, then type 'update'"); return; }
    if (cl < top) top = cl; if (cl >= top + h) top = cl - h + 1;
    { int c = disp(ln[cl], cc); if (c < left) left = c; if (c >= left + tw) left = c - tw + 1; }
    scroll_begin(rect(v.x + bw, v.y, v.w - bw, h), top, 0, nl > h ? nl - h : 0);
    for (i = top > 200 ? top - 200 : 0; i < top - 1; i++) { char *p = ln[i]; while (*p) { if (com) { if (p[0] == '*' && p[1] == '/') com = 0, p++; } else if (p[0] == '/' && p[1] == '*') com = 1, p++; else if (p[0] == '/' && p[1] == '/') break; p++; } }
    int l1 = 0, c1 = 0, l2 = 0, c2 = 0, sel = marked(); if (sel) part(&l1, &c1, &l2, &c2);
    for (y = top ? -1 : 0; y <= h && top + y < nl; y++) {
        const char *s = ln[top + y], *p = s; int c = 0, col = C_TEXT, str = 0, until = 0, slash = 0, n = top + y, prep = *s == '#', hl = 0;
        text(v.x + bw, v.y + y, n + 1 == errline ? C_BAD : n == cl ? C_HI : C_UNK, C_BACK, "%4d ", n + 1);
        while (*p) {
            int k = (int)(p - s), ch;
            if (k >= until) {
                col = prep ? C_GW : C_TEXT;
                if (com) { col = C_SUB; if (p[0] == '*' && p[1] == '/') com = 0, until = k + 2; }
                else if (slash) col = C_SUB;
                else if (str) { col = C_OK; if (*p == '\\' && p[1]) until = k + 2; else if (*p == str) str = 0; }
                else if (p[0] == '/' && p[1] == '/') slash = 1, col = C_SUB;
                else if (p[0] == '%' && p[1] == '(' && str) col = C_GW;
                else if (p[0] == '/' && p[1] == '*') com = 1, until = k + 2, col = C_SUB;
                else if (*p == '"' || *p == '\'') str = *p, col = C_OK;
                else if (isalnum((u8)*p) || *p == '_') { int q = 0; while (isalnum((u8)p[q]) || p[q] == '_') q++; if (isdigit((u8)*p)) col = C_PC; else if (is_kw(p, q)) col = C_HI; else if (p[q] == '(' || p[q] == ' ' && p[q + 1] == '{') col = C_INET; else if (isupper((u8)*p) && ends_(path, ".wren")) col = C_PC; until = k + q; }
            }
            { int h = 0; if (sel) h = (n > l1 || (n == l1 && k >= c1)) && (n < l2 || (n == l2 && k < c2)); hl = h; }
            ch = utf8_next(&p);
            if (ch == '\t') { c = (c + 4) & ~3; continue; }
            if (c >= left && c - left < tw) put(tx + c - left, v.y + y, ch, hl ? C_BACK : col, hl ? C_HI : n + 1 == errline ? C_INPUT : C_BACK);
            c++;
        }
        if (n == cl && !focus && !asking && cursor_shown()) { int x = disp(s, cc); const char *q = s + cc; put(tx + x - left, v.y + y, *q && *q != '\t' ? utf8_next(&q) : ' ', C_BACK, C_TEXT); }
    }
    scroll_end();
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
int ed_editing(void) { return path[0] && !focus; }
int ed_text_at(int x, int y) { return path[0] && !asking && y >= ev.y && y < ev.y + eh && x >= ev.x + ebw; }
char *ed_selected(void) { return path[0] && marked() ? part_text() : 0; }
static void find(const char *w) { int i, k; if (!*w) return; for (i = 0; i <= nl; i++) { char *s = ln[(cl + i) % nl], *q; int from = i == 0 ? cc + 1 : 0; if (from > (int)strlen(s)) continue; if ((q = strstr(s + from, w))) { k = (int)(q - s); cl = (cl + i) % nl; cc = k; return; } } set_status(C_GW, "'%s' not found", w); }
static void prompt(const char *q, const char *def) { strcpy(ask, q); strcpy(ans, def); an = strlen(ans); asking = 1; old = an > 0; }
static void answered(void) {
    asking = 0;
    if (!strcmp(ask, "Find:")) { strcpy(lastfind, ans); find(ans); }
    else if (!strcmp(ask, "Go to line:")) { cl = atoi(ans) - 1; if (cl < 0) cl = 0; if (cl >= nl) cl = nl - 1; cc = 0; }
    else if (!strcmp(ask, "New file:") && *ans) { char p[500]; snprintf(p, sizeof p, "%s/%s", bdir, ans); if (ed_open(p) && nl == 1 && !ln[0][0] && is_live()) { if (ends_(p, ".c")) { split("/* A live program in C: Ctrl+S compiles it and adds it as a command. */\n#include \"silden.h\"\n\nint main(int argc, char **argv) {\n    printf(T_OK \"Hello from live code!\" T_TEXT \"\\n\");\n    return 0;\n}\n"); cl = 4; } else { char t[600], nm[64], *d; snprintf(nm, 64, "%s", strrchr(p, '/') + 1); if ((d = strchr(nm, '.'))) *d = 0; snprintf(t, 600, "// Ctrl+S runs this file at once. It adds the command \"%s\".\nimport \"silden\" for Commands, Term, Color\n\nCommands.add(\"%s\", \"what it does\") {|args|\n  Term.print(Color.ink(Color.ok) + \"Hello from Wren!\" + Color.ink(Color.text))\n}\n", nm, nm); split(t); cl = 4; } mod = 1; } }
}
static void put_cursor(int x, int y) { int l = top + y - ev.y; if (l >= nl) l = nl - 1; if (l < 0) l = 0; cl = l; cc = x >= etx ? undisp(ln[cl], left + x - etx) : 0; typing = 0; }
static int ed_mouse(Key k) {
    int x = sys.mx, y = sys.my, i, wheel = k.key == K_WHEELUP ? -sys.lines : k.key == K_WHEELDOWN ? sys.lines : 0;
    if (asking) return 1;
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
        int c = disp(ln[cl], cc), most = nl - eh > 0 ? nl - eh : 0;
        top += wheel; if (top > most) top = most; if (top < 0) top = 0;
        if (cl < top) cl = top; if (cl >= top + eh) cl = top + eh - 1; if (cl >= nl) cl = nl - 1;
        cc = undisp(ln[cl], c); typing = 0; return 1;
    }
    if ((k.key == K_CLICK || k.key == K_DCLICK || k.key == K_HOLD) && ed_text_at(x, y)) {              /* put the cursor there; twice: the word */
        put_cursor(x, y); al = -1; focus = 0; if (k.key != K_CLICK) word_at(); return 1;
    }
    if (k.key == K_DRAG) {                                        /* highlight; at the edges the text moves on */
        if (al < 0) { put_cursor(sys.sx, sys.sy); al = cl; ac = cc; focus = 0; }
        if (y <= ev.y && top > 0) top--; else if (y >= ev.y + eh - 1 && top < nl - eh) top++;
        put_cursor(x < ev.x + ebw ? ev.x + ebw : x, y < ev.y ? ev.y : y >= ev.y + eh ? ev.y + eh - 1 : y); return 1;
    }
    return 1;
}
int ed_key(Key k) {
    int n, edit = 0; char *s;
    if (k.key == K_PASTE) {
        const char *p = clipboard();
        if (asking) { if (old) an = old = 0; for (; *p && *p != '\n' && an < 100; p++) if (*p >= 32 && *p < 127) ans[an++] = *p; ans[an] = 0; }
        else if (path[0] && *p) { focus = 0; paste(p); }
        return 1;
    }
    if (k.key >= K_CLICK) return ed_mouse(k);
    if (asking) { if (k.key == K_ESC) asking = 0; else if (k.ch == '\n') answered(); else if (k.ch == 8) { if (an) ans[--an] = 0; old = 0; } else if (k.ch >= 32 && k.ch < 127 && an < 100) { if (old) an = old = 0; ans[an++] = k.ch; ans[an] = 0; } return 1; }
    if (k.ctrl && k.ch == 'n') { prompt("New file:", ""); return 1; }
    if (focus) {
        if (k.key == K_UP) { if (bs > -1) bs--; } else if (k.key == K_DOWN) { if (bs < bn - 1) bs++; } else if (k.key == K_HOME) bs = -1; else if (k.key == K_END) bs = bn - 1;
        else if (k.key == K_ESC || k.key == K_RIGHT) { if (path[0]) focus = 0; }
        else if (k.ch == '\n') { char p[500]; snprintf(p, sizeof p, "%s/%s", bdir, bs < 0 ? ".." : be[bs].name); if (bs < 0 || be[bs].dir) { bload(p); } else ed_open(p); }
        else return 0;
        return 1;
    }
    if (k.key == K_ESC) { focus = 1; return 1; }
    if ((k.key >= K_UP && k.key <= K_END) || k.key == K_PGUP || k.key == K_PGDN) { if (!k.shift) al = -1; else if (al < 0) al = cl, ac = cc; }      /* Shift and the arrows highlight */
    if (marked() && !k.ctrl && !k.alt && (k.ch || k.key == K_DEL)) {  /* what is typed takes its place */
        save_undo(); part_delete(); typing = 1; if (k.ch == 8 || k.key == K_DEL) { typing = 0; return 1; }
    } else if (k.ch && !k.ctrl) al = -1;
    s = ln[cl]; n = strlen(s);
    if (k.ctrl) switch (k.ch) {
        case 's': do_save(); return 1;
        case 'r': do_run(); return 1;
        case 'f': prompt("Find:", lastfind); return 1;
        case 'g': prompt("Go to line:", ""); return 1;
        case 'q': { char p[300]; strcpy(p, path); mod = 0; path[0] = 0; ed_open(p); set_status(C_GW, "Changes discarded, file read again"); return 1; }
        case 'z': if (nund) { nund--; al = -1; split(und[nund].t); free(und[nund].t); cl = und[nund].l; cc = und[nund].c; mod = 1; typing = 0; if (cl >= nl) cl = nl - 1; } return 1;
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
        case K_UP: case K_DOWN: case K_PGUP: case K_PGDN: { int c = disp(s, cc), st = k.key == K_UP || k.key == K_DOWN ? 1 : sys.view.h - 4; cl += k.key == K_UP || k.key == K_PGUP ? -st : st; if (cl < 0) cl = 0; if (cl >= nl) cl = nl - 1; cc = undisp(ln[cl], c); typing = 0; return 1; }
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
    else if (k.ch == 9) { if (!typing) save_undo(); ins("    ", 4); edit = 1; }
    else if (k.ch >= 32 && !k.ctrl) { char u[4], *o = u; if (!typing || k.ch == ' ') save_undo(); if (k.ch < 0x80) *o++ = k.ch; else if (k.ch < 0x800) *o++ = 0xC0 | k.ch >> 6, *o++ = 0x80 | k.ch & 63; else *o++ = 0xE0 | k.ch >> 12, *o++ = 0x80 | k.ch >> 6 & 63, *o++ = 0x80 | k.ch & 63; ins(u, (int)(o - u)); edit = 1; typing = 1; }
    if (edit) mod = 1, errline = 0;
    return edit;
}

/* remember the open file, including unsaved changes, while the machine sleeps */
void ed_session(int save) {
    char *t, v[300]; size_t n;
    if (save) {
        char b[400]; int k = snprintf(b, sizeof b, "path=%s\nline=%d\ncol=%d\ntop=%d\nmod=%d\n", path, cl, cc, top, mod);
        if (mod) { t = join(&n); write_file("/silden/session.edit", t, n); free(t); }
        write_file("/silden/session.ed", b, k); return;
    }
    if (!(t = read_file("/silden/session.ed", 0))) return;
    if (cfg_get(t, "path", v, 300) && v[0] && ed_open(v)) {
        char x[20]; int m = cfg_get(t, "mod", x, 20) && atoi(x);
        if (m) { char *b = read_file("/silden/session.edit", 0); if (b) { split(b); free(b); mod = 1; } }
        if (cfg_get(t, "line", x, 20)) cl = atoi(x); if (cl >= nl) cl = nl - 1; if (cl < 0) cl = 0;
        if (cfg_get(t, "col", x, 20)) cc = atoi(x); if (cc > (int)strlen(ln[cl])) cc = strlen(ln[cl]);
        if (cfg_get(t, "top", x, 20)) top = atoi(x);
    }
    free(t); remove_path("/silden/session.ed"); remove_path("/silden/session.edit");
}
