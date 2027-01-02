/* Keyboards and mice on USB, at any port and also behind a hub or a dock. The firmware's driver runs the USB controller and says what is plugged in
 * (UEFI 2.10, 17.2.4: EFI_USB_IO_PROTOCOL); keys and movements are read here. The firmware's own keyboard driver only knows the American layout, no
 * Start key and no "key up", and many PCs have none for mice. Keyboards are asked for the simple report that every one of them has (HID 1.11, appendix B)
 * and become the scan codes that kbd.c knows; what a mouse sends is worked out from its own description, so wheels work.
 * What is plugged in or out is noticed within a second or two. When something here fails it is tried again, at last after a reset of the device, and then the firmware gets it back. What the firmware
 * itself does not notice: usbport.c. Test: tests/vm/usb.py, kbdswap.py */
#include "kernel.h"
#include "usb.h"
#define G_USBIO {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}
typedef struct { int id, off, size, sign; } Bits; typedef struct { int id, off, size, count, var, lo, n; u32 use[12]; } Run;      /* Run: keys in a report: one bit for each, or numbers of those that are down */
enum { KEYS = 1, MOUSE, SPY = 4 }; typedef struct { EFI_HANDLE h; Io *u; int kind, ep, ifn, ids, vid, pid, off; volatile int broken; volatile u32 n; u8 was[8]; Bits x, y, wheel, btn[5]; int lit, led; char name[40]; Run run[16]; int nrun; struct { int id; u8 b[8]; } part[4]; u8 media[4]; int proto; volatile int own, ign; volatile u64 mod_at; int told; u8 big[256]; int boot, typed; u64 dev; int most, errs; u32 st; u64 ask_at, born; u64 key_at, took; int asks, bad, diff; u8 said[72]; int every, ear, lends; u64 lent_at, last, lend_at; u32 lent_n; int proven; } Hid;      /* ear: our own driver fetches its reports (xhci.c), its number there and 1 more; lends: how often that brought nothing */      /* proto: which reports it says it sends, 0 the simple ones, 1 its own, -1 no answer. big: how long each of its own is, in bytes. kind: keys, movements, or both in one part. boot: it knows the simple report. typed: somebody typed on it. dev: the same for all parts of one device */ enum { MOST = ON_USB, AIR = ON_AIR };      /* the last AIR ones are on Bluetooth */
static u32 short_, taps_; static u64 down_at_; static Hid hid[MOST + AIR]; static int off_, repeat_, held; static u64 repeat_at; static EFI_EVENT rep; extern int kbd_caps;
void kbd_feed(int b); int kbd_ready(void); void mouse_input(int dx, int dy, int wheel, int b);
int usb_ctl(Io *u, int type, int req, int val, int idx, void *d, int len) { Req r; u32 st = 0; r.Type = type; r.Req = req; r.Value = val; r.Index = idx; r.Len = len; return !EFI_ERR(u->Control(u, &r, !len ? 2 : type & 0x80 ? 0 : 1, 300, d, len, &st)); }
#define ctl usb_ctl

/* ---- keyboards: HID's numbers for keys (HID Usage Tables, 10) -> scan codes of set 1; 100 and more: with E0 in front ---- */
static const u8 code[] = { 0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,
    0x1C, 1, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,
    0xB7, 0x46, 0, 0xD2, 0xC7, 0xC9, 0xD3, 0xCF, 0xD1, 0xCD, 0xCB, 0xD0, 0xC8, 0x45, 0xB5, 0x37, 0x4A, 0x4E, 0x9C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53, 0x56, 0xDD };
static const u8 mods[] = { 0x1D, 0x2A, 0x38, 0xDB, 0x9D, 0x36, 0xB8, 0xDC };
static int code_of(int k) { return k < (int)sizeof code ? code[k] : k == 0x7F ? 0xA0 : k == 0x80 ? 0xB0 : k == 0x81 ? 0xAE : 0; }
static void send(int c, int up) { if (!c) return; if (c & 0x80) kbd_feed(0xE0); kbd_feed((c & 0x7f) | (up ? 0x80 : 0)); }
enum { LONG = 20000 }; static const char *const mod_name[] = { "Ctrl", "Shift", "Alt", "Start", "right Ctrl", "right Shift", "AltGr", "right Start" };
/* a mouse or the receiver of a game controller may be a keyboard too, and hold a Shift key for ever that nobody can see. After 20 seconds that no longer counts, as soon as somebody types on another keyboard */
static void others(Hid *d) { int k, i; for (k = 0; k < MOST + AIR; k++) { Hid *e = &hid[k]; if (e == d || !e->was[0] || !(k < MOST ? e->u != 0 : e->kind) || ticks_ms() - e->mod_at < LONG) continue; for (i = 0; i < 8; i++) if (e->was[0] >> i & 1) send(mods[i], 1); e->ign |= e->was[0]; e->was[0] = 0; } }
/* a keyboard with two parts may say the same key on both of them: it is pressed once, and let go when the last one says so */
static int twin(Hid *d, int m, int k) { int i; for (i = 0; i < MOST; i++) { Hid *e = &hid[i]; if (e != d && e->u && e->dev == d->dev && !e->off && e->kind & KEYS && (m < 0 ? memchr(e->was + 2, k, 6) != 0 : e->was[0] >> m & 1)) return 1; } return 0; }
static void keys(Hid *d, const u8 *in) {
    int i, j; u8 r[8]; if (in[2] == 1) return;                               /* too many at once: it does not know which */
    memcpy(r, in, 8); d->ign &= r[0]; r[0] &= ~d->ign; if (r[0] != d->was[0]) d->mod_at = ticks_ms(), d->told = 0; for (i = 2; i < 8; i++) if (r[i] > 3 && !memchr(d->was + 2, r[i], 6)) { if (r[i] < 0x39) d->typed = 1; others(d); break; }
    for (i = 0; i < 8; i++) if ((d->was[0] ^ r[0]) >> i & 1 && !twin(d, i, 0)) send(mods[i], !(r[0] >> i & 1));
    for (i = 2; i < 8; i++) { for (j = 2; j < 8 && r[j] != d->was[i]; j++); if (d->was[i] > 3 && j == 8 && !twin(d, -1, d->was[i])) { send(code_of(d->was[i]), 1); taps_++; if (ticks_ms() - down_at_ < 30) short_++; if (held == d->was[i]) held = 0; } }
    for (i = 2; i < 8; i++) { for (j = 2; j < 8 && d->was[j] != r[i]; j++); if (r[i] > 3 && j == 8 && !twin(d, -1, r[i])) { send(code_of(r[i]), 0); held = r[i]; down_at_ = ticks_ms(); repeat_at = ticks_ms() + 280; } }
    memcpy(d->was, r, 8);
}
/* a key that is held comes again; USB keyboards leave that to us */
static u64 beat_, gap_; static u32 gaps_;
/* does the firmware get to ask the keyboard often enough? It does so by the same clock as this one, every 10 ms. And how many keys were down for less than 30 ms: such a tap is the first thing that gets lost */
void usb_beat(char *o, int n) { snprintf(o, n, "the clock that the keyboard is asked by stood still for %d ms at most, %u times more than 40 ms; %u keys, %u of them down for less than 30 ms", (int)gap_, gaps_, taps_, short_); gap_ = 0; gaps_ = taps_ = short_ = 0; }
static void again(EFI_EVENT e, void *ctx) { int c; u64 t = ticks_ms(); if (beat_ && t - beat_ > gap_) gap_ = t - beat_; if (beat_ && t - beat_ > 40) gaps_++; beat_ = t; if (!held || ticks_ms() < repeat_at) return; repeat_at = ticks_ms() + 33; c = code_of(held); if (c && c != 0x3A && c != 0x45 && c != 0xB7) send(c, 0); }

/* ---- mice: where in the report the movement is (HID 1.11, 6.2.2) ---- */
static int value(const Bits *f, const u8 *r, int n) { int i, v = 0; for (i = 0; i < f->size && i < 32; i++) { int b = f->off + i; if (b >> 3 >= n) return 0; v |= (r[b >> 3] >> (b & 7) & 1) << i; } if (f->sign && f->size && f->size < 32 && v >> (f->size - 1) & 1) v -= 1 << f->size; return v; }
static int describe(Hid *d, const u8 *p, int n) {
    int page = 0, size = 0, count = 0, id = 0, lo = 0, i = 0, j, nu = 0, use[32], umin = 0, umax = -1, depth = 0, in = -1; static int offs[256]; memset(offs, 0, sizeof offs);
    while (i < n) {
        int b = p[i++], l = b & 3, tag = b >> 2; u32 v = 0; int s; if (l == 3) l = 4; if (b == 0xFE) { if (i < n) i += p[i] + 2; continue; } if (i + l > n) break;
        for (j = 0; j < l; j++) v |= (u32)p[i + j] << (8 * j); s = l == 1 ? (signed char)v : l == 2 ? (i16)v : (int)v; i += l;
        if (tag == 1) page = (int)v; else if (tag == 5) lo = s; else if (tag == 0x1D) size = (int)v; else if (tag == 0x21) id = (int)v & 255, d->ids = 1; else if (tag == 0x25) count = (int)v;
        else if (tag == 2) { if (nu < 32) use[nu++] = l == 4 ? (int)v : page << 16 | (int)v; } else if (tag == 6) umin = l == 4 ? (int)v : page << 16 | (int)v; else if (tag == 10) umax = l == 4 ? (int)v : page << 16 | (int)v;
        else if (tag == 0x28) { if (v == 1 && in < 0 && nu && use[0] == 0x10002) in = depth; depth++; nu = 0; umax = -1; } else if (tag == 0x30) { depth--; if (depth == in) in = -1; nu = 0; }
        else if (tag == 0x20) {
            if (size < 0 || size > 32 || count < 0 || count > 512) return 0;
            { int u0 = nu ? use[0] : umin; if (!(v & 1) && (u0 >> 16 == 7 || u0 >> 16 == 12) && d->nrun < 16) { Run *k = &d->run[d->nrun++]; k->id = id; k->off = offs[id]; k->size = size; k->count = count; k->var = v >> 1 & 1; k->lo = lo; k->n = nu > 12 ? 12 : nu; if (nu) for (j = 0; j < k->n; j++) k->use[j] = use[j]; else k->use[0] = umin, k->use[1] = umax; } }
            for (j = 0; j < count; j++) { int u = nu ? use[j < nu ? j : nu - 1] : umax >= umin && umin + j <= umax ? umin + j : 0; Bits f; f.id = id; f.off = offs[id] + j * size; f.size = size; f.sign = lo < 0; if (in < 0 || v & 1) continue;
                if (u == 0x10030 && !d->x.size && v & 4) d->x = f; else if (u == 0x10031 && !d->y.size && v & 4) d->y = f; else if (u == 0x10038 && !d->wheel.size) d->wheel = f; else if (u >= 0x90001 && u <= 0x90003 && !d->btn[u - 0x90001].size) d->btn[u - 0x90001] = f; }
            offs[id] += size * count; d->big[id] = offs[id] > 255 * 8 ? 255 : (offs[id] + 7) / 8; nu = 0; umax = -1;
        } else if (tag == 0x24 || tag == 0x2C) { if (tag == 0x24 && !d->led && (nu ? use[0] : umin) >> 16 == 8) d->led = id + 1; nu = 0; umax = -1; }
    }
    return d->x.size && d->y.size;
}
/* are there letters on it? A mouse with a few keys of its own has none */
static int letters(Hid *d) { int i, j, c, n = 0; for (i = 0; i < d->nrun; i++) { Run *k = &d->run[i]; if (k->use[0] >> 16 != 7) continue; if (k->n) { for (j = 0; j < k->n; j++) c = k->use[j] & 0xffff, n += c > 3 && c < 0x1E; } else if (k->use[1] >= k->use[0]) for (c = 4; c < 0x1E; c++) n += c >= (int)(k->use[0] & 0xffff) && c <= (int)(k->use[1] & 0xffff); } return n > 20; }
static int down_[MOST + AIR];
static void moves(Hid *d, const u8 *r, int n) {
    int id = 0, i, b = 0, all = 0; if (d->ids) { id = r[0]; r++; n--; } if (id != d->x.id && id != d->btn[0].id && id != d->wheel.id) return;
    if (d->btn[0].size && id == d->btn[0].id) { for (i = 0; i < 3; i++) if (d->btn[i].size && value(&d->btn[i], r, n)) b |= 1 << i; down_[d - hid] = b; }
    for (i = 0; i < MOST + AIR; i++) all |= down_[i];
    mouse_input(id == d->x.id ? value(&d->x, r, n) : 0, id == d->y.id ? value(&d->y, r, n) : 0, d->wheel.size && id == d->wheel.id ? value(&d->wheel, r, n) : 0, all);
}
static void pressed(Hid *d, const u8 *r, int n);
/* How often does the firmware really fetch what a device has to say? Its own clock may stand still while ours goes on. A mouse that moves always has something new, so the time between two of its reports is the answer; what
 * lasts longer than a fifth of a second is a hand that rests. In the log every half a minute while keys are typed */
static u64 got_; static u32 gotn_, gotl_[4], gotk_; static int gotmax_;
static void fetched(Hid *d) { u64 t = ticks_ms(); int g; if (d->kind & KEYS && !(d->kind & MOUSE)) { gotk_++; return; } if (!(d->kind & MOUSE)) return; g = (int)(t - got_); got_ = t; if (g > 200) return; gotn_++; gotl_[g < 12 ? 0 : g < 25 ? 1 : g < 50 ? 2 : 3]++; if (g > gotmax_) gotmax_ = g; }
static void fetch_say(u64 t) { static u64 at; static u32 keys_, sh; if (t - at < 30000) return; at = t; if (taps_ < keys_) keys_ = 0; if (short_ < sh) sh = 0; if (taps_ != keys_) klog("usb: fetched from a mouse that moves %u times: up to 11 ms after the one before %u, 24 ms %u, 49 ms %u, longer %u, at most %d ms; %u reports of keyboards, %u keys, %u of them shorter than 30 ms\n", gotn_, gotl_[0], gotl_[1], gotl_[2], gotl_[3], gotmax_, gotk_, taps_ - keys_, short_ - sh); keys_ = taps_; sh = short_; gotn_ = gotk_ = 0; gotmax_ = 0; memset(gotl_, 0, sizeof gotl_); }
/* A real Magic Keyboard (05ac:029f) is there, takes every request, and sends nothing. So with these all of their parts are listened to (SPY: one without keys), what they say about themselves is
 * in the log, and as long as nothing comes by itself they are asked which keys are down (HID 1.11, 7.2.1). first: what came at first, for the log; that is written by the main loop */
static int apple_(int vid, int pid) { return vid == 0x5AC && pid >= 0x29A && pid <= 0x29F; } static struct { int ifn, len; u8 b[20]; } first[12]; static volatile int nfirst; static int tfirst;
static void hex_(const char *what, int no, const u8 *p, int n) { char o[200]; int i, l; for (i = 0; i < n || !i; ) { for (l = 0; i < n && l < 192; i++) l += snprintf(o + l, sizeof o - l, "%02x ", p[i]); klog("usb: part %d, %s: %s\n", no, what, l ? o : "nothing"); if (!n) break; } }
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status) {
    Hid *d = ctx; if (status) d->errs++, d->st = status; if (data && !status && apple_(d->vid, d->pid) && nfirst < 12) { int k = nfirst; first[k].ifn = d->ifn; first[k].len = (int)len; memcpy(first[k].b, data, len > 20 ? 20 : len); nfirst = k + 1; } if (status || !data || !d->u) { if (status) d->broken = 1; return 0; } d->n++; d->last = ticks_ms(); fetched(d); if (d->off) return 0;      /* devices.c */
    { u64 t = BS->RaiseTPL(16); if (len && d->kind & KEYS) pressed(d, data, (int)len); if (len && d->kind & MOUSE) moves(d, data, (int)len); BS->RestoreTPL(t); } return 0;      /* the built-in keyboard does not come in between */
}

/* A keyboard is asked for the simple report, and not every one obeys: receivers of mice and game controllers in particular send their own all the same, with a number in front. Read as the simple one, that
 * number is Ctrl, Shift, Alt and Start, held for ever on every keyboard. So its description says what a report is: 0 the simple one */
static int numbered(Hid *d, const u8 *r, int n) { int l = d->big[r[0]]; return l && (d->proto == 1 || (n != 8 && l == n - 1)); }
static void air_keys(Hid *d, int id, const u8 *r, int n);
static void pressed(Hid *d, const u8 *r, int n) {
    if (d->ids && numbered(d, r, n)) { d->own |= !d->own; air_keys(d, r[0], r + 1, n - 1); return; }
    if (!d->ids && d->proto == 1 && d->nrun) { air_keys(d, 0, r, n); return; }
    if (d->boot && (n == 8 || (n > 8 && (!d->ids || (!d->proto && !r[1]))))) keys(d, r);      /* what has a number that is not in the description is nobody's key */
}

/* ---- plugged in and out ---- */
int xhci_ear(EFI_HANDLE h, int port, int addr, int max, void (*fn)(void *, const u8 *, int n, int bad), void *ctx, const char **why); void xhci_unear(int i, void *ctx, int gone), xhci_ears(void), xhci_poll(void); EFI_HANDLE usbport_ctl(Part *p);
static void let_up(Hid *d) { static const u8 none[8]; if (d->kind & KEYS) { int k; u64 t = BS->RaiseTPL(16); keys(d, none); held = 0; for (k = 0; k < 4; k++) if (d->media[k]) send(code_of(d->media[k]), 1); memset(d->media, 0, 4); memset(d->part, 0, sizeof d->part); BS->RestoreTPL(t); } if (down_[d - hid]) { int i, all = 0; down_[d - hid] = 0; for (i = 0; i < MOST + AIR; i++) all |= down_[i]; mouse_input(0, 0, 0, all); } }

/* for devices.c: number i of those on USB; and the switch for it */
static Hid *nth(int i) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind != SPY && !i--) return &hid[k]; return 0; }
int usbhid_at(int i, EFI_HANDLE *h, int *vid, int *pid, int *mouse) { Hid *d = nth(i); if (!d) return 0; *h = d->h; *vid = d->vid; *pid = d->pid; *mouse = d->kind != KEYS; return 1; }
int usbhid_typed(int i) { Hid *d = nth(i); return d && d->typed; }
void usbhid_off(int i, int off) { Hid *d = nth(i); if (!d || d->off == off) return; if (off) let_up(d); d->off = off; }

/* ---- the same on Bluetooth (bluetooth.c): keys are found by the description too, for there is no simple report on every one of them ---- */
static int usage(const Run *k, int i) { return k->n ? (int)k->use[i < k->n ? i : k->n - 1] : (int)(k->use[0] + i) <= (int)k->use[1] ? (int)k->use[0] + i : 0; }
static void air_keys(Hid *d, int id, const u8 *r, int n) {
    u8 b[8], m[4]; int i, j, c = 2, nm = 0, any = 0, cons = 0, p; memset(b, 0, 8); memset(m, 0, 4);
    for (i = 0; i < d->nrun; i++) { Run *k = &d->run[i]; if (k->id != id) continue; for (j = 0; j < k->count; j++) { Bits f; int v, u; f.off = k->off + j * k->size; f.size = k->size; f.sign = 0; v = value(&f, r, n); if (!v) continue; u = k->var ? usage(k, j) : v - k->lo < 0 ? 0 : usage(k, v - k->lo); if (!k->var && k->n && v - k->lo >= k->n) u = 0;
        if (u >> 16 == 12) { u &= 0xffff; u = u == 0xE2 ? 0x7F : u == 0xE9 ? 0x80 : u == 0xEA ? 0x81 : 0; if (u && nm < 4) m[nm++] = (u8)u; } else if (u >> 16 == 7) { u &= 0xffff; if (u >= 0xE0 && u <= 0xE7) b[0] |= 1 << (u - 0xE0); else if (u == 1) c = 9; else if (u > 3 && u < 0xE0) { if (c < 8) b[c++] = (u8)u; else c = 9; } } }
        if (k->use[0] >> 16 == 12) cons = 1; else any = 1; }
    if (cons) { for (i = 0; i < 4; i++) if (d->media[i] && !memchr(m, d->media[i], 4)) send(code_of(d->media[i]), 1); for (i = 0; i < nm; i++) if (!memchr(d->media, m[i], 4)) send(code_of(m[i]), 0); memcpy(d->media, m, 4); }
    if (!any || c > 8) return; for (p = 0; p < 4 && d->part[p].id != id + 1 && d->part[p].id; p++); if (p == 4) return; d->part[p].id = id + 1; memcpy(d->part[p].b, b, 8);      /* some spread their keys over several reports */
    memset(b, 0, 8); c = 2; for (p = 0; p < 4; p++) { b[0] |= d->part[p].b[0]; for (i = 2; i < 8; i++) if (d->part[p].b[i] && c < 8) b[c++] = d->part[p].b[i]; } keys(d, b);
}
int air_open(const u8 *map, int len, const char *name) {              /* a place for it, or -1. It is a keyboard, a mouse, or both */
    int i, k; Hid *d; for (i = MOST; i < MOST + AIR && hid[i].kind; i++); if (i == MOST + AIR) return -1; d = &hid[i]; memset(d, 0, sizeof *d); down_[i] = 0; k = describe(d, map, len) ? MOUSE : 0; if (d->nrun) k |= KEYS; if (!k) return -1; snprintf(d->name, 40, "%s", name); d->kind = k; return i;
}
void air_report(int i, int id, const u8 *r, int n) {                    /* one report, without its number in front */
    static u8 b[80]; Hid *d = &hid[i]; u64 t; if (i < MOST || !d->kind || n < 1 || n > 78) return; t = BS->RaiseTPL(16); d->n++; if (d->nrun && kbd_ready()) air_keys(d, id, r, n); if (d->kind & MOUSE) { if (d->ids) { b[0] = (u8)id; memcpy(b + 1, r, n); moves(d, b, n + 1); } else moves(d, r, n); } BS->RestoreTPL(t);
}
void air_close(int i) {
    static const u8 none[8]; Hid *d = &hid[i]; int k, all = 0; u64 t; if (i < MOST || !d->kind) return; t = BS->RaiseTPL(16); if (d->nrun && kbd_ready()) { keys(d, none); held = 0; for (k = 0; k < 4; k++) if (d->media[k]) send(code_of(d->media[k]), 1); }
    d->kind = 0; if (down_[i]) { down_[i] = 0; for (k = 0; k < MOST + AIR; k++) all |= down_[k]; mouse_input(0, 0, 0, all); } BS->RestoreTPL(t);
}
int air_kind(int i) { return hid[i].kind; } u32 air_count(int i) { return hid[i].n; }
static int air_any(void) { int i; for (i = MOST; i < MOST + AIR; i++) if (hid[i].kind) return 1; return 0; }
/* For the firmware this is a driver like its own (UEFI 2.10, 11.1: EFI_DRIVER_BINDING_PROTOCOL). So it gives a device to nobody else while we have it, and calls
 * stop() when one is unplugged, while it can still be spoken to. It never starts one by itself: usbhid_tick() looks for them */
typedef struct Bind { EFI_STATUS (*Supported)(struct Bind *, EFI_HANDLE, void *), (*Start)(struct Bind *, EFI_HANDLE, void *), (*Stop)(struct Bind *, EFI_HANDLE, u64 n, EFI_HANDLE *); u32 Version; EFI_HANDLE Image, Me; } Bind;
static EFI_STATUS not_for_us(Bind *b, EFI_HANDLE h, void *path) { return 0x8000000000000003ULL; }
static void leave(Hid *d) { EFI_GUID g = G_USBIO; let_up(d); if (d->ear) xhci_unear(d->ear - 1, d, 0), d->ear = 0; d->u->Async(d->u, d->ep, 0, 0, 0, 0, 0); d->u = 0; ((EFI_STATUS (*)(EFI_HANDLE, EFI_GUID *, EFI_HANDLE, EFI_HANDLE))BS->CloseProtocol)(d->h, &g, IH, d->h); }
void snp_gone(EFI_HANDLE h);
static EFI_STATUS stop(Bind *b, EFI_HANDLE h, u64 n, EFI_HANDLE *kids) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].h == h) { if (hid[k].ear) xhci_unear(hid[k].ear - 1, &hid[k], 1), hid[k].ear = 0; leave(&hid[k]); klog("usb: %s is gone (%s, %u reports)\n", hid[k].name, hid[k].kind & KEYS ? "keyboard" : "mouse", hid[k].n); } snp_gone(h); return 0; }
static Bind bind = { not_for_us, not_for_us, stop, 0x10 };
int driver_take(EFI_HANDLE h, EFI_GUID *g, void **x, u32 how) {         /* as a driver: 0x10, and 0x20 for nobody else at the same time. For the network card too (netdev.c) */
    static int in; EFI_GUID gb = {0x18A031AB,0xB443,0x4D1A,{0xA5,0xC0,0x0C,0x09,0x26,0x1E,0x9F,0x71}}; if (!in) { bind.Image = bind.Me = IH; if (EFI_ERR(BS->Install(&IH, &gb, 0, &bind))) return 0; in = 1; }
    return !EFI_ERR(BS->OpenProtocol(h, g, x, IH, h, how));
}
void driver_leave(EFI_HANDLE h, EFI_GUID *g) { ((EFI_STATUS (*)(EFI_HANDLE, EFI_GUID *, EFI_HANDLE, EFI_HANDLE))BS->CloseProtocol)(h, g, IH, h); }
static int ours(EFI_HANDLE h) { EFI_GUID g = G_USBIO; void *x = 0; return driver_take(h, &g, &x, 0x10); }
/* how long the description of interface no is: that stands in the description of the whole device. Asking the interface itself does not work with all of them */
static int describes(Io *u, int no) {
    static u8 b[2048]; int n, i, in = 0; if (!ctl(u, 0x80, 6, 0x200, 0, b, 9)) return 0; n = b[2] | b[3] << 8; if (n > (int)sizeof b) n = sizeof b; if (n < 9 || !ctl(u, 0x80, 6, 0x200, 0, b, n)) return 0;
    for (i = 0; i + 1 < n && b[i] >= 2; i += b[i]) { if (b[i + 1] == 4 && i + 2 < n) in = b[i + 2] == no; else if (b[i + 1] == 0x21 && in && i + 8 < n) return b[i + 7] | b[i + 8] << 8; } return 0;
}
/* 1: it is ours now. 0: not a keyboard and not a mouse. -1: something went wrong, which p->why says. dd, e and f in look() are longer than they have to be: some firmware writes past the end */
static int take(Part *p, Iface *f) {
    static u8 raw[1024]; int i, kind, len = 0, bad = 0, boot = f->Sub == 1 && f->Proto == 1; EFI_HANDLE h = p->h; Io *u = p->u; static Desc dd[16]; static End e[32]; u16 *s = 0; Hid *d; if (f->Class != 3) return 0;
    p->why = "it does not say who it is"; if (EFI_ERR(u->GetDev(u, dd))) return -1; for (i = 0; i < f->nEp; i++) { if (EFI_ERR(u->GetEp(u, (u8)i, e))) bad = 1; else if ((e->Attr & 3) == 3 && e->Addr & 0x80) break; } if (i == f->nEp) { p->why = "it does not say where its keys come from"; return bad ? -1 : 0; }
    p->why = "there are too many"; for (i = 0; i < MOST && hid[i].u; i++); if (i == MOST) return -1; d = &hid[i]; memset(d, 0, sizeof *d); down_[i] = 0; p->why = "its description cannot be read";
    if (boot) kind = KEYS; else { if ((len = describes(u, f->Num)) < 10) return -1; if (len > (int)sizeof raw) len = sizeof raw; if (!ctl(u, 0x81, 6, 0x2200, f->Num, raw, len)) return -1; kind = describe(d, raw, len) ? MOUSE : 0; if (letters(d)) kind |= KEYS; if (!kind && apple_(dd->Vid, dd->Pid)) kind = SPY; if (!kind) return 0; }
    p->why = "no keys can be passed on"; if (kind & KEYS && !kbd_ready()) return -1;
    /* the firmware's driver has to let go of it. Its answer is not enough: some say yes and go on */
    p->why = "the firmware keeps it"; BS->DisconnectController(h, 0, 0); if (!ours(h)) return -1;
    if (boot && (len = describes(u, f->Num)) >= 10) { if (len > (int)sizeof raw) len = sizeof raw; if (ctl(u, 0x81, 6, 0x2200, f->Num, raw, len)) describe(d, raw, len); }
    d->proto = boot ? -1 : 1; d->boot = boot; d->dev = p->dev; d->h = h; d->kind = kind; d->ep = e->Addr; d->ifn = f->Num; d->vid = dd->Vid; d->pid = dd->Pid; d->lit = -1; strcpy(d->name, kind & KEYS ? "keyboard" : "mouse");
    if (dd->iProd && !EFI_ERR(u->GetStr(u, 0x409, dd->iProd, &s)) && s) { for (i = 0; s[i] && i < 39; i++) d->name[i] = s[i] < 127 && s[i] > 31 ? (char)s[i] : '?'; d->name[i] = 0; BS->FreePool(s); }
    /* Apple's Magic Keyboards say that they know the simple report, and not one came from a real one (05ac:029f) after it was asked for. Linux never asks for it, and there they work: so they stay with their own, which their description explains */
    { int apple = boot && d->vid == 0x5AC && d->nrun && letters(d) && !strncmp(d->name, "Magic Keyboard", 14); if (apple) { int a = ctl(u, 0x21, 11, 1, f->Num, 0, 0); static u8 pr[64]; pr[0] = 9; ctl(u, 0x21, 10, 0, f->Num, 0, 0); i = ctl(u, 0xA1, 3, 0, f->Num, pr, 1); d->proto = 1; klog("usb: %s: its own reports are asked for: %s, it says %d; %d kinds of keys, %s numbers, report 1 is %d bytes, place %02x, every %d\n", d->name, a ? "yes" : "refused", i ? pr[0] : -1, d->nrun, d->ids ? "with" : "without", d->big[d->ids ? 1 : 0], d->ep, e->Interval); }
    else { if (f->Sub == 1) ctl(u, 0x21, 11, boot ? 0 : 1, f->Num, 0, 0); if (kind & KEYS) { static u8 now_[64]; ctl(u, 0x21, 10, 0, f->Num, 0, 0); now_[0] = 9; if (boot && ctl(u, 0xA1, 3, 0, f->Num, now_, 1) && now_[0] < 2) d->proto = now_[0]; } } }      /* the simple report for keys, the full one for mice; only when something changes */
    if (apple_(d->vid, d->pid)) { static u8 c[256]; int n = 0; if (boot && ctl(u, 0x80, 6, 0x200, 0, c, 9)) { n = c[2] | c[3] << 8; if (n > 256) n = 256; if (ctl(u, 0x80, 6, 0x200, 0, c, n)) hex_("the whole device", f->Num, c, n); klog("usb: it has %d configurations, release %04x\n", dd->nCfg, dd->Rel); } hex_("its reports", f->Num, raw, len); d->born = ticks_ms(); nfirst = tfirst = 0; }
    d->u = u; d->most = i = e->MaxLo | (e->MaxHi & 7) << 8; d->every = e->Interval < 1 ? 8 : e->Interval > 16 ? 16 : e->Interval; if (e->MaxHi & 0x18) d->lends = 9; if (EFI_ERR(u->Async(u, d->ep, 1, d->every, i, heard, d))) { leave(d); p->why = "it cannot be listened to"; return -1; }
    klog("usb: %s %04x:%04x (%s)%s\n", kind & KEYS ? "keyboard" : kind == SPY ? "another part of a keyboard" : "mouse", d->vid, d->pid, d->name, kind == (KEYS | MOUSE) ? ", with a mouse in it" : ""); return 1;
}

/* ---- every part of every device. A new device may get the handle of one that has just gone, so the firmware is asked which ones are new (UEFI 2.10, 7.3.5: RegisterProtocolNotify) ---- */
static Hid *of(EFI_HANDLE h) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].h == h) return &hid[k]; return 0; }
int hid_works(u64 dev) { int k, r = 0; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].dev == dev) r |= (hid[k].n != 0) | hid[k].typed << 1; return r; }
void hid_leave(u64 dev) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].dev == dev) leave(&hid[k]); }
/* how many keyboards there are. The keyboard part of a mouse's receiver only counts once somebody typed on it */
int kbd_own(void); int hid_keys(void) { int k, j, n = kbd_own(); for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind & KEYS && !hid[k].off) { for (j = 0; j < MOST && !(hid[j].u && hid[j].dev == hid[k].dev && hid[j].kind & MOUSE); j++); n += hid[k].typed || j == MOST; } for (; k < MOST + AIR; k++) n += hid[k].kind & KEYS; return n; }
/* resets a device that has nothing but keys and the like, when nothing of it works; the firmware gives it its number again */
static void anew(Part *p, const char *what) {
    int i; EFI_STATUS r; u64 t = ticks_ms(); for (i = 0; i < nparts; i++) if (part[i].dev == p->dev && part[i].cls != 3) return; if (hid_works(p->dev) || !p->u->Reset || !mapped((u64)p->u->Reset)) return; hid_leave(p->dev); r = p->u->Reset(p->u);
    klog("usb: %04x:%04x %s, so it is reset: %s, %d ms\n", p->vid, p->pid, what, EFI_ERR(r) ? "refused" : "done", (int)(ticks_ms() - t)); for (i = 0; i < nparts; i++) if (part[i].dev == p->dev) part[i].next = 0;
}
static void whose(Part *p) { static Iface f[32]; static Desc dd[16]; if (EFI_ERR(p->u->GetIf(p->u, f))) return; p->known = 1; p->num = f->Num; p->cls = f->Class; p->sub = f->Sub; p->proto = f->Proto; if (!EFI_ERR(p->u->GetDev(p->u, dd))) p->vid = dd->Vid, p->pid = dd->Pid;
    if (f->Class == 1 && f->Sub == 1) { static u8 c[1024]; int n; if (ctl(p->u, 0x80, 6, 0x200, 0, c, 9) && (n = c[2] | c[3] << 8) >= 9) { if (n > (int)sizeof c) n = sizeof c; if (ctl(p->u, 0x80, 6, 0x200, 0, c, n)) klog("usb: %04x:%04x is for sound, %d bytes say how:\n", p->vid, p->pid, n), hex_("sound", f->Num, c, n); } } }      /* for a driver to come: which formats a microphone has */
int usb_born;                                                           /* how many parts there have been: hardware.c looks at them again when it changes */
static void look(u64 t) {
    EFI_GUID g = G_USBIO; EFI_HANDLE *h = 0, came[64]; u64 n = 0, i, tpl; int k, j, nc = 0, added = 0; Hid *d; static EFI_EVENT ev; static void *reg; static Desc dd[16];
    if (!ev && (EFI_ERR(BS->CreateEvent(0, 0, 0, 0, &ev)) || EFI_ERR(((EFI_STATUS (*)(EFI_GUID *, EFI_EVENT, void **))BS->RegisterProtocolNotify)(&g, ev, &reg)))) reg = 0;
    tpl = BS->RaiseTPL(8); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) n = 0, h = 0; if (reg) for (; nc < 64; nc++) { u64 z = sizeof(EFI_HANDLE); if (EFI_ERR(((EFI_STATUS (*)(int, EFI_GUID *, void *, u64 *, EFI_HANDLE *))BS->LocateHandle)(1, 0, reg, &z, &came[nc]))) break; } BS->RestoreTPL(tpl);
    for (k = 0; k < nparts; k++) {
        Part *p = &part[k]; int there, fresh; for (i = 0; i < n && h[i] != p->h; i++); there = i < n && proto(p->h, g) == p->u; for (j = 0; j < nc && came[j] != p->h; j++); fresh = j < nc; d = of(p->h);
        if (there && !fresh && d && !EFI_ERR(p->u->GetDev(p->u, dd)) && (dd->Vid != d->vid || dd->Pid != d->pid)) fresh = 1; if (there && !fresh) continue;
        if (d) { klog("usb: %s is %s\n", d->name, there ? "another one now, at the same place" : "gone, and nobody said so"); if (there) leave(d); else let_up(d), d->u = 0; } part[k--] = part[--nparts];
    }
    for (i = 0; i < n; i++) { Part *p; void *u; for (k = 0; k < nparts && part[k].h != h[i]; k++); if (k < nparts || nparts == PARTS || !(u = proto(h[i], g))) continue; p = &part[nparts++]; memset(p, 0, sizeof *p); p->h = h[i]; p->u = u; p->born = t; usbport_place(p); whose(p); added = 1; usb_born++; }
    if (h) BS->FreePool(h);
    if (added) for (k = 0; k < nparts; k++) if (part[k].born == t) { char m[160]; int l = 0; m[0] = 0; for (j = 0; j < k && !(part[j].dev == part[k].dev && part[j].born == t); j++); if (j < k) continue; for (j = k; j < nparts && l < 140; j++) if (part[j].dev == part[k].dev) l += snprintf(m + l, sizeof m - l, " %02x/%02x/%02x", part[j].cls, part[j].sub, part[j].proto); usbport_where(&part[k], m + l, sizeof m - l); klog("usb: the firmware has %04x:%04x,%s\n", part[k].vid, part[k].pid, m); }
    for (k = 0; k < nparts; k++) {
        static Iface f[32]; Part *p = &part[k]; int r, most; if (p->state || t < p->next || of(p->h)) continue; p->why = "the firmware does not say what it is"; if (EFI_ERR(p->u->GetIf(p->u, f))) r = -1; else { if (!p->known) whose(p); r = take(p, f); } most = p->sub == 1 && p->proto == 1 ? 7 : 3;
        if (r > 0) { p->tries = 0; continue; } if (!r) { p->state = 1; if (p->cls == 3) klog("usb: part %d of %04x:%04x is neither a keyboard nor a mouse\n", p->num, p->vid, p->pid); continue; }
        p->tries++; p->next = ticks_ms() + (p->tries < 5 ? 1000 << p->tries : 30000); if (p->tries < 4 || p->tries == most) klog("usb: part %d of %04x:%04x (%02x/%02x/%02x): %s%s\n", p->num, p->vid, p->pid, p->cls, p->sub, p->proto, p->why, p->tries < most ? ", once more" : ", given up"); if (p->tries == 3 || p->tries == 5) { if (most == 7) anew(p, p->why); }
        if (p->tries >= most) { p->state = 1; if (p->cls == 3) BS->ConnectController(p->h, 0, 0, 1); }
    }
}

/* Once, behind the splash screen. A firmware that never comes back from it would keep the PC from starting: so there is a note on the disk meanwhile, and the start after that leaves it out */
static int ctls = -1, woke; static const char TRY[] = "/system/usb.try"; int usb_wake(int *ms);
static void wake(void) {
    if (exists(TRY)) { klog("usb: the last start stopped while the USB ports were started, so they are left alone (keyboard usb own: once more)\n"); ctls = -2; return; }
    if (!sys.readonly) write_file(TRY, "1\n", 2); ctls = usb_wake(&woke); if (!sys.readonly) remove_path(TRY); klog("usb: %d controllers, %d ms\n", ctls, woke);
}
/* the firmware's word for it was not enough, or somebody wants it (the power window, keyboard usb again): everything that nobody typed on is taken up anew */
void usbhid_again(void) { int k; if (off_ || sys.installer || sys.safemode) return; if (ctls < 0) remove_path(TRY), wake(); for (k = 0; k < nparts; k++) part[k].state = part[k].tries = part[k].stumbles = 0, part[k].next = 0; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind & KEYS && !hid[k].typed) leave(&hid[k]); usbport_again(); }
/* the one that sends nothing by itself: every 30 ms, and when nobody types on it for five minutes, twice a second. Three refusals, and it is left alone */
static void apple_ask(Hid *d, u64 t) {
    static u8 b[72]; int i, n, late = t - d->born > 300000 && !d->diff; u64 tpl; if (d->bad >= 3 || d->n || d->off || t - d->born < 3000 || t - d->ask_at < (late ? 500 : t - d->key_at < 10000 ? 8 : 30)) return; d->ask_at = t; n = d->big[1] + 1; if (!d->ids || n < 8 || n > 64) { d->bad = 3; return; }
    if (!d->asks++) { u8 a[2] = { 9, 9 }, c[2] = { 9, 9 }, g[1] = { 99 }; int x = ctl(d->u, 0x82, 0, 0, d->ep, a, 2), y = ctl(d->u, 0x80, 0, 0, 0, c, 2), z = ctl(d->u, 0x80, 8, 0, 0, g, 1); klog("usb: %s has sent nothing for 3 s: place %02x with %d bytes says %d (%d), the device %d (%d), configuration %d (%d), %d errors, the last %x. It is asked from now on\n", d->name, d->ep, d->most, a[0], x, c[0], y, g[0], z, d->errs, d->st); }
    memset(b, 0, sizeof b); tpl = ticks_us(); i = ctl(d->u, 0xA1, 1, 0x101, d->ifn, b, n); d->took += ticks_us() - tpl; if (d->asks == 1000) klog("usb: %s: a question for its keys takes %d us\n", d->name, (int)(d->took / 1000)); if (!i) { if (++d->bad == 3) klog("usb: %s does not answer when it is asked for its keys\n", d->name); return; } d->bad = 0; if (d->asks == 1) hex_("asked for its keys", d->ifn, b, n), memcpy(d->said, b, n);
    if (d->asks > 1 && memcmp(b, d->said, n)) { d->key_at = t; if (d->diff++ < 8) hex_("other keys", d->ifn, b, n); memcpy(d->said, b, n); if (b[0] != 1) { for (i = n - 1; i; i--) b[i] = b[i - 1]; b[0] = 1; } tpl = BS->RaiseTPL(16); pressed(d, b, n); BS->RestoreTPL(tpl); } 
}
/* ---- fetched by our own driver ("keyboard usb fast on") ----
 * A device goes over only while somebody uses it and holds nothing down, and has to be heard again within ten seconds, or the firmware asks it again: so nobody is left without keys. Three times in vain, and it stays with the firmware, but not one that was heard before: that one only lay still.
 * The note on the disk says "trying" from before the first one goes over until something was heard that way. A start that finds it so leaves everything with the firmware */
static int fast_ = -1, proved_; static const char FAST[] = "/system/usbfast.cfg"; static void note_(const char *w) { if (!sys.readonly) write_file(FAST, w, strlen(w)); }
static void ear_heard(void *ctx, const u8 *b, int n, int bad) { Hid *d = ctx; if (bad) d->broken = 1; else heard((void *)b, (u64)n, d, 0); }
static void back_(Hid *d) { if (!d->ear) return; xhci_unear(d->ear - 1, d, 0); d->ear = 0; if (EFI_ERR(d->u->Async(d->u, d->ep, 1, d->every, d->most, heard, d))) d->broken = 1; }
static void fast_tick(u64 t) {
    int k, i, j; if (fast_ < 0) { char *c = read_file(FAST, 0); fast_ = c && !strncmp(c, "on", 2); if (c && !strncmp(c, "trying", 6)) klog("usb: the last start stopped before anything was heard by our own driver, so the firmware fetches them (keyboard usb fast on: once more)\n"), note_("off"); free(c); }
    xhci_ears(); for (k = 0; k < MOST; k++) { Hid *d = &hid[k]; Part *p = 0; const char *why = 0; if (!d->u || d->broken) continue;
        if (d->ear) { if (!fast_) back_(d); else if (d->n != d->lent_n) { d->lends = 0; d->proven = 1; if (!proved_) proved_ = 1, note_("on"), klog("usb: %s is heard by our own driver\n", d->name); } else if (t - d->lent_at > 10000) { back_(d); d->lend_at = t + 5000; if (d->proven) continue; d->lends++; klog("usb: %s was not heard by our own driver, the firmware fetches it again (%d)\n", d->name, d->lends); } continue; }
        if (!fast_ || d->lends > 2 || d->off || d->kind == SPY || apple_(d->vid, d->pid) || !d->last || t - d->last > 1500 || t < d->lend_at || down_[k]) continue; for (j = 0; j < 8 && !d->was[j]; j++); if (j < 8 || held) continue;
        for (i = 0; i < nparts; i++) if (part[i].h == d->h) p = &part[i]; if (!p || !usbport_ctl(p)) continue; if (!proved_) note_("trying"); d->u->Async(d->u, d->ep, 0, 0, 0, 0, 0); d->lent_n = d->n; d->lent_at = t; i = xhci_ear(usbport_ctl(p), p->port, d->ep, d->most, ear_heard, d, &why);
        if (i >= 0) { d->ear = i + 1; continue; } d->lend_at = t + 5000; if (why) d->lends = 9, klog("usb: %s stays with the firmware: %s\n", d->name, why); if (EFI_ERR(d->u->Async(d->u, d->ep, 1, d->every, d->most, heard, d))) d->broken = 1; if (!proved_) { for (j = 0; j < MOST && !(hid[j].u && hid[j].ear); j++); if (j == MOST) note_("on"); } }
}
int usbhid_fast(int on) { int k, n = 0; if (on >= 0) { fast_ = on; proved_ = 0; note_(on ? "on" : "off"); for (k = 0; k < MOST; k++) hid[k].lends = 0, hid[k].lend_at = 0; if (!on) for (k = 0; k < MOST; k++) if (hid[k].u) back_(&hid[k]); } for (k = 0; k < MOST; k++) n += hid[k].u && hid[k].ear; return fast_ > 0 ? n + 1 : 0; }
/* from the main loop, and once before the first prompt */
void usbhid_tick(void) {
    static u64 at; u64 t = ticks_ms(); EFI_GUID g = G_USBIO; int k; static int asked; if (sys.installer || sys.safemode) return; if (!rep && air_any() && !EFI_ERR(BS->CreateEvent(0x80000200, 16, again, 0, &rep))) BS->SetTimer(rep, 1, 100000); if (!asked) { char *c = read_file("/system/usb.cfg", 0); asked = 1; if (c && strstr(c, "firmware")) off_ = 1; free(c); if (!off_) wake(); } if (off_) return;
    for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind & KEYS && hid[k].lit != (kbd_caps != 0) && proto(hid[k].h, g) == hid[k].u) { u8 l[2]; int o = hid[k].led - 1; l[0] = (u8)o; l[1] = kbd_caps ? 2 : 0; hid[k].lit = kbd_caps != 0; if (hid[k].boot && !(hid[k].vid == 0x5AC && hid[k].proto == 1 && o > 0)) ctl(hid[k].u, 0x21, 9, 0x200, hid[k].ifn, l + 1, 1); else if (o >= 0) ctl(hid[k].u, 0x21, 9, 0x200 | o, hid[k].ifn, o ? l : l + 1, o ? 2 : 1); }
    for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind & KEYS && apple_(hid[k].vid, hid[k].pid) && !hid[k].broken && proto(hid[k].h, g) == hid[k].u) apple_ask(&hid[k], t); while (tfirst < nfirst) hex_("it sends", first[tfirst].ifn, first[tfirst].b, first[tfirst].len > 20 ? 20 : first[tfirst].len), tfirst++;
    if (fast_ > 0) xhci_poll(); usbport_look(0); if (at && t - at < 1000) return; at = t; fetch_say(t); fast_tick(t); for (k = 0; k < MOST + AIR; k++) { Hid *d = &hid[k]; if (!(k < MOST ? d->u != 0 : d->kind)) continue; if (d->own == 1) { d->own = 2; if (d->boot) klog("usb: %s sends keys in its own way\n", d->name); } if (d->was[0] && !d->told && t - d->mod_at >= LONG && t > d->mod_at) { char m[80]; int j, l = 0; m[0] = 0; for (j = 0; j < 8; j++) if (d->was[0] >> j & 1) l += snprintf(m + l, sizeof m - l, "%s%s", l ? "+" : "", mod_name[j]); d->told = 1; klog("usb: %s is held for %d s on %s\n", m, LONG / 1000, d->name); } }
    for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].broken) {       /* it stumbled, or was just pulled out: from the start */
        Hid *d = &hid[k]; Io *u = d->u; Part *p; int i; for (i = 0; i < nparts && part[i].h != d->h; i++); d->broken = 0; if (proto(d->h, g) != u) continue; p = i < nparts ? &part[i] : 0; if (p) { if (d->n) p->stumbles = 0; p->stumbles++; if (p->stumbles > 8) p->next = t + 10000; if (p->stumbles == 3 || p->stumbles == 9) klog("usb: %s stumbles (%d)\n", d->name, p->stumbles); }
        leave(d); ctl(u, 2, 1, 0, d->ep, 0, 0); if (p && (p->stumbles == 3 || p->stumbles == 6)) anew(p, "stumbles again and again"); }
    look(t); usbport_look(1); if (!rep && !EFI_ERR(BS->CreateEvent(0x80000200, 16, again, 0, &rep))) BS->SetTimer(rep, 1, 100000);
}
/* own 0: the firmware's drivers get them all back */
int usbhid_own(int own) {
    int k; if (own < 0) return !off_; off_ = !own; nparts = 0; if (own) { if (ctls < 0) { remove_path(TRY); wake(); } return 1; }
    for (k = 0; k < MOST; k++) if (hid[k].u) { Hid *d = &hid[k]; leave(d); BS->ConnectController(d->h, 0, 0, 1); } return 0;
}
void usbhid_show(void) {
    int k, n = 0; for (k = 0; k < MOST; k++) if (hid[k].u) printf("%-19s" T_HI "%s" T_TEXT ", %s, %04x:%04x, %u reports%s\n", n++ ? "" : "USB", hid[k].name, hid[k].kind == (KEYS | MOUSE) ? "keyboard and mouse" : hid[k].kind == SPY ? "its other part" : hid[k].kind == KEYS ? "keyboard" : hid[k].wheel.size ? "mouse with a wheel" : "mouse", hid[k].vid, hid[k].pid, hid[k].n, hid[k].was[0] ? T_GW ", holds a key such as Shift" T_TEXT : hid[k].own ? ", in its own way" : "");
    if (off_) printf("%-19s%s\n", "USB", "the firmware's drivers (keyboard usb firmware)"); else if (!n) printf("%-19s%s\n", "USB", "no keyboard and no mouse");
    for (k = 0; k < nparts; k++) if (part[k].cls == 3 && part[k].tries) printf("%-19s%04x:%04x, part %d: " T_GW "%s" T_TEXT "%s\n", "", part[k].vid, part[k].pid, part[k].num, part[k].why, part[k].state ? "" : ", it is tried again"); { char b[300]; if (usbport_line(b, sizeof b)) printf("%-19s" T_GW "%s" T_TEXT "\n", "", b); }
    if (ctls == -2) printf("%-19s%s\n", "", "the ports are asleep: starting them stopped the PC last time"); else if (ctls >= 0) { EFI_GUID g = G_USBIO; u64 m = 0; EFI_HANDLE *h = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) m = 0; if (h) BS->FreePool(h); printf("%-19s%d controllers started in %d ms, %d devices\n", "", ctls, woke, (int)m); }
}
