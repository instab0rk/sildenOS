/* The way to a Bluetooth chip: it is a USB device, inside the laptop or a stick at a port (Bluetooth Core 5.4, volume 4, part B). The firmware's driver for the USB controller does the work
 * (UEFI 2.10, 17.1: EFI_USB2_HC_PROTOCOL), beside everything else that hangs there. Some PCs leave the chip out: then our own driver looks for it (xhci.c).
 * MediaTek's chips (MT7921, MT7922) come without a program of their own; loading it: Linux, drivers/bluetooth/btmtk.c (ISC licence). Test, with a chip made of Python: tests/vm/bluetooth.py */
#include "kernel.h"
#include "fiber.h"
int xhci_find(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy), xhci_ctl(int who, int type, int req, int val, int idx, void *d, int len, int ms), xhci_out(int who, const u8 *d, int n, int ms), xhci_pipes(int who, const int *addr, const int *max, int every), xhci_hear(int who, int i, void (*fn)(const u8 *, int n, int bad)); void xhci_close(int who); int xhci_there(int who);
typedef struct { u8 Type, Req; u16 Value, Index, Len; } Req; typedef EFI_STATUS (*Heard)(void *data, u64 len, void *ctx, u32 status);
typedef struct Hc { EFI_STATUS (*Can)(struct Hc *, u8 *speed, u8 *ports, u8 *wide); void *Reset, *GetState, *SetState;
    EFI_STATUS (*Control)(struct Hc *, u8 addr, u8 speed, u64 max, Req *, int dir, void *data, u64 *len, u64 ms, void *tt, u32 *res);
    EFI_STATUS (*Bulk)(struct Hc *, u8 addr, u8 ep, u8 speed, u64 max, u8 nbuf, void **data, u64 *len, u8 *toggle, u64 ms, void *tt, u32 *res);
    EFI_STATUS (*Async)(struct Hc *, u8 addr, u8 ep, u8 speed, u64 max, u8 on, u8 *toggle, u64 every, u64 len, void *tt, Heard fn, void *ctx); void *SyncInt, *Iso, *AsyncIso;
    EFI_STATUS (*Port)(struct Hc *, u8 port, u16 *st), (*Set)(struct Hc *, u8 port, int what), (*Clear)(struct Hc *, u8 port, int what); } Hc;
#define G_HC {0x3e745226,0x9818,0x45b6,{0xa2,0xac,0xd7,0xcd,0x0e,0x8b,0xa2,0xbc}}
static volatile int stumbled; static Hc *hc; static int every_, addr, speed, max0, vid, pid, rel, ev, in, out, evmax, inmax, outmax, listening, own_n; static u8 tog[4], tt[8]; char btusb_why[160]; int bt_chip; u32 bt_chip_ver;
void bt_heard(int acl, const u8 *p, int n);                             /* bluetooth.c; called out of turn */
static void rest(int us) { static u64 turn; if (!fib_on()) { drowse(us); return; } if (ticks_us() - turn < 300) { drowse(us > 100 ? 100 : us); return; } fib_sleep(ticks_ms() + 1); turn = ticks_us(); }
static void doze(int ms) { if (fib_on()) fib_sleep(ticks_ms() + ms); else sleep_ms(ms); }
/* how much came or went, or -1 */
static int ctl_(Hc *h, int a, int sp, int mx, int type, int req, int val, int idx, void *d, int len, int ms) { Req r; u32 res = 0; u64 l = len; r.Type = (u8)type; r.Req = (u8)req; r.Value = (u16)val; r.Index = (u16)idx; r.Len = (u16)len; { EFI_STATUS e = h->Control(h, (u8)a, (u8)sp, mx, &r, !len ? 2 : type & 0x80 ? 0 : 1, d, &l, ms, tt, &res); if (!EFI_ERR(e)) return (int)l; return -1; } }
static int ctl(int type, int req, int val, int idx, void *d, int len) { return ctl_(hc, addr, speed, max0, type, req, val, idx, d, len, 500); }
static int ours(int v, int p) { return v == 0x0E8D || v == 0x0489 || v == 0x13D3 || v == 0x04CA || v == 0x043E || v == 0x0CB5; }      /* whose chips may be MediaTek's: they are asked */
/* the description of the whole thing: is it Bluetooth (class E0/01/01), and where are its three pipes? */
static int looks(Hc *h, int a, int sp, int mx, const u8 *dev) {
    static u8 b[1024]; int n, i, me = 0, v = dev[8] | dev[9] << 8; if (ctl_(h, a, sp, mx, 0x80, 6, 0x200, 0, b, 9, 300) < 9) return 0; n = b[2] | b[3] << 8; if (n > (int)sizeof b) n = sizeof b; if (n < 9 || (n = ctl_(h, a, sp, mx, 0x80, 6, 0x200, 0, b, n, 300)) < 9) return 0; ev = in = out = 0;
    for (i = 0; i + 1 < n && b[i] >= 2 && i + b[i] <= n; i += b[i]) { if (b[i + 1] == 4 && b[i] >= 9) me = b[i + 2] == 0 && b[i + 3] == 0 && ((b[i + 5] == 0xE0 && b[i + 6] == 1 && b[i + 7] == 1) || (b[i + 5] == 0xFF && dev[4] == 0xE0) || (dev[4] == 0xE0 && dev[5] == 1 && dev[6] == 1));
        else if (b[i + 1] == 5 && me && b[i] >= 7) { int m = b[i + 4] | (b[i + 5] & 7) << 8; if ((b[i + 3] & 3) == 3 && b[i + 2] & 0x80) { if (!ev) ev = b[i + 2], evmax = m, every_ = b[i + 6]; } else if ((b[i + 3] & 3) == 2) { if (b[i + 2] & 0x80) { if (!in) in = b[i + 2], inmax = m; } else if (!out) out = b[i + 2], outmax = m; } } }
    if (!ev || !in || !out) return 0; hc = h; addr = a; speed = sp; max0 = mx; vid = v; pid = dev[10] | dev[11] << 8; rel = dev[12] | dev[13] << 8; own_n = b[5]; return 1;
}
static int max_of(int sp, int m) { return sp == 3 ? 512 : sp == 2 ? 64 : m ? m : 8; }
/* One that the firmware has numbered already. It does not say which number, so they are all asked; those that do not exist answer at once */
static int known(Hc *h) {
    u8 d[32]; int a, sp, miss = 0; static const u8 order[] = { 0, 2, 1 }; for (a = 1; a < 128 && miss < 40; a++) { u64 t = ticks_ms(); for (sp = 0; sp < 3; sp++) { memset(d, 0, 32); if (ctl_(h, a, order[sp], sp == 2 ? 8 : 64, 0x80, 6, 0x100, 0, d, 18, 100) == 18 && d[1] == 1) break; if (ticks_ms() - t > 250) return 0; } if (sp == 3) { miss++; continue; } miss = 0; if ((d[4] == 0xE0 || d[4] == 0xEF || d[4] == 0 || d[4] == 0xFF) && looks(h, a, order[sp], max_of(order[sp], d[7]), d)) return 1; } return 0;
}
/* The same calls, for our own driver (xhci.c) in place of the firmware's */
static EFI_STATUS own_ctl(Hc *h, u8 a, u8 sp, u64 mx, Req *r, int dir, void *d, u64 *len, u64 ms, void *t, u32 *res) { int k = xhci_ctl(0, r->Type, r->Req, r->Value, r->Index, d, r->Len, (int)ms); if (k < 0) return 0x8000000000000007ULL; *len = k; return 0; }
static EFI_STATUS own_bulk(Hc *h, u8 a, u8 ep, u8 sp, u64 mx, u8 nb, void **d, u64 *len, u8 *tog_, u64 ms, void *t, u32 *res) { return xhci_out(0, d[0], (int)*len, (int)ms) ? 0 : 0x8000000000000007ULL; }
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status);
static void own_ev(const u8 *p, int n, int bad) { heard((void *)p, n, 0, bad); } static void own_in(const u8 *p, int n, int bad) { heard((void *)p, n, (void *)1, bad); }
static EFI_STATUS own_async(Hc *h, u8 a, u8 ep, u8 sp, u64 mx, u8 on, u8 *tog_, u64 every, u64 len, void *t, Heard fn, void *ctx) { int i = ep == (u8)in; return xhci_hear(0, i, !on ? 0 : i ? own_in : own_ev) ? 0 : 0x8000000000000007ULL; }
static Hc own;
static int is_bt(int sp, const u8 *d) { int a[3], m[3]; own.Control = own_ctl; own.Bulk = own_bulk; own.Async = own_async; if (!looks(&own, 0, sp == 3 ? 2 : sp == 2 ? 1 : 0, d[7], d)) return 0; hc = 0; a[0] = ev; a[1] = in; a[2] = out; m[0] = evmax; m[1] = inmax; m[2] = outmax; if (!xhci_pipes(0, a, m, every_) || xhci_ctl(0, 0, 9, own_n, 0, 0, 0, 500) < 0) return 0; hc = &own; return 1; }
/* finds the chip. say: what was seen on the way, for a photo; *busy: controllers that were left alone because something is plugged in there */
int btusb_open(char *say, int n, int *busy) {
    EFI_GUID g = G_HC; EFI_HANDLE *h = 0; u64 m = 0, i; int r = 0; *busy = 0; if (hc) return 1; strcpy(say, "the firmware knows the chip"); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) m = 0;
#ifndef BT_OWN
    for (i = 0; i < m && !r; i++) { Hc *c = proto(h[i], g); if (c) r = known(c); }
#endif
    if (h) BS->FreePool(h); if (!r) r = xhci_find(0, is_bt, say, n, busy); stumbled = 0; memset(tog, 0, sizeof tog);
    if (r) klog("bluetooth: %04x:%04x, revision %x, number %d, pipes %02x/%d %02x/%d %02x/%d\n", vid, pid, rel, addr, ev, evmax, in, inmax, out, outmax); return r;
}
void btusb_name(char *o, int n) { if (!hc) o[0] = 0; else snprintf(o, n, "%04x:%04x%s", vid, pid, bt_chip == 0x7961 ? ", MediaTek MT7921" : bt_chip == 0x7922 ? ", MediaTek MT7922" : bt_chip == 0x7902 ? ", MediaTek MT7902" : bt_chip ? ", MediaTek" : ""); }
int btusb_lost(void) { return stumbled > 8 || (hc && hc == &own && !xhci_there(0)); }
static EFI_STATUS heard(void *data, u64 len, void *ctx, u32 status) { if (status || !data) { if (status) stumbled++; return 0; } if (len) { stumbled = 0; bt_heard((int)(u64)ctx, data, (int)len); } return 0; }
int btusb_listen(int on) {
    int i; if (!hc) return 0; for (i = 0; i < 2; i++) { EFI_STATUS r = 0; if (listening >> i & 1) hc->Async(hc, (u8)addr, (u8)(i ? in : ev), (u8)speed, i ? inmax : evmax, 0, &tog[i], 1, 0, tt, 0, 0); listening &= ~(1 << i); if (!on) continue;
        r = hc->Async(hc, (u8)addr, (u8)(i ? in : ev), (u8)speed, i ? inmax : evmax, 1, &tog[i], 1, i ? 1028 : 260, tt, heard, (void *)(u64)i); if (EFI_ERR(r)) { snprintf(btusb_why, sizeof btusb_why, "the USB controller does not listen to %s (%llx)", i ? "data" : "events", r & 0xff); return 0; } listening |= 1 << i; } stumbled = 0; return 1;
}
int btusb_command(const u8 *p, int n) { if (ctl(0x20, 0, 0, 0, (void *)p, n) >= 0) return 1; stumbled += 3; return 0; }
int btusb_data(const u8 *p, int n) { void *b[10]; u64 l = n; u32 res = 0; memset(b, 0, sizeof b); b[0] = (void *)p; return !EFI_ERR(hc->Bulk(hc, (u8)addr, (u8)out, (u8)speed, outmax, 1, b, &l, &tog[2], 200, tt, &res)); }
void btusb_close(void) { if (hc) btusb_listen(0); hc = 0; xhci_close(0); }

/* ---- MediaTek ---- */
static int reg(u32 r, u32 *v) { u8 b[4]; if (ctl(0xC0, 0x63, r >> 16, r & 0xffff, b, 4) < 4) return 0; *v = b[0] | b[1] << 8 | b[2] << 16 | (u32)b[3] << 24; return 1; }
static int poke_(u32 r, u32 v) { u8 b[4]; b[0] = (u8)v; b[1] = (u8)(v >> 8); b[2] = (u8)(v >> 16); b[3] = (u8)(v >> 24); return ctl(0x5E, 2, r >> 16, r & 0xffff, b, 4) >= 0; }
/* a command to the loader, and what it answers: its flag, or -1. The answer is fetched, it does not come by itself */
static int wmt(int op, int flag, const u8 *d, int n, int ms) {
    u8 b[270], a[64]; int k, wait = 0; u64 end = ticks_ms() + ms; b[0] = 0x6F; b[1] = 0xFC; b[2] = (u8)(5 + n); b[3] = 1; b[4] = (u8)op; b[5] = (u8)(n + 1); b[6] = (u8)((n + 1) >> 8); b[7] = (u8)flag; if (n) memcpy(b + 8, d, n);
    if (!btusb_command(b, 8 + n)) return -1; for (;;) { int late = ticks_ms() > end; memset(a, 0, 64); k = ctl(0xC0, 1, 48, 0, a, 64); if (k < 0 && ++wait > 3) return -1; if (k >= 7 && a[0] == 0xE4) return a[3] == op ? a[6] : -1; if (late) return -1; rest(k < 0 ? 5000 : 300); }
}
/* 1: ready for the usual commands. Another make than MediaTek's needs nothing */
int btusb_ready(void (*step)(int percent)) {
    u32 id = 0, v = 0, fl = 0, sec, i; size_t n = 0; u8 *f; char name[90]; int s = 0, try_, sent = 0, all = 0; u64 t = ticks_ms(); bt_chip = 0; btusb_why[0] = 0; if (!ours(vid, pid) || !reg(0x80000008, &id)) return 1; if (id != 0x7663 && !reg(0x70010200, &id)) return 1; if (!id) return 1; reg(0x80021004, &v); reg(0x70010020, &fl); bt_chip = (int)id; bt_chip_ver = v; klog("bluetooth: chip %x, version %x, kind %x\n", id, v, fl);
    if (id != 0x7961 && id != 0x7902) { snprintf(btusb_why, sizeof btusb_why, "sildenOS has no program for this MediaTek chip (%x)", id); return 0; }
    snprintf(name, sizeof name, "/system/firmware/BT_RAM_CODE_MT%04x_%s_%x_hdr.bin", id, id == 0x7961 && fl & 0x80 ? "1a" : "1", (v & 255) + 1); if (!(f = (u8 *)read_file(name, &n))) { snprintf(btusb_why, sizeof btusb_why, "a file is missing: %s", name); return 0; } sec = n > 128 ? *(u32 *)(f + 0x2C) : 0; if (!sec || sec > 16 || 96 + sec * 64 > n) { strcpy(btusb_why, "the chip's program is damaged"); free(f); return 0; }
    for (i = 0; i < sec; i++) all += *(u32 *)(f + 96 + i * 64 + 16);
    for (i = 0; i < sec; i++) { u8 c[64], *m = f + 96 + i * 64; u32 at = *(u32 *)(m + 4), len = *(u32 *)(m + 16), off = 0; if (!len) continue; if (at > n || len > n - at) { strcpy(btusb_why, "the chip's program is damaged"); free(f); return 0; } c[0] = 0; memcpy(c + 1, m + 12, 52);
        for (try_ = 0; try_ < 20 && (s = wmt(1, 0, c, 53, 2000)) == 1; try_++) doze(100); if (s < 0 || s == 1) { snprintf(btusb_why, sizeof btusb_why, "the chip does not take part %d of its program (%d)", (int)i + 1, s); free(f); return 0; } if (s == 2) { sent += len; continue; }      /* it has that one already */
        while (off < len) { int k = len - off > 250 ? 250 : (int)(len - off); s = wmt(1, !off ? 1 : off + k >= len ? 3 : 2, f + at + off, k, 2000); if (s < 0) { snprintf(btusb_why, sizeof btusb_why, "the chip stopped at byte %u of part %d", off, (int)i + 1); free(f); return 0; } off += k; sent += k; if (step && !(sent / k & 63)) step((int)((u64)sent * 100 / all)); } }
    free(f); doze(110); poke_(0x74011890, 0x00010001); { u8 one = 1; s = wmt(6, 0, &one, 1, 5000); } if (s < 0) { strcpy(btusb_why, "the chip has its program but does not switch on"); return 0; } klog("bluetooth: program loaded, %d ms\n", (int)(ticks_ms() - t)); return 1;
}
