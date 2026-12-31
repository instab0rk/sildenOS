/* src/kernel/bluetooth.c (with btcrypt.c, and the reading of descriptions and reports in usbhid.c) against a chip and devices that say anything at all: nothing may be read or written where it should not, and nothing
 * may hang. The answers are half right, so that they get far. tests/host/bluetooth_fuzz.sh builds and runs it */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define KERNEL_H
#define FIBER_H
typedef unsigned char u8; typedef unsigned short u16; typedef short i16; typedef unsigned u32; typedef unsigned long long u64; typedef long long i64; typedef u64 EFI_STATUS; typedef void *EFI_HANDLE, *EFI_EVENT; typedef struct { u32 a; u16 b, c; u8 d[8]; } EFI_GUID;
#define EFI_ERR(s) ((s) != 0)
#define T_HI ""
#define T_BAD ""
#define T_OK ""
#define T_TEXT ""
#define T_SUB ""
#define T_GW ""
enum { K_ESC = 1, K_VOLUP, K_VOLDOWN }; typedef struct { int ch, key, ctrl; } Key; typedef struct Fib Fib; struct { int readonly, safemode, installer; } sys; static u64 now = 5000; static u32 rnd_ = 1; static int deep, keys_in, moves_in, paired_, budget, calm;
static u32 R(void) { rnd_ = rnd_ * 1103515245 + 12345; return rnd_ >> 8 & 0xffffff; } static u64 ticks_ms(void) { return now; } void klog(const char *f, ...) { char b[600]; va_list a; va_start(a, f); vsnprintf(b, 600, f, a); va_end(a); if (strstr(b, "is paired")) paired_++; }
static u64 raise_(u64 t) { return 0; } static void restore_(u64 t) { } static EFI_STATUS none_() { return 1; }
static struct { u64 (*RaiseTPL)(u64); void (*RestoreTPL)(u64); EFI_STATUS (*CreateEvent)(), (*SetTimer)(), (*CloseEvent)(), (*ConnectController)(), (*DisconnectController)(), (*LocateHandleBuffer)(), (*InstallProtocolInterface)(), (*UninstallProtocolInterface)(), (*FreePool)(), (*HandleProtocol)(), (*OpenProtocol)(), (*CloseProtocol)(), (*Stall)(); } bs_ = { raise_, restore_, none_, none_, none_, none_, none_, none_, none_, none_, none_, none_, none_, none_, none_ }, *BS = &bs_;
int fib_on(void) { return 0; } void fib_sleep(u64 u) { } Fib *fib_go(void (*f)(void *), void *a) { return 0; } void fib_dead(Fib *f, void (*g)(void *)) { } int fib_run(void) { return 0; } static void check_break(void) { } static void redraw(void) { } static Key getkey(int t) { Key k = { 0 }; k.ch = R() % 3 ? 'y' : '1' + R() % 3; return k; }
static void *read_file(const char *n, int *l) { return 0; } static int write_note(const char *n, const char *t) { return 1; } void random_bytes(void *p, int n) { while (n--) *(u8 *)p++ = (u8)R(); }
typedef int Rect; enum { C_OK, C_BAD, C_GW }; static int tray_on; static void notify(int c, const char *cmd, const char *t, const char *f, ...) { }
#include "btview_part.h"
int bt_state(void); const char *win_name(void) { return ""; } int thread_id(void) { return 0; } int win_open(const char *a, const char *b) { return 1; } void usb_ports(void) { } void bt_window(void) { } void bt_window_tick(void) { }
int kbd_caps; int kbd_ready(void) { return 1; } void kbd_feed(int b) { keys_in++; } void mouse_input(int x, int y, int w, int b) { moves_in++; } static void drowse(int us);
int btusb_open(char *s, int n, int *b) { *b = 0; s[0] = 0; return 1; } int btusb_listen(int o) { return 1; } int btusb_ready(void (*f)(int)) { return 1; } int btusb_lost(void) { return 0; } int btusb_deaf(void) { return R() % 2; } void btusb_poll(void) { } void fib_doing(const char *w) { } int fib_held(const char **w) { *w = ""; return 0; } void fib_yield(void) { } void btusb_name(char *o, int n) { snprintf(o, n, "paper"); } void btusb_close(void) { } char btusb_why[8];
int btusb_command(const u8 *p, int n); int btusb_data(const u8 *p, int n);
void audio_air(int on) { } int audio_take(i64 *at, i16 *o, int n) { return 0; } int audio_aired(void) { return R() % 2; } void sbc_reset(void) { } int sbc_frame(const i16 *p, int hz, int bp, u8 *o) { return 0; } int sbc_length(int bp) { return 100; } static int far_, loud_, buttons_; void audio_far(int on) { far_ = on; } void audio_far_now(int v) { if (v < 0 || v > 100) abort(); loud_++; } int audio_far_want(void) { return R() % 101; } void audio_button(int b) { buttons_++; } int audio_key(Key k) { return 1; }
#include "../../src/kernel/btcrypt.c"
#define proto proto_usb
#define ctl ctl_usb
#define usage usage_usb
#include "usbhid_part.h"
#define numbered numbered_bt
#include "../../src/kernel/bluetooth.c"
/* ---- the other side ---- */
static u8 last[8]; static int nlast, last_op; static u8 lastd[260];
static void give(int acl, const u8 *p, int n) { u8 *q = malloc(n ? n : 1); memcpy(q, p, n); bt_heard(acl, q, n); free(q); }
static void ev(int code, const u8 *d, int n) { u8 b[260]; if (n > 255) n = 255; b[0] = code; b[1] = n; memcpy(b + 2, d, n); give(0, b, n + 2); }
int btusb_command(const u8 *p, int n) {                               /* mostly answered as it should be */
    u8 b[260]; int op = r16(p), i; if (R() % 40 == 0) return -(int)(R() % 2); for (i = 0; i < 260; i++) b[i] = R(); last_op = op; memcpy(lastd, p, n); b[0] = 1; w16(b + 1, op); b[3] = R() % 40 ? 0 : 5;
    if (R() % 60 == 0) return 1; if (op == 0x1005) { w16(b + 4, R() % 5 ? 310 : R() % 1100); w16(b + 7, 200); } if (op == 0x2002) { w16(b + 4, R() % 5 ? 27 : R() % 600); b[6] = 200; }
    if (op == 0x0405 || op == 0x200D || op == 0x0411 || op == 0x0413 || op == 0x2019 || op == 0x0406 || op == 0x0401) { b[0] = 0; b[1] = 1; w16(b + 2, op); ev(0x0F, b, 4);
        if (op == 0x200D) { b[0] = 1; b[1] = 0; w16(b + 2, 0x41); b[4] = 0; b[5] = p[8]; memcpy(b + 6, p + 9, 6); ev(0x3E, b, 19); } if (op == 0x0405) { b[0] = 0; w16(b + 1, 0x21); memcpy(b + 3, p + 3, 6); b[9] = 1; b[10] = 0; ev(3, b, 11); }
        if (op == 0x0411) { u8 q[24]; memcpy(q, target.addr, 6); ev(R() % 2 ? 0x31 : 0x16, q, 6); if (R() % 2) ev(0x3B, b, 10); memset(q + 6, 7, 18); ev(0x18, q, 23); b[0] = 0; w16(b + 1, 0x21); ev(6, b, 3); }
        if (op == 0x0413 || op == 0x2019) { b[0] = R() % 20 == 0; memcpy(b + 1, p + 3, 2); b[3] = 1; ev(8, b, 4); } if (op == 0x0406) { b[0] = 0; memcpy(b + 1, p + 3, 2); b[3] = 0x16; ev(5, b, 4); } return 1; }
    ev(0x0E, b, R() % 50 ? 4 + 8 : R() % 256); return 1;
}
static void frm(int h, int cid, const u8 *d, int n) { u8 b[1200]; int at = 0, m = R() % 4 ? 1000 : 27; if (n > 1000) n = 1000; w16(b + 4, R() % 60 ? n : R() % 70000); w16(b + 6, cid); memcpy(b + 8, d, n); n += 4; while (at < n) { u8 q[1200]; int k = n - at > m ? m : n - at; w16(q, h | (at ? 0x1000 : 0x2000)); w16(q + 2, k); memcpy(q + 4, b + 4 + at, k); give(1, q, k + 4); at += k; } }
static const u8 kb[] = { 5,1,9,6,0xA1,1,0x85,1,5,7,0x19,0xE0,0x29,0xE7,0x15,0,0x25,1,0x75,1,0x95,8,0x81,2,0x95,6,0x75,8,0x26,0xFF,0,0x19,0,0x2A,0xFF,0,0x81,0,0xC0, 5,1,9,2,0xA1,1,0x85,3,9,1,0xA1,0,5,9,0x19,1,0x29,3,0x95,8,0x75,1,0x81,2,5,1,9,0x30,9,0x31,0x15,0x81,0x25,0x7F,0x75,8,0x95,2,0x81,6,0xC0,0xC0 };
static int map(u8 *o) { int n, i; if (R() % 8 == 0) { n = R() % 600; for (i = 0; i < n; i++) o[i] = R(); return n; } n = sizeof kb; memcpy(o, kb, n); if (R() % 2) for (i = R() % 6; i > 0; i--) o[R() % n] = R(); return n; }
int btusb_data(const u8 *p, int n) {                                  /* what sildenOS sends: answered so that it goes on, with some of it spoilt */
    static u8 whole_[1200]; static int have; u8 b[1100]; int h = r16(p) & 0xfff, cid, k = 0, i, l; if (budget-- < 0) return 1; if (R() % 60 == 0) return -(int)(R() % 2); if ((r16(p) >> 12 & 3) != 1) have = 0; memcpy(whole_ + have, p + 4, n - 4); have += n - 4; if (have < r16(whole_) + 4) return 1; cid = r16(whole_ + 2); p = whole_ + 4; l = have - 4; have = 0; for (i = 0; i < 1100; i++) b[i] = R();
    if (cid == 4) { b[0] = p[0] + 1; k = 1 + R() % 30; if (p[0] == 2) k = 3; if (p[0] == 6) { w16(b + 1, 5); w16(b + 3, R() % 6 ? 0xffff : R()); k = 5; } if (p[0] == 8) { int s = r16(p + 1); if (s > 100) b[0] = 1, k = 5; else { b[1] = 7; for (i = 0, k = 2; i < 3; i++, k += 7) { w16(b + k, s + i * 5 + (R() % 20 ? 1 : -9)); w16(b + k + 3, s + i * 5 + 2); w16(b + k + 5, (int[]){ 0x2A4D, 0x2A4B, 0x2A4E, 0x2A4D }[(s + i) & 3]); } } }
        if (p[0] == 4) { b[1] = 1; w16(b + 2, r16(p + 1)); w16(b + 4, 0x2902); w16(b + 6, r16(p + 1) + 1); w16(b + 8, 0x2908); k = 10; } if (p[0] == 10) { u8 m[700]; i = map(m); if (r16(p + 1) % 5 == 4) i = 0; memcpy(b + 1, m, i); k = i ? i + 1 : 3; if (!i) b[1] = R() % 2 ? 1 : 3, b[2] = 1; } if (p[0] == 12) b[0] = 1, k = 5; if (p[0] == 0x52) k = 0; if (R() % 25 == 0) k = R() % 700; }
    else if (cid == 6) { b[0] = p[0]; k = p[0] == 12 ? 65 : 17; if (p[0] == 1) { b[0] = 2; b[1] = R() % 5; b[2] = 0; b[3] = R() % 3 ? 1 : 13; b[4] = 16; b[5] = 0; b[6] = R() % 4; k = 7; } if (R() % 30 == 0) k = R() % 80; }
    else if (cid == 1) { int c = p[0]; b[0] = c + 1; b[1] = p[1]; memcpy(b + 4, p + 4, l - 4 > 60 ? 60 : l - 4); if (c == 2) { w16(b + 4, 0x50 + r16(p + 4)); w16(b + 6, r16(p + 6)); w16(b + 8, 0); w16(b + 10, 0); w16(b + 2, 8); frm(h, 1, b, 12); b[0] = 4; b[1] = 9; w16(b + 4, r16(p + 6)); w16(b + 6, 0); w16(b + 2, 4); k = 8; } else if (c == 4) { w16(b + 4, 0x40 + R() % 4); if (R() % 3) for (i = 0; i < CONS; i++) if (con[i].on && con[i].h == h) { int j; for (j = 0; j < CHS; j++) if (con[i].ch[j].rcid == r16(p + 4)) w16(b + 4, con[i].ch[j].lcid); } w16(b + 6, 0); w16(b + 8, R() % 10 == 0); w16(b + 2, 6); k = 10; } else if (c == 6) k = 8, w16(b + 2, 4); if (R() % 30 == 0) k = R() % 100; }
    else { u8 m[700]; i = map(m); if (i > 255) i = 255; b[0] = 7; b[5] = 0; b[6] = i + 4; b[7] = 8; b[8] = 0x22; b[9] = 0x25; b[10] = i; memcpy(b + 11, m, i); k = 11 + i; b[k++] = R() % 10 ? 0 : R() % 20; if (R() % 30 == 0) k = R() % 1100; for (cid = i = 0; i < CONS; i++) if (con[i].on && con[i].h == h) { Ch *c = ch_of(&con[i], 1); if (c) cid = c->lcid; else if ((c = ch_l(&con[i], con[i].asig))) { cid = c->lcid; b[0] = whole_[4] & 0xF0 | (R() % 8 ? 2 : R() % 4); b[1] = whole_[5]; k = 2; if (b[1] == 1) b[2] = 4, b[3] = 8, k = 4; else if (b[1] == 2) memcpy(b + 2, "\1\0\7\6\0\0\x31\x15\2\x35", 10), k = 12; if (R() % 20 == 0) k = R() % 60; } } }
    if (k > 0 && R() % 60) frm(h, cid, b, k); return 1;
}
static void stray(void) {                                             /* something nobody asked for */
    u8 b[1100]; int i, n = R() % 3 ? R() % 40 : R() % 1100, hs[3] = { 0x41, 0x21, 0x99 }, cids[8] = { 1, 4, 5, 6, 0x40, 0x41, 0x42, 0x43 }, codes[24] = { 2, 3, 4, 6, 7, 8, 0x0E, 0x0F, 0x13, 0x16, 0x17, 0x18, 0x22, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x3B, 0x3E, 0x3E, 0x3E, 5 }; for (i = 0; i < n; i++) b[i] = R(); if (R() % 2) b[0] = R() % 14;
    if (R() % 3 == 0) { i = codes[R() % 24]; if (i == 0x3E) b[0] = 1 + R() % 3; if (R() % 2) memcpy(b + R() % 4, target.addr, 6); if (i == 0x2F || i == 4) memcpy(b + (i != 4), target.addr, 5); ev(i, b, n > 255 ? 255 : n); } else { if (R() % 2) b[0] = (int[]){ 0x1B, 0xA1 }[R() % 2], b[0] == 0x1B ? w16(b + 1, r16(b + 1) % 40) : (void)(b[1] = 1 + R() % 4), n = 3 + R() % 12; if (n > 4 && R() % 2 && b[0] < 14) w16(b + 2, n - 4); { int k = R() % 8, h_ = hs[R() % 3], j; Con *c = of(h_); k = cids[k]; if (k >= 0x40 && c) j = k - 0x40, k = c->ch[j].lcid; frm(h_, k, b, n); } }
}
/* headphones that say anything on the channels for questions, for the sound, and for the buttons and the volume: half right again */
static int sdp_ok, av_ok; static void phones(void) {
    static const u8 q[3][24] = { { 6, 0, 7, 0, 15, 0x35, 3, 0x19, 0x11, 0x0A, 0, 200, 0x35, 5, 0x0A, 0, 0, 255, 255, 0 }, { 0x10, 0x11, 0x0E, 1, 0x48, 0, 0, 0x19, 0x58, 0x31, 0, 0, 5, 0x0D, 0, 0, 0, 0 }, { 0x10, 2, 4, 1 } }; static const int len[3] = { 20, 18, 4 }; u8 b[1100], *e; int i, k, n, w; Con *c = &con[0]; Ch *h;
    memset(con, 0, sizeof con); memset(bond, 0, sizeof bond); memset(&hs, 0, sizeof hs); memset(&av, 0, sizeof av); bond[0].have = bond[0].snd = 1; c->on = c->ready = c->enc = 1; c->b = &bond[0]; c->h = 0x41; hs.c = c; for (i = 0; i < 4; i++) { h = &c->ch[i]; h->lcid = 0x40 + i; h->rcid = 0x50 + i; h->st = 3; h->mtu = R() % 4 ? 672 : 48; h->psm = (int[]){ 1, 0x17, 0x19, 0x19 }[i]; } c->actl = 0x41; c->asig = 0x42; c->amed = 0x43; av.asked = 2;
    for (k = 0; k < 400; k++) { budget = 0; w = R() % 3; n = R() % 3 ? len[w] : R() % 5 ? R() % 40 : R() % 1100; for (i = 0; i < n; i++) b[i] = R(); if (R() % 8) memcpy(b, q[w], n < len[w] ? n : len[w]); for (i = R() % 4; i > 0 && n; i--) b[R() % n] = R() % 3 ? R() : (int[]){ 0, 0x35, 0x36, 9, 0x0A, 0x19, 0x50, 0x31, 0x0F, 0x0D, 2, 0x12, 0x10, 0x20, 0x30, 0x7C }[R() % 16];
        if (w == 1 && n > 13 && R() % 3 == 0) b[0] |= 2, b[3] = (int[]){ 9, 0x0F, 0x0D, 10 }[R() % 4], b[9] = R() % 2 ? 0x50 : 0x31; if (w == 1 && n > 7 && R() % 5 == 0) b[5] = 0x7C, b[6] = 0x41 + R() % 8; e = malloc(n ? n : 1); memcpy(e, b, n); if (w == 0) sdp_serve(c, &c->ch[0], e, n), sdp_ok++; else if (w == 1) avctp_in(c, &c->ch[1], e, n), av_ok++; else avdtp_in(c, &c->ch[2], e, n); free(e); hs.c = c; }
    memset(con, 0, sizeof con); memset(&hs, 0, sizeof hs);
}
static void drowse(int us) { now += 1 + us / 1000; if (!calm && budget-- > 0 && R() % 6 == 0) stray(); if (R() % 10 == 0) now += 300; }
int main(int c, char **v) {
    int seed = c > 1 ? atoi(v[1]) : 1, end = seed + (c > 2 ? atoi(v[2]) : 1000), i, reach = 0, ok = 0; freopen("/dev/null", "w", stdout);
    for (; seed < end; seed++) { rnd_ = seed * 7919; budget = 3000; memset(bond, 0, sizeof bond); memset(con, 0, sizeof con); memset(hid, 0, sizeof hid); up = job = adding = 0; pairing = 0; knocks = 0; on_ = 1; now += 10000; paired_ = 0; quit_ = 0;
        if (!start_()) continue; memset(&target, 0, sizeof target); for (i = 0; i < 6; i++) target.addr[i] = i + 0x40; target.le = R() % 3; target.kind = 1 + R() % 2; if (!target.le && R() % 3 == 0) target.kind = 4; strcpy(target.name, "Paper"); near_[0] = target; nnear = 1; adding = R() % 2; calm = seed % 2; ok += pair_(); calm = 0; adding = R() % 4 == 0; reach += paired_;
        for (i = 0; i < 300; i++) { stray(); pump(); if (R() % 20 == 0) bt_tick(), now += 700; if (knocks && !job && R() % 3 == 0) knock(), knocks = 0; } stop_(); if (con[0].on) { fprintf(stderr, "seed %d: a line is left\n", seed); return 1; } phones(); }
    fprintf(stderr, "paired %d times, %d bytes of keys, %d movements; headphones: %d volumes, %d buttons\nALL PASSED\n", ok, keys_in, moves_in, loud_, buttons_); return !(loud_ && buttons_ && ok && keys_in && moves_in);
}
