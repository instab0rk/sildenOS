/* The ports of the USB controllers: what is plugged in there, asked from the controllers themselves (xHCI 1.2, 5.4.8), and what is done when the firmware takes no notice of it.
 * The firmware's driver looks at a port when something changes there, and once only: a keyboard that is not ready with its first answers by then, or whose plug makes bad contact for a moment, stays dead until it is
 * pulled out and put in again. So every new thing at a port is watched. When the firmware shows no new device after a few seconds, the port is reset, which the firmware takes for another change, and looks again; in the end the
 * controller is started anew, if nothing but keys and the like hangs there and no keyboard types. Only ports where something was plugged in while sildenOS runs are touched (or, when somebody asks for it, all with
 * something that the firmware does not know), never one with a drive, a network adapter or Bluetooth, and nothing that works. Every step is in the log: log usb. Test: tests/vm/kbdswap.py */
#include "kernel.h"
#include "usb.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o); int xhci_uses(EFI_HANDLE h, int port);
typedef struct { void *a[3], *Set, *Control, *Bulk, *Async, *SyncInt, *Iso, *AsyncIso; EFI_STATUS (*Port)(void *, u8 port, u16 *st), (*SetPort)(void *, u8 port, int what), (*ClearPort)(void *, u8 port, int what); } Hc;      /* UEFI 2.10, 17.1: EFI_USB2_HC_PROTOCOL */
#define G_HC {0x3e745226,0x9818,0x45b6,{0xa2,0xac,0xd7,0xcd,0x0e,0x8b,0xa2,0xbc}}
#define G_PCIIO {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}
#define G_NET {0xA19832B9,0xAC25,0x11D3,{0x9A,0x2D,0x00,0x90,0x27,0x3F,0xC1,0x4D}}      /* EFI_SIMPLE_NETWORK_PROTOCOL */
#define KEEP 0x0E00C200                                                /* of a port's register: the bits that may be written back; others mean something when a 1 is written */
Part part[PARTS]; int nparts;
typedef struct { u8 on, mark, tries; u64 since, next, plug; } Port;     /* since: when something was plugged in that the firmware has not shown yet, or 0. plug: when the last thing was plugged in */
typedef struct { EFI_HANDLE h; int b, d, f, n, seen, power; volatile u32 *cap, *op; Port p[32]; } Ctl; static Ctl ct[8]; static int nct = -1, lines, helpless;
static void say(const char *f, ...) { char b[200]; va_list ap; if (++lines > 300) return; va_start(ap, f); vsnprintf(b, sizeof b, f, ap); va_end(ap); klog("usb: %s\n", b); }      /* a plug that comes and goes all day must not fill the log */
static int up_to(EFI_DP *d) { int n = 0; for (; d->Type != 0x7f && d->Len >= 4 && n < 1000; d = (EFI_DP *)((u8 *)d + d->Len)) n += d->Len; return n; }
static int below(EFI_DP *p, EFI_DP *c) { int n; return p && c && (n = up_to(c)) <= up_to(p) && !memcmp(p, c, n) ? n : -1; }
static void find(void) {
    EFI_GUID g = G_PCIIO; EFI_HANDLE *h; u64 m = 0, i, w[4]; nct = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &m, &h))) return;
    for (i = 0; i < m && nct < 8; i++) { struct { void *a[14]; EFI_STATUS (*Where)(void *, u64 *, u64 *, u64 *, u64 *); } *io = proto(h[i], g); Ctl *c = &ct[nct]; u64 bar; if (!io || EFI_ERR(io->Where(io, w, w + 1, w + 2, w + 3)) || w[0]) continue;
#define PCI(o) laihost_pci_readd(0, (u8)w[1], (u8)w[2], (u8)w[3], o)
        if (PCI(8) >> 8 != 0x0C0330 || !(PCI(4) & 2) || (PCI(0) & 0xffff) == 0x10DE) continue; bar = PCI(0x10); if (bar & 4) bar |= (u64)PCI(0x14) << 32; bar &= ~15ULL; if (!bar || !mapped(bar) || !mapped(bar + 0x1000)) continue;      /* one on a graphics card may be Steam's */
        memset(c, 0, sizeof *c); c->cap = (void *)bar; if (c->cap[0] == 0xffffffff) continue; c->h = h[i]; c->b = (int)w[1]; c->d = (int)w[2]; c->f = (int)w[3]; c->op = (void *)(bar + (c->cap[0] & 255)); c->n = c->cap[1] >> 24; if (c->n > 32) c->n = 32; c->power = c->cap[4] >> 3 & 1; nct++; }
    BS->FreePool(h);
}
/* where a part hangs, by its path: the first USB node after the controller has the port */
void usbport_place(Part *p) {
    EFI_GUID g = G_DP; EFI_DP *d = proto(p->h, g), *e, *last = 0; int i, n, k = 0; u8 *q; u64 x = 14695981039346656037ULL; if (nct < 0) find(); p->ctl = p->port = -1; p->route = 0; p->dev = (u64)p->h; if (!d) return;
    for (i = 0; i < nct; i++) if ((n = below(d, proto(ct[i].h, g))) > 0) { e = (EFI_DP *)((u8 *)d + n); if (e->Type == 3 && e->SubType == 5) { p->ctl = i; p->port = ((u8 *)e)[4]; for (;;) { e = (EFI_DP *)((u8 *)e + e->Len); if (e->Type != 3 || e->SubType != 5 || e->Len < 6) break; n = ((u8 *)e)[4] + 1; if (k < 20) p->route |= (n > 15 ? 15 : n) << k; k += 4; } } break; }
    for (e = d; e->Type != 0x7f && e->Len >= 4; e = (EFI_DP *)((u8 *)e + e->Len)) if (e->Type == 3 && e->SubType == 5) last = e; if (!last) return; for (q = (u8 *)d; q < (u8 *)last + 5; q++) x = (x ^ *q) * 1099511628211ULL; p->dev = x | 1;      /* all but the number of the part */
}
EFI_HANDLE usbport_ctl(Part *p) { return p->ctl < 0 ? 0 : ct[p->ctl].h; }
void usbport_where(Part *p, char *o, int n) { if (p->ctl < 0) snprintf(o, n, ", at a port that is not known"); else snprintf(o, n, " at port %d of %02x:%02x.%d", p->port + 1, ct[p->ctl].b, ct[p->ctl].d, ct[p->ctl].f); }
#define NAME(c) (c)->b, (c)->d, (c)->f
static int quick(u32 s) { return (s >> 10 & 15) > 2; }                  /* high speed: hardly a keyboard, it may be a drive that takes its time. So it gets 15 s, and is left alone while a keyboard works. Super speed is never one */
static int leave_be(u32 s) { return (s >> 10 & 15) > 3 || (quick(s) && hid_keys()); }
static const char *fast(u32 s) { static const char *const v[] = { "speed not known yet", "full speed", "low speed", "high speed", "super speed", "super speed" }; s = s >> 10 & 15; return v[s < 6 ? s : 5]; }
/* what has changed at the ports: only looks */
static void sample(u64 t) {
    int i, k; for (i = 0; i < nct; i++) { Ctl *c = &ct[i]; if (c->cap[0] == 0xffffffff || xhci_uses(c->h, -1) > 1) continue;
        for (k = 0; k < c->n; k++) { Port *p = &c->p[k]; u32 s = c->op[0x100 + k * 4]; int on = s & 1, mark = s >> 17 & 1; if (s == 0xffffffff) break;
            if (c->seen) { if (on && !p->on) say("something at port %d of %02x:%02x.%d, %s (%x)", k + 1, NAME(c), fast(s), s); else if (!on && p->on) say("port %d of %02x:%02x.%d is empty", k + 1, NAME(c)); else if (on && mark && !p->mark) say("port %d of %02x:%02x.%d was empty for a moment (%x)", k + 1, NAME(c), s);
                if (!on) p->since = 0; else if (!p->on || (mark && !p->mark)) p->since = p->plug = t, p->next = t + 4000, p->tries = 0; } p->on = on; p->mark = mark; } c->seen = 1; }
}
/* do the paths of the firmware lead to ports that have something? Then they can be believed */
static int sure(int i) { int k, n = 0; for (k = 0; k < nparts; k++) if (part[k].ctl == i) { if (part[k].port >= ct[i].n || !(ct[i].op[0x100 + part[k].port * 4] & 1)) return 0; n++; } return n > 0; }
/* is this part what was plugged in at port k of controller i? Also when the path of the firmware counts ports in its own way: then it is, unless it is explained by something else that was plugged in */
static int came(Part *q, int i, int k, int known) { u64 s = ct[i].p[k].since; Port *o; if (q->born + 2000 < s) return 0; if (q->ctl < 0) return 1; if (q->ctl != i) return 0; if (!known || q->port == k || q->port >= ct[i].n) return 1; o = &ct[i].p[q->port]; return !(o->plug && q->born + 2000 >= o->plug && q->born < o->plug + 15000); }
static int answers(Part *p) { u8 b[18]; return usb_ctl(p->u, 0x80, 6, 0x100, 0, b, 18) && (b[8] | b[9] << 8) == p->vid && (b[10] | b[11] << 8) == p->pid; }
/* may the whole controller be started anew? Not with a drive, a network adapter, Bluetooth or anything but keys and hubs, nor when something works there. by: somebody asked for it: then a mouse may stand still for a second */
static int free_(int i, int by) {
    static const EFI_GUID gb = G_BLK, gn = G_NET, gd = G_DP; Ctl *c = &ct[i]; EFI_DP *me = proto(c->h, gd); int k, j; u64 n, m; EFI_HANDLE *h; if (!me || xhci_uses(c->h, -1)) return 0;
    for (k = 0; k < nparts; k++) if (part[k].ctl == i) { if (part[k].cls != 3 && part[k].cls != 9) return 0; if (hid_works(part[k].dev) & (by ? 2 : 3)) return 0; } else if (part[k].ctl < 0) return 0;
    for (k = 0; k < c->n; k++) { u32 s = c->op[0x100 + k * 4]; if (!(s & 1) || !quick(s)) continue; for (j = 0; j < nparts && !(part[j].ctl == i && part[j].port == k); j++); if (j == nparts) return 0; }      /* who knows what it is */
    for (j = 0; j < 2; j++) { EFI_GUID g = j ? gn : gb; int hit = 0; n = 0; if (EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &n, &h))) continue; for (m = 0; m < n; m++) hit |= below(proto(h[m], gd), me) > 0; BS->FreePool(h); if (hit) return 0; } return 1;
}
static void start(int i) { Ctl *c = &ct[i]; u64 t = ticks_ms(); int k; EFI_STATUS a, b; say("%02x:%02x.%d is started anew by the firmware", NAME(c)); a = BS->DisconnectController(c->h, 0, 0); b = BS->ConnectController(c->h, 0, 0, 1); c->seen = 0; for (k = 0; k < 32; k++) c->p[k].next = ticks_ms() + 6000; say("%02x:%02x.%d: %s, %s, %d ms", NAME(c), EFI_ERR(a) ? "not let go" : "let go", EFI_ERR(b) ? "not started" : "started", (int)(ticks_ms() - t)); }
/* The port once more, in a way that leaves the mark of a change: that is what the firmware looks for. what 0: a reset, 1: its power off and on, which looks like pulling it out */
static void kick(int i, int k, int what) {
    Ctl *c = &ct[i]; EFI_GUID g = G_HC; Hc *u = proto(c->h, g); volatile u32 *p = c->op + 0x100 + k * 4; u32 was = *p; EFI_STATUS r = 1; const char *how = "by the firmware"; u64 t; int own = !u || !mapped((u64)u->SetPort) || !mapped((u64)u->ClearPort);
    if (what && !c->power) what = 0, own = 1;      /* its ports cannot be switched off: then the reset without the firmware's help */
    if (what) { if (own || EFI_ERR(u->ClearPort(u, (u8)k, 8))) *p = *p & KEEP & ~(1u << 9); BS->Stall(200000); if (own || EFI_ERR(u->SetPort(u, (u8)k, 8)) || !(*p & 1 << 9)) *p = (*p & KEEP) | 1 << 9; }
    else { if (!own) r = u->SetPort(u, (u8)k, 4); if (own || EFI_ERR(r)) { how = "by sildenOS"; t = BS->RaiseTPL(16); *p = (*p & KEEP) | 1 << 4; BS->RestoreTPL(t); BS->Stall(60000); } }
    say("port %d of %02x:%02x.%d: %s %s (%x, now %x)", k + 1, NAME(c), what ? "switched off and on" : "reset", what ? "" : how, was, *p);
}
/* the ports of a hub are its own affair (USB 2.0, 11.24.2): they are asked only while no keyboard types */
static int hubs(u64 t) {
    static u64 at; static int asked, kicks; static u64 sum; u64 s = nparts; int i, k, j; for (i = 0; i < nparts; i++) s = s * 31 + part[i].born; if (s != sum) sum = s, asked = kicks = 0, at = t + 5000; if (t < at || asked >= 20 || kicks >= 4) return 0; at = t + 5000; asked++;
    for (i = 0; i < nparts; i++) { Part *h = &part[i]; u8 b[16], w[4]; EFI_GUID g = G_DP; EFI_DP *me; int ss; if (h->cls != 9 || h->num) continue; me = proto(h->h, g); ss = h->proto == 3; if (!usb_ctl(h->u, 0xA0, 6, ss ? 0x2A00 : 0x2900, 0, b, 8)) continue;
        for (k = 1; k <= b[2] && k < 16; k++) { int has = 0; if (!usb_ctl(h->u, 0xA3, 0, 0, k, w, 4) || !(w[0] & 1)) continue;
            for (j = 0; j < nparts; j++) { EFI_DP *p = proto(part[j].h, g); int n = up_to(me); u8 *q; if (!p || !me || up_to(p) <= n || memcmp(p, me, n)) continue; q = (u8 *)p + n; has |= q[0] == 3 && q[1] == 5 && q[4] + 1 == k; }
            if (has) continue; kicks++; say("port %d of the hub %04x:%04x has something that the firmware does not know (%02x%02x %02x%02x): reset%s", k, h->vid, h->pid, w[1], w[0], w[3], w[2], usb_ctl(h->u, 0x23, 3, 4, k, 0, 0) ? "" : ", refused"); return 1; } }
    return 0;
}
/* slow: once a second, when part[] is up to date */
void usbport_look(int slow) {
    static u64 at, alone; u64 t = ticks_ms(); int i, k, j; if (nct < 0) find(); if (!slow) { if (t - at >= 100) at = t, sample(t); return; }
    if (hid_keys()) alone = 0, helpless = 0; else if (!alone) alone = t;
    for (i = 0; i < nct; i++) { Ctl *c = &ct[i]; int known = sure(i); if (!c->seen || c->cap[0] == 0xffffffff || xhci_uses(c->h, -1) > 1) continue;
        for (k = 0; k < c->n; k++) { Port *p = &c->p[k]; int any = 0, new_ = 0, odd = 0, ok = 1; u32 s; if (!p->since || t < p->next) continue; s = c->op[0x100 + k * 4]; if (s == 0xffffffff || !(s & 1) || (quick(s) && t - p->since < 15000)) continue; if (leave_be(s) || xhci_uses(c->h, k)) { p->since = 0; continue; }
            for (j = 0; j < nparts; j++) { new_ |= came(&part[j], i, k, known); if (part[j].ctl == i && part[j].port == k) any = 1, odd |= part[j].cls != 3 && part[j].cls != 9; }
            if (new_) { if (p->tries) say("port %d of %02x:%02x.%d: the firmware has it now", k + 1, NAME(c)); p->since = 0; continue; }
            if (any) { if (odd) { p->since = 0; continue; } for (j = 0; j < nparts; j++) if (part[j].ctl == i && part[j].port == k) ok = ok && answers(&part[j]); if (ok && s & 2) { p->since = 0; continue; } if (p->tries < 1) { say("port %d of %02x:%02x.%d: what was there before does not answer", k + 1, NAME(c)); for (j = 0; j < nparts; j++) if (part[j].ctl == i && part[j].port == k) hid_leave(part[j].dev); } }
            if (!p->tries) say("port %d of %02x:%02x.%d: the firmware has shown nothing new for %d s (%x)", k + 1, NAME(c), (int)((t - p->since) / 1000), s);
            p->tries++; p->next = t + (p->tries < 4 ? 5000 : 30000); if (p->tries == 3 && !hid_keys() && free_(i, 0)) { start(i); break; }
            if (p->tries == 4 && !hid_keys()) { helpless = 1; set_status(C_GW, "The keyboard does not start. Put it in once more, or click on the power sign at the top right, LOOK FOR KEYBOARDS"); }
            if (p->tries > 8) { say("port %d of %02x:%02x.%d: given up, until it is pulled out", k + 1, NAME(c)); p->since = 0; continue; } kick(i, k, p->tries & 1 ? 0 : 1); } }
    if (alone && t - alone > 5000) hubs(t);
}
/* somebody asks for it */
void usbport_again(void) {
    int i, k, j; u64 t = ticks_ms(); say("looking for keyboards again: %d parts, %d keyboards", nparts, hid_keys()); lines = 0; helpless = 0; if (nct < 0) find(); sample(t);
    for (i = 0; i < nct; i++) { Ctl *c = &ct[i]; int known = sure(i), dead = 0; if (!c->seen || c->cap[0] == 0xffffffff || xhci_uses(c->h, -1) > 1) continue; if (free_(i, 1)) { start(i); continue; }
        for (k = 0; k < c->n; k++) { int any = 0; u32 s = c->op[0x100 + k * 4]; if (!(s & 1) || leave_be(s) || xhci_uses(c->h, k)) continue; for (j = 0; j < nparts; j++) any |= part[j].ctl == i && (part[j].port == k || !known); if (!any) c->p[k].since = t - 4000, c->p[k].next = 0, c->p[k].tries = 0, dead++; }
        say("%02x:%02x.%d is not started anew: something else is in use there; %d ports with something that the firmware does not know", NAME(c), dead); }
}
int usbport_helpless(void) { return helpless; }
int usbport_line(char *o, int n) { int i, k, l = 0; o[0] = 0; for (i = 0; i < nct; i++) for (k = 0; k < ct[i].n && l < n - 90; k++) if (ct[i].p[k].since) l += snprintf(o + l, n - l, "%sport %d of %02x:%02x.%d: the firmware does not show what is there%s", l ? "; " : "", k + 1, NAME(&ct[i]), ct[i].p[k].tries ? ", it is reset now and then" : " yet"); return l; }
