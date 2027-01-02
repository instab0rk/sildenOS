/* The WEB tab: Firefox, which runs in the Linux of vm.c. This file draws the tab (the button that installs Firefox, how far that is, then the picture
 * from Linux), hands on keys, pointer and fingers, starts everything behind the splash screen, and talks with linux/system/init.
 * Steam has the same in a tab of its own, STEAM: what belongs to one of the two lies in the variables of SEAT, and web_seat() exchanges them for those of the other, as term.c does with
 * its terminals. Only the keys that are down, and whether there is a picture, lie side by side: the built-in keyboard (kbd.c) comes in between at any moment.
 * Where Linux cannot run, and after "browser silden", the tab belongs to sildenWEB (src/live/web.wren) instead. */
#include "vm.h"
extern u32 vm_frames; void vmdev_state(char *o, int n); void vm_cores(int show); int vm_screen(int *w, int *h); void vm_resize(int w, int h); void vm_size_tick(void); int vm_news(int *y0, int *y1); void vm_painted(int seen); void vm_pace(char *o, int n); u32 *vm_row(int y);
void canvas_seat(int k, Rect r), canvas_seat_place(int k, int *x, int *y), canvas_seat_dirty(int k, int y0, int y1); int canvas_seat_at(int k, int x, int y), canvas_over(int x, int y); int canvas_shown(void); int kbd_find(int ch, int *mod);
int linux_begin(int w, int h, const char *extra, char *why, int n); const char *linux_ended(void); int vm_able(char *why, int n); void vm_say(const char *s); void vm_goodbye(void); void vm_link(int on); int net_online(void); int kbd_layout_no(void);
u64 mem_used(void); extern int ev_x, ev_y, screen_hold; extern u32 clip_count, clip_linux; void share_folder(const char *path);
/* these go to the Linux of vm.c or, when Firefox runs without one, to fox.c */
int web_on(void), web_still(void), web_able(char *why, int n), web_screen(int *w, int *h), web_view(int v, int *y, int *w, int *h), web_name(int v, char *o, int n), web_news(int *a, int *b), web_begin(int w, int h, const char *x, char *why, int n), web_direct(void), web_how(int d); u32 *web_row(int y); void web_say(const char *s), web_painted(int seen), web_link(int on), web_size_tick(void), web_resize(int v, int w, int h), web_whole(int *w, int *h), web_front(int k, int v), web_close(int v), web_first(int v), web_freeze(int on), seat_halt(void), seat_goodbye(void), web_input(int dev, int t, int c, int v), web_every(int us); const char *web_ended(void); u32 web_frames(void); u64 web_rx(void);
static const char CFG[] = "/system/browser.cfg", HAVE[] = "/system/linux/firefox.txt";
enum { WEB_, STEAM_, DISCORD_, PROG_, SEATS, VIEWS = 6 };      /* VIEWS: so many windows of a program have a place of their own (wl.h). The first is the tab of the program, and the others get tabs that come and go: STEAM 2. All are numbered, the seat and SEATS for each view. PROG_: programs that somebody started in a terminal. Its window comes with their first one and goes with the last */
u32 web_names(void), theme_rgb(int c); void tiles_put(const char *name, const char *beside, int front), tiles_take(const char *from, const char *to); extern void *cur_owner; static void vdraw(Rect v);
 static u8 downs[SEATS][256]; static int seens[SEATS]; extern int seat_;      /* whose turn it is; most of what is here is about that one (web_seat) */
static const char *const tabs_[SEATS] = { "WEB", "STEAM", "DISCORD", "WINDOW" }, *const names_[SEATS] = { "Firefox", "Steam", "Discord", "The program" }, *const logs_[SEATS] = { "firefox", "steam", "discord", "program" }; static int discord_on, prog_on;      /* they have a tab */
#define NAME names_[seat_]
#define down downs[seat_]
#define seen_it seens[seat_]
static char shares[20] = "home"; static int firefox_, at_boot, patience, buttons, wheel_rest, percent, installing; static char note[300], version[40], doing[120], address[400];
int gpu_on(void); static void ldraw(Rect v), sdraw(Rect v), ddraw(Rect v), pdraw(Rect v); static void lkey(Key k); extern int steam_on, steam_direct; int steam_there(void);      /* steam_on: the tab shows Steam, in the Linux of vm.c, for as long as that runs; or, with steam_direct, as a program of sildenOS (fox.c) */
void gpu_said(const char *s);
static u64 waits; static int windows_, visible(void); int steam_test, steam_game; void tiles_game(int on); int tiles_big(void);          /* steam_game: the number of the game that runs */
extern int locked; static int front(void) { DrawFn d; if (locked) return -1; d = sys.tabs[tile_front()].draw; return d == vdraw ? (int)(u64)sys.tabs[tile_front()].ctx % SEATS : d == ldraw && firefox_ ? WEB_ : d == sdraw ? STEAM_ : d == ddraw ? DISCORD_ : d == pdraw ? PROG_ : -1; }      /* which of them has the keys */
int linux_tab(void) { return front() >= 0; } int steam_tab(void) { return front() == 1; } int web_seat(int k), web_on_(int k); void web_input_to(int k, int dev, int t, int c, int v);
int tab_find(const char *n);
static const char *name_(void) { return tabs_[seat_]; } static int fview(void) { Tab *t = &sys.tabs[tile_front()]; return !locked && t->draw == vdraw ? (int)(u64)t->ctx / SEATS : 0; }      /* and which of its windows */
static void vname(char *o, int v) { snprintf(o, 16, v ? "%s %d" : "%s", tabs_[seat_], v + 1); } static int shown_(int here) { char n[16]; int v; if (locked || !(seat_ || firefox_)) return 0; for (v = 0; v < VIEWS; v++) { vname(n, v); if (tile_shown(tab_find(n), here)) return 1; } return 0; }
static int there_(void) { return shown_(0); }      /* on one of the screens */
extern int tray_on; int linux_focus(void) { int k = front(); return !tray_on && k >= 0 && web_on_(k) && seens[k]; }
int firefox_tab(void) { return firefox_; }
/* it is on this screen, perhaps beside a window that has the keys: wheel and pointer are for the one they are on */
static int here_(void) { return !tray_on && web_on() && seen_it && shown_(1); }
/* who has the keys, for a key that comes while another screen is being drawn: until 2.29 it went to the window on that screen, and was lost to the one that was typed in (screen.c, side_swap) */
static struct { int front, focus, view, big; } keep_; static volatile int kept_;
void linux_keep(int on) { if (on) keep_.front = front(), keep_.focus = linux_focus(), keep_.view = fview(), keep_.big = tiles_big(); __asm__("mfence"); kept_ = on; }
static int kfront(void) { return !kept_ ? front() : locked ? -1 : keep_.front; } static int kfocus(void) { return !kept_ ? linux_focus() : !locked && keep_.focus; } static int kview(void) { return kept_ ? keep_.view : fview(); } static int kbig(void) { return kept_ ? keep_.big : tiles_big(); }
static int told[SEATS]; static void tell(void) { int k = kfront(), v = kview(); if (k >= 0 && told[k] != v) told[k] = v, web_front(k, v); }      /* which of its windows has the keys */
/* ---- keys ---- */
/* the last keys, for a photo when typing goes wrong (keyboard, hardware): how long they were down, when Linux took them, when the next picture came. Not which ones: it might be a password */
static struct { u64 at, up, pic; u32 no; int code; } last_[8]; static u32 nlast; u64 vm_took(u32 i); void vm_inputs(u32 *o);
static void key_note(int code, int on) { u32 q[4]; int i; if (on) { i = nlast++ & 7; vm_inputs(q); last_[i].at = ticks_ms(); last_[i].up = last_[i].pic = 0; last_[i].no = q[0]; last_[i].code = code; } else for (i = 0; i < 8; i++) if (last_[i].code == code && last_[i].at && !last_[i].up) last_[i].up = ticks_ms(); }
static void key_seen(void) { int i; u64 t = ticks_ms(); for (i = 0; i < 8; i++) if (last_[i].at && !last_[i].pic) last_[i].pic = t; }
void linux_keys(char *o, int n) {
    int i, k = snprintf(o, n, "%s", nlast ? "" : "none yet"); for (i = nlast > 8 ? (int)nlast - 8 : 0; i < (int)nlast && k < n - 40; i++) { u64 a = last_[i & 7].at, t = vm_took(last_[i & 7].no); k += snprintf(o + k, n - k, "%s", k ? "   " : "");
        k += last_[i & 7].up ? snprintf(o + k, n - k, "%d", (int)(last_[i & 7].up - a)) : snprintf(o + k, n - k, "down"); k += t >= a ? snprintf(o + k, n - k, " +%d", (int)(t - a)) : snprintf(o + k, n - k, " +?"); if (k < n - 12) k += last_[i & 7].pic ? snprintf(o + k, n - k, " +%d", (int)(last_[i & 7].pic - a)) : snprintf(o + k, n - k, " +-"); }
}
static void key_to(int k, int code, int on) { if (code <= 0 || code > 255 || downs[k][code] == on) return; downs[k][code] = on; key_note(code, on); web_input_to(k, 0, 1, code, on); web_input_to(k, 0, 0, 0, 0); }
static void key(int code, int on) { key_to(seat_, code, on); }
/* Ctrl, Shift, Alt and the pointer's Start key are up, whatever Linux thinks. It ignores what it knows already */
static void none_held(void) { static const u8 m[] = { 29, 97, 42, 54, 56, 100, 125 }; int i; for (i = 0; i < 7; i++) if (!down[m[i]]) web_input(0, 1, m[i], 0); web_input(0, 0, 0, 0); web_input(1, 1, 125, 0); web_input(1, 0, 0, 0); }
/* what is down for Linux but not on the keyboard any more */
int kbd_held(int code), kbd_waits(void); extern int kbd_caps;
static void held_check(void) { static const u8 m[] = { 29, 97, 42, 54, 56, 100 }; int i; for (i = 0; i < 6; i++) if (down[m[i]] && !kbd_held(m[i])) key(m[i], 0), klog("firefox: key %d was still down\n", m[i]); }
static void all_up_to(int k) { int i; for (i = 1; i < 256; i++) if (downs[k][i]) key_to(k, i, 0); } static void all_up(void) { all_up_to(seat_); }
void linux_quit(void) { if (!seen_it || seat_) { web_say("off\n"); return; } all_up(); key(29, 1); key(16, 1); key(16, 0); key(29, 0); }
/* Start+Q while a game runs: only the game ends, Steam stays. It is asked first, as with the cross of a window; the second time it has no choice */
static u64 quit_at; static int quit_said;
int game_quit(void) {
    if (!steam_game || !steam_on) return 0; if (quit_at && ticks_ms() - quit_at < 800) return 1; vm_say(quit_at ? "killgame\n" : "endgame\n"); klog("steam: the game is to end%s\n", quit_at ? ", at once" : ""); quit_at = ticks_ms(); quit_said = 0; return 1; }
static void quit_tick(void) { if (!steam_game) quit_at = 0; else if (quit_at && !quit_said && ticks_ms() - quit_at > 5000) quit_said = 1, notify(C_GW, "", "Steam", "The game has not closed yet. Perhaps it asks something. Start+Q once more ends it at once"); }
/* Ctrl+Q ends nothing: it is too close to Ctrl+W and Ctrl+Tab. A game gets it like any other key */
static int no_quit(void) { set_status(C_SUB, "Start+Q closes a window. Ctrl+Q does nothing here"); return 1; }
/* from the built-in keyboard: which keys go down and up. The numbers are nearly the same as Linux's. 1: sildenOS does not get this one */
static u8 plays[VIEWS];      /* which windows of Steam are games */
int linux_scan(int sc, int e0, int up) {
    static const u8 ext[][2] = { { 0x1C, 96 }, { 0x1D, 97 }, { 0x35, 98 }, { 0x38, 100 }, { 0x47, 102 }, { 0x48, 103 }, { 0x49, 104 }, { 0x4B, 105 }, { 0x4D, 106 }, { 0x4F, 107 }, { 0x50, 108 }, { 0x51, 109 }, { 0x52, 110 }, { 0x53, 111 }, { 0x5D, 127 } };
    static int logo; int i, c = 0, s = kfront(), game; if (e0 && (sc == 0x5B || sc == 0x5C)) { logo = !up; if (logo && kfocus()) all_up_to(s); return 0; }
    if (up) { int l = 0; if (!e0) l = sc <= 0x58 ? sc : 0; else for (i = 0; i < (int)(sizeof ext / 2); i++) if (ext[i][0] == sc) l = ext[i][1]; if (l) for (i = 0; i < SEATS; i++) if (downs[i][l]) key_to(i, l, 0); }      /* let go: Linux hears it also when a window of sildenOS is in front by now, or the key would stay down there */
    if (!kfocus() || screen_hold) return 0; game = s == STEAM_ && (steam_game || plays[kview()]); if (sc == 0x2A || sc == 0x36 || sc == 0x1D || sc == 0x38 || sc == 0x3A || sc == 0x45) ; else if (logo || (!e0 && ((sc >= 0x3B && sc <= 0x44) || sc == 0x57 || sc == 0x58) && !(game && kbig()))) return 0;      /* the Start key stays with sildenOS, and F1 to F12 when no game runs */
    if (e0) { if (sc == 0x2A || sc == 0x36) return 1; for (i = 0; i < (int)(sizeof ext / 2); i++) if (ext[i][0] == sc) c = ext[i][1]; } else if (sc <= 0x58) c = sc;
    if (c == 1 && !e0 && !up && (downs[s][29] || downs[s][97]) && (downs[s][42] || downs[s][54]) && !downs[s][56]) { all_up_to(s); return 0; }      /* Ctrl+Shift+Esc is SILDSCOPE, everywhere */
    if ((c == 111 || c == 83) && !up && (downs[s][29] || downs[s][97]) && (downs[s][56] || downs[s][100]) && !downs[s][42] && !downs[s][54]) { all_up_to(s); return 0; }      /* and Ctrl+Alt+Del */
    if (c == 15 && !e0 && !up && (downs[s][56] || downs[s][100]) && !downs[s][29] && !downs[s][97]) { all_up_to(s); return 0; }      /* and Alt+Tab, all windows */
    if (c && !up && !game && !downs[s][c] && c != 42 && c != 54 && c != 29 && c != 97 && c != 56 && c != 100 && c != 58 && c != 69 && kbd_waits()) return 0;      /* a key for sildenOS still waits (the main core was busy): F1 and then a word are for the terminal. This one waits behind it, and comes back in typed() when Linux is still in front */
    if (c && !up) tell(); if (c == 16 && !up && !game && (downs[s][29] || downs[s][97])) return no_quit();
    if (c && !up && c != 42 && c != 54 && c != 29 && c != 97 && c != 56 && c != 100 && c != 58 && c != 69 && !downs[s][29] && !downs[s][97] && !downs[s][56]) { void gesture_typed(u64 t); gesture_typed(ticks_ms()); }      /* hands on the touchpad while typing */
    if (c) key_to(s, c, !up); return !(sc == 0x2A || sc == 0x36 || sc == 0x1D || sc == 0x38 || sc == 0x3A || sc == 0x45);                          /* sildenOS keeps an eye on Shift and Ctrl too */
}
/* from other keyboards sildenOS only hears characters, and from the built-in one what came while another key waited: the key is pressed and let go for Linux */
static void typed(Key k) {
    static const u8 sp[] = { [K_UP] = 103, [K_DOWN] = 108, [K_RIGHT] = 106, [K_LEFT] = 105, [K_HOME] = 102, [K_END] = 107, [K_INS] = 110, [K_DEL] = 111, [K_PGUP] = 104, [K_PGDN] = 109, [K_ESC] = 1 };
    int m = 0, c = k.ch ? kbd_find(k.ch, &m) : k.key <= K_ESC ? sp[k.key] : 0, sh = k.shift || m & 1; if (!c) return; if (kbd_caps && !k.ctrl && ((k.ch | 32) - 'a' < 26u || (k.ch | 32) == 0xE5 || (k.ch | 32) == 0xE6 || (k.ch | 32) == 0xF8)) sh = !(m & 1);      /* Linux knows of Caps Lock too */ if (c == 16 && k.ctrl && !k.alt && !(steam_game && seat_ == STEAM_)) { no_quit(); return; }
    { const u8 md[] = { 29, 97, 42, 54, 56, 100 }, was[] = { k.ctrl, 0, sh, 0, k.alt, m > 1 }; int i; for (i = 0; i < 6; i++) key(md[i], was[i] != 0); key(c, 1); key(c, 0); for (i = 0; i < 6; i++) key(md[i], kbd_held(md[i]) != 0); }      /* as it was when the key was pressed, then as it is now */
}
/* ---- pointer ---- */
/* the window of this seat that is there, -1: none */
static int view_at(int x, int y) { int v; for (v = 0; v < VIEWS; v++) if (canvas_seat_at(seat_ + SEATS * v, x, y)) return v; return -1; }
static void place(int x, int y) {
    static int last[SEATS]; int cx, cy, w, h, at, v = view_at(x / sys.fw, y / sys.fh); if (v < 0 && !buttons && front() == seat_) v = fview(); if (v >= 0) last[seat_] = v; v = last[seat_]; canvas_seat_place(seat_ + SEATS * v, &cx, &cy); if (!web_view(v, &at, &w, &h) && v) return;
    x -= cx; y -= cy; if (x < 0) x = 0; if (y < 0) y = 0; if (x >= w) x = w - 1; if (y >= h) y = h - 1; y += at; web_whole(&w, &h); web_input(1, 3, 0, (int)((i64)x * 32767 / (w > 1 ? w - 1 : 1))); web_input(1, 3, 1, (int)((i64)y * 32767 / (h > 1 ? h - 1 : 1))); }
enum { PINCH = 2100 };
static void press(int b) { int i; for (i = 0; i < 3; i++) if ((b ^ buttons) >> i & 1) web_input(1, 1, 0x110 + i, b >> i & 1); buttons = b; }
/* d: 1/256 pixels, positive shows what is further down. 120 is one notch, which browsers take for about 53 pixels ... */
static void wheel(int d) { int n; wheel_rest += d; n = wheel_rest / 256 * 120 / 53; if (!n) return; wheel_rest -= n * 53 * 256 / 120; web_input(1, 2, 11, -n); { static int whole; whole += n; while (whole >= 120) web_input(1, 2, 8, -1), whole -= 120; while (whole <= -120) web_input(1, 2, 8, 1), whole += 120; } }
/* Two fingers that go apart or together: Firefox zooms smoothly when the wheel turns while the Start key is down (linux/system/firefox.cfg).
 * r: 1000 when it began; 0: they let go. The key is one of the pointer's own (vmdev.c): Linux looks at one device after the other, and so what was sent
 * by two of them can change places when it has much to do */
double log(double);
static void pinch_(int r, int x, int y) {
    static int last; int n; if (!r) { if (last) web_input(1, 1, 125, 0), web_input(1, 0, 0, 0); last = 0; return; } if (!linux_focus()) return; if (!last) { place(x, y); web_input(1, 1, 125, 1); web_input(1, 0, 0, 0); last = 1000; }
    n = (int)(log((double)r / last) * PINCH); if (!n) return; last = r; web_input(1, 2, 11, n); { static int whole; whole += n; while (whole >= 120) web_input(1, 2, 8, 1), whole -= 120; while (whole <= -120) web_input(1, 2, 8, -1), whole += 120; } web_input(1, 0, 0, 0);
}
void linux_pinch(int r, int x, int y) { static int s; int w, k = front(); if (r && k >= 0) s = k; w = web_seat(s); pinch_(r, x, y); web_seat(w); }
static int over_(int x, int y) { return view_at(x, y) >= 0; } int linux_over(int x, int y) { int k = front(); return k >= 0 && canvas_seat_at(k + SEATS * fview(), x, y); }
/* the one that the pointer is on */
int linux_wheel(int d) { int k, w = seat_, r = 0; for (k = 0; k < SEATS && !r; k++) { web_seat(k); if (here_() && (over_(sys.mx, sys.my) || (front() == k && !canvas_over(sys.mx, sys.my)))) wheel(d), web_input(1, 0, 0, 0), r = 1; } web_seat(w); return r; }
void web_way(int dx, int dy); int web_held(void), kbd_logo(void); int way_x, way_y;      /* pointer.c: how far the hand went, in 1/256 pixels, whatever the pointer did */
static int pointer_(int x, int y, int moved, int b, int notches, int smooth) {
    if (!here_() || (!buttons && !over_(x / sys.fw, y / sys.fh))) return 0;
    if (!moved && b < 0 && !notches && !smooth) return 0; if (b > 0 && tiles_touch(x / sys.fw, y / sys.fh)) redraw(); if (b > 0) tell(); web_way(way_x, way_y); place(x, y); if (b >= 0) press(b); if (notches) web_input(1, 2, 8, notches), web_input(1, 2, 11, notches * 120); if (smooth) wheel(smooth); web_input(1, 0, 0, 0); return 1;
}
int linux_pointer(int x, int y, int moved, int b, int notches, int smooth, int touch) { int k, i, w = seat_, r = 0; if (touch) return 0; for (i = 0; i < SEATS * 2 && !r; i++) { web_seat(k = i % SEATS); if (i >= SEATS || buttons) r = pointer_(x, y, moved, b, notches, smooth); } web_seat(w); return r; }      /* first the one that a button is down in */
/* Is sildenOS's arrow not to be seen? Over a game that hides it or draws its own; while Start is down it is there */
int web_bare(void); int linux_bare(int x, int y) { int k = front(), w, n; if (k < 0 || !linux_focus() || kbd_logo() || !(k == STEAM_ && (steam_game || plays[fview()])) || !canvas_seat_at(k + SEATS * fview(), x / sys.fw, y / sys.fh)) return 0; w = web_seat(k); n = web_bare(); web_seat(w); return n; }
/* Does the program with the keys hold the pointer? 1: it stays where it is. 2: it stays in the window, r in pixels. Games do that, to look around with the mouse; without it the pointer stood at the edge of the screen, or went to the other one, and the
 * view did not turn any more. While Start is down the pointer is free */
static int sw[VIEWS], sh[VIEWS];      /* how large each game draws */
/* r: where the pointer stays, in pixels. A game in a window that only hides the pointer does not expect it to get out, as it cannot on the whole screen: it stays in the picture, which may be smaller than the window */
int linux_held(Rect *r) { int k = front(), v = fview(), w, n = 0, at; if (k < 0 || !linux_focus() || kbd_logo()) return 0; w = web_seat(k); n = web_held(); if (!n && k == STEAM_ && plays[v] && web_bare()) n = 2; if (n) { canvas_seat_place(k + SEATS * v, &r->x, &r->y); if (!web_view(v, &at, &r->w, &r->h) || r->w < 1 || r->h < 1) n = 0; else if (k == STEAM_ && plays[v] && sw[v] > 0 && sh[v] > 0) { int a = r->w, b = r->h; if ((i64)sw[v] * b >= (i64)sh[v] * a) b = (int)((i64)sh[v] * a / sw[v]); else a = (int)((i64)sw[v] * b / sh[v]); if (a > 0 && b > 0) r->x += (r->w - a) / 2, r->y += (r->h - b) / 2, r->w = a, r->h = b; } } web_seat(w); return n; }
/* ---- starting ---- */
static u64 begun; extern u64 lx_diskt; extern volatile u64 lx_joined, lx_diskn; static struct { char what[16]; int ms; } stage[12]; static int nstage, st_cpu, st_disk, st_mb, st_all, st_mem, st_memn; extern u64 lx_memt; extern u32 lx_memn;
/* how long each step of the start took, for "browser report" */
static void step(const char *what) { if (!seat_ && nstage < 12) snprintf(stage[nstage].what, 16, "%s", what), stage[nstage++].ms = (int)(ticks_ms() - begun); }
int linux_launch(char *o, int n) { int i, k, was = 0; if (!st_all) return 0; k = snprintf(o, n, "The start took %d.%d s:", st_all / 1000, st_all / 100 % 10); for (i = 0; i < nstage; i++) k += snprintf(o + k, n - k, "%s %s %d ms", i ? "," : "", stage[i].what, stage[i].ms - was), was = stage[i].ms; return k + snprintf(o + k, n - k, ". The programs worked %d ms, the disk %d ms for %d MB, the firmware %d ms for memory, asked %d times\n", st_cpu, st_disk, st_mb, st_mem, st_memn); }
static int t_was, t_there, t_linked, t_taps; static u64 t_next, seen_at, pic_at, bye, rest_at, rest_from, rest_rx; static int again;
static void begin(int install) {
    begun = ticks_ms(); t_linked = -1; if (!seat_) nstage = st_all = 0, lx_diskt = lx_diskn = lx_joined = lx_memt = lx_memn = 0;
    if (!web_direct()) share_folder(seat_ == STEAM_ || !strcmp(shares, "off") ? "" : !strcmp(shares, "downloads") ? "/home/downloads" : "/home"); clip_linux = clip_count - 1;
    char w[300], x[600]; Rect v = sys.view; note[0] = 0; if (web_on()) return; if (front() == seat_) tiles_sync(), v = sys.view; seen_it = 0; percent = 0; installing = install; strcpy(doing, install ? "starting" : "");
    if (install && sys.readonly) { strcpy(note, "This disk is read-only, so there is no place to keep "), strcat(note, NAME), strcat(note, ". Install sildenOS on a disk first (install)."); return; }
    snprintf(x, sizeof x, "tz=%s share=%s%s%s", kbd_layout_no() ? "Europe/Oslo" : "UTC", shares, install ? " install=1" : "", seat_ != STEAM_ ? "" : steam_test == 1 ? " app=test" : steam_test == 3 ? " app=game" : steam_test == 4 ? " app=slow" : steam_test == 5 ? " app=trace" : steam_test ? " app=proton" : ""); if (!web_begin(v.w * sys.fw, v.h * sys.fh, x, w, sizeof w)) snprintf(note, sizeof note, "%s", w); if (front() == seat_) redraw();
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
static void rest_(void) { if (!web_on() || bye || rest_at) return; if (seat_) { set_status(C_TEXT, seat_ == STEAM_ ? "Steam goes on. Type steam to see it again; steam close ends it" : "Discord goes on. Type discord to see it again; discord close ends it"); return; } rest_at = rest_from = ticks_ms(); rest_rx = web_rx(); set_status(C_TEXT, installing ? "Firefox is still being installed; it goes on" : "Firefox is put away. Start+B brings it back"); }
static void wake(void) { if (!rest_at) return; if (web_still()) klog("firefox: goes on after %d s\n", (int)((ticks_ms() - rest_from) / 1000)); rest_at = 0; web_freeze(0); }
static void close_(void); void firefox_rest(void) { int k = front(), w = web_seat(k < 0 ? 0 : k); rest_(); web_seat(w); }
static void rest_tick(void) {
    u64 t = ticks_ms(); if (!rest_at || !web_on()) { rest_at = 0; return; }
    if (web_still()) { static u64 next; if (t < next) return; next = t + 1000; u64 mem_left(void), mem_low(void); const char *swap_get(void); if (mem_left() < (*swap_get() == 'o' ? sys.mem_total / 12 : mem_low() / 2)) { klog("firefox: closed, its memory is needed\n"); close_(); } return; }
    if (!seen_it || t - rest_at < 40000) return; if (web_rx() - rest_rx > 2 << 20 && t - rest_from < 1800000) { rest_at = t; rest_rx = web_rx(); return; }      /* something large is being fetched: up to half an hour more */
    web_freeze(1); klog("firefox: rests\n");
}
static void close_(void) { again = 0; if (!web_on() || bye) return; wake(); bye = ticks_ms(); linux_quit(); set_status(C_TEXT, "%s is being closed", NAME); }
size_t strcspn_(const char *s, const char *of);
/* something for Steam: a game to start, a page to show. Steam is started first when it does not run */
/* these have a window of their own, so Steam's main one stays as it is */
static int apart_(const char *what) { return !strcmp(what, "steam://open/friends") || !strcmp(what, "steam://open/settings") || !strncmp(what, "steam://rungameid/", 18); }
void steam_play(const char *what) { char m[120]; int w; if (!web_on_(STEAM_)) run_command("steam"); else if (!apart_(what)) go_tab("STEAM"); if (!web_on_(STEAM_) || !steam_direct) return; w = web_seat(STEAM_); snprintf(m, sizeof m, "open %s\n", what); web_say(m); web_seat(w); set_status(C_TEXT, "Steam is told. It can take a moment"); redraw(); }
/* uninstalls Firefox: the program, and its profile with bookmarks and passwords */
int firefox_remove(void) { int w = web_seat(WEB_), on = web_on(), ok; if (on) { web_seat(w); printf("Close Firefox first: " T_HI "browser close" T_TEXT "\n"); return 1; } printf("One moment ...\n"); redraw(); ok = remove_path("/home/.firefox"); version[0] = 0; web_seat(w); printf(ok ? "Firefox is removed. " T_HI "browser install" T_TEXT " fetches it again.\n" : T_BAD "That did not work." T_TEXT "\n"); fs_stat(); return !ok; }
/* ---- the icons in the top bar. k: 0 Firefox, 1 Steam, 2 Discord. 0: it does not run, 1: it does, but has no window to be seen, 2: it has one */
int tile_has(const char *name), pic_icon(int n, int cols); void pic_icon_is(int n, int cols, u8 *d, size_t len);
int linux_app(int k) { return k < 0 || k > DISCORD_ || !web_on_(k) ? 0 : tile_has(tabs_[k]) ? 2 : 1; }
/* draws the program's own icon, which comes from its files on this PC, into two cells. 0: there is none (yet) */
int linux_icon(int k, int x, int y) {
    static u64 next[3]; char p[200]; int c, i; if (k < 0 || k > DISCORD_) return 0;
    if (!(c = pic_icon(k, 2))) { size_t n = 0; u8 *d; char *v; if (next[k] && ticks_ms() < next[k]) return 0; next[k] = ticks_ms() + 60000;
        if (k == DISCORD_) { v = read_file("/home/.discord/version", 0); snprintf(p, sizeof p, "/home/.discord/app/app-%.*s/discord.png", v ? (int)strcspn_(v, "\r\n") : 0, v ? v : ""); free(v); } else strcpy(p, k ? "/home/.games/steam/.local/share/Steam/public/steam_tray_posix.png" : "/home/.firefox/app/browser/chrome/icons/default/default64.png");
        if (strstr(p, "..") || exists(p) != 1 || !(d = (u8 *)read_file(p, &n))) return 0; if (n < 16 || n > 1 << 20) { free(d); return 0; } pic_icon_is(k, 2, d, n); if (!(c = pic_icon(k, 2))) return 0; }
    for (i = 0; i < 2; i++) put(x + i, y, c, 0, i); return 1;
}
void firefox_open(const char *what) {                                          /* an address or words to search for, or nothing */
    char m[420]; go_tab("WEB"); if (!firefox_) { redraw(); return; } wake(); if (bye) { again = 1; set_status(C_TEXT, "Firefox is just being closed, and opens again then"); redraw(); return; } address[0] = 0; if (what && *what && !own_file(what, address, sizeof address)) safe_address(what, address, 230); if (!version[0]) { redraw(); return; }
    if (!web_on()) begin(0); else if (address[0] && seen_it) { snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } redraw();
}
int linux_view(void) { return !strcmp(shares, "off") ? 2 : !strcmp(shares, "home") ? 3 : 1; }      /* lx.h: view */
static int reporting; int linux_asked(void) { return reporting; }
/* a line from linux/system/init that is meant for us */
void linux_said(const char *s) {
    if (!strcmp(s, "up")) { web_say(net_online() ? "online\n" : "offline\n"); if (address[0]) { char m[420]; snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } }
    else if (!strncmp(s, "firefox ", 8)) { installing = 0; if (strcmp(version, s + 8)) { snprintf(version, sizeof version, "%s", s + 8); if (!sys.readonly) write_file(HAVE, version, strlen(version)); } }
    else if (!strncmp(s, "version ", 8)) installing = 0, snprintf(version, sizeof version, "%s", s + 8);
    else if (!strncmp(s, "open ", 5) && seat_ == DISCORD_) { if ((!strncmp(s + 5, "https://", 8) || !strncmp(s + 5, "http://", 7)) && there_()) { int w = web_seat(WEB_); if (firefox_ && !version[0]) set_status(C_GW, "Discord wants to open a page in Firefox, which is not installed yet (F5)"); else firefox_open(s + 5); web_seat(w); } else klog("discord: an address was not opened\n"); }      /* a click on a link. Only from a window that somebody sees, and only pages */
    else if (!strcmp(s, "missing")) { version[0] = 0; if (!seat_ && !sys.readonly) remove_path(HAVE); }
    else if (!strncmp(s, "progress ", 9)) { char *e; installing = seat_ != STEAM_ || steam_direct; percent = (int)strtoul(s + 9, &e, 10); while (*e == ' ') e++; snprintf(doing, sizeof doing, "%s", e); if (seat_ == STEAM_ && !steam_direct && !windows_) waits = ticks_ms(), seen_it = 0; }
    else if (!strncmp(s, "window ", 7) && seat_ == STEAM_) { windows_ = atoi(s + 7); waits = !windows_ && doing[0] ? ticks_ms() : 0; if (waits) seen_it = 0; else if (web_on() && visible()) seen_it = 1, pic_at = ticks_ms(); redraw(); }
    else if (!strncmp(s, "report ", 7)) { if (!strcmp(s + 7, "end")) reporting = 0; else if (reporting) printf(T_TEXT "%s\n", s + 7); }
    else if (!strncmp(s, "game ", 5)) { steam_game = seat_ == STEAM_ ? atoi(s + 5) : 0; klog("steam: game %d\n", steam_game); if (!gpu_on()) tiles_game(steam_game); redraw(); }      /* with the NVIDIA card its values in the top bar stay in sight */
    else if (!strncmp(s, "gpu ", 4)) gpu_said(s + 4);
    else if (!strncmp(s, "at ", 3)) step(s + 3);
    else if (!strncmp(s, "failed ", 7)) snprintf(note, sizeof note, "%s", s + 7), seat_ ? notify(C_BAD, "", NAME, "%s", note) : (void)0;
    if (there_() && !seen_it) redraw();
}
/* ---- the tab ---- */
static void center(Rect v, int y, int fg, const char *s) { int n = (int)strlen(s); if (n > v.w - 2) n = v.w - 2; text(v.x + (v.w - n) / 2, y, fg, C_BACK, "%.*s", n, s); }
static void button(Rect v, int y, const char *s, int k) { int w = (int)strlen(s) + 8; Rect r; r.x = v.x + (v.w - w) / 2; r.y = y; r.w = w; r.h = 3; fill(r, ' ', C_BACK, C_HI); text(r.x + 4, y + 1, C_BACK, C_HI, "%s", s); hotspot(r, k); }
/* pic_at: its first picture. Until it has settled it misses it when the screen changes its size */
static void draw_(Rect v) {
    int w, h, y = v.y + v.h / 3; char why[300], t[200];
    if (web_on() && web_screen(&w, &h) && seen_it) { canvas_seat(seat_, v); if (seat_ == PROG_ || ticks_ms() - pic_at > 4000) if (w != (v.w * sys.fw & ~7) || h != v.h * sys.fh) web_resize(0, v.w * sys.fw, v.h * sys.fh); return; }
    fill(v, ' ', C_TEXT, C_BACK);
    if (seat_ == PROG_) return; if (web_on()) {
        if (installing) { int bw = v.w < 90 ? v.w - 10 : 72, x = v.x + (v.w - bw) / 2, i; center(v, y, C_HI, seat_ == STEAM_ ? "INSTALLING STEAM" : seat_ ? "INSTALLING DISCORD" : "INSTALLING FIREFOX"); for (i = 0; i < bw; i++) put(x + i, y + 3, i < bw * percent / 100 ? 0x2588 : 0x2591, i < bw * percent / 100 ? C_TEXT : C_LINE, C_BACK); snprintf(t, sizeof t, "%d%%  %s", percent, doing); center(v, y + 5, C_TEXT, t); snprintf(t, sizeof t, "It goes on while you use other tabs. %s opens here when it is done.", NAME); center(v, y + 7, C_SUB, t); }
        else if (seat_ == STEAM_ && doing[0]) { int bw = v.w < 90 ? v.w - 10 : 72, x = v.x + (v.w - bw) / 2, i; center(v, y, C_HI, "STEAM IS STARTING"); if (percent) for (i = 0; i < bw; i++) put(x + i, y + 3, i < bw * percent / 100 ? 0x2588 : 0x2591, i < bw * percent / 100 ? C_TEXT : C_LINE, C_BACK); center(v, y + 5, C_TEXT, doing); center(v, y + 7, C_SUB, "The first time it fetches about 500 MB, which can take several minutes."); center(v, y + 8, C_SUB, "It goes on while you use other tabs. Its window opens here."); }
        else { snprintf(t, sizeof t, "%s is starting ...", NAME); center(v, y, C_TEXT, seat_ == STEAM_ && doing[0] ? doing : t); } return; }
    if (seat_ == STEAM_) { center(v, y, C_HI, "STEAM IS CLOSED"); return; }
    if (!web_able(why, sizeof why)) { center(v, y, C_HI, seat_ ? "DISCORD CANNOT RUN YET" : "FIREFOX CANNOT RUN YET"); center(v, y + 2, C_TEXT, why); if (strstr(why, "setup")) center(v, y + 4, C_TEXT, "Restart, press F2 when the Lenovo logo appears, look for \"AMD V(TM)\", \"SVM Mode\" or \"Virtualization\","), center(v, y + 5, C_TEXT, "set it to Enabled, and save with F10."); if (seat_) return; button(v, y + 8, "USE SILDENWEB, THE SMALL BUILT-IN BROWSER", -'b'); return; }
    if (seat_) {
        center(v, y, C_HI, version[0] ? "DISCORD IS CLOSED" : "DISCORD IS NOT INSTALLED YET"); button(v, y + 3, version[0] ? "OPEN DISCORD" : "INSTALL DISCORD", -'\n'); center(v, y + 7, C_SUB, version[0] ? "Enter does the same." : "Enter does the same. About 170 MB come from Discord, and need 500 MB on the disk.");
        if (!version[0]) center(v, y + 8, C_SUB, "It is Discord's own program, not a part of sildenOS: their terms of service apply to it."); if (note[0]) center(v, y + 10, C_BAD, note); else if (web_ended()[0]) center(v, y + 10, C_BAD, web_ended()); else if (!version[0] && !net_online()) center(v, y + 10, C_GW, "Not connected to the internet at the moment."); return;
    }
    center(v, y, C_HI, version[0] ? "FIREFOX IS CLOSED" : "FIREFOX IS NOT INSTALLED YET"); button(v, y + 3, version[0] ? "OPEN FIREFOX" : "INSTALL FIREFOX", -'\n');
    center(v, y + 7, C_SUB, version[0] ? "Enter does the same." : "Enter does the same. About 80 MB come from Mozilla; it needs an internet connection and takes a minute or two.");
    if (note[0]) center(v, y + 10, C_BAD, note); else if (web_ended()[0] && !strstr(web_ended(), "itself")) center(v, y + 10, C_BAD, web_ended()); else if (!version[0] && !net_online()) center(v, y + 10, C_GW, "Not connected to the internet at the moment.");
    snprintf(t, sizeof t, "[ use sildenWEB, the small built-in browser, instead ]"); center(v, y + 13, C_SUB, t); { Rect r; r.x = v.x + (v.w - (int)strlen(t)) / 2; r.y = y + 13; r.w = (int)strlen(t); r.h = 1; hotspot(r, -'b'); }
}
static void ldraw(Rect v) { int w = web_seat(0); draw_(v); web_seat(w); } static void sdraw(Rect v) { int w = web_seat(STEAM_); draw_(v); web_seat(w); } static void ddraw(Rect v) { int w = web_seat(DISCORD_); draw_(v); web_seat(w); } static void pdraw(Rect v) { int w = web_seat(PROG_); draw_(v); web_seat(w); }
static void set_mode(int firefox);
/* ---- the other windows of a program ---- */
static void key_(Key k); static void vkey(Key k) { int w = web_seat((int)(u64)sys.tabs[sys.tab].ctx % SEATS); key_(k); web_seat(w); }
static void vdraw(Rect v) { int id = (int)(u64)sys.tabs[sys.tab].ctx, was = web_seat(id % SEATS), y, w, h; if (web_on() && seen_it && web_view(id / SEATS, &y, &w, &h)) { int all = !v.x && !v.y && v.w == sys.cols && v.h == sys.rows, ww = all ? sys.xres : v.w * sys.fw, hh = all ? sys.yres : v.h * sys.fh; canvas_seat(id, v); if (w != ww || h != hh) web_resize(id / SEATS, ww, hh); } else fill(v, ' ', C_TEXT, C_BACK); web_seat(was); }
static void drop_one(int i) { if (i < 1) return; if (sys.tab == i) sys.tab = 0; else if (sys.tab > i && sys.tab != DESK2) sys.tab--; memmove(&sys.tabs[i], &sys.tabs[i + 1], (sys.ntabs - i - 1) * sizeof(Tab)); sys.ntabs--; }
static int is_on(int v) { int y, w, h; return web_on() && web_view(v, &y, &w, &h); } static int others(int but) { int v, n = 0; for (v = 0; v < VIEWS; v++) n += v != but && is_on(v); return n; }
static void views_look(void) {
    static u64 gone[SEATS], moved[SEATS]; static int from[SEATS]; static u32 names[SEATS]; char n[16], m[16], t[80]; int v, i, k = seat_, on, first = 0, run = web_on(); u64 now = ticks_ms(); if (!run) told[k] = from[k] = 0;
    for (v = 1; v < VIEWS; v++) { vname(n, v); i = tab_find(n); on = run && seen_it && is_on(v); if (!is_on(v) && from[k] == v) from[k] = 0; if (on && !first) first = v;
        if (on && i < 0 && !(from[k] == v && now - moved[k] < 1500)) { void *o = cur_owner; vname(m, 0); cur_owner = 0; add_tab(n, vdraw, (KeyFn)vkey); cur_owner = o; if ((i = tab_find(n)) < 0) continue; sys.tabs[i].ctx = (void *)(u64)(k + SEATS * v); tiles_put(n, m, front() == k && !steam_game); web_name(v, t, sizeof t); klog("%s: window %d: %s\n", logs_[k], v + 1, t); redraw(); }
        else if (!on && i > 0) { drop_one(i); klog("%s: window %d has gone\n", logs_[k], v + 1); redraw(); } }
    if (first && !is_on(0)) { if (!gone[k]) gone[k] = now; else if (now - gone[k] > 700 && !from[k]) { from[k] = first; moved[k] = now; gone[k] = 0; web_first(first); vname(n, first); vname(m, 0); tiles_take(n, m); drop_one(tab_find(n)); told[k] = 0; klog("%s: window %d is the first one now\n", logs_[k], first + 1); redraw(); } } else gone[k] = 0;
    if (names[k] != web_names()) { names[k] = web_names(); if (shown_(0) && (first || k == STEAM_ || k == PROG_)) redraw(); }
}
/* ---- games in Steam ----
 * Each gets the whole screen, without a frame and without the bar, when it opens its window. Start+F: a window among the others, and back. Start+Shift+F: its shape there, for a very wide screen; Start+Shift+R: half as
 * many pixels each way, four times less to draw. What it draws is made as large as fits and keeps its shape (wl.c: fit). Both are remembered */
static int g_shape, g_half, g_read; static const char GAMES[] = "/system/games.cfg"; int web_game(int v); void web_game_size(int v, int w, int h); void tiles_play(const char *name, int on); int tiles_bare(void);
static void games_look(void) {
    int v; char n[16], *t, b[20]; if (!g_read) { g_read = 1; if ((t = read_file(GAMES, 0))) { if (cfg_get(t, "shape", b, 20)) g_shape = atoi(b) % 3; if (cfg_get(t, "half", b, 20)) g_half = atoi(b) == 1; free(t); } if (g_shape < 0) g_shape = 0; }
    for (v = 1; v < VIEWS; v++) {
        int on = web_on() && is_on(v) && web_game(v), w = 0, h = 0; vname(n, v); if (on && tab_find(n) < 0) on = 0;
        if (on != plays[v]) { plays[v] = on; sw[v] = sh[v] = 0; tiles_play(n, on); klog("steam: %s %s\n", n, on ? "is a game and gets the whole screen" : "is no game any more"); redraw(); }
        if (!on) continue; if (front() == STEAM_ && fview() == v && tiles_bare()) { w = sys.xres; h = sys.yres; if (g_shape && (i64)w * (g_shape == 1 ? 27 : 9) > (i64)h * (g_shape == 1 ? 64 : 16)) w = h * (g_shape == 1 ? 64 : 16) / (g_shape == 1 ? 27 : 9); if (g_half) w /= 2, h /= 2; w &= ~1; h &= ~1; } else if (front() == STEAM_ && fview() == v && !sw[v]) ; else continue;      /* as one window among others it goes on drawing as large as before, and its picture is made smaller: some games do not grow again */
        if (w != sw[v] || h != sh[v]) { sw[v] = w; sh[v] = h; web_game_size(v, w, h); if (w) klog("steam: the game draws %d x %d\n", w, h); }
    }
}
/* 1: that was for a game */
int game_shape(int half) { static const char *const s[] = { "as wide as the screen", "21:9", "16:9" }; char b[60]; int n; if (front() != STEAM_ || !plays[fview()] || !tiles_bare()) return 0; if (half) g_half = !g_half; else g_shape = (g_shape + 1) % 3; n = snprintf(b, sizeof b, "shape=%d\nhalf=%d\n", g_shape, g_half); if (!sys.readonly) write_file(GAMES, b, n); set_status(C_TEXT, "The game: %s, %s", s[g_shape], g_half ? "half as many pixels each way" : "all pixels"); return 1; }
/* Start+Q on one of several: only that one is closed, as with its own cross */
/* A game is asked to end. One that hangs does not hear that: the same keys once more, from 1.5 to 30 seconds later, end it at once */
void web_end(int v); static int game_close(int v) { static u64 at[VIEWS]; u64 t = ticks_ms(); if (at[v] && t - at[v] < 1500) return 1; if (at[v] && t - at[v] < 30000) { at[v] = 0; web_end(v); set_status(C_TEXT, "The game is ended"); return 1; } at[v] = t; web_close(v); set_status(C_TEXT, "The game was asked to end. Is it still there? Then Start+Q once more"); return 1; }
int linux_close(void) { int k = front(), v = fview(), w, r = 0; if (k < 0) return 0; if (k == STEAM_ && v && plays[v]) { w = web_seat(k); r = game_close(v); web_seat(w); return r; } w = web_seat(k); if (v || k == PROG_ || (is_on(0) && others(0))) web_close(v), r = 1; web_seat(w); return r; }
/* what stands in the frame: the tab's name, or what the window calls itself when that says more */
const char *linux_window(const char *tab, int most) {
    static char t[84]; int k, n, v, w; if (most < 4) return tab; for (k = 0; k < SEATS; k++) if (!strncmp(tab, tabs_[k], n = (int)strlen(tabs_[k])) && (!tab[n] || (tab[n] == ' ' && tab[n + 1]))) break; if (k == SEATS) return tab; v = tab[n] ? atoi(tab + n) - 1 : 0; if (v < 0 || v >= VIEWS) return tab;
    w = web_seat(k); n = is_on(v) && seen_it && (v || k == STEAM_ || k == PROG_ || others(0)) && web_name(v, t, sizeof t) && stricmp(t, tab); web_seat(w); if (!n) return tab; for (n = k = 0; t[n]; n++) if ((t[n] & 0xC0) != 0x80 && k++ == most) { t[n] = 0; break; } return t;
}
static void key_(Key k) {
    if (!web_on() && (seat_ == STEAM_ || seat_ == PROG_)) return; if (!web_on()) { if (k.ch == '\n' && !k.ctrl) begin(!version[0]); else if (k.ch == 'b' && !k.ctrl && !seat_) set_mode(0), set_status(C_TEXT, "sildenWEB is the browser now. browser firefox changes back."); return; }
    if (!seen_it) return;
    if (k.key == K_CLICK || k.key == K_DCLICK || k.key == K_HOLD) { int b = k.key == K_HOLD ? 2 : 1; place(ev_x, ev_y); web_input(1, 0, 0, 0); press(b); web_input(1, 0, 0, 0); press(0); web_input(1, 0, 0, 0); return; }      /* a finger on the glass */
    if (k.key > K_ESC || k.logo) return; typed(k);
}
static void lkey(Key k) { int w = web_seat(0); key_(k); web_seat(w); } static void skey(Key k) { int w = web_seat(STEAM_); key_(k); web_seat(w); } static void dkey(Key k) { int w = web_seat(DISCORD_); key_(k); web_seat(w); } static void pkey(Key k) { int w = web_seat(PROG_); key_(k); web_seat(w); }
/* A start that never got to an end: the note is on the disk while Linux starts with the PC, and goes away when Firefox shows itself or the main
 * loop has gone on for 45 seconds. When it is still there at the next start, Firefox waits until somebody opens it */
static const char NOTE[] = "/system/linux/starting"; static u64 note_at; static int skipped;
static void note_tick(void) { if (note_at && (seen_it || !web_on() || ticks_ms() - note_at > 45000)) { note_at = 0; remove_path(NOTE); } }
static int no_window(void) { return seat_ == STEAM_ && waits && ticks_ms() - waits < 300000; }      /* Steam has no window yet and says how far it is. Not a word for five minutes: then its screen is shown all the same */
static int visible(void) { int w, h, i, x; if (!web_screen(&w, &h)) return 0; for (i = 1; i < 8; i++) { u32 *r = web_row(h * i / 8); if (r) for (x = 8; x < w; x += 16) if ((r[x] & 0xffffff) && (r[x] & 0xffffff) != (theme_rgb(C_BACK) & 0xffffff)) return 1; } return 0; }      /* more than an empty screen */
/* from the main loop: new pictures, and what has changed */
static void drop_tab(DrawFn d);
/* Discord puts the number of messages for you into its title: "(3) Discord | ...". When that grows and nobody looks, sildenOS says so. Who wrote what stays in the window */
int web_title(char *o, int n), web_windows(void); void tiles_away(const char *name);
/* Discord hides its window when its own cross is clicked, and goes on. So its tab goes out of sight as with Start+Q, and coming back to it asks for the window again. Not while it brings itself up to date: then it ends and starts */
static int d_main; static void hidden_look(void) { static u64 since, asked; static int away; u64 t = ticks_ms(); if (web_windows()) { since = asked = 0; away = 0; return; } if (!d_main || !seen_it || bye) return; if (!since) since = t; if (t - since < 2000) return; if (!away) { away = 1; tiles_away(name_()); set_status(C_TEXT, "Discord goes on out of sight. discord brings it back, discord close ends it"); redraw(); } else if (there_() && t - asked > 8000) asked = t, web_say("show\n"); }
static void title_look(void) { static int was; char t[80]; int n; if (!web_title(t, sizeof t)) return; if (t[0]) d_main = !strstr(t, "Updater"); n = t[0] == '(' ? atoi(t + 1) : 0; if (n > was && !(there_() && seen_it)) notify(C_HI, "", "Discord", n == 1 ? "A new message for you" : "%d new messages for you", n); was = n; }
/* A program from a terminal has opened a window: it comes beside what is there, and does not take the keys from whoever is typing */
int web_programs(void); static void prog_look(void) {
    int n = web_programs(); if (n && !prog_on) { void *o = cur_owner; prog_on = 1; bye = 0; seen_it = t_was = t_there = buttons = 0; begun = ticks_ms(); memset(downs[PROG_], 0, 256); cur_owner = 0; add_tab("WINDOW", pdraw, pkey); cur_owner = o; tiles_put("WINDOW", "", 0); klog("program: a window\n"); redraw(); }
    else if (!n && prog_on) { prog_on = seen_it = t_was = t_there = buttons = 0; memset(downs[PROG_], 0, 256); views_look(); drop_tab(pdraw); klog("program: its windows have gone\n"); redraw(); }
}
static void tick_(void) {
    int y0, y1, run = web_on(), here = front() == seat_, shown = there_(), web_late(void); web_size_tick(); if (web_late()) redraw(); views_look(); if (here && run) tell(); if (seat_ == PROG_ ? !prog_on : seat_ == STEAM_ ? !steam_on : seat_ ? !discord_on : !firefox_ && !run) return; if (seat_ == STEAM_) quit_tick(), games_look(); else if (!seat_) note_tick(); if (shown) wake(); else if (!seat_) rest_tick();      /* Steam goes on out of sight: it may be fetching a game. Discord as well: somebody may call */
    if (bye && (!run || ticks_ms() - bye > (seat_ == STEAM_ ? gpu_on() ? 80000 : 25000 : 14000))) { if (run) seat_halt(), run = 0; bye = 0; set_status(C_TEXT, "%s is closed", NAME); if (again) { again = 0; begin(0); run = web_on(); t_was = 0; } redraw(); }
    if (web_still()) { if (t_there) all_up(), buttons = 0; t_there = 0; return; }
    if (t_there && !here && run && !bye) { all_up(); if (buttons) press(0), web_input(1, 0, 0, 0); } if (here && !t_there && run) none_held(); t_there = here; if (here && run) held_check();
    if (seat_ == DISCORD_ && !run && t_was && version[0] && !web_ended()[0] && !note[0]) { bye = 0; discord_on = seen_it = t_was = t_there = buttons = percent = 0; memset(downs[seat_], 0, 256); drop_tab(ddraw); redraw(); return; }      /* it was closed: its tab goes. When something went wrong it stays, and says what */
    if (seat_ == DISCORD_ && run) title_look(), hidden_look(); else if (seat_ == DISCORD_) d_main = 0;
    if (seat_ == STEAM_ && !run && t_was) { if (steam_game) steam_game = 0, tiles_game(0); bye = 0; seen_it = t_was = t_there = buttons = percent = 0; memset(downs[1], 0, 256); if (web_ended()[0]) klog("steam: %s\n", web_ended()); steam_on = steam_direct = 0; drop_tab(sdraw); redraw(); return; }
    if (run != t_was) { t_was = run; memset(downs[seat_], 0, 256); buttons = 0; t_linked = -1; if (!run) seen_it = 0; if (shown) redraw(); }
    if (run) { int on = net_online(); if (on != t_linked) { if (t_linked >= 0) web_say(on ? "online\n" : "offline\n"); t_linked = on; web_link(on); } }
    if (run && seen_it && clip_linux != clip_count) { clip_linux = clip_count; { int n; if (*clipboard() || clip_image(&n)) web_say("clip\n"); } }                /* copied in sildenOS: Firefox may paste it */
    { if (!run || !seen_it) t_taps = 0, t_next = 0; else if (here && t_taps < 4 && ticks_ms() > t_next) { t_next = ticks_ms() + 1500; t_taps++; if (!down[42]) key(42, 1), key(42, 0); } }      /* a tap on Shift: until then the window manager may not have given the keyboard to the window */
    if (!run || !seen_it) seen_at = 0; else if (!seen_at) seen_at = ticks_ms(); else if (seen_at > 1 && ticks_ms() - seen_at > 40000) { char t[400]; vmdev_state(t, sizeof t); klog("%s: %u pictures after 40 s;%s\n", logs_[seat_], web_frames(), *t ? t : " nothing waits"); web_say("report\n"); seen_at = 1; }      /* into the log, for the case that it stops */
    { int power_hot(int film), live_on(void); extern int card_mhz; web_every(seen_it && !shown ? 45000 : power_hot(live_on()) ? 33333 : (1000000000 + card_mhz - 1) / card_mhz); }      /* nobody looks, or it is hot: fewer pictures. Firefox never draws more than are shown */
    if (run && web_news(&y0, &y1)) { key_seen(); if (!seen_it && !no_window() && (seat_ == PROG_ || visible())) { seen_it = 1; pic_at = ticks_ms(); if (!seat_ && web_direct()) { u64 c; if (lx_joined > begun && nstage < 11) strcpy(stage[nstage].what, "window"), stage[nstage++].ms = (int)(lx_joined - begun); step("first picture"); st_all = (int)(pic_at - begun); web_load(0, &c); st_cpu = (int)c; st_disk = (int)(lx_diskt / tsc_ms()); st_mb = (int)(lx_diskn >> 20); st_mem = (int)(lx_memt / tsc_ms()); st_memn = lx_memn; } if (!seat_) disk_report("until the first picture"); klog("%s: a picture %d ms after the start\n", logs_[seat_], (int)(ticks_ms() - begun)); if (web_direct()) web_say("report\n"); if (!seat_ && address[0]) { char m[420]; snprintf(m, sizeof m, "open %s\n", address); web_say(m); address[0] = 0; } if (shown) redraw(); } else if (shown) { int v, at, w, h; for (v = 0; v < VIEWS; v++) if ((web_view(v, &at, &w, &h) || !v) && y0 < at + h && y1 > at) canvas_seat_dirty(seat_ + SEATS * v, y0 > at ? y0 - at : 0, (y1 < at + h ? y1 : at + h) - at); flush(); } web_painted(shown && seen_it); }
}
/* ---- several of them ---- */
#define SEAT X(buttons) X(wheel_rest) X(percent) X(installing) X(note) X(doing) X(address) X(begun) X(t_was) X(t_there) X(t_linked) X(t_taps) X(t_next) X(seen_at) X(pic_at) X(bye) X(again) X(rest_at) X(rest_from) X(rest_rx) X(clip_linux) X(version)
int web_seat(int k) {
    static u8 kept[SEATS][1200]; int was = seat_, n; if (k == was) return was;
#define X(v) memcpy(kept[was] + n, &v, sizeof v); n += sizeof v;
    n = 0; SEAT
#undef X
#define X(v) memcpy(&v, kept[k] + n, sizeof v); n += sizeof v;
    n = 0; SEAT
#undef X
    seat_ = k; return was;
}
static void boot_tick(void);
void linux_tick(void) { int k = front(), w = seat_; boot_tick(); void lx_keys(int desk); lx_keys(k == PROG_ ? 3 : k >= 0 ? k ? 3 - k : 0 : !locked && !tile_front() ? -1 : -2); for (k = 0; k < SEATS; k++) { web_seat(k); if (k == PROG_) prog_look(); tick_(); } web_seat(w); }
void linux_clipped(void) { int w = web_seat(steam_on && !steam_direct); clip_linux = clip_count; web_seat(w); }      /* the virtual machine has copied something */
static void drop_tab(DrawFn d) { int i; for (i = 0; i < sys.ntabs; i++) if (sys.tabs[i].draw == d) { if (sys.tab == i) sys.tab = 0; else if (sys.tab > i && sys.tab != DESK2) sys.tab--; memmove(&sys.tabs[i], &sys.tabs[i + 1], (sys.ntabs - i - 1) * sizeof(Tab)); sys.ntabs--; break; } }
/* ---- which browser ---- */
size_t strcspn_(const char *s, const char *of);
int vm_able(char *why, int n); static void installed_(void) { int there = exists("/home/.firefox/app/firefox") == 1; char *t, *a; if (there && !version[0]) { t = read_file("/home/.firefox/app/application.ini", 0); a = t ? strstr(t, "\nVersion=") : 0; snprintf(version, sizeof version, "%.*s", a ? (int)strcspn_(a + 9, "\r\n") : 3, a ? a + 9 : "?"); free(t); } if (!there && exists("/system/linux/data.img") != 1) version[0] = 0; }
static int chosen;                                                              /* sildenWEB because somebody said so, not because Firefox cannot run */
static const char missing[] = "Firefox needs /system/linux/system.img, which is not on this disk. Start from the sildenOS USB stick and type upgrade: that adds it and keeps your files.";
static void save(void) { char b[120]; int n = snprintf(b, sizeof b, "web=%s\nstart=%s\nwait=%d\nshare=%s\nhow=%s\n", firefox_ || !chosen ? "firefox" : "silden", at_boot ? "on" : "off", patience, shares, web_direct() ? "direct" : "vm"); if (!sys.readonly) write_file(CFG, b, n); }
static void set_mode(int f) {
    if (f == firefox_) return; seat_goodbye(); seat_halt(); firefox_ = f; chosen = !f; save(); drop_tab(ldraw);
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
    { Rect v = sys.view; sys.view = rect(1, 2, sys.cols - 2, sys.rows - 3); begin(0); sys.view = v; }
}
/* The splash screen stays until the PC has time for somebody: the processor has calmed down for a third of a second, and Firefox shows itself, if it starts with the PC. Only then does the login
 * page come. Any key: at once. Never longer than half a minute */
static char started_[160]; const char *boot_how(void) { return started_; }
void boot_wait(void) {
    u64 MOST = patience > 30 ? (u64)patience * 1000 : 30000; int wifi_settled(void), wifi_begun(void), smp_count(void), smp_load(int i); u64 t0 = ticks_ms(), t, at = t0, was = main_busy_ms(), wifi = 0, fox = 0; int calm = 0, key = 0, busy = 0, others = 0; if (sys.safemode || sys.installer) return;
    splash_hint("any key: do not wait");
    while ((t = ticks_ms() - t0) < MOST) {
        int w = wifi_settled(), f = !web_on() || seen_it || installing, i, n; Key k = getkey(30); if (k.ch || (k.key && k.key <= K_DCLICK)) { key = 1; break; }
        if (w && !wifi) wifi = t + 1; if (f && !fox) fox = t + 1;
        if (ticks_ms() - at >= (web_on() ? 500 : 150)) { u64 b = main_busy_ms(), d = ticks_ms() - at; busy = (int)((b - was) * 100 / d); was = b; at += d; cpu_usage(); for (i = 1, others = 0, n = smp_count(); i <= n; i++) others += smp_load(i); if (n) others /= n; calm = busy < 30 && others < 30 ? calm + 1 : 0; }
        if (f && calm > 1 && wifi_begun() && (t > 4000 || !bt_finding())) break; splash_step(90 + (int)(t * 9 / MOST), !f ? "Firefox" : "almost ready");      /* Wi-Fi connects in the background, in small steps: nobody waits for it. While its start is work for the processor, that is not calm */
    }
    snprintf(started_, sizeof started_, "%s after %d ms (Wi-Fi %d, Firefox %d; main core %d%%, others %d%%)", key ? "a key" : t >= MOST ? "not calm" : "calm", (int)(ticks_ms() - t0), (int)wifi, (int)fox, busy, others); klog("start: %s\n", started_);
}
/* after the start: why the WEB tab is not Firefox */
void linux_hint(void) { if (skipped) set_status(C_GW, "The last start stopped while Firefox was starting, so it was left out now. F5 opens it; log last shows what happened"); if (!sys.installer && !sys.safemode && !chosen && exists("/system/linux/system.img") != 1) set_status(C_GW, "Firefox is not on this disk: start from the USB stick and type upgrade"); }
int c_web(int c, char **v) { char b[400] = ""; int i, n = 0; for (i = 1; i < c && n < 380; i++) n += snprintf(b + n, sizeof b - n, i > 1 ? " %s" : "%s", v[i]); firefox_open(b); return 0; }
static int report(void) {
    char t[400]; u32 f; u64 t0; int vm = !web_direct(); if (!web_on()) { printf("%s is not running. %s\n", NAME, web_ended()); return 0; } printf("%s %s, a picture so far: %s\n", NAME, seat_ == STEAM_ && vm ? "in its virtual machine" : version, seen_it ? "yes" : "no"); f = web_frames(); if (vm) vm_cores(0); t0 = ticks_ms(); while (ticks_ms() - t0 < 1000) getkey(20);
    t[0] = 0; if (vm) vmdev_state(t, sizeof t); printf("pictures: %u, %u in the last second;%s\n", web_frames(), web_frames() - f, *t ? t : " nothing waits"); if (vm) { void vm_late(char *, int); char u[600]; vm_cores(1); vm_pace(t, sizeof t); printf("when you last looked: %s\n", t); vm_late(u, sizeof u); printf("sleeping cores: %s\n", u); } { char u[600]; linux_keys(u, 300); printf("last keys, ms down + until Linux took it + until the next picture: %s\n", u); { void usb_beat(char *, int); usb_beat(u, sizeof u); printf("keyboard: %s\n", u); } } { void steps_line(char *o, int n), clocks_line(char *o, int n), audio_line(char *o, int n), power_show(void); char u[600]; steps_line(u, sizeof u); printf("longest steps of the main core: %s\n", u); audio_line(u, sizeof u); printf("sound: %s\n", u); clocks_line(u, sizeof u); printf("clocks of the cores: %s\n", u); printf("%d\xc2\xb0""C\n", temperature(0)); power_show(); } reporting = 1; web_say("report\n"); t0 = ticks_ms(); while (reporting && web_on() && ticks_ms() - t0 < 12000) getkey(20);
    if (reporting) { reporting = 0; printf(T_BAD "It does not answer: it stands still." T_TEXT "\n"); if (vm) vm_cores(1); } printf("A photo of this helps to find out why something hangs.\n"); return 0;
}
const char *browser_get(int what) { static u64 at; static int there; if (!at || ticks_ms() - at > 2000) there = exists("/system/linux/system.img") == 1, at = ticks_ms(); return !there ? 0 : what == 0 ? firefox_ ? "firefox" : "silden" : what == 1 ? at_boot ? "on" : "off" : shares; }
int c_browser(int c, char **v) {
    char why[300]; const char *x = c > 1 ? v[1] : "";
    if (!strcmp(x, "firefox") || !strcmp(x, "silden")) { if (*x == 'f' && exists("/system/linux/system.img") != 1) { printf("%s\n", missing); return 1; } set_mode(*x == 'f'); }
    else if (!strcmp(x, "boot") && c > 2) at_boot = strcmp(v[2], "off") != 0, save();
    else if (!strcmp(x, "share") && c > 2 && (!strcmp(v[2], "home") || !strcmp(v[2], "downloads") || !strcmp(v[2], "off"))) { strcpy(shares, v[2]); save(); if (web_on()) printf("This counts from the next start of Firefox (browser close, browser open).\n"); }
    else if (!strcmp(x, "install")) { if (!firefox_) set_mode(1); go_tab("WEB"); redraw(); begin(1); return 0; }
    else if (!strcmp(x, "how") && c > 2 && (!strcmp(v[2], "direct") || !strcmp(v[2], "vm"))) { if (web_on()) { printf("Close Firefox first (browser close).\n"); return 1; } web_how(!strcmp(v[2], "direct")); if (!web_able(why, sizeof why)) printf("%s\n", why); if (web_direct()) installed_(); else { char *t = read_file(HAVE, 0); snprintf(version, sizeof version, "%s", t ? t : ""); free(t); } save(); }
    else if (!strcmp(x, "tidy")) { if (web_on() || exists("/home/.firefox/app/firefox") != 1) { printf("First Firefox has to be moved: open it once, and close it.\n"); return 1; } if (exists("/system/linux/data.img") != 1) printf("There is nothing left of the virtual machine's Firefox.\n"); else { remove_path("/system/linux/data.img"); printf("The disk of the virtual machine is gone, with the Firefox that was in it.\n"); } return 0; }
    else if (!strcmp(x, "report")) return report();
    else if (!strcmp(x, "open")) { firefox_open(0); return 0; } else if (!strcmp(x, "close")) { seat_goodbye(); seat_halt(); redraw(); }
    else if (c > 1) { printf("usage: browser [firefox | silden]   which one the WEB tab is\n       browser boot on | off       start Firefox with the PC, behind the splash screen\n       browser share home | downloads | off   which folder of sildenOS Firefox may use\n       browser how direct | vm     as a program of sildenOS, or in a virtual machine as before 1.82\n       browser tidy                removes the disk of that virtual machine, once Firefox has moved\n       browser install | open | close\n       browser report              what Firefox is doing (when something hangs)\n"); return 1; }
    if (exists("/system/linux/system.img") != 1) { printf("The WEB tab is sildenWEB. %s\n", missing); return 0; }
    printf("The WEB tab is " T_HI "%s" T_TEXT ".\n", firefox_ ? "Firefox" : "sildenWEB"); if (firefox_) printf("It runs %s. Shared folder: %s\n", web_direct() ? "as a program of sildenOS" : "in a virtual machine (browser how direct changes that)", !strcmp(shares, "off") ? "none" : !strcmp(shares, "downloads") ? "/home/downloads" : "/home, downloads go to /home/downloads"); if (version[0]) printf("Firefox %s is installed, %s, and %s with the PC.\n", version, web_on() ? "running" : "closed", at_boot ? "starts" : "does not start"); else printf("Firefox is not installed%s\n", web_able(why, sizeof why) ? "." : ", and cannot run:"); if (!web_able(why, sizeof why)) printf("%s\n", why); return 0;
}

/* ---- Steam, in the Linux of vm.c, with a tab of its own beside Firefox. Its Linux comes with "steam install" (update.c), Steam itself from Valve at
 * the first start; that and the games are in /home/.steam/disk.img ---- */
#define GAMES "/home/.steam/disk.img"
static u64 games_size(void) { EFI_FILE *f = file_open(GAMES, 0); u64 s = 0; if (f) { if (EFI_ERR(f->SetPosition(f, ~(u64)0)) || EFI_ERR(f->GetPosition(f, &s))) s = 0; f->Close(f); } return s; }
int gpu_install(void);
static int yes(const char *q) { extern int sure_; char *a; if (sure_) return 1; a = read_line(q); return *a == 'y' || *a == 'Y'; }
/* Steam as Firefox and Discord run, without a virtual machine: this is what "steam" means. The one in the virtual machine ("steam old") has its own folder, and shares nothing with this one. It is not developed any further, and stays only until NVIDIA's files can be fetched and its games be moved without it */
/* quiet_: a program starts with the PC, so its window does not come to the front; its icon in the top bar shows it */
static int quiet_; static void show_tab(const char *n) { if (!quiet_) go_tab(n); }
static int steam_plain(const char *x) {
    char why[300] = ""; int w, ok; static const char there[] = "/home/.games/steam/.local/share/Steam/steamrt64/steam";
    if (*x && strcmp(x, "install") && strcmp(x, "remove")) { printf("usage: steam [install | close | remove | report]\n       steam install nvidia    NVIDIA's own files for the graphics card\n"); return 1; } if (steam_on && steam_direct && !*x) { go_tab("STEAM"); redraw(); return 0; }
    if (steam_on) { printf("Close it first: " T_HI "steam close" T_TEXT "\n"); return 1; } if (sys.installer || sys.readonly) { printf("Steam needs an installed sildenOS.\n"); return 1; }
    if (!strcmp(x, "remove")) { if (exists("/home/.games/steam") != 2) { printf("Steam is not installed.\n"); if (games_size()) printf("The games of the one in the virtual PC: " T_HI "steam old remove" T_TEXT "\n"); return 0; } if (!yes(T_HI "Remove Steam, its games and its sign-in from /home/.games? (y/n) ")) { printf("Nothing was changed.\n"); return 0; } printf("One moment ...\n"); redraw(); ok = remove_path("/home/.games/steam"); printf(ok ? "Steam is removed.\n" : T_BAD "That did not work." T_TEXT "\n"); fs_stat(); return !ok; }
    { int games_get(void); if ((exists("/system/linux/games.img") != 1 || !strcmp(x, "install")) && !games_get()) return 1; }
    if (*x) { printf(T_OK "Steam is ready to start." T_TEXT " Type " T_HI "steam" T_TEXT ". The first time it is fetched from Valve (about 500 MB), which takes a few minutes.\n"); return 0; }
    if (exists(there) != 1 && games_size()) printf(T_GW "This is the Steam that runs directly on sildenOS: it is fetched anew, and you sign in once more." T_TEXT " The one in the virtual PC and its games are still there: " T_HI "steam old" T_TEXT "\n");
    w = web_seat(0); ok = web_on() && !web_direct(); web_seat(w); if (ok) { printf("Firefox runs in the virtual machine. Close it first: " T_HI "browser close" T_TEXT "\n"); return 1; }
    w = web_seat(STEAM_); steam_on = steam_direct = 1; ok = web_able(why, sizeof why); if (ok) { waits = 0; windows_ = 0; doing[0] = address[0] = 0; bye = 0; again = 0; t_was = 0; steam_test = 0; add_tab("STEAM", sdraw, skey); show_tab("STEAM"); begin(exists(there) != 1); if (!(ok = web_on())) snprintf(why, sizeof why, "%s", note), drop_tab(sdraw), show_tab("TERMINAL"); }
    if (!ok) steam_on = steam_direct = 0, printf("Steam cannot run: %s\n", why); web_seat(w); redraw(); return !ok;
}
/* ---- Steam and Discord start with the PC: /system/startup.cfg. Not before somebody has signed in and the network is there, and one after the other. Firefox has its own way, behind the splash screen (linux_boot) ---- */
#define STARTUP "/system/startup.cfg"
static int with_pc = -1;      /* 1 Steam, 2 Discord */
static int installed_big(int k) { return exists(k == 1 ? "/home/.games/steam/.local/share/Steam/steamrt64/steam" : "/home/.discord/version") == 1; }
static void with_read(void) { char *t, v[10]; if (with_pc >= 0) return; with_pc = 0; if (!(t = read_file(STARTUP, 0))) return; if (cfg_get(t, "steam", v, 10) && !strcmp(v, "on")) with_pc |= 1; if (cfg_get(t, "discord", v, 10) && !strcmp(v, "on")) with_pc |= 2; free(t); }
/* k: 1 Steam, 2 Discord. -1: it is not installed */
int big_boot(int k) { with_read(); return !installed_big(k) ? -1 : (with_pc & k) != 0; }
static int boot_set(int k, int c, char **v) { char b[40]; const char *n = k == 1 ? "Steam" : "Discord"; with_read(); if (c > 2 && (!strcmp(v[2], "on") || !strcmp(v[2], "off"))) { with_pc = v[2][1] == 'n' ? with_pc | k : with_pc & ~k; snprintf(b, sizeof b, "steam=%s\ndiscord=%s\n", with_pc & 1 ? "on" : "off", with_pc & 2 ? "on" : "off"); if (!write_file(STARTUP, b, strlen(b))) { printf("This could not be saved.\n"); return 1; } } printf("%s %s.\n", n, with_pc & k ? "starts with the PC" : "does not start with the PC"); return 0; }
int c_steam(int c, char **v) {
    int steam_get(void), i; static const char *const tests[] = { "test", "proton", "game", "slow", "trace" }; const char *x = c > 1 ? v[1] : ""; char why[300]; u64 g; int old = !strcmp(x, "old"); if (old || !strcmp(x, "direct")) { c--; v++; x = c > 1 ? v[1] : ""; }      /* direct: as it was called in 2.14 */
    if (!strcmp(x, "close")) { if (!steam_on) { printf("Steam is not running.\n"); return 1; } { int w = web_seat(1); close_(); web_seat(w); } return 0; }
    if (!strcmp(x, "boot")) return boot_set(1, c, v);
    if (!strcmp(x, "show") && c > 2) { static const char *const at[][2] = { { "library", "nav/games" }, { "friends", "open/friends" }, { "store", "store" }, { "downloads", "nav/downloads" }, { "settings", "open/settings" } }; for (i = 0; i < 5; i++) if (!stricmp(v[2], at[i][0])) { char u[60]; snprintf(u, sizeof u, "steam://%s", at[i][1]); steam_play(u); return 0; } printf("usage: steam show library | friends | store | downloads | settings\n"); return 1; }
    if (!strcmp(x, "report")) { if (!steam_on) { printf("Steam is not running. %s\n", linux_ended()); return 0; } { int w = web_seat(1), r = report(); web_seat(w); return r; } }
    if (*x == 'i' && c > 2 && !strcmp(v[2], "nvidia")) old = 1; if (!old) return steam_plain(x);
    if (!strcmp(x, "remove")) { if (steam_on) { printf("Close it first: " T_HI "steam close" T_TEXT "\n"); return 1; } g = games_size(); if (!steam_there() && !g) { printf("Steam in the virtual PC is not installed.\n"); return 0; }
        if (steam_there()) { if (!yes(T_HI "Remove the Steam in the virtual PC? (y/n) ")) { printf("Nothing was changed.\n"); return 0; } remove_path("/system/linux/steam.img"); remove_path("/system/linux/steam.id"); remove_path("/home/.steam/linux.img"); remove_path("/home/.steam/linux.id"); printf("Steam is removed.\n"); }
        if (g) { snprintf(why, sizeof why, T_HI "Delete the games, saved games and sign-in in /home/.steam too (%d.%d GB)? They cannot be brought back. (y/n) ", (int)(g >> 30), (int)((g >> 20 & 1023) * 10 >> 10)); if (yes(why)) remove_path("/system/linux/nvidia.ok"), printf(remove_path(GAMES) ? "They are deleted.\n" : T_BAD "That did not work." T_TEXT "\n"); else printf("They stay, for the next " T_HI "steam old install" T_TEXT ".\n"); } fs_stat(); return 0; }
    for (i = 5; i && strcmp(x, tests[i - 1]); i--); if (*x && !i && strcmp(x, "install")) { printf("usage: steam old [install | remove | test | trace]    Steam in a virtual PC, which is not developed any further\n"); return 1; } if (steam_on) { go_tab("STEAM"); redraw(); return 0; }
    if (sys.installer || sys.readonly) { printf("Steam needs an installed sildenOS.\n"); return 1; } if (!vm_able(why, sizeof why)) { printf("Steam cannot run on this PC: %s.\n", why); return 1; }
    if (*x == 'i' && c > 2 && !strcmp(v[2], "nvidia")) return gpu_install();
    if (*x == 'i') { if (!steam_get()) return 1; if (steam_there()) printf(T_OK "Steam is ready to start." T_TEXT " Type " T_HI "steam old" T_TEXT ". The first time it is fetched from Valve (about 500 MB), which takes a few minutes.\n"); return 0; }
    if (!steam_there()) { printf("Steam in the virtual PC is not installed. " T_HI "steam old install" T_TEXT " fetches the Linux it runs in (about 310 MB). Steam itself comes from Valve at the first start.\n"); return 1; }
    if (web_on() && !web_direct()) { if (!yes(T_HI "Firefox runs in the virtual machine that Steam needs. Close it now? (y/n) ")) { printf("Nothing was changed.\n"); return 0; } seat_goodbye(); seat_halt(); }
    { int w = web_seat(1), ok; steam_on = 1; waits = 0; windows_ = 0; doing[0] = address[0] = 0; bye = 0; again = 0; steam_test = i; add_tab("STEAM", sdraw, skey); go_tab("STEAM"); begin(0); ok = web_on(); if (!ok) { steam_on = 0; drop_tab(sdraw); go_tab("TERMINAL"); printf("%s\n", note); } web_seat(w); if (!ok) return 1; } redraw(); return 0;
}

/* ---- Discord: their own program for Linux, run by lx.c as Firefox is (fox.c), with a tab of its own ---- */
static void discord_have(void) { char *t = read_file("/home/.discord/version", 0); snprintf(version, sizeof version, "%.*s", t ? (int)strcspn_(t, "\r\n") : 0, t ? t : ""); free(t); }
int term_waits(void);
static void boot_tick(void) {
    static int left = -1, was; static u64 next; u64 t = ticks_ms(); int k, net_online(void), login_past(void), user_have(int *); char *a[2] = { 0, 0 }; if (left < 0) { if (t < 12000) return; with_read(); left = sys.safemode || sys.installer || sys.readonly ? 0 : with_pc; next = t; } if (!left || t < next || locked || screen_hold || !term_waits()) return;      /* only while the prompt waits: nothing of somebody else is under way */
     if (user_have(&k) && !login_past()) return; if (!net_online() && t < 60000) return;
    k = left & 1 ? 1 : 2; left &= ~k; next = t + 8000; if (!installed_big(k) || web_on_(k) || (k == 1 && exists("/system/linux/games.img") != 1)) return; was = sys.tab; klog("%s: starts with the PC\n", k == 1 ? "steam" : "discord"); quiet_ = 1; a[0] = k == 1 ? "steam" : "discord"; { char *o; size_t n; Rect r = sys.view; capture(0, 0); sys.view = rect(1, 2, sys.cols - 2, sys.rows - 3); if (k == 1) c_steam(1, a); else c_discord(1, a); sys.view = r; capture(&o, &n); free(o); } quiet_ = 0; (void)was; redraw();
}
int c_discord(int c, char **v) {
    const char *x = c > 1 ? v[1] : ""; char why[300]; int w, r = 0;
    if (*x && strcmp(x, "install") && strcmp(x, "close") && strcmp(x, "remove") && strcmp(x, "report") && strcmp(x, "boot")) { printf("usage: discord [install | close | remove | report | boot on, off]\n"); return 1; } if (!strcmp(x, "boot")) return boot_set(2, c, v);
    if (sys.installer || sys.readonly) { printf("Discord needs an installed sildenOS.\n"); return 1; } if (exists("/system/linux/system.img") != 1) { printf("Discord needs /system/linux/system.img, which is not on this disk. Start from the sildenOS USB stick and type upgrade: that adds it and keeps your files.\n"); return 1; }
    w = web_seat(DISCORD_); if (!web_on()) discord_have();
    if (!strcmp(x, "close")) { if (!web_on()) printf("Discord is not running.\n"), r = 1; else close_(); }
    else if (!strcmp(x, "report")) r = report();
    else if (!strcmp(x, "remove")) {
        if (web_on()) printf("Close it first: " T_HI "discord close" T_TEXT "\n"), r = 1; else if (exists("/home/.discord") != 2) printf("Discord is not installed.\n");
        else if (!yes(T_HI "Remove Discord and its sign-in from this PC? (y/n) ")) printf("Nothing was changed.\n"); else { printf("One moment ...\n"); redraw(); r = !remove_path("/home/.discord"); printf(r ? T_BAD "That did not work." T_TEXT "\n" : "Discord is removed.\n"); version[0] = 0; if (discord_on) discord_on = 0, drop_tab(ddraw); fs_stat(); } }
    else {
        if (!discord_on) { discord_on = 1; note[0] = 0; seen_it = 0; bye = 0; again = 0; t_was = t_there = 0; add_tab("DISCORD", ddraw, dkey); } show_tab("DISCORD");
        if (bye) again = 1, set_status(C_TEXT, "Discord is just being closed, and opens again then"); else if (!web_on() && web_able(why, sizeof why) && (version[0] || *x == 'i')) begin(!version[0]); redraw(); }
    web_seat(w); return r;
}
