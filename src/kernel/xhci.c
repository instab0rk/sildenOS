/* A small driver of our own for one USB controller (xHCI 1.2), for what sits inside a laptop and the firmware leaves out: a Bluetooth chip, a fingerprint reader. On the Yoga 6 it starts none of the three devices inside the laptop, and its
 * way to the controller (EFI_USB2_HC_PROTOCOL) refuses to give them a number. So the controller is taken from the firmware's driver, the devices at its ports are asked who they are, and if none
 * is the chip the firmware gets it back. Two devices are used at a time (who: 0 Bluetooth, 1 the fingerprint reader), without hubs.
 * A controller where something is already in use (a dock with its keyboard, mouse, drives and network) stays the firmware's, and is used beside it: see "beside the firmware" below.
 * Voices of a headset come and go at a fixed pace (isochronous, "voices" below), which the firmware's driver cannot do at all: a Bluetooth chip that is the firmware's keeps its place there and only gets two more pipes from us.
 * The memory comes from the firmware, as for the sound (audio.c): a guard (the IOMMU) lets the controller at nothing else. Test: tests/vm/bluetooth.py own, dock */
#include "kernel.h"
#include "fiber.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); void laihost_pci_writed(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o, uint32_t v); void *laihost_scan(const char *sig, size_t index);
#include "dmawalk.h"
typedef struct { void *a[9]; EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping); EFI_STATUS (*Unmap)(void *, void *mapping); EFI_STATUS (*Allocate)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*Free)(void *, u64 pages, void *host); void *Flush; EFI_STATUS (*Where)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn); EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result); } PciIo;
typedef struct { volatile u32 *t; int at, cyc; } Ring;                 /* 256 entries of 16 bytes; the last leads back to the first */
typedef struct { int dci, type, max, every, len, n; Ring r; u8 *buf; void (*fn)(const u8 *, int n, int bad); int (*give)(u8 *, int max, int us); int tail, out; } Pipe;      /* the last three only for voices: what goes out, the oldest entry that is still on the way, and how many are */
enum { IN = 6, P_TAB = 0, P_SCR, P_CMD, P_EV, P_INP, P_DEV, D_CTX = 0, D_EP0, D_CTL, D_PIPE, D_ALL = D_PIPE + 10, EARS = 6, P_EAR = P_DEV + 2 * D_ALL, P_ISO = P_EAR + 2 * EARS, FIXED = P_ISO + 17 };      /* pages, and those of each device; a pipe has one for its ring and one for its data */
typedef struct { int slot, speed, port, guest, lent; u64 home[4]; Ring ep0; Pipe pipe[5]; volatile u32 ctl_code, ctl_left, out_code; int busy; } Dev; static Dev dv[2];      /* guest: it is the firmware's. lent: its pipes are ours for a while, home: where they stood. Pipes 3 and 4 are for voices */
/* One pipe of a device that is the firmware's otherwise, for keys and movements: who listens to it, and where it stood */
typedef struct { int slot, dci, max, step, n, bad; u64 home, place; Ring r; u8 *buf; void (*fn)(void *, const u8 *, int n, int bad); void *ctx; } Ear; static Ear ear[EARS];
/* Sound that comes in all the time, from a microphone of the firmware's: one pipe, 64 times of it ordered ahead. slot 0: none */
typedef struct { int slot, dci, max, tail, out; i64 place; Ring r; u8 *buf; void (*fn)(const u8 *, int n); u32 got, none, bad, missed, dry, code; } Iso; static Iso iso_;
static int ears(void) { int i, n = iso_.slot != 0; for (i = 0; i < EARS; i++) n += ear[i].slot != 0; return n; }
static PciIo *io; static EFI_HANDLE hand; static u8 *mem; static u64 seen_at, pages; static void *mapping; static volatile u32 *cap, *op, *run_, *bell; static int big, nports, bus_, dev_, fn_; static EFI_EVENT tick; static u32 legacy;
static Ring cmd; static volatile u32 *ev; static int ev_at, ev_cyc; static volatile u32 cmd_code, cmd_slot; static volatile int dead;
static int shared, irq, lost; static u64 table_, had;                  /* used beside the firmware; its and our ring of events; its ring of orders is not where it was; its list of devices; ports that had something when we took it over */
/* may others have their turn while we wait? Not when the firmware's timers are held off */
static int free_(void) { u64 t; if (!fib_on()) return 0; t = BS->RaiseTPL(31); BS->RestoreTPL(t); return t <= 4; }
static void nap(int ms) { if (fib_on()) fib_sleep(ticks_ms() + ms); else sleep_ms(ms); }
#define PAGE(n) (mem + (u64)(n) * 4096)
#define OWN(d, n) (P_DEV + (int)((d) - dv) * D_ALL + (n))
void xhci_return(int who); int xhci_voice(int who, const int *addr, const int *max, const int *every, void (*fn)(const u8 *, int n, int bad), int (*give)(u8 *, int max, int us)); static u64 dev(const volatile void *p) { return seen_at + ((const u8 *)p - mem); }
static void fence(void) { __asm__("mfence"); }
static int until(volatile u32 *r, u32 mask, u32 want, int ms) { u64 t = ticks_ms(); do { u32 v = *r; if (v == 0xffffffff) return 0; if ((v & mask) == want) return 1; if (ticks_ms() - t > 1 && free_()) fib_sleep(ticks_ms() + 1); else BS->Stall(50); } while (ticks_ms() - t <= (u64)ms); return 0; }
static void ring_new(Ring *r, int page) { r->t = (void *)PAGE(page); memset((void *)r->t, 0, 4096); r->at = 0; r->cyc = 1; *(volatile u64 *)(r->t + 255 * 4) = dev(r->t); }
static volatile u32 *trb(Ring *r, u64 a, u32 len, u32 what) {
    volatile u32 *t = r->t + r->at * 4; len |= (u32)irq << 22; t[0] = (u32)a; t[1] = (u32)(a >> 32); t[2] = len; fence(); t[3] = what | r->cyc; fence();
    if (++r->at == 255) { r->t[255 * 4 + 3] = 6 << 10 | 2 | (what & 16) | r->cyc; fence(); r->at = 0; r->cyc ^= 1; } return t;
}
static void refill(Pipe *p, int i) { trb(&p->r, dev(p->buf + i * p->len), p->len, 1 << 10 | 1 << 5 | 4); }
/* ---- voices ----
 * Something every millisecond, both ways, and what does not arrive is not sent again. Each entry of these rings is one such time (xHCI 1.2, 4.11.2.3). Coming in: 64 of them wait all the time. Going out: AHEAD_ are always on the way, so
 * that nothing breaks off when the timer is late. The entries say "as soon as possible" and lie side by side, so each takes the next time that is free. Counters for the log: this is what goes wrong first on a real PC */
enum { VLEN = 64, VN = 64, AHEAD_ = 32 }; static struct { u32 in, in_none, in_dry, out, out_none, out_dry, missed, bad, gone, odd, code; } vo_;
static void v_in(Pipe *p) { int i = p->r.at % VN; trb(&p->r, dev(p->buf + i * VLEN), p->max, 0x80000000u | 5 << 10 | 1 << 5 | 4); p->out++; }
static void v_out(Dev *v, Pipe *p) { int more = 0; while (p->give && p->out < AHEAD_) { int i = p->r.at % VN, n = p->give(p->buf + i * VLEN, p->max, p->every); if (n < 0) n = 0; if (n > p->max) n = p->max; vo_.out++; if (!n) vo_.out_none++; trb(&p->r, dev(p->buf + i * VLEN), n, 0x80000000u | 5 << 10 | 1 << 5); p->out++; more = 1; } if (more) bell[v->slot] = p->dci; }
/* one of these times is over: a, where its entry is; c, how it went */
static void v_event(Dev *v, Pipe *p, u64 a, u32 c, int left) {
    int k, in = p->type == 5; if (!p->fn && !p->give) return; if (c == 14 || c == 15) { if (in) vo_.in_dry++; else vo_.out_dry++; return; } if (c >= 24 && c <= 28) return; if (c == 23) vo_.missed++;      /* 14, 15: it found nothing more to do. 23: it came too late for some of them */
    if (a < dev(p->r.t) || a >= dev(p->r.t) + 255 * 16) return; k = (int)((a - dev(p->r.t)) / 16); if ((k - p->tail + 255) % 255 >= p->out) { vo_.odd++; return; }
    for (;;) { int me = p->tail == k, i = p->tail % VN; if (in) { if (me && (c == 1 || c == 13)) { int got = p->max - left; vo_.in++; if (got <= 0) vo_.in_none++; else p->fn(p->buf + i * VLEN, got, 0); } else { if (me) vo_.bad++, vo_.code = c; else vo_.gone++; p->fn(0, 0, 1); } } else if (me && c != 1 && c != 13) vo_.bad++, vo_.code = c; else if (!me) vo_.gone++;
        p->tail = (p->tail + 1) % 255; p->out--; if (me) break; }
    if (in && p->fn) { while (p->out < VN - 1) v_in(p); bell[v->slot] = p->dci; }
}
static void ear_more(Ear *e, int j) { trb(&e->r, dev(e->buf + j * e->step), e->max, 1 << 10 | 1 << 5 | 4); }
static int ear_event(int slot, int dci, u64 a, u32 c, int left) {
    int i, k, j, got; Ear *e; u64 b; for (i = 0; i < EARS && !(ear[i].slot == slot && ear[i].dci == dci); i++); if (i == EARS) return 0; e = &ear[i]; if (c != 1 && c != 13) { if ((c < 24 || c > 28) && !e->bad) e->bad = 1, e->fn(e->ctx, 0, 0, 1); return 1; }
    if (a < dev(e->r.t) || a >= dev(e->r.t) + 255 * 16) return 1; k = (int)((a - dev(e->r.t)) / 16); b = e->r.t[k * 4] | (u64)e->r.t[k * 4 + 1] << 32; j = (int)((b - dev(e->buf)) / e->step); got = e->max - left; if (j < 0 || j >= e->n) return 1; if (got > 0) e->fn(e->ctx, e->buf + j * e->step, got, 0); ear_more(e, j); bell[slot] = dci; return 1;
}
static void iso_in(void) { trb(&iso_.r, dev(iso_.buf + iso_.r.at % 64 * 1024), iso_.max, 0x80000000u | 5 << 10 | 1 << 5 | 4); iso_.out++; }
static int iso_event(int slot, int dci, u64 a, u32 c, int left) {
    Iso *q = &iso_; int k; if (!slot || q->slot != slot || q->dci != dci) return 0; if (c == 14 || c == 15) { q->dry++; return 1; } if (c >= 24 && c <= 28) return 1; if (c == 23) q->missed++; if (a < dev(q->r.t) || a >= dev(q->r.t) + 255 * 16) return 1; k = (int)((a - dev(q->r.t)) / 16); if ((k - q->tail + 255) % 255 >= q->out) return 1;
    for (;;) { int me = q->tail == k, n = q->max - left; if (me && (c == 1 || c == 13)) { if (n > 0) q->got++, q->fn(q->buf + k % 64 * 1024, n); else q->none++; } else q->bad++, q->code = c; q->tail = (q->tail + 1) % 255; q->out--; if (me) break; } while (q->out < 63) iso_in(); bell[slot] = dci; return 1;
}
/* what the controller has to say. From a timer as well, so it is never left half done */
static void drain(void) {
    u64 t = BS->RaiseTPL(8); int i, n; for (n = 0; mem && n < 300; n++) { volatile u32 *e = ev + ev_at * 4; u32 w = e[3], c; u64 a; if ((int)(w & 1) != ev_cyc) break; fence(); c = e[2] >> 24; a = e[0] | (u64)e[1] << 32;
        if ((w >> 10 & 63) == 33) cmd_slot = w >> 24, cmd_code = c; else if ((w >> 10 & 63) == 32 && (w >> 24) && (ear_event((int)(w >> 24), w >> 16 & 31, a, c, (int)(e[2] & 0xffffff)) || iso_event((int)(w >> 24), w >> 16 & 31, a, c, (int)(e[2] & 0xffffff)))) ; else if ((w >> 10 & 63) == 32 && (w >> 24) && ((int)(w >> 24) == dv[0].slot || (int)(w >> 24) == dv[1].slot)) { int d = w >> 16 & 31; Dev *v = &dv[(int)(w >> 24) != dv[0].slot]; Ring *z = &v->ep0;
            if (d == 1) { volatile u32 *q = a >= dev(z->t) && a < dev(z->t) + 4096 ? z->t + (a - dev(z->t)) / 4 : 0; int kind = q ? q[3] >> 10 & 63 : 0; if (kind == 3 && (c == 1 || c == 13)) v->ctl_left = e[2] & 0xffffff; else v->ctl_code = c; }
            else for (i = 0; i < 5; i++) if (v->pipe[i].dci == d) { Pipe *p = &v->pipe[i]; int k; if (i > 2) { v_event(v, p, a, c, (int)(e[2] & 0xffffff)); break; } if (p->type != IN && p->type != 7) { v->out_code = c; break; } if (!p->fn) break;
                if (c != 1 && c != 13) { if (c < 24 || c > 28) p->fn(0, 0, 1); break; } k = (int)((a - dev(p->r.t)) / 16); if (k < 0 || k > 254) break; { u64 b = p->r.t[k * 4] | (u64)p->r.t[k * 4 + 1] << 32; int j = (int)((b - dev(p->buf)) / p->len), got = p->len - (int)(e[2] & 0xffffff); if (j < 0 || j >= p->n) break; if (got > 0) p->fn(p->buf + j * p->len, got, 0); refill(p, j); bell[v->slot] = p->dci; } } }
        if (++ev_at == 256) ev_at = 0, ev_cyc ^= 1; { u64 d = dev(ev + ev_at * 4); run_[8 + irq * 8 + 6] = (u32)d | 8; run_[8 + irq * 8 + 7] = (u32)(d >> 32); } }
    if (mem && !dead) for (i = 0; i < 2; i++) if (dv[i].slot && dv[i].pipe[4].give) v_out(&dv[i], &dv[i].pipe[4]);
    BS->RestoreTPL(t);
}
static void timer(EFI_EVENT e, void *ctx) { drain(); }
static int wait_(volatile u32 *code, int ms) { u64 t = ticks_ms(); for (;;) { drain(); if (*code) return (int)*code; if (ticks_ms() - t > (u64)ms) return 0; if (ticks_ms() - t > 1 && free_()) fib_sleep(ticks_ms() + 1); else BS->Stall(20); } }

/* ---- beside the firmware ----
 * The firmware's driver keeps the controller, with all that hangs there. xHCI allows a second one next to it, as nearly everything is per device: our device has a place (slot), rings and memory of its own, and its events come on
 * a ring of their own (interrupter, 4.17). Only one thing is there once: the ring for orders. For each of our few orders (a place, a number, the pipes) the firmware's ring is paused as the standard has it (4.6.1.1: the controller then
 * says where it stopped), ours is put in its place with the order and a link back to that very spot, so the controller returns by itself and the firmware's next order is found as if nothing had been. Meanwhile
 * the firmware's timers are held off. The answer comes on the firmware's ring of events: it is taken from there before the firmware goes on.
 * Where anything looks different from what the standard says, nothing is changed. If the ring for orders were lost all the same, the firmware starts the controller anew, which brings everything back within seconds. */
static struct Kept { EFI_HANDLE h; u8 *mem; u64 seen, home; void *map; int home_c, never; } kept[4], *mine;      /* the memory stays ours until the PC is off: the controller has seen it */
static struct { u64 *seg; int n, s, i, c, all; } pk; static const char *no_;
/* The controller's addresses are those of the IOMMU, where the firmware has it on (dmawalk.h). In here all are the controller's; T() is where it is for us, there(): whether it is anywhere */
static u64 guard_, tab_;
static u64 host(u64 a) { return guard_ ? dma_walk(guard_, bus_ << 8 | dev_ << 3 | fn_, a) : a; }
static int there(u64 a) { u64 h = host(a); return h && mapped(h); }
static void guard(void) { u64 r = iommu_of(laihost_scan("IVRS", 0), bus_ << 8 | dev_ << 3 | fn_); guard_ = 0; if (r && mapped(r) && mapped(r + 0x18) && *(volatile u64 *)(r + 0x18) & 1) guard_ = *(volatile u64 *)r; }
#define T(a) ((volatile u32 *)host(a))
#define KIND(t) ((t)[3] >> 10 & 63)
#ifdef BT_OWN                                                          /* tests/vm/bluetooth.py dock: what goes wrong is read from a file */
static int fault(int k) { size_t n = 0; char *b = read_file("/home/fault", &n); int r = b && n && b[0] == '0' + k; free(b); return r; }
#define PAUSED 1                                                       /* QEMU does pause it, but never says that it is running (5.4.5), nor where it stopped */
#define TOLD (seen ? q : 0)
#else
#define PAUSED (op[6] >> 3 & 1)
#define TOLD 0
#define fault(k) 0
#endif
static u64 two(volatile u32 *r) { return r[0] | (u64)r[1] << 32; }
static volatile u64 *table(void) { return shared ? (volatile u64 *)tab_ : (volatile u64 *)PAGE(P_TAB); }
static int same(void) { u32 v = op[1]; return v != 0xffffffff && !(v & 0x1005) && op[0] & 1 && (two(op + 12) & ~63ULL) == table_; }      /* still running as we found it */
static volatile u32 *pk_e(void) { return T(pk.seg[pk.s * 2] + (u64)pk.i * 16); }
static int pk_len(int k) { return (int)(pk.seg[k * 2 + 1] & 0xffff); }
static void pk_on(void) { if (++pk.i == pk_len(pk.s)) { pk.i = 0; if (++pk.s == pk.n) pk.s = 0, pk.c ^= 1; } }
static void pk_back(void) { if (--pk.i < 0) { if (--pk.s < 0) pk.s = pk.n - 1, pk.c ^= 1; pk.i = pk_len(pk.s) - 1; } }
/* the firmware's ring of events: from where it has read to where the controller writes next */
static int pk_start(void) {
    u64 d = two(run_ + 14) & ~15ULL; int k, hit = 0; { u64 a = two(run_ + 12) & ~63ULL; pk.seg = (u64 *)(a && there(a) ? host(a) : 0); } pk.n = run_[10] & 0xffff; pk.all = 0; if (!pk.n || pk.n > 64 || !pk.seg) return 0;
    for (k = 0; k < pk.n; k++) { u64 b = pk.seg[k * 2] & ~63ULL; int l = pk_len(k); if (l < 16 || l > 4096 || !b || !there(b) || !there(b + l * 16 - 1)) return 0; if (d >= b && d < b + l * 16) pk.s = k, pk.i = (int)((d - b) / 16), hit = 1; pk.all += l; } if (!hit) return 0;
    pk.c = 0; pk_back(); pk.c = pk_e()[3] & 1; pk_on(); for (k = 0; k < pk.all && (int)(pk_e()[3] & 1) == pk.c; k++) pk_on(); return k < pk.all;
}
static int is_ours(u64 p) { u64 a; if (!mine) return 0; a = mine->seen + P_CMD * 4096; return p >= a && p < a + 4096; }
/* waits for an answer there: to the order at a, or (0) that the ring for orders stands still. Its code, or 0. The firmware must not come across what it did not ask for: EDK2's driver looks for the order in its own
 * memory (UsbHcGetHostAddrForPciAddr) and falls over when it is not there. So such an entry is made into one that every driver passes over, that the frame counter has gone round (6.4.2.8) */
#define PASSED 39
static int pk_wait(u64 a, u64 *at, int ms) {
    u64 t = ticks_ms(); for (;;) { while ((int)(pk_e()[3] & 1) == pk.c) { volatile u32 *e = pk_e(); int c; u64 p; fence(); c = e[2] >> 24; p = two(e) & ~15ULL; pk_on(); if (KIND(e) != 33 || !(c == 24 || is_ours(p))) continue; cmd_slot = e[3] >> 24; e[3] = PASSED << 10 | (e[3] & 1); fence(); if (a ? p == a && c != 24 : c == 24) { if (at) *at = p; return c; } }
        if (ticks_ms() - t > (u64)ms) return 0; BS->Stall(20); }
}
static int follow(u64 *p, int *c) { int k; for (k = 0; k < 4; k++) { volatile u32 *t = T(*p); if (!*p || !there(*p)) return 0; if (KIND(t) != 6 || (int)(t[3] & 1) != *c) return 1; if (t[3] & 2) *c ^= 1; *p = two(t) & ~15ULL; } return 0; }
/* where the firmware's next order will be, from the newest answer that is still to be seen */
static int newest(u64 *q, int *c) {
    int k, r = 0, s = pk.s, i = pk.i, cy = pk.c; for (k = 1; k < pk.all; k++) { volatile u32 *e; u64 p; pk_back(); e = pk_e(); if (!KIND(e)) break; p = two(e) & ~15ULL; if ((KIND(e) != 33 || e[2] >> 24 == 24) && !(KIND(e) == PASSED && is_ours(p))) continue;
        if (is_ours(p)) { *q = mine->home; *c = mine->home_c; r = *q != 0; } else if (p && there(p)) { *c = T(p)[3] & 1; *q = p + 16; r = follow(q, c); } break; } pk.s = s; pk.i = i; pk.c = cy;
#ifdef BT_OWN                                                          /* long gone under the drive's many events, and QEMU does not say it: what was seen last (xhci_watch) */
    { static u64 q_; static int c_; if (r) q_ = *q, c_ = *c; else if (q_) *q = q_, *c = c_, r = 1; }
#endif
    return r;
}
/* its answers are gone from the ring of events long since: from where it was led home after our last order, over all that it has ordered since, to the first entry that is not written yet */
static int onward(u64 *q, int *c) { int k; if (!mine || !mine->home) return 0; *q = mine->home; *c = mine->home_c; for (k = 0; k < 4096; k++) { if (!follow(q, c) || !there(*q)) return 0; if ((int)(T(*q)[3] & 1) != *c) return 1; *q += 16; } return 0; }
static int detour(int what, u64 a, u32 more) {
    u64 tpl, q = 0, p = 0, d = dev(cmd.t); int c = 0, qc = 0, on, seen, r = 0, f = fault(1) ? 1 : fault(2) ? 2 : fault(3) ? 3 : 0; volatile u32 *t = cmd.t; no_ = 0; tpl = BS->RaiseTPL(16);
    if (!same()) { dead = 1; no_ = "the firmware has started it anew"; goto out; } on = PAUSED; if (!pk_start()) { no_ = "its events cannot be read"; goto out; } seen = newest(&q, &qc); if (!on && !seen) seen = onward(&q, &qc);
    if (!on && !seen) { no_ = "it has had no orders yet"; goto out; } if (on) { op[6] = 2; op[7] = 0; if (!until(op + 6, 8, 0, 40)) { bell[0] = 0; no_ = "it does not pause"; goto out; } }      /* a ring that is not running can be exchanged right away */
    if (on && pk_wait(0, &p, 20) && (p || (p = TOLD))) { if (is_ours(p)) p = mine->home, c = mine->home_c; else if (!there(p) || !there(p - 16)) no_ = "it stopped nowhere"; else { c = KIND(T(p)) == 6 ? T(p - 16)[3] & 1 : !(T(p)[3] & 1); if (!follow(&p, &c)) no_ = "it stopped nowhere"; } if (!no_ && seen && (p != q || c != qc)) no_ = "it stopped elsewhere than it should"; }
    else if (seen) p = q, c = qc; else no_ = "it does not say where it stopped"; if (!no_ && (!p || !there(p) || (int)(T(p)[3] & 1) == c)) no_ = "an order is waiting there"; if (f == 1) no_ = "refused for the test";
    if (no_) { bell[0] = 0; if (mine->home && f != 1) lost = dead = 1; goto out; }      /* it goes on where it stopped */
    memset((void *)t, 0, 4096); t[0] = (u32)a; t[1] = (u32)(a >> 32); t[3] = what << 10 | more | 1; t[4] = t[16] = (u32)p; t[5] = t[17] = (u32)(p >> 32); t[7] = t[19] = 6 << 10 | (c ? 0 : 2) | 1; fence(); mine->home = p; mine->home_c = c;
    op[6] = (u32)d | 1; op[7] = (u32)(d >> 32); fence(); if (f != 2) bell[0] = 0; r = pk_wait(d, 0, 400); if (f == 3) lost = dead = 1, r = 0;
    if (!r) { no_ = "it does not answer"; dead = 1; op[6] = 4; op[7] = 0; r = until(op + 6, 8, 0, 1000); pk_wait(1, 0, 10); if (!r) lost = 1; else { r = 0; op[6] = (u32)(d + 64) | 1; op[7] = (u32)(d >> 32); fence(); bell[0] = 0; } }      /* taken back; the ring leads home */
out: BS->RestoreTPL(tpl); if (no_) klog("usb: beside the firmware: %s (order %d)\n", no_, what); return r;
}
static int order(int what, u64 a, u32 more) {                          /* one after the other: whoever waits here lets the others have their turn */
    static u64 busy; int c; while (busy > ticks_ms()) { if (!free_()) return 0; fib_sleep(ticks_ms() + 1); } if (dead) return 0; if (shared) return detour(what, a, more); busy = ticks_ms() + 1600; cmd_code = 0; trb(&cmd, a, 0, what << 10 | more); bell[0] = 0; c = wait_(&cmd_code, 1500); busy = 0; if (!c) dead = 1; return c;
}      /* 1: good; no answer at all: the controller is lost */
static volatile u32 *part(int page, int i) { return (void *)(PAGE(page) + (u64)i * (big ? 64 : 32)); }
/* after a refusal the pipe for questions stands still until it is told to go on (4.6.8, 4.6.10) */
static void mend(Dev *v, int late) { u32 w = (u32)v->slot << 24 | 1 << 16; order(late ? 15 : 14, 0, w); order(16, dev(v->ep0.t + v->ep0.at * 4) | v->ep0.cyc, w); }

/* a device: a question or an order (USB 2.0, 9.3). How much came or went, -1: refused, -2: no answer */
int xhci_ctl(int who, int type, int req, int val, int idx, void *d, int len, int ms) {
    Dev *v = &dv[who]; u8 *b; int in = type & 0x80, c; if (!v->slot || dead || len > 4096) return -1; b = PAGE(OWN(v, D_CTL)); v->ctl_code = v->ctl_left = 0; if (len && !in) memcpy(b, d, len);
    trb(&v->ep0, (u64)(type & 255) | (u64)(req & 255) << 8 | (u64)(val & 0xffff) << 16 | (u64)(idx & 0xffff) << 32 | (u64)len << 48, 8, 2 << 10 | 1 << 6 | (len ? in ? 3 << 16 : 2 << 16 : 0));
    if (len) trb(&v->ep0, dev(b), len, 3 << 10 | (in ? 1 << 16 | 4 : 0)); trb(&v->ep0, 0, 0, 4 << 10 | 1 << 5 | (len && in ? 0 : 1 << 16)); bell[v->slot] = 1; c = wait_(&v->ctl_code, ms); if (!v->slot || dead) return -1; if (c != 1) { mend(v, !c); return c ? -1 : -2; }
    len -= (int)v->ctl_left; if (len < 0) len = 0; if (len && in) memcpy(d, b, len); return len;
}
/* 1: gone. 0: refused. -1: the one before is still on its way, nothing was taken. One that is not gone after ms goes later, by itself: that counts as gone as well */
int xhci_out(int who, const u8 *d, int n, int ms) { Dev *v = &dv[who]; Pipe *p = &v->pipe[2]; int c; if (!v->slot || dead || !p->dci || n > 4096) return 0; if (v->busy && !who) { drain(); if (!v->out_code) return -1; v->busy = 0; } memcpy(p->buf, d, n); v->out_code = 0; v->busy = 1; trb(&p->r, dev(p->buf), n, 1 << 10 | 1 << 5); bell[v->slot] = p->dci; c = wait_(&v->out_code, ms); if (!c) return !who; v->busy = 0; return c == 1; }
/* the pipes, address 0 for one that is not there: 0 events, 1 data in, 2 data out (4.6.6, 6.2.3). every: how often events are asked for, as the device says it */
int xhci_pipes(int who, const int *addr, const int *max, int every) {
    Dev *v = &dv[who]; int i, top = 1, k; volatile u32 *in = part(P_INP, 0), *s; memset((void *)in, 0, 4096); in[1] = 1; if (v->speed == 3) k = every > 0 ? every - 1 : 3; else { for (k = 3; k < 10 && 1 << (k - 2) <= every; k++); } if (k > 10) k = 10;
    for (i = 0; i < 3; i++) { Pipe *p = &v->pipe[i]; volatile u32 *e; u64 a; memset(p, 0, sizeof *p); if (!addr[i]) continue; p->dci = (addr[i] & 15) * 2 + (addr[i] >> 7); p->max = max[i] ? max[i] : 16; p->type = i == 0 ? 7 : i == 1 ? 6 : 2; p->buf = PAGE(OWN(v, D_PIPE + i * 2 + 1)); ring_new(&p->r, OWN(v, D_PIPE + i * 2)); p->len = p->max > 1024 ? 1024 : p->max; p->n = 4096 / p->len; if (p->n > 16) p->n = 16;
        if (p->dci > top) top = p->dci; in[1] |= 1u << p->dci; e = part(P_INP, p->dci + 1); a = dev(p->r.t); e[0] = i ? 0 : k << 16; e[1] = 3 << 1 | p->type << 3 | p->max << 16; e[2] = (u32)a | 1; e[3] = (u32)(a >> 32); e[4] = p->max | (i ? 0 : p->max << 16); }
    s = part(P_INP, 1); for (i = 0; i < 4; i++) s[i] = part(OWN(v, D_CTX), 0)[i]; s[0] = (s[0] & 0x07ffffff) | (u32)top << 27; s[2] = (u32)irq << 22; s[3] = 0; if ((i = order(12, dev(in), (u32)v->slot << 24)) != 1) { klog("usb: the pipes are refused (%d)\n", i); return 0; } return 1;
}
int xhci_hear(int who, int i, void (*fn)(const u8 *, int n, int bad)) { int k; Dev *v = &dv[who]; Pipe *p = &v->pipe[i]; u64 t; if (!v->slot || dead || !p->dci) return 0; t = BS->RaiseTPL(8); if (!p->fn && fn) { p->fn = fn; for (k = 0; k < p->n; k++) refill(p, k); bell[v->slot] = p->dci; } else p->fn = fn; BS->RestoreTPL(t); return 1; }

/* ---- a device of the firmware ----
 * Its driver may be slow: one was seen that needs 5 ms for each question, holds everything up meanwhile, and a chip that gets its program has 4000 of them. Or it does not bring what the device sends. So the pipes of the device are lent to
 * us: each is stopped, and pointed to a ring of ours. The firmware knows nothing of it, as the answers come on our ring of events (each entry says where to). Then they are put back to the very entries where they stood (4.6.9, 4.6.10).
 * Meanwhile nobody may use the device through the firmware. addr, max: its pipes, as for xhci_pipes() */
static volatile u32 *v_ctx(Dev *v, int dci) { u64 a = table()[v->slot]; volatile u32 *c = shared ? T(a) : (volatile u32 *)PAGE(OWN(v, D_CTX)); return (volatile u32 *)((u8 *)c + dci * (big ? 64 : 32)); }
static int still(Dev *v, int dci) { u32 w = (u32)v->slot << 24 | (u32)dci << 16; int s = v_ctx(v, dci)[0] & 7; if (s == 1) order(15, 0, w); else if (s == 2) order(14, 0, w); return (v_ctx(v, dci)[0] & 7) == 3; }      /* 1 it runs, 2 it was refused something, 3 it stands still */
int xhci_lend(int who, const int *addr, const int *max) {
    Dev *v = &dv[who]; Ring *r; int i, k, d; u64 t; if (!v->guest || dead || !same()) return 0; if (v->lent) return 1; for (i = 0; i < 4; i++) { d = i ? (addr[i - 1] & 15) * 2 + (addr[i - 1] >> 7) : 1; if (!still(v, d)) { klog("usb: pipe %d does not stop (state %u)\n", d, v_ctx(v, d)[0] & 7); return 0; } v->home[i] = two(v_ctx(v, d) + 2); if (!there(v->home[i] & ~15ULL)) return 0; }
    t = BS->RaiseTPL(8); memset(v->pipe, 0, 3 * sizeof(Pipe)); for (i = 0; i < 3; i++) { Pipe *p = &v->pipe[i]; p->dci = (addr[i] & 15) * 2 + (addr[i] >> 7); p->max = max[i]; p->type = i == 0 ? 7 : i == 1 ? 6 : 2; p->buf = PAGE(OWN(v, D_PIPE + i * 2 + 1)); ring_new(&p->r, OWN(v, D_PIPE + i * 2)); p->len = p->max > 1024 ? 1024 : p->max; p->n = 4096 / p->len; if (p->n > 16) p->n = 16; } BS->RestoreTPL(t); ring_new(&v->ep0, OWN(v, D_EP0)); v->busy = 0; fence();
    for (v->lent = 1, i = 0; i < 4; i++) { d = i ? v->pipe[i - 1].dci : 1; r = i ? &v->pipe[i - 1].r : &v->ep0; if ((k = order(16, dev(r->t) | 1, (u32)v->slot << 24 | (u32)d << 16)) != 1) { klog("usb: pipe %d stays where it is (%d)\n", d, k); xhci_return(who); return 0; } } return 1;
}
void xhci_return(int who) {                                            /* if that fails nothing gets to the device any more, so the firmware has to start its controller anew */
    Dev *v = &dv[who]; int i, k = 0, d; if (!v->lent) return; v->lent = 0; for (i = 0; i < 3; i++) v->pipe[i].fn = 0; for (i = 0; i < 4 && !dead && same(); i++) { d = i ? v->pipe[i - 1].dci : 1; if (!still(v, d) || (k = order(16, v->home[i], (u32)v->slot << 24 | (u32)d << 16)) != 1) { klog("usb: pipe %d does not go back (%d, state %u)\n", d, k, v_ctx(v, d)[0] & 7); lost = dead = 1; } }
}
/* The pipes for voices: addr, max and every (as the device says it) for in and out. The device has been told already to use them (SET_INTERFACE). addr 0: away with them. fn gets what came: nothing and bad for a time that was lost.
 * give puts the next one in place, us is how long that time is; 0 is fine, then nothing is said in it. Both are called out of turn (TPL 8) */
static int v_config(Dev *v, u32 less, u32 more, int top) {
    volatile u32 *in = part(P_INP, 0), *s = part(P_INP, 1), *o = v_ctx(v, 0); int i, c, was = o[0] >> 27; in[0] = less; in[1] = more | 1; for (i = 0; i < 8; i++) s[i] = o[i]; if (top > was) was = top; s[0] = (s[0] & 0x07ffffff) | (u32)was << 27; if (!v->guest) s[2] = (u32)irq << 22; s[3] = 0; fence(); c = order(12, dev(in), (u32)v->slot << 24); return c;
}
/* the firmware's device: what happens in a pipe without belonging to an entry (it ran dry) must be told to us, not to the firmware, whose driver would not know what to do with it (6.2.2, 4.6.7) */
static int v_told(Dev *v, int to) { volatile u32 *in = part(P_INP, 0), *s = part(P_INP, 1), *o = v_ctx(v, 0); int i; memset((void *)in, 0, 4096); in[1] = 1; for (i = 0; i < 8; i++) s[i] = o[i]; s[2] = (s[2] & 0x003fffff) | (u32)to << 22; s[3] = 0; fence(); return order(13, dev(in), (u32)v->slot << 24); }
int xhci_voice(int who, const int *addr, const int *max, const int *every, void (*fn)(const u8 *, int n, int bad), int (*give)(u8 *, int max, int us)) {
    Dev *v = &dv[who]; int i, k, c, top = 1; u32 less = 0, more = 0; u64 t; Pipe *p; if (!v->slot || dead) return 0; t = BS->RaiseTPL(8); for (i = 3; i < 5; i++) v->pipe[i].fn = 0, v->pipe[i].give = 0; BS->RestoreTPL(t);
    for (i = 3; i < 5; i++) { p = &v->pipe[i]; if (p->dci) { if ((v_ctx(v, p->dci)[0] & 7) == 1) order(15, 0, (u32)v->slot << 24 | (u32)p->dci << 16); if ((v_ctx(v, p->dci)[0] & 7) == 1) { klog("usb: voices: pipe %d does not stop\n", p->dci); return 0; } if (v_ctx(v, p->dci)[0] & 7) less |= 1u << p->dci; } }      /* stopped first: only a pipe that stands still may go (4.3.6) */
    if (!addr[0] || !addr[1]) { int was = v->pipe[3].dci; c = less ? v_config(v, less, 0, 1) : 1; if (c != 1) return 0; memset(&v->pipe[3], 0, 2 * sizeof(Pipe)); if (was && v->guest && !dead) v_told(v, 0); return 1; }
    if (v->guest && (c = v_told(v, irq)) != 1) klog("usb: voices: who is told stays as it is (%d)\n", c); memset((void *)part(P_INP, 0), 0, 4096); memset(&vo_, 0, sizeof vo_);
    for (i = 3; i < 5; i++) { volatile u32 *e; u64 a; p = &v->pipe[i]; memset(p, 0, sizeof *p); p->max = max[i - 3] & 0x7ff; if (p->max > VLEN || !p->max) return 0; p->dci = (addr[i - 3] & 15) * 2 + (addr[i - 3] >> 7); p->type = addr[i - 3] & 0x80 ? 5 : 1; p->len = VLEN; p->n = VN; p->buf = PAGE(OWN(v, D_PIPE + i * 2 + 1)); ring_new(&p->r, OWN(v, D_PIPE + i * 2));
        k = every[i - 3]; if (k < 1) k = 1; if (k > 13) k = 13; k = v->speed == 3 ? k - 1 : k + 2; p->every = 125 << k; more |= 1u << p->dci; if (v_ctx(v, p->dci)[0] & 7) less |= 1u << p->dci; if (p->dci > top) top = p->dci;      /* how often: a power of two of 125 us (6.2.3.6) */
        e = part(P_INP, p->dci + 1); a = dev(p->r.t); e[0] = k << 16; e[1] = p->type << 3 | p->max << 16; e[2] = (u32)a | 1; e[3] = (u32)(a >> 32); e[4] = p->max | p->max << 16; }
    c = v_config(v, less, more, top); klog("usb: voices: pipes %d and %d, %d and %d bytes every %d us, %s: %s (%d), state %x %x\n", v->pipe[3].dci, v->pipe[4].dci, v->pipe[3].max, v->pipe[4].max, v->pipe[3].every, !shared ? "a controller of ours" : v->guest ? "at the firmware's device" : "beside the firmware", c == 1 ? "granted" : c == 7 || c == 8 ? "no room on the bus" : "refused", c, v_ctx(v, v->pipe[3].dci)[0] & 7, v_ctx(v, v->pipe[4].dci)[0] & 7);
    if (c != 1) { memset(&v->pipe[3], 0, 2 * sizeof(Pipe)); return 0; } t = BS->RaiseTPL(8); p = &v->pipe[3]; p->fn = fn; while (p->out < VN - 1) v_in(p); fence(); bell[v->slot] = p->dci; v->pipe[4].give = give; v_out(v, &v->pipe[4]); BS->RestoreTPL(t); return 1;
}
/* how that went, for the log. Gives how many times something came */
int xhci_voiced(char *o, int n) { snprintf(o, n, "USB in %u, %u of them empty, ran dry %u; out %u, %u of them empty, ran dry %u; missed %u, failed %u (%u), passed over %u, strange %u", vo_.in, vo_.in_none, vo_.in_dry, vo_.out, vo_.out_none, vo_.out_dry, vo_.missed, vo_.bad, vo_.code, vo_.gone, vo_.odd); return (int)(vo_.in - vo_.in_none); }

/* ---- the controller ---- */
static u32 pci(int o) { return laihost_pci_readd(0, (u8)bus_, (u8)dev_, (u8)fn_, (u16)o); }
static void pci_set(int o, u32 v) { laihost_pci_writed(0, (u8)bus_, (u8)dev_, (u8)fn_, (u16)o, v); }
static int look_at(void) { u64 bar = pci(0x10); if (bar & 4) bar |= (u64)pci(0x14) << 32; bar &= ~15ULL; if (!(pci(4) & 2) || !bar || !mapped(bar) || !mapped(bar + 0x1000) || !mapped(bar + 0x3000)) return 0; cap = (void *)bar; if (cap[0] == 0xffffffff) return 0; op = (void *)(bar + (cap[0] & 255)); nports = cap[1] >> 24; big = cap[4] >> 2 & 1; run_ = (void *)(bar + (cap[6] & ~31u)); bell = (void *)(bar + (cap[5] & ~3u)); return 1; }
static void handover(int ours) {                                      /* between the firmware and us (4.22.1) */
    volatile u32 *x; int n = 0; u32 o = cap[4] >> 16; for (x = cap + o; o && n++ < 64 && mapped((u64)x); o = *x >> 8 & 255, x += o) if ((*x & 255) == 1) { if (ours) { *x |= 1 << 24; if (!until(x, 1 << 16, 0, 1000)) { klog("usb: the firmware holds on to the controller\n"); *x &= ~(1u << 16); } legacy = x[1]; x[1] = (legacy & 0x000E1FEE) | 0xE0000000; } else { x[1] = legacy & 0xE011; *x &= ~(1u << 24); } return; }
}
static int halt(void) { op[0] &= ~1u; if (!until(op + 1, 1, 1, 100)) return 0; op[0] = 2; BS->Stall(1000); return until(op, 2, 0, 1000) && until(op + 1, 1 << 11, 0, 1000); }
static void drop_(Dev *v);
/* ours alone, and something new at another port of it, a dock for example: the firmware must have it back, or that would not work. What was there before does not count */
static void crowd(void) { int p; if (!hand || shared || dead || !cap || !had) return; for (p = 0; p < nports && p < 64; p++) if (op[0x100 + p * 4] & 1 && !(had >> p & 1) && !(dv[0].slot && dv[0].port == p) && !(dv[1].slot && dv[1].port == p)) { klog("usb: something new at port %d of %02x:%02x.%d\n", p + 1, bus_, dev_, fn_); dead = 1; return; } }
int xhci_there(int who) { crowd(); if (hand && shared && dv[who].guest && !same()) dead = 1; return hand && !dead && dv[who].slot != 0; }
void xhci_poll(void) { drain(); }
/* for usbport.c: 0 we have nothing to do with this controller; 1 something of ours hangs there (port -1), or at this port; 2 it is ours alone just now, or we look around there */
static u64 finding; static int finder, closing;                                 /* one looks around, which takes a while: until when at most, and who. closing: the firmware gets the controller back just now */
int xhci_uses(EFI_HANDLE h, int port) { if (h != hand) return 0; if (!shared || closing || ticks_ms() < finding) return 2; { int i; if (iso_.slot && (port < 0 || iso_.place == port)) return 1; for (i = 0; i < EARS; i++) if (ear[i].slot && (port < 0 || (int)ear[i].place == port)) return 1; } return port < 0 ? dv[0].slot || dv[1].slot : (dv[0].slot && dv[0].port == port) || (dv[1].slot && dv[1].port == port); }
/* does not need its device any more. Without another one the controller goes back: the firmware starts it anew */
static void close_(int who) {
    u64 t; if (!hand || closing) return; drop_(&dv[who]); if ((dv[!who].slot || ears()) && !dead) return; if (shared && ears() && same()) lost = 1;      /* pipes that do not go back: only a new start brings them to the firmware */
    if (iso_.slot) { void (*f)(const u8 *, int) = iso_.fn; t = BS->RaiseTPL(8); memset(&iso_, 0, sizeof iso_); BS->RestoreTPL(t); f(0, -1); }
    { int i; for (i = 0; i < EARS; i++) if (ear[i].slot) { Ear e; t = BS->RaiseTPL(8); e = ear[i]; memset(&ear[i], 0, sizeof e); BS->RestoreTPL(t); e.fn(e.ctx, 0, 0, 1); } } if (tick) { BS->SetTimer(tick, 0, 0); BS->CloseEvent(tick); tick = 0; }
    if (shared) { int ok = same(); if (ok) run_[8 + irq * 8 + 2] = 0; if (dead && ok) mine->never = 1; mem = 0; if (lost) { klog("usb: %02x:%02x.%d is started anew by the firmware\n", bus_, dev_, fn_); BS->DisconnectController(hand, 0, 0); BS->ConnectController(hand, 0, 0, 1); } memset(dv, 0, sizeof dv); shared = irq = lost = 0; hand = 0; cap = 0; return; }
    dead = closing = 1; if (cap) { halt(); handover(0); } t = BS->RaiseTPL(8); memset(dv, 0, sizeof dv); BS->RestoreTPL(t);
    if (mem) { u8 *m = mem; mem = 0; if (mapping) io->Unmap(io, mapping); io->Free(io, pages, m); mapping = 0; } fib_doing("the firmware starts the USB controller again"); BS->ConnectController(hand, 0, 0, 1); hand = 0; cap = 0; had = closing = 0; klog("usb: %02x:%02x.%d is the firmware's again\n", bus_, dev_, fn_);
}
void xhci_close(int who) { if (ticks_ms() < finding && finder != who) { if (hand) drop_(&dv[who]); return; } close_(who); }
/* beside the firmware's driver. 0, or why not; then nothing has changed */
static const char *beside(void) {
    int k, n = cap[1] >> 8 & 0x7ff; u64 bytes = FIXED * 4096ULL, *seg; void *p = 0; for (k = 0; k < 4 && kept[k].h && kept[k].h != hand; k++); if (k == 4) return "too many controllers"; mine = &kept[k]; if (mine->never) return "it did not go well before";
    table_ = two(op + 12) & ~63ULL; guard(); if (!same() || !table_ || !(op[2] & 1) || !(op[14] & 255)) return "it is not running"; if (n > 8) n = 8; for (irq = 1; irq < n && run_[8 + irq * 8 + 2] & 0xffff; irq++); if (irq >= n) return irq = 0, "it has no second ring for events";
    if (!mine->mem) { u64 all = bytes; if (EFI_ERR(io->Allocate(io, 0, 4, FIXED, &p, 0)) || !p) return irq = 0, "no memory for it"; if (EFI_ERR(io->Map(io, 2, p, &all, &mine->seen, &mine->map)) || all < bytes) { io->Free(io, FIXED, p); return irq = 0, "its memory is refused"; } mine->h = hand; mine->mem = p; mine->home = 0; }
    klog("usb: %s, its table at %llx is %llx here, our memory at %llx is %llx, should be %llx\n", guard_ ? "the firmware uses the IOMMU" : "no IOMMU", (unsigned long long)table_, (unsigned long long)host(table_), (unsigned long long)mine->seen, (unsigned long long)host(mine->seen), (unsigned long long)mine->mem);
    if (host(mine->seen) != (u64)mine->mem || host(mine->seen + bytes - 1) != (u64)mine->mem + bytes - 1) return irq = 0, "the IOMMU is not understood"; if (!there(table_) || !there(table_ + 2047)) return irq = 0, "its memory is elsewhere"; tab_ = host(table_);      /* ours is the proof that the others are found too */
    for (n = 0, k = 1; k <= (int)(op[14] & 255); k++) { u64 a = ((u64 *)tab_)[k]; if (a && !there(a)) return irq = 0, "a device of it is elsewhere"; n += a != 0; } if (!n) return irq = 0, "its devices are not to be seen";
    mem = mine->mem; seen_at = mine->seen; memset(mem, 0, bytes); shared = 1; dead = lost = 0; memset(dv, 0, sizeof dv); cmd.t = (void *)PAGE(P_CMD); ev = (void *)PAGE(P_EV); ev_at = 0; ev_cyc = 1; seg = (u64 *)PAGE(P_TAB) + 320; seg[0] = dev(ev); seg[1] = 256; fence();
    { volatile u32 *r = run_ + 8 + irq * 8; r[2] = 1; r[6] = (u32)dev(ev) | 8; r[7] = (u32)(dev(ev) >> 32); r[4] = (u32)dev(seg); r[5] = (u32)(dev(seg) >> 32); }
    if (order(23, 0, 0) != 1) return no_ ? no_ : "it takes no orders"; if (EFI_ERR(BS->CreateEvent(0x80000200, 8, timer, 0, &tick))) { tick = 0; return "no timer for it"; } BS->SetTimer(tick, 1, 10000); return 0;
}
static const char *begin_(void) {
    u32 v; int i, scr; u64 bytes, ok = 0; void *p = 0; fib_doing("the firmware lets go of the USB controller"); if (EFI_ERR(BS->DisconnectController(hand, 0, 0))) return cap = 0, "the firmware does not let go of it"; nap(1); fib_doing("a USB controller of our own"); if (!EFI_ERR(io->Attributes(io, 4, 0, &ok))) io->Attributes(io, 2, ok & 0x600, 0); pci_set(4, (pci(4) & 0xffff) | 6);
    if (!look_at()) { cap = 0; return "it is not to be seen"; } handover(1); if (!halt()) return "it does not stop"; scr = (cap[2] >> 21 & 31) << 5 | cap[2] >> 27; if (scr > 500 || !(op[2] & 1)) return "it wants more memory than it should"; pages = FIXED + scr; bytes = pages * 4096;
    if (EFI_ERR(io->Allocate(io, 0, 4, pages, &p, 0)) || !p) return "no memory for it"; mem = p; memset(mem, 0, bytes); if (EFI_ERR(io->Map(io, 2, p, &bytes, &seen_at, &mapping)) || bytes < pages * 4096) return "its memory is refused";
    { u64 *tab = (u64 *)PAGE(P_TAB), *s = (u64 *)PAGE(P_SCR), *seg = tab + 320; for (i = 0; i < scr; i++) s[i] = dev(PAGE(FIXED + i)); if (scr) tab[0] = dev(s); ring_new(&cmd, P_CMD); ev = (void *)PAGE(P_EV); ev_at = 0; ev_cyc = 1; seg[0] = dev(ev); seg[1] = 256; fence(); v = cap[1] & 255; op[14] = v; op[12] = (u32)dev(tab); op[13] = (u32)(dev(tab) >> 32); op[6] = (u32)dev(cmd.t) | 1; op[7] = (u32)(dev(cmd.t) >> 32);
      run_[8 + 2] = 1; run_[8 + 6] = (u32)dev(ev) | 8; run_[8 + 7] = (u32)(dev(ev) >> 32); run_[8 + 4] = (u32)dev(seg); run_[8 + 5] = (u32)(dev(seg) >> 32); }
    dead = 0; shared = irq = 0; memset(dv, 0, sizeof dv); op[0] = 1; if (!until(op + 1, 1, 0, 100)) return "it does not run"; for (i = 0; i < nports; i++) if (!(op[0x100 + i * 4] & 1 << 9)) op[0x100 + i * 4] = 1 << 9; if (EFI_ERR(BS->CreateEvent(0x80000200, 8, timer, 0, &tick))) { tick = 0; return "no timer for it"; } BS->SetTimer(tick, 1, 10000);
    if ((i = order(23, 0, 0)) != 1) { static char o[60]; snprintf(o, sizeof o, "it takes no orders (%d, state %x)", i, op[1]); return o; } return 0;
}
#define KEEP 0x0E00C200                                                /* of a port's register: the bits that may be written back; others mean something when a 1 is written (5.4.8) */
static void drop_(Dev *v) {
    if (v->guest) { static const int none[2]; u64 t; if (v->pipe[3].dci && !dead && same()) xhci_voice((int)(v - dv), none, none, none, 0, 0); xhci_return((int)(v - dv)); t = BS->RaiseTPL(8); memset(v, 0, sizeof *v); BS->RestoreTPL(t); return; }      /* its place and its port are the firmware's */
    if (v->slot) { order(10, 0, (u32)v->slot << 24); if (!shared || (!dead && same())) table()[v->slot] = 0; }
    { u64 t = BS->RaiseTPL(shared ? 16 : 8); if (shared && v->speed && same()) { volatile u32 *p = op + 0x100 + v->port * 4; *p = (*p & KEEP) | 2; until(p, 2, 0, 10); *p = (*p & KEEP) | 0xFE0000; } memset(v, 0, sizeof *v); BS->RestoreTPL(t); }      /* off again, as the firmware had left it */
}
/* starts a port. The firmware must not see that something changed there, or it would try the same: so its timers wait until the marks are gone */
/* A start takes some 50 ms by the standard (USB 2.0, 7.1.7.5): the first half of it needs no watching, unless this controller is one of the quick ones */
static int port_on(volatile u32 *p) { u64 t = shared ? BS->RaiseTPL(16) : 0; int ok; *p = (*p & KEEP) | 1 << 4; if (shared) { ok = until(p, 1 << 4, 0, 3); if (!ok) { BS->RestoreTPL(t); nap(20); t = BS->RaiseTPL(16); } ok = until(p, 1 << 4, 0, 80) && until(p, 2, 2, 20); } else ok = until(p, 1 << 4, 0, 500) && until(p, 2, 2, 200); if (ok || shared) *p = (*p & KEEP) | 0xFE0000; if (shared) BS->RestoreTPL(t); return ok; }
/* one device: its port is started, it gets a number and says who it is. 0, or what went wrong */
static const char *greet(Dev *v, int port, u8 *d) {
    static char o[80]; volatile u32 *p = op + 0x100 + port * 4, *in, *s, *e; int c, max, turn; u64 a;
    for (turn = 0; turn < 3; turn++) { drop_(v); if (dead) return "the controller does not answer any more"; if (!port_on(p)) { snprintf(o, sizeof o, "does not start (%x)", *p); continue; } nap(turn ? 100 : 20);
        v->speed = *p >> 10 & 15; v->port = port; max = v->speed == 3 ? 64 : v->speed > 3 ? 512 : 8; if ((c = order(9, 0, 0)) != 1 || !cmd_slot) { snprintf(o, sizeof o, "no place for it (%d)", c); continue; } v->slot = cmd_slot; memset(PAGE(OWN(v, D_CTX)), 0, 4096); ring_new(&v->ep0, OWN(v, D_EP0)); table()[v->slot] = dev(PAGE(OWN(v, D_CTX))); fence();
        in = part(P_INP, 0); memset((void *)in, 0, 4096); in[1] = 3; s = part(P_INP, 1); s[0] = 1u << 27 | v->speed << 20; s[1] = (port + 1) << 16; s[2] = (u32)irq << 22; e = part(P_INP, 2); a = dev(v->ep0.t); e[1] = 3 << 1 | 4 << 3 | max << 16; e[2] = (u32)a | 1; e[3] = (u32)(a >> 32); e[4] = 8; fence();
        if ((c = order(11, dev(in), (u32)v->slot << 24)) != 1) { snprintf(o, sizeof o, "takes no number (%d, %x)", c, *p); continue; } nap(10); memset(d, 0, 18); if (xhci_ctl(v - dv, 0x80, 6, 0x100, 0, d, 8, 500) < 8 || d[1] != 1) { snprintf(o, sizeof o, "has a number, but gives no answer (%d)", (int)v->ctl_code); continue; }
        if (v->speed == 1 && d[7] != max && d[7] >= 8) { memset((void *)in, 0, 4096); in[1] = 2; e[1] = 3 << 1 | 4 << 3 | d[7] << 16; order(13, dev(in), (u32)v->slot << 24); }
        if (xhci_ctl(v - dv, 0x80, 6, 0x100, 0, d, 18, 500) == 18) return 0; strcpy(o, "gives half an answer"); }
    return o;
}
#define SAY(...) do { k += snprintf(say + k, n - k, __VA_ARGS__); if (k > n - 1) k = n - 1; } while (0)
/* is the port in use by the firmware? */
#ifdef BT_OWN                                                          /* tests/vm/bluetooth.py own, dock: at the controller there, as if the firmware had not started the last port with something of full speed, which is the chip */
static int off_(void) { int p, l = -1; if (fn_ == 0 && dev_ == BT_OWN) for (p = 0; p < nports; p++) if (op[0x100 + p * 4] & 1 && (op[0x100 + p * 4] >> 10 & 15) == 1) l = p; return l; }
static int taken(int p, u32 s) { return s & 2 && p != off_(); }
#else
#define taken(p, s) ((s) & 2)
#endif
/* is the wanted one at a port of our controller? *left: how many were asked; *odd: how many of them did not say who they are */
extern int fp_seen;
static int ports_(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int k, int *left, int *odd) {
    int p, found = 0; const char *bad; u32 s; Dev *v = &dv[who], *w = &dv[!who]; *left = *odd = 0;
#ifdef BT_OWN
    if (shared && (p = off_()) >= 0) { int i; for (i = 1; i <= (int)(op[14] & 255); i++) { u64 a = table()[i]; if (a && (a < seen_at || a >= seen_at + FIXED * 4096) && (T(a)[1] >> 16 & 255) == p + 1 && !(T(a)[0] & 0xfffff)) { order(10, 0, (u32)i << 24); table()[i] = 0; klog("usb: test, port %d is nobody's\n", p + 1); } } }
#endif
    for (p = 0; p < nports && !found; p++) { u8 d[18]; s = op[0x100 + p * 4]; if (!(s & 1) || (s >> 10 & 15) > 3 || (w->slot && w->port == p) || (shared && taken(p, s))) continue; ++*left; bad = greet(v, p, d); if (bad) { ++*odd; SAY("\n            port %d %s", p + 1, bad); klog("usb: port %d %s\n", p + 1, bad); if (dead) break; continue; }
        if (d[8] == 0x7a && d[9] == 0x1c && d[10] == 0x76 && d[11] == 5) fp_seen = 1; found = is(v->speed, d); SAY("\n            port %d %04x:%04x, class %02x/%02x/%02x%s", p + 1, d[8] | d[9] << 8, d[10] | d[11] << 8, d[4], d[5], d[6], !found ? "" : who ? ", fingerprints" : ", Bluetooth"); klog("usb: port %d is %04x:%04x%s\n", p + 1, d[8] | d[9] << 8, d[10] | d[11] << 8, !found ? "" : who ? ", fingerprints" : ", Bluetooth"); }
    if (!found) drop_(v); return found;
}
static void ears_back(void);
/* what was found at a controller in vain. As long as the same ports have something it is not asked again: taking it and giving it back holds up everything for a second */
static struct { EFI_HANDLE h; u64 ports; int who; char text[200]; } vain[8];
/* our driver beside the firmware's at the controller h. 0, or why not */
static const char *join(int who, EFI_HANDLE h) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; static char o[90]; const char *bad; u64 w[4];
    if (hand && !dead && hand != h) { if (dv[!who].slot) return "our driver is busy at another USB controller"; ears_back(); close_(who); } if (hand && dead) close_(who);
    if (!hand) { io = proto(h, g); if (!io || EFI_ERR(io->Where(io, w, w + 1, w + 2, w + 3)) || w[0]) return "its USB controller is not on PCI"; bus_ = (int)w[1]; dev_ = (int)w[2]; fn_ = (int)w[3]; if (pci(8) >> 8 != 0x0C0330 || !look_at()) { cap = 0; return "its USB controller is of an older kind"; } hand = h; if ((bad = beside())) { snprintf(o, sizeof o, "beside the firmware: %s", bad); if (shared) close_(who); hand = 0; cap = 0; return o; } } return 0;
}
/* A device that the firmware's driver has at the controller h: which place it has there is seen by its pipes (dci, type, max for each of n, 0 at the end), as the firmware numbers devices in its own way. Only when exactly one fits it is taken.
 * It stays the firmware's. 0: good, otherwise why not */
const char *xhci_guest(int who, EFI_HANDLE h, const int (*pipes)[3]) {
    static char o[90]; const char *bad; int k, i, n = 0, s = 0; Dev *v = &dv[who]; while (ticks_ms() < finding || closing) { if (!fib_on()) return "the USB controllers are being searched"; fib_sleep(ticks_ms() + 20); }
    if ((bad = join(who, h))) return bad;
    if (!shared) return "the controller is ours, and the device is not"; for (k = 1; k <= (int)(op[14] & 255); k++) { u64 a = table()[k]; volatile u32 *c; int fits = 1; if (!a || (a >= seen_at && a < seen_at + FIXED * 4096) || !there(a) || !there(a + 2047)) continue; c = T(a);
        for (i = 0; pipes[i][0]; i++) { volatile u32 *e = (volatile u32 *)((volatile u8 *)c + pipes[i][0] * (big ? 64 : 32)); if (!(e[0] & 7) || (int)(e[1] >> 3 & 7) != pipes[i][1] || (int)(e[1] >> 16) != pipes[i][2]) fits = 0; } if (fits) n++, s = k; }
    if (n != 1) { snprintf(o, sizeof o, "%s", n ? "several devices look like the chip" : "the chip is not in the controller's list"); if (!dv[!who].slot) close_(who); return o; }
    v->guest = 1; v->slot = s; v->speed = T(table()[s])[0] >> 20 & 15; v->port = (T(table()[s])[1] >> 16 & 255) - 1; klog("usb: the chip has place %d at %02x:%02x.%d, port %d, speed %d, and stays the firmware's\n", s, bus_, dev_, fn_, v->port + 1, v->speed); return 0;
}
/* Looks at every controller that has something at a port which nobody uses; when one is ours already, only at that. First beside the firmware, where something is in use, for that disturbs nobody; then those that nobody uses, which are taken over.
 * is(): is this one wanted? It may ask it more. *busy: how many were left alone because something else is in use there */
static int find_(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy) {
    EFI_GUID g = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_HANDLE *h; u64 m = 0, i, w[4], here; int k = 0, k0, p, idle, used, left, odd, turn, x, found = 0; const char *bad; u32 s; if (!dv[0].slot && !dv[1].slot) ears_back(); if (hand && !dead) { SAY("%02x:%02x.%d, ours already: ", bus_, dev_, fn_); return ports_(who, is, say, n, k, &left, &odd); } if (hand) close_(who); if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) return 0;
    for (turn = 0; turn < 2 && !found; turn++) for (i = 0; i < m && !found; i++) { io = proto(h[i], g); if (!io || EFI_ERR(io->Where(io, w, w + 1, w + 2, w + 3)) || w[0]) continue; bus_ = (int)w[1]; dev_ = (int)w[2]; fn_ = (int)w[3]; if (pci(8) >> 8 != 0x0C0330 || !look_at()) continue;
        for (x = 0; x < 2; x++) { int fresh = 0; for (p = idle = used = 0, here = 0; p < nports; p++) { s = op[0x100 + p * 4]; if (s & 1) { here |= 1ULL << (p & 63); if (taken(p, s)) used++; else if ((s >> 10 & 15) < 4) idle++, fresh |= s >> 17 & 1; } }
            if (!fresh || x) break; nap(2500); }      /* something may just have been plugged in: the firmware, which looks once a second, comes first */
#ifdef BT_OWN
        if (fn_ == 0 && dev_ == BT_OWN && used == 1) { for (p = x = 0; p < nports; p++) s = op[0x100 + p * 4], x += s & 1 && (s >> 10 & 15) == 1; if (x < 2) idle += used, used = 0; }      /* one mouse of high speed beside it (own); a hub is of full speed (dock) */
#endif
        if (idle && !used != turn) continue; if (!idle && turn) continue; SAY("%s%02x:%02x.%d, %d ports: ", k ? "\n          " : "", bus_, dev_, fn_, nports); if (!idle) { SAY("%d in use, no other", used); continue; } if (used) SAY("%d in use, %d not started: ", used, idle); k0 = k;
        for (x = 0; x < 4 && !(kept[x].h == h[i] && kept[x].never); x++); if (!used && x < 4) { SAY("left alone, it did not go well before"); ++*busy; continue; }      /* the firmware has just started it anew, and what hangs there is not back yet: that is not ours */
        for (x = 0; x < 7 && vain[x].h && vain[x].h != h[i]; x++); if (vain[x].h == h[i] && vain[x].ports == here && vain[x].who >> who & 1) { SAY("%s", vain[x].text); continue; }
        hand = h[i]; if (used) { if ((bad = beside())) { SAY("left alone, %s", bad); klog("usb: %02x:%02x.%d left alone, %s\n", bus_, dev_, fn_, bad); if (shared) close_(who); hand = 0; cap = 0; ++*busy; continue; } klog("usb: beside the firmware at %02x:%02x.%d, %d in use, %d not started\n", bus_, dev_, fn_, used, idle); SAY("beside the firmware"); }
        else { klog("usb: taking %02x:%02x.%d, %d not started\n", bus_, dev_, fn_, idle); had = 0; if ((bad = begin_())) { SAY("%s", bad); klog("usb: %s\n", bad); close_(who); continue; } nap(300); }
        found = ports_(who, is, say, n, k, &left, &odd); k = (int)strlen(say); if (!left) SAY("nothing there any more"); if (found) { if (!shared) for (had = here, p = 0; p < nports && p < 64; p++) if (op[0x100 + p * 4] & 1) had |= 1ULL << p; break; }
        if (left && !odd) { if (vain[x].h != h[i] || vain[x].ports != here) vain[x].who = 0; vain[x].h = h[i]; vain[x].ports = here; vain[x].who |= 1 << who; snprintf(vain[x].text, sizeof vain[x].text, "%s", say + k0); } close_(who); }
    BS->FreePool(h); return found;
}
#ifdef BT_OWN
void xhci_watch(void) { int b = bus_, d = dev_, f = fn_, c; u64 q, t; if (hand || ticks_ms() < finding) return; bus_ = fn_ = 0; dev_ = BT_OWN; t = BS->RaiseTPL(16); if (pci(8) >> 8 == 0x0C0330 && look_at() && pk_start()) newest(&q, &c); BS->RestoreTPL(t); cap = 0; bus_ = b; dev_ = d; fn_ = f; }
#endif
int xhci_find(int who, int (*is)(int speed, const u8 *dev), char *say, int n, int *busy) {
    int r; *busy = 0; say[0] = 0; while (ticks_ms() < finding || closing) { if (!fib_on()) { *busy = 1; return 0; } fib_sleep(ticks_ms() + 20); }
    finding = ticks_ms() + 60000; finder = who; r = find_(who, is, say, n, busy); finding = 0; return r;
}

/* ---- keys and movements ----
 * The firmware asks a keyboard for its next report only when it has dealt with the last one, in a timer that comes late while a game keeps the PC busy: what is pressed and let go meanwhile never arrives, and a mouse is heard a hundred
 * times a second at most. So its one pipe is lent to us, and the device stays the firmware's otherwise. Up to 64 reports are ordered at a time: the controller fetches them by itself, as often as the device wants it, however late we come.
 * port: as the firmware counts them; of several devices that look the same the one at that port is meant. The ear's number, or -1: then nothing has changed, and *why says it */
static int ear_fits(int k, int dci, int max) { u64 a = table()[k]; volatile u32 *c, *e; if (!a || (a >= seen_at && a < seen_at + FIXED * 4096) || !there(a) || !there(a + 2047)) return 0; c = T(a); e = (volatile u32 *)((volatile u8 *)c + dci * (big ? 64 : 32)); return e[0] & 7 && !(e[0] >> 8 & 3) && (int)(e[1] >> 3 & 7) == 7 && !(e[1] >> 8 & 255) && (int)(e[1] >> 16) == max; }
int xhci_ear(EFI_HANDLE h, int port, int addr, int max, void (*fn)(void *, const u8 *, int n, int bad), void *ctx, const char **why) {
    int i, j, k, n = 0, s = 0, at = 0, s1 = 0, dci = (addr & 15) * 2 + (addr >> 7 & 1); Ear *e; Dev v; u64 t; if (ticks_ms() < finding || closing) { *why = 0; return -1; } if (max < 1 || max > 1024 || port < 0 || !(addr & 0x80)) { *why = "its pipe is an odd one"; return -1; }
    for (i = 0; i < EARS && ear[i].slot; i++); if (i == EARS) { *why = "there are too many"; return -1; } if (hand && !dead && hand != h && (ears() || dv[0].slot || dv[1].slot)) { *why = "others hang at another USB controller"; return -1; } if ((*why = join(0, h))) return -1;
    *why = "the controller is ours alone"; if (!shared) return -1; for (k = 1; k <= (int)(op[14] & 255); k++) if (ear_fits(k, dci, max)) { n++; s1 = k; if ((int)(T(table()[k])[1] >> 16 & 255) == port + 1) at++, s = k; }
    *why = n ? "several devices look like it" : "it is not in the controller's list"; if (!at && n == 1) s = s1, at = 1; if (at != 1) goto no; for (j = 0; j < EARS; j++) if (ear[j].slot == s && ear[j].dci == dci) goto no; if (s == dv[0].slot || s == dv[1].slot) goto no;
    memset(&v, 0, sizeof v); v.slot = s; *why = "its pipe does not stop"; if (!still(&v, dci)) { bell[s] = dci; goto no; } e = &ear[i]; t = two(v_ctx(&v, dci) + 2); *why = "its pipe stands nowhere"; if (!there(t & ~15ULL)) { bell[s] = dci; goto no; }
    { Ear x; memset(&x, 0, sizeof x); x.home = t; x.dci = dci; x.max = max; for (x.step = 8; x.step < max; x.step *= 2); x.n = 4096 / x.step; if (x.n > 64) x.n = 64; x.place = (T(table()[s])[1] >> 16 & 255) - 1; x.fn = fn; x.ctx = ctx; x.buf = PAGE(P_EAR + i * 2 + 1); ring_new(&x.r, P_EAR + i * 2); x.slot = s; for (j = 0; j < x.n; j++) { trb(&x.r, dev(x.buf + j * x.step), max, 1 << 10 | 1 << 5 | 4); } fence();
      *why = "its pipe is not lent"; if (order(16, dev(x.r.t) | 1, (u32)s << 24 | (u32)dci << 16) != 1) { if (!dead) bell[s] = dci; goto no; } t = BS->RaiseTPL(8); *e = x; BS->RestoreTPL(t); }
    bell[s] = dci; *why = 0; klog("usb: pipe %d of place %d at %02x:%02x.%d, port %d, is ours: %d reports of %d bytes wait, asked every %d us\n", dci, s, bus_, dev_, fn_, (int)e->place + 1, e->n, max, 125 << (v_ctx(&v, dci)[0] >> 16 & 15)); return i;
no: if (dead || (!ears() && !dv[0].slot && !dv[1].slot)) close_(0); return -1;
}
/* the firmware gets the pipe back. gone: the device was pulled out, and there is nothing to give back */
void xhci_unear(int i, void *ctx, int gone) {
    Ear e; Dev v; u64 t; if (i < 0 || i >= EARS || !ear[i].slot || ear[i].ctx != ctx) return; t = BS->RaiseTPL(8); e = ear[i]; memset(&ear[i], 0, sizeof e); BS->RestoreTPL(t); if (gone) return;
    memset(&v, 0, sizeof v); v.slot = e.slot; if (!dead && same() && table()[e.slot] && (!still(&v, e.dci) || order(16, e.home, (u32)e.slot << 24 | (u32)e.dci << 16) != 1)) { klog("usb: pipe %d of place %d does not go back (state %u)\n", e.dci, e.slot, v_ctx(&v, e.dci)[0] & 7); lost = dead = 1; }
    if (dead || (!ears() && !dv[0].slot && !dv[1].slot)) close_(0);
}
void xhci_iso_off(int gone); static void ears_back(void) { int i; if (iso_.slot) { void (*f)(const u8 *, int) = iso_.fn; xhci_iso_off(0); f(0, -1); } for (i = 0; i < EARS; i++) if (ear[i].slot) { void (*fn)(void *, const u8 *, int, int) = ear[i].fn; void *x = ear[i].ctx; xhci_unear(i, x, 0); fn(x, 0, 0, 1); } }
/* once a second: is everything as it should be? Whoever listens hears of it when not, and asks the firmware again */
void xhci_ears(void) {
    int i; Dev v; if (!hand || !shared || closing || ticks_ms() < finding) return; if (!ears()) { if (!dv[0].slot && !dv[1].slot) close_(0); return; } if (!same()) dead = 1; if (dead) { close_(0); return; }      /* the last one was pulled out: nothing is left to do here */
    for (i = 0; i < EARS; i++) if (ear[i].slot && !ear[i].bad) { memset(&v, 0, sizeof v); v.slot = ear[i].slot; if (!table()[v.slot] || (v_ctx(&v, ear[i].dci)[0] & 7) != 1) { ear[i].bad = 1; klog("usb: pipe %d of place %d stands still\n", ear[i].dci, v.slot); ear[i].fn(ear[i].ctx, 0, 0, 1); } }
}

/* ---- a microphone ----
 * The firmware's driver knows no such pipes. Its device gets one more from us, as the Bluetooth chip does for voices, and has been told already to use it (SET_INTERFACE). port and route: where it hangs, also behind hubs: by
 * that its place is known, for the controller keeps the same way for each (xHCI 1.2, 8.9). every: as the device says it. fn gets what came, out of turn (TPL 8), or -1 when the controller is not ours any more. 0, or why not */
const char *xhci_iso(EFI_HANDLE h, int port, int route, int addr, int max, int every, void (*fn)(const u8 *, int n)) {
    static char o[90]; const char *why; int k, n = 0, at = 0, s = 0, c, top, dci = (addr & 15) * 2 + 1; u64 t; volatile u32 *e; Dev v; Iso x; if (ticks_ms() < finding || closing) return "the USB controllers are being searched"; if (iso_.slot) return "another one listens"; if (max < 1 || max > 1024) return "it sends more at a time than sildenOS can take"; if (port < 0) return "its port is not known";
    if (hand && !dead && hand != h && (ears() || dv[0].slot || dv[1].slot)) return "our driver is busy at another USB controller"; if ((why = join(0, h))) return why; if (!shared) return "the controller is ours alone";
    for (k = 1; k <= (int)(op[14] & 255); k++) { u64 a = table()[k]; if (!a || (a >= seen_at && a < seen_at + FIXED * 4096) || !there(a) || !there(a + 2047)) continue; if ((T(a)[0] >> 20 & 15) < 4 && (int)(T(a)[1] >> 16 & 255) == port + 1) klog("usb: microphone: at port %d: place %d, way %x\n", port + 1, k, T(a)[0] & 0xfffff), at += (int)(T(a)[0] & 0xfffff) == route, n++, s = (int)(T(a)[0] & 0xfffff) == route ? k : s; } if (at != 1) klog("usb: microphone: %d at that port, %d of them on the way %x\n", n, at, route); why = at ? "several devices hang at the same place" : "it is not in the controller's list"; if (at != 1) goto no;
    memset(&v, 0, sizeof v); v.slot = s; v.guest = 1; v.speed = T(table()[s])[0] >> 20 & 15; top = dci; if ((v_ctx(&v, dci)[0] & 7) == 1) order(15, 0, (u32)s << 24 | (u32)dci << 16); if ((c = v_told(&v, irq)) != 1) klog("usb: microphone: who is told stays as it is (%d)\n", c);
    memset(&x, 0, sizeof x); x.dci = dci; x.max = max; x.place = port; x.fn = fn; x.buf = PAGE(P_ISO + 1); ring_new(&x.r, P_ISO); memset((void *)part(P_INP, 0), 0, 4096); k = every < 1 ? 1 : every > 13 ? 13 : every; k = v.speed == 3 ? k - 1 : k + 2; e = part(P_INP, dci + 1); t = dev(x.r.t); e[0] = k << 16; e[1] = 5 << 3 | max << 16; e[2] = (u32)t | 1; e[3] = (u32)(t >> 32); e[4] = max | max << 16;
    c = v_config(&v, v_ctx(&v, dci)[0] & 7 ? 1u << dci : 0, 1u << dci, top); klog("usb: microphone: pipe %d of place %d at port %d, speed %d, %d bytes every %d us: %s (%d)\n", dci, s, port + 1, v.speed, max, 125 << k, c == 1 ? "granted" : c == 7 || c == 8 ? "no room on the bus" : "refused", c);
    if (c != 1) { if (!dead) v_told(&v, 0); snprintf(o, sizeof o, c == 7 || c == 8 ? "there is no room for it on the USB bus" : "the USB controller refuses its pipe (%d)", c); why = o; goto no; } x.slot = s; t = BS->RaiseTPL(8); iso_ = x; while (iso_.out < 63) iso_in(); fence(); bell[s] = dci; BS->RestoreTPL(t); return 0;
no: if (dead || (!ears() && !dv[0].slot && !dv[1].slot)) close_(0); return why;
}
/* away with it. gone: the device was pulled out */
void xhci_iso_off(int gone) {
    Iso x; Dev v; u64 t; if (!iso_.slot) return; t = BS->RaiseTPL(8); x = iso_; iso_.fn = 0; iso_.slot = 0; BS->RestoreTPL(t); klog("usb: microphone: %u times something came, %u times nothing, %u failed (%u), %u missed, ran dry %u\n", x.got, x.none, x.bad, x.code, x.missed, x.dry);
    memset(&v, 0, sizeof v); v.slot = x.slot; v.guest = 1; if (!gone && !dead && same() && table()[x.slot]) { if ((v_ctx(&v, x.dci)[0] & 7) == 1) order(15, 0, (u32)x.slot << 24 | (u32)x.dci << 16); if (v_ctx(&v, x.dci)[0] & 7 && v_config(&v, 1u << x.dci, 0, 1) != 1) klog("usb: microphone: its pipe stays\n"); if (!dead) v_told(&v, 0); }
    if (dead || (!ears() && !dv[0].slot && !dv[1].slot)) close_(0);
}
u32 xhci_iso_got(void) { return iso_.got; }
