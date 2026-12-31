/* Keyboards and mice on USB, at any port and also behind a hub or a dock. The firmware's driver runs the USB controller and says what is plugged in
 * (UEFI 2.10, 17.2.4: EFI_USB_IO_PROTOCOL); keys and movements are read here. The firmware's own keyboard driver only knows the American layout, no
 * Start key and no "key up", and many PCs have none for mice. Keyboards are asked for the simple report that every one of them has (HID 1.11, appendix B)
 * and become the scan codes that kbd.c knows; what a mouse sends is worked out from its own description, so wheels work.
 * What is plugged in or out is noticed within a second or two. When something here fails, the firmware gets the device back. */
#include "kernel.h"
#define G_USBIO {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}
typedef struct { u8 Type, Req; u16 Value, Index, Len; } Req; typedef struct { u8 Len, Type; u16 Usb; u8 Class, Sub, Proto, Max0; u16 Vid, Pid, Rel; u8 iMan, iProd, iSer, nCfg; } Desc;
typedef struct { u8 Len, Type, Num, Alt, nEp, Class, Sub, Proto, iName; } Iface; typedef struct { u8 Len, Type, Addr, Attr, MaxLo, MaxHi, Interval; } End;
typedef EFI_STATUS (*Heard)(void *data, u64 len, void *ctx, u32 status);
typedef struct { EFI_STATUS (*Control)(void *, Req *, int dir, u32 ms, void *data, u64 len, u32 *st); void *Bulk; EFI_STATUS (*Async)(void *, u8 ep, u8 on, u64 ms, u64 len, Heard fn, void *ctx); void *SyncInt, *Iso, *AsyncIso;
    EFI_STATUS (*GetDev)(void *, Desc *), (*GetCfg)(void *, u8 *), (*GetIf)(void *, Iface *), (*GetEp)(void *, u8 i, End *); EFI_STATUS (*GetStr)(void *, u16 lang, u8 id, u16 **s); } Io;
typedef struct { int id, off, size, sign; } Part; typedef struct { int id, off, size, count, var, lo, n; u32 use[12]; } Run;      /* Run: keys in a report: one bit for each, or numbers of those that are down */
enum { KEYS = 1, MOUSE }; typedef struct { EFI_HANDLE h; Io *u; int kind, ep, ifn, ids, vid, pid, off; volatile int broken; volatile u32 n; u8 was[8]; Part x, y, wheel, btn[5]; int lit; char name[40]; Run run[16]; int nrun; struct { int id; u8 b[8]; } part[4]; u8 media[4]; int proto; volatile int own, ign; volatile u64 mod_at; int told; u8 big[256]; } Hid;      /* proto: which reports it says it sends, 0 the simple ones, 1 its own, -1 no answer. big: how long each of its own is, in bytes */ enum { MOST = 12, AIR = 4 };      /* the last AIR ones are on Bluetooth */
static Hid hid[MOST + AIR]; static EFI_HANDLE no[24]; static int nno; static int off_, repeat_, held; static u64 repeat_at; static EFI_EVENT rep; extern int kbd_caps;      /* no: not for us */
void kbd_feed(int b); int kbd_ready(void); void mouse_input(int dx, int dy, int wheel, int b);
static int ctl(Io *u, int type, int req, int val, int idx, void *d, int len) { Req r; u32 st = 0; r.Type = type; r.Req = req; r.Value = val; r.Index = idx; r.Len = len; return !EFI_ERR(u->Control(u, &r, !len ? 2 : type & 0x80 ? 0 : 1, 300, d, len, &st)); }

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
static void keys(Hid *d, const u8 *in) {
    int i, j; u8 r[8]; if (in[2] == 1) return;                               /* too many at once: it does not know which */
    memcpy(r, in, 8); d->ign &= r[0]; r[0] &= ~d->ign; if (r[0] != d->was[0]) d->mod_at = ticks_ms(), d->told = 0; for (i = 2; i < 8; i++) if (r[i] > 3 && !memchr(d->was + 2, r[i], 6)) { others(d); break; }
    for (i = 0; i < 8; i++) if ((d->was[0] ^ r[0]) >> i & 1) send(mods[i], !(r[0] >> i & 1));
    for (i = 2; i < 8; i++) { for (j = 2; j < 8 && r[j] != d->was[i]; j++); if (d->was[i] > 3 && j == 8) { send(code_of(d->was[i]), 1); if (held == d->was[i]) held = 0; } }
    for (i = 2; i < 8; i++) { for (j = 2; j < 8 && d->was[j] != r[i]; j++); if (r[i] > 3 && j == 8) { send(code_of(r[i]), 0); held = r[i]; repeat_at = ticks_ms() + 280; } }
    memcpy(d->was, r, 8);
}
/* a key that is held comes again; USB keyboards leave that to us */
static void again(EFI_EVENT e, void *ctx) { int c; if (!held || ticks_ms() < repeat_at) return; repeat_at = ticks_ms() + 33; c = code_of(held); if (c && c != 0x3A && c != 0x45 && c != 0xB7) send(c, 0); }

/* ---- mice: where in the report the movement is (HID 1.11, 6.2.2) ---- */
static int value(const Part *f, const u8 *r, int n) { int i, v = 0; for (i = 0; i < f->size && i < 32; i++) { int b = f->off + i; if (b >> 3 >= n) return 0; v |= (r[b >> 3] >> (b & 7) & 1) << i; } if (f->sign && f->size && f->size < 32 && v >> (f->size - 1) & 1) v -= 1 << f->size; return v; }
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
            for (j = 0; j < count; j++) { int u = nu ? use[j < nu ? j : nu - 1] : umax >= umin && umin + j <= umax ? umin + j : 0; Part f; f.id = id; f.off = offs[id] + j * size; f.size = size; f.sign = lo < 0; if (in < 0 || v & 1) continue;
                if (u == 0x10030 && !d->x.size && v & 4) d->x = f; else if (u == 0x10031 && !d->y.size && v & 4) d->y = f; else if (u == 0x10038 && !d->wheel.size) d->wheel = f; else if (u >= 0x90001 && u <= 0x90003 && !d->btn[u - 0x90001].size) d->btn[u - 0x90001] = f; }
            offs[id] += size * count; d->big[id] = offs[id] > 255 * 8 ? 255 : (offs[id] + 7) / 8; nu = 0; umax = -1;
        } else if (tag == 0x24 || tag == 0x2C) nu = 0, umax = -1;
    }
    return d->x.size && d->y.size;
}
static int down_[MOST + AIR];
static void moves(Hid *d, const u8 *r, int n) {
    int id = 0, i, b = 0, all = 0; if (d->ids) { id = r[0]; r++; n--; } if (id != d->x.id && id != d->btn[0].id && id != d->wheel.id) return;
    if (d->btn[0].size && id == d->btn[0].id) { for (i = 0; i < 3; i++) if (d->btn[i].size && value(&d->btn[i], r, n)) b |= 1 << i; down_[d - hid] = b; }
    for (i = 0; i < MOST + AIR; i++) all |= down_[i];
    mouse_input(id == d->x.id ? value(&d->x, r, n) : 0, id == d->y.id ? value(&d->y, r, n) : 0, d->wheel.size && id == d->wheel.id ? value(&d->wheel, r, n) : 0, all);
}
static void pressed(Hid *d, const u8 *r, int n);
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status) {
    Hid *d = ctx; if (status || !data || !d->u) { if (status) d->broken = 1; return 0; } d->n++; if (d->off) return 0;      /* devices.c */
    { u64 t = BS->RaiseTPL(16); if (d->kind == KEYS) { if (len) pressed(d, data, (int)len); } else if (len) moves(d, data, (int)len); BS->RestoreTPL(t); } return 0;      /* the built-in keyboard does not come in between */
}

/* A keyboard is asked for the simple report, and not every one obeys: receivers of mice and game controllers in particular send their own all the same, with a number in front. Read as the simple one, that
 * number is Ctrl, Shift, Alt and Start, held for ever on every keyboard. So its description says what a report is: 0 the simple one */
static int numbered(Hid *d, const u8 *r, int n) { int l = d->big[r[0]]; return l && (d->proto == 1 || (n != 8 && l == n - 1)); }
static void air_keys(Hid *d, int id, const u8 *r, int n);
static void pressed(Hid *d, const u8 *r, int n) {
    if (d->ids && numbered(d, r, n)) { d->own |= !d->own; air_keys(d, r[0], r + 1, n - 1); return; }
    if (!d->ids && d->proto == 1 && d->nrun) { air_keys(d, 0, r, n); return; }
    if (n == 8 || (n > 8 && (!d->ids || (!d->proto && !r[1])))) keys(d, r);      /* what has a number that is not in the description is nobody's key */
}

/* ---- plugged in and out ---- */
static void let_up(Hid *d) { static const u8 none[8]; if (d->kind == KEYS) { int k; u64 t = BS->RaiseTPL(16); keys(d, none); held = 0; for (k = 0; k < 4; k++) if (d->media[k]) send(code_of(d->media[k]), 1); memset(d->media, 0, 4); memset(d->part, 0, sizeof d->part); BS->RestoreTPL(t); } else if (down_[d - hid]) { int i, all = 0; down_[d - hid] = 0; for (i = 0; i < MOST + AIR; i++) all |= down_[i]; mouse_input(0, 0, 0, all); } }

/* for devices.c: number i of those on USB; and the switch for it */
static Hid *nth(int i) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && !i--) return &hid[k]; return 0; }
int usbhid_at(int i, EFI_HANDLE *h, int *vid, int *pid, int *mouse) { Hid *d = nth(i); if (!d) return 0; *h = d->h; *vid = d->vid; *pid = d->pid; *mouse = d->kind != KEYS; return 1; }
void usbhid_off(int i, int off) { Hid *d = nth(i); if (!d || d->off == off) return; if (off) let_up(d); d->off = off; }

/* ---- the same on Bluetooth (bluetooth.c): keys are found by the description too, for there is no simple report on every one of them ---- */
static int usage(const Run *k, int i) { return k->n ? (int)k->use[i < k->n ? i : k->n - 1] : (int)(k->use[0] + i) <= (int)k->use[1] ? (int)k->use[0] + i : 0; }
static void air_keys(Hid *d, int id, const u8 *r, int n) {
    u8 b[8], m[4]; int i, j, c = 2, nm = 0, any = 0, cons = 0, p; memset(b, 0, 8); memset(m, 0, 4);
    for (i = 0; i < d->nrun; i++) { Run *k = &d->run[i]; if (k->id != id) continue; for (j = 0; j < k->count; j++) { Part f; int v, u; f.off = k->off + j * k->size; f.size = k->size; f.sign = 0; v = value(&f, r, n); if (!v) continue; u = k->var ? usage(k, j) : v - k->lo < 0 ? 0 : usage(k, v - k->lo); if (!k->var && k->n && v - k->lo >= k->n) u = 0;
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
static void leave(Hid *d) { EFI_GUID g = G_USBIO; let_up(d); d->u->Async(d->u, d->ep, 0, 0, 0, 0, 0); d->u = 0; ((EFI_STATUS (*)(EFI_HANDLE, EFI_GUID *, EFI_HANDLE, EFI_HANDLE))BS->CloseProtocol)(d->h, &g, IH, d->h); }
void snp_gone(EFI_HANDLE h);
static EFI_STATUS stop(Bind *b, EFI_HANDLE h, u64 n, EFI_HANDLE *kids) { int k; for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].h == h) { leave(&hid[k]); klog("usb: %s is gone (%s, %u reports)\n", hid[k].name, hid[k].kind == KEYS ? "keyboard" : "mouse", hid[k].n); } snp_gone(h); return 0; }
static Bind bind = { not_for_us, not_for_us, stop, 0x10 };
int driver_take(EFI_HANDLE h, EFI_GUID *g, void **x, u32 how) {         /* as a driver: 0x10, and 0x20 for nobody else at the same time. For the network card too (netdev.c) */
    static int in; EFI_GUID gb = {0x18A031AB,0xB443,0x4D1A,{0xA5,0xC0,0x0C,0x09,0x26,0x1E,0x9F,0x71}}; if (!in) { bind.Image = bind.Me = IH; if (EFI_ERR(BS->Install(&IH, &gb, 0, &bind))) return 0; in = 1; }
    return !EFI_ERR(BS->OpenProtocol(h, g, x, IH, h, how));
}
void driver_leave(EFI_HANDLE h, EFI_GUID *g) { ((EFI_STATUS (*)(EFI_HANDLE, EFI_GUID *, EFI_HANDLE, EFI_HANDLE))BS->CloseProtocol)(h, g, IH, h); }
static int ours(EFI_HANDLE h) { EFI_GUID g = G_USBIO; void *x = 0; return driver_take(h, &g, &x, 0x10); }
static void refuse(EFI_HANDLE h) { if (nno < 24) no[nno++] = h; BS->ConnectController(h, 0, 0, 1); }
/* how long the description of interface no is: that stands in the description of the whole device. Asking the interface itself does not work with all of them */
static int describes(Io *u, int no) {
    static u8 b[2048]; int n, i, in = 0; if (!ctl(u, 0x80, 6, 0x200, 0, b, 9)) return 0; n = b[2] | b[3] << 8; if (n > (int)sizeof b) n = sizeof b; if (n < 9 || !ctl(u, 0x80, 6, 0x200, 0, b, n)) return 0;
    for (i = 0; i + 1 < n && b[i] >= 2; i += b[i]) { if (b[i + 1] == 4 && i + 2 < n) in = b[i + 2] == no; else if (b[i + 1] == 0x21 && in && i + 8 < n) return b[i + 7] | b[i + 8] << 8; } return 0;
}
/* dd, e and f in usbhid_tick() are longer than they have to be: some firmware writes past the end */
static int take(EFI_HANDLE h, Io *u, Iface *f) {
    static u8 raw[1024]; int i, kind, len = 0; static Desc dd[16]; static End e[32]; u16 *s = 0; Hid *d; for (i = 0; i < MOST && hid[i].u; i++); if (i == MOST) return 0; d = &hid[i]; memset(d, 0, sizeof *d); down_[i] = 0;
    if (f->Class != 3 || EFI_ERR(u->GetDev(u, dd))) return 0; for (i = 0; i < f->nEp; i++) if (!EFI_ERR(u->GetEp(u, (u8)i, e)) && (e->Attr & 3) == 3 && e->Addr & 0x80) break; if (i == f->nEp) return 0;
    if (f->Sub == 1 && f->Proto == 1) kind = KEYS; else { if ((len = describes(u, f->Num)) < 10) return 0; if (len > (int)sizeof raw) len = sizeof raw; if (!ctl(u, 0x81, 6, 0x2200, f->Num, raw, len) || !describe(d, raw, len)) return 0; kind = MOUSE; }
    if (kind == KEYS && !kbd_ready()) return 0;
    /* the firmware's driver has to let go of it. Its answer is not enough: some say yes and go on */
    BS->DisconnectController(h, 0, 0); if (!ours(h)) { klog("usb: the firmware keeps %04x:%04x\n", dd->Vid, dd->Pid); refuse(h); return 1; }
    if (kind == KEYS && (len = describes(u, f->Num)) >= 10) { if (len > (int)sizeof raw) len = sizeof raw; if (ctl(u, 0x81, 6, 0x2200, f->Num, raw, len)) describe(d, raw, len); }
    d->proto = -1; d->h = h; d->kind = kind; d->ep = e->Addr; d->ifn = f->Num; d->vid = dd->Vid; d->pid = dd->Pid; d->lit = -1; strcpy(d->name, kind == KEYS ? "keyboard" : "mouse");
    if (dd->iProd && !EFI_ERR(u->GetStr(u, 0x409, dd->iProd, &s)) && s) { for (i = 0; s[i] && i < 39; i++) d->name[i] = s[i] < 127 && s[i] > 31 ? (char)s[i] : '?'; d->name[i] = 0; BS->FreePool(s); }
    if (f->Sub == 1) ctl(u, 0x21, 11, kind == KEYS ? 0 : 1, f->Num, 0, 0); if (kind == KEYS) { static u8 now_[64]; ctl(u, 0x21, 10, 0, f->Num, 0, 0); now_[0] = 9; if (ctl(u, 0xA1, 3, 0, f->Num, now_, 1) && now_[0] < 2) d->proto = now_[0]; }      /* the simple report for keys, the full one for mice; only when something changes */
    d->u = u; i = e->MaxLo | (e->MaxHi & 7) << 8; if (EFI_ERR(u->Async(u, d->ep, 1, e->Interval < 1 ? 8 : e->Interval > 16 ? 16 : e->Interval, i, heard, d))) { leave(d); klog("usb: %s does not start\n", d->name); refuse(h); return 1; }
    klog("usb: %s %04x:%04x (%s)\n", kind == KEYS ? "keyboard" : "mouse", d->vid, d->pid, d->name); return 1;
}
/* Once, behind the splash screen. A firmware that never comes back from it would keep the PC from starting: so there is a note on the disk meanwhile, and the start after that leaves it out */
static int ctls = -1, woke; static const char TRY[] = "/system/usb.try"; int usb_wake(int *ms);
static void wake(void) {
    if (exists(TRY)) { klog("usb: the last start stopped while the USB ports were started, so they are left alone (keyboard usb own: once more)\n"); ctls = -2; return; }
    if (!sys.readonly) write_file(TRY, "1\n", 2); ctls = usb_wake(&woke); if (!sys.readonly) remove_path(TRY); klog("usb: %d controllers, %d ms\n", ctls, woke);
}
/* from the main loop, and once before the first prompt */
void usbhid_tick(void) {
    static u64 at; u64 t = ticks_ms(), n = 0, i; EFI_HANDLE *h; EFI_GUID g = G_USBIO; int k; static int asked; if (sys.installer || sys.safemode) return; if (!rep && air_any() && !EFI_ERR(BS->CreateEvent(0x80000200, 16, again, 0, &rep))) BS->SetTimer(rep, 1, 100000); if (!asked) { char *c = read_file("/system/usb.cfg", 0); asked = 1; if (c && strstr(c, "firmware")) off_ = 1; free(c); if (!off_) wake(); } if (off_) return;
    for (k = 0; k < MOST; k++) if (hid[k].u && hid[k].kind == KEYS && hid[k].lit != (kbd_caps != 0) && proto(hid[k].h, g) == hid[k].u) { u8 l = kbd_caps ? 2 : 0; hid[k].lit = kbd_caps != 0; ctl(hid[k].u, 0x21, 9, 0x200, hid[k].ifn, &l, 1); }
    if (at && t - at < 1000) return; at = t; for (k = 0; k < MOST + AIR; k++) { Hid *d = &hid[k]; if (!(k < MOST ? d->u != 0 : d->kind)) continue; if (d->own == 1) d->own = 2, klog("usb: %s sends keys in its own way\n", d->name); if (d->was[0] && !d->told && t - d->mod_at >= LONG && t > d->mod_at) { char m[80]; int j, l = 0; m[0] = 0; for (j = 0; j < 8; j++) if (d->was[0] >> j & 1) l += snprintf(m + l, sizeof m - l, "%s%s", l ? "+" : "", mod_name[j]); d->told = 1; klog("usb: %s is held for %d s on %s\n", m, LONG / 1000, d->name); } }
    if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) n = 0, h = 0;
    for (k = 0; k < MOST; k++) if (hid[k].u) { Hid *d = &hid[k]; for (i = 0; i < n && h[i] != d->h; i++); if (i == n || proto(h[i], g) != d->u) { let_up(d); d->u = 0; } else if (d->broken) { Io *u = d->u; d->broken = 0; leave(d); ctl(u, 2, 1, 0, d->ep, 0, 0); } }      /* it stumbled: from the start */
    for (k = 0; k < nno; k++) { for (i = 0; i < n && h[i] != no[k]; i++); if (i == n) no[k--] = no[--nno]; }
    for (i = 0; i < n; i++) { Io *u; static Iface f[32]; for (k = 0; k < MOST && !(hid[k].u && hid[k].h == h[i]); k++); if (k < MOST) continue; for (k = 0; k < nno && no[k] != h[i]; k++); if (k < nno || !(u = proto(h[i], g)) || EFI_ERR(u->GetIf(u, f))) continue; if (!take(h[i], u, f) && nno < 24) no[nno++] = h[i]; }
    if (h) BS->FreePool(h); if (!rep && !EFI_ERR(BS->CreateEvent(0x80000200, 16, again, 0, &rep))) BS->SetTimer(rep, 1, 100000);
}
/* own 0: the firmware's drivers get them all back */
int usbhid_own(int own) {
    int k; if (own < 0) return !off_; off_ = !own; nno = 0; if (own) { if (ctls < 0) { remove_path(TRY); wake(); } return 1; }
    for (k = 0; k < MOST; k++) if (hid[k].u) { Hid *d = &hid[k]; leave(d); BS->ConnectController(d->h, 0, 0, 1); } return 0;
}
void usbhid_show(void) {
    int k, n = 0; for (k = 0; k < MOST; k++) if (hid[k].u) printf("%-19s" T_HI "%s" T_TEXT ", %s, %04x:%04x, %u reports%s\n", n++ ? "" : "USB", hid[k].name, hid[k].kind == KEYS ? "keyboard" : hid[k].wheel.size ? "mouse with a wheel" : "mouse", hid[k].vid, hid[k].pid, hid[k].n, hid[k].was[0] ? T_GW ", holds a key such as Shift" T_TEXT : hid[k].own ? ", in its own way" : "");
    if (off_) printf("%-19s%s\n", "USB", "the firmware's drivers (keyboard usb firmware)"); else if (!n) printf("%-19s%s\n", "USB", "no keyboard and no mouse");
    if (ctls == -2) printf("%-19s%s\n", "", "the ports are asleep: starting them stopped the PC last time"); else if (ctls >= 0) { EFI_GUID g = G_USBIO; u64 m = 0; EFI_HANDLE *h = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) m = 0; if (h) BS->FreePool(h); printf("%-19s%d controllers started in %d ms, %d devices\n", "", ctls, woke, (int)m); }
}
