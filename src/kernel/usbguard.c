/* A USB drive that was pulled out while something was read or written. The firmware's driver does not look whether it is still there: it asks again five times and waits five seconds each time, and
 * nothing else goes on meanwhile. So its way to the drive (EFI_USB_IO_PROTOCOL) leads through here, and the port itself is asked first (xHCI 1.2, 5.4.8): nothing in it, then the answer is an error,
 * at once. A drive behind a hub is not guarded against being pulled out of the hub, only the hub itself. Only reads from the controller. Test: tests/vm/drives.py mid */
#include "kernel.h"
uint32_t laihost_pci_readd(uint16_t seg, uint8_t b, uint8_t s, uint8_t f, uint16_t o);
typedef EFI_STATUS (*Control)(void *me, void *rq, int dir, u32 ms, void *d, u64 n, u32 *st); typedef EFI_STATUS (*Bulk)(void *me, u8 ep, void *d, u64 *n, u64 ms, u32 *st);
typedef struct { Control control; Bulk bulk; } Way;
static struct { Way *u, was; volatile u32 *port; int gone; } g[16]; static Way any;
#define GONE (0x8000000000000000ULL | 7)                             /* EFI_DEVICE_ERROR */
static int find(void *u) { int i; for (i = 0; i < 16; i++) if (g[i].u == u) return i; return -1; }
static int away(int i) { if (i < 0) return 0; if (!g[i].gone && !(*g[i].port & 1)) { g[i].gone = 1; klog("usb: a drive was pulled out while it was in use\n"); } return g[i].gone; }      /* also when all bits are set: a controller that is asleep has none missing */
static EFI_STATUS control(void *me, void *rq, int dir, u32 ms, void *d, u64 n, u32 *st) { int i = find(me); if (away(i)) { if (st) *st = 0x40; return GONE; } return (i < 0 ? any : g[i].was).control(me, rq, dir, ms, d, n, st); }
static EFI_STATUS bulk(void *me, u8 ep, void *d, u64 *n, u64 ms, u32 *st) { int i = find(me); if (away(i)) { if (n) *n = 0; if (st) *st = 0x40; return GONE; } return (i < 0 ? any : g[i].was).bulk(me, ep, d, n, ms, st); }
/* the drive behind this handle, or what it is a part of */
void usb_guard(EFI_HANDLE h) {
    EFI_GUID gd = G_DP, gu = {0x2B2F68D6,0x0CD2,0x44cf,{0x8E,0x8B,0xBB,0xA2,0x0B,0x1B,0x5B,0x75}}, gp = {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}; EFI_DP *p = proto(h, gd), *q; EFI_HANDLE uh = 0, ph = 0; Way *u; int i; u64 w[4], bar; u8 *e; volatile u32 *c, *s;
    struct { void *a[14]; EFI_STATUS (*Where)(void *, u64 *, u64 *, u64 *, u64 *); } *io; if (!p) return;
    q = p; if (EFI_ERR(BS->LocateDevicePath(&gu, &q, &uh)) || !(u = proto(uh, gu))) return; if ((i = find(u)) >= 0 && u->bulk == bulk && !g[i].gone) return;
    q = p; if (EFI_ERR(BS->LocateDevicePath(&gp, &q, &ph)) || !(io = proto(ph, gp)) || EFI_ERR(io->Where(io, w, w + 1, w + 2, w + 3)) || w[0]) return; e = (u8 *)q; if (e[0] != 3 || e[1] != 5) return;      /* what is left of the path begins with the port */
#define PCI(o) laihost_pci_readd(0, (u8)w[1], (u8)w[2], (u8)w[3], o)
    if (PCI(8) >> 8 != 0x0C0330 || !(PCI(4) & 2)) return; bar = PCI(0x10); if (bar & 4) bar |= (u64)PCI(0x14) << 32; bar &= ~15ULL; if (!bar || !mapped(bar) || !mapped(bar + 0x1000)) return;
    c = (void *)bar; if (e[4] >= c[1] >> 24) return; s = (void *)(bar + (c[0] & 255) + 0x400 + e[4] * 16); if (!(*s & 1)) return;      /* says it is empty although we just read from it: not to be trusted */
    if (i < 0) { for (i = 0; i < 16; i++) { if (!g[i].u || g[i].gone) break; } if (i == 16) return; }
    { u64 t = BS->RaiseTPL(16); if (u->bulk != bulk) { g[i].was = *u; any = *u; } else g[i].was = any; g[i].port = s; g[i].gone = 0; g[i].u = u; u->control = control; u->bulk = bulk; BS->RestoreTPL(t); } klog("usb: watching the drive at port %d\n", e[4] + 1);
}
