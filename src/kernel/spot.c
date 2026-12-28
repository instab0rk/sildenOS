/* Start+Space: the search window. It lies on top of whatever is open and finds programs, the places of sildenOS (files, editor, Firefox ...) and files
 * and folders in /home and /src, by their names. The list of files is made in the background (a fiber) and is as new as the last time it was opened. */
#include "kernel.h"
#include "fiber.h"
extern int prompt_again; extern u32 term_out; int utf8_next(const char **s); void hotspot_clear(void); void scroll_off(void);
int program_names(char names[][64], int max, int running); int program_open(const char *name, int argc, char **argv); int is_program(void *o); int firefox_tab(void); void firefox_open(const char *what); int firefox_file(const char *path);
enum { PLACE, PROGRAM, BUILTIN, FILE_, MOST = 16 };
int spot_on; static char q[160]; static int sel, wide, rows0; static Rect win;
static char pn[60][64], bn[60][64]; static int npn, nbn; static u64 running;                    /* programs in /home/programs, those that run, and the small ones in built-in */
typedef struct { char **p; int n, cap; } List; static List files, fresh; static int busy; static u64 made;
static struct { int kind, rank; const char *name; int at; } hit[MOST]; static int nhit;

/* ---- the files: a folder ends with /, and the list is at the same time the list of folders still to be looked into ---- */
static void add(List *l, char *s) { if (l->n == l->cap) { char **p = realloc(l->p, (l->cap + 1024) * sizeof *p); if (!p) { free(s); return; } l->p = p; l->cap += 1024; } l->p[l->n++] = s; }
static void drop(List *l) { while (l->n) free(l->p[--l->n]); }
static void look(void *a) {
    int i, k, n; u64 t = ticks_ms(); Entry *e; drop(&fresh); add(&fresh, strdup("/home/")); add(&fresh, strdup("/src/"));
    for (i = 0; i < fresh.n && fresh.n < 40000; i++) {
        char d[600]; int l = strlen(fresh.p[i]); if (fresh.p[i][l - 1] != '/' || l > 400) continue; snprintf(d, sizeof d, "%.*s", l - 1, fresh.p[i]); if ((n = list_dir(d, &e)) < 0) continue;
        for (k = 0; k < n; k++) { char *s = malloc(l + strlen(e[k].name) + 2); if (s) sprintf(s, "%s%s%s", fresh.p[i], e[k].name, e[k].dir ? "/" : ""), add(&fresh, s); } free(e);
        if (fib_on() && ticks_ms() - t >= 4) { fib_yield(); t = ticks_ms(); }
    }
    { List o = files; files = fresh; fresh = o; } drop(&fresh); made = ticks_ms(); busy = 0;
}
static void died(void *a) { busy = 0; }
static void look_again(void) { Fib *f; if (busy || (made && ticks_ms() - made < 3000)) return; busy = 1; f = sys.safemode ? 0 : fib_go(look, 0); if (f) fib_dead(f, died); else look(0); }
static int same(const char *a, const char *b) { return !stricmp(a, b); }
static void open_window(void) {
    static char r[60][64]; Entry *e; int i, k, n; spot_on = 1; q[0] = 0; sel = 0; npn = program_names(pn, 60, 0); n = program_names(r, 60, 1); running = 0; nbn = 0;
    for (i = 0; i < npn; i++) for (k = 0; k < n; k++) if (same(pn[i], r[k])) running |= 1ull << i;
    if ((n = list_dir("/home/programs/built-in", &e)) >= 0) { for (i = 0; i < n && nbn < 60; i++) { char *d = strrchr(e[i].name, '.'); if (!d || e[i].dir || strlen(e[i].name) > 60 || (!same(d, ".wren") && !same(d, ".c"))) continue; *d = 0; strcpy(bn[nbn++], e[i].name); } free(e); }
    look_again();
}

/* ---- finding ---- */
static int low(const u8 *s, int i) { int c = s[i]; return c >= 'A' && c <= 'Z' ? c + 32 : i && s[i - 1] == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97 ? c + 32 : c; }      /* also the letters of Norwegian */
static int find(const char *s, int n, const char *w, int k) { int i, j; for (i = 0; i + k <= n; i++) { for (j = 0; j < k && low((u8 *)s, i + j) == low((u8 *)w, j); j++); if (j == k) return i; } return -1; }
/* how well all the words of q fit; less is better, -1 not at all. name: the part that counts most, path: all of it */
static int fits(const char *name, int n, const char *path) {
    const char *p = q; int worst = 0, words = 0;
    for (;;) {
        int k = 0, i, r; while (*p == ' ') p++; if (!*p) break; while (p[k] && p[k] != ' ') k++;
        i = find(name, n, p, k); if (i < 0) { if (!path || find(path, strlen(path), p, k) < 0) return -1; r = 4; }
        else r = !i ? k == n ? 0 : 1 : strchr(" _-.", name[i - 1]) ? 2 : 3;
        if (r > worst) worst = r; words++; p += k;
    }
    return words > 1 && !worst ? 1 : worst;
}
static void put_in(int kind, int rank, const char *name, int at) { int i; if (nhit == MOST && hit[MOST - 1].rank <= rank) return; if (nhit < MOST) nhit++; for (i = nhit - 1; i && hit[i - 1].rank > rank; i--) hit[i] = hit[i - 1]; hit[i].kind = kind; hit[i].rank = rank; hit[i].name = name; hit[i].at = at; }
static const char *place_name(int i) { return !strcmp(sys.tabs[i].name, "WEB") ? firefox_tab() ? "FIREFOX" : "SILDENWEB" : !strcmp(sys.tabs[i].name, "TERMINAL") ? "TERMINALS" : sys.tabs[i].name; }
static void search(void) {
    int i, r, ask = q[strspn(q, " ")] != 0; nhit = 0;
    for (i = 0; i < npn; i++) if ((r = fits(pn[i], strlen(pn[i]), 0)) >= 0) put_in(PROGRAM, r * 10, pn[i], i);
    for (i = 0; i < sys.ntabs; i++) { const char *n = place_name(i); if (sys.tabs[i].owner && is_program(sys.tabs[i].owner)) continue; { int o = fits(sys.tabs[i].name, strlen(sys.tabs[i].name), 0); r = fits(n, strlen(n), 0); if (r < 0 || (o >= 0 && o < r)) r = o; } if (r >= 0) put_in(PLACE, r * 10 + 1, n, i); }
    if ((r = fits("SETTINGS", 8, 0)) >= 0) put_in(PLACE, r * 10 + 1, "SETTINGS", -1);
    if (ask) { static const char *const w[] = { "POWER OFF", "SLEEP", "RESTART", "LOCK" }; for (i = 0; i < 4; i++) if ((r = fits(w[i], strlen(w[i]), 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, w[i], -2); if ((r = fits("SCREENSHOT", 10, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "SCREENSHOT", -3); if ((r = fits("DRAW ON THE SCREEN", 18, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "DRAW ON THE SCREEN", -8); if ((r = fits("QUICK SETTINGS", 14, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "QUICK SETTINGS", -4); if ((r = fits("CALENDAR", 8, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "CALENDAR", -5); if ((r = fits("SCREENS AND MONITOR", 19, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "SCREENS AND MONITOR", -7); if ((r = fits("BLUETOOTH", 9, 0)) >= 0 && r < 3) put_in(PLACE, r * 10 + 3, "BLUETOOTH", -6); }
    for (i = 0; i < nbn; i++) if ((r = fits(bn[i], strlen(bn[i]), 0)) >= 0) put_in(BUILTIN, r * 10 + 2, bn[i], i);
    if (ask) for (i = 2; i < files.n; i++) {                       /* the first two are /home and /src themselves */
        const char *p = files.p[i]; int n = strlen(p), e = n - (p[n - 1] == '/'), s = e, deep = 0, k; while (s && p[s - 1] != '/') s--; if ((r = fits(p + s, e - s, p)) < 0) continue;
        for (k = 1; k < s; k++) deep += p[k] == '/'; put_in(FILE_, r * 10 + 14 + (p[1] == 's' ? 3 : 0) + (deep > 5 ? 5 : deep), p, s);      /* your own files before those of the system, and those that lie deep last */
    }
    if (sel >= nhit) sel = nhit ? nhit - 1 : 0;
}

/* ---- opening ---- */
void spot_command(const char *c, int show) { u32 o = term_out; if (show) { go_tab("TERMINAL"); redraw(); printf("\n" T_SUB "> %s" T_TEXT "\n", c); } run_command(c); if (term_out != o) prompt_again = 1; }
static int kind_of(const char *p) {                                /* 1 for the browser, 2 text, 0 something else */
    static const char *web[] = { ".html", ".htm", ".pdf", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".avif", ".mp4", ".webm", ".mp3", ".ogg", ".opus", ".wav", ".flac", 0 }; const char *d = strrchr(p, '.'); char b[2048]; u64 n = sizeof b, i; EFI_FILE *f;
    for (i = 0; d && web[i]; i++) if (same(d, web[i]) && (i < 2 || firefox_tab())) return 1;
    if (!(f = file_open(p, 0))) return 0; if (EFI_ERR(f->Read(f, &n, b))) n = 0; f->Close(f); for (i = 0; i < n; i++) if (!b[i]) return 0; return 2;
}
static void folder(const char *p, int n) { char c[640]; snprintf(c, sizeof c, "%s \"%.*s\"", sys.safemode ? "cd" : "files", n > 1 ? n : 1, p); spot_command(c, sys.safemode); }
void open_path(const char *p) {                                    /* a file, with what fits: the browser, the editor or the file manager in its folder */
    int k; const char *s = strrchr(p, '/'), *d = strrchr(p, '.'); if (exists(p) != 1) { made = 0; set_status(C_GW, "%s is no longer there", p); return; } if (d && (same(d, ".mp3") || same(d, ".wav")) && audio_file(p)) { set_status(C_OK, "Plays %s", s ? s + 1 : p); return; } k = kind_of(p);
    if (k == 1) { if (firefox_tab() ? firefox_file(p) : 1) { if (!firefox_tab()) { char c[640]; snprintf(c, sizeof c, "web \"%s\"", p); spot_command(c, 0); } return; } k = 0; }
    if (k == 2) open_in_editor(p); else folder(p, s ? (int)(s - p) : 0);
}
static void open_hit(int i) {
    char p[600], *a[2]; int at, n; if (i < 0 || i >= nhit) return; spot_on = 0; at = hit[i].at; snprintf(p, sizeof p, "%s", hit[i].name); klog("search: opens %s\n", p);
    if (hit[i].kind == PLACE) { void settings_open(int); if (at == -4) quick_open(); else if (at == -5) cal_open(); else if (at == -6) bt_window(); else if (at == -7) mon_window(); else if (at == -8) spot_command("draw", 0); else if (at == -3) spot_command("screenshot area", 0); else if (at == -2) power_window(); else if (at < 0) settings_open(-1); else if (!strcmp(sys.tabs[at].name, "WEB")) firefox_open(0); else { void snap_refresh(void); sys.tab = at; snap_refresh(); } return; }
    if (hit[i].kind == PROGRAM) { u32 o = term_out; a[0] = p; a[1] = 0; program_open(p, 1, a); if (term_out != o) prompt_again = 1; return; }
    if (hit[i].kind == BUILTIN) { spot_command(p, 1); return; }
    n = strlen(p); if (p[n - 1] == '/') { p[n - 1] = 0; if (exists(p) == 2) { folder(p, n - 1); return; } }
    else { open_path(p); return; }
    made = 0; set_status(C_GW, "%s is no longer there", p);
}

/* ---- drawing ---- */
static const char *cut(const char *s, int n, char *o, int cap) { const char *e = s; while (*e && n-- > 0 && e - s < cap - 4) utf8_next(&e); memcpy(o, s, e - s); o[e - s] = 0; return o; }
static int width(const char *s) { int n = 0; while (*s) utf8_next(&s), n++; return n; }
void spot_draw(void) {                                             /* at the end of redraw() */
    int i, x, y, w, room; char t[600], u[600]; if (!spot_on) return; hotspot_clear(); scroll_off(); search();
    w = sys.cols < 96 ? sys.cols - 6 : 90; room = sys.rows - 9; if (room > MOST) room = MOST; rows0 = nhit < room ? nhit : room; if (sel >= rows0) sel = rows0 ? rows0 - 1 : 0;
    win = rect((sys.cols - w) / 2, sys.rows > 36 ? sys.rows / 5 : 2, w, (rows0 ? rows0 : 1) + 6); fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "SEARCH"); x = win.x + 2; y = win.y + 1; wide = w - 4;
    { const char *s = q; int n = width(q); while (n > wide - 4) utf8_next(&s), n--; i = text(x, y, C_HI, C_NODE, "> %s", s); if (!q[0]) text(x + 3, y, C_SUB, C_NODE, "programs and files"); if (cursor_shown()) put(i, y, 0x2588, C_HI, C_NODE); }
    for (i = 1; i < w - 1; i++) put(win.x + i, y + 1, 0x2500, C_LINE, C_NODE);
    for (i = 0; i < rows0; i++) {
        int on = i == sel, bg = on ? C_INPUT : C_NODE, yy = y + 2 + i, k = hit[i].kind, n; const char *s = hit[i].name; char note[600];
        if (k == FILE_) { n = strlen(s); snprintf(t, sizeof t, "%s", s + hit[i].at); snprintf(note, sizeof note, "%.*s", hit[i].at > 1 ? hit[i].at - 1 : 1, s); }
        else { snprintf(t, sizeof t, "%s", s); if (k == PLACE && hit[i].at < 0) strcpy(note, hit[i].at == -2 ? "Start+P" : hit[i].at == -6 ? "Start+K" : "in SYSTEM"); else if (k == PLACE) snprintf(note, sizeof note, "F%d", hit[i].at + 1); else strcpy(note, k == BUILTIN ? "small program" : running >> hit[i].at & 1 ? "program, running" : "program"); }
        fill(rect(win.x + 1, yy, w - 2, 1), ' ', C_TEXT, bg); n = width(note); if (n > wide / 2) { const char *c = note; while (n > wide / 2 - 3) utf8_next(&c), n--; snprintf(u, sizeof u, "...%s", c); strcpy(note, u); n = width(note); }
        text(x, yy, on ? C_HI : k == FILE_ && s[strlen(s) - 1] == '/' ? C_PC : k == FILE_ ? C_TEXT : C_GW, bg, "%s%s", on ? "> " : "  ", cut(t, wide - n - 4, u, sizeof u)); text(x + wide - n, yy, C_SUB, bg, "%s", note);
    }
    if (!rows0) text(x + 2, y + 2, C_SUB, C_NODE, busy ? "Looking ..." : "Nothing has that name");
    text(x, win.y + win.h - 2, C_SUB, C_NODE, "%s", busy && q[0] ? "Enter opens  \xe2\x86\x91\xe2\x86\x93 choose  Esc closes     still going through the folders ..." : "Enter opens  \xe2\x86\x91\xe2\x86\x93 choose  Esc closes");
}

/* ---- keys: before anything else gets them. 1: done with it ---- */
int spot_key(Key k) {
    int n = strlen(q);
    if (k.key == K_SEARCH || ((k.logo || k.ctrl) && !k.alt && k.ch == ' ')) { if (spot_on) spot_on = 0; else open_window(); return 1; }
    if (!spot_on) return 0;
    if (k.key == K_F12 || k.key == K_ZOOMIN || k.key == K_ZOOMOUT) return 0;
    if (k.logo || (k.key >= K_F1 && k.key <= K_F11)) { spot_on = 0; return 0; }      /* that key goes somewhere else */
    if (k.key == K_CLICK) { int i = sys.my - win.y - 3, in = sys.mx >= win.x && sys.mx < win.x + win.w && sys.my >= win.y && sys.my < win.y + win.h; if (!in) spot_on = 0; else if (i >= 0 && i < rows0) open_hit(i); return 1; }
    if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { spot_on = 0; return 1; }
    if (k.key == K_UP || k.key == K_WHEELUP) { if (sel) sel--; return 1; }
    if (k.key == K_DOWN || k.key == K_WHEELDOWN || k.ch == 9) { if (sel < rows0 - 1) sel++; return 1; }
    if (k.ch == '\n') { search(); open_hit(sel); return 1; }
    if (k.ctrl && k.ch == 'u') q[0] = 0, sel = 0;
    else if (k.ch == 8) { while (n && (q[n - 1] & 0xC0) == 0x80) n--; if (n) n--; q[n] = 0; sel = 0; }
    else if (k.ch >= 32 && !k.ctrl && !k.alt && n < (int)sizeof q - 4) { int c = k.ch; if (c < 0x80) q[n++] = c; else if (c < 0x800) q[n++] = 0xC0 | c >> 6, q[n++] = 0x80 | (c & 63); else q[n++] = 0xE0 | c >> 12, q[n++] = 0x80 | (c >> 6 & 63), q[n++] = 0x80 | (c & 63); q[n] = 0; sel = 0; }
    return 1;
}
