/* Notifications: a message that slides nobody out of what they are doing. It lies in the upper right corner for some seconds, over anything, and is then in
 * the menu of the clock (menus.wren) and in the list of "notify". A click opens what it is about. Anything in the system can send one with notify(). */
#include "kernel.h"
void open_path(const char *p); int utf8_next(const char **s); extern int locked; int net_link(char *o, int n, int *percent); int wifi_wanted(char *land, char *name);
typedef struct { int col; Clock at; u64 until; char title[48], text[200], cmd[420]; Rect r; } Note;      /* cmd: a command for the terminal, or open:<file> */
enum { KEEP = 30, SHOWN = 3, WIDE = 48 }; static Note nt[KEEP]; static int nn; int notify_new, notify_wanted = 1;       /* nt[0] is the newest; notify_new: how many nobody has looked at */

static void late(Note *a) { a->until = !notify_wanted && a->col != C_BAD ? 0 : ticks_ms() + (a->col == C_BAD ? 20000 : 7000); }
void notify(int col, const char *cmd, const char *title, const char *f, ...) {
    va_list ap; Note *a = nt; char *q; memmove(nt + 1, nt, sizeof *nt * (KEEP - 1)); memset(a, 0, sizeof *a); if (nn < KEEP) nn++; notify_new++;
    a->col = col; a->at = now(); snprintf(a->title, sizeof a->title, "%s", title); snprintf(a->cmd, sizeof a->cmd, "%s", cmd ? cmd : ""); va_start(ap, f); vsnprintf(a->text, sizeof a->text, f, ap); va_end(ap);
    for (q = a->title; *q; q++) if ((u8)*q < 32) *q = ' '; for (q = a->text; *q; q++) if ((u8)*q < 32) *q = ' ';
    klog("notify: %s: %s\n", a->title, a->text); audio_blip(col == C_BAD); if (!locked) late(a); else a->until = 1;                         /* 1: when the lock is gone */
}
/* one line of at most w characters, broken at a space; gives where the next one starts */
static const char *a_line(const char *s, int w, char *o, int cap) {
    const char *e = s, *sp = 0; int n; while (*s == ' ') s++; for (e = s, n = 0; *e && n < w; n++) { if (*e == ' ') sp = e; utf8_next(&e); } if (*e && *e != ' ' && sp) e = sp;
    n = (int)(e - s); if (n > cap - 1) n = cap - 1; memcpy(o, s, n); o[n] = 0; return e;
}
void notify_draw(void) {                                             /* in redraw(), under the menus */
    int i, k = 0, y = 2, w = sys.cols - 4 < WIDE ? sys.cols - 4 : WIDE; u64 t = ticks_ms();
    for (i = 0; i < nn; i++) {
        Note *a = nt + i; char l[3][200]; const char *s = a->text; int n = 0; a->r.w = 0; if (a->until == 1) late(a); if (a->until <= t || k == SHOWN) continue;
        while (*s && n < 3) s = a_line(s, w - 4, l[n++], 200); if (y + n + 3 >= sys.rows) break;
        a->r = rect(sys.cols - w - 1, y, w, n + 3); fill(a->r, ' ', C_TEXT, C_NODE); box(a->r, a->col, C_NODE, 0); text(a->r.x + 2, y + 1, C_HI, C_NODE, "%s", a->title); put(a->r.x + w - 3, y + 1, 0xD7, C_SUB, C_NODE);
        for (n--; n >= 0; n--) text(a->r.x + 2, y + 2 + n, C_TEXT, C_NODE, "%s", l[n]); hotspot(a->r, K_TOAST); y += a->r.h; k++;
    }
}
static void act(int i) { char c[420]; if (i < 0 || i >= nn) return; strcpy(c, nt[i].cmd); nt[i].until = 0; if (!strncmp(c, "open:", 5)) open_path(c + 5); else if (c[0]) spot_command(c, 1); }
int notify_key(Key k) {                                              /* a click on one: at the cross it only goes away */
    int i; if (k.key != K_TOAST) return 0;
    for (i = 0; i < nn; i++) { Rect r = nt[i].r; if (r.w && nt[i].until && sys.mx >= r.x && sys.mx < r.x + r.w && sys.my >= r.y && sys.my < r.y + r.h) { if (notify_new) notify_new--; if (sys.mx >= r.x + r.w - 5 && sys.my <= r.y + 1) nt[i].until = 0; else act(i); break; } } return 1;
}
/* for the menu of the clock */
int notify_get(int i, char *o, int n) { const char *s; if (i >= nn) return 0; snprintf(o, n, "%02d:%02d  %s: %s", nt[i].at.hour, nt[i].at.min, nt[i].title, nt[i].text); s = o; { int k = 0; while (*s && k < 48) utf8_next(&s), k++; if (*s && s - o < n - 4) strcpy(o + (s - o), "..."); } return 1; }
void notify_open(int i) { act(i); }
/* from getkey(): the network went away, or is back. Only when it stayed so for a while */
void notify_tick(void) {
    static u64 at, gone; static int was, told; char l[80], land[8], name[40]; int st, pc; u64 t = ticks_ms(); if (t < at || sys.safemode || sys.installer) return; at = t + 1000;
    st = net_link(l, sizeof l, &pc); if (st == 2) { if (told) notify(C_OK, "net", "Network", "Connected again: %s", l); was = 1; gone = told = 0; return; }
    if (!was || told) return; if (!gone) { gone = t; return; } if (t - gone < 15000) return; if (!wifi_wanted(land, name)) { was = 0; return; }        /* switched off by hand */
    told = 1; notify(C_GW, "net", "Network", "The connection is gone. sildenOS keeps trying");
}
int c_notify(int c, char **v) {
    if (c == 3 && !strcmp(v[1], "open")) { act(atoi(v[2])); return 0; }
    int i; char b[200];
    if (c == 2 && (!strcmp(v[1], "on") || !strcmp(v[1], "off"))) { notify_wanted = v[1][1] == 'n'; settings_save(); printf(notify_wanted ? "Notifications come up in the corner.\n" : "Notifications only go into the list. Warnings still come up.\n"); return 0; }
    if (c == 2 && !strcmp(v[1], "clear")) { nn = notify_new = 0; return 0; }
    if (c > 1) { b[0] = 0; for (i = 1; i < c; i++) snprintf(b + strlen(b), sizeof b - strlen(b), "%s%s", i > 1 ? " " : "", v[i]); notify(C_TEXT, "", user_name, "%s", b); return 0; }
    notify_new = 0; if (!nn) printf("No notifications. " T_SUB "notify <text> sends one, notify off keeps them out of the corner" T_TEXT "\n");
    for (i = nn - 1; i >= 0; i--) printf(T_SUB "%02d:%02d  " T_HI "%s" T_TEXT "  %s\n", nt[i].at.hour, nt[i].at.min, nt[i].title, nt[i].text); return 0;
}
