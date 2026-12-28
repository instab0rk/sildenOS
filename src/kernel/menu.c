/* The menus of the top bar, and the power window in the middle of the screen (Start+P). The interface (ui.wren, or chrome.c) says with hotspot() where
 * the parts of the bar are. A right-click, a click or a tap on one opens its menu here. What changes a setting is done with the command that the
 * terminal has for it, as in SETTINGS (settings.c). */
#include "kernel.h"
void hotspot_only_bar(int all); int hotspot_at(int x, int y); void scroll_off(void); void lock_soon(void); void settings_open(int c); void setting_do(const char *c, const char *name); int user_have(int *minutes); int power_mode(void); int fan_policy(void); int lid_action(void);
int wifi_wanted(char *land, char *name); const char *wifi_heard(int i, int *percent, int *now); int firewall_on(void); int net_link(char *o, int n, int *percent); void net_status(char *o, int n); int battery(int *flags, int *minutes); int temperature(int *fan); int firefox_tab(void); void firefox_open(const char *what); int utf8_next(const char **s);
int tray_on;                                                        /* 1 a menu, 2 the power window, 3 the frame of a screenshot (shot.c), 4 quick settings (quick.c), 5 the calendar (cal.c), 6 Bluetooth (btwin.c), 7 the screens (monwin.c) */
enum { LINE, HEAD, DO, SHOW, OPEN, SET, NEWTERM, SEARCH, WEB, LOCK, POWERW, TAB, NOTE, CAL, QUICK };       /* DO quietly, SHOW in the terminal, OPEN something with a tab of its own */
static struct { int what, arg, mark; char name[64], cmd[90]; } it[32]; static int n, sel, part_; static Rect win; static u64 opened;
static int full(void) { return !sys.safemode && !sys.installer; }
static int has(const char *name) { int i; for (i = 0; i < ncmds; i++) if (!strcmp(cmds[i].name, name)) return 1; return 0; }
static void add(int what, int arg, const char *cmd, int mark, const char *f, ...) { va_list ap; if (n == 32) return; it[n].what = what; it[n].arg = arg; it[n].mark = mark; snprintf(it[n].cmd, 90, "%s", cmd); va_start(ap, f); vsnprintf(it[n].name, 64, f, ap); va_end(ap); n++; }
static void line(void) { if (n && it[n - 1].what != LINE) add(LINE, 0, "", 0, ""); }
static int can(int i) { return i >= 0 && i < n && it[i].what > HEAD; }

/* ---- what is in them. mark: 1 is so now, 0 could be, -1 is not a choice ---- */
static void speeds(void) { int m = power_mode(); if (!full()) return; add(DO, 0, "power quiet", m == 0, "Speed: quiet and cool"); add(DO, 0, "power auto", m == 1, "Speed: automatic"); add(DO, 0, "power full", m == 2, "Speed: as fast as it can"); }
static void network(void) {
    char l[80], s[40], land[8], name[40]; int pc, i, k, w = full() ? wifi_wanted(land, name) : -1, on, now; const char *q; net_link(l, sizeof l, &pc); net_status(s, sizeof s); add(HEAD, 0, "", -1, "%.40s", l); add(HEAD, 0, "", -1, pc >= 0 ? "%s, signal %d%%" : "%s", s, pc); line();
    if (w >= 0) {
        add(DO, 0, "wifi on", w == 1, "Wi-Fi on"); add(DO, 0, "wifi off", w == 0, "Wi-Fi off"); line();
        for (i = k = 0; w && k < 8 && (q = wifi_heard(i, &on, &now)); i++) { char c[90]; int j; if (!*q || strpbrk(q, "\"\1")) continue; snprintf(c, sizeof c, "wifi connect \"%s\"", q); for (j = 0; j < n && strcmp(it[j].cmd, c); j++); if (j < n) continue; add(now ? HEAD : SHOW, 0, c, now, "%.32s  %d%%", q, on); k++; }      /* a network with several stations only once: the strongest */
        add(SHOW, 0, "wifi connect", -1, "Look for networks ..."); line();
    }
    add(SHOW, 0, "net", -1, "Details of the connection"); add(DO, 0, firewall_on() ? "firewall off" : "firewall on", firewall_on(), "Firewall"); if (full()) add(OPEN, 0, "network_tool", -1, "NETWORK_TOOL"); line(); add(SET, 4, "", -1, "Network settings ...");
}
static void load(void) { add(HEAD, 0, "", -1, "Processor %d%%, %d of %d threads", cpu_usage(), sys.busy, sys.cpus); add(HEAD, 0, "", -1, "Memory %d of %d MB", (int)(mem_used() >> 20), (int)(sys.mem_total >> 20)); line(); if (full()) add(OPEN, 0, "sildscope", -1, "SILDSCOPE: what is running"); add(SHOW, 0, "plist", -1, "List of what is running"); line(); speeds(); line(); add(SET, 3, "", -1, "Power settings ..."); }
static void heat(void) { int f, t = temperature(&f), m = full() ? fan_policy() : -1; add(HEAD, 0, "", -1, f >= 0 ? "%d\xc2\xb0""C, fan %d turns a minute" : "%d\xc2\xb0""C", t, f); line(); if (m >= 0) { add(DO, 0, "fan auto", m == 1, "Fan: automatic"); add(DO, 0, "fan max", m == 2, "Fan: extra cooling"); add(DO, 0, "fan firmware", m == 0, "Fan: only the laptop itself"); line(); } speeds(); line(); add(SET, 3, "", -1, "Power settings ..."); }
static void bat(void) {
    int f, m, p = battery(&f, &m); if (m >= 0) add(HEAD, 0, "", -1, "%d%%, %d:%02d %s", p, m / 60, m % 60, f & 1 ? "until full" : "left"); else add(HEAD, 0, "", -1, "%d%%, %s", p, f & 1 ? "charging" : f & 4 ? "on battery" : "on mains"); line(); add(SHOW, 0, "battery", -1, "Details of the battery"); line(); speeds(); line();
    if (full()) { add(DO, 0, "lid sleep", lid_action() != 0, "Closing the lid: sleep"); add(DO, 0, "lid nothing", !lid_action(), "Closing the lid: nothing"); line(); } add(SET, 3, "", -1, "Power settings ...");
}
static void clock_(void) {
    static const char *const day[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" }, *const mon[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" }; static const int mm[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    Clock c = now(); int k = (c.month + 11) % 12, y = c.year - (c.month < 3); add(HEAD, 0, "", -1, "%s %d %s %d", day[(y + y / 4 - y / 100 + y / 400 + mm[k] + c.day) % 7], c.day, mon[k], c.year); { int t = (int)(ticks_ms() / 60000); add(HEAD, 0, "", -1, "Running for %d:%02d hours", t / 60, t % 60); } line(); { char t[64]; for (k = 0; k < 6 && notify_get(k, t, sizeof t); k++) add(NOTE, k, "", k < notify_new, "%s", t); if (k) { add(DO, 0, "notify clear", -1, "Clear the notifications"); line(); } notify_new = 0; } add(CAL, 0, "", -1, "Calendar and reminders ..."); if (has("clock")) add(SHOW, 0, "clock", -1, "Big clock"); if (full()) add(SHOW, 0, "update", -1, "Is there a new version?");
}
static void bar(void) { int m; add(NEWTERM, 0, "", -1, "New terminal"); add(SEARCH, 0, "", -1, "Search ..."); if (firefox_tab()) add(WEB, 0, "", -1, "Firefox"); line(); add(TAB, 0, "", -1, "Overview of the PC"); add(QUICK, 0, "", -1, "Quick settings ..."); if (full()) add(DO, 0, "wallpaper next", -1, "Next wallpaper"); add(SET, 0, "", -1, "Themes and text ..."); add(SET, -1, "", -1, "Settings ..."); line(); if (user_have(&m)) add(LOCK, 0, "", -1, "Lock"); add(POWERW, 0, "", -1, "Power ..."); }

static void open_(int key) {
    int i, w = 0; n = 0; part_ = key; spot_on = 0; opened = ticks_ms(); if (key == K_POWER) { power_window(); return; } if (key == K_BARQUICK) { quick_open(); return; } if (key == K_BARBT) { bt_window(); return; }
    if (key == K_BARNET) network(); else if (key == K_BARLOAD) load(); else if (key == K_BARHEAT) heat(); else if (key == K_BARBAT) bat(); else if (key == K_BARCLOCK) clock_(); else bar();
    if (n && it[n - 1].what == LINE) n--; for (i = 0; i < n; i++) { const char *s = it[i].name; int k = 0; while (*s) utf8_next(&s), k++; if (k > w) w = k; }
    if (n > sys.rows - 4) n = sys.rows - 4; w += 7; win = rect(sys.mx - 2, 1, w, n + 2); if (win.x + w > sys.cols) win.x = sys.cols - w; if (win.x < 0) win.x = 0; for (sel = 0; sel < n && !can(sel); sel++); tray_on = 1; klog("menu: %s\n", n ? it[0].name : "");
}

/* ---- the power window ---- */
static const struct { const char *name, *key, *cmd, *help; } pw[] = { { "LOCK", "L", 0, "Everything keeps running behind the password" }, { "SLEEP", "S", "sleep", "Saves everything and switches off. Goes on next time" }, { "RESTART", "R", "reboot now", "Closes everything and starts again" }, { "POWER OFF", "P", "poweroff now", "Closes everything and switches off" } };
#define NPW 4
static int asked; static char note[100];
void power_window(void) { tray_on = 2; spot_on = 0; asked = -1; note[0] = 0; { int m; sel = !user_have(&m); } opened = ticks_ms(); klog("menu: the power window\n"); }
static void power_do(int i) {
    int m; sel = i; if (!i && !user_have(&m)) { strcpy(note, "No password yet: SETTINGS, User and lock, makes one"); return; }
    if (i > 1 && ed_modified() && asked != i) { asked = i; strcpy(note, "Unsaved changes in the editor: press again to lose them"); return; }
    tray_on = 0; klog("menu: %s\n", pw[i].name); if (!i) { lock_soon(); return; } redraw(); spot_command(pw[i].cmd, 0);
}
static Rect button(int i) { int narrow = win.w < 66; return rect(win.x + 2 + i * (narrow ? 13 : 16), win.y + 2, narrow ? 13 : 15, 5); }
static void power_draw(void) {
    int i, w = sys.cols < 72 ? 58 : 67; const char *s; win = rect((sys.cols - w) / 2, (sys.rows - 12) / 2, w, 12); if (win.x < 0) win.x = 0; if (win.y < 1) win.y = 1; fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, "POWER");
    for (i = 0; i < NPW; i++) { Rect r = button(i); int on = i == sel, bg = on ? C_TEXT : C_NODE, fg = on ? C_BACK : C_TEXT; fill(r, ' ', fg, bg); box(r, on ? C_TEXT : C_LINE, bg, 0); text(r.x + (r.w - (int)strlen(pw[i].name)) / 2, r.y + 2, fg, bg, "%s", pw[i].name); }
    s = note[0] ? note : pw[sel].help; i = win.w - 4; text(win.x + 2 + ((int)strlen(s) < i ? (i - (int)strlen(s)) / 2 : 0), win.y + 8, note[0] ? C_GW : C_TEXT, C_NODE, "%.*s", i, s); text(win.x + 2, win.y + 10, C_SUB, C_NODE, "\xe2\x86\x90\xe2\x86\x92 choose  Enter does it  Esc closes");
}

/* ---- both ---- */
void tray_draw(void) {                                             /* at the end of redraw() */
    int i; if (!tray_on) return; scroll_off(); hotspot_only_bar(tray_on == 2); if (tray_on == 2) { power_draw(); return; } if (tray_on == 4) { quick_draw(); return; } if (tray_on == 5) { cal_draw(); return; } if (tray_on == 6) { bt_window_draw(); return; } if (tray_on == 7) { mon_draw(); return; }
    fill(win, ' ', C_TEXT, C_NODE); box(win, C_TEXT, C_NODE, 0);
    for (i = 0; i < n; i++) {
        int y = win.y + 1 + i, on = i == sel, bg = on ? C_INPUT : C_NODE, x; if (it[i].what == LINE) { for (x = 1; x < win.w - 1; x++) put(win.x + x, y, 0x2500, C_LINE, C_NODE); continue; }
        fill(rect(win.x + 1, y, win.w - 2, 1), ' ', C_TEXT, bg); if (it[i].mark > 0) put(win.x + 2, y, 0x2022, C_OK, bg); text(win.x + 4, y, it[i].what == HEAD ? C_SUB : on ? C_HI : C_TEXT, bg, "%s", it[i].name);
    }
}
static void pick(int i) {
    int what, arg; char c[90], name[64]; if (!can(i)) return; what = it[i].what; arg = it[i].arg; strcpy(c, it[i].cmd); strcpy(name, it[i].name); tray_on = 0; klog("menu: picks %s\n", name);
    if (what == DO) { if (!strcmp(c, "wifi on")) { set_status(C_SUB, "One moment ..."); redraw(); } setting_do(c, !strcmp(c, "firewall off") ? "The firewall is off until the next start" : !strcmp(c, "firewall on") ? "The firewall is on" : name); }
    else if (what == SHOW || what == OPEN) spot_command(c, what == SHOW); else if (what == SET) settings_open(arg); else if (what == NEWTERM) { go_tab("TERMINAL"); term_new(); } else if (what == WEB) firefox_open(0); else if (what == LOCK) lock_soon(); else if (what == POWERW) power_window(); else if (what == NOTE) notify_open(arg); else if (what == CAL) cal_open(); else if (what == QUICK) quick_open(); else if (what == TAB) spot_command("settings overview", 0);
    else if (what == SEARCH) { Key k; memset(&k, 0, sizeof k); k.key = K_SEARCH; spot_key(k); }
}
static int inside(Rect r) { return sys.mx >= r.x && sys.my >= r.y && sys.mx < r.x + r.w && sys.my < r.y + r.h; }
/* before anything else gets the key. 1: done with it */
int tray_key(Key k) {
    int i, d; if (k.key == K_RCLICK && tray_on != 2 && (i = hotspot_at(sys.mx, sys.my)) >= K_POWER) k.key = i;      /* the right button does the same as the left one */
    if (k.key >= K_POWER && k.key <= K_BAR) { if (tray_on && part_ == k.key) { if (ticks_ms() - opened > 450) tray_on = 0; } else open_(k.key); return 1; }      /* a double click does not close it again */
    if (tray_on == 4 && quick_key(k)) return 1; if (tray_on == 5 && cal_key(k)) return 1; if (tray_on == 6 && bt_window_key(k)) return 1; if (tray_on == 7 && mon_key(k)) return 1;
    if (!tray_on) return 0; if (k.key == K_F12 || k.key == K_ZOOMIN || k.key == K_ZOOMOUT) { if (tray_on != 2) tray_on = 0; return 0; }
    if (k.key == K_CLICK || k.key == K_DCLICK) {
        if (tray_on == 2) { for (i = 0; i < NPW; i++) if (inside(button(i))) { power_do(i); return 1; } if (!inside(win) && ticks_ms() - opened > 450) tray_on = 0; return 1; }
        if (tray_on > 3) { if (ticks_ms() - opened > 450) tray_on = 0; return 1; } i = sys.my - win.y - 1; if (!inside(win)) tray_on = 0; else pick(i); return 1;
    }
    if (k.key == K_RCLICK) { tray_on = 0; return 1; } if (k.key == K_ESC || (k.ctrl && k.ch == 'c')) { tray_on = 0; return 1; } if (tray_on > 3 && k.key != K_CLICK && k.key != K_DCLICK && !k.logo && !(k.ctrl && k.ch == ' ') && !(k.key >= K_F1 && k.key <= K_F11) && k.key != K_SEARCH) return 1; if (k.key == K_DRAG || k.key == K_DROP || k.key == K_HOLD) return 1;
    if (k.logo || k.key == K_SEARCH || (k.ctrl && k.ch == ' ') || (k.key >= K_F1 && k.key <= K_F11)) { int own = tray_on == 2 ? 'p' : tray_on == 4 ? 'a' : tray_on == 5 ? 'c' : tray_on == 6 ? 'k' : 0; tray_on = 0; return k.logo && own && k.ch == own; }      /* that key goes somewhere else */
    if (tray_on == 2) {
        if (k.key == K_LEFT || k.key == K_UP || (k.ch == 9 && k.shift)) sel = (sel + NPW - 1) % NPW, note[0] = 0, asked = -1; else if (k.key == K_RIGHT || k.key == K_DOWN || k.ch == 9) sel = (sel + 1) % NPW, note[0] = 0, asked = -1; else if (k.ch == '\n') power_do(sel);
        else for (i = 0; i < NPW; i++) if (!k.ctrl && !k.alt && k.ch < 128 && toupper(k.ch) == pw[i].key[0]) { power_do(i); break; } return 1;
    }
    d = k.key == K_UP || k.key == K_WHEELUP ? -1 : k.key == K_DOWN || k.key == K_WHEELDOWN || k.ch == 9 ? 1 : 0; if (d) { for (i = sel + d; i >= 0 && i < n && !can(i); i += d); if (can(i)) sel = i; } if (k.ch == '\n') pick(sel); return 1;
}
