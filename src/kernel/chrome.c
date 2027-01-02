/* The built-in interface: used in safe mode, and whenever /src/live/ui.wren is missing or stops with an error. */
#include "silden.h"
int status_age(void); const char *linux_window(const char *tab, int most);
extern char user_name[]; extern int notify_new;

static void bar(int x, int y, int w, int pct) {
    int i, n = w * pct / 100;
    if (pct > 100) n = w;
    for (i = 0; i < w; i++) put(x + i, y, i < n ? 0x2588 : 0x2591, i < n ? pct > 85 ? C_BAD : C_OK : C_UNK, C_BACK);
}
static int row(int x, int y, const char *k, int col, const char *v) { text(x, y, C_SUB, C_BACK, "%-9s", k); text(x + 10, y, col, C_BACK, "%.22s", v); return y + 1; }

static void stats(Rect r) {
    Sys *s = os(); int x = r.x + 2, y = r.y + 2, w = r.w - 4, p; char b[80]; u64 t = ticks_ms() / 1000;
    fill(r, ' ', C_TEXT, C_BACK); box(r, C_LINE, C_BACK, "LIVE_STATS");
    { char who[60]; snprintf(who, 60, "%s@sildenOS", user_name); y = row(x, y, "HOST", C_PC, who); }
    y = row(x, y, "SNAPSHOT", C_HI, s->snapshot);
    y = row(x, y, "SOURCE", s->readonly ? C_SUB : s->dirty ? C_GW : C_OK, s->readonly ? "read-only disc" : s->dirty ? "unsaved changes" : "clean");
    snprintf(b, sizeof b, "%d loaded", s->nmodules); y = row(x, y, "LIVE", C_TEXT, b);
    snprintf(b, sizeof b, "%dd %02d:%02d:%02d", (int)(t / 86400), (int)(t / 3600 % 24), (int)(t / 60 % 60), (int)(t % 60)); y = row(x, y, "UPTIME", C_TEXT, b);
    net_status(b, sizeof b); y = row(x, y, "NETWORK", b[0] >= '0' && b[0] <= '9' ? C_OK : C_SUB, b);
    { int on = fw_status(b, sizeof b); y = row(x, y, "FIREWALL", on ? C_OK : C_BAD, b); }
    y++;
    { u8 h[120]; int n = cpu_history(h, w), i, c = cpu_usage(); static const int lv[] = { ' ', 0x2581, 0x2582, 0x2583, 0x2584, 0x2585, 0x2586, 0x2587, 0x2588 };
      text(x, y++, C_SUB, C_BACK, "CPU     %s%3d%%" T_SUB "  %d of %d threads", c > 85 ? T_BAD : T_TEXT, c, s->busy, s->cpus);
      for (i = 0; i < n; i++) put(x + w - n + i, y, lv[(h[i] * 8 + 50) / 100], h[i] > 85 ? C_BAD : C_OK, C_BACK);
      for (i = 0; i < w - n; i++) put(x + i, y, ' ', C_TEXT, C_BACK);
      y++; text(x, y++, C_SUB, C_BACK, "%.*s", w, s->cpu); y++; }
    p = s->mem_total ? (int)(mem_used() * 100 / s->mem_total) : 0;
    text(x, y++, C_SUB, C_BACK, "MEMORY  " T_TEXT "%d / %d MB", (int)(mem_used() >> 20), (int)(s->mem_total >> 20)); bar(x, y++, w, p); y++;
    { u64 dt = s->disk_total, df = s->disk_free; int home_space(u64 *, u64 *); home_space(&dt, &df); p = dt ? (int)((dt - df) * 100 / dt) : 0;
    text(x, y++, C_SUB, C_BACK, "DISK    " T_TEXT "%d / %d MB", (int)((dt - df) >> 20), (int)(dt >> 20)); } bar(x, y++, w, p); y++;
    snprintf(b, sizeof b, "%dx%d", s->xres, s->yres); y = row(x, y, "SCREEN", C_TEXT, b);
    snprintf(b, sizeof b, "%dx%d  %d px", s->cols, s->rows, s->fh); y = row(x, y, "TEXT", C_TEXT, b);
    y = row(x, y, "THEME", C_TEXT, s->theme);
    y = row(x, y, "KEYBOARD", C_TEXT, s->keymap);
    { int f, t = temperature(&f); if (t >= 0) { if (f >= 0) snprintf(b, sizeof b, "%d\xc2\xb0""C  fan %d", t, f); else snprintf(b, sizeof b, "%d\xc2\xb0""C", t); y = row(x, y, "TEMP", t >= 90 ? C_BAD : t >= 70 ? C_GW : C_TEXT, b); } }
    { int f, m, p = battery(&f, &m);
      if (p >= 0) { if (m >= 0) snprintf(b, sizeof b, "%d%% %s %d:%02d", p, f & 1 ? "full in" : "left", m / 60, m % 60); else snprintf(b, sizeof b, "%d%% %s", p, f & 1 ? "charging" : f & 4 ? "on battery" : "on mains");
                    y = row(x, y, "BATTERY", f & 8 ? C_BAD : f & 1 ? C_OK : C_TEXT, b); } }
}

/* one part of the top bar, w wide, to the left of the one before, with a line between them; gives its first column */
static int at; static int part(int w, int key) { if (at < os()->cols) put(at - 2, 0, 0x2502, C_LINE, C_NODE); at -= 3 + w; hotspot(rect(at - 1, 0, w + 2, 1), key); return at; }

static void chrome(void) {
    Sys *s = os(); int i, x, W = s->cols, H = s->rows, many = tiles_count() != 1, side = W >= 120 && s->tab && !many && strcmp(s->tabs[s->tab].name, "EDITOR") && strcmp(s->tabs[s->tab].name, "WEB") && strcmp(s->tabs[s->tab].name, "STEAM") && strcmp(s->tabs[s->tab].name, "DISCORD") && strncmp(s->tabs[s->tab].name, "WINDOW", 6)  ? s->tabs[s->tab].panel ? s->tabs[s->tab].panel : 36 : 0; Clock c = now(); Rect r;
    fill(rect(0, 0, W, 1), ' ', C_TEXT, C_NODE);
    hotspot(rect(0, 0, W, 1), K_BAR);                              /* right-click, click or tap: windows.c; what comes later lies on top */
    at = W + 2; text(part(1, K_POWER), 0, C_HI, C_NODE, "\xe2\x8f\xbb"); text(part(1, K_BARQUICK), 0, C_HI, C_NODE, "\xe2\x89\xa1");
    text(part(notify_new ? 22 : 20, K_BARCLOCK), 0, C_TEXT, C_NODE, "%s%04d-%02d-%02d  %02d:%02d:%02d", notify_new ? T_GW "\xe2\x80\xa2 " T_TEXT : "", c.year, c.month, c.day, c.hour, c.min, c.sec);
    { int f, m, p = battery(&f, &m); if (p >= 0) text(part(f & 5 ? 10 : 8, K_BARBAT), 0, f & 8 ? C_BAD : f & 1 ? C_OK : p <= 25 ? C_GW : C_TEXT, C_NODE, "BAT %3d%%%s", p, f & 1 ? " \xe2\x86\x91" : f & 4 ? " \xe2\x86\x93" : ""); }
    { int t = temperature(0); if (t >= 0) text(part(5, K_BARHEAT), 0, t >= 90 ? C_BAD : t >= 70 ? C_GW : C_TEXT, C_NODE, "%3d\xc2\xb0""C", t); }
    { char g[40]; int gpu_bar(char *o, int n), k = gpu_bar(g, sizeof g); if (k) text(part((int)strlen(g) - (strchr(g, 0xC2) != 0), K_BARHEAT), 0, k, C_NODE, "%s", g); }
    { char l[80]; int pc, st = net_link(l, sizeof l, &pc), n;
      if (W >= 110) { int m = s->mem_total ? (int)(mem_used() * 100 / s->mem_total) : 0, u = cpu_usage(); text(part(8, K_BARLOAD), 0, C_SUB, C_NODE, "MEM %s%3d%%", m > 85 ? T_BAD : T_TEXT, m); text(part(8, K_BARLOAD), 0, C_SUB, C_NODE, "CPU %s%3d%%", u > 85 ? T_BAD : T_TEXT, u); }
      if (!s->safemode && !s->installer) { int b = bt_state(); text(part(1, K_BARBT), 0, b == 2 ? C_HI : b ? C_TEXT : C_LINE, C_NODE, "\xe1\x9b\x92"); }
      { int testlink_state(void); int k = testlink_state(); if (k) text(part(9, K_BARNET), 0, k == 2 ? C_HI : C_GW, C_NODE, "TEST LINK"); }
      l[W < 110 ? 14 : 30] = 0; n = (int)strlen(l); x = part(n + (pc >= 0 ? 5 : 0), K_BARNET); text(x, 0, st == 2 ? C_OK : st ? C_GW : C_SUB, C_NODE, "%s", l);
      if (pc >= 0) for (i = 0; i < 4; i++) put(x + n + 1 + i, 0, 0x2582 + i * 2 - (i == 3), pc > i * 25 ? C_OK : C_LINE, C_NODE);
      if (x > 24 + (int)strlen(user_name)) x = text(1, 0, C_HI, C_NODE, "sildenOS " T_SUB "//" T_TEXT " %s@sildenOS", user_name) + 2; else x = 0;
      for (i = 0; x && i < 9; i++) if (tiles_state(i) > 0 && x < at - 4) { text(x, 0, tiles_state(i) == 2 ? C_BACK : C_TEXT, tiles_state(i) == 2 ? C_HI : C_NODE, " %d ", i + 1); hotspot(rect(x, 0, 3, 1), K_SPACE1 + i); x += 3; }
      if (x > 24 + (int)strlen(user_name)) ; else text(1, 0, C_TEXT, C_NODE, "%.*s", x - 2 > 0 ? x - 2 : 0, user_name); }
    /* what sildenOS has to say: between the workspaces and the rest, and over the workspaces when it is long and new */
    { int a = status_age(), n = (int)strlen(s->status), from = x > 0 ? x + 1 : 1, room; if (strcmp(s->status, "Ready") && n && a < (s->status_col == C_BAD || s->status_col == C_GW ? 60000 : 12000)) { if (at - 4 - from < n && a < 8000) from = 1; room = at - 4 - from; if (room > 7) { fill(rect(from, 0, room, 1), ' ', C_TEXT, C_NODE); text(from, 0, s->status_col, C_NODE, "%.*s", room, s->status); } } }
    r = rect(0, 1, W - side, H - 1);
    if (s->tab && !many) box(r, C_LINE, C_BACK, linux_window(s->tabs[s->tab].name, r.w - 6)), s->view = rect(r.x + 1, r.y + 1, r.w - 2, r.h - 2);
    else s->view = r;                                              /* the desktop: every terminal draws its own frame (term.c) */
    if (side && !s->tabs[s->tab].panel) stats(rect(W - side, 1, side, H - 1));
}

void ui_init(void) { os()->chrome = chrome; }
