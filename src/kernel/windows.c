/* Windows that lie on top of whatever is open: the menus of the top bar, power, quick settings, the calendar, the search, Bluetooth, the screens. What they
 * look like and do is written in Wren, in /src/live. Here is what they need from the kernel: which one is open, who gets the keys, and what they ask for.
 * A Wren machine cannot be entered twice, so the commands that a window gives wait until it is done with its key: later(). */
#include "kernel.h"
#include "fiber.h"
#include "../vendor/wren/wren.h"
typedef WrenForeignMethodFn Fn; int utf8_next(const char **s); void hotspot_only_bar(int all); int hotspot_at(int x, int y); void scroll_off(void); extern int prompt_again; extern u32 term_out; int firefox_tab(void); void firefox_open(const char *what); int firefox_file(const char *path);
#define NUM(i) (wrenGetSlotType(vm, i) == WREN_TYPE_NUM ? (int)wrenGetSlotDouble(vm, i) : 0)
#define STR(i) (wrenGetSlotType(vm, i) == WREN_TYPE_STRING ? wrenGetSlotString(vm, i) : "")
static void list(WrenVM *vm) { wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0); }
static void num(WrenVM *vm, double d) { wrenSetSlotDouble(vm, 1, d); wrenInsertInList(vm, 0, -1, 1); }
static void str(WrenVM *vm, const char *s) { wrenSetSlotString(vm, 1, s ? s : ""); wrenInsertInList(vm, 0, -1, 1); }
static void yes(WrenVM *vm, int b) { wrenSetSlotBool(vm, 1, b != 0); wrenInsertInList(vm, 0, -1, 1); }

/* ---- all windows, for Alt+Tab (switch.wren) ---- */
int switch_open(void) { return tray_on == 4 && !strcmp(win_name(), "switch"); }
int tiles_window(int n, int *id, char *name, int cap, int *screen, int *space, int *how, Rect *r, u32 *used);
static void v_all(WrenVM *vm) {
    char n[80]; int i, id, sc, sp, how, k; Rect r; u32 u; wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0);
    for (i = 0; tiles_window(i, &id, n, sizeof n, &sc, &sp, &how, &r, &u); i++) { double d[9] = { id, sc, sp, how, r.x, r.y, r.w, r.h, u }; wrenSetSlotNewList(vm, 1); wrenSetSlotString(vm, 2, n); wrenInsertInList(vm, 1, -1, 2); for (k = 0; k < 9; k++) wrenSetSlotDouble(vm, 2, d[k]), wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); }
}

/* ---- the lights in the case ---- */
int rgb_state(char *o, int n), rgb_zone(int i, const char **name, const char **effect, u32 *color, int *speed, int *bright, int *count, int *by, int *parts), rgb_theme(void), rgb_walk(int *at);
static void l_state(WrenVM *vm) { char b[120]; int s = rgb_state(b, sizeof b); list(vm); num(vm, s); str(vm, b); } static void l_keys(WrenVM *vm) { int rgb_keyboard(void); wrenSetSlotDouble(vm, 0, rgb_keyboard()); } static void l_theme(WrenVM *vm) { wrenSetSlotBool(vm, 0, rgb_theme()); } static void l_walk(WrenVM *vm) { int at, k = rgb_walk(&at); list(vm); num(vm, k < 0 ? 0 : k); num(vm, at); }
static void l_zones(WrenVM *vm) {
    const char *n, *e; u32 c; int i, k, v[4], by, p[15]; char h[8]; wrenEnsureSlots(vm, 4); wrenSetSlotNewList(vm, 0);
    for (i = 0; rgb_zone(i, &n, &e, &c, &v[0], &v[1], &v[2], &by, p); i++) { wrenSetSlotNewList(vm, 1); snprintf(h, sizeof h, "%06x", c); wrenSetSlotString(vm, 2, n); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, e); wrenInsertInList(vm, 1, -1, 2); wrenSetSlotString(vm, 2, h); wrenInsertInList(vm, 1, -1, 2); v[3] = by; for (k = 0; k < 4; k++) wrenSetSlotDouble(vm, 2, v[k]), wrenInsertInList(vm, 1, -1, 2); wrenSetSlotNewList(vm, 2); for (k = 0; k < 15 && p[k]; k++) wrenSetSlotDouble(vm, 3, p[k]), wrenInsertInList(vm, 2, -1, 3); wrenInsertInList(vm, 1, -1, 2); wrenInsertInList(vm, 0, -1, 1); }
}

/* ---- which window ---- */
const char *win_name(void); int tray_on;                                                        /* 3 the frame of a screenshot (shot.c), 4 a window from Wren */
static struct { char name[16]; void *ref; int again; } win[24]; static int nwin, cur, fresh, part_; static char arg_[80], shut[16]; static u64 opened, drawn;
static int find(const char *n) { int i; for (i = 0; i < nwin; i++) if (!strcmp(win[i].name, n)) return i; return -1; }
const char *win_name(void) { return tray_on == 4 ? win[cur].name : ""; }
int win_open(const char *name, const char *arg) {
    int i = find(name); if (i < 0) { set_status(C_GW, !strcmp(name, "power") ? "Type poweroff or reboot" : sys.safemode || sys.installer ? "That is not there in this start of sildenOS" : "That window is not loaded: look in /src/live", name); return 0; }
    cur = i; tray_on = 4; part_ = 0; opened = ticks_ms(); snprintf(arg_, sizeof arg_, "%s", arg ? arg : ""); fresh = wren_busy(win[i].ref); if (!fresh && !wren_open(win[i].ref, arg_)) tray_on = 0; return tray_on == 4;
}
/* for a key: the same one again closes it */
void win_toggle(const char *name) { if (!strcmp(shut, name)) return; if (!strcmp(win_name(), name)) tray_on = 0; else win_open(name, 0); }
static void *old; void win_forget(void *owner) { int i, j; if (old && wren_owner(old) == owner) free(old), old = 0; char was[16]; strcpy(was, win_name()); for (i = j = 0; i < nwin; i++) if (wren_owner(win[i].ref) != owner) win[j++] = win[i]; nwin = j; if (was[0]) { if ((i = find(was)) < 0) tray_on = 0; else cur = i; } system_forget(owner); }
static void broken(void) { set_status(C_BAD, "The window %s stopped after an error", win[cur].name); tray_on = 0; invalidate(); }      /* whatever it was doing to the screens: all of it is drawn anew */
void tray_draw(void) {                                             /* at the end of redraw() */
    int r; if (!tray_on) return; scroll_off(); if (tray_on != 4) { hotspot_only_bar(0); return; } hotspot_only_bar(!strcmp(win_name(), "power")); drawn = ticks_ms();
    if (fresh && !wren_busy(win[cur].ref)) { fresh = 0; if (!wren_open(win[cur].ref, arg_)) { broken(); return; } } r = wren_draw(win[cur].ref, rect(0, 0, sys.cols, sys.rows)); if (!r) broken();
}
void spot_command(const char *c, int show);
static int bar_open(int key) {
    static const char *const part[] = { "power", "network", "load", "heat", "battery", "clock", "quick", "bluetooth", "firefox", "steam", "discord", "sharing", "bar" }; const char *n = part[key - K_POWER]; int ok = key == K_POWER || key == K_BARQUICK || key == K_BARBT ? win_open(n, "") : win_open("menu", n); if (ok) part_ = key; return 1;
}
/* before anything else gets the key. 1: done with it */
int tray_key(Key k) {
    int i, r, right = k.key == K_RCLICK; shut[0] = 0; if (k.key == K_RCLICK && strcmp(win_name(), "power") && (i = hotspot_at(sys.mx, sys.my)) >= K_POWER) k.key = i;      /* the right button does the same as the left one */
    if (!right && k.key >= K_APPWEB && k.key <= K_APPDISCORD) { void firefox_open(const char *what); tray_on = 0; if (k.key == K_APPWEB) firefox_open(0); else spot_command(k.key == K_APPSTEAM ? "steam" : "discord", 0); return 1; }      /* the icon of a program: its window; the right button: a menu */
    if (k.key >= K_POWER && k.key <= K_BAR) { if (tray_on && part_ == k.key) { if (ticks_ms() - opened > 450) tray_on = 0; return 1; } return bar_open(k.key); }      /* a double click does not close it again */
    if (!tray_on) return 0; if (tray_on != 4) return 1; if (k.key == K_F12 || k.key == K_ZOOMIN || k.key == K_ZOOMOUT) return 0;
    if (k.logo || k.key == K_SEARCH || (k.key >= K_F1 && k.key <= K_F11)) { strcpy(shut, win_name()); tray_on = 0; return 0; }      /* that key goes somewhere else */
    r = wren_key(win[cur].ref, k); if (r < 0) { broken(); return 1; } win_after(); if (r || !tray_on) return 1;
    if (k.key == K_ESC || (k.ctrl && k.ch == 'c') || k.key == K_RCLICK || ((k.key == K_CLICK || k.key == K_DCLICK) && ticks_ms() - opened > 450)) tray_on = 0; return 1;
}

/* ---- commands that wait until Wren is done ---- */
enum { QUIET, SHOWN, SETTING, PAGE }; static struct { int how; char c[300], name[80]; } later[64]; static int nlater;
static void put_off(int how, const char *c, const char *name) { if (nlater == 64) return; later[nlater].how = how; snprintf(later[nlater].c, 300, "%s", c); snprintf(later[nlater].name, 80, "%s", name); nlater++; }
void spot_command(const char *c, int show) { u32 o = term_out; if (show) { go_tab("TERMINAL"); redraw(); printf("\n" T_SUB "> %s" T_TEXT "\n", c); } run_command(c); if (term_out != o) prompt_again = 1; }
void win_after(void) {
    static int going; if (going || !nlater || wren_calling()) return; going = 1;
    while (nlater) { int how = later[0].how; char c[300], n[80]; strcpy(c, later[0].c); strcpy(n, later[0].name); memmove(later, later + 1, --nlater * sizeof *later); redraw(); if (how >= SETTING) setting_do(c, how == SETTING ? n : 0); else spot_command(c, how == SHOWN); } going = 0;
}
void win_tick(void) { extern int locked; if (locked) return; win_after(); if (tray_on == 4 && win[cur].again && ticks_ms() - drawn >= (u64)win[cur].again) redraw(); }

/* ---- the files for the search: a folder ends with /, and the list is at the same time the list of folders still to be looked into ---- */
typedef struct { char **p; int n, cap; } List; static List files, news; static int busy; static u64 made;
static void add(List *l, char *s) { if (l->n == l->cap) { char **p = realloc(l->p, (l->cap + 1024) * sizeof *p); if (!p) { free(s); return; } l->p = p; l->cap += 1024; } l->p[l->n++] = s; }
static void drop(List *l) { while (l->n) free(l->p[--l->n]); }
static void look(void *a) {
    int i, k, n; u64 t = ticks_ms(); Entry *e; drop(&news); add(&news, strdup("/home/")); add(&news, strdup("/src/"));
    for (i = 0; i < news.n && news.n < 40000; i++) {
        char d[600]; int l = strlen(news.p[i]); if (news.p[i][l - 1] != '/' || l > 400) continue; snprintf(d, sizeof d, "%.*s", l - 1, news.p[i]); if ((n = list_dir(d, &e)) < 0) continue;
        for (k = 0; k < n; k++) { char *s = malloc(l + strlen(e[k].name) + 2); if (s) sprintf(s, "%s%s%s", news.p[i], e[k].name, e[k].dir ? "/" : ""), add(&news, s); } free(e);
        if (fib_on() && ticks_ms() - t >= 4) { fib_yield(); t = ticks_ms(); }
    }
    { List o = files; files = news; news = o; } drop(&news); made = ticks_ms(); busy = 0;
}
static void died(void *a) { busy = 0; }
static void q_look(WrenVM *vm) { Fib *f; if (busy || (made && ticks_ms() - made < 3000)) return; busy = 1; if ((f = fib_go(look, 0))) fib_dead(f, died); else look(0); }
static void q_busy(WrenVM *vm) { wrenSetSlotBool(vm, 0, busy != 0); }
static int low(const u8 *s, int i) { int c = s[i]; return c >= 'A' && c <= 'Z' ? c + 32 : i && s[i - 1] == 0xC3 && c >= 0x80 && c <= 0x9E && c != 0x97 ? c + 32 : c; }      /* also the letters of Norwegian */
static int in_(const char *s, int n, const char *w, int k) { int i, j; for (i = 0; i + k <= n; i++) { for (j = 0; j < k && low((u8 *)s, i + j) == low((u8 *)w, j); j++); if (j == k) return i; } return -1; }
/* how well all the words of p fit; less is better, -1 not at all. name: the part that counts most, path: all of it */
static int fits(const char *p, const char *name, int n, const char *path) {
    int worst = 0, words = 0;
    for (;;) {
        int k = 0, i, r; while (*p == ' ') p++; if (!*p) break; while (p[k] && p[k] != ' ') k++;
        i = in_(name, n, p, k); if (i < 0) { if (!path || in_(path, strlen(path), p, k) < 0) return -1; r = 4; } else r = !i ? k == n ? 0 : 1 : strchr(" _-.", name[i - 1]) ? 2 : 3;
        if (r > worst) worst = r; words++; p += k;
    }
    return words > 1 && !worst ? 1 : worst;
}
static void q_fits(WrenVM *vm) { const char *n = STR(2); wrenSetSlotDouble(vm, 0, fits(STR(1), n, strlen(n), 0)); }
static void q_files(WrenVM *vm) {                                 /* Search.files_(words, most): [[path, where its name begins, rank], ...], the best first */
    enum { MOST = 40 }; struct { int rank, i, at; } h[MOST]; char q[200]; int n = 0, most = NUM(2), i, k; snprintf(q, sizeof q, "%s", STR(1)); if (most > MOST) most = MOST;
    if (most > 0 && q[strspn(q, " ")]) for (i = 2; i < files.n; i++) {                       /* the first two are /home and /src themselves */
        const char *p = files.p[i]; int l = strlen(p), e = l - (p[l - 1] == '/'), s = e, deep = 0, r; while (s && p[s - 1] != '/') s--; if ((r = fits(q, p + s, e - s, p)) < 0) continue;
        for (k = 1; k < s; k++) deep += p[k] == '/'; r = r * 10 + 14 + (p[1] == 's' ? 3 : 0) + (deep > 5 ? 5 : deep);      /* your own files before those of the system, and those that lie deep last */
        if (n == most && h[n - 1].rank <= r) continue; if (n < most) n++; for (k = n - 1; k && h[k - 1].rank > r; k--) h[k] = h[k - 1]; h[k].rank = r; h[k].i = i; h[k].at = s;
    }
    list(vm); for (i = 0; i < n; i++) { wrenSetSlotNewList(vm, 2); wrenSetSlotString(vm, 1, files.p[h[i].i]); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, h[i].at); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, h[i].rank); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); }
}
static int same(const char *a, const char *b) { return !stricmp(a, b); }
static int kind_of(const char *p) {                                /* 1 for the browser, 2 text, 0 something else */
    static const char *web[] = { ".html", ".htm", ".pdf", ".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".avif", ".mp4", ".webm", ".mp3", ".ogg", ".opus", ".wav", ".flac", 0 }; const char *d = strrchr(p, '.'); char b[2048]; u64 n = sizeof b, i; EFI_FILE *f;
    for (i = 0; d && web[i]; i++) if (same(d, web[i]) && (i < 2 || firefox_tab())) return 1;
    if (!(f = file_open(p, 0))) return 0; if (EFI_ERR(f->Read(f, &n, b))) n = 0; f->Close(f); for (i = 0; i < n; i++) if (!b[i]) return 0; return 2;
}
void open_path(const char *p) {                                    /* a file, with what fits: the browser, the editor or the file manager in its folder */
    char c[640]; int k, there = exists(p); const char *s = strrchr(p, '/'), *d = strrchr(p, '.'); if (!there) { made = 0; set_status(C_GW, "%s is no longer there", p); return; }
    if (there == 2) { k = strlen(p); snprintf(c, sizeof c, "%s \"%.*s\"", sys.safemode ? "cd" : "files", k > 1 && p[k - 1] == '/' ? k - 1 : k, p); spot_command(c, sys.safemode); return; }
    if (d && (same(d, ".mp3") || same(d, ".wav")) && audio_file(p)) { set_status(C_OK, "Plays %s", s ? s + 1 : p); return; } k = kind_of(p);
    if (k == 1) { if (firefox_tab() ? firefox_file(p) : 1) { if (!firefox_tab()) { snprintf(c, sizeof c, "web \"%s\"", p); spot_command(c, 0); } return; } k = 0; }
    if (d && same(d, ".zip") && !sys.safemode) { snprintf(c, sizeof c, "files \"%s\"", p); spot_command(c, 0); return; }      /* FILES shows what is in it */
    if (k == 2) open_in_editor(p); else { snprintf(c, sizeof c, "%s \"%.*s\"", sys.safemode ? "cd" : "files", s && s > p ? (int)(s - p) : 1, p); spot_command(c, sys.safemode); }
}
static int c_open(int c, char **v) { char a[512]; if (c < 2) { printf("usage: open <file or folder>\n"); return 1; } abs_path(a, v[1]); if (!exists(a)) { printf(T_BAD "%s is not there" T_TEXT "\n", a); return 1; } open_path(a); return 0; }
void windows_init(void) { add_command("open", "a file with what fits it: the editor, the browser, music, or FILES for a folder", c_open); }

/* ---- what the windows ask for ---- */
static void w_add(WrenVM *vm) { const char *n = STR(1); int i = find(n), again = NUM(3); if (i < 0) { if (nwin == 24) return; i = nwin++; } else { void wren_let(void *r); wren_let(old); old = win[i].ref; }      /* the one before may be busy with this very key */ snprintf(win[i].name, 16, "%s", n); win[i].ref = wren_keep(vm, 2); win[i].again = again; }
static void w_open(WrenVM *vm) { win_open(STR(1), STR(2)); } static void w_close(WrenVM *vm) { tray_on = 0; } static void w_name(WrenVM *vm) { wrenSetSlotString(vm, 0, win_name()); }
static void w_bar(WrenVM *vm) { int i, k = K_BARBT; const char *n = STR(1); if (!strcmp(n, "network")) k = K_BARNET; for (i = 0; i < sys.cols && hotspot_at(i, 0) != k; i++); wrenSetSlotDouble(vm, 0, i < sys.cols ? i : -1); }
static void o_run(WrenVM *vm) { put_off(QUIET, STR(1), ""); } static void o_show(WrenVM *vm) { put_off(SHOWN, STR(1), ""); } static void o_set(WrenVM *vm) { put_off(SETTING, STR(1), STR(2)); } static void o_page(WrenVM *vm) { put_off(PAGE, STR(1), ""); }
static void o_get(WrenVM *vm) { char o[160]; int ok = setting_get(STR(1), o); list(vm); yes(vm, ok); str(vm, o); }
static void o_answer(WrenVM *vm) { char t[160]; int c = setting_answer(t); if (c < 0) { wrenSetSlotNull(vm, 0); return; } list(vm); num(vm, c); str(vm, t); }
static void n_list(WrenVM *vm) { char t[64]; int i; list(vm); for (i = 0; i < 6 && notify_get(i, t, sizeof t); i++) str(vm, t); }
static void n_seen(WrenVM *vm) { notify_new = 0; } static void n_open(WrenVM *vm) { char c[40]; snprintf(c, sizeof c, "notify open %d", NUM(1)); put_off(QUIET, c, ""); }
static void n_send(WrenVM *vm) { notify(NUM(1), STR(2), STR(3), "%s", STR(4)); }
static void b_state(WrenVM *vm) { BtView v; bt_view(&v); list(vm); str(vm, v.chip); str(vm, v.why); str(vm, v.said); str(vm, v.name); yes(vm, v.on); yes(vm, v.up); num(vm, v.job); num(vm, v.percent); num(vm, v.number); yes(vm, v.asked); yes(vm, v.talks); num(vm, v.result); }
static void b_devs(WrenVM *vm, int (*f)(int, const char **, int *)) { const char *q; int i, r, k; list(vm); for (i = 0; i < 40 && (r = f(i, &q, &k)); i++) { wrenSetSlotNewList(vm, 2); wrenSetSlotString(vm, 1, q); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, k); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotBool(vm, 1, r == 2); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); } }
static void b_paired(WrenVM *vm) { b_devs(vm, bt_paired); } static void b_near(WrenVM *vm) { b_devs(vm, bt_near); }
static void b_do(WrenVM *vm) { static const char *const w[] = { "look", "pair", "on", "off", "forget", "cancel", "yes", "no", "join" }; int i; for (i = 0; i < 9 && strcmp(w[i], STR(1)); i++); wrenSetSlotBool(vm, 0, i < 9 && bt_do(i, NUM(2)) != 0); }
int screen_up(int i), screen_turn_at(int i, int on);
static void m_at(WrenVM *vm) { char n[40]; int w, h, what, x, y, t; if (!monitor_at(NUM(1), n, &w, &h, &what, &x, &y, &t)) { wrenSetSlotNull(vm, 0); return; } list(vm); str(vm, n); num(vm, w); num(vm, h); yes(vm, what & 2); yes(vm, what & 4); yes(vm, what & 8); num(vm, x); num(vm, y); str(vm, t == DESK2 ? "" : sys.tabs[t].name); }
static void m_state(WrenVM *vm) { static const char *const s[] = { "both", "laptop", "only", "beside" }; list(vm); str(vm, s[monitor_show & 3]); str(vm, monitor_side_word()); num(vm, monitor_main); yes(vm, side_on); }
static void m_set(WrenVM *vm) { static const char *const s[] = { "both", "laptop", "only", "beside" }; int i; for (i = 0; i < 4 && strcmp(s[i], STR(1)); i++); wrenSetSlotBool(vm, 0, i < 4 && monitor_set(i)); }
static int side_num(const char *w) { static const char *const s[] = { "right", "left", "above", "below" }; int i; for (i = 0; i < 4 && strcmp(s[i], w); i++); return i; }
static void m_place(WrenVM *vm) { monitor_place(NUM(1), side_num(STR(2)), NUM(3)); } static void m_push(WrenVM *vm) { monitor_push(NUM(1), side_num(STR(2))); } static void m_main(WrenVM *vm) { monitor_first(NUM(1)); }
static void m_save(WrenVM *vm) { monitor_save(); } static void m_turn(WrenVM *vm) { screen_turn_at(NUM(1), -1); } static void m_turned(WrenVM *vm) { wrenSetSlotBool(vm, 0, screen_up(NUM(1)) != 0); } static void m_swap(WrenVM *vm) { side_exchange(-1); }
int screen_now(int i, int *w, int *h, int *hz, int *nw, int *nh, int *most); int screen_sizes(int i, int *o, int max); int screen_rates(int i, int w, int h, int *o, int max); int screen_use(int i, int w, int h, int hz); int pc_kind(void);
int mode_fixed(void);      /* the resolution cannot be changed now: only that one */
static void m_modes(WrenVM *vm) { int i, k, w, h, a, b, f = mode_fixed(); list(vm); for (i = 0; i < mode_count(); i++) { mode_info(i, &w, &h); if (!w || (f && (w != sys.xres || h != sys.yres))) continue; for (k = 0; k < i; k++) { mode_info(k, &a, &b); if (a == w && b == h) break; } if (k < i) continue; wrenSetSlotNewList(vm, 2); wrenSetSlotDouble(vm, 1, w); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, h); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); } }
static void m_mode(WrenVM *vm) { wrenSetSlotBool(vm, 0, set_resolution(NUM(1), NUM(2)) != 0); } static void m_keep(WrenVM *vm) { settings_save(); }
/* [width, height, a second * 10 (0: not known), 0 to 2 (what can be changed), made for: width, height, the fastest it lists * 10] */
static void m_now(WrenVM *vm) { int a[7], i, c = screen_now(NUM(1), &a[0], &a[1], &a[2], &a[4], &a[5], &a[6]); if (!a[0]) { wrenSetSlotNull(vm, 0); return; } a[3] = c; list(vm); for (i = 0; i < 7; i++) num(vm, a[i]); }
static void m_sizes(WrenVM *vm) { static int o[80]; int i, k, n = screen_sizes(NUM(1), o, 40); list(vm); for (i = 0; i < n; i++) { wrenSetSlotNewList(vm, 2); for (k = 0; k < 2; k++) { wrenSetSlotDouble(vm, 1, o[i * 2 + k]); wrenInsertInList(vm, 2, -1, 1); } wrenInsertInList(vm, 0, -1, 2); } }
static void m_rates(WrenVM *vm) { int o[32], i, n = screen_rates(NUM(1), NUM(2), NUM(3), o, 32); list(vm); for (i = 0; i < n; i++) num(vm, o[i]); }
int screen_fit(int i), screen_use_as(int i, int w, int h, int hz, int fit); static void m_fit(WrenVM *vm) { wrenSetSlotDouble(vm, 0, screen_fit(NUM(1))); } static void m_useas(WrenVM *vm) { wrenSetSlotBool(vm, 0, screen_use_as(NUM(1), NUM(2), NUM(3), NUM(4), NUM(5)) != 0); }
static void m_use(WrenVM *vm) { wrenSetSlotBool(vm, 0, screen_use(NUM(1), NUM(2), NUM(3), NUM(4)) != 0); } static void m_desk(WrenVM *vm) { wrenSetSlotBool(vm, 0, pc_kind() == 2 || screen_fit(0) >= 0); }
/* drives.c and zip.c */
int drive_get(int i, char *name, u64 *size, u64 *free_, int *ex, int *ro); const char *drive_eject(const char *name); int job_add(int what, const char **from, int n, const char *to); int job_on(void); void job_stop(void); const char *job_line(char *o, int n); const char *job_last(int *ok, const char **made); extern int job_count; char *zip_list(const char *path, int most, char *err, int en); void unzip_place(const char *zip, char *to, int n); int path_ro(const char *p);
static void d_list(WrenVM *vm) { char n[40]; u64 s, f; int i, r, ex, ro; list(vm); for (i = 0; (r = drive_get(i, n, &s, &f, &ex, &ro)); i++) if (r > 0) { wrenSetSlotNewList(vm, 2); wrenSetSlotString(vm, 1, n); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, (double)s); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, f == ~(u64)0 ? -1 : (double)f); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, ex ? "exFAT" : "FAT"); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotBool(vm, 1, ro); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); } }
/* all with their room: [name, folder, size, free or -1, its file system, only to read, "home" "system" "usb" or "in"] */
static void d_one(WrenVM *vm, const char *n, const char *p, u64 s, u64 f, const char *k, int ro, const char *what, int nr) { wrenSetSlotNewList(vm, 2); wrenSetSlotString(vm, 1, n); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, p); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, (double)s); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, f == ~(u64)0 ? -1 : (double)f); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, k); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotBool(vm, 1, ro); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, what); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, nr); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); }
int disk_number(EFI_HANDLE dev), disk_about(int nr, char *model, char *bus, char *has, u64 *bytes), drive_disk(int in, int i);
static void d_disks(WrenVM *vm) { char m[44], b[12], h[60]; u64 n; int i; list(vm); for (i = 1; disk_about(i, m, b, h, &n); i++) { wrenSetSlotNewList(vm, 2); wrenSetSlotDouble(vm, 1, i); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, m); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, b); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotDouble(vm, 1, (double)n); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, h); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); } }
static void d_all(WrenVM *vm) {
    static const char *const kind[] = { "FAT", "exFAT", "NTFS" }; char n[40], p[60]; u64 s, f; int in, i, r, ex, ro, home_space(u64 *, u64 *), drive_in(int, int, char *, u64 *, u64 *, int *, int *); static u64 at; if (!at || ticks_ms() - at > 60000) fs_stat(), at = ticks_ms(); list(vm); EFI_LOADED *li = proto(IH, (EFI_GUID)G_LOADED); int own = li ? disk_number(li->Device) : 0;
    if (home_space(&s, &f)) d_one(vm, "Your files", "/home", s, f, "STDfs", sys.readonly, "home", own); d_one(vm, "sildenOS", "/", sys.disk_total, sys.disk_free, "FAT", sys.readonly, "system", own);
    for (in = 1; in >= 0; in--) for (i = 0; (r = drive_in(in, i, n, &s, &f, &ex, &ro)); i++) if (r > 0) snprintf(p, sizeof p, in ? "/drives/%s" : "/usb/%s", n), d_one(vm, n, p, s, f, kind[ex], ro, in ? "in" : "usb", drive_disk(in, i));
}
static void d_logs(WrenVM *vm) { u64 n, m; int logs_known(u64 *, u64 *); wrenEnsureSlots(vm, 2); if (!logs_known(&n, &m)) { wrenSetSlotNull(vm, 0); return; } wrenSetSlotNewList(vm, 0); wrenSetSlotDouble(vm, 1, (double)n); wrenInsertInList(vm, 0, -1, 1); wrenSetSlotDouble(vm, 1, (double)m); wrenInsertInList(vm, 0, -1, 1); }
static void d_eject(WrenVM *vm) { const char *e = drive_eject(STR(1)); if (e) wrenSetSlotString(vm, 0, e); else wrenSetSlotNull(vm, 0); }
static void j_copy(WrenVM *vm) { const char *a = STR(1); wrenSetSlotBool(vm, 0, job_add(wrenGetSlotBool(vm, 3) ? 'm' : 'c', &a, 1, STR(2)) != 0); }
static void j_zip(WrenVM *vm) { const char *a = STR(1); wrenSetSlotBool(vm, 0, job_add('z', &a, 1, STR(2)) != 0); } static void j_unzip(WrenVM *vm) { const char *a = STR(1); wrenSetSlotBool(vm, 0, job_add('u', &a, 1, STR(2)) != 0); }
static void j_line(WrenVM *vm) { char o[260]; wrenSetSlotString(vm, 0, job_on() ? job_line(o, sizeof o) : ""); } static void j_on(WrenVM *vm) { wrenSetSlotBool(vm, 0, job_on() != 0); } static void j_stop(WrenVM *vm) { job_stop(); } static void j_count(WrenVM *vm) { wrenSetSlotDouble(vm, 0, job_count); }
static void j_last(WrenVM *vm) { int ok; const char *made, *t = job_last(&ok, &made); list(vm); yes(vm, ok); str(vm, t); str(vm, made); }
static void z_list(WrenVM *vm) { char e[160], *t = zip_list(STR(1), NUM(2), e, sizeof e); if (t) wrenSetSlotString(vm, 0, t); else { char b[170]; snprintf(b, sizeof b, "!%s", e); wrenSetSlotString(vm, 0, b); } free(t); }
void file_written(const char *a); int file_rename(const char *from, const char *to); static void f_rename(WrenVM *vm) { char b[512]; int ok = !path_ro(STR(1)) && !path_ro(STR(2)) && file_rename(STR(1), STR(2)); if (ok) abs_path(b, STR(2)), file_written(b); wrenSetSlotBool(vm, 0, ok != 0); }
static void z_place(WrenVM *vm) { char o[512]; unzip_place(STR(1), o, sizeof o); wrenSetSlotString(vm, 0, o); } static void z_ro(WrenVM *vm) { wrenSetSlotBool(vm, 0, path_ro(STR(1)) != 0); }
/* devices.c, and where the sound can go (audio.c) */
int device_get(int i, const char **kind, const char **id, const char **name, const char **state, int *sw, int *use, const char **warn), audio_way(int i, char *id, char *name, int *what), device_off(const char *id);
static void v_at(WrenVM *vm) { const char *k, *id, *n, *s, *w; int sw, use; if (!device_get(NUM(1), &k, &id, &n, &s, &sw, &use, &w)) { wrenSetSlotNull(vm, 0); return; } list(vm); str(vm, k); str(vm, id); str(vm, n); str(vm, s); num(vm, sw); num(vm, use); str(vm, w); }
static void v_ways(WrenVM *vm) { char id[48], n[64]; int i, w; list(vm); for (i = 0; audio_way(i, id, n, &w); i++) if (w & 1 && !(w & 16) && !device_off(id)) { wrenSetSlotNewList(vm, 2); wrenSetSlotString(vm, 1, id); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotString(vm, 1, n); wrenInsertInList(vm, 2, -1, 1); wrenSetSlotBool(vm, 1, (w & 4) != 0); wrenInsertInList(vm, 2, -1, 1); wrenInsertInList(vm, 0, -1, 2); } }
static const struct { const char *cls, *sig; Fn fn; } binds[] = {
    { "Devices", "at(_)", v_at }, { "Devices", "outputs", v_ways },
    { "File", "rename(_,_)", f_rename }, { "Drives", "list", d_list }, { "Drives", "all", d_all }, { "Drives", "disks", d_disks }, { "Drives", "logs", d_logs }, { "Drives", "eject(_)", d_eject }, { "Jobs", "copy(_,_,_)", j_copy }, { "Jobs", "zip(_,_)", j_zip }, { "Jobs", "unzip(_,_)", j_unzip }, { "Jobs", "line", j_line }, { "Jobs", "busy", j_on }, { "Jobs", "stop()", j_stop }, { "Jobs", "count", j_count }, { "Jobs", "last", j_last }, { "Jobs", "zipList(_,_)", z_list }, { "Jobs", "zipFolder(_)", z_place }, { "Jobs", "readOnly(_)", z_ro },
    { "Screens", "now(_)", m_now }, { "Screens", "sizes(_)", m_sizes }, { "Screens", "rates(_,_,_)", m_rates }, { "Screens", "use(_,_,_,_)", m_use }, { "Screens", "desktop", m_desk }, { "Screens", "fit(_)", m_fit }, { "Screens", "use(_,_,_,_,_)", m_useas },
    { "Windows", "add(_,_,_)", w_add }, { "Windows", "open(_,_)", w_open }, { "Windows", "close()", w_close }, { "Windows", "current", w_name }, { "Windows", "column(_)", w_bar },
    { "Later", "run(_)", o_run }, { "Later", "show(_)", o_show }, { "Setting", "get_(_)", o_get }, { "Setting", "change(_,_)", o_set }, { "Setting", "change(_)", o_page }, { "Setting", "answer", o_answer },
    { "Notes", "list", n_list }, { "Notes", "seen()", n_seen }, { "Notes", "open(_)", n_open }, { "Notes", "send(_,_,_,_)", n_send },
    { "Search", "look()", q_look }, { "Search", "busy", q_busy }, { "Search", "fits(_,_)", q_fits }, { "Search", "files(_,_)", q_files },
    { "Bluetooth", "state_", b_state }, { "Bluetooth", "paired", b_paired }, { "Bluetooth", "near", b_near }, { "Bluetooth", "do(_,_)", b_do },
    { "Sys", "windows", v_all }, { "Sys", "lightsState", l_state }, { "Sys", "lights", l_zones }, { "Sys", "lightsTheme", l_theme }, { "Sys", "lightsKeyboard", l_keys }, { "Sys", "lightsWalk", l_walk }, { "Screens", "at(_)", m_at }, { "Screens", "state_", m_state }, { "Screens", "show(_)", m_set }, { "Screens", "place(_,_,_)", m_place }, { "Screens", "push(_,_)", m_push }, { "Screens", "main(_)", m_main }, { "Screens", "save()", m_save }, { "Screens", "turn(_)", m_turn }, { "Screens", "turned(_)", m_turned }, { "Screens", "swap()", m_swap },
    { "Screens", "modes", m_modes }, { "Screens", "resolution(_,_)", m_mode }, { "Screens", "keepResolution()", m_keep }, { 0, 0, 0 } };
int windows_api(WrenVM *vm, const char *cls, const char *sig, Fn *out) { int i; for (i = 0; binds[i].cls; i++) if (!strcmp(binds[i].cls, cls) && !strcmp(binds[i].sig, sig)) { *out = binds[i].fn; return 1; } return 0; }
