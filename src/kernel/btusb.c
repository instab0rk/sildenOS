/* The way to a Bluetooth chip: it is a USB device, inside the laptop or a stick at a port (Bluetooth Core 5.4, volume 4, part B). The firmware's driver for the USB controller does the work
 * (UEFI 2.10, 17.1: EFI_USB2_HC_PROTOCOL), beside everything else that hangs there. Some PCs leave the chip out: then our own driver looks for it (xhci.c).
 * All of it runs on the main core, which also draws and answers keys, and a call into the firmware does not return before it is done. So a question may take SLICE ms, then everything else gets its turn (rest()), and a chip that
 * is busy is asked again. Our own driver waits without holding anybody up.
 * MediaTek's chips (MT7921, MT7922) come without a program of their own; loading it: Linux, drivers/bluetooth/btmtk.c (ISC licence). Test, with a chip made of Python: tests/vm/bluetooth.py */
#include "kernel.h"
#include "fiber.h"
int xhci_find(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy), xhci_ctl(int who, int type, int req, int val, int idx, void *d, int len, int ms), xhci_out(int who, const u8 *d, int n, int ms), xhci_pipes(int who, const int *addr, const int *max, int every), xhci_hear(int who, int i, void (*fn)(const u8 *, int n, int bad)), xhci_lend(int who, const int *addr, const int *max); void xhci_close(int who), btusb_back(void); const char *xhci_guest(int who, EFI_HANDLE h, const int (*pipes)[3]); int xhci_there(int who); void btusb_voice_off(void);
int xhci_voice(int who, const int *addr, const int *max, const int *every, void (*fn)(const u8 *, int n, int bad), int (*give)(u8 *, int max, int us)), xhci_voiced(char *o, int n);
typedef struct { u8 Type, Req; u16 Value, Index, Len; } Req; typedef EFI_STATUS (*Heard)(void *data, u64 len, void *ctx, u32 status);
typedef struct Hc { EFI_STATUS (*Can)(struct Hc *, u8 *speed, u8 *ports, u8 *wide); void *Reset, *GetState, *SetState;
    EFI_STATUS (*Control)(struct Hc *, u8 addr, u8 speed, u64 max, Req *, int dir, void *data, u64 *len, u64 ms, void *tt, u32 *res);
    EFI_STATUS (*Bulk)(struct Hc *, u8 addr, u8 ep, u8 speed, u64 max, u8 nbuf, void **data, u64 *len, u8 *toggle, u64 ms, void *tt, u32 *res);
    EFI_STATUS (*Async)(struct Hc *, u8 addr, u8 ep, u8 speed, u64 max, u8 on, u8 *toggle, u64 every, u64 len, void *tt, Heard fn, void *ctx); void *SyncInt, *Iso, *AsyncIso;
    EFI_STATUS (*Port)(struct Hc *, u8 port, u16 *st), (*Set)(struct Hc *, u8 port, int what), (*Clear)(struct Hc *, u8 port, int what); } Hc;
#define G_HC {0x3e745226,0x9818,0x45b6,{0xa2,0xac,0xd7,0xcd,0x0e,0x8b,0xa2,0xbc}}
static volatile int stumbled; static Hc *hc; static int every_, addr, speed, max0, vid, pid, rel, ev, in, out, evmax, inmax, outmax, listening, own_n; static struct { int addr[2], max[2], every[2]; } alt_[8]; static EFI_HANDLE hc_at; static int voice_; static u8 tog[4], tt[8]; static int late_, bad_, lates, polled; enum { SLICE = 40, LATE = 25 }; char btusb_why[160];      /* late_: the last question ran out of time. bad_: what the firmware said to the last one that failed. polled: data is fetched, see btusb_deaf(). alt_: the ways for voices (interface 1), in and out; voice_: which one is open */ int bt_chip; u32 bt_chip_ver;
void bt_voice_in(const u8 *p, int n, int bad); int bt_voice_out(u8 *o, int max, int us); void bt_heard(int acl, const u8 *p, int n);                             /* bluetooth.c; called out of turn */
/* everything else has its turn, when we have had ours for some 2 ms; a little waiting too */
static int turn_us = 2000; static u64 rested; static EFI_HANDLE hc_at; static void rest(int us) { static u64 turn; u64 a; if (!fib_on()) { drowse(us > 0 ? us : 1); return; } a = ticks_us(); if (a - turn < (u64)turn_us) { if (us > 0) drowse(us > 100 ? 100 : us); if (us < 2000) return; } if (us) fib_sleep(ticks_ms() + (us < 2000 ? 1 : us / 1000)); else fib_yield(); turn = ticks_us(); rested += turn - a; }
static void doze(int ms) { if (fib_on()) fib_sleep(ticks_ms() + ms); else sleep_ms(ms); }
static Hc own, *theirs_;                                               /* theirs_: the firmware's driver, while the chip's pipes are lent to ours */
#ifdef BT_SLOW                                                         /* tests/vm/bluetooth.py lend: a firmware that takes that long for every question */
#define SLOW if (h != &own) BS->Stall(BT_SLOW)
#else
#define SLOW
#endif
/* how much came or went, or -1 */
static int ctl_(Hc *h, int a, int sp, int mx, int type, int req, int val, int idx, void *d, int len, int ms) { Req r; u32 res = 0; u64 l = len; r.Type = (u8)type; r.Req = (u8)req; r.Value = (u16)val; r.Index = (u16)idx; r.Len = (u16)len; { EFI_STATUS e = h->Control(h, (u8)a, (u8)sp, mx, &r, !len ? 2 : type & 0x80 ? 0 : 1, d, &l, ms, tt, &res); SLOW; late_ = e == 0x8000000000000012ULL || (EFI_ERR(e) && res & 0x40); if (!EFI_ERR(e)) return (int)l; bad_ = (int)(e & 0xff) << 8 | (int)(res & 0xff); return -1; } }
static Hc own; static int slow(void) { return hc == &own && fib_on() ? 500 : SLICE; }      /* how long one question may take */
/* one that may be asked twice */
static int ctl(int type, int req, int val, int idx, void *d, int len) { int i, k = -1; for (i = 0; i < 12; i++) { k = ctl_(hc, addr, speed, max0, type, req, val, idx, d, len, slow()); if (k >= 0 || !late_ || !fib_on() || slow() > SLICE) break; doze(8); } return k; }
static int ours(int v, int p) { return v == 0x0E8D || v == 0x0489 || v == 0x13D3 || v == 0x04CA || v == 0x043E || v == 0x0CB5; }      /* whose chips may be MediaTek's: they are asked */
/* the description of the whole thing: is it Bluetooth (class E0/01/01), and where are its three pipes? */
static int looks(Hc *h, int a, int sp, int mx, const u8 *dev) {
    static u8 b[1024]; int n, i, me = 0, on1 = -1, v = dev[8] | dev[9] << 8; if (ctl_(h, a, sp, mx, 0x80, 6, 0x200, 0, b, 9, h == &own ? 300 : 80) < 9) return 0; n = b[2] | b[3] << 8; if (n > (int)sizeof b) n = sizeof b; if (n < 9 || (n = ctl_(h, a, sp, mx, 0x80, 6, 0x200, 0, b, n, h == &own ? 300 : 80)) < 9) return 0; ev = in = out = 0; memset(alt_, 0, sizeof alt_);
    for (i = 0; i + 1 < n && b[i] >= 2 && i + b[i] <= n; i += b[i]) { if (b[i + 1] == 4 && b[i] >= 9) on1 = b[i + 2] == 1 && b[i + 3] < 8 ? b[i + 3] : -1, me = b[i + 2] == 0 && b[i + 3] == 0 && ((b[i + 5] == 0xE0 && b[i + 6] == 1 && b[i + 7] == 1) || (b[i + 5] == 0xFF && dev[4] == 0xE0) || (dev[4] == 0xE0 && dev[5] == 1 && dev[6] == 1));
        else if (b[i + 1] == 5 && on1 >= 0 && b[i] >= 7 && (b[i + 3] & 3) == 1) { int o = !(b[i + 2] & 0x80); alt_[on1].addr[o] = b[i + 2]; alt_[on1].max[o] = b[i + 4] | (b[i + 5] & 7) << 8; alt_[on1].every[o] = b[i + 6]; }
        else if (b[i + 1] == 5 && me && b[i] >= 7) { int m = b[i + 4] | (b[i + 5] & 7) << 8; if ((b[i + 3] & 3) == 3 && b[i + 2] & 0x80) { if (!ev) ev = b[i + 2], evmax = m, every_ = b[i + 6]; } else if ((b[i + 3] & 3) == 2) { if (b[i + 2] & 0x80) { if (!in) in = b[i + 2], inmax = m; } else if (!out) out = b[i + 2], outmax = m; } } }
    if (!ev || !in || !out) return 0; hc = h; addr = a; speed = sp; max0 = mx; vid = v; pid = dev[10] | dev[11] << 8; rel = dev[12] | dev[13] << 8; own_n = b[5]; return 1;
}
static int max_of(int sp, int m) { return sp == 3 ? 512 : sp == 2 ? 64 : m ? m : 8; }
/* One that the firmware has numbered already. It does not say which number, so they are all asked; those that do not exist answer at once */
static int known(Hc *h, int ms, int *lazy) {
    u8 d[32]; int a, sp, miss = 0; static const u8 order[] = { 0, 2, 1 }; for (a = 1; a < 128 && miss < 40; a++) { int lost = 0; for (sp = 0; sp < 3; sp++) { rest(0); memset(d, 0, 32); if (ctl_(h, a, order[sp], sp == 2 ? 8 : 64, 0x80, 6, 0x100, 0, d, 18, ms) == 18 && d[1] == 1) break; if (late_ && ++*lazy && ++lost == 3) return 0; } if (sp == 3) { miss++; continue; } miss = 0; if ((d[4] == 0xE0 || d[4] == 0xEF || d[4] == 0 || d[4] == 0xFF) && looks(h, a, order[sp], max_of(order[sp], d[7]), d)) return 1; } return 0;
}
/* The same calls, for our own driver (xhci.c) in place of the firmware's */
static EFI_STATUS own_ctl(Hc *h, u8 a, u8 sp, u64 mx, Req *r, int dir, void *d, u64 *len, u64 ms, void *t, u32 *res) { int k = xhci_ctl(0, r->Type, r->Req, r->Value, r->Index, d, r->Len, (int)ms); if (k < 0) return k == -2 ? 0x8000000000000012ULL : 0x8000000000000007ULL; *len = k; return 0; }
static EFI_STATUS own_bulk(Hc *h, u8 a, u8 ep, u8 sp, u64 mx, u8 nb, void **d, u64 *len, u8 *tog_, u64 ms, void *t, u32 *res) { return xhci_out(0, d[0], (int)*len, (int)ms) ? 0 : 0x8000000000000007ULL; }
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status);
static void own_ev(const u8 *p, int n, int bad) { heard((void *)p, n, 0, bad); } static void own_in(const u8 *p, int n, int bad) { heard((void *)p, n, (void *)1, bad); }
static EFI_STATUS own_async(Hc *h, u8 a, u8 ep, u8 sp, u64 mx, u8 on, u8 *tog_, u64 every, u64 len, void *t, Heard fn, void *ctx) { int i = ep == (u8)in; return xhci_hear(0, i, !on ? 0 : i ? own_in : own_ev) ? 0 : 0x8000000000000007ULL; }
static void ends(int *a, int *m) { own.Control = own_ctl; own.Bulk = own_bulk; own.Async = own_async; a[0] = ev; a[1] = in; a[2] = out; m[0] = evmax; m[1] = inmax; m[2] = outmax; }
static int is_bt(int sp, const u8 *d) { int a[3], m[3]; ends(a, m); if (!looks(&own, 0, sp == 3 ? 2 : sp == 2 ? 1 : 0, d[7], d)) return 0; hc = 0; ends(a, m); if (!xhci_pipes(0, a, m, every_) || xhci_ctl(0, 0, 9, own_n, 0, 0, 0, 500) < 0) return 0; hc = &own; return 1; }
/* finds the chip. say: what was seen on the way, for a photo; *busy: controllers that were left alone because something is plugged in there */
int btusb_open(char *say, int n, int *busy) {
    EFI_GUID g = G_HC; EFI_HANDLE *h = 0; u64 m = 0, i, t = ticks_ms(); int r = 0, ms, lazy = 0; *busy = 0; if (hc) return 1; fib_doing("the firmware is asked for the Bluetooth chip"); strcpy(say, "the firmware knows the chip"); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) m = 0;
#if !defined BT_OWN || defined BT_KNOWN                                /* BT_KNOWN: the firmware has the chip all the same (tests/vm/bluetooth.py talks) */
    for (ms = SLICE; !r && ms <= 100; ms += 60) { if (ms > SLICE && !lazy) break; for (i = 0; i < m && !r; i++) { Hc *c = proto(h[i], g); if (c && (r = known(c, ms, &lazy))) hc_at = h[i]; } }      /* with more patience only if one was late */
#endif
    if (h) BS->FreePool(h); if (!r) fib_doing("looking for the Bluetooth chip"), r = xhci_find(0, is_bt, say, n, busy); stumbled = voice_ = 0; memset(tog, 0, sizeof tog); polled = lates = 0;
    if (r) klog("bluetooth: %04x:%04x, revision %x, number %d, pipes %02x/%d %02x/%d %02x/%d, %s, found after %d ms\n", vid, pid, rel, addr, ev, evmax, in, inmax, out, outmax, hc == &own ? "our own driver" : "the firmware's driver", (int)(ticks_ms() - t)); return r;
}
void btusb_name(char *o, int n) { if (!hc) o[0] = 0; else snprintf(o, n, "%04x:%04x%s", vid, pid, bt_chip == 0x7961 ? ", MediaTek MT7921" : bt_chip == 0x7922 ? ", MediaTek MT7922" : bt_chip == 0x7902 ? ", MediaTek MT7902" : bt_chip ? ", MediaTek" : ""); }
int btusb_lost(void) { return stumbled > 8 || (hc && hc == &own && !xhci_there(0)); }
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status) { if (status || !data) { if (status) stumbled++; return 0; } if (len) { stumbled = 0; bt_heard((int)(u64)ctx, data, (int)len); } return 0; }
int btusb_listen(int on) {
    int i; if (!hc) return 0; for (i = 0; i < 2; i++) { EFI_STATUS r = 0; if (listening >> i & 1) hc->Async(hc, (u8)addr, (u8)(i ? in : ev), (u8)speed, i ? inmax : evmax, 0, &tog[i], 1, 0, tt, 0, 0); listening &= ~(1 << i); if (!on || (i && polled)) continue;
#ifdef BT_DEAF                                                         /* tests/vm/bluetooth.py deaf: a firmware that says yes and brings nothing */
        if (i && hc != &own) { listening |= 2; continue; }
#endif
        r = hc->Async(hc, (u8)addr, (u8)(i ? in : ev), (u8)speed, i ? inmax : evmax, 1, &tog[i], 1, i ? 1028 : 260, tt, heard, (void *)(u64)i); if (EFI_ERR(r)) { snprintf(btusb_why, sizeof btusb_why, "the USB controller does not listen to %s (%llx)", i ? "data" : "events", r & 0xff); return 0; } listening |= 1 << i; } stumbled = 0; return 1;
}
/* 1: it has it; 0: it does not take it; -1: not now, the same again in a while.
 * A command or a packet that the firmware could not deliver in time may have reached the chip all the same, and it does not say. Given again it might be there twice (a sound that cracks, a command that is refused), or in the middle of the
 * first half. So there is one time only, and enough of it: the chip takes it at once unless something is wrong, as it says itself how much it has room for */
enum { WAIT_ = 200 };
static int later(int most) { if (late_ && ++lates < most) return -1; lates = 0; return 0; }
int btusb_command(const u8 *p, int n) { int r = 1; if (ctl_(hc, addr, speed, max0, 0x20, 0, 0, 0, (void *)p, n, WAIT_) < 0) r = 0, stumbled += 3; return r; }
int btusb_data(const u8 *p, int n) {
    void *b[10]; u64 l = n; u32 res = 0; EFI_STATUS e; if (hc == &own) { int r = xhci_out(0, p, n, SLICE); return r < 0 ? late_ = 1, later(LATE) : (lates = 0, r); }      /* here it is known: -1 is before anything was sent */
    memset(b, 0, sizeof b); b[0] = (void *)p; e = hc->Bulk(hc, (u8)addr, (u8)out, (u8)speed, outmax, 1, b, &l, &tog[2], WAIT_, tt, &res); return !EFI_ERR(e);
}
/* The chip stays the firmware's, but our own driver uses its pipes from now on (xhci.c, "a device of the firmware"): where the firmware's is slow, or brings nothing. 0: that cannot be done here, and all is as before */
int btusb_lend(void) {
    int a[3], m[3], p[4][3], i, was = listening; const char *no; u8 d[18]; if (!hc || hc == &own) return 0; fib_doing("our own driver takes over the Bluetooth chip"); btusb_listen(0); ends(a, m); memset(p, 0, sizeof p); for (i = 0; i < 3; i++) p[i][0] = (a[i] & 15) * 2 + (a[i] >> 7), p[i][1] = i == 0 ? 7 : i == 1 ? 6 : 2, p[i][2] = m[i];
    no = xhci_guest(0, hc_at, (void *)p); if (!no && !xhci_lend(0, a, m)) no = "its pipes are not lent"; if (!no && (xhci_ctl(0, 0x80, 6, 0x100, 0, d, 18, 300) != 18 || (d[8] | d[9] << 8) != vid || (d[10] | d[11] << 8) != pid)) no = "it is not the chip that answers there"; if (no) xhci_close(0); else theirs_ = hc, hc = &own, polled = 0;
    klog("bluetooth: %s%s\n", no ? "our own driver cannot take over from the firmware's: " : "our own driver goes on in place of the firmware's", no ? no : ""); fib_doing("Bluetooth"); if (was) btusb_listen(1); return !no;
}
/* the firmware must not ask it anything then, not even its name: it would wait for nothing, and take the pipe back */
int btusb_holds(int v, int p) { return theirs_ && v == vid && p == pid; }
void btusb_back(void) { int was = listening; if (!theirs_) return; btusb_voice_off(); btusb_listen(0); xhci_close(0); hc = theirs_; theirs_ = 0; if (was) btusb_listen(1); }
/* Data from the chip comes over a pipe of the kind "bulk", and the firmware is asked to listen to it as if it were one for events, which its own drivers never do. EDK2's does it. One that says yes and then brings nothing is relieved of the chip, or where that cannot be, asked for
 * data in the usual way, again and again: 1 ms each time, so not more often than needed. 1: that is what happens from now on */
int btusb_deaf(void) { if (!hc || hc == &own || polled) return 0; klog("bluetooth: the firmware brings no data from the chip\n"); if (btusb_lend()) return 1; if (listening & 2) hc->Async(hc, (u8)addr, (u8)in, (u8)speed, inmax, 0, &tog[1], 1, 0, tt, 0, 0); listening &= ~2; polled = 1; klog("bluetooth: so it is fetched\n"); return 1; }
void btusb_poll(void) {
    static u8 b[1028]; static u64 at, busy; int k; u64 t = ticks_ms(); if (!hc || !polled || t - at < (t - busy < 1000 ? 4 : 15)) return; for (k = 0; k < 8; k++) { void *d[10]; u64 l = sizeof b; u32 res = 0; EFI_STATUS e; memset(d, 0, sizeof d); d[0] = b; e = hc->Bulk(hc, (u8)addr, (u8)in, (u8)speed, inmax, 1, d, &l, &tog[1], 1, tt, &res); if (EFI_ERR(e)) { if (e != 0x8000000000000012ULL && !(res & 0x40)) stumbled++; else if (l && l < sizeof b) bt_heard(1, b, (int)l); break; } busy = t; if (l) bt_heard(1, b, (int)l); } at = ticks_ms();
}
/* ---- the way for voices: interface 1, of which each setting takes another amount per millisecond (Bluetooth Core 5.4, volume 4, part B, 2.1.1). As Linux does it (btusb.c, btusb_work): setting 6 for mSBC where there is one, a whole packet
 * at a time, otherwise 1; setting 2 for one voice of 16 bits at 8 kHz. MediaTek's chips need nothing else for it (btmtk.c has no command about it). The firmware's driver knows no such pipes, so when it
 * has the chip, ours takes it over first (btusb_lend). wide: mSBC. again: not setting 6, which was tried. Gives the setting, or 0: btusb_why says it ---- */
static int voice_set(int a) { return ctl(1, 11, a, 1, 0, 0) >= 0; }
void btusb_voice_off(void) { static const int none[2]; if (!voice_) return; if (hc == &own && xhci_there(0) && !xhci_voice(0, none, none, none, 0, 0)) { klog("bluetooth: the pipes for voices stay open\n"); return; } voice_ = 0; if (hc != &own) return;      /* the chip may only stop with them when the controller has */
    if (!voice_set(0)) klog("bluetooth: the way for voices does not close\n"); }
int btusb_voice(int wide, int again) {
    int a = !wide ? 2 : alt_[6].addr[0] && alt_[6].addr[1] && !again ? 6 : 1; if (!hc) return 0; if (voice_) btusb_voice_off(); if (voice_) { strcpy(btusb_why, "the last way for voices is still open"); return 0; } if (!alt_[a].addr[0] || !alt_[a].addr[1]) { snprintf(btusb_why, sizeof btusb_why, "the chip has no way for voices over USB (%d)", a); return 0; }
    if (hc != &own && !btusb_lend()) { strcpy(btusb_why, "the firmware has the chip, and does not give it to our own driver (log bluetooth)"); return 0; } if (!voice_set(a)) { snprintf(btusb_why, sizeof btusb_why, "the chip refuses the way for voices (%d)", a); return 0; } voice_ = a;
    if (!xhci_voice(0, alt_[a].addr, alt_[a].max, alt_[a].every, bt_voice_in, bt_voice_out)) { snprintf(btusb_why, sizeof btusb_why, "the USB controller refuses the way for voices (%d)", a); btusb_voice_off(); return 0; } return a;
}
int btusb_voiced(char *o, int n) { return xhci_voiced(o, n); } int btusb_voice_there(void) { return voice_ && xhci_there(0); }
/* for the report: whose the chip is, and its ways for voices */
void btusb_ways(char *o, int n) { int i, k = snprintf(o, n, "%s;", !hc ? "no chip" : hc == &own ? "our own driver has the chip" : "the firmware has the chip"); for (i = 1; i < 8 && k < n - 40; i++) if (alt_[i].addr[0]) k += snprintf(o + k, n - k, " %d: %02x/%d %02x/%d every %d", i, alt_[i].addr[0], alt_[i].max[0], alt_[i].addr[1], alt_[i].max[1], alt_[i].every[0]); }
void btusb_close(void) { if (hc) btusb_voice_off(), btusb_listen(0); hc = theirs_ = 0; xhci_close(0); }

/* ---- MediaTek ---- */
static int reg(u32 r, u32 *v) { u8 b[4]; if (ctl(0xC0, 0x63, r >> 16, r & 0xffff, b, 4) < 4) return 0; *v = b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24; return 1; }
static int poke_(u32 r, u32 v) { u8 b[4]; b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); return ctl(0x5E, 2, r >> 16, r & 0xffff, b, 4) >= 0; }
/* The program is 2000 pieces, each of them an order and at least one question for the answer. On a desktop PC the firmware's driver took 10 ms for a piece, 21 s for all, where the chip itself needs one. So the first questions and pieces are timed, and when
 * they are slow our own driver goes on (btusb_lend). took: 0 the firmware's driver, 1 ours. The numbers are for the log: which part of it takes the time */
static int late1, timing, way; static struct { int n, asked; u64 us, order, ask, worst; } took[2];
static int quest(int type, int req, int idx, void *d, int len) {
    int k; u64 a = ticks_us(), z; way = hc == &own; k = ctl_(hc, addr, speed, max0, type, req, req == 1 ? 48 : 0, idx, d, len, slow()); if (k >= 0) late1 = 0; else if (theirs_ && (!xhci_there(0) || (late_ && ++late1 > 4))) { klog("bluetooth: our own way to the chip is lost, on with the firmware's\n"); btusb_back(); late1 = 0; }
    z = ticks_us() - a; if (!timing) return k; if (type & 0x80) took[way].asked++, took[way].ask += z; else took[way].order += z; if (z > took[way].worst) took[way].worst = z; return k;
}
static int tried; static void quicker(int us, int most, const char *what) { if (hc == &own || tried || us < most) return; tried = 1; klog("bluetooth: the firmware's driver takes %d us for each %s\n", us, what); btusb_lend(); }
static void took_(const char *who, int i) { int n = took[i].n; if (n) klog("bluetooth: %d pieces with %s, %d us each: to send %d, to ask for the answer %d in %d.%d questions; the longest call %d us\n", n, who, (int)(took[i].us / n), (int)(took[i].order / n), (int)(took[i].ask / n), took[i].asked / n, took[i].asked * 10 / n % 10, (int)took[i].worst); }
/* A command to the loader, and what it answers: its flag, or -1. The answer is fetched, it does not come by itself. A chip that is busy takes no questions for a while: then it is asked again. It may have taken the order all the same, so
 * the answer is looked for first, and the order only given again when there is none */
static int wmt(int op, int flag, const u8 *d, int n, int ms) {
    u8 b[270], a[64]; int k, bad = 0, sent = 0; u64 end = ticks_ms() + ms, again = 0; b[0] = 0x6F; b[1] = 0xFC; b[2] = (u8)(5 + n); b[3] = 1; b[4] = (u8)op; b[5] = (u8)(n + 1); b[6] = (u8)((n + 1) >> 8); b[7] = (u8)flag; if (n) memcpy(b + 8, d, n);
    for (;;) {
        int late = ticks_ms() > end; rest(0); if (!sent && ticks_ms() >= again) { if (quest(0x20, 0, 0, b, 8 + n) >= 0) sent = 1; else if (!late_ && ++bad > 3) return -1; else again = ticks_ms() + (late_ ? 250 : 20), doze(8); }
        memset(a, 0, 64); k = quest(0xC0, 1, 0, a, 64); if (k >= 7 && a[0] == 0xE4) return a[3] == op ? a[6] : -1; if (k < 0 && !late_ && ++bad > 3) return -1; if (late) return -1; rest(k < 0 ? 8000 : 500); }
}
/* a file, in pieces: a slow disk must not hold up everything either */
static u8 *fetch(const char *name, size_t *n) { enum { MOST = 1 << 20, PIECE = 16384 }; EFI_FILE *f = file_open(name, 0); u8 *p; u64 k = 1; *n = 0; if (!f) return 0; p = malloc(MOST); while (p && *n + PIECE <= MOST) { k = PIECE; if (EFI_ERR(file_rw(f, &k, p + *n, 0))) { free(p); p = 0; break; } if (!k) break; *n += k; rest(0); } f->Close(f); return p; }
static int load(void (*step)(int percent));
/* 1: ready for the usual commands. Another make than MediaTek's needs nothing */
int btusb_ready(void (*step)(int percent)) { int r; tried = 0; memset(took, 0, sizeof took); r = load(step); turn_us = 2000; return r; }
static int load(void (*step)(int percent)) {
    u32 id = 0, v = 0, fl = 0, sec, i; size_t n = 0; u8 *f; char name[90]; int s = 0, try_, sent = 0, all = 0; u64 t = ticks_ms(), t0 = ticks_us(); bt_chip = 0; btusb_why[0] = 0; if (!ours(vid, pid) || !reg(0x80000008, &id)) return 1; if (id != 0x7663 && !reg(0x70010200, &id)) return 1; if (!id) return 1; reg(0x80021004, &v); reg(0x70010020, &fl); bt_chip = (int)id; bt_chip_ver = v; klog("bluetooth: chip %x, version %x, kind %x\n", id, v, fl);
    if (id != 0x7961 && id != 0x7902) { snprintf(btusb_why, sizeof btusb_why, "sildenOS has no program for this MediaTek chip (%x)", id); return 0; }
    quicker((int)((ticks_us() - t0) / 4), 2000, "question"); snprintf(name, sizeof name, "/system/firmware/BT_RAM_CODE_MT%04x_%s_%x_hdr.bin", id, id == 0x7961 && fl & 0x80 ? "1a" : "1", (v & 255) + 1); fib_doing("the Bluetooth chip's program is read"); if (!(f = fetch(name, &n))) { snprintf(btusb_why, sizeof btusb_why, "a file is missing: %s", name); return 0; } sec = n > 128 ? *(u32 *)(f + 0x2C) : 0; if (!sec || sec > 16 || 96 + sec * 64 > n) { strcpy(btusb_why, "the chip's program is damaged"); free(f); return 0; }
    fib_doing("the Bluetooth chip gets its program"); for (i = 0; i < sec; i++) all += *(u32 *)(f + 96 + i * 64 + 16); turn_us = 12000; rested = 0;      /* longer turns, as each one costs the others' time: still far from what can be seen */
    for (i = 0; i < sec; i++) { u8 c[64], *m = f + 96 + i * 64; u32 at = *(u32 *)(m + 4), len = *(u32 *)(m + 16), off = 0; if (!len) continue; if (at > n || len > n - at) { strcpy(btusb_why, "the chip's program is damaged"); free(f); return 0; } c[0] = 0; memcpy(c + 1, m + 12, 52);
        for (try_ = 0; try_ < 20 && (s = wmt(1, 0, c, 53, 2000)) == 1; try_++) doze(100); if (s < 0 || s == 1) { snprintf(btusb_why, sizeof btusb_why, "the chip does not take part %d of its program (%d)", (int)i + 1, s); free(f); return 0; } if (s == 2) { sent += len; continue; }      /* it has that one already */
        while (off < len) { int k = len - off > 250 ? 250 : (int)(len - off); { u64 a = ticks_us(), r = rested; timing = 1; s = wmt(1, !off ? 1 : off + k >= len ? 3 : 2, f + at + off, k, 2000); timing = 0; took[way].n++; took[way].us += ticks_us() - a - (rested - r); } if (took[0].n == 32) quicker((int)(took[0].us / 32), 3000, "piece of the program"); if (s < 0) { snprintf(btusb_why, sizeof btusb_why, "the chip stopped at byte %u of part %d (%x)", off, (int)i + 1, bad_); free(f); return 0; } off += k; sent += k; if (step && !(sent / k & 63)) step((int)((u64)sent * 100 / all)); } }
    free(f); fib_doing("the Bluetooth chip starts its program"); doze(110); poke_(0x74011890, 0x00010001); { u8 one = 1; s = wmt(6, 0, &one, 1, 5000); } if (s < 0) { strcpy(btusb_why, "the chip has its program but does not switch on"); return 0; } took_("the firmware's driver", 0); took_("our own driver", 1); klog("bluetooth: program loaded, %d ms, %d of them for others\n", (int)(ticks_ms() - t), (int)(rested / 1000)); return 1;
}
