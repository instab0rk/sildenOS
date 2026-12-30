/* The WEB tab: Firefox, which runs in the Linux of vm.c. This file draws the tab (the button that installs Firefox, how far that is, then the picture
 * from Linux), hands on keys, pointer and fingers, starts everything behind the splash screen, and talks with linux/system/init.
 * Where Linux cannot run, and after "browser silden", the tab belongs to sildenWEB (src/live/web.wren) instead.
 *
 * Discord has a tab of the same kind. What each of the two keeps is in at_[]; who_ says whose turn it is, 0 Firefox and 1 Discord, and everything below that is not said to be about
 * Firefox is about that one. Whoever comes from outside asks linux_use() for the one it means and gives the turn back; between two calls it is always Firefox's. */
#include "vm.h"
extern u32 vm_frames; void vmdev_state(char *o, int n); void vm_cores(int show); int vm_screen(int *w, int *h); void vm_resize(int w, int h); void vm_size_tick(void); int vm_news(int *y0, int *y1); void vm_painted(int seen); void vm_pace(char *o, int n); u32 *vm_row(int y); extern int key_own;
void canvas_set(Rect r); int canvas_at(int x, int y); void canvas_place(int *x, int *y); void canvas_dirty(int y0, int y1); int canvas_shown(void); int kbd_find(int ch, int *mod);
int linux_begin(int w, int h, const char *extra, char *why, int n); const char *linux_ended(void); int vm_able(char *why, int n); void vm_say(const char *s); void vm_goodbye(void); void vm_link(int on); int net_online(void); int kbd_layout_no(void);
u64 mem_used(void); extern int ev_x, ev_y, screen_hold; extern u32 clip_count, clip_linux[2]; void share_folder(const char *path);
/* these go to the Linux of vm.c or, when Firefox runs without one, to fox.c */
int app_running(void), app_frozen(void), web_running(void), web_title(char *o, int n), web_able(char *why, int n), web_screen(int *w, int *h), web_news(int *a, int *b), web_begin(int w, int h, const char *x, char *why, int n), web_direct(void), web_how(int d); u32 *web_row(int y); void web_say(const char *s), web_painted(int seen), web_link(int on), web_size_tick(void), web_resize(int w, int h), app_freeze(int on), app_halt(void), app_goodbye(void), web_both_tick(void), web_use(int n), web_input(int dev, int t, int c, int v), web_every(int us); const char *web_ended(void); u32 web_frames(void); u64 web_rx(void);
static const char CFG[] = "/system/browser.cfg", HAVE[] = "/system/linux/firefox.txt";
static char shares[20] = "home"; static int firefox_, at_boot, patience, percent; static char version[40], doing[120], address[400];
static struct { u8 down[256]; int btn, wheel, whole, installing, seen, again, was, there, linked, taps; u64 bye, rest_at, rest_from, rest_rx, seen_at, pic_at, begun, tap; char note[300]; } at_[2] = { { .linked = -1 }, { .linked = -1 } }; static int who_, discord_, unread;
#define down at_[who_].down
#define buttons at_[who_].btn
#define wheel_rest at_[who_].wheel
#define installing at_[who_].installing
#define seen_it at_[who_].seen
#define again at_[who_].again
#define bye at_[who_].bye
#define rest_at at_[who_].rest_at
#define rest_from at_[who_].rest_from
#define rest_rx at_[who_].rest_rx
#define seen_at at_[who_].seen_at
#define pic_at at_[who_].pic_at
#define begun at_[who_].begun
#define note at_[who_].note
#define NAME (who_ ? "Discord" : "Firefox")
#define TAB (who_ ? "DISCORD" : "WEB")
#define HAS (who_ ? discord_ : firefox_)                    /* there is such a tab */
int linux_use(int n) { int was = who_; who_ = n; web_use(n); return was; }
/* where its picture is on the screen (screen.c) */
void app_set(Rect r), app_place(int *x, int *y), app_dirty(int y0, int y1); int app_at(int x, int y); static void c_set(Rect r) { if (who_) app_set(r); else canvas_set(r); } static void c_place(int *x, int *y) { if (who_) app_place(x, y); else canvas_place(x, y); }
static int c_at(int x, int y) { return who_ ? app_at(x, y) : canvas_at(x, y); } u32 *fox_row(int y) { int was = linux_use(0); u32 *r = web_row(y); linux_use(was); return r; }
u32 *app_row(int y, int *w) { int h, was = linux_use(1); u32 *r = web_screen(w, &h) ? web_row(y) : 0; linux_use(was); return r; }
static void ldraw(Rect v), ddraw(Rect v); static void lkey(Key k), dkey(Key k);
extern int locked; static int my_tab(void) { return !locked && HAS && sys.tabs[tile_front()].draw == (who_ ? ddraw : ldraw); }      /* it has the keys */
/* which one has them, -1 neither */
static int front_(void) { int t; if (locked || (t = tile_front()) < 0 || t >= sys.ntabs) return -1; return sys.tabs[t].draw == ddraw ? discord_ ? 1 : -1 : firefox_ && sys.tabs[t].draw == ldraw ? 0 : -1; }
int linux_tab(void) { return front_() >= 0; }
int tab_find(const char *n);
static int there_(void) { return !locked && HAS && tile_shown(tab_find(TAB), 0); }      /* on one of the screens */
extern int tray_on; static int focus_(void) { return !tray_on && my_tab() && app_running() && seen_it; }
int linux_focus(void) { int f = front_(), was, y; if (f < 0) return 0; was = linux_use(f); y = focus_(); linux_use(was); return y; }
int firefox_tab(void) { return firefox_; }
/* it is on this screen, perhaps beside a window that has the keys: wheel and pointer are for the one they are on */
static int here_(void) { return !tray_on && !locked && HAS && app_running() && seen_it && tile_shown(tab_find(TAB), 1); }
int app_shown(void) { int was = linux_use(1), y = here_(); linux_use(was); return y; }
/* two fingers that go apart there are for the one that has the keys */
int linux_over(int x, int y) { int f = front_(), was, r; if (f < 0) return 0; was = linux_use(f); r = focus_() && c_at(x, y); linux_use(was); return r; }
/* ---- keys ---- */
/* the last keys, for a photo when typing goes wrong (keyboard, hardware): how long they were down, when Linux took them, when the next picture came. Not which ones: it might be a password */
static struct { u64 at, up, pic; u32 no; int code; } last_[8]; static u32 nlast; u64 vm_took(u32 i); void vm_inputs(u32 *o);
static void key_note(int code, int on) { u32 q[4]; int i; if (on) { i = nlast++ & 7; vm_inputs(q); last_[i].at = ticks_ms(); last_[i].up = last_[i].pic = 0; last_[i].no = q[0]; last_[i].code = code; } else for (i = 0; i < 8; i++) if (last_[i].code == code && last_[i].at && !last_[i].up) last_[i].up = ticks_ms(); }
static void key_seen(void) { int i; u64 t = ticks_ms(); for (i = 0; i < 8; i++) if (last_[i].at && !last_[i].pic) last_[i].pic = t; }
void linux_keys(char *o, int n) {
    int i, k = snprintf(o, n, "%s", nlast ? "" : "none yet"); for (i = nlast > 8 ? (int)nlast - 8 : 0; i < (int)nlast && k < n - 40; i++) { u64 a = last_[i & 7].at, t = vm_took(last_[i & 7].no); k += snprintf(o + k, n - k, "%s", k ? "   " : "");
        k += last_[i & 7].up ? snprintf(o + k, n - k, "%d", (int)(last_[i & 7].up - a)) : snprintf(o + k, n - k, "down"); k += t >= a ? snprintf(o + k, n - k, " +%d", (int)(t - a)) : snprintf(o + k, n - k, " +?"); if (k < n - 12) k += last_[i & 7].pic ? snprintf(o + k, n - k, " +%d", (int)(last_[i & 7].pic - a)) : snprintf(o + k, n - k, " +-"); }
}
static void key(int code, int on) { if (code <= 0 || code > 255 || down[code] == on) return; down[code] = on; if (!who_) key_note(code, on); web_input(0, 1, code, on); web_input(0, 0, 0, 0); }
/* Ctrl, Shift, Alt and the pointer's Start key are up, whatever Linux thinks. It ignores what it knows already */
static void none_held(void) { static const u8 m[] = { 29, 97, 42, 54, 56, 100, 125 }; int i; for (i = 0; i < 7; i++) if (!down[m[i]]) web_input(0, 1, m[i], 0); web_input(0, 0, 0, 0); web_input(1, 1, 125, 0); web_input(1, 0, 0, 0); }
/* what is down for Linux but not on the keyboard any more */
int kbd_held(int code);
static void held_check(void) { static const u8 m[] = { 29, 97, 42, 54, 56, 100 }; int i; for (i = 0; i < 6; i++) if (down[m[i]] && !kbd_held(m[i])) key(m[i], 0), klog("%s: key %d was still down\n", NAME, m[i]); }
static void all_up(void) { int i; for (i = 1; i < 256; i++) if (down[i]) key(i, 0); }
void linux_quit(void) { if (!seen_it) { web_say("off\n"); return; } all_up(); key(29, 1); key(16, 1); key(16, 0); key(29, 0); }
static int logo_;
/* from the built-in keyboard: which keys go down and up. The numbers are nearly the same as Linux's. 1: sildenOS does not get this one */
static int scan_(int sc, int e0, int up) {
    static const u8 ext[][2] = { { 0x1C, 96 }, { 0x1D, 97 }, { 0x35, 98 }, { 0x38, 100 }, { 0x47, 102 }, { 0x48, 103 }, { 0x49, 104 }, { 0x4B, 105 }, { 0x4D, 106 }, { 0x4F, 107 }, { 0x50, 108 }, { 0x51, 109 }, { 0x52, 110 }, { 0x53, 111 }, { 0x5D, 127 } };
    int i, c = 0; if (e0 && (sc == 0x5B || sc == 0x5C)) { if (!up && focus_()) all_up(); return 0; }
    if (up) { int l = 0; if (!e0) l = sc <= 0x58 ? sc : 0; else for (i = 0; i < (int)(sizeof ext / 2); i++) if (ext[i][0] == sc) l = ext[i][1]; if (l && down[l]) key(l, 0); }      /* let go: Linux hears it also when a window of sildenOS is in front by now, or the key would stay down there */
    if (!focus_() || screen_hold) return 0; if (sc == 0x2A || sc == 0x36 || sc == 0x1D || sc == 0x38 || sc == 0x3A || sc == 0x45) ; else if (logo_ || (!e0 && ((sc >= 0x3B && sc <= 0x44) || sc == 0x57 || sc == 0x58))) return 0;      /* the Start key and F1 to F12 stay with sildenOS */
    if (e0) { if (sc == 0x2A || sc == 0x36) return 1; for (i = 0; i < (int)(sizeof ext / 2); i++) if (ext[i][0] == sc) c = ext[i][1]; } else if (sc <= 0x58) c = sc;
    if (c && !up && c != 42 && c != 54 && c != 29 && c != 97 && c != 56 && c != 100 && c != 58 && c != 69 && !down[29] && !down[97] && !down[56]) { void gesture_typed(u64 t); gesture_typed(ticks_ms()); }      /* hands on the touchpad while typing */
    if (c) key(c, !up); return !(sc == 0x2A || sc == 0x36 || sc == 0x1D || sc == 0x38 || sc == 0x3A || sc == 0x45);                          /* sildenOS keeps an eye on Shift and Ctrl too */
}
int linux_scan(int sc, int e0, int up) {
    int f = front_(), was = who_, i, r = 0; if (e0 && (sc == 0x5B || sc == 0x5C)) logo_ = !up;
    for (i = 0; i < 2; i++) if (i != f && up) linux_use(i), scan_(sc, e0, 1);      /* whoever has seen it go down hears that it is up */
    if (f >= 0) linux_use(f), r = scan_(sc, e0, up); linux_use(was); return r;
}
/* from other keyboards sildenOS only hears characters: the key is pressed and let go for Linux */
static void typed(Key k) {
    static const u8 sp[] = { [K_UP] = 103, [K_DOWN] = 108, [K_RIGHT] = 106, [K_LEFT] = 105, [K_HOME] = 102, [K_END] = 107, [K_INS] = 110, [K_DEL] = 111, [K_PGUP] = 104, [K_PGDN] = 109, [K_ESC] = 1 };
    int m = 0, c = k.ch ? kbd_find(k.ch, &m) : k.key <= K_ESC ? sp[k.key] : 0, sh = k.shift || m == 1; if (!c) return;
    if (k.ctrl) key(29, 1); if (k.alt) key(56, 1); if (sh) key(42, 1); if (m == 2) key(100, 1); key(c, 1); key(c, 0); if (m == 2) key(100, 0); if (sh) key(42, 0); if (k.alt) key(56, 0); if (k.ctrl) key(29, 0);
}
/* ---- pointer ---- */
static void place(int x, int y) { int cx, cy, w, h; c_place(&cx, &cy); web_screen(&w, &h); x -= cx; y -= cy; if (x < 0) x = 0; if (y < 0) y = 0; if (x >= w) x = w - 1; if (y >= h) y = h - 1; web_input(1, 3, 0, (int)((i64)x * 32767 / (w > 1 ? w - 1 : 1))); web_input(1, 3, 1, (int)((i64)y * 32767 / (h > 1 ? h - 1 : 1))); }
enum { PINCH = 2100 };
static void press(int b) { int i; for (i = 0; i < 3; i++) if ((b ^ buttons) >> i & 1) web_input(1, 1, 0x110 + i, b >> i & 1); buttons = b; }
/* d: 1/256 pixels, positive shows what is further down. 120 is one notch, which browsers take for about 53 pixels ... */
static void wheel(int d) { int n; wheel_rest += d; n = wheel_rest / 256 * 120 / 53; if (!n) return; wheel_rest -= n * 53 * 256 / 120; web_input(1, 2, 11, -n); { int whole = at_[who_].whole + n; while (whole >= 120) web_input(1, 2, 8, -1), whole -= 120; while (whole <= -120) web_input(1, 2, 8, 1), whole += 120; at_[who_].whole = whole; } }
/* Two fingers that go apart or together: Firefox zooms smoothly when the wheel turns while the Start key is down (linux/system/firefox.cfg).
 * r: 1000 when it began; 0: they let go. The key is one of the pointer's own (vmdev.c): Linux looks at one device after the other, and so what was sent
 * by two of them can change places when it has much to do */
double log(double);
static void pinch_(int r, int x, int y) {
    static int last; int n; if (!r) { if (last) web_input(1, 1, 125, 0), web_input(1, 0, 0, 0); last = 0; return; } if (!focus_()) return; if (!last) { place(x, y); web_input(1, 1, 125, 1); web_input(1, 0, 0, 0); last = 1000; }
    n = (int)(log((double)r / last) * PINCH); if (!n) return; last = r; web_input(1, 2, 11, n); { static int whole; whole += n; while (whole >= 120) web_input(1, 2, 8, 1), whole -= 120; while (whole <= -120) web_input(1, 2, 8, -1), whole += 120; } web_input(1, 0, 0, 0);
}
void linux_pinch(int r, int x, int y) { static int f; int was; if (r && front_() >= 0) f = front_(); was = linux_use(f); pinch_(r, x, y); linux_use(was); }
int linux_wheel(int d, int x, int y) { int i, was = who_, r = 0; for (i = 0; i < 2 && !r; i++) { linux_use(i); if (here_() && c_at(x, y)) wheel(d), web_input(1, 0, 0, 0), r = 1; } linux_use(was); return r; }
static int pointer_(int x, int y, int moved, int b, int notches, int smooth, int touch) {
    if (touch || !here_() || (!buttons && !c_at(x / sys.fw, y / sys.fh))) return 0;
    if (!moved && b < 0 && !notches && !smooth) return 0; if (b > 0 && !my_tab() && tiles_touch(x / sys.fw, y / sys.fh)) redraw(); place(x, y); if (b >= 0) press(b); if (notches) web_input(1, 2, 8, notches), web_input(1, 2, 11, notches * 120); if (smooth) wheel(smooth); web_input(1, 0, 0, 0); return 1;
}
int linux_pointer(int x, int y, int moved, int b, int notches, int smooth, int touch) {
    int i, was = who_, r = 0, held = at_[1].btn ? 1 : 0; for (i = 0; i < 2 && !r; i++) linux_use(i ^ held), r = pointer_(x, y, moved, b, notches, smooth, touch); linux_use(was); return r;      /* first the one in which a button went down */
}
/* ---- starting ---- */
extern u64 lx_diskt; extern volatile u64 lx_joined, lx_diskn; static struct { char what[16]; int ms; } stage[12]; static int nstage, st_cpu, st_disk, st_mb, st_all, st_mem, st_memn; extern u64 lx_memt; extern u32 lx_memn;
/* how long each step of the start took, for "browser report" */
static void step(const char *what) { if (!who_ && nstage < 12) snprintf(stage[nstage].what, 16, "%s", what), stage[nstage++].ms = (int)(ticks_ms() - begun); }
int linux_launch(char *o, int n) { int i, k, was = 0; if (!st_all) return 0; k = snprintf(o, n, "The start took %d.%d s:", st_all / 1000, st_all / 100 % 10); for (i = 0; i < nstage; i++) k += snprintf(o + k, n - k, "%s %s %d ms", i ? "," : "", stage[i].what, stage[i].ms - was), was = stage[i].ms; return k + snprintf(o + k, n - k, ". The programs worked %d ms, the disk %d ms for %d MB, the firmware %d ms for memory, asked %d times\n", st_cpu, st_disk, st_mb, st_mem, st_memn); }
static void begin(int install) {
    begun = ticks_ms(); if (!who_) { nstage = st_all = 0; lx_diskt = lx_diskn = lx_joined = lx_memt = lx_memn = 0; share_folder(!strcmp(shares, "off") ? "" : !strcmp(shares, "downloads") ? "/home/downloads" : "/home"); } clip_linux[who_] = clip_count - 1;
    char w[300], x[600]; Rect v = sys.view; note[0] = 0; if (app_running()) return; if (my_tab()) tiles_sync(), v = sys.view; seen_it = 0; installing = install; if (!who_) percent = 0, strcpy(doing, install ? "starting" : "");
    if (install && sys.readonly) { strcpy(note, "This disk is read-only, so there is no place to keep Firefox. Install sildenOS on a disk first (install)."); return; }
    snprintf(x, sizeof x, "tz=%s share=%s%s", kbd_layout_no() ? "Europe/Oslo" : "UTC", shares, install ? " install=1" : ""); if (!web_begin(v.w * sys.fw, v.h * sys.fh, x, w, sizeof w)) snprintf(note, sizeof note, "%s", w); if (my_tab()) redraw();
}
static void safe_address(const char *s, char *o, int n) { int k = 0; static const char hex[] = "0123456789ABCDEF"; if (!strstr(s, "://") && strncmp(s, "about:", 6)) k = snprintf(o, n, strchr(s, ' ') || !strchr(s, '.') ? "https://duckduckgo.com/?q=" : "https://"); for (; *s && k < n - 4; s++) if ((u8)*s <= 32 || (u8)*s > 126 || strchr("\"'\\`$;&|<>(){}*", *s) && *s != '&') o[k++] = '%', o[k++] = hex[(u8)*s >> 4], o[k++] = hex[*s & 15]; else o[k++] = *s; o[k] = 0; }
/* a file of sildenOS, as Firefox sees it through the shared folder; 0 when it is not in there or the name is too long */
static int own_file(const char *p, char *o, int n) {
    static const char hex[] = "0123456789ABCDEF"; int k; const char *from = !strcmp(shares, "home") ? "/home/" : !strcmp(shares, "downloads") ? "/home/downloads/" : 0; if (!from || strncmp(p, from, strlen(from))) return 0;
    k = snprintf(o, n, web_direct() ? "file:///home/" : "file:///home/silden/sildenOS/"); for (p += 6; *p && k < n - 4; p++) if (isalnum((u8)*p) || strchr("/._-", *p)) o[k++] = *p; else o[k++] = '%', o[k++] = hex[(u8)*p >> 4], o[k++] = hex[*p & 15]; o[k] = 0; if (*p) o[0] = 0; return !*p;
}
void firefox_open(const char *what);
int firefox_file(const char *p) { char a[400]; if (!own_file(p, a, sizeof a)) { set_status(C_GW, "Firefox may not see that file (browser share home changes it)"); return 0; } firefox_open(p); return 1; }
/* closing goes on while everything else does: first as if somebody pressed Ctrl+Q, so that Firefox keeps its things in order; after 14 s Linux is switched off */
/* Start+Q: Firefox is put away. It goes on for a while where nobody sees it, so that it and its Linux write everything to the disk, and so that a download
 * comes to its end; then Linux is held (vm_freeze) and costs memory, nothing else. Whoever looks at the tab again gets it back as it was */
void disk_report(const char *when);
/* Discord is not held: somebody may write, or speak. It only draws hardly any pictures while nobody sees it */
static void rest_(void) { if (!app_running() || bye || rest_at) return; if (who_) { set_status(C_TEXT, "Discord goes on in the background and tells you of messages. discord close ends it"); return; } rest_at = rest_from = ticks_ms(); rest_rx = web_rx(); set_status(C_TEXT, installing ? "Firefox is still being installed; it goes on" : "Firefox is put away. Start+B brings it back"); }
void firefox_rest(void) { int f = front_(), was; if (f < 0) return; was = linux_use(f); rest_(); linux_use(was); }
static void wake(void) { if (!rest_at) return; if (app_frozen()) klog("firefox: goes on after %d s\n", (int)((ticks_ms() - rest_from) / 1000)); rest_at = 0; app_freeze(0); }
static void close_(void);
static void rest_tick(void) {
    u64 t = ticks_ms(); if (!rest_at || !app_running()) { rest_at = 0; return; }
    if (app_frozen()) { static u64 next; if (t < next) return; next = t + 1000; if (sys.mem_total - mem_used() < sys.mem_total / 12) { klog("firefox: closed, its memory is needed\n"); close_(); } return; }
    if (!seen_it || t - rest_at < 40000) return; if (web_rx() - rest_rx > 2 << 20 && t - rest_from < 1800000) { rest_at = t; rest_rx = web_rx(); return; }      /* something large is being fetched: up to half an hour more */
    app_freeze(1); klog("firefox: rests\n");
}
static void close_(void) { again = 0; if (!app_running() || bye) return; wake(); bye = ticks_ms(); linux_quit(); set_status(C_TEXT, "%s is being closed", NAME); }
void firefox_open(const char *what) {                                          /* an address or words to search for, or nothing */
    char m[420]; go_tab("WEB"); if (!firefox_) { redraw(); return; } wake(); if (bye) { again = 1; set_status(C_TEXT, "Firefox is just being closed, and opens again then"); redraw(); return; } address[0] = 0; if (what && *what && !own_file(what, address, sizeof address)) safe_address(what, address, 230); if (!version[0]) { redraw(); return; }
    if (!app_running()) begin(0); else if (address[0] && seen_it) { snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } redraw();
}
/* Discord: the tab comes with the first time that somebody asks for it. It runs with Firefox's program, so that has to be there */
void discord_open(void) {
    char why[300]; int was; if (exists("/home/.firefox/app/firefox") != 1) { set_status(C_GW, "Discord runs with Firefox, which is not installed yet: F5 installs it, then try again"); if (firefox_) go_tab("WEB"); redraw(); return; }
    if (!discord_) { discord_ = 1; add_tab("DISCORD", ddraw, dkey); if (tab_find("DISCORD") < 0) { discord_ = 0; set_status(C_GW, "There are too many tabs open"); return; } } go_tab("DISCORD"); was = linux_use(1);
    if (bye) again = 1, set_status(C_TEXT, "Discord is just being closed, and opens again then"); else if (!app_running() && web_able(why, sizeof why)) begin(0); linux_use(was); redraw();
}
int discord_running(void) { int was = linux_use(1), r = app_running(); linux_use(was); return r; }
int c_discord(int c, char **v) {
    int was; if (c > 1 && !strcmp(v[1], "close")) { was = linux_use(1); if (!app_running()) printf("Discord is not running.\n"); else { app_goodbye(); app_halt(); unread = 0; redraw(); } linux_use(was); return 0; }
    if (c > 1 && strcmp(v[1], "open")) { printf("usage: discord [open | close]\nIt has a tab of its own and stays signed in. Start+Q only puts it away: it goes on, and tells you of messages.\nWhat it may see of your files is the same as for Firefox: browser share\n"); return 1; } discord_open(); return 0;
}
/* The title begins with how many messages are meant for you: "(3) Discord | ..." */
static void title_(void) {
    char t[80], b[40]; int n = 0; if (!who_ || !web_title(t, sizeof t)) return; if (t[0] == '(') n = atoi(t + 1); if (n > unread && seen_it && !focus_()) { snprintf(b, sizeof b, n == 1 ? "1 message for you" : "%d messages for you", n); notify(C_OK, "discord", "Discord", "%s", b); } unread = n;
}
int linux_view(void) { return (!strcmp(shares, "off") ? 2 : !strcmp(shares, "home") ? 3 : 1) | (who_ ? 4 : 0); }      /* lx.h: view */
static int reporting; int linux_asked(void) { return reporting; }
/* a line from linux/system/init that is meant for us */
void linux_said(const char *s) {
    if (!strcmp(s, "up")) { web_say(net_online() ? "online\n" : "offline\n"); if (address[0]) { char m[420]; snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } }
    else if (!strncmp(s, "firefox ", 8)) { installing = 0; if (strcmp(version, s + 8)) { snprintf(version, sizeof version, "%s", s + 8); if (!sys.readonly) write_file(HAVE, version, strlen(version)); } }
    else if (!strcmp(s, "missing")) { if (who_) { strcpy(note, "Firefox, with which it runs, is not there: F5 installs it"); return; } version[0] = 0; if (!sys.readonly) remove_path(HAVE); }
    else if (!strncmp(s, "progress ", 9)) { char *e; installing = 1; percent = (int)strtoul(s + 9, &e, 10); while (*e == ' ') e++; snprintf(doing, sizeof doing, "%s", e); }
    else if (!strncmp(s, "report ", 7)) { if (!strcmp(s + 7, "end")) reporting = 0; else if (reporting) printf(T_TEXT "%s\n", s + 7); }
    else if (!strncmp(s, "at ", 3)) step(s + 3);
    else if (!strncmp(s, "failed ", 7)) snprintf(note, sizeof note, "%s", s + 7);
    if (there_() && !seen_it) redraw();
}
/* ---- the tab ---- */
static void center(Rect v, int y, int fg, const char *s) { int n = (int)strlen(s); if (n > v.w - 2) n = v.w - 2; text(v.x + (v.w - n) / 2, y, fg, C_BACK, "%.*s", n, s); }
static void button(Rect v, int y, const char *s, int k) { int w = (int)strlen(s) + 8; Rect r; r.x = v.x + (v.w - w) / 2; r.y = y; r.w = w; r.h = 3; fill(r, ' ', C_BACK, C_HI); text(r.x + 4, y + 1, C_BACK, C_HI, "%s", s); hotspot(r, k); }
/* pic_at is its first picture: until it has settled it misses it when the screen changes its size */
static void draw_(Rect v) {
    int w, h, y = v.y + v.h / 3; char why[300], t[200];
    if (app_running() && web_screen(&w, &h) && seen_it) { c_set(v); if (!tiles_grabbed() && ticks_ms() - pic_at > 4000) if (w != (v.w * sys.fw & ~7) || h != v.h * sys.fh) web_resize(v.w * sys.fw, v.h * sys.fh); return; }
    fill(v, ' ', C_TEXT, C_BACK);
    if (app_running()) {
        if (installing) { int bw = v.w < 90 ? v.w - 10 : 72, x = v.x + (v.w - bw) / 2, i; center(v, y, C_HI, "INSTALLING FIREFOX"); for (i = 0; i < bw; i++) put(x + i, y + 3, i < bw * percent / 100 ? 0x2588 : 0x2591, i < bw * percent / 100 ? C_TEXT : C_LINE, C_BACK); snprintf(t, sizeof t, "%d%%  %s", percent, doing); center(v, y + 5, C_TEXT, t); center(v, y + 7, C_SUB, "It goes on while you use other tabs. Firefox opens here when it is done."); }
        else center(v, y, C_TEXT, who_ ? "Discord is starting ..." : "Firefox is starting ..."); return; }
    if (!web_able(why, sizeof why)) { center(v, y, C_HI, "FIREFOX CANNOT RUN YET"); center(v, y + 2, C_TEXT, why); if (strstr(why, "setup")) center(v, y + 4, C_TEXT, "Restart, press F2 when the Lenovo logo appears, look for \"AMD V(TM)\", \"SVM Mode\" or \"Virtualization\","), center(v, y + 5, C_TEXT, "set it to Enabled, and save with F10."); button(v, y + 8, "USE SILDENWEB, THE SMALL BUILT-IN BROWSER", -'b'); return; }
    if (who_) { center(v, y, C_HI, "DISCORD IS CLOSED"); button(v, y + 3, "OPEN DISCORD", -'\n'); center(v, y + 7, C_SUB, "Enter does the same."); if (note[0] || web_ended()[0]) center(v, y + 10, C_BAD, note[0] ? note : web_ended()); return; }
    center(v, y, C_HI, version[0] ? "FIREFOX IS CLOSED" : "FIREFOX IS NOT INSTALLED YET"); button(v, y + 3, version[0] ? "OPEN FIREFOX" : "INSTALL FIREFOX", -'\n');
    center(v, y + 7, C_SUB, version[0] ? "Enter does the same." : "Enter does the same. About 80 MB come from Mozilla; it needs an internet connection and takes a minute or two.");
    if (note[0]) center(v, y + 10, C_BAD, note); else if (web_ended()[0] && !strstr(web_ended(), "itself")) center(v, y + 10, C_BAD, web_ended()); else if (!version[0] && !net_online()) center(v, y + 10, C_GW, "Not connected to the internet at the moment.");
    snprintf(t, sizeof t, "[ use sildenWEB, the small built-in browser, instead ]"); center(v, y + 13, C_SUB, t); { Rect r; r.x = v.x + (v.w - (int)strlen(t)) / 2; r.y = y + 13; r.w = (int)strlen(t); r.h = 1; hotspot(r, -'b'); }
}
static void set_mode(int firefox);
static void key_(Key k) {
    if (!app_running()) { if (k.ch == '\n' && !k.ctrl) begin(!who_ && !version[0]); else if (who_) return; else if (k.ch == 'b' && !k.ctrl) set_mode(0), set_status(C_TEXT, "sildenWEB is the browser now. browser firefox changes back."); return; }
    if (!seen_it) return;
    if (k.key == K_CLICK || k.key == K_DCLICK || k.key == K_HOLD) { int b = k.key == K_HOLD ? 2 : 1; place(ev_x, ev_y); web_input(1, 0, 0, 0); press(b); web_input(1, 0, 0, 0); press(0); web_input(1, 0, 0, 0); return; }      /* a finger on the glass */
    if (k.key > K_ESC || key_own) return; typed(k);
}
static void ldraw(Rect v) { int was = linux_use(0); draw_(v); linux_use(was); } static void ddraw(Rect v) { int was = linux_use(1); draw_(v); linux_use(was); }
static void lkey(Key k) { int was = linux_use(0); key_(k); linux_use(was); } static void dkey(Key k) { int was = linux_use(1); key_(k); linux_use(was); }
/* A start that never got to an end: the note is on the disk while Linux starts with the PC, and goes away when Firefox shows itself or the main
 * loop has gone on for 45 seconds. When it is still there at the next start, Firefox waits until somebody opens it */
static const char NOTE[] = "/system/linux/starting"; static u64 note_at; static int skipped;
static void note_tick(void) { if (!who_ && note_at && (seen_it || !app_running() || ticks_ms() - note_at > 45000)) { note_at = 0; remove_path(NOTE); } }
static int visible(void) { int w, h, i, x; if (!web_screen(&w, &h)) return 0; for (i = 1; i < 8; i++) { u32 *r = web_row(h * i / 8); if (r) for (x = 8; x < w; x += 16) if (r[x] & 0xffffff) return 1; } return 0; }      /* more than an empty screen */
/* from the main loop: new pictures, and what has changed */
static void tick_(void) {
#define was at_[who_].was
#define there at_[who_].there
#define linked at_[who_].linked
    int y0, y1, run = app_running(), here = my_tab(), shown = there_(); web_size_tick(); if (!HAS && !run) return; title_(); note_tick(); if (shown) wake(); else rest_tick();
    if (bye && (!run || ticks_ms() - bye > 14000)) { if (run) app_halt(), run = 0; bye = 0; set_status(C_TEXT, "%s is closed", NAME); if (again) { again = 0; begin(0); run = app_running(); was = 0; } redraw(); }
    if (app_frozen()) { if (there) all_up(), buttons = 0; there = 0; return; }
    if (there && !here && run && !bye) { all_up(); if (buttons) press(0), web_input(1, 0, 0, 0); } if (here && !there && run) none_held(); there = here; if (here && run) held_check();
    if (run != was) { was = run; memset(down, 0, sizeof down); buttons = 0; linked = -1; if (!run) seen_it = 0, unread = who_ ? 0 : unread; if (shown) redraw(); }
    if (run) { int on = net_online(); if (on != linked) { if (linked >= 0) web_say(on ? "online\n" : "offline\n"); linked = on; web_link(on); } }
    if (run && seen_it && clip_linux[who_] != clip_count) { clip_linux[who_] = clip_count; { int n; if (*clipboard() || clip_image(&n)) web_say("clip\n"); } }                /* copied in sildenOS: Firefox may paste it */
    { u64 *next = &at_[who_].tap; int *taps = &at_[who_].taps; if (!run || !seen_it) *taps = 0, *next = 0; else if (here && *taps < 4 && ticks_ms() > *next) { *next = ticks_ms() + 1500; ++*taps; if (!down[42]) key(42, 1), key(42, 0); } }      /* a tap on Shift: until then the window manager may not have given the keyboard to the window */
    if (who_ || !run || !seen_it) seen_at = 0; else if (!seen_at) seen_at = ticks_ms(); else if (seen_at > 1 && ticks_ms() - seen_at > 40000) { char t[400]; vmdev_state(t, sizeof t); klog("firefox: %u pictures after 40 s;%s\n", web_frames(), *t ? t : " nothing waits"); web_say("report\n"); seen_at = 1; }      /* into the log, for the case that it stops */
    { int power_hot(int film), live_on(void); web_every(seen_it && !shown ? who_ ? 500000 : 45000 : power_hot(live_on()) ? 33333 : 16667); }      /* nobody looks, or it is hot: fewer pictures. Firefox never draws more than are shown */
    if (run && web_news(&y0, &y1)) { if (!who_) key_seen(); if (!seen_it && visible()) { seen_it = 1; pic_at = ticks_ms(); if (!who_ && web_direct()) { u64 c; if (lx_joined > begun && nstage < 11) strcpy(stage[nstage].what, "window"), stage[nstage++].ms = (int)(lx_joined - begun); step("first picture"); st_all = (int)(pic_at - begun); lx_load(&c); st_cpu = (int)c; st_disk = (int)(lx_diskt / tsc_ms()); st_mb = (int)(lx_diskn >> 20); st_mem = (int)(lx_memt / tsc_ms()); st_memn = lx_memn; } disk_report("until the first picture"); klog("%s: a picture %d ms after the start\n", who_ ? "discord" : "firefox", (int)(ticks_ms() - begun)); if (!who_ && web_direct()) web_say("report\n"); if (!who_ && address[0]) { char m[420]; snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } if (shown) redraw(); } else if (shown) { if (who_) app_dirty(y0, y1); else canvas_dirty(y0, y1); flush(); } web_painted(shown && seen_it); }
#undef was
#undef there
#undef linked
}
void linux_tick(void) { int i, was; for (i = 0; i < 2; i++) was = linux_use(i), tick_(), linux_use(was); web_both_tick(); }
/* ---- which browser ---- */
size_t strcspn_(const char *s, const char *of);
int vm_able(char *why, int n); static void installed_(void) { int there = exists("/home/.firefox/app/firefox") == 1; char *t, *a; if (there && !version[0]) { t = read_file("/home/.firefox/app/application.ini", 0); a = t ? strstr(t, "\nVersion=") : 0; snprintf(version, sizeof version, "%.*s", a ? (int)strcspn_(a + 9, "\r\n") : 3, a ? a + 9 : "?"); free(t); } if (!there && exists("/system/linux/data.img") != 1) version[0] = 0; }
static int chosen;                                                              /* sildenWEB because somebody said so, not because Firefox cannot run */
static const char missing[] = "Firefox needs /system/linux/system.img, which is not on this disk. Start from the sildenOS USB stick and type upgrade: that adds it and keeps your files.";
static void save(void) { char b[120]; int n = snprintf(b, sizeof b, "web=%s\nstart=%s\nwait=%d\nshare=%s\nhow=%s\n", firefox_ || !chosen ? "firefox" : "silden", at_boot ? "on" : "off", patience, shares, web_direct() ? "direct" : "vm"); if (!sys.readonly) write_file(CFG, b, n); }
static void set_mode(int f) {
    int i; if (f == firefox_) return; app_goodbye(); app_halt(); firefox_ = f; chosen = !f; save(); for (i = 0; i < sys.ntabs; i++) if (sys.tabs[i].draw == ldraw) { memmove(&sys.tabs[i], &sys.tabs[i + 1], (sys.ntabs - i - 1) * sizeof(Tab)); sys.ntabs--; break; } if (sys.tab >= sys.ntabs && sys.tab != DESK2) sys.tab = 0;
    wren_load("/src/live/web.wren", 0); if (f) add_tab("WEB", ldraw, lkey); go_tab("WEB"); redraw();
}
/* early, before the live files: whose tab is it? */
void linux_init(void) {
    char *t = read_file(CFG, 0), v[20], why[300]; int able = !sys.safemode && !sys.installer && exists("/system/linux/system.img") == 1; firefox_ = able && (web_able(why, sizeof why) || strstr(why, "setup") != 0);
    if (t) { if (cfg_get(t, "web", v, 20) && !strcmp(v, "silden")) firefox_ = 0, chosen = 1; if (cfg_get(t, "start", v, 20)) at_boot = !strcmp(v, "on");      /* until 1.78 that was boot=, and on without anybody having chosen it */ if (cfg_get(t, "wait", v, 20)) patience = atoi(v) == 30 ? 0 : atoi(v); if (cfg_get(t, "share", v, 20)) strcpy(shares, v); if (cfg_get(t, "how", v, 20)) web_how(strcmp(v, "vm") != 0); free(t); }
    if (web_direct() && !web_able(why, sizeof why) && vm_able(why, sizeof why)) web_how(0);      /* no processor thread to spare for programs, but a virtual machine works */
    if ((t = read_file(HAVE, 0))) { snprintf(version, sizeof version, "%.*s", 38, t); free(t); } if (web_direct()) installed_(); if (firefox_) add_tab("WEB", ldraw, lkey);
}
/* behind the splash screen: Linux and Firefox */
void linux_boot(void) {
    char why[300]; if (!firefox_ || !version[0] || !at_boot || sys.readonly || !web_able(why, sizeof why)) return;
    if (exists(NOTE)) { remove_path(NOTE); skipped = 1; klog("firefox: the last start did not end, so it is not started now\n"); return; } write_file(NOTE, "1\n", 2); note_at = ticks_ms();
    { Rect v = sys.view; sys.view = rect(1, 2, sys.cols - 2, sys.rows - 4); begin(0); sys.view = v; }
}
/* The splash screen stays until the PC has time for somebody: the processor has calmed down for a third of a second, and Firefox shows itself, if it starts with the PC. Only then does the login
 * page come. Any key: at once. Never longer than half a minute */
static char started_[160]; const char *boot_how(void) { return started_; }
void boot_wait(void) {
    u64 MOST = patience > 30 ? (u64)patience * 1000 : 30000; int wifi_settled(void), wifi_begun(void), smp_count(void), smp_load(int i); u64 t0 = ticks_ms(), t, at = t0, was = main_busy_ms(), wifi = 0, fox = 0; int calm = 0, key = 0, busy = 0, others = 0; if (sys.safemode || sys.installer) return;
    splash_hint("any key: do not wait");
    while ((t = ticks_ms() - t0) < MOST) {
        int w = wifi_settled(), f = !app_running() || seen_it || installing, i, n; Key k = getkey(30); if (k.ch || (k.key && k.key <= K_DCLICK)) { key = 1; break; }
        if (w && !wifi) wifi = t + 1; if (f && !fox) fox = t + 1;
        if (ticks_ms() - at >= (app_running() ? 500 : 150)) { u64 b = main_busy_ms(), d = ticks_ms() - at; busy = (int)((b - was) * 100 / d); was = b; at += d; cpu_usage(); for (i = 1, others = 0, n = smp_count(); i <= n; i++) others += smp_load(i); if (n) others /= n; calm = busy < 30 && others < 30 ? calm + 1 : 0; }
        if (f && calm > 1 && wifi_begun()) break; splash_step(90 + (int)(t * 9 / MOST), !f ? "Firefox" : "almost ready");      /* Wi-Fi connects in the background, in small steps: nobody waits for it. While its start is work for the processor, that is not calm */
    }
    snprintf(started_, sizeof started_, "%s after %d ms (Wi-Fi %d, Firefox %d; main core %d%%, others %d%%)", key ? "a key" : t >= MOST ? "not calm" : "calm", (int)(ticks_ms() - t0), (int)wifi, (int)fox, busy, others); klog("start: %s\n", started_);
}
/* after the start: why the WEB tab is not Firefox */
void linux_hint(void) { if (skipped) set_status(C_GW, "The last start stopped while Firefox was starting, so it was left out now. F5 opens it; log last shows what happened"); if (!sys.installer && !sys.safemode && !chosen && exists("/system/linux/system.img") != 1) set_status(C_GW, "Firefox is not on this disk: start from the USB stick and type upgrade"); }
int c_web(int c, char **v) { char b[400] = ""; int i, n = 0; for (i = 1; i < c && n < 380; i++) n += snprintf(b + n, sizeof b - n, i > 1 ? " %s" : "%s", v[i]); firefox_open(b); return 0; }
static int report(void) {
    char t[400]; u32 f; u64 t0; int vm = !web_direct(); if (!app_running()) { printf("Firefox is not running. %s\n", web_ended()); return 0; } printf("Firefox %s, a picture so far: %s\n", version, seen_it ? "yes" : "no"); f = web_frames(); if (vm) vm_cores(0); t0 = ticks_ms(); while (ticks_ms() - t0 < 1000) getkey(20);
    t[0] = 0; if (vm) vmdev_state(t, sizeof t); printf("pictures: %u, %u in the last second;%s\n", web_frames(), web_frames() - f, *t ? t : " nothing waits"); if (vm) { void vm_late(char *, int); char u[600]; vm_cores(1); vm_pace(t, sizeof t); printf("when you last looked: %s\n", t); vm_late(u, sizeof u); printf("sleeping cores: %s\n", u); } { char u[600]; linux_keys(u, 300); printf("last keys, ms down + until Linux took it + until the next picture: %s\n", u); } { void steps_line(char *o, int n), clocks_line(char *o, int n), audio_line(char *o, int n), power_show(void); char u[600]; steps_line(u, sizeof u); printf("longest steps of the main core: %s\n", u); audio_line(u, sizeof u); printf("sound: %s\n", u); clocks_line(u, sizeof u); printf("clocks of the cores: %s\n", u); printf("%d\xc2\xb0""C\n", temperature(0)); power_show(); } reporting = 1; web_say("report\n"); t0 = ticks_ms(); while (reporting && app_running() && ticks_ms() - t0 < 12000) getkey(20);
    if (reporting) { reporting = 0; printf(T_BAD "It does not answer: it stands still." T_TEXT "\n"); if (vm) vm_cores(1); } printf("A photo of this helps to find out why something hangs.\n"); return 0;
}
const char *browser_get(int what) { static u64 at; static int there; if (!at || ticks_ms() - at > 2000) there = exists("/system/linux/system.img") == 1, at = ticks_ms(); return !there ? 0 : what == 0 ? firefox_ ? "firefox" : "silden" : what == 1 ? at_boot ? "on" : "off" : shares; }
int c_browser(int c, char **v) {
    char why[300]; const char *x = c > 1 ? v[1] : "";
    if (!strcmp(x, "firefox") || !strcmp(x, "silden")) { if (*x == 'f' && exists("/system/linux/system.img") != 1) { printf("%s\n", missing); return 1; } set_mode(*x == 'f'); }
    else if (!strcmp(x, "boot") && c > 2) at_boot = strcmp(v[2], "off") != 0, save();
    else if (!strcmp(x, "share") && c > 2 && (!strcmp(v[2], "home") || !strcmp(v[2], "downloads") || !strcmp(v[2], "off"))) { strcpy(shares, v[2]); save(); if (app_running()) printf("This counts from the next start of Firefox (browser close, browser open).\n"); }
    else if (!strcmp(x, "install")) { if (!firefox_) set_mode(1); go_tab("WEB"); redraw(); begin(1); return 0; }
    else if (!strcmp(x, "how") && c > 2 && (!strcmp(v[2], "direct") || !strcmp(v[2], "vm"))) { if (app_running()) { printf("Close Firefox first (browser close).\n"); return 1; } web_how(!strcmp(v[2], "direct")); if (!web_able(why, sizeof why)) printf("%s\n", why); if (web_direct()) installed_(); else { char *t = read_file(HAVE, 0); snprintf(version, sizeof version, "%s", t ? t : ""); free(t); } save(); }
    else if (!strcmp(x, "tidy")) { if (app_running() || exists("/home/.firefox/app/firefox") != 1) { printf("First Firefox has to be moved: open it once, and close it.\n"); return 1; } if (exists("/system/linux/data.img") != 1) printf("There is nothing left of the virtual machine's Firefox.\n"); else { remove_path("/system/linux/data.img"); printf("The disk of the virtual machine is gone, with the Firefox that was in it.\n"); } return 0; }
    else if (!strcmp(x, "report")) return report();
    else if (!strcmp(x, "open")) { firefox_open(0); return 0; } else if (!strcmp(x, "close")) { app_goodbye(); app_halt(); redraw(); }
    else if (c > 1) { printf("usage: browser [firefox | silden]   which one the WEB tab is\n       browser boot on | off       start Firefox with the PC, behind the splash screen\n       browser share home | downloads | off   which folder of sildenOS Firefox may use\n       browser how direct | vm     as a program of sildenOS, or in a virtual machine as before 1.82\n       browser tidy                removes the disk of that virtual machine, once Firefox has moved\n       browser install | open | close\n       browser report              what Firefox is doing (when something hangs)\n"); return 1; }
    if (exists("/system/linux/system.img") != 1) { printf("The WEB tab is sildenWEB. %s\n", missing); return 0; }
    printf("The WEB tab is " T_HI "%s" T_TEXT ".\n", firefox_ ? "Firefox" : "sildenWEB"); if (firefox_) printf("It runs %s. Shared folder: %s\n", web_direct() ? "as a program of sildenOS" : "in a virtual machine (browser how direct changes that)", !strcmp(shares, "off") ? "none" : !strcmp(shares, "downloads") ? "/home/downloads" : "/home, downloads go to /home/downloads"); if (version[0]) printf("Firefox %s is installed, %s, and %s with the PC.\n", version, app_running() ? "running" : "closed", at_boot ? "starts" : "does not start"); else printf("Firefox is not installed%s\n", web_able(why, sizeof why) ? "." : ", and cannot run:"); if (!web_able(why, sizeof why)) printf("%s\n", why); return 0;
}
