/* Commands, tabs, global keys. Any command can be replaced live by a file in /src/live with the same name. */
#include "kernel.h"
struct Cmd cmds[160]; int ncmds;
extern int prompt_again, *nobreak; void capture_stop(void); void snap_refresh(void);
void (*safe_chrome)(void);

Sys sys; Sys *os(void) { return &sys; }

void add_command(const char *n, const char *h, CmdFn f) { if (ncmds < 160) { cmds[ncmds].name = strdup(n); cmds[ncmds].help = h; cmds[ncmds].fn = f; cmds[ncmds].ctx = 0; cmds[ncmds++].owner = cur_owner; } }
static struct Cmd *find_cmd(const char *n) { int i; for (i = ncmds - 1; i >= 0; i--) if (!strcmp(cmds[i].name, n)) return &cmds[i]; return 0; }
/* tabs keep this order, wherever they come from: the fixed ones, those of your own live files, PROGRAMS and what runs of them, and SYSTEM always last */
int is_program(void *o);
static int tab_rank(const char *n, void *owner) { static const char *o[] = { "TERMINAL", "FILES", "EDITOR", "SNAPSHOTS", "WEB", "STEAM", "DISCORD", "WINDOW", 0 }; int i; for (i = 0; o[i]; i++) { int k = (int)strlen(o[i]); if (!strcmp(o[i], n) || (!strncmp(o[i], n, k) && n[k] == ' ' && n[k + 1] && !n[k + 2])) return i; }      /* STEAM 2 is the second window of STEAM */ if (!strcmp(n, "PROGRAMS")) return 101; if (owner && is_program(owner)) return 102; return strcmp(n, "SYSTEM") ? 50 : 200; }
void add_tab(const char *n, DrawFn d, KeyFn k) {
    Tab *t; int p, r = tab_rank(n, cur_owner);
    if (sys.ntabs >= 27) return;
    for (p = 0; p < sys.ntabs && tab_rank(sys.tabs[p].name, sys.tabs[p].owner) <= r; p++);
    memmove(&sys.tabs[p + 1], &sys.tabs[p], (sys.ntabs - p) * sizeof *t); sys.ntabs++;
    if (sys.ntabs > 1 && p <= sys.tab && sys.tab != DESK2) sys.tab++;
    t = &sys.tabs[p]; memset(t, 0, sizeof *t); strncpy(t->name, n, 15); t->draw = d; t->key = k; t->owner = cur_owner;
}
void unregister(void *o) {
    int i, j;
    for (i = j = 0; i < ncmds; i++) if (cmds[i].owner != o) cmds[j++] = cmds[i]; ncmds = j;
    for (i = j = 0; i < sys.ntabs; i++) { if (sys.tabs[i].owner != o) sys.tabs[j++] = sys.tabs[i]; else if (sys.tab == i) sys.tab = 0; else if (sys.tab > i && sys.tab != DESK2) sys.tab--; } sys.ntabs = j;
    if (wren_owns_chrome(o) || (cc_is_c_module(o) && sys.chrome != safe_chrome && !wren_owns_chrome(0))) sys.chrome = safe_chrome;
    sys.tick = 0; session_forget(o);                               /* a module that is still loaded and wants these re-adds them on load */
}
void go_tab(const char *n) { int i; for (i = 0; i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, n)) sys.tab = i; }
static u64 said_at; int status_age(void) { u64 d = ticks_ms() - said_at; return d > 1000000 ? 1000000 : (int)d; }      /* ms since it was said */
void set_status(int c, const char *f, ...) { va_list ap; said_at = ticks_ms(); va_start(ap, f); vsnprintf(sys.status, sizeof sys.status, f, ap); va_end(ap); sys.status_col = c; }

/* The windows of the workspaces are in tiles.c */
int tiles_bare(void); int is_program(void *owner); void slide_to(int dir); void snap_refresh(void);
int tab_find(const char *n) { int i; for (i = 0; *n && i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, n)) return i; return -1; }

static int do_chrome(void *a) { sys.chrome(); return 0; }
static int do_draw(void *a) { Tab *t = a; if (t->draw) t->draw(sys.view); return 0; }
void clock_big(int y);
void desk_empty(Rect v) {                                           /* a workspace without windows */
    static const char *const l[] = { "Nothing is on this workspace yet", "Start+Enter  a terminal     Start+B  Firefox     Start+Space  everything else     Start+H  all the keys", "Start+Ctrl+Alt+arrows  the other workspaces     Start+Shift+1 to 9  sends a window to one" }; int i, y = v.y + v.h / 2 - 5;
    fill(v, ' ', C_TEXT, C_BACK); if (v.h > 16) clock_big(y); for (i = 0; i < 3; i++) text(v.x + (v.w - (int)strlen(l[i])) / 2, y + 7 + i * 2 - (i > 1), i ? C_SUB : C_TEXT, C_BACK, "%s", l[i]);
}
static void no_draw(Rect v) { }                                    /* TERMINAL: tiles.c draws the terminals */
void tab_draw_one(void) { Tab *t = &sys.tabs[sys.tab]; if (sys.tab == DESK2) return; if (!t->owner) t->draw(sys.view); else if (guarded(do_draw, t, t->name) == -1000) { t->draw = 0; set_status(C_BAD, "Tab %s crashed and was switched off", t->name); } }
static void draw_other(void) {
    hotspot_clear(); scroll_off(); if (sys.chrome == safe_chrome || guarded(do_chrome, 0, "interface (chrome)") == -1000) safe_chrome();
    if (tiles_bare()) { hotspot_clear(); tiles_draw(); return; } tiles_draw();
}
static u64 other_at; static int other_dark; void side_lock(void) { extern int locked; if (locked && side_on && !other_dark) side_black(), other_dark = 1; }      /* from lock_draw() */
void redraw(void) {
    static int busy; int way; extern int locked; void lock_draw(void);
    if (locked) { lock_draw(); return; }                       /* login.c */
    if (busy) return;                                        /* a crash message inside a draw must not draw again */
    if (other_dark) other_dark = 0, other_at = 0, invalidate();
    busy = 1; (*nobreak)++; hotspot_clear();
    tiles_sync(); way = tiles_slide();
    if (sys.chrome == safe_chrome) sys.chrome();
    else if (guarded(do_chrome, 0, "interface (chrome)") == -1000) { sys.chrome = safe_chrome; sys.chrome(); prompt_again = 1; set_status(C_BAD, "Live interface crashed: using the built-in one"); }
    if (tiles_bare()) hotspot_clear(); scroll_off(); tiles_draw(); tiles_mark();
    scroll_end(); popup_draw(); notify_draw(); tray_draw(); audio_draw(); { void ask_draw(void); ask_draw(); }
    if (way) slide_to(way); if (side_on && !screen_hold && ticks_ms() - other_at >= 150) side_paint(draw_other), other_at = ticks_ms();
    (*nobreak)--; busy = 0;
    flush();
}
/* The text size, everywhere: a pinch, Ctrl with the wheel, or Ctrl with + - 0. Saved when it has been left alone for a moment. */
void tab_key(Tab *t, Key k);
static u64 zoomed_at;
static int zoom(int d) {
    if (canvas_shown() && sys.tab == tab_find("WEB") && page_zoom_key(d)) return 1;                                      /* on a web page: only the page */
    int h = d ? font_next(d) : 0;
    if (h || !d) { set_font(h); zoomed_at = ticks_ms(); set_status(C_TEXT, "Text size: %d px%s, %d x %d characters", sys.fh, d ? "" : " (automatic)", sys.cols, sys.rows); }
    return 1;
}
void zoom_tick(void) { if (zoomed_at && ticks_ms() - zoomed_at > 1200) { zoomed_at = 0; settings_save(); } }
/* Start+Enter one more terminal, Start+Q closes the window that has the keys (Firefox only rests), Start+B Firefox, Start+D to the terminals, Start+arrows to the
 * window beside this one, with Shift they take it along; Start+1 to 9 another workspace, with Shift the window goes there; Start+Ctrl+Alt+arrows the next workspace, or the one before */
int linux_tab(void); void firefox_open(const char *what); void firefox_rest(void); int program_close(void *owner);
/* 1 to 9, whatever is above the digit on this keyboard. *shift: Shift is down */
int kbd_find(int ch, int *mod);
static int digit(Key k, int *shift) { int m = 0, c; *shift = k.shift; if (k.key || k.ch < 33) return 0; if (k.ch >= '1' && k.ch <= '9') return k.ch - '0'; c = kbd_find(k.ch, &m); if (c < 2 || c > 10 || m != 1) return 0; *shift = 1; return c - 1; }
static int desktop_key(Key k) {
    int c = k.ch < 128 ? tolower(k.ch) : 0, n, up, arrow = k.key == K_LEFT || k.key == K_RIGHT || k.key == K_UP || k.key == K_DOWN;
    if (k.key == K_SEARCH || (c == ' ' && k.logo && !k.alt)) { win_toggle("search"); return 1; }
    if (k.key >= K_SPACE1 && k.key <= K_SPACE9) { tiles_go(k.key - K_SPACE1); return 1; }
    if (k.logo && k.ctrl && k.alt && !k.shift && arrow) { tiles_step(k.key == K_LEFT || k.key == K_UP ? -1 : 1); return 1; }
    if ((k.key == K_ESC && k.ctrl && k.shift && !k.alt && !k.logo) || (k.key == K_DEL && k.ctrl && k.alt && !k.shift && !k.logo)) { void tiles_over(const char *name, const char *cmd); tiles_over("SILDSCOPE", "programs open SILDSCOPE"); return 1; }
    if (k.ch == 9 && k.alt && !k.ctrl && !k.logo) { int win_open(const char *, const char *), switch_open(void); if (!switch_open()) { win_open("switch", k.shift ? "back" : ""); return 1; } return 0; }
    if (!k.logo || k.ctrl || k.alt) return 0;
    if (arrow) { tiles_arrow(k.key, k.shift); return 1; }
    if ((n = digit(k, &up))) { if (up) tiles_send(n - 1); else tiles_go(n - 1); return 1; }
    if ((c == 'f' || c == 'r') && (k.shift || k.ch == 'F' || k.ch == 'R')) { int game_shape(int half); if (game_shape(c == 'r')) return 1; }
    if (c == 'f') { tiles_full(); return 1; }
    if (c == 'v') { void tiles_float(void); tiles_float(); return 1; }
    if (c == 'd') { tiles_home(); return 1; }
    if (c == 'p') { win_toggle("power"); return 1; }
    if (c == 'a') { win_toggle("quick"); return 1; }
    if (c == 'h') { win_toggle("shortcuts"); return 1; }
    if (c == 'm') { int ndisp_many(void); const char *const say[] = { "The same on every screen", "Only on the laptop", ndisp_many() ? "Only on the monitors" : "Only on the monitor", "The screens are beside each other: something of its own on each" }; int r; if (k.shift || k.ch == 'M') { win_toggle("screens"); return 1; } r = monitor_use(-1); if (r > 0) set_status(C_TEXT, "%s. Start+M: the next choice", say[monitor_show]); else set_status(C_GW, r ? "That screen does not take a picture" : "There is one screen. For a monitor plugged in just now: monitor find"); return 1; }
    if (c == 'o' || c == 9) { if (!side_on) { set_status(C_GW, "That is for screens beside each other: Start+M, or Start+Shift+M for the window"); return 1; } if (c == 9) { void pointer_center(void); side_focus(-1); pointer_center(); } else side_exchange(-1); return 1; }
    if (c == 't') { void screen_turn(int on), screen_up_say(int i, char *o, int n); int screen_up(int i); static char s[140]; screen_turn(-1); screen_up_say(-1, s, 100); if (screen_up(-1)) strcat(s, ". Start+T turns it back"); set_status(C_TEXT, "%s", s); return 1; }
    if (c == 'c') { win_toggle("calendar"); return 1; }
    if (c == 'k') { win_toggle("bluetooth"); return 1; }
    if (c == 'w' && (k.shift || k.ch == 'W')) { if (!sys.safemode && !sys.installer) wall_next(1); return 1; }
    if (c == '\n') { tiles_enter(); return 1; }
    if (c == 'b') { for (int i = 0; i < sys.ntabs; i++) if (!strcmp(sys.tabs[i].name, "WEB")) { firefox_open(0); return 1; } set_status(C_GW, "There is no browser in this start of sildenOS"); return 1; }
    if (c == 'e') { if ((n = tab_find("FILES")) > 0) sys.tab = n, snap_refresh(); else set_status(C_GW, "FILES is not there in this start of sildenOS"); return 1; }
    if (c == 'q') { tiles_close(); return 1; }
    return 0;
}
int last_global;      /* for the log (tiles.c): the last key that came by here */
int handle_global_key(Key k) {
    extern int click_new, tile_what; extern int tray_on; int i; void tiles_look(void); tiles_look(); if (k.key || k.ch) last_global = k.key << 8 | (k.ch & 127) | (k.logo != 0) << 20 | (k.alt != 0) << 21 | (k.ctrl != 0) << 22 | (k.shift != 0) << 23;
    if (k.key == K_TILE) { if (!tray_on) tiles_mouse(tile_what, sys.mx, sys.my, ev_x, ev_y); return 1; }
    if (click_new) { i = k.key == K_DRAG; click_new = 0; if (!tray_on) tiles_touch(i ? sys.sx : sys.mx, i ? sys.sy : sys.my); }      /* first the window gets the keys, then the click */
    if (!tray_on && (k.key == K_WHEELUP || k.key == K_WHEELDOWN) && !k.ctrl && tiles_wheel(k)) return 1;
    if (keys_change(0, &k)) return 1;
    if (k.logo && k.ch == 'l') { void lock_soon(void); lock_soon(); return 1; }
    if (audio_key(k) || shot_key(k) || notify_key(k) || tray_key(k) || desktop_key(k)) return 1;
    if (select_key(k)) return 1;
    if (k.key == K_ZOOMIN || k.key == K_ZOOMOUT) return zoom(k.key == K_ZOOMIN ? 1 : -1);
    if (k.ctrl && !k.alt && (k.ch == '+' || k.ch == '=' || k.ch == '-' || k.ch == '0')) return zoom(k.ch == '0' ? 0 : k.ch == '-' ? -1 : 1);
    if (k.key == K_F12) { for (i = 0; i < theme_count() && strcmp(theme_name(i), sys.theme); i++); set_theme(theme_name((i + 1) % theme_count())); settings_save(); set_status(C_TEXT, "Theme: %s", sys.theme); return 1; }
    /* for keyboards whose firmware hides the Start key */
    if (k.ctrl && (k.key == K_PGUP || k.key == K_PGDN)) { tiles_step(k.key == K_PGUP ? -1 : 1); return 1; }
    if (k.key >= K_F1 && k.key < K_F1 + sys.ntabs) { sys.tab = k.key - K_F1; snap_refresh(); return 1; }
    return 0;
}

int c_setup(int c, char **v), cmd_repair(int argc, char **argv);
static int split_args(char *s, char **av, int max) {
    int n = 0;
    while (*s && n < max - 1) {
        char *o; while (isspace((u8)*s)) s++; if (!*s) break;
        av[n++] = o = s;
        while (*s && !isspace((u8)*s)) if (*s == '"' || (*s == '\'' && (s == av[n - 1] || s[-1] == '='))) { char qc = *s; for (s++; *s && *s != qc; ) *o++ = *s++; if (*s) s++; } else *o++ = *s++;
        if (*s) s++; *o = 0;
    }
    av[n] = 0; return n;
}
static void touched(const char *p) { char a[512]; abs_path(a, p); if (!strncmp(a, "/src", 4)) src_diff(0); }
struct job { CmdFn f; int c; char **v; };
static int do_job(void *a) { struct job *j = a; return j->f(j->c, j->v); }

/* ---- aliases: kept in /system/aliases.cfg, so they survive restarts, updates and rollbacks ---- */
static struct { char *name, *val; } al[200]; static int nal; static int run_line(const char *line, int depth, const char *skip);
static int al_find(const char *n) { int i; for (i = 0; i < nal; i++) if (!strcmp(al[i].name, n)) return i; return -1; }
static void al_set(const char *n, const char *v) { int i = al_find(n); if (i < 0) { if (nal == 200) return; i = nal++; al[i].name = strdup(n); } else free(al[i].val); al[i].val = strdup(v); }
static int al_save(void) { char *b; int i, n = 0, k = 64, ok; for (i = 0; i < nal; i++) k += strlen(al[i].name) + strlen(al[i].val) + 2; b = malloc(k); b[0] = 0; for (i = 0; i < nal; i++) n += sprintf(b + n, "%s=%s\n", al[i].name, al[i].val); ok = write_file("/system/aliases.cfg", b, n); free(b); return ok; }
void alias_load(void) { char *t = read_file("/system/aliases.cfg", 0), *p, *e, *q; if (!t) return; for (p = t; *p; p = e) { if ((e = strchr(p, '\n'))) *e++ = 0; else e = p + strlen(p); if (*p && p[strlen(p) - 1] == '\r') p[strlen(p) - 1] = 0; if ((q = strchr(p, '=')) && q > p) { *q = 0; al_set(p, q + 1); } } free(t); }
static void al_saved(void) { if (sys.readonly) printf(T_GW "Read-only disc: this lasts until you restart." T_TEXT "\n"); else if (!al_save()) printf(T_BAD "Could not save the aliases." T_TEXT "\n"); }
static int c_alias(int c, char **v) {
    char b[600], *q; int i;
    if (c < 2) { for (i = 0; i < nal; i++) printf(T_HI "  %-12s" T_TEXT "%s\n", al[i].name, al[i].val); if (!nal) printf("No aliases yet. Example: " T_HI "alias ll=\"ls /home\"" T_TEXT "   then type: ll\n"); return 0; }
    b[0] = 0; for (i = 1; i < c; i++) { if (strlen(b) + strlen(v[i]) > 590) { printf("too long\n"); return 1; } strcat(b, v[i]); if (i < c - 1) strcat(b, " "); }
    for (q = b; *q && *q != '=' && *q != ' '; q++);
    if (!*q) { i = al_find(b); if (i < 0) printf("%s is not an alias\n", b); else printf("%s=%s\n", b, al[i].val); return i < 0; }
    *q++ = 0; if (*q == '=' ) q++; while (*q == ' ') q++;
    if (!b[0] || !*q || strchr(b, '"') || strchr(b, ';') || strchr(b, '>') || strchr(b, '#')) { printf("usage: alias name=\"command\"\n"); return 1; }
    if (!strcmp(b, "alias") || !strcmp(b, "unalias")) { printf("%s cannot be an alias\n", b); return 1; }
    al_set(b, q); printf("%s" T_SUB " now means " T_TEXT "%s\n", b, q); al_saved(); return 0;
}
static int c_unalias(int c, char **v) { int i; if (c < 2) { printf("usage: unalias <name>\n"); return 1; } if ((i = al_find(v[1])) < 0) { printf("%s is not an alias\n", v[1]); return 1; } free(al[i].name); free(al[i].val); al[i] = al[--nal]; printf("removed %s\n", v[1]); al_saved(); return 0; }

/* how many letters have to change, come or go, or two neighbours change places, to make b of a */
static int apart(const char *a, const char *b) {
    int d[3][24], i, j, n = strlen(a), m = strlen(b); if (n > 22 || m > 22) return 99; for (j = 0; j <= m; j++) d[0][j] = j;
    for (i = 1; i <= n; i++) { int *p = d[(i - 1) % 3], *q = d[i % 3], *o = d[(i + 1) % 3]; q[0] = i; for (j = 1; j <= m; j++) { int v = p[j - 1] + (tolower(a[i - 1]) != tolower(b[j - 1])); if (p[j] + 1 < v) v = p[j] + 1; if (q[j - 1] + 1 < v) v = q[j - 1] + 1; if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1] && o[j - 2] + 1 < v) v = o[j - 2] + 1; q[j] = v; } } return d[n % 3][m];
}
/* the command that was probably meant; 0: none is close. What people type elsewhere has its name here as well */
static const char *like(const char *s) {
    static const char *const other_[][2] = { { "dir", "ls" }, { "copy", "cp" }, { "move", "mv" }, { "ren", "mv" }, { "del", "rm" }, { "cls", "clear" }, { "shutdown", "poweroff" }, { "exit", "poweroff" }, { "logout", "lock" }, { "ps", "plist" }, { "kill", "pkill" }, { "nano", "edit" }, { "vim", "edit" }, { "vi", "edit" }, { "notepad", "edit" }, { "man", "help" }, { "ifconfig", "net" }, { "ip", "net" }, { "ipconfig", "net" }, { "nmtui", "wifi" }, { "uname", "sysinfo" }, { "neofetch", "sysinfo" }, { "firefox", "web" }, { "apt", "update" }, { "lsblk", "disks" }, { "python3", "python" }, { "journalctl", "log" }, { "dmesg", "log" } };
    int i, best = strlen(s) < 5 ? 2 : 3, d; const char *r = 0; for (i = 0; i < (int)(sizeof other_ / sizeof *other_); i++) if (!stricmp(s, other_[i][0]) && find_cmd(other_[i][1])) return other_[i][1]; if (strlen(s) < 3) return 0;
    for (i = 0; i < ncmds; i++) if (find_cmd(cmds[i].name) && (d = apart(s, cmds[i].name)) < best && d * 2 < (int)strlen(cmds[i].name)) best = d, r = cmds[i].name; return r;
}
int c_record(int c, char **v), tool_name(const char *s), tool_run(int c, char **v), c_tools(int c, char **v), c_steam(int c, char **v), c_discord(int c, char **v), c_gpu(int c, char **v);
extern int cmd_tail; static int tail_;                         /* a program for Linux may keep the terminal: this was typed there, and nothing comes after it (lx.c) */
static int run_one(char *b, int depth, const char *skip) {
    char *av[64], *redir = 0, *t, word[200]; int add = 0, n, r = 0, i; struct Cmd *c; struct job j; const char *p = b;
    while (isspace((u8)*p)) p++;
    for (i = 0; p[i] && !isspace((u8)p[i]) && i < 199; i++) word[i] = p[i]; word[i] = 0;
    if (word[0] && (!skip || strcmp(word, skip)) && (n = al_find(word)) >= 0) {             /* replace the first word, keep the rest */
        char *x; if (depth > 10) { printf(T_BAD "the alias %s goes round in circles" T_TEXT "\n", word); return -1; }
        x = malloc(strlen(al[n].val) + strlen(p + i) + 1); strcpy(x, al[n].val); strcat(x, p + i); r = run_line(x, depth + 1, word); free(x); return r;
    }
    n = split_args(b, av, 64);
    for (i = 1; i < n - 1; i++) if (!strcmp(av[i], ">") || !strcmp(av[i], ">>")) add = av[i][1], redir = av[i + 1], n = i, av[i] = 0;
    if (!n || av[0][0] == '#') return 0;
    int tail = tail_; cmd_tail = tail && !redir; tail_ = 0; if (!(c = find_cmd(av[0])) && !redir) { int program_open(const char *, int, char **); if ((r = program_open(av[0], n, av)) >= 0) { cmd_tail = 0; tail_ = tail; return r; } r = 0; } { static struct Cmd tool; if (!c && tool_name(av[0])) tool.name = av[0], tool.fn = tool_run, c = &tool; }      /* git, gcc ... (update.c) */
    if (!c) { const char *near_ = like(av[0]); printf(T_BAD "%s: unknown command." T_TEXT, av[0]); if (near_) printf(" Did you mean " T_HI "%s" T_TEXT "?\n", near_); else printf(" Type " T_HI "help" T_TEXT " for a list, or press Start+Space and search.\n"); return -1; }
    j.f = c->fn; j.c = n; j.v = av;
    if (redir) capture(0, 0);
    { void *pc = cmd_ctx; cmd_ctx = c->ctx; cmd_tail = tail && !redir; r = guarded(do_job, &j, av[0]); cmd_tail = 0; tail_ = tail; cmd_ctx = pc; }
    if (redir) { size_t k; if (r == -1000) capture_stop(); else { capture(&t, &k);
        if (add) { size_t o; char *old = read_file(redir, &o), *nw; if (old) { nw = malloc(o + k + 1); memcpy(nw, old, o); memcpy(nw + o, t, k); free(old); free(t); t = nw; k += o; } }
        if (!write_file(redir, t, k)) printf(T_BAD "cannot write %s" T_TEXT "\n", redir); else touched(redir); free(t); } }
    return r;
}
/* Built-in programs: /home/programs/built-in/<name>.wren, .c, .py, .js or .lua adds the command <name>. The names are known from the start, but a file is
 * read only when its command is first used: they are not in the snapshots, so a bad one must not be able to stop the PC from starting. */
#define BUILTIN "/home/programs/built-in/"
int lang_of(const char *path); extern const char *const lang_ends[];
static char builtin;                                            /* the owner of the names */
static int c_builtin(int c, char **v) {
    char p[300]; struct Cmd *k; int i; snprintf(p, sizeof p, BUILTIN "%.200s.wren", v[0]); if (exists(p) != 1) snprintf(p, sizeof p, BUILTIN "%.200s.c", v[0]); for (i = 0; lang_ends[i] && exists(p) != 1; i++) snprintf(p, sizeof p, BUILTIN "%.200s%s", v[0], lang_ends[i]); if (lang_of(p) >= 0 && exists(p) == 1) return cc_run(p, 0, c, v);
    if (exists(p) != 1) { printf(T_BAD "%s is no longer in " BUILTIN T_TEXT "\n", v[0]); return 1; }
    if (!cc_load(p, 0)) return 1;
    if (!(k = find_cmd(v[0])) || k->fn == c_builtin) { printf(T_BAD "%s has no command called %s" T_TEXT "\n", p, v[0]); return 1; }
    cmd_ctx = k->ctx; return k->fn(c, v);
}
void builtin_init(void) {
    Entry *e; int i, n = list_dir("/home/programs/built-in", &e); void *o = cur_owner; cur_owner = &builtin;
    for (i = 0; i < n; i++) {                                   /* the first line of the file says what it does */
        char p[300], name[64], *d, *t, *q, *z; if (e[i].dir || strlen(e[i].name) > 60) continue; strcpy(name, e[i].name); if (!(d = strrchr(name, '.')) || (stricmp(d, ".wren") && stricmp(d, ".c") && lang_of(name) < 0)) continue; *d = 0; if (find_cmd(name)) continue;
        snprintf(p, sizeof p, BUILTIN "%s", e[i].name); if (!(t = read_file(p, 0))) continue; for (q = t; *q && strchr("/* #-\"'", *q); q++); if ((z = strpbrk(q, "\r\n"))) *z = 0; if (strlen(q) > 120) q[120] = 0; add_command(name, strdup(q), c_builtin); free(t);
    }
    if (n >= 0) free(e); cur_owner = o;
}
/* several commands on one line are separated by ; */
static int run_line(const char *line, int depth, const char *skip) {
    char *b = strdup(line), *p = b, *q; int r = 0, quote = 0, last, tail = tail_; scroll_off();
    for (q = b; ; q++) {
        if (quote) { if (*q == quote) quote = 0; } else if (*q == '"' || (*q == '\'' && (q == b || isspace((u8)q[-1]) || q[-1] == '='))) quote = *q;
        if (*q && (*q != ';' || quote)) continue;
        last = !*q; *q = 0; tail_ = tail && last; r = run_one(p, depth, skip); p = q + 1; if (last || r == -1000) break;
    }
    free(b); return r;
}
int run_command(const char *line) { int r, t = tail_, c = cmd_tail; tail_ = cmd_tail = 0; r = run_line(line, 0, 0); tail_ = t; cmd_tail = c; printf(T_TEXT); invalidate(); return r; }
void run_typed(const char *line) { tail_ = 1; run_line(line, 0, 0); tail_ = cmd_tail = 0; printf(T_TEXT); invalidate(); }      /* at a prompt */

/* keys for a tab; tabs from live files run guarded like everything else that is live */
struct tk { Tab *t; Key k; }; extern u32 term_out;
static int do_key(void *a) { struct tk *x = a; return x->t->key(x->k); }
void tab_key(Tab *t, Key k) { struct tk x; u32 o = term_out; if (!t->key) return; x.t = t; x.k = k; if (t->owner) guarded(do_key, &x, t->name); else t->key(k); if (term_out != o) prompt_again = 1; }
int open_in_editor(const char *p) { int r = ed_open(p); go_tab("EDITOR"); return r; }

/* ---- completion ---- */
/* What can follow a command. %P programs, %R those that run, %T themes, %S snapshots, %C commands, %A aliases, %W Wi-Fi networks, %F files. A command that is not here takes files. */
static const struct { const char *at, *words; } follow[] = {
    { "programs", "open stop boot new scan start uninstall" }, { "programs uninstall", "%P" }, { "programs open", "%P" }, { "programs stop", "%R" }, { "programs boot", "%P" }, { "programs boot *", "on off" }, { "programs new", "" }, { "programs new *", "wren python javascript lua c" }, { "languages", "functions" }, { "python", "%F" }, { "javascript", "%F" }, { "lua", "%F" }, { "pkill", "%R firefox" }, { "kill", "%R firefox" }, { "pkill *", "%R" }, { "plist", "%R" }, { "help", "%C" }, { "unalias", "%A" }, { "alias", "%A" },
    { "theme", "%T" }, { "rollback", "%S" }, { "snap", "delete" }, { "snap delete", "%S" }, { "js", "on off log" }, { "log", "last all" }, { "user", "new password name remove" }, { "lock", "after" }, { "lock after", "off 5 10 30" },
    { "discord", "install close remove report" }, { "steam", "install close remove report show" }, { "steam show", "library friends store downloads settings" }, { "browser", "firefox silden boot share install report" }, { "browser boot", "on off" }, { "browser share", "home downloads off" }, { "linux", "start stop status about test" }, { "video", "fast safe" }, { "letters", "smooth pixel" }, { "scanlines", "on off" }, { "topbar", "centered edges" }, { "share", "stop" }, { "lights", "window scan theme walk all 1 2 3 4" }, { "led theme", "fade static off" }, { "led fade", "red orange yellow green cyan blue purple pink %T" }, { "led", "static fade pulse blink cycle wave random off on white red orange yellow green cyan blue purple pink brightness keyboard speed theme scan measure window help" }, { "led keyboard", "on off" }, { "led static", "white warm red orange yellow lime green mint cyan blue purple magenta pink %T" }, { "led pulse", "white red orange yellow green cyan blue purple pink %T" }, { "led blink", "white red orange yellow green cyan blue purple pink %T" }, { "lights all", "off static pulse blink cycle wave random speed bright" }, { "lights theme", "on off" }, { "monitor", "both beside only laptop left right above below main swap size scale window turn find auto report" }, { "monitor scale", "bars fill real" }, { "monitor auto", "on off" }, { "monitor main", "laptop monitor" }, { "keyboard usb", "own firmware" }, { "font", "auto 14 16 18 20 22 24 28 32 36 40 48" }, { "keymap", "us no" }, { "keyboard", "own firmware" }, { "res", "auto" },
    { "claude", "connect disconnect status window web install build boot folder help" }, { "claude build", "on off" }, { "claude boot", "on off now" }, { "wifi", "scan connect on off forget log country standard" }, { "wifi standard", "ax ac n old" }, { "bluetooth", "add connect disconnect remove on off window report" }, { "devices", "on off use window" }, { "sound", "output test log facts" }, { "sound output", "auto" }, { "wifi connect", "%W" }, { "mouse", "on off speed follow touchpad firmware gestures scroll log save" }, { "mouse touchpad", "on off" }, { "mouse firmware", "on off" }, { "mouse gestures", "on off" }, { "mouse follow", "on off" }, { "mouse scroll", "natural classic" }, { "mouse log", "all" }, { "cookies", "clear" },
    { "net", "dns" }, { "cable", "off" }, { "net dns", "auto" }, { "testlink", "on off new" }, { "fingerprint", "add test remove report" }, { "fingerprint remove", "all" }, { "testlink on", "login" }, { "firewall", "allow block on off" }, { "firewall allow", "tcp udp" }, { "firewall block", "tcp udp" }, { "cores", "all cores off test" }, { "lid", "sleep nothing on off" }, { "swap", "auto 4 8 16 32 off" }, { "power", "auto quiet full" }, { "fan", "auto max firmware test" }, { "update", "check notify" }, { "update notify", "on off" },
    { "monitor size", "1 2" }, { "clear", "" }, { "reboot", "" }, { "restart", "" }, { "poweroff", "" }, { "sleep", "" }, { "date", "" }, { "disks", "" }, { "sysinfo", "" }, { "settings", "appearance mouse keyboard sound power network browser lock start" }, { "hardware", "" }, { "trash", "back delete empty" }, { "remind", "today tomorrow in delete" }, { "calendar", "" }, { "wallpaper", "next off sunset dunes contours stars" }, { "play", "pause stop" }, { "volume", "mute on" }, { "sound", "test blips jingle" }, { "sound blips", "on off" }, { "sound jingle", "on off" }, { "brightness", "" }, { "notify", "on off clear" }, { "screenshot", "area themes" }, { "modules", "" }, { "pwd", "" }, { "battery", "" }, { "temp", "" }, { "ping", "" }, { "dns", "" }, { "diff", "" }, { "fix", "" }, { 0, 0 } };
static struct { char s[300]; int dir; } *cand; static int ncand;
static void cand_add(const char *s, int dir, const char *start) {
    int i; if (strnicmp(s, start, strlen(start)) || strlen(s) > 290 || ncand == 2000) return; for (i = 0; i < ncand; i++) if (!strcmp(cand[i].s, s)) return;
    if (!(ncand & 63)) { void *p = realloc(cand, (ncand + 64) * sizeof *cand); if (!p) return; cand = p; } strcpy(cand[ncand].s, s); cand[ncand++].dir = dir;
}
int program_names(char names[][64], int max, int running); int wifi_names(char names[][64], int max);
static void cand_kind(int k, const char *st) {
    static char nm[60][64]; int i, n;
    if (k == 'P' || k == 'R') { n = program_names(nm, 60, k == 'R'); for (i = 0; i < n; i++) { char *p; for (p = nm[i]; *p; p++) *p = tolower((u8)*p); cand_add(nm[i], 0, st); } }
    else if (k == 'T') for (i = 0; i < theme_count(); i++) cand_add(theme_name(i), 0, st);
    else if (k == 'S') { Snap *l = 0; n = snap_list(&l); for (i = 0; i < n; i++) cand_add(l[i].name, 0, st); if (n >= 0) free(l); }
    else if (k == 'C') { for (i = 0; i < ncmds; i++) if (find_cmd(cmds[i].name) == &cmds[i]) cand_add(cmds[i].name, 0, st); }
    else if (k == 'A') for (i = 0; i < nal; i++) cand_add(al[i].name, 0, st);
    else if (k == 'W') { n = wifi_names(nm, 60); for (i = 0; i < n; i++) cand_add(nm[i], 0, st); }
}
/* b: the line, pos: the cursor in it. 1: the possibilities were printed, so the prompt is needed again */
int complete_line(char *b, int *len, int *pos, int cap) {
    int s = 0, i, k, n, m, quoted, from = 0, best, space = 0; char w[400], dir[400] = "", at[600], ins[420], *sl = w; const char *words = 0; Entry *e; char q = 0;
    for (i = 0; i < *pos; i++) {                                 /* where the word begins, and the command it belongs to */
        if (q) { if (b[i] == q) q = 0; continue; }
        if (b[i] == '"') { q = '"'; if (!i || b[i - 1] == ' ') s = i; } else if (b[i] == ';') s = from = i + 1; else if (b[i] == ' ') s = i + 1;
    }
    while (from < s && b[from] == ' ') from++; while (s < *pos && b[s] == ' ') s++;
    quoted = b[s] == '"' && s < *pos; k = *pos - s - quoted; if (k < 0 || k > 390) return 0; memcpy(w, b + s + quoted, k); w[k] = 0; if (quoted && k && w[k - 1] == '"') return 0;
    ncand = 0;
    if (from >= s) { cand_kind('C', w); cand_kind('A', w); cand_kind('P', w); }
    else {
        for (n = 0, i = from; i < s && n < 590; i++) if (b[i] != ' ' || (n && at[n - 1] != ' ')) at[n++] = tolower((u8)b[i]); while (n && at[n - 1] == ' ') n--; at[n] = 0;
        for (i = 0; follow[i].at && !words; i++) { const char *p = follow[i].at, *t = at; while (*p && (*p == *t || *p == '*')) if (*p == '*') { if (!*t || *t == ' ') break; while (*t && *t != ' ') t++; p++; } else p++, t++; if (!*p && !*t) words = follow[i].words; }
        if (words) { while (*words) { char one[40]; for (n = 0; *words && *words != ' '; ) one[n++] = *words++; one[n] = 0; while (*words == ' ') words++; if (*one == '%') cand_kind(one[1], w); else cand_add(one, 0, w); } }
        else { strcpy(dir, w); if ((sl = strrchr(w, '/'))) sl++, dir[sl - w] = 0; else sl = w, strcpy(dir, "."); n = list_dir(dir, &e); for (i = 0; i < n; i++) cand_add(e[i].name, e[i].dir, sl); if (n >= 0) free(e); }
    }
    if (!ncand) return 0;
    for (best = strlen(cand[0].s), i = 1; i < ncand; i++) { for (n = 0; n < best && tolower((u8)cand[i].s[n]) == tolower((u8)cand[0].s[n]); n++); best = n; }
    while (best && best < (int)strlen(cand[0].s) && (cand[0].s[best] & 0xC0) == 0x80) best--;      /* not in the middle of a letter */
    k = strlen(sl);
    if (best > k || ncand == 1) {                                /* the word is written anew, in quotes when there is a space in it */
        n = sl - w; for (i = 0; i < n; i++) space |= w[i] == ' '; for (i = 0; i < best; i++) space |= cand[0].s[i] == ' ';
        m = snprintf(ins, sizeof ins, "%s%.*s%.*s%s%s%s", quoted || space ? "\"" : "", n, w, best, cand[0].s, ncand == 1 && cand[0].dir ? "/" : "", ncand == 1 && !cand[0].dir && (quoted || space) ? "\"" : "", ncand == 1 && !cand[0].dir ? " " : "");
        if (m >= (int)sizeof ins) return 0; if (ncand == 1 && !cand[0].dir && b[*pos] == ' ') ins[--m] = 0; k = *pos - s;
        if (m < (int)sizeof ins && *len + m - k < cap - 1) { memmove(b + s + m, b + *pos, *len - *pos + 1); memcpy(b + s, ins, m); *len += m - k; *pos += m - k; }
        return 0;
    }
    { int wide = 12, per; for (i = 0; i < ncand; i++) if ((n = strlen(cand[i].s) + cand[i].dir) > wide) wide = n; per = (sys.view.w - 2) / (wide + 2); if (per < 1) per = 1;
      printf("\n"); for (i = 0; i < ncand && i < 400; i++) { printf("%s%s%s", cand[i].dir ? T_PC : T_TEXT, cand[i].s, cand[i].dir ? "/" : ""); if ((i + 1) % per && i + 1 < ncand) printf("%*s", wide + 2 - (int)strlen(cand[i].s) - cand[i].dir, ""); else printf("\n"); } if (i < ncand) printf(T_SUB "and %d more\n", ncand - i); printf(T_TEXT); }
    return 1;
}

/* ---- commands ---- */
static int need(int c, int n, const char *u) { if (c >= n) return 1; printf("usage: %s\n", u); return 0; }
static int ro(void) { if (sys.readonly) printf(T_BAD "Read-only disc: nothing can be saved here. Use " T_HI "install" T_BAD " or write the ISO to a USB stick." T_TEXT "\n"); return sys.readonly; }
int path_ro(const char *p); static int ro_at(const char *p) { return sys.readonly && !path_ro(p) ? 0 : ro(); }      /* a USB drive can be written also when our own disk cannot */
static int fail(const char *p) { printf(T_BAD "%s: failed" T_TEXT "\n", p); return 1; }

static int c_help(int c, char **v) {
    static const char *grp[] = { "EDIT THE SYSTEM", "edit run fix diff build modules unload", "SNAPSHOTS", "snap rollback update install upgrade sleep lid reboot poweroff", "INTERNET", "net ping dns get", "LOOK", "settings theme res font keymap video clear", "FILES", "ls cd pwd cat cp mv rm mkdir find grep hexdump echo zip unzip jobs drives eject", "SYSTEM", "alias unalias programs plist pkill help sysinfo disks date" , 0 };
    int g, i;
    if (c > 1) { struct Cmd *k = find_cmd(v[1]); if (k) printf(T_HI "%s" T_TEXT "  %s\n", k->name, k->help); else printf("no such command\n"); return 0; }
    for (g = 0; grp[g]; g += 2) {
        printf(T_PC "%s" T_TEXT "\n", grp[g]);
        for (i = 0; i < ncmds; i++) { char t[40], l[300]; snprintf(t, 40, " %s ", cmds[i].name); snprintf(l, 300, " %s ", grp[g + 1]); if (find_cmd(cmds[i].name) == &cmds[i] && strstr(l, t)) printf(T_HI "  %-10s" T_TEXT "%s\n", cmds[i].name, cmds[i].help); }
    }
    printf(T_PC "LIVE PROGRAMS" T_TEXT "  (from /src/live and /home/programs/built-in, Wren and C)\n ");
    for (i = 0; i < ncmds; i++) if (cmds[i].owner && find_cmd(cmds[i].name) == &cmds[i]) printf(T_HI " %s" T_TEXT, cmds[i].name);
    printf("\n\n" T_SUB "Tab completes, arrows recall, PgUp/PgDn scroll, Ctrl+C stops, ; separates commands, command > file saves output, >> adds it." T_TEXT "\n");
    return 0;
}
static int c_ls(int c, char **v) {
    Entry *e; int n = list_dir(c > 1 ? v[1] : ".", &e), i;
    if (n < 0) return fail(c > 1 ? v[1] : ".");
    for (i = 0; i < n; i++) if (e[i].dir) printf(T_SUB "%04d-%02d-%02d %02d:%02d " T_PC "%10s  %s/" T_TEXT "\n", e[i].mod.year, e[i].mod.month, e[i].mod.day, e[i].mod.hour, e[i].mod.min, "dir", e[i].name);
        else printf(T_SUB "%04d-%02d-%02d %02d:%02d " T_TEXT "%10llu  %s\n", e[i].mod.year, e[i].mod.month, e[i].mod.day, e[i].mod.hour, e[i].mod.min, e[i].size, e[i].name);
    free(e); return 0;
}
static int c_cd(int c, char **v) { char a[512]; abs_path(a, c > 1 ? v[1] : exists("/home") == 2 ? "/home" : "/src"); if (exists(a) != 2) { printf(T_BAD "no such directory" T_TEXT "\n"); return 1; } strncpy(sys.cwd, a, 255); return 0; }
static int c_pwd(int c, char **v) { printf("%s\n", sys.cwd); return 0; }
i64 vault_open(char *b, size_t n);
static int c_cat(int c, char **v) { char *t; size_t n; i64 k; if (!need(c, 2, "cat <file>")) return 1; if (!(t = read_file(v[1], &n))) return fail(v[1]); k = vault_open(t, n); if (k > 8 && !memcmp(t, "FINGER1", 8)) { memset(t, 0, n); free(t); printf("The kept fingers: only the fingerprint reader reads them.\n"); return 1; } if (k < 0) { printf(T_BAD "%s is encrypted, and not by this PC." T_TEXT "\n", v[1]); free(t); return 1; } n = (size_t)k; fwrite(t, 1, n, stdout); if (n && t[n - 1] != '\n') printf("\n"); free(t); return 0; }
static void target(char *o, const char *src, const char *dst) { const char *b = strrchr(src, '/'); if (exists(dst) == 2) sprintf(o, "%s/%s", dst, b ? b + 1 : src); else strcpy(o, dst); }
static int c_cp(int c, char **v) { char t[600], a[512], b[512]; int n; if (!need(c, 3, "cp <from> <to>") || ro_at(v[2])) return 1; target(t, v[1], v[2]); abs_path(a, v[1]); abs_path(b, t); n = strlen(a); if (!strnicmp(a, b, n) && (!b[n] || b[n] == '/')) { printf(T_BAD "cannot copy something into itself" T_TEXT "\n"); return 1; } if (!copy_tree(a, b, 0)) return fail(v[1]); touched(b); return 0; }
static int c_mv(int c, char **v) { if (!need(c, 3, "mv <from> <to>")) return 1; if (c_cp(c, v)) return 1; if (!remove_path(v[1])) return fail(v[1]); touched(v[1]); return 0; }
static int c_rm(int c, char **v) {                                  /* /home and /src have a trash; -f: for good */
    char a[512], id[40]; int i, good = c > 1 && !strcmp(v[1], "-f"); if (!need(c, 2 + good, "rm [-f] <file or directory> ...   -f: for good, not into the trash") || ro_at(v[1 + good])) return 1;
    for (i = 1 + good; i < c; i++) { abs_path(a, v[i]); if (!strcmp(a, "/") || !stricmp(a, "/system") || !stricmp(a, "/system/snap") || !strnicmp(a, "/efi", 4)) { printf(T_BAD "%s is needed to start the machine" T_TEXT "\n", a); continue; } if (!strncmp(a, "/src/live/", 10) || is_builtin(a)) cc_unload(a); if (!good && trash_put(a, id, sizeof id)) continue; if (!remove_path(a)) fail(v[i]); }
    if (!sys.readonly) src_diff(0); return 0;
}
static int c_mkdir(int c, char **v) { if (!need(c, 2, "mkdir <dir>") || ro_at(v[1])) return 1; return make_dir(v[1]) ? 0 : fail(v[1]); }
static int c_echo(int c, char **v) { int i; for (i = 1; i < c; i++) printf("%s%s", v[i], i < c - 1 ? " " : ""); printf("\n"); return 0; }
static void walk(const char *d, const char *pat, int grep) {
    Entry *e; int n = list_dir(d, &e), i; char p[600];
    if (exists(d) == 1) { char *t = read_file(d, 0), *q, *z; int l = 1; for (q = t; q && *q; q = z ? z + 1 : 0, l++) { if ((z = strchr(q, '\n'))) *z = 0; if (strstr(q, pat)) printf(T_PC "%s" T_SUB ":%d: " T_TEXT "%.200s\n", d, l, q); if (!z) break; } free(t); return; }
    for (i = 0; i < n; i++) { snprintf(p, sizeof p, "%s/%s", strcmp(d, "/") ? d : "", e[i].name); if (grep) { if (e[i].dir || e[i].size < 2000000) walk(p, pat, 1); } else { if (strstr(e[i].name, pat)) printf("%s%s\n", p, e[i].dir ? "/" : ""); if (e[i].dir) walk(p, pat, 0); } check_break(); }
    if (n >= 0) free(e);
}
static int c_grep(int c, char **v) { if (!need(c, 2, "grep <text> [file or directory]")) return 1; walk(c > 2 ? v[2] : ".", v[1], 1); return 0; }
static int c_find(int c, char **v) { if (!need(c, 2, "find <part of name> [directory]")) return 1; walk(c > 2 ? v[2] : ".", v[1], 0); return 0; }
static int c_hex(int c, char **v) { u8 *t; size_t n, i, j; if (!need(c, 2, "hexdump <file>")) return 1; if (!(t = (u8 *)read_file(v[1], &n))) return fail(v[1]); for (i = 0; i < n; i += 16) { printf(T_SUB "%08x " T_TEXT, (u32)i); for (j = 0; j < 16; j++) if (i + j < n) printf(" %02x", t[i + j]); else printf("   "); printf(T_PC "  "); for (j = 0; j < 16 && i + j < n; j++) printf("%c", t[i + j] >= 32 && t[i + j] < 127 ? t[i + j] : '.'); printf(T_TEXT "\n"); } free(t); return 0; }
static int c_edit(int c, char **v) { go_tab("EDITOR"); if (c > 1) ed_open(v[1]); return 0; }
static int c_fix(int c, char **v) { if (!cc_errline) { printf("No compile error to fix.\n"); return 0; } { int l = cc_errline; char m[256], f[256]; strcpy(m, cc_errmsg); strcpy(f, cc_errfile); if (ed_open(f)) { Key k; char t[12]; memset(&k, 0, sizeof k); go_tab("EDITOR"); k.ctrl = 1; k.ch = 'g'; ed_key(k); k.ctrl = 0; snprintf(t, 12, "%d", l); { int i; for (i = 0; t[i]; i++) k.ch = t[i], ed_key(k); } k.ch = '\n'; ed_key(k); set_status(C_BAD, "line %d: %s", l, m); } } return 0; }
int c_lx(int c, char **v), c_claude(int c, char **v);
static int c_run(int c, char **v) { char a[512]; if (!need(c, 2, "run <file.py, .js, .lua, .c, .wren, or a program for Linux> [arguments]")) return 1; abs_path(a, v[1]); return cc_run(a, 0, c - 1, v + 1); }
static void join(char *o, int c, char **v, int from) { int i; o[0] = 0; for (i = from; i < c; i++) { if (strlen(o) + strlen(v[i]) > 76) break; strcat(o, v[i]); if (i < c - 1) strcat(o, " "); } }
void ask_settle(void);
static int c_build(int c, char **v) { char n[100]; ask_settle(); if (ed_modified()) { printf(T_GW "The editor has unsaved changes: press F3 then Ctrl+S first." T_TEXT "\n"); return 1; } join(n, c, v, 1); return !snap_update(n); }
static int c_diff(int c, char **v) { if (ro()) return 1; if (!src_diff(1)) printf("/src matches " T_HI "%s" T_TEXT "\n", sys.snapshot); return 0; }
static int c_snap(int c, char **v) {
    Snap *s; int n, i; char d[32];
    if (c > 2 && !strcmp(v[1], "delete")) ask_settle(); if (c > 2 && !strcmp(v[1], "delete")) return ro() || !snap_delete(v[2]);
    n = snap_list(&s); snap_default(d);
    printf(T_SUB "  %-10s %-17s %-10s %-6s %s" T_TEXT "\n", "SNAPSHOT", "CREATED", "FROM", "STATE", "NOTE");
    for (i = 0; i < n; i++) printf("%s%s %-10s %-17s %-10s %-6s %s%s" T_TEXT "\n", !strcmp(s[i].name, sys.snapshot) ? T_PC : !strcmp(s[i].state, "bad") ? T_BAD : T_TEXT, !strcmp(s[i].name, d) ? "*" : " ", s[i].name, s[i].date, s[i].parent, s[i].state, s[i].note, !strcmp(s[i].name, sys.snapshot) ? "  [running]" : "");
    printf(T_SUB "  * starts next.  rollback <name>   snap delete <name>   build [note]" T_TEXT "\n"); free(s); return 0;
}
static int c_rollback(int c, char **v) { Snap s; ask_settle(); if (c < 2) { if (snap_read(sys.snapshot, &s) && s.parent[0]) return !snap_rollback(s.parent); printf("usage: rollback <name>\n"); return 1; } return !snap_rollback(v[1]); }
static int c_theme(int c, char **v) { int i; if (c > 1) { if (!set_theme(v[1])) { printf(T_BAD "no theme called %s" T_TEXT "\n", v[1]); return 1; } settings_save(); return 0; } for (i = 0; i < theme_count(); i++) printf("%s%s" T_TEXT "\n", strcmp(theme_name(i), sys.theme) ? "  " : T_HI "> ", theme_name(i)); printf(T_SUB "theme <name>, F12 for the next one, or edit /src/config/themes.wren" T_TEXT "\n"); return 0; }
int screen_fit(int i), keep_it(int secs); void monitor_save(void);
static int c_res(int c, char **v) {
    int i, w, h, ow = sys.xres, oh = sys.yres; char *x;
    if (c < 2) { for (i = 0; i < mode_count(); i++) { mode_info(i, &w, &h); if (w) printf("%s%5d x %-5d" T_TEXT "%s", w == sys.xres && h == sys.yres ? T_HI ">" : " ", w, h, i % 4 == 3 ? "\n" : ""); } printf("\n" T_SUB "res 1920x1080   res auto" T_TEXT "\n"); return 0; }
    if (!strcmp(v[1], "auto")) w = h = 0; else if ((x = strchr(v[1], 'x'))) w = atoi(v[1]), h = atoi(x + 1); else { printf("usage: res <width>x<height> or res auto\n"); return 1; }
    if (!set_resolution(w, h)) { printf(T_BAD "This screen or its firmware does not offer %s. See: res" T_TEXT "\n", v[1]); return 1; }
    if (c > 2 && !strcmp(v[2], "keep")) { settings_save(); if (screen_fit(0) >= 0) monitor_save(); return 0; }
    if (screen_fit(0) >= 0) { if (keep_it(15)) monitor_save(), printf("Saved: %dx%d\n", sys.xres, sys.yres); else set_resolution(ow, oh), printf("Went back to %dx%d\n", sys.xres, sys.yres); return 0; }      /* the graphics card's own screens */
    printf(T_HI "Keep this resolution? Press Y within 10 seconds." T_TEXT "\n"); redraw();
    { Key k = getkey(10000); if (k.ch == 'y' || k.ch == 'Y') { settings_save(); printf("Saved: %dx%d\n", sys.xres, sys.yres); } else { set_resolution(ow, oh); printf("Went back to %dx%d\n", ow, oh); } }
    return 0;
}
int c_letters(int c, char **v), c_scanlines(int c, char **v), c_topbar(int c, char **v), c_share(int c, char **v), c_cable(int c, char **v), c_lights(int c, char **v), c_led(int c, char **v), c_kbflash(int c, char **v);
static int c_font(int c, char **v) { if (c < 2) { printf("font size is %d px. Use: font 14 | 16 | 18 | 20 | 22 | 24 | 28 | 32 | 36 | 40 | 48 | auto, or pinch, or Ctrl with + - 0\n", sys.fh); return 0; } set_font(atoi(v[1])); settings_save(); return 0; }
static int c_keymap(int c, char **v) { if (c < 2) { printf("keyboard is %s. Use: keymap us | no | no-mac (Apple's Norwegian keyboard)\n", sys.keymap); if (!strcmp(sys.keymap, "no")) printf(T_SUB "AltGr+, and AltGr+. type < and > if the key next to Z does not." T_TEXT "\n"); return 0; } if (!set_keymap(v[1])) { printf("us, no or no-mac\n"); return 1; } settings_save(); return 0; }
static int c_clear(int c, char **v) { term_clear(); return 0; }
static int c_date(int c, char **v) { Clock t = now(); printf("%04d-%02d-%02d %02d:%02d:%02d\n", t.year, t.month, t.day, t.hour, t.min, t.sec); return 0; }
int c_lag(int c, char **v); int c_monitor(int c, char **v); int c_hardware(int c, char **v);
int c_hello(int c, char **v); static int c_sysinfo(int c, char **v) {
    printf(T_SUB "%-10s" T_HI "%s %s" T_TEXT "  snapshot %s%s\n", "system", OS_NAME, OS_VERSION, sys.snapshot, sys.safemode ? "  SAFE MODE" : "");
    printf(T_SUB "%-10s" T_TEXT "%s\n" T_SUB "%-10s" T_TEXT "%s\n" T_SUB "%-10s" T_TEXT "%d MB, %d MB in use by sildenOS\n", "cpu", sys.cpu, "firmware", sys.firmware, "memory", (int)(sys.mem_total >> 20), (int)(mem_used() >> 20));
    fs_stat(); printf(T_SUB "%-10s" T_TEXT "%d MB, %d MB free%s\n" T_SUB "%-10s" T_TEXT "%dx%d, %dx%d characters\n", "disk", (int)(sys.disk_total >> 20), (int)(sys.disk_free >> 20), sys.readonly ? " (read-only)" : "", "screen", sys.xres, sys.yres, sys.cols, sys.rows); { u64 ht, hf; int home_space(u64 *, u64 *); if (home_space(&ht, &hf)) printf(T_SUB "%-10s" T_TEXT "%d MB, %d MB free, STDfs\n", "/home", (int)(ht >> 20), (int)(hf >> 20)); } return 0;
}
static int c_modules(int c, char **v) { char n[64][64]; int i, k = cc_modules(n, 64); for (i = 0; i < k; i++) printf("  %s\n", n[i]); printf(T_SUB "%d live files loaded" T_TEXT "\n", k); return 0; }
static int c_unload(int c, char **v) { char a[512], p[600]; if (!need(c, 2, "unload <file in /src/live>")) return 1; snprintf(p, sizeof p, "/src/live/%s%s", v[1], strchr(v[1], '.') ? "" : ".wren"); abs_path(a, p); if (!exists(a) && !strchr(v[1], '.')) { snprintf(p, sizeof p, "/src/live/%s.c", v[1]); abs_path(a, p); } cc_unload(a); return 0; }
static int c_reboot(int c, char **v) { if (ed_modified() && (c < 2 || strcmp(v[1], "now"))) { printf(T_GW "The editor has unsaved changes. Save with F3, Ctrl+S or type: %s now" T_TEXT "\n", v[0]); return 1; } reboot(!strcmp(v[0], "poweroff") ? 2 : 0); return 0; }
static int c_disks(int c, char **v) { cmd_disks(); return 0; }

void shell_init(void) {
    static const struct { const char *n, *h; CmdFn f; } t[] = {
        { "edit", "open the editor, or a file in it", c_edit }, { "run", "run a .py, .js, .lua, .c or .wren file", c_run }, { "fix", "open the editor at the last compile error", c_fix }, { "diff", "what changed in /src since this snapshot", c_diff },
        { "build", "save your changes in /src as the next snapshot (update1, update2, ...), rebuilding the kernel if needed", c_build }, { "update", "is there a new version of sildenOS on the internet? Then install it", c_update }, { "modules", "list loaded live files", c_modules }, { "unload", "remove a live file until next start", c_unload },
        { "snap", "list snapshots; snap delete <name>", c_snap }, { "rollback", "go back to a snapshot (default: the one before this)", c_rollback }, { "install", "install sildenOS on an internal disk (erases it)", cmd_install }, { "reboot", "restart", c_reboot }, { "restart", "the same as reboot", c_reboot }, { "poweroff", "turn the machine off", c_reboot },
        { "windows", "the windows on every workspace, and where they are (Alt+Tab shows them); windows go <number>", tiles_command },
        { "monitor", "a second screen: monitor window, or both | beside | only | laptop, and monitor find for one plugged in just now (Start+M). monitor turn: a screen upside down (Start+T)", c_monitor },
        { "claude", "Claude Code on this PC; claude connect makes it one you can choose on claude.ai/code; claude help", c_claude },
        { "gpu", "the NVIDIA card for Steam: gpu check only looks whether this PC is ready", c_gpu },
        { "steam", "Steam and its games; the first time it is fetched from Valve", c_steam },
        { "discord", "Discord's own program for Linux, in a tab of its own", c_discord },
        { "tools", "git, gcc, Python and more, to build programs with: tools install", c_tools },
        { "lx", "a program for Linux, without Linux: lx <command>, or only lx for its shell", c_lx },
        { "js", "JavaScript on web pages: js on | off | log, or js <code>", c_js }, { "lag", "what kept this PC busy in the first two minutes after the start", c_lag }, { "log", "what happened since the start; log last: the start before (after a freeze)", c_log }, { "programs", "what is in /home/programs: programs open | stop | boot | new <name>", c_programs }, { "pkill", "stop a program: pkill network_tool (kill does the same)", c_pkill }, { "kill", "the same as pkill", c_pkill }, { "plist", "what is running: ID, processor use, memory; plist <name>", c_plist }, { "user", "your name and password: user new | password | name | remove", c_user }, { "lock", "lock the PC (or Start+L); lock after 10: by itself after 10 minutes", c_lock }, { "browser", "Firefox or sildenWEB: browser firefox | silden | boot | share | install", c_browser }, { "web", "open the browser: web <address or search words>", c_web }, { "linux", "the Linux that Firefox runs in: linux status | stop | test", c_linux }, { "theme", "list themes or switch (also in the SYSTEM tab)", c_theme }, { "res", "list resolutions or switch", c_res }, { "video", "screen speed test; video fast | safe", c_video }, { "font", "text size: 16 20 24 32 auto", c_font }, { "keymap", "keyboard layout: us, no", c_keymap }, { "keyboard", "built-in keyboard driver: keyboard own | firmware", c_keyboard }, { "wifi", "Wi-Fi: wifi scan, wifi connect, wifi off, wifi log", c_wifi }, { "bluetooth", "keyboards and mice on Bluetooth: bluetooth add, bluetooth remove, bluetooth off", c_bluetooth }, { "mouse", "pointer and touchpad: mouse speed 1-40, mouse off, mouse log", c_mouse }, { "cookies", "cookies kept for web sites; cookies clear [site]", c_cookies }, { "clear", "empty the terminal", c_clear },
        { "ls", "list a directory", c_ls }, { "cd", "change directory", c_cd }, { "pwd", "show current directory", c_pwd }, { "cat", "print a file", c_cat }, { "cp", "copy files or directories", c_cp }, { "mv", "move or rename", c_mv }, { "trash", "what was deleted: trash back <number> | delete <number> | empty", c_trash }, { "letters", "smooth letters, those of an old terminal, or a font of your own: letters smooth | pixel | <font.ttf>", c_letters }, { "scanlines", "the dark lines of an old screen: scanlines on | off", c_scanlines }, { "kbflash", "a new firmware for a GMMK Pro keyboard; saves the old one first: kbflash <file.bin> | save", c_kbflash }, { "led", "the lights in the case: led white, led pulse blue, led static vaporwave, led brightness 40, led off", c_led }, { "lights", "the lights in the case: lights window, scan, all static ff8800, all off", c_lights }, { "share", "the screen that Discord sees: share stop ends that", c_share }, { "topbar", "what stands in the top bar: in the middle of a wide screen, or at its edges: topbar centered | edges", c_topbar }, { "wallpaper", "the picture behind the terminals: wallpaper [name | off | next]", c_wallpaper }, { "play", "music: play <file.mp3 or .wav>, play pause, play stop", c_play }, { "volume", "how loud: volume 60, volume +10, volume mute, volume on", c_volume }, { "sound", "the sound chip; sound test, sound output, sound input (microphones), sound blips on or off, sound jingle on or off", c_sound }, { "record", "record <file.wav> [seconds]: what the microphone hears", c_record }, { "brightness", "of the screen, where the firmware can: brightness 60", c_brightness }, { "rm", "delete, into the trash; rm -f: for good", c_rm }, { "mkdir", "make a directory", c_mkdir },
        { "find", "find files by name", c_find }, { "grep", "search for text in files", c_grep }, { "hexdump", "show bytes", c_hex }, { "echo", "print text", c_echo },
        { "alias", "make your own command: alias ll=\"ls /home\"; kept after restart", c_alias }, { "unalias", "remove an alias", c_unalias },
        { "net", "connection status; net dns <address>", c_net }, { "cable", "the network on the cable, beside Wi-Fi: cable 10.0.0.1/24 | off", c_cable }, { "fingerprint", "opens the lock screen with a finger: fingerprint add | test | remove", c_fingerprint }, { "testlink", "another PC on your network tests this one: testlink on | off", c_testlink }, { "firewall", "what may pass in and out: firewall allow | block tcp 8080", c_firewall }, { "ping", "test a connection", c_ping }, { "dns", "look up a host name", c_dns }, { "get", "download a web address to a file", c_get }, { "forgot", "from the USB stick: remove a forgotten password from the installed sildenOS", cmd_forgot }, { "upgrade", "from USB: update an installed sildenOS, keeping its files", cmd_upgrade },
        { "cores", "the processor's cores and threads: cores [all | cores | off | test]", c_cores }, { "sleep", "save everything and switch off; starts where you left off", c_sleep }, { "lid", "what closing the lid does: lid sleep | lid nothing", c_lid }, { "battery", "charge, time left and battery health", c_battery }, { "temp", "processor temperature and fan speed", c_temp }, { "power", "how fast the processor may run, and what it uses: power auto | quiet | full", c_power }, { "fan", "fan control: fan auto | max | firmware | test", c_fan }, { "setup", "the menu of the installer (USB stick)", c_setup }, { "repair", "from the USB stick: the way an installed sildenOS starts", cmd_repair },
        { "help", "this list", c_help }, { "sysinfo", "machine details", c_sysinfo }, { "hello", "the herring, and what PC this is: hello on | off, for new terminals", c_hello }, { "hardware", "what this PC is made of, and what sildenOS can use; for a photo", c_hardware }, { "notify", "the last notifications: notify clear | on | off, or notify <text>", c_notify }, { "screenshot", "a picture of the screen: screenshot [area | <file.png>]", c_screenshot }, { "draw", "draw on the screen, then take a picture of it (Start+Shift+D)", c_draw }, { "disks", "list disks", c_disks }, { "date", "date and time", c_date } };
    int i; for (i = 0; i < (int)(sizeof t / sizeof *t); i++) add_command(t[i].n, t[i].h, t[i].f);
    { void lang_init(void); lang_init(); } windows_init(); { void drives_init(void), zip_init(void), home_cmds(void), logs_init(void); logs_init(); drives_init(); { void devices_init(void); devices_init(); } home_cmds(); zip_init(); } ui_init(); safe_chrome = sys.chrome;
    add_tab("TERMINAL", no_draw, 0); add_tab("EDITOR", ed_draw, ed_key); add_tab("SNAPSHOTS", snap_draw, snap_key); add_tab("SYSTEM", system_draw, system_key);
    sys.status_col = C_TEXT;
}
