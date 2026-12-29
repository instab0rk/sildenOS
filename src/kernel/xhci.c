/* A small driver of our own for one USB controller (xHCI 1.2), for what sits inside a laptop and the firmware leaves out: a Bluetooth chip, a fingerprint reader. On the Yoga 6 it starts none of the three devices inside the laptop, and its
 * way to the controller (EFI_USB2_HC_PROTOCOL) refuses to give them a number. So the controller is taken from the firmware's driver, the devices at its ports are asked who they are, and if none
 * is the chip the firmware gets it back. Two devices are used at a time (who: 0 Bluetooth, 1 the fingerprint reader), without hubs. A controller where something is already in use is left alone: it would stop working.
 * The memory comes from the firmware, as for the sound (audio.c): a guard (the IOMMU) lets the controller at nothing else. Test: tests/vm/bluetooth.py own */
#include "kernel.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v); int mapped(u64 a);
typedef struct { void *a[9]; EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping); EFI_STATUS (*Unmap)(void *, void *mapping); EFI_STATUS (*Allocate)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*Free)(void *, u64 pages, void *host); void *Flush; EFI_STATUS (*Where)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn); EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result); } PciIo;
typedef struct { volatile u32 *t; int at, cyc; } Ring;                 /* 256 entries of 16 bytes; the last leads back to the first */
typedef struct { int dci, type, max, every, len, n; Ring r; u8 *buf; void (*fn)(const u8 *, int n, int bad); } Pipe;
enum { IN = 6, P_TAB = 0, P_SCR, P_CMD, P_EV, P_INP, P_DEV, D_CTX = 0, D_EP0, D_CTL, D_PIPE, D_ALL = D_PIPE + 6, FIXED = P_DEV + 2 * D_ALL };      /* pages, and those of each device; a pipe has one for its ring and one for its data */
typedef struct { int slot, speed, port; Ring ep0; Pipe pipe[3]; volatile u32 ctl_code, ctl_left, out_code; } Dev; static Dev dv[2];
static PciIo *io; static EFI_HANDLE hand; static u8 *mem; static u64 seen_at, pages; static void *mapping; static volatile u32 *cap, *op, *run_, *bell; static int big, nports, bus_, dev_, fn_; static EFI_EVENT tick; static u32 legacy;
static Ring cmd; static volatile u32 *ev; static int ev_at, ev_cyc; static volatile u32 cmd_code, cmd_slot; static volatile int dead;
#define PAGE(n) (mem + (u64)(n) * 4096)
#define OWN(d, n) (P_DEV + (int)((d) - dv) * D_ALL + (n))
static u64 dev(const volatile void *p) { return seen_at + ((const u8 *)p - mem); }
static void fence(void) { __asm__("mfence"); }
static int until(volatile u32 *r, u32 mask, u32 want, int ms) { u64 t = ticks_ms(); do { u32 v = *r; if (v == 0xffffffff) return 0; if ((v & mask) == want) return 1; BS->Stall(50); } while (ticks_ms() - t <= (u64)ms); return 0; }
static void ring_new(Ring *r, int page) { r->t = (void *)PAGE(page); memset((void *)r->t, 0, 4096); r->at = 0; r->cyc = 1; *(volatile u64 *)(r->t + 255 * 4) = dev(r->t); }
static volatile u32 *trb(Ring *r, u64 a, u32 len, u32 what) {
    volatile u32 *t = r->t + r->at * 4; t[0] = (u32)a; t[1] = (u32)(a >> 32); t[2] = len; fence(); t[3] = what | r->cyc; fence();
    if (++r->at == 255) { r->t[255 * 4 + 3] = 6 << 10 | 2 | (what & 16) | r->cyc; fence(); r->at = 0; r->cyc ^= 1; } return t;
}
static void refill(Pipe *p, int i) { trb(&p->r, dev(p->buf + i * p->len), p->len, 1 << 10 | 1 << 5 | 4); }
/* what the controller has to say. From a timer as well, so it is never left half done */
static void drain(void) {
    u64 t = BS->RaiseTPL(8); int i, n; for (n = 0; mem && n < 300; n++) { volatile u32 *e = ev + ev_at * 4; u32 w = e[3], c; u64 a; if ((int)(w & 1) != ev_cyc) break; fence(); c = e[2] >> 24; a = e[0] | (u64)e[1] << 32;
        if ((w >> 10 & 63) == 33) cmd_slot = w >> 24, cmd_code = c; else if ((w >> 10 & 63) == 32 && (w >> 24) && ((int)(w >> 24) == dv[0].slot || (int)(w >> 24) == dv[1].slot)) { int d = w >> 16 & 31; Dev *v = &dv[(int)(w >> 24) != dv[0].slot]; Ring *z = &v->ep0;
            if (d == 1) { volatile u32 *q = a >= dev(z->t) && a < dev(z->t) + 4096 ? z->t + (a - dev(z->t)) / 4 : 0; int kind = q ? q[3] >> 10 & 63 : 0; if (kind == 3 && (c == 1 || c == 13)) v->ctl_left = e[2] & 0xffffff; else v->ctl_code = c; }
            else for (i = 0; i < 3; i++) if (v->pipe[i].dci == d) { Pipe *p = &v->pipe[i]; int k; if (p->type != IN && p->type != 7) { v->out_code = c; break; } if (!p->fn) break;
                if (c != 1 && c != 13) { if (c < 24 || c > 28) p->fn(0, 0, 1); break; } k = (int)((a - dev(p->r.t)) / 16); if (k < 0 || k > 254) break; { u64 b = p->r.t[k * 4] | (u64)p->r.t[k * 4 + 1] << 32; int j = (int)((b - dev(p->buf)) / p->len), got = p->len - (int)(e[2] & 0xffffff); if (j < 0 || j >= p->n) break; if (got > 0) p->fn(p->buf + j * p->len, got, 0); refill(p, j); bell[v->slot] = p->dci; } } }
        if (++ev_at == 256) ev_at = 0, ev_cyc ^= 1; { u64 d = dev(ev + ev_at * 4); run_[8 + 6] = (u32)d | 8; run_[8 + 7] = (u32)(d >> 32); } }
    BS->RestoreTPL(t);
}
static void timer(EFI_EVENT e, void *ctx) { drain(); }
static int wait_(volatile u32 *code, int ms) { u64 t = ticks_ms(); for (;;) { drain(); if (*code) return (int)*code; if (ticks_ms() - t > (u64)ms) return 0; BS->Stall(20); } }
static int order(int what, u64 a, u32 more) { int c; if (dead) return 0; cmd_code = 0; trb(&cmd, a, 0, what << 10 | more); bell[0] = 0; c = wait_(&cmd_code, 1500); if (!c) dead = 1; return c; }      /* 1: good; no answer at all: the controller is lost */
static volatile u32 *part(int page, int i) { return (void *)(PAGE(page) + (u64)i * (big ? 64 : 32)); }
/* after a refusal the pipe for questions stands still until it is told to go on (4.6.8, 4.6.10) */
static void mend(Dev *v, int late) { u32 w = (u32)v->slot << 24 | 1 << 16; order(late ? 15 : 14, 0, w); order(16, dev(v->ep0.t + v->ep0.at * 4) | v->ep0.cyc, w); }

/* a device: a question or an order (USB 2.0, 9.3). How much came or went, or -1 */
int xhci_ctl(int who, int type, int req, int val, int idx, void *d, int len, int ms) {
    Dev *v = &dv[who]; u8 *b; int in = type & 0x80, c; if (!v->slot || dead || len > 4096) return -1; b = PAGE(OWN(v, D_CTL)); v->ctl_code = v->ctl_left = 0; if (len && !in) memcpy(b, d, len);
    trb(&v->ep0, (u64)(type & 255) | (u64)(req & 255) << 8 | (u64)(val & 0xffff) << 16 | (u64)(idx & 0xffff) << 32 | (u64)len << 48, 8, 2 << 10 | 1 << 6 | (len ? in ? 3 << 16 : 2 << 16 : 0));
    if (len) trb(&v->ep0, dev(b), len, 3 << 10 | (in ? 1 << 16 | 4 : 0)); trb(&v->ep0, 0, 0, 4 << 10 | 1 << 5 | (len && in ? 0 : 1 << 16)); bell[v->slot] = 1; c = wait_(&v->ctl_code, ms); if (c != 1) { mend(v, !c); return -1; }
    len -= (int)v->ctl_left; if (len < 0) len = 0; if (len && in) memcpy(d, b, len); return len;
}
int xhci_out(int who, const u8 *d, int n, int ms) { Dev *v = &dv[who]; Pipe *p = &v->pipe[2]; if (!v->slot || dead || !p->dci || n > 4096) return 0; memcpy(p->buf, d, n); v->out_code = 0; trb(&p->r, dev(p->buf), n, 1 << 10 | 1 << 5); bell[v->slot] = p->dci; return wait_(&v->out_code, ms) == 1; }
/* the pipes, address 0 for one that is not there: 0 events, 1 data in, 2 data out (4.6.6, 6.2.3). every: how often events are asked for, as the device says it */
int xhci_pipes(int who, const int *addr, const int *max, int every) {
    Dev *v = &dv[who]; int i, top = 1, k; volatile u32 *in = part(P_INP, 0), *s; memset((void *)in, 0, 4096); in[1] = 1; if (v->speed == 3) k = every > 0 ? every - 1 : 3; else { for (k = 3; k < 10 && 1 << (k - 2) <= every; k++); } if (k > 10) k = 10;
    for (i = 0; i < 3; i++) { Pipe *p = &v->pipe[i]; volatile u32 *e; u64 a; memset(p, 0, sizeof *p); if (!addr[i]) continue; p->dci = (addr[i] & 15) * 2 + (addr[i] >> 7); p->max = max[i] ? max[i] : 16; p->type = i == 0 ? 7 : i == 1 ? 6 : 2; p->buf = PAGE(OWN(v, D_PIPE + i * 2 + 1)); ring_new(&p->r, OWN(v, D_PIPE + i * 2)); p->len = p->max > 1024 ? 1024 : p->max; p->n = 4096 / p->len; if (p->n > 16) p->n = 16;
        if (p->dci > top) top = p->dci; in[1] |= 1u << p->dci; e = part(P_INP, p->dci + 1); a = dev(p->r.t); e[0] = i ? 0 : k << 16; e[1] = 3 << 1 | p->type << 3 | p->max << 16; e[2] = (u32)a | 1; e[3] = (u32)(a >> 32); e[4] = p->max | (i ? 0 : p->max << 16); }
    s = part(P_INP, 1); for (i = 0; i < 4; i++) s[i] = part(OWN(v, D_CTX), 0)[i]; s[0] = (s[0] & 0x07ffffff) | (u32)top << 27; s[3] = 0; if ((i = order(12, dev(in), (u32)v->slot << 24)) != 1) { klog("usb: the pipes are refused (%d)\n", i); return 0; } return 1;
}
int xhci_hear(int who, int i, void (*fn)(const u8 *, int n, int bad)) { int k; Dev *v = &dv[who]; Pipe *p = &v->pipe[i]; u64 t; if (!v->slot || dead || !p->dci) return 0; t = BS->RaiseTPL(8); if (!p->fn && fn) { p->fn = fn; for (k = 0; k < p->n; k++) refill(p, k); bell[v->slot] = p->dci; } else p->fn = fn; BS->RestoreTPL(t); return 1; }

/* ---- the controller ---- */
static u32 pci(int o) { return laihost_pci_readd(0, (u8)bus_, (u8)dev_, (u8)fn_, (u16)o); }
static void pci_set(int o, u32 v) { laihost_pci_writed(0, (u8)bus_, (u8)dev_, (u8)fn_, (u16)o, v); }
static int look_at(void) { u64 bar = pci(0x10); if (bar & 4) bar |= (u64)pci(0x14) << 32; bar &= ~15ULL; if (!(pci(4) & 2) || !bar || !mapped(bar) || !mapped(bar + 0x1000) || !mapped(bar + 0x3000)) return 0; cap = (void *)bar; if (cap[0] == 0xffffffff) return 0; op = (void *)(bar + (cap[0] & 255)); nports = cap[1] >> 24; big = cap[4] >> 2 & 1; run_ = (void *)(bar + (cap[6] & ~31u)); bell = (void *)(bar + (cap[5] & ~3u)); return 1; }
static void handover(int ours) {                                      /* between the firmware and us (4.22.1) */
    volatile u32 *x; int n = 0; u32 o = cap[4] >> 16; for (x = cap + o; o && n++ < 64 && mapped((u64)x); o = *x >> 8 & 255, x += o) if ((*x & 255) == 1) { if (ours) { *x |= 1 << 24; if (!until(x, 1 << 16, 0, 1000)) { klog("usb: the firmware holds on to the controller\n"); *x &= ~(1u << 16); } legacy = x[1]; x[1] = (legacy & 0x000E1FEE) | 0xE0000000; } else { x[1] = legacy & 0xE011; *x &= ~(1u << 24); } return; }
}
static int halt(void) { op[0] &= ~1u; if (!until(op + 1, 1, 1, 100)) return 0; op[0] = 2; BS->Stall(1000); return until(op, 2, 0, 1000) && until(op + 1, 1 << 11, 0, 1000); }
static void drop_(Dev *v);
int xhci_there(int who) { return hand && !dead && dv[who].slot != 0; }
void xhci_poll(void) { drain(); }
/* does not need its device any more. Without another one the controller goes back: the firmware starts it anew */
void xhci_close(int who) {
    u64 t; if (!hand) return; drop_(&dv[who]); if (dv[!who].slot && !dead) return; if (tick) { BS->SetTimer(tick, 0, 0); BS->CloseEvent(tick); tick = 0; } t = BS->RaiseTPL(8); if (cap) { halt(); handover(0); } memset(dv, 0, sizeof dv); BS->RestoreTPL(t);
    if (mem) { u8 *m = mem; mem = 0; if (mapping) io->Unmap(io, mapping); io->Free(io, pages, m); mapping = 0; } BS->ConnectController(hand, 0, 0, 1); hand = 0; cap = 0; klog("usb: %02x:%02x.%d is the firmware's again\n", bus_, dev_, fn_);
}
static const char *begin_(void) {
    u32 v; int i, scr; u64 bytes, ok = 0; void *p = 0; if (EFI_ERR(BS->DisconnectController(hand, 0, 0))) return cap = 0, "the firmware does not let go of it"; if (!EFI_ERR(io->Attributes(io, 4, 0, &ok))) io->Attributes(io, 2, ok & 0x600, 0); pci_set(4, (pci(4) & 0xffff) | 6);
    if (!look_at()) { cap = 0; return "it is not to be seen"; } handover(1); if (!halt()) return "it does not stop"; scr = (cap[2] >> 21 & 31) << 5 | cap[2] >> 27; if (scr > 500 || !(op[2] & 1)) return "it wants more memory than it should"; pages = FIXED + scr; bytes = pages * 4096;
    if (EFI_ERR(io->Allocate(io, 0, 4, pages, &p, 0)) || !p) return "no memory for it"; mem = p; memset(mem, 0, bytes); if (EFI_ERR(io->Map(io, 2, p, &bytes, &seen_at, &mapping)) || bytes < pages * 4096) return "its memory is refused";
    { u64 *tab = (u64 *)PAGE(P_TAB), *s = (u64 *)PAGE(P_SCR), *seg = tab + 320; for (i = 0; i < scr; i++) s[i] = dev(PAGE(FIXED + i)); if (scr) tab[0] = dev(s); ring_new(&cmd, P_CMD); ev = (void *)PAGE(P_EV); ev_at = 0; ev_cyc = 1; seg[0] = dev(ev); seg[1] = 256; fence(); v = cap[1] & 255; op[14] = v; op[12] = (u32)dev(tab); op[13] = (u32)(dev(tab) >> 32); op[6] = (u32)dev(cmd.t) | 1; op[7] = (u32)(dev(cmd.t) >> 32);
      run_[8 + 2] = 1; run_[8 + 6] = (u32)dev(ev) | 8; run_[8 + 7] = (u32)(dev(ev) >> 32); run_[8 + 4] = (u32)dev(seg); run_[8 + 5] = (u32)(dev(seg) >> 32); }
    dead = 0; memset(dv, 0, sizeof dv); op[0] = 1; if (!until(op + 1, 1, 0, 100)) return "it does not run"; for (i = 0; i < nports; i++) if (!(op[0x100 + i * 4] & 1 << 9)) op[0x100 + i * 4] = 1 << 9; if (EFI_ERR(BS->CreateEvent(0x80000200, 8, timer, 0, &tick))) { tick = 0; return "no timer for it"; } BS->SetTimer(tick, 1, 10000);
    if ((i = order(23, 0, 0)) != 1) { static char o[60]; snprintf(o, sizeof o, "it takes no orders (%d, state %x)", i, op[1]); return o; } return 0;
}
#define KEEP 0x0E00C200                                                /* of a port's register: the bits that may be written back; others mean something when a 1 is written (5.4.8) */
static void drop_(Dev *v) { if (v->slot) { order(10, 0, (u32)v->slot << 24); *(volatile u64 *)(PAGE(P_TAB) + v->slot * 8) = 0; } { u64 t = BS->RaiseTPL(8); memset(v, 0, sizeof *v); BS->RestoreTPL(t); } }
/* one device: its port is started, it gets a number and says who it is. 0, or what went wrong */
static const char *greet(Dev *v, int port, u8 *d) {
    static char o[80]; volatile u32 *p = op + 0x100 + port * 4, *in, *s, *e; int c, max, turn; u64 a;
    for (turn = 0; turn < 3; turn++) { drop_(v); if (dead) return "the controller does not answer any more"; *p = (*p & KEEP) | 1 << 4; if (!until(p, 1 << 4, 0, 500) || !until(p, 2, 2, 200)) { snprintf(o, sizeof o, "does not start (%x)", *p); continue; } *p = (*p & KEEP) | 0xFE0000; sleep_ms(turn ? 100 : 20);
        v->speed = *p >> 10 & 15; v->port = port; max = v->speed == 3 ? 64 : v->speed > 3 ? 512 : 8; if ((c = order(9, 0, 0)) != 1 || !cmd_slot) { snprintf(o, sizeof o, "no place for it (%d)", c); continue; } v->slot = cmd_slot; memset(PAGE(OWN(v, D_CTX)), 0, 4096); ring_new(&v->ep0, OWN(v, D_EP0)); *(volatile u64 *)(PAGE(P_TAB) + v->slot * 8) = dev(PAGE(OWN(v, D_CTX)));
        in = part(P_INP, 0); memset((void *)in, 0, 4096); in[1] = 3; s = part(P_INP, 1); s[0] = 1u << 27 | v->speed << 20; s[1] = (port + 1) << 16; e = part(P_INP, 2); a = dev(v->ep0.t); e[1] = 3 << 1 | 4 << 3 | max << 16; e[2] = (u32)a | 1; e[3] = (u32)(a >> 32); e[4] = 8; fence();
        if ((c = order(11, dev(in), (u32)v->slot << 24)) != 1) { snprintf(o, sizeof o, "takes no number (%d, %x)", c, *p); continue; } sleep_ms(10); memset(d, 0, 18); if (xhci_ctl(v - dv, 0x80, 6, 0x100, 0, d, 8, 500) < 8 || d[1] != 1) { snprintf(o, sizeof o, "has a number, but gives no answer (%d)", (int)v->ctl_code); continue; }
        if (v->speed == 1 && d[7] != max && d[7] >= 8) { memset((void *)in, 0, 4096); in[1] = 2; e[1] = 3 << 1 | 4 << 3 | d[7] << 16; order(13, dev(in), (u32)v->slot << 24); }
        if (xhci_ctl(v - dv, 0x80, 6, 0x100, 0, d, 18, 500) == 18) return 0; strcpy(o, "gives half an answer"); }
    return o;
}
#define SAY(...) do { k += snprintf(say + k, n - k, __VA_ARGS__); if (k > n - 1) k = n - 1; } while (0)
/* is the wanted one at a port of our controller? */
extern int fp_seen;
static int ports_(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int k, int *left) {
    int p, found = 0; const char *bad; u32 s; Dev *v = &dv[who], *w = &dv[!who]; *left = 0;
    for (p = 0; p < nports && !found; p++) { u8 d[18]; s = op[0x100 + p * 4]; if (!(s & 1) || (s >> 10 & 15) > 3 || (w->slot && w->port == p)) continue; ++*left; bad = greet(v, p, d); if (bad) { SAY("\n            port %d %s", p + 1, bad); klog("usb: port %d %s\n", p + 1, bad); if (dead) break; continue; }
        if (d[8] == 0x7a && d[9] == 0x1c && d[10] == 0x76 && d[11] == 5) fp_seen = 1; found = is(v->speed, d); SAY("\n            port %d %04x:%04x, class %02x/%02x/%02x%s", p + 1, d[8] | d[9] << 8, d[10] | d[11] << 8, d[4], d[5], d[6], !found ? "" : who ? ", fingerprints" : ", Bluetooth"); klog("usb: port %d is %04x:%04x%s\n", p + 1, d[8] | d[9] << 8, d[10] | d[11] << 8, !found ? "" : who ? ", fingerprints" : ", Bluetooth"); }
    if (!found) drop_(v); return found;
}
/* Looks at every controller that has something at a port which nobody uses; when one is ours already, only at that. is(): is this one wanted? It may ask it more. *busy: how many were left alone because something else is in use there */
int xhci_find(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 m = 0, i, w[4]; int k = 0, p, idle, used, left, found = 0; const char *bad; u32 s; *busy = 0; say[0] = 0; if (hand && !dead) { SAY("%02x:%02x.%d, ours already: ", bus_, dev_, fn_); return ports_(who, is, say, n, k, &left); } if (hand) xhci_close(who); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) return 0;
    for (i = 0; i < m && !found; i++) { io = proto(h[i], g); if (!io || EFI_ERR(io->Where(io, w, w + 1, w + 2, w + 3)) || w[0]) continue; bus_ = (int)w[1]; dev_ = (int)w[2]; fn_ = (int)w[3]; if (pci(8) >> 8 != 0x0C0330 || !look_at()) continue;
        for (p = idle = used = 0; p < nports; p++) { s = op[0x100 + p * 4]; if (s & 1) { if (s & 2) used++; else if ((s >> 10 & 15) < 4) idle++; } } SAY("%s%02x:%02x.%d, %d ports: ", k ? "\n          " : "", bus_, dev_, fn_, nports);
#ifdef BT_OWN                                                          /* tests/vm/bluetooth.py own: the second controller has only the chip, and the firmware did not start it */
        if (fn_ == 0 && dev_ == BT_OWN) idle = used, used = 0;
#endif
        if (!idle) { SAY("%d in use, no other", used); continue; } if (used) { SAY("%d in use, %d not started; left alone, what is in use would stop", used, idle); ++*busy; continue; }
        klog("usb: taking %02x:%02x.%d, %d not started\n", bus_, dev_, fn_, idle); hand = h[i]; if ((bad = begin_())) { SAY("%s", bad); klog("usb: %s\n", bad); xhci_close(who); continue; } sleep_ms(300); found = ports_(who, is, say, n, k, &left); k = (int)strlen(say);
        if (!left) SAY("nothing there any more"); if (!found) xhci_close(who); }
    BS->FreePool(h); return found;
}
