/* The mouse pointer.
 *
 * Movement comes from three places: the laptop's touchpad over I2C (touchpad.c), a PS/2 mouse or touchpad (kbd.c,
 * when sildenOS drives the keyboard controller itself), and whatever pointing devices the firmware has drivers for
 * (USB mice, some touch screens). They all call mouse_input().
 *
 * The pointer is an arrow drawn by flush() on top of the screen (the picture is in screen.c). Programs get clicks and the
 * wheel from getkey() as keys (K_CLICK, K_RCLICK, K_WHEELUP, K_WHEELDOWN), with the cell in os()->mx and os()->my.
 * hotspot() turns a click on an area into an ordinary key, which is how the tab labels work.
 * Typing hides the pointer; moving brings it back.
 */
#include "kernel.h"
void touchpad_start(void); void touchpad_poll(void); int touchpad_polled(void); const char *touchpad_status(void); int touchpad_reports(void);
const char *touchscreen_status(void); void touchpad_mode(int multi); void touchpad_set(int on); void touchpad_log(void);
const char *kbd_mouse_status(void); void aux_tick(void); void syn_poll(int gestures); int syn_on(void);

#define G_SPTR {0x31878c87,0x0b75,0x11d5,{0x9a,0x4f,0x00,0x90,0x27,0x3f,0xc1,0x4d}}
#define G_APTR {0x8d59d32b,0xc655,0x4ae9,{0x9b,0x15,0xf2,0x59,0x04,0x99,0x2a,0x43}}
typedef struct { i32 dx, dy, dz; u8 l, r; } SPState;
typedef struct { u64 rx, ry, rz; u8 l, r; } SPMode;
typedef struct SP { EFI_STATUS (*Reset)(struct SP *, u8); EFI_STATUS (*GetState)(struct SP *, SPState *); EFI_EVENT Wait; SPMode *Mode; } SP;
typedef struct { u64 minx, miny, minz, maxx, maxy, maxz; u32 attr; } APMode;
typedef struct { u64 x, y, z; u32 buttons; } APState;
typedef struct AP { EFI_STATUS (*Reset)(struct AP *, u8); EFI_STATUS (*GetState)(struct AP *, APState *); EFI_EVENT Wait; APMode *Mode; } AP;

static SP *sp[8]; static int nsp; static AP *ap[4]; static int nap, ap_b;
static EFI_EVENT moved;
static volatile int adx, ady, awh, cur_b, bh, bt, nin; static volatile u8 bq[32];
static int px, py, have_pos, visible, last_b, wheel_left, started, enabled = 1, speed = 10, tp_started;
static u64 reports, last_click; static int lcx = -1, lcy; static int ap_hover;       /* ap_hover: this device also moves without touching: a tablet or an emulator's mouse */

static struct { Rect r; int key; } hs[200]; static int nhs; static Rect hs2[4][200]; static int hk2[4][200], nh2[4];

/* ---------------------------------------------------------------- input from the drivers */
static int src_b[3]; static u64 src_t[3]; static u32 src_n[3]; static int same_pad, fw_on = 1; static u64 tp_seen;
static struct { u32 t; short dx, dy; char src, b; } tr[32]; static int trn;                   /* the last movements, for "mouse log" */
static const char *src_name[3] = { "PS/2", "touchpad", "firmware" };
/* One report. dx16, dy16: 1/16 counts of a device with about 8 counts per mm. Slow movement is exact (0.75 pixel per
 * count at 1920 wide, speed 10); fast movement goes up to 2.4 times as far, by speed rather than by size of the report. */
static u64 moved_at;
/* The middle button held while the pointer moves: that scrolls, as people know it from the TrackPoint. Pressed and let go without moving it is a click, which is why the press waits
 * until it is clear which of the two it is. 1: a click has to be sent now. midscroll: 1/256 pixels, positive shows what is further down */
static volatile int midscroll; static int mid_down, mid_far;
static void button_news(int all) { if (all != cur_b) { int n = (bh + 1) & 31; if (n != bt) { bq[bh] = all; bh = n; } cur_b = all; } }
static int middle(int *dx, int *dy, int *b) {
    int click = 0; if (*b & 4) { if (!mid_down) mid_down = 1, mid_far = 0; if (mid_far < 1024) mid_far += abs(*dx) + abs(*dy); if (mid_far >= 1024) midscroll += *dy; *dx = *dy = 0; *b &= ~4; } else if (mid_down) mid_down = 0, click = mid_far < 1024; return click;
}
static void move(int src, int dx16, int dy16, int wheel, int b) {
    moved_at = ticks_ms();
    u64 t = BS->RaiseTPL(16), now = ticks_ms(); int w = sys.cols * sys.fw, dt = (int)(now - src_t[src]), ax = dx16 < 0 ? -dx16 : dx16, ay = dy16 < 0 ? -dy16 : dy16, v, m, all, cap;
    if (w <= 0) w = 1280;
    if (ax > 16 * 2000) ax = 0, dx16 = 0; if (ay > 16 * 2000) ay = 0, dy16 = 0;                 /* no finger does that */
    /* how fast, in counts per second: over 8 ms at least, as some mice say something every eighth of a millisecond */
    { static int sum[3], fast[3]; static u64 from[3]; u64 f = from[src]; if (!src_t[src] || dt > 100) sum[src] = 0, f = now - 100; sum[src] += ax > ay ? ax : ay; dt = (int)(now - f); if (dt >= 8) fast[src] = sum[src] * 1000 / 16 / dt, sum[src] = 0, f = now; from[src] = f; v = fast[src]; }
    m = v <= 600 ? 256 : v >= 3500 ? 614 : 256 + (v - 600) * 358 / 2900;
    dx16 = (int)((i64)dx16 * speed * w / 1600 * m / 256); dy16 = (int)((i64)dy16 * speed * w / 1600 * m / 256);     /* now 1/256 pixel */
    cap = w * 256 / 8; if (dx16 > cap) dx16 = cap; if (dx16 < -cap) dx16 = -cap; if (dy16 > cap) dy16 = cap; if (dy16 < -cap) dy16 = -cap;
    if (src == 0 && middle(&dx16, &dy16, &b)) button_news(src_b[0] | src_b[1] | src_b[2] | 4);
    adx += dx16; ady += dy16; awh += wheel; nin++; src_n[src]++; src_t[src] = now;
    if (dx16 || dy16 || b != src_b[src]) { tr[trn & 31].t = (u32)now; tr[trn & 31].dx = dx16 / 256; tr[trn & 31].dy = dy16 / 256; tr[trn & 31].src = src; tr[trn & 31].b = b; trn++; }
    src_b[src] = b; all = src_b[0] | src_b[1] | src_b[2];                                       /* one device's "nothing pressed" must not end another's click */
    button_news(all); BS->RestoreTPL(t);
    if (moved) ((EFI_STATUS (*)(EFI_EVENT))BS->SignalEvent)(moved);
}
/* dx, dy in counts (y grows downwards), wheel in notches (up is positive), buttons: 1 left, 2 right, 4 middle.
 * Safe to call from a timer callback. */
void mouse_input(int dx, int dy, int wheel, int b) { move(0, dx * 16, dy * 16, wheel, b); }
static int natural;
void touchpad_input(int dx, int dy, int wheel, int b) { tp_seen = ticks_ms(); move(1, dx * 16, dy * 16, natural ? -wheel : wheel, b); }   /* a touchpad that pretends to be a mouse */
/* The firmware may have a driver for the same touchpad; then every touch arrives twice, the second time perhaps as a
 * position, which throws the pointer about. After a few reports at the same moment the firmware's copy is ignored. */
static void mouse_at(int x, int y, int b);
void pointer_link(int x, int y, int b, int wheel) { int w = sys.cols * sys.fw, h = sys.rows * sys.fh; if (x >= w) x = w - 1; if (y >= h) y = h - 1; mouse_at((x * 65536 + w - 1) / w, (y * 65536 + h - 1) / h, b); if (wheel) move(2, 0, 0, wheel, b); if (moved) ((EFI_STATUS (*)(EFI_EVENT))BS->SignalEvent)(moved); }      /* testlink.c: in pixels */
static int twin(void) {
    if (same_pad >= 4) return 1;
    if (!tp_seen || ticks_ms() - tp_seen > 60) return 0;
    if (++same_pad == 4) klog("pointer: the firmware reports the touchpad too: its copy is ignored from now on\n");
    return 1;
}
/* for touch screens and tablets: a position from 0 to 65535 on both axes */
static void mouse_at(int x, int y, int b) {
    u64 t = BS->RaiseTPL(16); int w = sys.cols * sys.fw, h = sys.rows * sys.fh;
    px = (int)((u64)x * w / 65536) * 256; py = (int)((u64)y * h / 65536) * 256; have_pos = 2;
    src_b[2] = b; src_n[2]++; nin++; b |= src_b[0] | src_b[1];
    if (b != cur_b) { int n = (bh + 1) & 31; if (n != bt) { bq[bh] = b; bh = n; } cur_b = b; }
    BS->RestoreTPL(t);
}

/* ---------------------------------------------------------------- firmware devices */
/* usb_only: this driver has the touchpad, but the firmware still drives it as well: only its USB mice are asked */
int is_usb(EFI_HANDLE h);
static void find_firmware(int usb_only) {
    EFI_GUID g = G_SPTR, ga = G_APTR; EFI_HANDLE *h; u64 n, i; SP *s;
    nsp = nap = 0;
    if (!usb_only && (s = proto(ST->ConInH, g))) sp[nsp++] = s;                          /* the firmware joins all its mice here */
    else if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) {
        for (i = 0; i < n && nsp < 8; i++) if ((!usb_only || is_usb(h[i])) && (s = proto(h[i], g))) sp[nsp++] = s;
        BS->FreePool(h);
    }
    if (!EFI_ERR(BS->LocateHandleBuffer(2, &ga, 0, &n, &h))) {
        for (i = 0; i < n && nap < 4; i++) { if (usb_only && !is_usb(h[i])) continue; { AP *a = proto(h[i], ga); if (a && a->Mode && a->Mode->maxx > a->Mode->minx && a->Mode->maxy > a->Mode->miny) ap[nap++] = a; } }
        BS->FreePool(h);
    }
    klog("pointer: %d firmware mouse device(s), %d touch device(s)\n", nsp, nap);
}
/* firmware counts to ours: a device says how many counts it gives per mm (0: unknown); some give tens of thousands */
static int to16(i32 d, u64 per_mm) { i64 v = (i64)d * 16; if (per_mm) v = v * 8 / (i64)per_mm; return v > 1 << 20 ? 1 << 20 : v < -(1 << 20) ? -(1 << 20) : (int)v; }
static int scr_own_; static void ap_touch(int x, int y, int b);
/* The firmware's mouse is no longer listened to (this system's own driver took the device over, perhaps in the middle of a press): its button counts as let go.
 * Otherwise it would be held for ever, and every movement would highlight text */
static void fw_let_go(void) { u64 t; if (!src_b[2]) return; t = BS->RaiseTPL(16); src_b[2] = 0; button_news(src_b[0] | src_b[1]); BS->RestoreTPL(t); }
static void poll_firmware(void) {
    int i;
    if (!fw_on || same_pad >= 4) fw_let_go(); if (!fw_on) return;
    for (i = 0; i < nsp; i++) {
        SPState s; memset(&s, 0, sizeof s);
        if (EFI_ERR(sp[i]->GetState(sp[i], &s))) continue;
        if (twin()) { if (!s.l && !s.r) fw_let_go(); continue; }
        { SPMode *m = sp[i]->Mode; move(2, to16(s.dx, m ? m->rx : 0), to16(s.dy, m ? m->ry : 0), s.dz > 0 ? 1 : s.dz < 0 ? -1 : 0, (s.l ? 1 : 0) | (s.r ? 2 : 0)); }
    }
    for (i = 0; i < nap; i++) {
        static APState last[4]; APState s; APMode *m = ap[i]->Mode; memset(&s, 0, sizeof s);
        if (EFI_ERR(ap[i]->GetState(ap[i], &s))) continue;
        if (!memcmp(&s, &last[i], sizeof s)) continue;                /* some firmware answers again and again with the same state */
        last[i] = s;
        if (scr_own_ || twin()) { if (scr_own_ || !(s.buttons & 3)) fw_let_go(); continue; }                            /* touchpad.c reads the screen itself */
        if (s.x < m->minx) s.x = m->minx; if (s.x > m->maxx) s.x = m->maxx; if (s.y < m->miny) s.y = m->miny; if (s.y > m->maxy) s.y = m->maxy;
        { int X = (int)((s.x - m->minx) * 65535 / (m->maxx - m->minx)), Y = (int)((s.y - m->miny) * 65535 / (m->maxy - m->miny)), b = s.buttons & 1 ? 1 : s.buttons & 2 ? 2 : 0; static int lx, ly, lb; int touchscreen_there(void);
          /* What moves along without touching is a mouse, but not when the PC has a touch screen: some tell where the next touch is before they say that it is one, and a finger that counted as a mouse would highlight text instead of moving it */
          if (touchscreen_there()) ap_hover = 0; else if (!b && !lb && (X != lx || Y != ly)) ap_hover = 1;
          if (ap_hover || (b & 2)) mouse_at(X, Y, b); else ap_touch(X, Y, b);        /* a finger, one at a time: the firmware does not tell about more */
          lx = X; ly = Y; lb = b; }
    }
}

void pointer_rescan(int usb_only) { find_firmware(usb_only); fw_let_go(); }

/* ---------------------------------------------------------------- gestures (gesture.c) */
#include "gesture.h"
static u64 framed; static int wheel_go;                                            /* when the last picture was; what is left of a turn of the wheel */
static int natural = 1; static int scroll_speed = 10, gestures = 1; static volatile int ascroll, azoom;   /* ascroll: 1/256 pixel, positive shows what is further down */
int gestures_wanted(void) { return gestures; }
void pad_move(int dx, int dy) { tp_seen = ticks_ms(); move(1, dx * 128 / 100, dy * 128 / 100, 0, src_b[1]); }                /* 8 counts per mm */
void pad_buttons(int b) { tp_seen = ticks_ms(); move(1, 0, 0, 0, b); }
void pad_scroll(int dy, int per_s) {                            /* 1/100 mm; fast fingers scroll further */
    int w = sys.cols * sys.fw, v = (per_s < 0 ? -per_s : per_s) / 100, m = v <= 40 ? 256 : v >= 250 ? 640 : 256 + (v - 40) * 384 / 210; i64 p;
    p = (i64)dy * 256 * 8 / 100 * (w > 0 ? w : 1920) / 1920 * scroll_speed / 10 * m / 256;                                     /* 8 pixels per mm at 1920 wide */
    tp_seen = moved_at = ticks_ms(); ascroll += natural ? -(int)p : (int)p;
}
/* a pinch: 1000 when it begins, more when the fingers go apart; 0: they let go. The picture on the screen follows (zoom_step) */
static int zratio, zstate, zsteps, zpage, zax, zay; static double zcur;                                       /* zstate: 1 fingers on it, 2 let go, 3 the tab is laying its text out anew */
/* over a web page (zpage) only the page grows, around the place where the pointer or the fingers are: x, y in pixels */
int linux_focus(void), linux_over(int x, int y), canvas_over(int x, int y); void linux_pinch(int ratio, int x, int y); static int zfox; static volatile int swipe;      /* zfox: the zoom is Firefox's */
void pad_swipe(int way) { moved_at = ticks_ms(); swipe = way; }
static void pinch(int r, int x, int y) { moved_at = ticks_ms(); if (r) { if (!zstate) zfox = linux_focus() && sys.fw && sys.fh && linux_over(x / sys.fw, y / sys.fh), zcur = 256, zax = x, zay = y, zpage = !zfox && sys.fw && sys.fh && canvas_at(x / sys.fw, y / sys.fh); if (zstate < 2) zstate = 1, zratio = r; } else if (zstate == 1) zstate = 2; }
void pad_pinch(int r) { tp_seen = ticks_ms(); pinch(r, px / 256, py / 256); }

/* the touch screen: things happen where the finger is; the pointer stays away */
int ev_x, ev_y, ev_sx, ev_sy;
extern int glass_draw;                                            /* gesture.c: a drag begins at once, and every step of it counts */
static struct { char what; int x, y, px, py; } tq[32]; static int tqh, tqt, scr_w = 28700, scr_h = 17900, tcx, tcy; static volatile int tscroll; static u64 scr_seen, tap_at; static int tapx, tapy;
static int lpx, lpy;
static void cell_px(int x, int y, int *cx, int *cy) {               /* 1/100 mm on the glass -> character cell */
    int w = sys.fw ? sys.fw : 8, h = sys.fh ? sys.fh : 16, X = (int)((i64)x * sys.xres / scr_w) - (sys.xres - sys.cols * w) / 2, Y = (int)((i64)y * sys.yres / scr_h) - (sys.yres - sys.rows * h) / 2;
    lpx = X < 0 ? 0 : X; lpy = Y < 0 ? 0 : Y; *cx = X < 0 ? 0 : X / w >= sys.cols ? sys.cols - 1 : X / w; *cy = Y < 0 ? 0 : Y / h >= sys.rows ? sys.rows - 1 : Y / h; if (Y > 0) *cy = scroll_row(*cx, *cy, Y);
}
static void tput(char what, int x, int y) { int n = (tqh + 1) & 31; if (what == 'd' && (!glass_draw || ((tqh - tqt) & 31) > 24) && tqh != tqt && tq[(tqh - 1) & 31].what == 'd') { cell_px(x, y, &tq[(tqh - 1) & 31].x, &tq[(tqh - 1) & 31].y); tq[(tqh - 1) & 31].px = lpx; tq[(tqh - 1) & 31].py = lpy; return; } if (n == tqt) return; tq[tqh].what = what; cell_px(x, y, &tq[tqh].x, &tq[tqh].y); tq[tqh].px = lpx; tq[tqh].py = lpy; tqh = n; }
void scr_contact(void) { gesture_reset(); side_glass(); if (visible) { visible = 0; sys.mouse = 0; flush(); } }
void scr_tap(int x, int y) { tput('t', x, y); } void scr_hold(int x, int y) { tput('h', x, y); } void scr_drag(int x, int y) { tput('d', x, y); } void scr_drop(void) { tput('u', 0, 0); }
void scr_scroll(int dy, int x, int y) { cell_px(x, y, &tcx, &tcy); tscroll -= (int)((i64)dy * sys.yres * 256 / scr_h); moved_at = ticks_ms(); }      /* 1/256 pixel: the text stays under the finger */
void scr_pinch(int r, int x, int y) { int a, b; if (r) cell_px(x, y, &a, &b); pinch(r, lpx, lpy); }
/* the laptop's screen is turned (monitor turn): so is the glass on it */
static const Touch *turn(const Touch *c, int n, int w, int h) { static Touch o[16]; int i; int touch_turned(void); if (!touch_turned()) return c; for (i = 0; i < n && i < 16; i++) o[i] = c[i], o[i].x = w - c[i].x, o[i].y = h - c[i].y; return o; }
int touch_off;                                                      /* devices.c: the glass is switched off */
static void ap_touch(int x, int y, int b) {
    Touch c; if (touch_off) return; c.palm = 0; int w = 28700, h = sys.xres ? 28700 * sys.yres / sys.xres : 17900; c.id = 1; c.x = (int)((i64)x * w / 65536); c.y = (int)((i64)y * h / 65536);
    scr_w = w; scr_h = h; nin++; src_n[2]++; moved_at = ticks_ms(); touch_frame(ticks_ms(), turn(&c, 1, w, h), b ? 1 : 0);
}
void screen_touch(u64 t, const Touch *c, int n, int w, int h) { if (touch_off) n = 0; scr_seen = moved_at = t; scr_own_ = 1; nin++; scr_w = w; scr_h = h; if (n > 16) n = 16; touch_frame(t, turn(c, n, w, h), n); }

/* ---------------------------------------------------------------- settings */
static int follow;                                                      /* mouse follow on: the window that the pointer comes into gets the keys, without a click */
int tiles_follow(int x0, int y0, int x, int y); int kbd_logo(void); extern int locked;
static void load_cfg(void) {
    char *t = sys.safemode ? 0 : read_file("/system/mouse.cfg", 0), v[16];
    if (!t) return;
    if (cfg_get(t, "speed", v, 16)) { speed = atoi(v); if (speed < 1) speed = 1; if (speed > 40) speed = 40; }
    if (cfg_get(t, "pointer", v, 16)) enabled = strcmp(v, "off") != 0;
    if (cfg_get(t, "firmware", v, 16)) fw_on = strcmp(v, "off") != 0;
    if (cfg_get(t, "scroll", v, 16)) natural = strcmp(v, "classic") != 0;
    if (cfg_get(t, "scrollspeed", v, 16)) { scroll_speed = atoi(v); if (scroll_speed < 1) scroll_speed = 1; if (scroll_speed > 40) scroll_speed = 40; }
    if (cfg_get(t, "follow", v, 16)) follow = !strcmp(v, "on");
    if (cfg_get(t, "gestures", v, 16)) gestures = strcmp(v, "off") != 0;
    free(t);
}
static int save_cfg(void) { char b[160]; int n = snprintf(b, sizeof b, "pointer=%s\nspeed=%d\nfirmware=%s\nscroll=%s\nscrollspeed=%d\ngestures=%s\nfollow=%s\n", enabled ? "on" : "off", speed, fw_on ? "on" : "off", natural ? "natural" : "classic", scroll_speed, gestures ? "on" : "off", follow ? "on" : "off"); return write_file("/system/mouse.cfg", b, n); }

/* ---------------------------------------------------------------- for the screen and getkey */
static void start(void) {
    started = 1;
    load_cfg();
    BS->CreateEvent(0, 0, 0, 0, &moved);
    if (!sys.safemode && !sys.installer) find_firmware(0);
}
EFI_EVENT pointer_event(void) { return moved; }
/* firmware pointers are asked rather than waited for: an event that is always "ready" would keep the CPU busy */
int pointer_events(EFI_EVENT *ev, int max) { return 0; }
int pointer_busy(void);
int pointer_wait_ms(void) { int b = pointer_busy(); return touchpad_polled() || syn_on() ? (b ? 3 : 8) : b ? 8 : nsp + nap ? 20 : 100; }  /* the touchpad is read by asking it, so often */
int pointer_cell(int *x, int *y) {
    if (!enabled || !sys.fw || !sys.fh) return 0;
    *x = px / 256 / sys.fw; *y = py / 256 / sys.fh;
    if (*x >= sys.cols) *x = sys.cols - 1; if (*y >= sys.rows) *y = sys.rows - 1; *y = scroll_row(*x, *y, py / 256);
    return 1;
}
/* for flush(): where the arrow's tip is, in pixels */
int pointer_pixel(int *x, int *y) { if (!visible || !enabled) return 0; *x = px / 256; *y = py / 256; return 1; }
void pointer_typed(void) { gesture_typed(ticks_ms()); touch_stop(); ascroll = tscroll = wheel_go = 0; scroll_still(); if (zstate == 1) zstate = 2; if (visible) { visible = 0; sys.mouse = 0; flush(); } }     /* any key hides the arrow until it is moved again */
static int nclick; static char lastclick[90];                                        /* for "mouse": where the last click went */
void hotspot_clear(void) { nhs = 0; }
void hotspot_swap(int o) { int i, n = nhs > nh2[o] ? nhs : nh2[o]; for (i = 0; i < n; i++) { Rect r = hs[i].r; int k = hs[i].key; hs[i].r = hs2[o][i]; hs[i].key = hk2[o][i]; hs2[o][i] = r; hk2[o][i] = k; } i = nhs; nhs = nh2[o]; nh2[o] = i; }      /* those of another screen (screen.c) */
void pointer_center(void) { px = sys.cols * sys.fw * 128; py = sys.rows * sys.fh * 128; have_pos = visible = 1; }
void hotspot(Rect r, int key) {
    if (tile_on) { Rect c = tile_clip; int x = r.x + r.w, y = r.y + r.h; if (r.x < c.x) r.x = c.x; if (r.y < c.y) r.y = c.y; if (x > c.x + c.w) x = c.x + c.w; if (y > c.y + c.h) y = c.y + c.h; r.w = x - r.x; r.h = y - r.y; if (r.w < 1 || r.h < 1) return; }
    if (nhs < 200) { hs[nhs].r = r; hs[nhs].key = key; nhs++; } }
/* a menu lies on top: only the top bar can still be pressed; all: not even that */
void hotspot_only_bar(int all) { int i, n = 0; for (i = 0; i < nhs && !all; i++) if (!hs[i].r.y && hs[i].key >= K_POWER) hs[n++] = hs[i]; nhs = n; }
static int hit(int x, int y) { int i; for (i = nhs - 1; i >= 0; i--) if (x >= hs[i].r.x && y >= hs[i].r.y && x < hs[i].r.x + hs[i].r.w && y < hs[i].r.y + hs[i].r.h) return hs[i].key; return 0; }
/* mouse play <file>: finger movements from a file, as if they came from the touchpad (p) or the touch screen (s). A line is
 * "milliseconds p|s x,y x,y ..." with a position in 1/100 mm for every finger; none: all lifted. For tests. */
static char *play, *play_at; static u64 play_t0;
int pointer_busy(void) { return play || page_busy() || (moved_at && ticks_ms() - moved_at < 1000) || gesture_active() || touch_active(); }
static void play_step(void) {
    while (play) {
        char *q = play_at, *e; u64 ms = strtoul(q, &e, 10); Touch c[5]; int n = 0, w; memset(c, 0, sizeof c);
        if (e == q) { free(play); play = 0; return; }
        if (ticks_ms() - play_t0 < ms) return;
        while (*e == ' ') e++; w = *e ? *e++ : 0;
        while (*e && *e != '\n') { int x; if (*e == ' ') { e++; continue; } x = (int)strtoul(e, &q, 10); if (*q != ',' || n == 5) break; c[n].id = n; c[n].x = x; c[n].y = (int)strtoul(q + 1, &e, 10); if (*e == ':') c[n].id = (int)strtoul(e + 1, &e, 10); n++; }
        while (*e && *e != '\n') e++; play_at = *e ? e + 1 : e;
        if (w == 's') screen_touch(ticks_ms(), c, n, 28700, 28700 * sys.yres / sys.xres); else if (w == 'p') { moved_at = ticks_ms(); gesture_size(11000, 7000); gesture_frame(ticks_ms(), c, n, 0); gesture_tick(ticks_ms()); }
    }
}
/* a finger is less exact than an arrow: something to press in the row above or below counts too */
int hotspot_at(int x, int y) { return hit(x, y); }
static int hit_near(int x, int y) { int n = hit(x, y), i, d; if (n) return n; if (y == 1 && (n = hit(x, 0)) >= K_POWER) return n; for (d = 1; d <= 2; d++) for (i = -1; i <= 1; i++) { if ((n = hit(x + i * d, y - 1)) && n < K_POWER) return n; if ((n = hit(x + i * d, y + 1))) return n; } return 0; }
int click_new, tile_what; int kbd_logo(void); extern int tray_on;     /* click_new: a click that may be on another window. tile_what: what came with K_TILE (tiles.c) */
static int zoom_left, held, drag, hx, hy, hcx, hcy; static u64 drag_at; int kbd_ctrl(void);
static int clicked(Key *k, int touch) {                             /* a click or tap at sys.mx, sys.my */
    u64 t = ticks_ms(); int n, near = touch ? 2 : 0, dbl = t - last_click < 450 && abs(sys.mx - lcx) <= near && abs(sys.my - lcy) <= near / 2;
    click_new = 1; last_click = dbl ? 0 : t; lcx = sys.mx; lcy = sys.my; sys.touch = touch;
    k->key = dbl ? K_DCLICK : K_CLICK; nclick++; snprintf(lastclick, sizeof lastclick, "at %d s in %s, column %d row %d%s", (int)(t / 1000), sys.tabs[sys.tab].name, sys.mx, sys.my, touch ? ", a finger" : "");
    if ((n = touch ? hit_near(sys.mx, sys.my) : hit(sys.mx, sys.my)) > 0) k->key = n; else if (n < 0) { k->key = 0; k->ch = -n; }
    return 1;
}
/* called by getkey() each time round: moves the pointer, and gives a click, a drag or a wheel turn as a key.
 * A click counts when the button is let go: until then it may still become a drag, which highlights text. */
/* Two fingers, a finger on the screen, the wheel. In a part that scrolls smoothly (screen.c) the text moves by pixels at
 * once, and the tab hears of whole lines; elsewhere it goes by lines. */
static int scroll_ended;
static int scrolled(Key *k, volatile int *acc, int x, int y, int touch) {
    int n, d; u64 t = ticks_ms();
    if (canvas_over(x, y)) {                                        /* a web page goes by pixels anyway */
        if (t - framed < 7 || !(d = *acc)) return 0; framed = moved_at = t; *acc = 0; sys.touch = touch;
        if (linux_wheel(d)) return 0;
        if (!page_scroll(d)) { gesture_halt(); touch_stop(); wheel_go = 0; } flush(); return 0;
    }
    scroll_ended = 0;
    if (scroll_in(x, y)) {
        if (t - framed < 7) return 0; if (!(d = *acc)) return 0;
        n = scroll_feed(d); if (n == -1000000) return 0; framed = t; *acc = 0; moved_at = t;
        if (n == 1000000) { gesture_halt(); touch_stop(); wheel_go = 0; scroll_ended = 1; n = 0; }
        if (!n) { flush(); return 0; }
    } else { if (!sys.fh || !(n = *acc / (sys.fh * 256))) return 0; *acc -= n * sys.fh * 256; }
    sys.touch = touch; sys.mx = x; sys.my = y; k->key = n > 0 ? K_WHEELDOWN : K_WHEELUP; sys.lines = n > 0 ? n : -n; if (sys.lines > sys.rows) sys.lines = sys.rows; return 1;
}
/* a tab wants to go to a line of its own accord (arrow keys, PgDn): on the way for a moment, like a turn of the wheel */
static volatile int keyed; static int key_go;
int scroll_way(int line, int *x, int *y); int pointer_glide(int line) { int x, y, d; if (!enabled || !started || !have_pos || (d = scroll_way(line, &x, &y)) == -2000000000) return 0; key_go = d; keyed = wheel_go = 0; return 1; }
static u64 zframed;
static void zoom_step(void) {
    int exact, lo, hi, n; double want; u64 t = ticks_ms(); if (!zstate || zfox) return; moved_at = t;        /* Firefox zooms by itself: pointer_poll() tells it, also that the fingers let go */
    if (zpage) {
        if (zstate == 1) { if (t - zframed < 10) return; zframed = t; zcur += (zratio * 256 / 1000.0 - zcur) * .55; if (page_zoom_show(zcur / 256, zax, zay)) return; }
        page_zoom_done(); zstate = zpage = 0; return;
    }
    if (zstate == 3) { if (!zoom_left && (!zsteps || screen_held || t - zframed > 600)) { zstate = 0; zoom_done(); } return; }                 /* everything is drawn for the new size by now */
    if (t - zframed < 10) return; zframed = t; font_steps(256, &exact, &lo, &hi); want = zratio * 256 / 1000.0;
    if (want < lo) want = lo - (lo - want) * .2; if (want > hi) want = hi + (want - hi) * .2; if (want < 100) want = 100; if (want > 1200) want = 1200;      /* past the last size it gives a little */
    if (zstate == 1) zcur += (want - zcur) * .55;
    else { n = font_steps((int)want, &exact, &lo, &hi); zcur += (exact - zcur) * .4; if (zcur > exact - 1.5 && zcur < exact + 1.5) { zcur = exact; zsteps = n; zoom_left = n; zstate = 3; } }
    if (!zoom_show((int)(zcur + .5))) { if (zstate == 1) zstate = 2; }
}
int linux_held(Rect *r); extern int way_x, way_y;
int linux_pointer(int x, int y, int moved, int buttons, int wheel, int smooth, int touch); int linux_wheel(int d);
int pointer_poll(Key *k) {
    int late, dx, dy, dw, dz, b = -1, w = sys.cols * sys.fw * 256, h = sys.rows * sys.fh * 256, ox = px / 256, oy = py / 256, was, n, jumped, kept = 0; Rect kr;
    if (!started) start();
    { extern int screen_hold; static u64 first; if (!first || (!tp_started && screen_hold)) first = ticks_ms(); late = ticks_ms() - first > 2500; }      /* not during the start: the firmware and the other parts of the system get time to settle first. While the login waits it may */
    if (!tp_started && !sys.safemode && !sys.installer && late) { tp_started = 1; touchpad_start(); }
    touchpad_poll(); aux_tick(); syn_poll(gestures); touch_tick(ticks_ms());
    poll_firmware(); if (play) play_step();
    { u64 t = BS->RaiseTPL(16);
      dx = adx; dy = ady; dw = awh; dz = azoom; n = nin; ascroll += midscroll; adx = ady = awh = azoom = nin = midscroll = 0;
      if (bt != bh) { b = bq[bt]; bt = (bt + 1) & 31; }
      BS->RestoreTPL(t); }
    reports += n;
    memset(k, 0, sizeof *k); sys.lines = 3;
    if (!enabled || w <= 0 || h <= 0) return 0;
    if (!have_pos) { px = w / 2; py = h / 2; have_pos = 1; }
    was = visible; jumped = have_pos == 2;                        /* put somewhere, not moved there: a touch screen of the firmware, the test link */
    way_x = dx; way_y = dy; if ((dx || dy) && have_pos == 1 && (kept = linux_held(&kr)) == 1) dx = dy = 0;      /* a game holds the pointer: only the way of the hand counts */
    if (dx || dy || have_pos == 2) {
        int x0 = px / 256, y0 = py / 256; px += dx; py += dy; if (side_on && !kept && (tiles_grabbed() == 1 ? b != 0 : !cur_b && b < 0) && have_pos == 1 && side_cross(&px, &py)) { w = sys.cols * sys.fw * 256; h = sys.rows * sys.fh * 256; ascroll = wheel_left = wheel_go = 0; visible = 1; x0 = y0 = -1; redraw(); }
        if (px < 0) px = 0; if (py < 0) py = 0; if (px >= w) px = w - 1; if (py >= h) py = h - 1;
        if (kept) { if (px < kr.x * 256) px = kr.x * 256; if (py < kr.y * 256) py = kr.y * 256; if (px >= (kr.x + kr.w) * 256) px = (kr.x + kr.w) * 256 - 1; if (py >= (kr.y + kr.h) * 256) py = (kr.y + kr.h) * 256 - 1; if (px >= w) px = w - 1; if (py >= h) py = h - 1; }
        /* not while a button is down, Start is held (Start+arrows, moving windows) or a menu is open. A finger and what puts the pointer somewhere do not count */
        if (follow && !kept && !jumped && (dx || dy) && !cur_b && b <= 0 && !kbd_logo() && !tray_on && !tiles_grabbed() && !locked && !screen_hold) { int cw = sys.fw ? sys.fw : 1, ch = sys.fh ? sys.fh : 1; if (tiles_follow(x0 < 0 ? -1 : x0 / cw, y0 < 0 ? -1 : y0 / ch, px / 256 / cw, py / 256 / ch)) redraw(); }
        visible = 1; if (have_pos == 2) have_pos = 1;                /* only moving it shows the arrow */
    }
    if (swipe) { k->key = swipe > 0 ? K_RIGHT : K_LEFT; k->logo = k->ctrl = k->shift = 1; swipe = 0; return 1; }      /* as if somebody had pressed that */
    if (zstate && zfox) { static u64 sent; if (zstate != 1) linux_pinch(zratio, zax, zay), linux_pinch(0, 0, 0), zstate = zfox = 0; else if (ticks_ms() - sent >= 12) sent = ticks_ms(), linux_pinch(zratio, zax, zay); }
    {   /* Start and a button: windows are moved, or made larger and smaller */
        static int grab; int down = b >= 0 ? b & ~last_b & 3 : 0;
        if (grab || (down && kbd_logo() && !tray_on)) {
            if (visible != was || px / 256 != ox || py / 256 != oy) flush(); sys.mouse = visible; if (b >= 0) last_b = b; pointer_cell(&sys.mx, &sys.my); sys.touch = 0; ev_x = px / 256; ev_y = py / 256;
            if (!grab) grab = down & 1 ? 1 : 2, tile_what = grab; else if (b >= 0 && !(b & grab)) grab = 0, tile_what = 4; else if (dx || dy) tile_what = 3; else return 0; held = drag = 0; k->key = K_TILE; return 1;
        }
    }
    if (linux_pointer(px / 256, py / 256, way_x || way_y || jumped, b, dw, ascroll, tqt != tqh || tscroll)) { ascroll = 0; wheel_left = wheel_go = 0; if (b >= 0) last_b = b; held = 0; if (visible != was || (visible && (px / 256 != ox || py / 256 != oy))) flush(); sys.mouse = visible; return 0; }
    if (visible != was || (visible && (px / 256 != ox || py / 256 != oy))) flush();
    sys.mouse = visible;

    /* the touch screen */
    if (tqt != tqh) {
        char what = tq[tqt].what; int x = tq[tqt].x, y = tq[tqt].y; static int hpx, hpy; if (what != 'u') ev_x = tq[tqt].px, ev_y = tq[tqt].py; if (what == 'h') hpx = ev_x, hpy = ev_y; ev_sx = hpx; ev_sy = hpy; tqt = (tqt + 1) & 31; sys.touch = 1;
        if (what == 'u') { k->key = K_DROP; return 1; }
        sys.mx = x; sys.my = y;
        if (what == 't') return clicked(k, 1);
        if (what == 'h') { click_new = 1; hcx = x; hcy = y; k->key = K_HOLD; return 1; }
        sys.sx = hcx; sys.sy = hcy; k->key = K_DRAG; return 1;
    }
    if (tscroll && scrolled(k, &tscroll, tcx, tcy, 1)) return 1;

    /* buttons */
    if (dx || dy || b >= 0 || dw || ascroll) { pointer_cell(&sys.mx, &sys.my); sys.touch = 0; }
    if (b >= 0) {
        int down = b & ~last_b, up = last_b & ~b; last_b = b;
        if (down & 1) { held = 1; drag = 0; hx = px; hy = py; hcx = sys.mx; hcy = sys.my; }
        if (down & 2) { click_new = 1; k->key = K_RCLICK; return 1; }
        if (down & 4) { ev_x = px / 256; ev_y = py / 256; return clicked(k, 0); }
        if ((up & 1) && held) { held = 0; if (drag) { drag = 0; k->key = K_DROP; return 1; } sys.mx = hcx; sys.my = hcy; ev_x = hx / 256; ev_y = hy / 256; return clicked(k, 0); }
    }
    if (held) {
        moved_at = ticks_ms();
        if (!drag && (glass_draw ? abs(px - hx) > 256 || abs(py - hy) > 256 : (abs(px - hx) > sys.fw * 192 || abs(py - hy) > sys.fh * 128) && (sys.mx != hcx || sys.my != hcy))) drag = 1, dx = 1, click_new = 1;
        if (drag && (dx || dy || (ticks_ms() - drag_at > 50 && (sys.my <= sys.view.y || sys.my >= sys.view.y + sys.view.h - 1)))) {       /* at the edge it goes on, so the text scrolls */
            drag_at = ticks_ms(); sys.sx = hcx; sys.sy = hcy; ev_x = px / 256; ev_y = py / 256; ev_sx = hx / 256; ev_sy = hy / 256; k->key = K_DRAG; return 1;
        }
    }

    /* zooming and scrolling */
    if (dw && kbd_ctrl()) dz += dw, dw = 0;                       /* Ctrl and the wheel: zoom */
    zoom_left += dz; wheel_left += dw; zoom_step();
    if (zoom_left) { screen_held = 0; zframed = ticks_ms(); k->key = zoom_left > 0 ? K_ZOOMIN : K_ZOOMOUT; zoom_left += zoom_left > 0 ? -1 : 1; return 1; }
    /* fingers scroll by single lines; what came in since the last time is one event, so it never falls behind */
    { int x = sys.mx, y = sys.my; if (visible || ascroll || wheel_left) pointer_cell(&x, &y);
      if (wheel_left && (scroll_in(x, y) || canvas_over(x, y))) { wheel_go -= wheel_left * 3 * sys.fh * 256; wheel_left = 0; }                     /* a notch is three lines, on the way for a moment */
      if (wheel_go && ticks_ms() - framed >= 7) { int d = wheel_go / 4; if (d < 256 && d > -256) d = wheel_go; wheel_go -= d; ascroll += d; }
      if (ascroll || tscroll || wheel_go) key_go = keyed = 0;
      if (ascroll && scrolled(k, &ascroll, x, y, 0)) return 1;
      if (key_go || keyed) {
          if (scroll_way(0, &x, &y) == -2000000000) key_go = keyed = 0;
          else { if (key_go && ticks_ms() - framed >= 7) { int d = key_go / 4; if (d < 256 && d > -256) d = key_go; key_go -= d; keyed += d; } if (keyed && scrolled(k, &keyed, x, y, 0)) return 1; if (scroll_ended) key_go = keyed = 0; }
      } }
    if (!gesture_active() && !touch_active() && !ascroll && !tscroll && !wheel_go && !key_go && !keyed && ticks_ms() - framed >= 12 && scroll_settle()) { framed = ticks_ms(); flush(); }
    if (wheel_left) { k->key = wheel_left > 0 ? K_WHEELUP : K_WHEELDOWN; wheel_left += wheel_left > 0 ? -1 : 1; return 1; }
    return 0;
}
int pointer_pending(void) { return tqt != tqh || wheel_left != 0 || zoom_left != 0 || (sys.fh && ascroll / (sys.fh * 256) != 0) || bt != bh; }

/* ---------------------------------------------------------------- the mouse command */
int mouse_get(int what) { int r[7]; if (!started) start(); r[6] = follow; r[0] = enabled; r[1] = speed; r[2] = natural; r[3] = scroll_speed; r[4] = gestures; r[5] = fw_on; return r[what]; }      /* for SETTINGS */
int c_mouse(int c, char **v) {
    if (!started) start();
    if (c > 1) {
        if (!strcmp(v[1], "speed") && c > 2) { speed = atoi(v[2]); if (speed < 1) speed = 1; if (speed > 40) speed = 40; }
        else if (!strcmp(v[1], "on") || !strcmp(v[1], "off")) { enabled = v[1][1] == 'n'; if (!enabled) { visible = 0; sys.mouse = 0; flush(); } }
        else if (!strcmp(v[1], "touchpad") && c > 2 && (!strcmp(v[2], "on") || !strcmp(v[2], "off"))) { if (sys.safemode && v[2][1] == 'n') { printf("Not in %s: the touchpad starts on a normal start.\n", sys.installer ? "the installer" : "safe mode"); return 1; } tp_started = 1; touchpad_set(v[2][1] == 'n'); printf("touchpad: %s\n", touchpad_status()); return 0; }
        else if (!strcmp(v[1], "firmware") && c > 2 && (!strcmp(v[2], "on") || !strcmp(v[2], "off"))) fw_on = v[2][1] == 'n';
        else if (!strcmp(v[1], "scroll") && c > 2 && (!strcmp(v[2], "natural") || !strcmp(v[2], "classic") || atoi(v[2]) > 0)) { if (atoi(v[2]) > 0) scroll_speed = atoi(v[2]) > 40 ? 40 : atoi(v[2]); else natural = v[2][0] == 'n'; }
        else if (!strcmp(v[1], "follow") && c > 2 && (!strcmp(v[2], "on") || !strcmp(v[2], "off"))) follow = v[2][1] == 'n';
        else if (!strcmp(v[1], "gestures") && c > 2 && (!strcmp(v[2], "on") || !strcmp(v[2], "off"))) { gestures = v[2][1] == 'n'; save_cfg(); if (tp_started) touchpad_mode(gestures); }
        else if (!strcmp(v[1], "play") && c > 2) { char *t = read_file(v[2], 0); if (!t) { printf("cannot read %s\n", v[2]); return 1; } { void gesture_play(void); gesture_play(); } free(play); play = play_at = t; play_t0 = ticks_ms(); return 0; }
        else if (!strcmp(v[1], "save")) { const char *f = c > 2 ? v[2] : "/home/fingers.txt"; int n = touchpad_save(f); if (n > 0) printf("%s: the last %d reports from the touchpad and the touch screen. Again: mouse play %s\n", f, n, f); else printf(n ? "cannot write %s\n" : "no fingers yet\n", f); return n <= 0; }
        else if (!strcmp(v[1], "log")) {
            int i; touchpad_log(); if (c < 3) { printf(T_SUB "mouse log all: also the last movements" T_TEXT "\n"); return 0; }
            printf(T_SUB "last movements, in pixels (time, source, right, down, buttons):" T_TEXT "\n");
            for (i = trn > 32 ? trn - 32 : 0; i < trn; i++) printf("%8u %-8s %5d %5d  %d\n", tr[i & 31].t, src_name[(int)tr[i & 31].src], tr[i & 31].dx, tr[i & 31].dy, tr[i & 31].b);
            return 0;
        }
        else { printf("usage: mouse [on | off | speed 1-40 | touchpad on|off | firmware on|off | gestures on|off | follow on|off | log | log all | save]\n       mouse scroll natural | classic | 1-40\n"); return 1; }
        if (!save_cfg()) printf(T_GW "Not saved (read-only disc): this lasts until you restart." T_TEXT "\n");
    }
    printf(T_SUB "%-10s" T_TEXT "%s, speed %d (mouse speed 1-40), at column %d row %d (cells %dx%d pixels)\n", "pointer", enabled ? "on" : "off", speed, px / 256 / (sys.fw ? sys.fw : 1), py / 256 / (sys.fh ? sys.fh : 1), sys.fw, sys.fh);
    printf(T_SUB "%-10s" T_TEXT "%s (mouse follow on | off)\n", "the keys", follow ? "go to the window that the pointer comes into" : "go to another window with a click");
    printf(T_SUB "%-10s" T_TEXT "%s\n", "touchpad", tp_started ? touchpad_status() : sys.installer ? "off in the installer (it starts on the installed system)" : "starts 3 seconds after boot");
    printf(T_SUB "%-10s" T_TEXT "%s\n", "screen", touchscreen_status() ? touchscreen_status() : scr_own_ ? "touch" : nap && src_n[2] && !ap_hover ? "touch, one finger at a time (through the firmware)" : nap ? "no touch screen of its own driver; the firmware has one" : "no touch screen found");
    printf(T_SUB "%-10s" T_TEXT "%s\n", "PS/2", kbd_mouse_status());
    printf(T_SUB "%-10s" T_TEXT "%d mouse, %d touch (USB mice and other devices the firmware drives)\n", "firmware", nsp, nap);
    if (same_pad >= 4) printf(T_SUB "%-10s" T_TEXT "reports the touchpad a second time: ignored\n", "");
    else if (!fw_on) printf(T_SUB "%-10s" T_TEXT "switched off (mouse firmware on)\n", "");
    printf(T_SUB "%-10s" T_TEXT "%d reports so far, %d from the touchpad\n", "movement", (int)reports, touchpad_reports());
    printf(T_SUB "%-10s" T_TEXT "%s, speed %d (mouse scroll natural | classic | 1-40)\n", "scrolling", natural ? "natural: the text follows the fingers" : "classic: the fingers move the window", scroll_speed);
    { u32 q[4]; void vm_inputs(u32 *); vm_inputs(q); printf(T_SUB "%-10s" T_TEXT "%d in sildenOS%s%s; to Firefox %u messages, %u taken\n", "clicks", nclick, nclick ? ", the last " : "", lastclick, q[2], q[3]); }
    printf(T_SUB "Two fingers scroll, pinching changes the text size (also Ctrl with +, - and 0). Tap to click, with two fingers for COPY and PASTE.\n"
           "mouse log shows what the touchpad driver found." T_TEXT "\n");
    return 0;
}
