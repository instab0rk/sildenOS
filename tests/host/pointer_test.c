/* The pointer (src/kernel/pointer.c) with pretend firmware devices: units, doubles and nonsense must not throw it into
 * a corner. gcc -w -fno-builtin -Isrc/kernel -Isrc/lib/include -o /tmp/pt tests/host/pointer_test.c && /tmp/pt */
#include "kernel.h"
#undef printf
int page_zoom_show(double k, int x, int y) { return 0; } void page_zoom_done(void) {} int touchpad_save(const char *p) { return 0; }
int printf(const char *, ...);
int linux_held(Rect *r) { return 0; } int linux_over(int x, int y) { return 0; } int canvas_over(int x, int y) { return 0; } int way_x, way_y; int glass_draw; void side_glass(void) {} int touch_turned(void) { return 0; } int linux_wheel(int d) { return 0; } int side_on, screen_hold, locked; void vm_inputs(unsigned *q) {} int side_cross(int *x, int *y) { return 0; } void redraw(void) {} int scroll_way(int d, int *x, int *y) { return 0; } int linux_pointer(int x, int y, int m, int b, int w, int s, int t) { return 0; } void gesture_play(void) {}
Sys sys; EFI_BS *BS; EFI_ST *ST; static u64 us = 5000000; static int flushes, pad_on;
u64 ticks_ms(void) { return us / 1000; } void klog(const char *f, ...) {} void flush(void) { flushes++; } void con_write(const char *s, size_t n) {}
char *read_file(const char *p, size_t *n) { return 0; } int write_file(const char *p, const void *d, size_t n) { return 1; } char *cfg_get(const char *t, const char *k, char *o, int n) { return 0; }
void gesture_typed(u64 t) {} void gesture_reset(void) {} void touch_stop(void) {} int gesture_active(void) { return 0; } int touch_active(void) { return 0; } void gesture_size(int w, int h) {} void gesture_tick(u64 t) {} void touch_tick(u64 t) {} int tfr, tfn, tfx; const char *touchscreen_status(void) { return 0; }
void gesture_typed(u64 t); int kc; int kbd_ctrl(void) { return kc; } void touchpad_mode(int m) {}
static int there; int touchscreen_there(void) { return there; } void touchpad_start(void) {} void touchpad_log(void) {} void touchpad_set(int on) {} int touchpad_polled(void) { return pad_on; } const char *touchpad_status(void) { return ""; } int touchpad_reports(void) { return 0; } const char *kbd_mouse_status(void) { return ""; }
void touchpad_input(int dx, int dy, int w, int b); static int tdx, tdy, tb; void touchpad_poll(void) { if (pad_on && (tdx || tdy || tb)) touchpad_input(tdx, tdy, 0, tb); }
void *proto(EFI_HANDLE h, EFI_GUID g);
int is_usb(void *h) { return 0; } int linux_focus(void) { return 0; } void linux_pinch(int r, int x, int y) {} int page_busy(void) { return 0; } int canvas_at(int x, int y) { return 0; } int page_scroll(int d) { return 1; }
int screen_held, shown_at, shows, dones; void gesture_halt(void) {} int scroll_in(int x, int y) { return 0; } int scroll_feed(int d) { return 0; } int scroll_settle(void) { return 0; } int scroll_row(int x, int y, int p) { return y; } void scroll_still(void) {}
int zoom_show(int s) { shown_at = s; shows++; return 1; } void zoom_done(void) { dones++; }
int font_steps(int s, int *e, int *lo, int *hi) { *lo = 128; *hi = 640; *e = (s + 32) / 64 * 64; return *e / 64 - 4; }       /* pretend sizes, a quarter apart */
void aux_tick(void) {} void syn_poll(int g) {} int syn_on(void) { return 0; }
int fol_, folx; int tiles_follow(int x0, int y0, int x, int y) { fol_++; folx = x0; return 0; } int tile_on, tray_on; Rect tile_clip; int tiles_grabbed(void) { return 0; } int kbd_logo(void) { return 0; }
#include "../../src/kernel/pointer.c"
void gesture_frame(u64 t, const Touch *c, int n, int p) {}
void touch_frame(u64 t, const Touch *c, int n) { tfr++; tfn = n; if (n) tfx = c->x; }
static SPState fs; static int fnew; static SPMode fm; static APState as; static int anew_; static APMode am;
static EFI_STATUS spget(SP *s, SPState *o) { if (!fnew) return 0x8000000000000006ull; fnew = 0; *o = fs; return 0; }
static EFI_STATUS apget(AP *s, APState *o) { if (!anew_) return 0x8000000000000006ull; anew_ = 0; *o = as; return 0; }
static SP fsp; static AP fap; static int have_ap;
void *proto(EFI_HANDLE h, EFI_GUID g) { return g.a == 0x31878c87 ? (void *)&fsp : 0; }
static u64 rtpl(u64 t) { return 4; } static void rst(u64 t) {} static EFI_STATUS ev(u32 a, u64 b, void *c, void *d, EFI_EVENT *e) { *e = 0; return 0; } static EFI_STATUS lhb(int a, EFI_GUID *g, void *k, u64 *n, EFI_HANDLE **h) { return 0x800000000000000eull; }
static int fails; static void ok(int c, const char *w) { printf(c ? "  ok    %s (at %d, %d)\n" : "  FAIL  %s (at %d, %d)\n", w, px / 256, py / 256); fails += !c; }
static void centre(void) { px = 960 * 256; py = 540 * 256; tdx = tdy = tb = 0; src_t[0] = src_t[1] = src_t[2] = 0; us += 1000000; }
static void fw(int n, int dx, int dy) { Key k; while (n--) { us += 10000; fs.dx = dx; fs.dy = dy; fnew = 1; pointer_poll(&k); } }
static Rect rect_(int x, int y, int w, int h) { Rect r; r.x = x; r.y = y; r.w = w; r.h = h; return r; }
int main(void) {
    static EFI_BS bs; static EFI_ST st; Key k; int i, x;
    bs.RaiseTPL = (void *)rtpl; bs.RestoreTPL = (void *)rst; bs.CreateEvent = (void *)ev; bs.LocateHandleBuffer = (void *)lhb; BS = &bs; ST = &st;
    sys.cols = 192; sys.rows = 54; sys.fw = 10; sys.fh = 20; fsp.GetState = spget; fsp.Mode = &fm; fap.GetState = apget; fap.Mode = &am; am.maxx = am.maxy = 4095;
    pointer_poll(&k); centre();
    fm.rx = fm.ry = 65536; fw(20, 65536 / 10, 0); x = px / 256; ok(x > 965 && x < 990 && py / 256 == 540, "firmware with 65536 units per mm, moved 2 mm: a small step");
    centre(); fm.rx = fm.ry = 8; fw(20, 1, 0); ok(px / 256 >= 974 && px / 256 <= 976, "firmware mouse with 8 units per mm: 20 units are 15 pixels");
    centre(); fm.rx = fm.ry = 0; fw(10, 2, -2); ok(px / 256 == 975 && py / 256 == 525, "firmware that does not say its units: taken as they are");
    centre(); fw(3, 2000000000, -2000000000); ok(px / 256 == 960 && py / 256 == 540, "nonsense values: ignored");
    fol_ = 0; centre(); fw(10, 2, 2); ok(!fol_, "the keys do not follow the pointer unless that is wanted"); follow = 1; centre(); fol_ = 0; fw(10, 2, 2); ok(fol_ && folx >= 0, "and when it is, they do"); fol_ = 0; locked = 1; fw(10, 2, 2); locked = 0; ok(!fol_, "not while the PC is locked"); tray_on = 1; fw(10, 2, 2); tray_on = 0; ok(!fol_, "nor while a menu is open"); follow = 0;
    ap[0] = &fap; nap = 1; pad_on = 1; centre();
    for (i = 0; i < 40; i++) { us += 10000; tdx = 1; tdy = 0; as.x = 0; as.y = i * 100 + 1; anew_ = 1; fs.dx = 5; fs.dy = 5; fnew = 1; pointer_poll(&k); }
    ok(px / 256 == 990 && py / 256 == 540, "the firmware reports the same touchpad as positions too: only the touchpad counts");
    tdx = 0; us += 2000000; as.x = 1; as.y = 1; anew_ = 1; pointer_poll(&k); ok(px / 256 == 990, "also when the firmware's copy comes alone later");
    centre(); i = 0; tb = 1; us += 10000; pointer_poll(&k); i += k.key == K_CLICK || k.key == K_DCLICK; for (x = 0; x < 10; x++) { us += 10000; fs.dx = fs.dy = 0; fnew = 1; pointer_poll(&k); i += k.key == K_CLICK || k.key == K_DCLICK; }
    ok(i == 0, "a press is no click yet"); tb = 0; us += 10000; touchpad_input(0, 0, 0, 0); pointer_poll(&k); ok(k.key == K_CLICK, "letting go is one click, also with a second device reporting \"not pressed\"");
    centre(); i = x = 0; tdx = 6; tb = 1; { int n, first = 0, sx = 0; for (n = 0; n < 20; n++) { us += 10000; pointer_poll(&k); if (k.key == K_DRAG) { if (!i++) sx = sys.sx; } x += k.key == K_CLICK; } tdx = tb = 0; us += 10000; touchpad_input(0, 0, 0, 0); while (pointer_poll(&k)) { x += k.key == K_CLICK; first = k.key; } ok(i > 5 && !x && first == K_DROP && sx == 96, "moving with the button down: a drag from where it began, no click"); }
    pointer_typed(); ok(!visible, "a key hides the arrow"); us += 1000000; touchpad_input(0, 0, 0, 1); pointer_poll(&k); touchpad_input(0, 0, 0, 0); pointer_poll(&k); ok(!visible && k.key == K_CLICK, "a click without moving does not show it"); touchpad_input(3, 0, 0, 0); pointer_poll(&k); ok(visible, "moving does");
    tq[0].what = 0; sys.xres = 1920; sys.yres = 1080; visible = 1; hs[0].r = rect_(10, 1, 14, 1); hs[0].key = K_F2; nhs = 1; scr_contact(); ok(!visible, "touching the screen hides the arrow"); i = px;
    scr_tap(28700 * 12 / 192, 17900 * 5 / 2 / 54); pointer_poll(&k); ok(k.key == K_F2 && px == i && sys.touch && !visible, "a tap just below a tab name presses it; no arrow, and it did not move"); scr_tap(28700 / 2, 17900 / 2); pointer_poll(&k); ok(k.key == K_CLICK && sys.mx == 96 && sys.my == 27, "a tap in the middle: a click there");
    scr_scroll(-17900 / 10, 14000, 9000); pointer_poll(&k); ok(k.key == K_WHEELDOWN && sys.lines == 5, "the page moves as far as the finger: a tenth of the glass is 5 of 54 lines"); nhs = 0; sys.touch = 0;
    ap[0] = &fap; nap = 1; pad_on = 0; same_pad = 0; tp_seen = 0; us += 1000000; ap_hover = 0; as.x = 2000; as.y = 1000; as.buttons = 1; anew_ = 1; tfr = 0; pointer_poll(&k); ok(tfr == 1 && tfn == 1 && !visible, "the firmware's touch screen: a finger"); as.x += 100; anew_ = 1; pointer_poll(&k); as.buttons = 0; anew_ = 1; pointer_poll(&k); ok(tfr == 3 && tfn == 0, "moved and lifted");
    there = 1; for (i = 0; i < 9; i++) { as.x = 500 + i * 9; anew_ = 1; pointer_poll(&k); } ok(!ap_hover, "a touch screen that tells of places before it is touched stays a touch screen"); there = 0;
    for (i = 0; i < 4; i++) { as.x = 700 + i * 20; anew_ = 1; pointer_poll(&k); } ok(visible && ap_hover, "a device that moves without touching is a tablet: it moves the arrow"); pad_on = 1; src_b[2] = 0;
    centre(); sys.lines = 0; pad_scroll(-1000, 0); i = 0; { int lines = 0, last = 0; while (pointer_poll(&k) && i < 50) { i++; lines += sys.lines; last = k.key; } ok(last == K_WHEELDOWN && lines == 4 && i == 1 && px / 256 == 960, "fingers 10 mm up: natural scrolling shows 4 lines further down, as one event"); }
    natural = 0; pad_scroll(-1000, 0); pointer_poll(&k); ok(k.key == K_WHEELUP, "classic: the other way round"); natural = 1;
    ascroll = 0; { int i, mid = 0; x = 0; pad_pinch(1000); for (i = 0; i < 100; i++) { us += 5000; pad_pinch(1000 + i * 21 / 4); pointer_poll(&k); if (shown_at % 64) mid++; x += k.key == K_ZOOMIN; }
      ok(!x && mid > 40 && shown_at > 360, "a pinch: the picture follows"); pad_pinch(0); for (i = 0; i < 200; i++) { us += 5000; if (pointer_poll(&k)) x += k.key == K_ZOOMIN, screen_held = 1; } ok(x == 2 && shown_at == 384 && dones == 1, "let go: to the nearest size, then K_ZOOMIN twice"); }
    mouse_input(0, 0, -1, 0); pointer_poll(&k); ok(k.key == K_WHEELDOWN && sys.lines == 3, "a mouse wheel is not turned round, 3 lines a notch"); kc = 1; mouse_input(0, 0, 1, 0); pointer_poll(&k); ok(k.key == K_ZOOMIN, "Ctrl and the wheel: zoom");
    kc = 0; pad_on = 0; same_pad = 0; tp_seen = 0; scr_own_ = 0; ap_hover = 0; centre(); while (pointer_poll(&k)) us += 10000; us += 1000000; fs.l = 1; fw(1, 0, 0); ok(cur_b == 1, "the firmware's touchpad: pressed"); same_pad = 4; for (i = x = 0; i < 40; i++) { us += 10000; touchpad_input(9, 0, 0, 0); pointer_poll(&k); x += k.key == K_DRAG; }
    ok(!cur_b && !held && x < 2, "this system takes it over during the press: the button does not stay down, nothing is highlighted"); same_pad = 0; tp_seen = 0; us += 1000000; fs.l = 1; fw(1, 0, 0); pointer_rescan(1); ok(!cur_b, "also when the firmware's mice are looked for again"); fs.l = 0;
    printf(fails ? "SOME FAILED\n" : "ALL PASSED\n"); return fails != 0;
}
