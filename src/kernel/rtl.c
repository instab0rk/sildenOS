/* Realtek's network ports on PC boards: RTL8111/8168 (1 Gbit/s) and RTL8125 (2.5 Gbit/s). Many firmwares do not drive them unless "network stack" is switched on in the setup, and then slowly.
 * The card has two rings of descriptors of 16 bytes: what is to be sent, and empty buffers for what comes. One belongs to the card while its first bit is set. No interrupts: net.c asks. Which registers and what belongs into them is known from Linux
 * (drivers/net/ethernet/realtek/r8169_main.c); only what the card needs to send and receive is done here: no checksums, no sleep, no firmware for its PHY. Not tried: cards older than the 8168G stay with the firmware */
#ifndef RTL_TEST
#include "kernel.h"
#endif
#include "net.h"
typedef struct {
    void *PollMem, *PollIo;
    EFI_STATUS (*MemRead)(void *, int w, int bar, u64 off, u64 n, void *buf);
    EFI_STATUS (*MemWrite)(void *, int w, int bar, u64 off, u64 n, void *buf);
    void *IoRead, *IoWrite;
    EFI_STATUS (*PciRead)(void *, int w, u32 off, u64 n, void *buf);
    EFI_STATUS (*PciWrite)(void *, int w, u32 off, u64 n, void *buf);
    void *CopyMem;
    EFI_STATUS (*Map)(void *, int op, void *host, u64 *bytes, u64 *dev, void **mapping);
    EFI_STATUS (*Unmap)(void *, void *mapping);
    EFI_STATUS (*AllocateBuffer)(void *, int type, int memtype, u64 pages, void **host, u64 attr);
    EFI_STATUS (*FreeBuffer)(void *, u64 pages, void *host);
    void *Flush;
    EFI_STATUS (*GetLocation)(void *, u64 *seg, u64 *bus, u64 *dev, u64 *fn);
    EFI_STATUS (*Attributes)(void *, int op, u64 attr, u64 *result);
} PCIIO;
#define G_PCIIO {0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}}
enum { NR = 256, NT = 64, BUF = 2048, OWN = 1 << 31, LAST = 1 << 30 }; typedef struct { volatile u32 o1, o2; u64 at; } Desc;
static struct { PCIIO *pci; EFI_HANDLE h; volatile u8 *r; u8 *mem; u64 dev; void *map; Desc *rx, *tx; u8 *rb, *tb; int ri, ti, v25, xid, up, tried, was; u8 mac[6]; u64 kick; u32 nout, nin, nbad, ntype[4]; } R;
#ifndef RTL_TEST                                                     /* the test has its own: a pretended card */
static u8 r8(int o) { return R.r[o]; } static u16 r16(int o) { return *(volatile u16 *)(R.r + o); } static u32 r32(int o) { return *(volatile u32 *)(R.r + o); }
static void w8(int o, u32 v) { R.r[o] = (u8)v; } static void w16(int o, u32 v) { *(volatile u16 *)(R.r + o) = (u16)v; } static void w32(int o, u32 v) { *(volatile u32 *)(R.r + o) = v; }
#endif
static int till(int o, u32 bit, int on, int us) { while (us > 0) { if (!(r32(o) & bit) == !on) return 1; udelay(20); us -= 20; } return 0; }
/* the card's inner registers: its MAC (b0), its PHY (b8), and the older way (70, 74) */
static u32 mac_rd(u32 a) { w32(0xB0, a << 15); return r32(0xB0) & 0xffff; } static void mac_wr(u32 a, u32 v) { w32(0xB0, 1u << 31 | a << 15 | v); } static void mac_mod(u32 a, u32 off, u32 on) { mac_wr(a, (mac_rd(a) & ~off) | on); }
static u32 phy_rd(u32 a) { w32(0xB8, a << 15); return till(0xB8, 1u << 31, 1, 1000) ? r32(0xB8) & 0xffff : 0xffff; } static void phy_wr(u32 a, u32 v) { w32(0xB8, 1u << 31 | a << 15 | v); till(0xB8, 1u << 31, 0, 1000); }
static void eri_wr(u32 a, u32 mask, u32 v) { w32(0x70, v); w32(0x74, 1u << 31 | mask << 12 | a); till(0x74, 1u << 31, 0, 10000); } static u32 eri_rd(u32 a) { w32(0x74, 15u << 12 | a); return till(0x74, 1u << 31, 1, 10000) ? r32(0x70) : ~0u; }
static void fill_ring(void) { int i; R.ri = R.ti = 0; for (i = 0; i < NR; i++) { R.rx[i].o2 = 0; R.rx[i].at = R.dev + (R.rb + i * BUF - R.mem); R.rx[i].o1 = OWN | (i == NR - 1 ? LAST : 0) | BUF - 8; } for (i = 0; i < NT; i++) { R.tx[i].o1 = i == NT - 1 ? LAST : 0; R.tx[i].o2 = 0; R.tx[i].at = R.dev + (R.tb + i * BUF - R.mem); } __asm__ volatile("mfence" ::: "memory"); }
static int start_(void) {
    int i; w8(0x37, 0x10); for (i = 0; i < 1000 && r8(0x37) & 0x10; i++) udelay(20); if (r8(0x37) & 0x10) return 0; if (R.v25) w32(0x38, 0), w32(0x3C, ~0u); else w16(0x3C, 0), w16(0x3E, 0xffff);
    /* out of the state in which it waits for a call to wake the PC */
    w32(0xF0, r32(0xF0) | 1 << 19); w8(0x37, r8(0x37) & ~0x0C); udelay(1000); w8(0xD3, r8(0xD3) & ~0x80); mac_mod(0xe8de, 1 << 14, 0); for (i = 0; i < 42 && !(r8(0xD3) & 2); i++) udelay(100);
    if (R.v25) mac_wr(0xc0aa, 0x07d0), mac_wr(0xc0a6, 0x0150), mac_wr(0xc01e, 0x5555); else mac_mod(0xe8de, 0, 1 << 15); for (i = 0; i < 42 && !(r8(0xD3) & 2); i++) udelay(100);
    w8(0x50, 0xC0); fill_ring(); if (R.v25) {
        int b = R.xid == 0x641; w8(0x34, 0); for (i = 0xa00; i < (b ? 0xa80 : 0xb00); i += 4) w32(i, 0); w16(0x382, 0x221b); w32(0x4500, 0); w16(0x4800, 0); mac_mod(0xd40a, 0x10, 0); w8(0x52, r8(0x52) & ~0x10); mac_wr(0xc140, 0xffff); mac_wr(0xc142, 0xffff); mac_mod(0xd3e2, 0xfff, 0x3a9); mac_mod(0xd3e4, 0xff, 0); mac_mod(0xe860, 0, 0x80);
        mac_mod(0xeb58, 1, 0);      /* the descriptors as the older cards have them */ mac_mod(0xe614, 0x700, b ? 0x200 : 0x300); mac_mod(0xe63e, 0xc30, b ? 0 : 0x20); mac_mod(0xc0b4, 0, 0xc); mac_mod(0xeb6a, 0xff, 0x33); mac_mod(0xeb50, 0x3e0, 0x40); mac_mod(0xe056, 0xf0, 0); mac_mod(0xe040, 0x1000, 0); mac_mod(0xea1c, 7, 1); mac_mod(0xe0c0, 0x4f0f, 0x4403);
        mac_mod(0xe052, 0x80, 0x68); mac_mod(0xd430, 0xfff, 0x47f); mac_mod(0xeb54, 0, 1); udelay(1); mac_mod(0xeb54, 1, 0); w16(0x1880, r16(0x1880) & ~0x30); mac_wr(0xe098, 0xc302); for (i = 0; i < 10 && mac_rd(0xe00e) & 1 << 13; i++) udelay(1000);
    } else {
        w8(0xEC, 0x27); w16(0xE2, 0); eri_wr(0xc8, 15, 0x080002); eri_wr(0xe8, 15, 0x100006); eri_wr(0xcc, 1, 0x38); eri_wr(0xd0, 1, 0x48); { u32 v = eri_rd(0xdc); eri_wr(0xdc, 15, v & ~1u); eri_wr(0xdc, 15, v | 1); } eri_wr(0xc0, 3, 0); eri_wr(0xb8, 3, 0); mac_mod(0xe056, 0xf0, 0);
    }
    w32(0xF0, r32(0xF0) & ~(1u << 19)); w16(0xDA, BUF - 8); w32(0x24, (u32)((R.dev + ((u8 *)R.tx - R.mem)) >> 32)); w32(0x20, (u32)(R.dev + ((u8 *)R.tx - R.mem))); w32(0xE8, (u32)((R.dev + ((u8 *)R.rx - R.mem)) >> 32)); w32(0xE4, (u32)(R.dev + ((u8 *)R.rx - R.mem))); w8(0x50, 0); r8(0x37);
    w8(0x37, 0x0C); w32(0x44, (R.v25 ? 8u << 27 | (R.xid == 0x609 ? 0 : 1 << 11) : 1 << 15 | 1 << 14 | 1 << 11) | 7 << 8 | 8 | 4 | 2); w32(8, ~0u); w32(12, ~0u); w32(0x40, 7 << 8 | 3 << 24 | 1 << 7);      /* its own address, calls to all and to groups */
    i = phy_rd(0xa400); if (i != 0xffff && (i & 0x800 || !(r16(0x6C) & 2))) phy_wr(0xa400, 0x1200); R.kick = ticks_ms(); return 1;      /* the PHY: on, and it finds out with the other end how fast */
}
static int rtl_send(Nic *n, const u8 *f, int len) { Desc *d = &R.tx[R.ti]; int i; if (!R.up || len > BUF - 8) return 0; for (i = 0; i < 100 && d->o1 & OWN; i++) udelay(20); if (d->o1 & OWN) return 0; memcpy(R.tb + R.ti * BUF, f, len); d->o2 = 0; __asm__ volatile("mfence" ::: "memory"); d->o1 = OWN | (R.ti == NT - 1 ? LAST : 0) | 3u << 28 | len; __asm__ volatile("mfence" ::: "memory"); if (R.v25) w16(0x90, 1); else w8(0x38, 0x40); R.ti = (R.ti + 1) % NT; R.nout++; return 1; }
static int rtl_recv(Nic *n, u8 *f, int cap) {
    int k; if (!R.up) return 0; for (k = 0; k < NR; k++) { Desc *d = &R.rx[R.ri]; u32 s = d->o1; int l = (int)(s & 0x3fff) - 4, ok; if (s & OWN) return 0; __asm__ volatile("mfence" ::: "memory"); ok = (s >> 28 & 3) == 3 && !(s & 1 << 21) && l >= 14 && l <= cap && l <= BUF - 8; if (ok) memcpy(f, R.rb + R.ri * BUF, l);      /* 4: the sum at the end */
        d->o2 = 0; __asm__ volatile("mfence" ::: "memory"); d->o1 = OWN | (R.ri == NR - 1 ? LAST : 0) | BUF - 8; R.ri = (R.ri + 1) % NR; if (ok) { int y = f[12] << 8 | f[13]; R.nin++; R.ntype[y == 0x800 ? 0 : y == 0x806 ? 1 : y == 0x86DD ? 2 : 3]++; return l; } R.nbad++; } return 0;
}
static int rtl_alive(Nic *n) { return R.up && r32(0x40) != 0xffffffff; }
static int rtl_link(Nic *n) { int s, l; if (!R.up) return 0; s = r16(0x6C); l = s != 0xffff && s & 2; if (l != R.was) { R.was = l; klog("rtl: %s\n", !l ? "no cable" : s & 0x400 ? "a cable, 2500 Mbit/s" : s & 16 ? "a cable, 1000 Mbit/s" : s & 8 ? "a cable, 100 Mbit/s" : "a cable, 10 Mbit/s"); } return l; }
/* for the log, when the cable brought no address: does anything go out and come in? out: what the card still has to send; counters of the card itself would need more */
void rtl_say(void) { int i, k = 0; if (!R.up) return; for (i = 0; i < NT; i++) if (R.tx[i].o1 & OWN) k++; klog("rtl: %u frames sent, %d of them still wait; %u received (%u IPv4, %u ARP, %u IPv6, %u others), %u broken; state %02x, %08x, %08x, cable %04x\n", R.nout, k, R.nin, R.ntype[0], R.ntype[1], R.ntype[2], R.ntype[3], R.nbad, r8(0x37), r32(0x40), r32(0x44), r16(0x6C)); }
/* A lot goes out and nothing at all comes in: perhaps somebody else has had a hand in the chip. It is set up once more, three times at most until something comes. 1: done */
int rtl_again(void) {
    static u32 in, out; static u64 since; static int times; u64 t = ticks_ms(); if (!R.up) return 0; if (R.nin != in || !since) { in = R.nin; out = R.nout; since = t; times = 0; return 0; }
    if (R.nout - out < 4 || t - since < 8000 || times > 2) return 0; times++; rtl_say(); { u64 a = 0; R.pci->Attributes(R.pci, 4, 0, &a); R.pci->Attributes(R.pci, 2, a & 0x600, 0); } klog("rtl: nothing comes in, so it is set up once more%s\n", start_() ? "" : ", but it does not come out of its reset"); out = R.nout; since = t; return 1;
}
/* before the PC starts anew or goes off: it must not write into memory any more */
void rtl_halt(void) { if (!R.up) return; R.up = 0; w8(0x37, 0x10); }
static int open_(EFI_HANDLE h, PCIIO *p, u32 id) {
    u32 b[2], c; u64 bar, bytes, dev = 0, at = 0; void *host = 0; int i, pages = (16 * (NR + NT) + 512 + (NR + NT) * BUF + 4095) / 4096; R.pci = p; R.h = h; R.v25 = id >> 16 == 0x8125;
    BS->DisconnectController(h, 0, 0); { u64 a = 0; p->Attributes(p, 4, 0, &a); p->Attributes(p, 2, a & 0x600, 0); } if (EFI_ERR(p->PciRead(p, 2, 0x18, 2, b)) || b[0] & 1) return 0; bar = (b[0] & ~15u) | ((b[0] & 6) == 4 ? (u64)b[1] << 32 : 0); if (!bar || !mapped(bar) || !mapped(bar + 0x4fff)) { klog("rtl: its registers cannot be reached (%llx)\n", bar); return 0; }
    R.r = (volatile u8 *)bar; c = r32(0x40); R.xid = c >> 20 & 0x7cf; if (c == ~0u) return 0; if (R.v25 ? R.xid != 0x609 && R.xid != 0x641 && (R.xid & 0x7f0) != 0x680 : R.xid != 0x541 && R.xid != 0x6c0 && R.xid != 0x4c0 && R.xid != 0x509 && R.xid != 0x5c8) { klog("rtl: this kind is not known here (%03x), so it is left to the firmware\n", R.xid); return 0; }
    for (i = 0; i < 6; i++) R.mac[i] = r8(i); if (R.mac[0] & 1 || !(R.mac[0] | R.mac[1] | R.mac[2])) return 0; if (EFI_ERR(p->AllocateBuffer(p, 0, 4, pages, &host, 0)) || !host) return 0; bytes = (u64)pages * 4096; if (EFI_ERR(p->Map(p, 2, host, &bytes, &dev, &R.map)) || bytes < (u64)pages * 4096) return 0;
    memset(host, 0, bytes); R.mem = host; R.dev = dev; R.rx = (Desc *)R.mem; at = NR * 16; R.tx = (Desc *)(R.mem + at); at = (at + NT * 16 + 255) & ~255ull; R.rb = R.mem + at; R.tb = R.rb + NR * BUF; if (!start_()) { klog("rtl: it does not come out of its reset\n"); return 0; } R.up = 1; klog("rtl: RTL%s, kind %03x, %02x:%02x:%02x:..., our own driver\n", R.v25 ? "8125" : "8168", R.xid, R.mac[0], R.mac[1], R.mac[2]); return 1;
}
/* the port, when there is a cable in it. wait: it was started just now and needs some seconds until both ends agree */
Nic *rtl_nic(int *wait) {
    static Nic n; *wait = 0; if (!R.tried) { EFI_GUID g = G_PCIIO; EFI_HANDLE *h; u64 k = 0, i; u32 id; R.tried = 1; if (!EFI_ERR(BS->LocateHandleBuffer(2, &g, 0, &k, &h))) { for (i = 0; i < k && !R.up; i++) { PCIIO *p = proto(h[i], g); if (p && !EFI_ERR(p->PciRead(p, 2, 0, 1, &id)) && (id == 0x816810EC || id == 0x812510EC)) if (!open_(h[i], p, id)) BS->ConnectController(h[i], 0, 0, 1); } BS->FreePool(h); } }
    if (!R.up) return 0; if (!rtl_link(0)) { *wait = ticks_ms() - R.kick < 5000; return 0; } n.h = R.h; memcpy(n.mac, R.mac, 6); strcpy(n.kind, "Realtek driver"); strcpy(n.name, "Ethernet"); n.send = rtl_send; n.recv = rtl_recv; n.alive = rtl_alive; n.link = rtl_link; return &n;
}
