/* src/kernel/rtl.c with a card that is only pretended: it has the registers and both rings, looks at every descriptor and address, and sees the memory at another address than the processor.
 *   tests/host/rtl_test.sh */
#define RTL_TEST
#include "net.h"
static u8 reg[65536]; static int bad, resets, rxi, txi, sent, slow, dead, gated, id_ = 0x8168, xid_ = 0x541; static u64 tnow; static u8 last[4096]; static int lastn; static u8 *pool; static u64 npool; enum { FAR = 0x1000000 };
static u32 mac_[65536], phy_[65536], eri_[65536];
#define MUST(x) do { if (!(x)) { if (bad++ < 12) printf("WRONG in line %d: %s\n", __LINE__, #x); } } while (0)
static u8 r8(int o); static u16 r16(int o); static u32 r32(int o); static void w8(int o, u32 v), w16(int o, u32 v), w32(int o, u32 v);
#include "../../src/kernel/rtl.c"
static u32 raw(int o) { return *(u32 *)(reg + o); } static int v25(void) { return id_ == 0x8125; }
static u8 *at_(u64 a, u64 n) { u64 h = a - FAR; if (h < (u64)pool || h + n > (u64)pool + npool) { MUST(!"an address outside of the memory that was given"); return 0; } return (u8 *)h; }
static void transmit(void) { Desc *d = (Desc *)at_(raw(0x20) | (u64)raw(0x24) << 32, 16 * NT); u8 *b; MUST(raw(0x36) >> 8 & 4); if (!d) return; while (d[txi].o1 & OWN) { u32 o = d[txi].o1; int n = o & 0xffff; MUST((o >> 28 & 3) == 3); MUST(!(o & LAST) == (txi != NT - 1)); MUST(n >= 14 && n <= 1600); if ((b = at_(d[txi].at, n))) memcpy(last, b, n), lastn = n; sent++; d[txi].o1 = o & LAST; txi = (txi + 1) % NT; } }
static int give(const u8 *f, int n, u32 flags) { Desc *d = (Desc *)at_(raw(0xE4) | (u64)raw(0xE8) << 32, 16 * NR); u8 *b; u32 o; if (!d || !(d[rxi].o1 & OWN) || !(reg[0x37] & 8)) return 0; o = d[rxi].o1; MUST(!(o & LAST) == (rxi != NR - 1)); MUST((o & 0x3fff) >= 1536 && (o & 0x3fff) <= BUF); if ((b = at_(d[rxi].at, n + 4))) memcpy(b, f, n), memset(b + n, 0xEE, 4); d[rxi].o1 = (o & LAST) | flags | (n + 4); rxi = (rxi + 1) % NR; return 1; }
static u32 r32(int o) { if (dead) return ~0u; return raw(o); } static u16 r16(int o) { return dead ? 0xffff : *(u16 *)(reg + o); }
static u8 r8(int o) { if (dead) return 0xff; if (o == 0x37 && reg[o] & 0x10 && ++resets % 5 == 0) reg[o] &= ~0x10; return reg[o]; }
static void w8(int o, u32 v) { if (o == 0x37 && v & 0x10) rxi = txi = 0; if (o == 0x38 && !v25()) { MUST(v == 0x40); if (!slow) transmit(); return; } if (o == 0xD3) v |= 2; reg[o] = v; }
static void w16(int o, u32 v) { if (o == 0x90 && v25()) { MUST(v == 1); if (!slow) transmit(); return; } *(u16 *)(reg + o) = v; }
static void w32(int o, u32 v) {
    u32 a = v >> 15 & 0xffff; if (o == 0xB0) { if (v >> 31) mac_[a] = v & 0x7fff; else v = mac_[a]; } if (o == 0xB8) { if (v >> 31) phy_[a] = v & 0x7fff, v &= ~(1u << 31); else v = phy_[a] | 1u << 31; }
    if (o == 0x74) { a = v & 0xfff; MUST(!v25() && !(a & 3)); if (v >> 31) eri_[a] = raw(0x70), v &= ~(1u << 31); else *(u32 *)(reg + 0x70) = eri_[a], v |= 1u << 31; }
    if (o == 0x20 || o == 0x24 || o == 0xE4 || o == 0xE8) { MUST(reg[0x50] == 0xC0); if (o == 0x20 || o == 0xE4) MUST(!(v & 255)); } if (o == 0x40) v = (v & ~0x7cf00000u) | (u32)xid_ << 20; *(u32 *)(reg + o) = v;
}
void udelay(u64 us) { tnow += us; } u64 ticks_ms(void) { return tnow / 1000; } int mapped(u64 a) { return 1; } void klog(const char *f, ...) { va_list a; va_start(a, f); printf("   "); vprintf(f, a); va_end(a); }
static EFI_STATUS pr(void *p, int w, u32 off, u64 n, void *b) { u32 *o = b; if (!off) *o = id_ << 16 | 0x10EC; else { MUST(off == 0x18); o[0] = (u32)(u64)reg & ~15u | 4; o[1] = (u64)reg >> 32; } return 0; }
static EFI_STATUS attr(void *p, int op, u64 a, u64 *r) { if (op == 4) *r = 0x700; else MUST(op == 2 && a == 0x600); return 0; }
static EFI_STATUS alloc(void *p, int t, int m, u64 pages, void **h, u64 a) { npool = pages * 4096; pool = (u8 *)(((u64)calloc(1, npool + 4096) + 4095) & ~4095ull); *h = pool; return 0; } static EFI_STATUS map(void *p, int op, void *h, u64 *n, u64 *dev, void **m) { MUST(op == 2); *dev = (u64)h + FAR; return 0; }
static PCIIO io; static int connected; void *proto(EFI_HANDLE h, EFI_GUID g) { return &io; } static EFI_STATUS disc(EFI_HANDLE a, EFI_HANDLE b, EFI_HANDLE c) { connected = 0; return 0; } static EFI_STATUS conn(EFI_HANDLE a, EFI_HANDLE *b, EFI_DP *c, u8 r) { connected = 1; return 0; }
static EFI_STATUS freep(void *p) { return 0; } static EFI_STATUS loc(int t, EFI_GUID *g, void *k, u64 *n, EFI_HANDLE **h) { static EFI_HANDLE x[1]; x[0] = &io; *h = x; *n = 1; return 0; }
typeof(BS) BS;
int main(void) {
    static const int kinds[][2] = { { 0x8168, 0x541 }, { 0x8168, 0x509 }, { 0x8125, 0x609 }, { 0x8125, 0x641 }, { 0x8125, 0x688 } }; int z, i, j, n, w; static u8 f[4096], g[4096]; Nic *c; BS = calloc(1, 4096); BS->LocateHandleBuffer = loc; BS->FreePool = freep; BS->DisconnectController = (void *)disc; BS->ConnectController = (void *)conn; io.PciRead = pr; io.Attributes = attr; io.AllocateBuffer = alloc; io.Map = map;
    for (z = 0; z < 5; z++) { u32 seed = z + 1; id_ = kinds[z][0]; xid_ = kinds[z][1]; memset(&R, 0, sizeof R); memset(reg, 0, sizeof reg); sent = dead = slow = 0; memcpy(reg, "\x02\x11\x22\x33\x44\x55", 6); *(u32 *)(reg + 0x40) = xid_ << 20; phy_[0xa400] = 0x800;
        MUST(!rtl_nic(&w) && w); MUST(phy_[0xa400] == 0x1200); tnow += 6000000; MUST(!rtl_nic(&w) && !w);      /* no cable: first wait, then not any more */ *(u16 *)(reg + 0x6C) = 2 | 16; c = rtl_nic(&w); MUST(c); if (!c) return 1; MUST(!memcmp(c->mac, "\x02\x11\x22\x33\x44\x55", 6)); MUST(c->alive(c) && c->link(c)); MUST(!(raw(0xF0) >> 19 & 1)); MUST((raw(0x44) & 15) == 14); MUST(!c->recv(c, g, 2048));
        for (i = 0; i < 3000; i++) { seed = seed * 1103515245 + 12345; n = 60 + (seed >> 8) % 1455; for (j = 0; j < n; j++) f[j] = j * 7 + i; lastn = 0; MUST(c->send(c, f, n)); MUST(lastn == n && !memcmp(last, f, n)); } MUST(sent == 3000);
        slow = 1; for (i = 0; c->send(c, f, 100) && i < 1000; i++); MUST(i == NT); slow = 0; transmit(); MUST(c->send(c, f, 100));      /* full: no, and afterwards it goes on */
        for (i = 0; i < 20000; i++) { int k, in = 0; static int len[300]; seed = seed * 1103515245 + 12345; k = (seed >> 8) % (i % 50 ? 20 : 300); for (j = 0; j < k; j++) { int m, kind; seed = seed * 1103515245 + 12345; n = 60 + (seed >> 8) % 1455; kind = (seed >> 20) % 16; memset(f, n & 255, n); f[0] = j; f[1] = i; if (!give(f, n, kind ? 3u << 28 : 3u << 28 | 1 << 21)) break; if (kind) len[in++] = n | j << 16; }      /* some with an error, which nobody may see */
            MUST(j == k || j == NR); for (j = 0; j < in; j++) { int m = c->recv(c, g, 2048), want = len[j] & 0xffff; MUST(m == want && g[0] == (u8)(len[j] >> 16) && g[1] == (u8)i && g[2] == (want & 255) && g[m - 1] == (want & 255)); } MUST(!c->recv(c, g, 2048)); }
        rtl_again(); { int r = 0; R.nin++; rtl_again(); tnow += 9000000; MUST(!rtl_again()); /* nothing was sent: nobody need answer */ for (i = 0; i < 6; i++) c->send(c, f, 100); MUST(rtl_again()); MUST(c->send(c, f, 100) && !c->recv(c, g, 2048)); memset(f, 1, 100); MUST(give(f, 100, 3u << 28)); MUST(c->recv(c, g, 2048) == 100); MUST(!rtl_again());      /* it works again after that, and is left alone */
          for (j = 0; j < 9; j++) { tnow += 9000000; for (i = 0; i < 6; i++) c->send(c, f, 100); r += rtl_again(); } MUST(r == 3); }      /* silent for good: three times, and no more */
        *(u16 *)(reg + 0x6C) = 0; MUST(!c->link(c)); rtl_halt(); MUST(reg[0x37] & 0x10 && !(reg[0x37] & 0x0C)); MUST(!c->send(c, f, 100) && !c->recv(c, g, 2048) && !c->alive(c)); printf("RTL%x kind %03x: %s\n", id_, xid_, bad ? "WRONG" : "right"); }
    id_ = 0x8168; xid_ = 0x480; memset(&R, 0, sizeof R); *(u32 *)(reg + 0x40) = xid_ << 20; connected = 0; MUST(!rtl_nic(&w) && !w); MUST(connected);      /* an old kind: back to the firmware */
    memset(&R, 0, sizeof R); dead = 1; connected = 0; MUST(!rtl_nic(&w) && connected); puts(bad ? "FAILED" : "ALL PASSED"); return bad != 0;
}
